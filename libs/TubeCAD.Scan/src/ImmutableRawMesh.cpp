// libs/TubeCAD.Scan/src/ImmutableRawMesh.cpp
// Pure C++17 fast binary & ASCII STL loader producing read-only ImmutableRawMesh.

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include "ScanStlParseHelpers.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

namespace TubeCAD::Scan {

namespace {

using detail::areVerticesFinite;
using detail::expandBounds;
using detail::fnv1aUpdate;
using detail::kBinaryHeaderBytes;
using detail::kBinaryRecordBytes;
using detail::kFnv1aOffsetBasis;
using detail::parseThreeFloats;
using detail::readU32LE;
using detail::resolveFaceNormal;
using detail::skipSpaces;
using detail::startsWithWordCI;

constexpr size_t kChunkTriangles = 65536;

bool loadBinaryBody(std::ifstream& in,
                    uint32_t declaredTris,
                    std::vector<float>& vertices,
                    std::vector<float>& faceNormals,
                    BoundingBox3f& bounds,
                    uint64_t& digest,
                    uint64_t& skippedNonFinite,
                    std::string* errorOut)
{
    if (declaredTris == 0) {
        if (errorOut) *errorOut = "Binary STL contains 0 triangles";
        return false;
    }

    const size_t totalTris = static_cast<size_t>(declaredTris);
    vertices.resize(totalTris * 9ULL);
    faceNormals.resize(totalTris * 3ULL);

    std::vector<uint8_t> chunk(std::min(totalTris, kChunkTriangles) * kBinaryRecordBytes);
    float* vDst = vertices.data();
    float* nDst = faceNormals.data();
    size_t remaining = totalTris;
    size_t validCount = 0;
    digest = kFnv1aOffsetBasis;

    while (remaining > 0) {
        const size_t batch = std::min(remaining, kChunkTriangles);
        const size_t bytesToRead = batch * kBinaryRecordBytes;
        in.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(bytesToRead));
        if (static_cast<size_t>(in.gcount()) != bytesToRead) {
            if (errorOut) *errorOut = "Unexpected EOF while reading binary STL";
            return false;
        }

        const uint8_t* ptr = chunk.data();
        for (size_t i = 0; i < batch; ++i, ptr += kBinaryRecordBytes) {
            float rec[12];
            std::memcpy(rec, ptr, sizeof(rec));
            const float* rawN = rec;
            const float* triV = rec + 3;

            if (!areVerticesFinite(triV)) {
                ++skippedNonFinite;
                continue;
            }

            float resolvedN[3];
            resolveFaceNormal(rawN, triV, resolvedN);
            expandBounds(bounds, triV);
            std::memcpy(vDst, triV, 9 * sizeof(float));
            std::memcpy(nDst, resolvedN, 3 * sizeof(float));
            digest = fnv1aUpdate(digest, vDst, 9 * sizeof(float));
            vDst += 9;
            nDst += 3;
            ++validCount;
        }
        remaining -= batch;
    }

    if (validCount == 0) {
        if (errorOut) *errorOut = "Binary STL contains no finite triangles";
        return false;
    }

