// tests/Unit/test_web_p0_stl_stream_ingestor.cpp
// TDD Suite 3 for Web-P0: Layer 1 StlStreamIngestor 16 MiB chunked Binary/ASCII loader + PG1_aligned.stl + negatives.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/StlStreamIngestor.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace TubeCAD::Scan;

void writeU32LE(uint8_t* dst, uint32_t v) noexcept
{
    dst[0] = static_cast<uint8_t>(v & 0xFFU);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

std::vector<uint8_t> buildDeceptiveBinaryStl(uint32_t triCount)
{
    std::vector<uint8_t> bytes(84ULL + 50ULL * static_cast<size_t>(triCount), 0U);
    const char* hdrText = "solid deceptive_binary_scan_header_testing_probe_and_stitching";
    std::memcpy(bytes.data(), hdrText, std::strlen(hdrText));
    writeU32LE(bytes.data() + 80, triCount);

    for (uint32_t i = 0; i < triCount; ++i) {
        const float fx = static_cast<float>(i % 16U) * 3.25f - 12.0f;
        const float fy = static_cast<float>(i / 16U) * 2.50f + 1.0f;
        const float fz = std::sin(static_cast<float>(i) * 0.15f) * 5.0f;
        float rec[12] = {};
        if ((i % 3U) == 0U) {
            // Zero normal forces cross-product fallback in resolveFaceNormal
            rec[0] = 0.0f; rec[1] = 0.0f; rec[2] = 0.0f;
        } else {
            rec[0] = 0.0f; rec[1] = 0.0f; rec[2] = 2.0f; // Non-unit normal gets normalized
        }
        rec[3] = fx;        rec[4] = fy;        rec[5] = fz;
        rec[6] = fx + 2.0f; rec[7] = fy + 0.5f; rec[8] = fz + 0.25f;
        rec[9] = fx + 0.5f; rec[10] = fy + 2.2f; rec[11] = fz - 0.15f;

        uint8_t* dst = bytes.data() + 84ULL + static_cast<size_t>(i) * 50ULL;
        std::memcpy(dst, rec, 48ULL);
        dst[48] = static_cast<uint8_t>(i & 0xFFU);
        dst[49] = 0x5AU;
    }
    return bytes;
}

std::string buildAsciiStlSample(bool trailingNewline)
{
    std::ostringstream oss;
    oss << "solid sample_ascii_bracket\r\n";
    for (int i = 0; i < 24; ++i) {
        const float x0 = static_cast<float>(i) * 1.5f;
        const float y0 = static_cast<float>(i % 5) * -2.25f;
        const float z0 = static_cast<float>(i) * 0.5f;
        if ((i % 2) == 0) {
            oss << "  facet normal 0.0 0.0 1.0\r\n";
        } else {
            oss << "  FACET NORMAL 0 0 0\n";
        }
        oss << "    outer loop\n";
        oss << "      vertex " << x0 << " " << y0 << " " << z0 << "\n";
        oss << "      vertex " << (x0 + 3.0f) << " " << y0 << " " << z0 << "\r\n";
        oss << "      vertex " << x0 << " " << (y0 + 4.0f) << " " << (z0 + 0.5f) << "\n";
        oss << "    endloop\n";
        oss << "  endfacet\n";
    }
    oss << "endsolid sample_ascii_bracket";
    if (trailingNewline) oss << "\n";
    return oss.str();
}

void writeFixtureBytes(const std::filesystem::path& path, const void* data, size_t len)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
    out.flush();
    assert(out.good());
}

