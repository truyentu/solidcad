// libs/TubeCAD.Scan/src/StlStreamIngestor.cpp
// Layer 1 pure C++17 streaming 16 MiB chunk Binary/ASCII STL ingestor (ZERO VTK/Qt/OCCT, ZERO RAM doubling).

#include <TubeCAD/Scan/StlStreamIngestor.h>
#include "ScanStlParseHelpers.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace TubeCAD::Scan {

StlStreamIngestor::StlStreamIngestor(const StlStreamOptions& opts)
    : m_opts(opts)
{
    reset();
}

void StlStreamIngestor::reset() noexcept
{
    m_state = State::Idle;
    m_expectedTotalBytes = 0ULL;
    m_bytesIngested = 0ULL;
    m_probeFilled = 0ULL;
    m_probeTarget = 0ULL;
    m_declaredTris = 0U;
    m_recordsProcessed = 0ULL;
    m_remBytes = 0ULL;
    m_asciiLineRem.clear();
    m_asciiLongScratch.clear();
    m_asciiCurNormal[0] = m_asciiCurNormal[1] = m_asciiCurNormal[2] = 0.0f;
    m_asciiVertInFacet = 0;
    m_vertices.clear();
    m_vertices.shrink_to_fit();
    m_faceNormals.clear();
    m_faceNormals.shrink_to_fit();
    m_vertexReallocCount = 0ULL;
    m_bounds = BoundingBox3f{};
    m_digest = detail::kFnv1aOffsetBasis;
    m_skippedNonFinite = 0ULL;
    m_wasBinary = true;
    m_lastErrorCode.clear();
    m_lastErrorMessage.clear();
}

bool StlStreamIngestor::setFailure(const char* code, const std::string& msg, std::string* errorOut)
{
    m_state = State::Failed;
    m_lastErrorCode = code ? code : "ERR_STL_UNKNOWN";
    m_lastErrorMessage = msg;
    m_vertices.clear();
    m_vertices.shrink_to_fit();
    m_faceNormals.clear();
    m_faceNormals.shrink_to_fit();
    m_asciiLineRem.clear();
    m_asciiLineRem.shrink_to_fit();
    if (errorOut) *errorOut = msg;
    return false;
}

bool StlStreamIngestor::begin(uint64_t expectedTotalFileBytes, std::string* errorOut)
{
    if (errorOut) errorOut->clear();
    reset();
    if (expectedTotalFileBytes == 0ULL) {
        return setFailure("ERR_STL_EMPTY_STREAM", "STL stream expectedTotalFileBytes is 0.", errorOut);
    }
    m_expectedTotalBytes = expectedTotalFileBytes;
    m_probeTarget = static_cast<size_t>(std::min<uint64_t>(expectedTotalFileBytes, 512ULL));
    m_state = State::Probing;
    return true;
}

bool StlStreamIngestor::pushChunk(const uint8_t* data, size_t byteLen, std::string* errorOut)
{
    if (errorOut) errorOut->clear();
    if (m_state == State::Failed) {
        if (errorOut) *errorOut = m_lastErrorMessage;
        return false;
    }
    if (m_state == State::Idle || m_state == State::Finished) {
        return setFailure("ERR_STL_INVALID_STATE",
                          "StlStreamIngestor::pushChunk called outside active stream.",
                          errorOut);
    }
    if (byteLen == 0ULL) {
        return true;
    }
    if (!data) {
        return setFailure("ERR_STL_NULL_CHUNK", "Null chunk pointer with non-zero byteLen.", errorOut);
    }

    // Phase 0: Upfront Trailing-Byte Guard (prevents pushing past reserved capacity / 0 RAM doubling)
    if (static_cast<uint64_t>(byteLen) > (m_expectedTotalBytes - m_bytesIngested)) {
        return setFailure("ERR_STL_TRAILING_BYTES",
                          "Incoming STL chunk exceeds declared expectedTotalFileBytes.",
                          errorOut);
    }

    const uint8_t* ptr = data;
    size_t avail = byteLen;

    // Phase 1: Accumulate up to min(expectedTotalFileBytes, 512) probe bytes
    if (m_state == State::Probing) {
        const size_t need = m_probeTarget - m_probeFilled;
        const size_t take = std::min(need, avail);
        std::memcpy(m_probeBuf + m_probeFilled, ptr, take);
        m_probeFilled += take;
        ptr += take;
        avail -= take;

        if (m_probeFilled == m_probeTarget) {
            if (!classifyAndTransitionFromProbe(errorOut)) {
                return false;
            }
        }
    }

    // Phase 2/3: Stream remaining payload in current chunk
    if (avail > 0ULL) {
        if (m_state == State::StreamingBinary) {
            if (!consumeBinaryPayload(ptr, avail, errorOut)) {
                return false;
            }
        } else if (m_state == State::StreamingAscii) {
            if (!consumeAsciiPayload(reinterpret_cast<const char*>(ptr), avail, errorOut)) {
                return false;
            }
        }
    }

    m_bytesIngested += static_cast<uint64_t>(byteLen);
    return true;
}