    if (validCount != totalTris) {
        vertices.resize(validCount * 9ULL);
        faceNormals.resize(validCount * 3ULL);
    }
    return true;
}

bool loadAsciiBody(std::ifstream& in,
                   std::vector<float>& vertices,
                   std::vector<float>& faceNormals,
                   BoundingBox3f& bounds,
                   uint64_t& digest,
                   uint64_t& skippedNonFinite,
                   std::string* errorOut)
{
    in.clear();
    in.seekg(0, std::ios::beg);

    std::string line;
    float currentNormal[3] = {0.0f, 0.0f, 0.0f};
    float facetVerts[9] = {};
    int vertInFacet = 0;
    digest = kFnv1aOffsetBasis;

    while (std::getline(in, line)) {
        const char* p = skipSpaces(line.c_str());
        if (*p == '\0') continue;

        if (startsWithWordCI(p, "facet")) {
            vertInFacet = 0;
            currentNormal[0] = currentNormal[1] = currentNormal[2] = 0.0f;
            p = skipSpaces(p + 5);
            if (startsWithWordCI(p, "normal")) {
                parseThreeFloats(p + 6, currentNormal);
            }
        } else if (startsWithWordCI(p, "vertex")) {
            if (vertInFacet < 3) {
                float xyz[3];
                if (parseThreeFloats(p + 6, xyz)) {
                    facetVerts[vertInFacet * 3 + 0] = xyz[0];
                    facetVerts[vertInFacet * 3 + 1] = xyz[1];
                    facetVerts[vertInFacet * 3 + 2] = xyz[2];
                    ++vertInFacet;
                    if (vertInFacet == 3) {
                        if (!areVerticesFinite(facetVerts)) {
                            ++skippedNonFinite;
                        } else {
                            float resolvedN[3];
                            resolveFaceNormal(currentNormal, facetVerts, resolvedN);
                            expandBounds(bounds, facetVerts);
                            vertices.insert(vertices.end(), facetVerts, facetVerts + 9);
                            faceNormals.insert(faceNormals.end(), resolvedN, resolvedN + 3);
                            digest = fnv1aUpdate(digest, facetVerts, 9 * sizeof(float));
                        }
                        vertInFacet = 0;
                    }
                }
            }
        } else if (startsWithWordCI(p, "endfacet")) {
            vertInFacet = 0;
        }
    }

    if (vertices.empty()) {
        if (errorOut) *errorOut = "ASCII STL contains no valid triangles";
        return false;
    }
    return true;
}

} // namespace

ImmutableRawMesh::ImmutableRawMesh(std::vector<float> vertices,
                                   std::vector<float> faceNormals,
                                   BoundingBox3f bounds,
                                   uint64_t contentDigest64,
                                   bool wasBinary,
                                   uint64_t fileSizeBytes,
                                   uint64_t skippedNonFinite) noexcept
    : m_vertices(std::move(vertices))
    , m_faceNormals(std::move(faceNormals))
    , m_bounds(bounds)
    , m_contentDigest64(contentDigest64)
    , m_wasBinary(wasBinary)
    , m_fileSizeBytes(fileSizeBytes)
    , m_skippedNonFinite(skippedNonFinite)
{
}

ImmutableRawMesh::ImmutableRawMesh(const float* mappedVertices,
                                   size_t vertexFloatCount,
                                   const float* mappedNormals,
                                   size_t normalFloatCount,
                                   BoundingBox3f bounds,
                                   uint64_t contentDigest64,
                                   bool wasBinary,
                                   uint64_t fileSizeBytes,
                                   uint64_t skippedNonFinite,
                                   std::shared_ptr<const void> mappingKeepAlive) noexcept
    : m_mappedVertices(mappedVertices)
    , m_mappedVertexFloatCount(vertexFloatCount)
    , m_mappedNormals(mappedNormals)
    , m_mappedNormalFloatCount(normalFloatCount)
    , m_mappingKeepAlive(std::move(mappingKeepAlive))
    , m_bounds(bounds)
    , m_contentDigest64(contentDigest64)
    , m_wasBinary(wasBinary)
    , m_fileSizeBytes(fileSizeBytes)
    , m_skippedNonFinite(skippedNonFinite)
{
}

const std::vector<float>& ImmutableRawMesh::vertices() const
{
    if (m_mappedVertices && m_mappedVertexFloatCount > 0ULL) {
        std::call_once(m_verticesOnce, [this]() {
            m_vertices.assign(m_mappedVertices, m_mappedVertices + m_mappedVertexFloatCount);
            m_materializedFallback.store(true, std::memory_order_release);
        });
    }
    return m_vertices;
}