void assertMeshesIdentical(const ImmutableRawMesh& a, const ImmutableRawMesh& b)
{
    assert(a.wasBinary() == b.wasBinary());
    assert(a.fileSizeBytes() == b.fileSizeBytes());
    assert(a.triangleCount() == b.triangleCount());
    assert(a.skippedNonFiniteTriangles() == b.skippedNonFiniteTriangles());
    assert(a.contentDigest64() == b.contentDigest64());
    assert(a.bounds().valid == b.bounds().valid);
    for (int k = 0; k < 3; ++k) {
        assert(a.bounds().min[k] == b.bounds().min[k]);
        assert(a.bounds().max[k] == b.bounds().max[k]);
    }
    assert(a.vertexFloatCount() == b.vertexFloatCount());
    assert(a.faceNormalFloatCount() == b.faceNormalFloatCount());
    assert(std::memcmp(a.vertexData(), b.vertexData(), a.vertexFloatCount() * sizeof(float)) == 0);
    assert(std::memcmp(a.faceNormalData(), b.faceNormalData(), a.faceNormalFloatCount() * sizeof(float)) == 0);
}

void streamMemoryBufferAndVerify(const uint8_t* raw,
                                 size_t totalBytes,
                                 size_t chunkBytes,
                                 const ImmutableRawMesh& refMesh,
                                 bool expectZeroRealloc)
{
    StlStreamIngestor ingestor;
    std::string err;
    assert(ingestor.begin(static_cast<uint64_t>(totalBytes), &err));

    size_t offset = 0ULL;
    while (offset < totalBytes) {
        const size_t take = std::min(chunkBytes, totalBytes - offset);
        assert(ingestor.pushChunk(raw + offset, take, &err));
        offset += take;
    }
    assert(ingestor.bytesIngested() == static_cast<uint64_t>(totalBytes));
    const float* reservedPtrBeforeFinish = ingestor.reservedVertexDataPtr();
    assert(reservedPtrBeforeFinish != nullptr);

    auto streamed = ingestor.finish(&err);
    assert(streamed != nullptr);
    // Zero-copy move proof: finish() moved m_vertices directly via fromPrevalidatedBuffers (0 RAM doubling!)
    assert(streamed->vertexData() == reservedPtrBeforeFinish);
    if (expectZeroRealloc) {
        assert(ingestor.vertexReallocCount() == 0ULL);
    }
    assertMeshesIdentical(*streamed, refMesh);
}

void testMultiChunkBinaryAndAsciiParity()
{
    std::cout << "[Web-P0 T3.1] Deceptive Binary ('solid ...') & ASCII STL across 16MiB/4096B/53B/13B/1B chunks...\n";
    const std::filesystem::path fixtureDir = std::filesystem::u8path(WEB_P0_STL_FIXTURE_DIR);

    // 1. Deceptive Binary STL: 137 triangles -> 84 + 6850 = 6934 bytes (> 512B probe, crosses 50B boundaries)
    const std::vector<uint8_t> binBytes = buildDeceptiveBinaryStl(137U);
    const auto binPath = fixtureDir / "deceptive_solid_binary.stl";
    writeFixtureBytes(binPath, binBytes.data(), binBytes.size());

    std::string refErr;
    auto refBin = ImmutableRawMesh::loadFromFile(binPath.u8string(), &refErr);
    assert(refBin && refBin->wasBinary() && refBin->triangleCount() == 137ULL);

    const size_t kChunkSizes[] = {
        StlStreamIngestor::kRecommendedChunkBytes,
        4096ULL,
        53ULL,
        13ULL, // Prime splitting 84B header, 512B probe, and every 50B triangle record!
        1ULL
    };
    for (size_t cs : kChunkSizes) {
        streamMemoryBufferAndVerify(binBytes.data(), binBytes.size(), cs, *refBin, /*expectZeroRealloc=*/true);
    }

    // 2. ASCII STL WITH trailing '\n' and WITHOUT trailing '\n'
    for (bool trailingNl : {true, false}) {
        const std::string asciiStr = buildAsciiStlSample(trailingNl);
        const auto ascPath = fixtureDir / (trailingNl ? "sample_ascii_nl.stl" : "sample_ascii_no_nl.stl");
        writeFixtureBytes(ascPath, asciiStr.data(), asciiStr.size());

        auto refAsc = ImmutableRawMesh::loadFromFile(ascPath.u8string(), &refErr);
        assert(refAsc && !refAsc->wasBinary() && refAsc->triangleCount() == 24ULL);

        for (size_t cs : kChunkSizes) {
            streamMemoryBufferAndVerify(
                reinterpret_cast<const uint8_t*>(asciiStr.data()),
                asciiStr.size(),
                cs,
                *refAsc,
                /*expectZeroRealloc=*/false);
        }
    }
}