bool StlStreamIngestor::classifyAndTransitionFromProbe(std::string* errorOut)
{
    bool isBinary = false;
    uint32_t declaredTris = 0U;
    if (m_expectedTotalBytes >= detail::kBinaryHeaderBytes && m_probeFilled >= detail::kBinaryHeaderBytes) {
        declaredTris = detail::readU32LE(m_probeBuf + 80);
        const uint64_t expectedBinarySize =
            static_cast<uint64_t>(detail::kBinaryHeaderBytes) +
            static_cast<uint64_t>(detail::kBinaryRecordBytes) * static_cast<uint64_t>(declaredTris);
        if (expectedBinarySize == m_expectedTotalBytes) {
            isBinary = true;
        }
    }

    if (isBinary) {
        if (declaredTris == 0U) {
            return setFailure("ERR_STL_ZERO_TRIANGLES", "Binary STL declares 0 triangles.", errorOut);
        }
        const uint64_t maxSafeBytes = static_cast<uint64_t>(std::numeric_limits<size_t>::max() / 2ULL);
        const uint64_t reqVertexBytes = static_cast<uint64_t>(declaredTris) * 9ULL * sizeof(float);
        if (static_cast<uint64_t>(declaredTris) > m_opts.maxAllowedTriangles || reqVertexBytes > maxSafeBytes) {
            return setFailure("ERR_STL_BUDGET_EXCEEDED",
                              "Binary STL triangle count (" + std::to_string(declaredTris) +
                              ") exceeds memory budget (" + std::to_string(m_opts.maxAllowedTriangles) + ").",
                              errorOut);
        }

        m_wasBinary = true;
        m_declaredTris = declaredTris;
        m_state = State::StreamingBinary;
        // Single-shot exact upfront reserve (0 reallocations for the entire stream)
        m_vertices.reserve(static_cast<size_t>(declaredTris) * 9ULL);
        m_faceNormals.reserve(static_cast<size_t>(declaredTris) * 3ULL);

        // Replay tail of probe buffer [84 .. m_probeFilled)
        if (m_probeFilled > detail::kBinaryHeaderBytes) {
            return consumeBinaryPayload(m_probeBuf + detail::kBinaryHeaderBytes,
                                        m_probeFilled - detail::kBinaryHeaderBytes,
                                        errorOut);
        }
        return true;
    }

    if (m_probeFilled > 0ULL && std::memchr(m_probeBuf, 0, m_probeFilled) != nullptr) {
        return setFailure("ERR_STL_CORRUPT_BINARY",
                          "Truncated or corrupt binary STL: size mismatch or embedded NUL byte.",
                          errorOut);
    }

    m_wasBinary = false;
    m_state = State::StreamingAscii;
    return consumeAsciiPayload(reinterpret_cast<const char*>(m_probeBuf), m_probeFilled, errorOut);
}

void StlStreamIngestor::decodeSingleBinaryRecord(const uint8_t rec50[50]) noexcept
{
    ++m_recordsProcessed;
    float rec[12];
    std::memcpy(rec, rec50, 48ULL);
    const float* rawN = rec;
    const float* triV = rec + 3;

    if (!detail::areVerticesFinite(triV)) {
        ++m_skippedNonFinite;
        return;
    }

    float resolvedN[3];
    detail::resolveFaceNormal(rawN, triV, resolvedN);
    detail::expandBounds(m_bounds, triV);

    const size_t capBefore = m_vertices.capacity();
    m_vertices.insert(m_vertices.end(), triV, triV + 9);
    if (m_vertices.capacity() != capBefore) {
        ++m_vertexReallocCount;
    }
    m_faceNormals.insert(m_faceNormals.end(), resolvedN, resolvedN + 3);
    m_digest = detail::fnv1aUpdate(m_digest, triV, 9ULL * sizeof(float));
}