const std::vector<float>& ImmutableRawMesh::faceNormals() const
{
    if (m_mappedNormals && m_mappedNormalFloatCount > 0ULL) {
        std::call_once(m_normalsOnce, [this]() {
            m_faceNormals.assign(m_mappedNormals, m_mappedNormals + m_mappedNormalFloatCount);
            m_materializedFallback.store(true, std::memory_order_release);
        });
    }
    return m_faceNormals;
}

uint64_t ImmutableRawMesh::computeDigest64(const float* vertices, size_t floatCount) noexcept
{
    if (!vertices || floatCount == 0ULL) {
        return kFnv1aOffsetBasis;
    }
    return fnv1aUpdate(kFnv1aOffsetBasis, vertices, floatCount * sizeof(float));
}

uint64_t ImmutableRawMesh::computeDigest64(const std::vector<float>& vertices) noexcept
{
    return computeDigest64(vertices.data(), vertices.size());
}

std::shared_ptr<const ImmutableRawMesh> ImmutableRawMesh::fromMappedReadOnlyView(
    const float* mappedVertices,
    size_t vertexFloatCount,
    const float* mappedNormals,
    size_t normalFloatCount,
    const BoundingBox3f& bounds,
    uint64_t contentDigest64,
    bool wasBinary,
    uint64_t fileSizeBytes,
    uint64_t skippedNonFinite,
    std::shared_ptr<const void> mappingKeepAlive)
{
    if (!mappedVertices || vertexFloatCount == 0ULL || (vertexFloatCount % 9ULL) != 0ULL) {
        return nullptr;
    }
    const size_t triCount = vertexFloatCount / 9ULL;
    if (!mappedNormals || normalFloatCount != triCount * 3ULL) {
        return nullptr;
    }
    return std::shared_ptr<const ImmutableRawMesh>(new ImmutableRawMesh(
        mappedVertices,
        vertexFloatCount,
        mappedNormals,
        normalFloatCount,
        bounds,
        contentDigest64,
        wasBinary,
        fileSizeBytes,
        skippedNonFinite,
        std::move(mappingKeepAlive)));
}

std::shared_ptr<const ImmutableRawMesh> ImmutableRawMesh::fromTriangleSoup(
    std::vector<float> vertices,
    std::vector<float> faceNormals,
    bool wasBinary,
    uint64_t fileSizeBytes,
    uint64_t skippedNonFinite)
{
    if (vertices.empty() || (vertices.size() % 9ULL) != 0ULL) {
        return nullptr;
    }
    const size_t triCount = vertices.size() / 9ULL;
    const bool hasSuppliedNormals = (faceNormals.size() == triCount * 3ULL);
    const float zeroN[3] = {0.0f, 0.0f, 0.0f};

    std::vector<float> cleanVertices;
    std::vector<float> cleanNormals;
    cleanVertices.reserve(vertices.size());
    cleanNormals.reserve(triCount * 3ULL);
    BoundingBox3f bounds;

    for (size_t i = 0; i < triCount; ++i) {
        const float* triV = &vertices[i * 9ULL];
        if (!areVerticesFinite(triV)) {
            ++skippedNonFinite;
            continue;
        }
        float resolvedN[3];
        const float* rawN = hasSuppliedNormals ? &faceNormals[i * 3ULL] : zeroN;
        resolveFaceNormal(rawN, triV, resolvedN);
        expandBounds(bounds, triV);
        cleanVertices.insert(cleanVertices.end(), triV, triV + 9);
        cleanNormals.insert(cleanNormals.end(), resolvedN, resolvedN + 3);
    }

    if (cleanVertices.empty()) {
        return nullptr;
    }
    const uint64_t digest = computeDigest64(cleanVertices);

    return std::shared_ptr<const ImmutableRawMesh>(new ImmutableRawMesh(
        std::move(cleanVertices),
        std::move(cleanNormals),
        bounds,
        digest,
        wasBinary,
        fileSizeBytes,
        skippedNonFinite));
}