void testRealPg1Aligned366MbStreaming()
{
    const std::filesystem::path pg1Path = std::filesystem::u8path(REPO_ROOT_DIR) / "PG1_aligned.stl";
    if (!std::filesystem::exists(pg1Path)) {
        std::cout << "[Web-P0 T3.2] PG1_aligned.stl not present at repo root; skipping optional 366.4 MB fixture.\n";
        return;
    }

    const uint64_t totalBytes = static_cast<uint64_t>(std::filesystem::file_size(pg1Path));
    std::cout << "[Web-P0 T3.2] Streaming real PG1_aligned.stl (" << totalBytes << " bytes) in 16 MiB chunks...\n";
    assert(totalBytes == 366432134ULL);

    std::ifstream in(pg1Path, std::ios::binary);
    assert(in.is_open());

    const auto wallT0 = std::chrono::steady_clock::now();
    double ingestSec = 0.0;
    StlStreamIngestor ingestor;
    std::string err;
    {
        const auto s0 = std::chrono::steady_clock::now();
        assert(ingestor.begin(totalBytes, &err));
        ingestSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count();
    }

    std::vector<uint8_t> chunkBuf(StlStreamIngestor::kRecommendedChunkBytes);
    size_t chunkCount = 0ULL;
    while (in) {
        in.read(reinterpret_cast<char*>(chunkBuf.data()), static_cast<std::streamsize>(chunkBuf.size()));
        const auto got = static_cast<size_t>(in.gcount());
        if (got == 0ULL) break;
        const auto s0 = std::chrono::steady_clock::now();
        assert(ingestor.pushChunk(chunkBuf.data(), got, &err));
        ingestSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count();
        ++chunkCount;
    }
    const size_t expectedChunks =
        static_cast<size_t>((totalBytes + StlStreamIngestor::kRecommendedChunkBytes - 1ULL) /
                            StlStreamIngestor::kRecommendedChunkBytes);
    assert(expectedChunks == 22ULL && chunkCount == expectedChunks);
    const float* reservedPtr = ingestor.reservedVertexDataPtr();
    const auto f0 = std::chrono::steady_clock::now();
    auto mesh = ingestor.finish(&err);
    ingestSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - f0).count();
    const double wallSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - wallT0).count();

    assert(mesh != nullptr);
    assert(mesh->vertexData() == reservedPtr);
    assert(ingestor.vertexReallocCount() == 0ULL);
    assert(mesh->triangleCount() == 7328641ULL);
    assert(mesh->contentDigest64() == 0xc9a5efa46480b016ULL);
    std::cout << "  -> PG1_aligned.stl ingested in " << ingestSec << " s (wall+disk=" << wallSec
              << " s, " << chunkCount << " chunks, reallocs=" << ingestor.vertexReallocCount()
              << ", digest=0x" << std::hex << mesh->contentDigest64() << std::dec << ")\n";
    assert(ingestSec < 2.0);
}