bool StlStreamIngestor::consumeBinaryPayload(const uint8_t* ptr, size_t avail, std::string* /*errorOut*/)
{
    // 1. Stitch partial 50-byte record from previous chunk
    if (m_remBytes > 0ULL) {
        const size_t take = std::min(detail::kBinaryRecordBytes - m_remBytes, avail);
        std::memcpy(m_recordRem + m_remBytes, ptr, take);
        m_remBytes += take;
        ptr += take;
        avail -= take;
        if (m_remBytes == detail::kBinaryRecordBytes) {
            decodeSingleBinaryRecord(m_recordRem);
            m_remBytes = 0ULL;
        }
    }

    // 2. Batch-decode full 50-byte records directly into pre-reserved buffers (0 vector::insert overhead)
    const size_t fullRecords = avail / detail::kBinaryRecordBytes;
    if (fullRecords > 0ULL) {
        const size_t capBefore = m_vertices.capacity();
        const size_t baseV = m_vertices.size();
        const size_t baseN = m_faceNormals.size();
        m_vertices.resize(baseV + fullRecords * 9ULL);
        m_faceNormals.resize(baseN + fullRecords * 3ULL);
        if (m_vertices.capacity() != capBefore) {
            ++m_vertexReallocCount;
        }

        float* vDst = m_vertices.data() + baseV;
        float* nDst = m_faceNormals.data() + baseN;
        size_t validInBatch = 0ULL;
        uint64_t localDigest = m_digest;

        for (size_t i = 0ULL; i < fullRecords; ++i, ptr += detail::kBinaryRecordBytes) {
            float rec[12];
            std::memcpy(rec, ptr, 48ULL);
            const float* rawN = rec;
            const float* triV = rec + 3;
            if (!detail::areVerticesFinite(triV)) {
                ++m_skippedNonFinite;
                continue;
            }
            detail::resolveFaceNormal(rawN, triV, nDst);
            detail::expandBounds(m_bounds, triV);
            std::memcpy(vDst, triV, 9ULL * sizeof(float));
            localDigest = detail::fnv1aUpdate(localDigest, triV, 9ULL * sizeof(float));
            vDst += 9;
            nDst += 3;
            ++validInBatch;
        }

        m_digest = localDigest;
        m_recordsProcessed += static_cast<uint64_t>(fullRecords);
        if (validInBatch != fullRecords) {
            m_vertices.resize(baseV + validInBatch * 9ULL);
            m_faceNormals.resize(baseN + validInBatch * 3ULL);
        }
    }

    // 3. Stash trailing < 50-byte remainder for next chunk
    const size_t tail = avail % detail::kBinaryRecordBytes;
    if (tail > 0ULL) {
        std::memcpy(m_recordRem, ptr, tail);
        m_remBytes = tail;
    }
    return true;
}

bool StlStreamIngestor::parseAsciiLine(const char* nulTerminatedLine, std::string* errorOut)
{
    const char* p = detail::skipSpaces(nulTerminatedLine);
    if (*p == '\0') return true;

    if (detail::startsWithWordCI(p, "facet")) {
        m_asciiVertInFacet = 0;
        m_asciiCurNormal[0] = m_asciiCurNormal[1] = m_asciiCurNormal[2] = 0.0f;
        p = detail::skipSpaces(p + 5);
        if (detail::startsWithWordCI(p, "normal")) {
            detail::parseThreeFloats(p + 6, m_asciiCurNormal);
        }
    } else if (detail::startsWithWordCI(p, "vertex")) {
        if (m_asciiVertInFacet < 3) {
            float xyz[3];
            if (detail::parseThreeFloats(p + 6, xyz)) {
                m_asciiFacetVerts[m_asciiVertInFacet * 3 + 0] = xyz[0];
                m_asciiFacetVerts[m_asciiVertInFacet * 3 + 1] = xyz[1];
                m_asciiFacetVerts[m_asciiVertInFacet * 3 + 2] = xyz[2];
                ++m_asciiVertInFacet;
                if (m_asciiVertInFacet == 3) {
                    m_asciiVertInFacet = 0;
                    if (!detail::areVerticesFinite(m_asciiFacetVerts)) {
                        ++m_skippedNonFinite;
                    } else {
                        const uint64_t nextTriCount = parsedTriangleCount() + 1ULL;
                        const uint64_t maxSafeBytes =
                            static_cast<uint64_t>(std::numeric_limits<size_t>::max() / 2ULL);
                        if (nextTriCount > m_opts.maxAllowedTriangles ||
                            nextTriCount * 9ULL * sizeof(float) > maxSafeBytes) {
                            return setFailure("ERR_STL_BUDGET_EXCEEDED",
                                              "ASCII STL triangle count exceeds memory budget (" +
                                              std::to_string(m_opts.maxAllowedTriangles) + ").",
                                              errorOut);
                        }
                        float resolvedN[3];
                        detail::resolveFaceNormal(m_asciiCurNormal, m_asciiFacetVerts, resolvedN);
                        detail::expandBounds(m_bounds, m_asciiFacetVerts);
                        m_vertices.insert(m_vertices.end(), m_asciiFacetVerts, m_asciiFacetVerts + 9);
                        m_faceNormals.insert(m_faceNormals.end(), resolvedN, resolvedN + 3);
                        m_digest = detail::fnv1aUpdate(m_digest, m_asciiFacetVerts, 9ULL * sizeof(float));
                    }
                }
            }
        }
    } else if (detail::startsWithWordCI(p, "endfacet")) {
        m_asciiVertInFacet = 0;
    }
    return true;
}