std::shared_ptr<const ImmutableRawMesh> ImmutableRawMesh::fromPrevalidatedBuffers(
    std::vector<float>&& vertices,
    std::vector<float>&& faceNormals,
    const BoundingBox3f& bounds,
    uint64_t contentDigest64,
    bool wasBinary,
    uint64_t fileSizeBytes,
    uint64_t skippedNonFinite)
{
    if (vertices.empty() || (vertices.size() % 9ULL) != 0ULL || !bounds.valid) {
        return nullptr;
    }
    const size_t triCount = vertices.size() / 9ULL;
    if (faceNormals.size() != triCount * 3ULL) {
        return nullptr;
    }
    return std::shared_ptr<const ImmutableRawMesh>(new ImmutableRawMesh(
        std::move(vertices),
        std::move(faceNormals),
        bounds,
        contentDigest64,
        wasBinary,
        fileSizeBytes,
        skippedNonFinite));
}

std::shared_ptr<const ImmutableRawMesh> ImmutableRawMesh::loadFromFile(
    const std::string& path,
    std::string* errorOut)
{
    if (errorOut) errorOut->clear();
    if (path.empty()) {
        if (errorOut) *errorOut = "Empty STL file path";
        return nullptr;
    }

    std::ifstream in(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        if (errorOut) *errorOut = "Unable to open STL file: " + path;
        return nullptr;
    }

    const std::streamoff endPos = in.tellg();
    if (endPos <= 0) {
        if (errorOut) *errorOut = "STL file is empty: " + path;
        return nullptr;
    }
    const uint64_t fileSize = static_cast<uint64_t>(endPos);
    in.seekg(0, std::ios::beg);

    bool isBinary = false;
    uint32_t declaredTris = 0;
    if (fileSize >= kBinaryHeaderBytes) {
        uint8_t header[kBinaryHeaderBytes];
        in.read(reinterpret_cast<char*>(header), kBinaryHeaderBytes);
        if (in.gcount() == static_cast<std::streamsize>(kBinaryHeaderBytes)) {
            declaredTris = readU32LE(header + 80);
            const uint64_t expectedBinarySize =
                static_cast<uint64_t>(kBinaryHeaderBytes) +
                static_cast<uint64_t>(kBinaryRecordBytes) * static_cast<uint64_t>(declaredTris);
            if (expectedBinarySize == fileSize) {
                isBinary = true;
            }
        }
    }

    if (!isBinary) {
        const size_t probeLen = static_cast<size_t>(std::min<uint64_t>(fileSize, 512ULL));
        uint8_t probe[512];
        in.clear();
        in.seekg(0, std::ios::beg);
        in.read(reinterpret_cast<char*>(probe), static_cast<std::streamsize>(probeLen));
        const size_t got = static_cast<size_t>(in.gcount());
        if (got > 0 && std::memchr(probe, 0, got) != nullptr) {
            if (errorOut) {
                *errorOut = (fileSize < kBinaryHeaderBytes)
                    ? "Truncated or corrupt binary STL: file smaller than 84-byte header"
                    : ("Truncated or corrupt binary STL: file size (" + std::to_string(fileSize) +
                       " bytes) does not match declared triangle count (" + std::to_string(declaredTris) + ")");
            }
            return nullptr;
        }
    }

    std::vector<float> vertices;
    std::vector<float> faceNormals;
    BoundingBox3f bounds;
    uint64_t digest = kFnv1aOffsetBasis;
    uint64_t skippedNonFinite = 0;

    const bool ok = isBinary
        ? loadBinaryBody(in, declaredTris, vertices, faceNormals, bounds, digest, skippedNonFinite, errorOut)
        : loadAsciiBody(in, vertices, faceNormals, bounds, digest, skippedNonFinite, errorOut);

    if (!ok) {
        return nullptr;
    }

    return std::shared_ptr<const ImmutableRawMesh>(new ImmutableRawMesh(
        std::move(vertices),
        std::move(faceNormals),
        bounds,
        digest,
        isBinary,
        fileSize,
        skippedNonFinite));
}

} // namespace TubeCAD::Scan