void testTruncatedTrailingBudgetAndCorruptNegatives()
{
    std::cout << "[Web-P0 T3.3] Negative controls (EOF at rem=32, trailing bytes, wasm32 budget, corrupt, NaN, >64KiB line)...\n";

    // Negative 1a: Truncated Binary STL at byte 84 + 50*9 + 32 = 566 (declared 10 tris -> expected 584 bytes, m_remBytes = 32)
    {
        const std::vector<uint8_t> tenTris = buildDeceptiveBinaryStl(10U);
        assert(tenTris.size() == 584ULL);
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(584ULL, &err));
        assert(ing.pushChunk(tenTris.data(), 84ULL + 50ULL * 9ULL + 32ULL, &err));
        auto mesh = ing.finish(&err);
        assert(mesh == nullptr);
        assert(ing.lastErrorCode() == "ERR_STL_UNEXPECTED_EOF");
    }

    // Negative 1b: Upfront trailing-byte guard rejects extra bytes BEFORE touching/reallocating m_vertices
    {
        const std::vector<uint8_t> tenTris = buildDeceptiveBinaryStl(10U);
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(tenTris.size(), &err));
        assert(ing.pushChunk(tenTris.data(), tenTris.size(), &err));
        const uint8_t extra[16] = {1, 2, 3, 4};
        assert(!ing.pushChunk(extra, sizeof(extra), &err));
        assert(ing.lastErrorCode() == "ERR_STL_TRAILING_BYTES");
        assert(ing.vertexReallocCount() == 0ULL);
    }

    // Negative 2a: Simulated wasm32 budget (maxAllowedTriangles = 25,000,000) with declaredTris = 60,000,000 -> 0 bytes allocated!
    {
        StlStreamOptions wasmOpts;
        wasmOpts.maxAllowedTriangles = 25000000ULL;
        StlStreamIngestor ing(wasmOpts);
        const uint32_t declared = 60000000U;
        const uint64_t fakeTotal = 84ULL + 50ULL * static_cast<uint64_t>(declared);
        uint8_t probe[512] = {};
        writeU32LE(probe + 80, declared);
        std::string err;
        assert(ing.begin(fakeTotal, &err));
        assert(!ing.pushChunk(probe, sizeof(probe), &err));
        assert(ing.lastErrorCode() == "ERR_STL_BUDGET_EXCEEDED");
        assert(ing.reservedVertexCapacityFloats() == 0ULL);
    }

    // Negative 2b: Extreme 32-bit overflow attempt (declaredTris = 0xFFFFFFFFU) with huge maxAllowedTriangles -> caught by size_t/2 guard!
    {
        StlStreamOptions hugeOpts;
        hugeOpts.maxAllowedTriangles = 5000000000ULL;
        StlStreamIngestor ing(hugeOpts);
        const uint32_t declared = 0xFFFFFFFFU;
        // On 64-bit size_t/2 is huge, so also verify maxAllowedTriangles < declared or 32-bit arithmetic bound:
        StlStreamOptions wasm32BoundOpts;
        wasm32BoundOpts.maxAllowedTriangles = (std::numeric_limits<uint32_t>::max() / 2U) / (9U * sizeof(float));
        StlStreamIngestor ing32(wasm32BoundOpts);
        uint8_t probe[512] = {};
        writeU32LE(probe + 80, declared);
        std::string err;
        assert(ing32.begin(84ULL + 50ULL * static_cast<uint64_t>(declared), &err));
        assert(!ing32.pushChunk(probe, sizeof(probe), &err));
        assert(ing32.lastErrorCode() == "ERR_STL_BUDGET_EXCEEDED");
        assert(ing32.reservedVertexCapacityFloats() == 0ULL);
        (void)ing;
    }

    // Negative 2c: ASCII STL exceeding maxAllowedTriangles MUST also fail with ERR_STL_BUDGET_EXCEEDED
    {
        StlStreamOptions asciiCapOpts;
        asciiCapOpts.maxAllowedTriangles = 5ULL;
        StlStreamIngestor ingAsc(asciiCapOpts);
        const std::string ascii24 = buildAsciiStlSample(true); // 24 triangles > 5
        std::string err;
        assert(ingAsc.begin(ascii24.size(), &err));
        const bool chunkOk = ingAsc.pushChunk(
            reinterpret_cast<const uint8_t*>(ascii24.data()), ascii24.size(), &err);
        const auto mesh = chunkOk ? ingAsc.finish(&err) : nullptr;
        assert(!chunkOk && mesh == nullptr);
        assert(ingAsc.lastErrorCode() == "ERR_STL_BUDGET_EXCEEDED");
        assert(ingAsc.parsedTriangleCount() <= 5ULL);
    }

    // Negative 3a: Corrupt binary with NUL bytes and mismatched total byte length
    {
        std::vector<uint8_t> corrupt(210U, 0U);
        writeU32LE(corrupt.data() + 80, 99U); // 84 + 50*99 != 210, contains NUL bytes
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(corrupt.size(), &err));
        assert(!ing.pushChunk(corrupt.data(), corrupt.size(), &err));
        assert(ing.lastErrorCode() == "ERR_STL_CORRUPT_BINARY");
        assert(ing.reservedVertexCapacityFloats() == 0ULL);
    }

    // Negative 3b: Zero-triangle binary STL (84 bytes, declaredTris = 0)
    {
        std::vector<uint8_t> zeroBin(84U, ' ');
        writeU32LE(zeroBin.data() + 80, 0U);
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(zeroBin.size(), &err));
        assert(!ing.pushChunk(zeroBin.data(), zeroBin.size(), &err));
        assert(ing.lastErrorCode() == "ERR_STL_ZERO_TRIANGLES");
    }

    // Negative 3c: Binary STL where all vertices are NaN/Inf -> ERR_STL_NO_FINITE_TRIANGLES
    {
        std::vector<uint8_t> nanBin = buildDeceptiveBinaryStl(2U);
        const float nanVal = std::numeric_limits<float>::quiet_NaN();
        const float infVal = std::numeric_limits<float>::infinity();
        std::memcpy(nanBin.data() + 84 + 12, &nanVal, sizeof(float));
        std::memcpy(nanBin.data() + 84 + 50 + 12, &infVal, sizeof(float));
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(nanBin.size(), &err));
        assert(ing.pushChunk(nanBin.data(), nanBin.size(), &err));
        assert(ing.finish(&err) == nullptr);
        assert(ing.lastErrorCode() == "ERR_STL_NO_FINITE_TRIANGLES");
    }

    // Negative 3d: Garbage ASCII line > 64 KiB without '\n' -> ERR_STL_LINE_OVERFLOW
    {
        std::string longGarbage = "solid runaway_line\nfacet normal 0 0 1\n";
        longGarbage.append(70000ULL, 'X');
        StlStreamIngestor ing;
        std::string err;
        assert(ing.begin(longGarbage.size(), &err));
        // Push in 4096-byte slices to test cross-chunk line accumulation overflow
        size_t off = 0ULL;
        bool rejected = false;
        while (off < longGarbage.size()) {
            const size_t n = std::min<size_t>(4096ULL, longGarbage.size() - off);
            if (!ing.pushChunk(reinterpret_cast<const uint8_t*>(longGarbage.data() + off), n, &err)) {
                rejected = true;
                break;
            }
            off += n;
        }
        assert(rejected);
        assert(ing.lastErrorCode() == "ERR_STL_LINE_OVERFLOW");
    }

    // Negative 3e: ASCII STL exceeding maxAllowedTriangles budget -> ERR_STL_BUDGET_EXCEEDED + freed buffers
    {
        StlStreamOptions ascBudgetOpts;
        ascBudgetOpts.maxAllowedTriangles = 10ULL;
        StlStreamIngestor ing(ascBudgetOpts);
        const std::string asc24 = buildAsciiStlSample(true); // 24 triangles > 10 budget
        std::string err;
        assert(ing.begin(asc24.size(), &err));
        assert(!ing.pushChunk(reinterpret_cast<const uint8_t*>(asc24.data()), asc24.size(), &err));
        assert(ing.lastErrorCode() == "ERR_STL_BUDGET_EXCEEDED");
        assert(ing.reservedVertexCapacityFloats() == 0ULL);
    }
}

} // namespace

int main()
{
    testMultiChunkBinaryAndAsciiParity();
    testRealPg1Aligned366MbStreaming();
    testTruncatedTrailingBudgetAndCorruptNegatives();
    std::cout << "All WebP0StlStreamIngestorTest assertions PASSED!\n";
    return 0;
}