bool StlStreamIngestor::consumeAsciiPayload(const char* ptr, size_t avail, std::string* errorOut)
{
    if (avail > 0ULL && std::memchr(ptr, 0, avail) != nullptr) {
        return setFailure("ERR_STL_CORRUPT_BINARY", "Unexpected NUL byte inside ASCII STL stream.", errorOut);
    }

    const char* cur = ptr;
    const char* const end = ptr + avail;
    char stackLine[512];

    while (cur < end) {
        const auto* nl = static_cast<const char*>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
        if (!nl) {
            const size_t tailLen = static_cast<size_t>(end - cur);
            if (tailLen > m_opts.maxAsciiLineBytes ||
                m_asciiLineRem.size() > (m_opts.maxAsciiLineBytes - tailLen)) {
                return setFailure("ERR_STL_LINE_OVERFLOW",
                                  "ASCII STL line exceeds maximum allowed byte length.",
                                  errorOut);
            }
            m_asciiLineRem.append(cur, tailLen);
            break;
        }

        const size_t segLen = static_cast<size_t>(nl - cur);
        if (!m_asciiLineRem.empty()) {
            if (segLen > m_opts.maxAsciiLineBytes ||
                m_asciiLineRem.size() > (m_opts.maxAsciiLineBytes - segLen)) {
                return setFailure("ERR_STL_LINE_OVERFLOW",
                                  "ASCII STL split line exceeds maximum allowed byte length.",
                                  errorOut);
            }
            m_asciiLineRem.append(cur, segLen);
            if (!parseAsciiLine(m_asciiLineRem.c_str(), errorOut)) return false;
            m_asciiLineRem.clear();
        } else {
            if (segLen > m_opts.maxAsciiLineBytes) {
                return setFailure("ERR_STL_LINE_OVERFLOW",
                                  "ASCII STL line exceeds maximum allowed byte length.",
                                  errorOut);
            }
            if (segLen < sizeof(stackLine)) {
                std::memcpy(stackLine, cur, segLen);
                stackLine[segLen] = '\0';
                if (!parseAsciiLine(stackLine, errorOut)) return false;
            } else {
                m_asciiLongScratch.assign(cur, segLen);
                if (!parseAsciiLine(m_asciiLongScratch.c_str(), errorOut)) return false;
            }
        }
        cur = nl + 1;
    }
    return true;
}

std::shared_ptr<const ImmutableRawMesh> StlStreamIngestor::finish(std::string* errorOut)
{
    if (errorOut) errorOut->clear();
    if (m_state == State::Failed) {
        if (errorOut) *errorOut = m_lastErrorMessage;
        return nullptr;
    }
    if (m_state == State::Idle || m_state == State::Finished) {
        setFailure("ERR_STL_INVALID_STATE", "StlStreamIngestor::finish called outside active stream.", errorOut);
        return nullptr;
    }
    if (m_bytesIngested != m_expectedTotalBytes) {
        setFailure("ERR_STL_UNEXPECTED_EOF",
                   "Unexpected EOF: ingested " + std::to_string(m_bytesIngested) +
                   " of " + std::to_string(m_expectedTotalBytes) + " expected STL bytes.",
                   errorOut);
        return nullptr;
    }

    if (m_state == State::StreamingBinary) {
        if (m_remBytes != 0ULL || m_recordsProcessed != static_cast<uint64_t>(m_declaredTris)) {
            setFailure("ERR_STL_UNEXPECTED_EOF",
                       "Incomplete binary STL triangle stream at finish().",
                       errorOut);
            return nullptr;
        }
    } else if (m_state == State::StreamingAscii) {
        if (!m_asciiLineRem.empty()) {
            const std::string tailLine = std::move(m_asciiLineRem);
            m_asciiLineRem.clear();
            if (!parseAsciiLine(tailLine.c_str(), errorOut)) {
                return nullptr;
            }
        }
    } else {
        setFailure("ERR_STL_UNEXPECTED_EOF", "STL stream ended before format classification.", errorOut);
        return nullptr;
    }

    if (m_vertices.empty()) {
        if (m_skippedNonFinite > 0ULL) {
            setFailure("ERR_STL_NO_FINITE_TRIANGLES", "STL contains no finite triangles.", errorOut);
        } else {
            setFailure("ERR_STL_ZERO_TRIANGLES", "STL contains zero valid triangles.", errorOut);
        }
        return nullptr;
    }

    m_state = State::Finished;
    return ImmutableRawMesh::fromPrevalidatedBuffers(
        std::move(m_vertices),
        std::move(m_faceNormals),
        m_bounds,
        m_digest,
        m_wasBinary,
        m_expectedTotalBytes,
        m_skippedNonFinite);
}

} // namespace TubeCAD::Scan
