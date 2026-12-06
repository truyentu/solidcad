// tests/Unit/test_scan_raw_vs_lod_isolation.cpp
// TDD verification for B3-T2: Layer-1 ImmutableRawMesh + GridLodBuilder + StlLoader isolation (SC-G0-03).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/GridLodBuilder.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include "viewer/VtkStlLoader.h"

#include <QString>
#include <vtkPolyData.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using TubeCAD::Scan::DisplayLodMesh;
using TubeCAD::Scan::GridLodBuilder;
using TubeCAD::Scan::ImmutableRawMesh;

struct TempDirGuard {
    fs::path path;
    explicit TempDirGuard(const std::string& suffix)
    {
        path = fs::temp_directory_path() / ("tubecad_scan_test_" + suffix);
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDirGuard()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeBinaryTriRecord(std::vector<uint8_t>& buf,
                          const float n[3],
                          const float v0[3],
                          const float v1[3],
                          const float v2[3])
{
    uint8_t rec[50] = {};
    std::memcpy(rec + 0, n, 12);
    std::memcpy(rec + 12, v0, 12);
    std::memcpy(rec + 24, v1, 12);
    std::memcpy(rec + 36, v2, 12);
    buf.insert(buf.end(), rec, rec + 50);
}

void writeBinaryStlFile(const fs::path& filePath,
                        const std::string& headerText,
                        uint32_t triCount,
                        const std::vector<uint8_t>& body)
{
    uint8_t header[84] = {};
    const size_t copyLen = std::min<size_t>(headerText.size(), 80);
    std::memcpy(header, headerText.data(), copyLen);
    header[80] = static_cast<uint8_t>(triCount & 0xFFU);
    header[81] = static_cast<uint8_t>((triCount >> 8) & 0xFFU);
    header[82] = static_cast<uint8_t>((triCount >> 16) & 0xFFU);
    header[83] = static_cast<uint8_t>((triCount >> 24) & 0xFFU);

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(reinterpret_cast<const char*>(header), 84);
    out.write(reinterpret_cast<const char*>(body.data()), static_cast<std::streamsize>(body.size()));
    assert(out.good());
}

void testBinaryAsciiAndSolidHeaderBinary(const fs::path& dir)
{
    std::cout << "[1/4] Testing Binary STL, ASCII STL, 'solid'-header binary STL, and NaN filtering...\n";

    // 1a. Binary STL (2 triangles forming a 10 x 20 quad at Z=5)
    const float n[3] = {0.0f, 0.0f, 1.0f};
    const float a[3] = {0.0f, 0.0f, 5.0f};
    const float b[3] = {10.0f, 0.0f, 5.0f};
    const float c[3] = {10.0f, 20.0f, 5.0f};
    const float d[3] = {0.0f, 20.0f, 5.0f};

    std::vector<uint8_t> body;
    writeBinaryTriRecord(body, n, a, b, c);
    writeBinaryTriRecord(body, n, a, c, d);

    const fs::path binPath = dir / "quad_binary.stl";
    writeBinaryStlFile(binPath, "TubeCAD synthetic binary", 2, body);

    std::string err;
    auto binMesh = ImmutableRawMesh::loadFromFile(binPath.u8string(), &err);
    assert(binMesh != nullptr && err.empty());
    assert(binMesh->wasBinary());
    assert(binMesh->triangleCount() == 2);
    assert(binMesh->bounds().valid);
    assert(std::abs(binMesh->bounds().min[0] - 0.0f) < 1e-5f);
    assert(std::abs(binMesh->bounds().max[0] - 10.0f) < 1e-5f);
    assert(std::abs(binMesh->bounds().max[1] - 20.0f) < 1e-5f);
    assert(std::abs(binMesh->bounds().min[2] - 5.0f) < 1e-5f);
    assert(binMesh->contentDigest64() == ImmutableRawMesh::computeDigest64(binMesh->vertices()));

    // 1b. Binary STL whose 80-byte header starts with "solid " (classic real-world edge case!)
    const fs::path solidBinPath = dir / "solid_header_binary.stl";
    writeBinaryStlFile(solidBinPath, "solid mislabelled_binary_stl_from_scanner", 2, body);

    auto solidBinMesh = ImmutableRawMesh::loadFromFile(solidBinPath.u8string(), &err);
    assert(solidBinMesh != nullptr && err.empty());
    assert(solidBinMesh->wasBinary());
    assert(solidBinMesh->triangleCount() == 2);
    assert(solidBinMesh->contentDigest64() == binMesh->contentDigest64());

    // 1c. ASCII STL with exact same 2 triangles
    const fs::path asciiPath = dir / "quad_ascii.stl";
    {
        std::ofstream out(asciiPath, std::ios::trunc);
        out << "solid quad\n"
            << "  facet normal 0 0 1\n"
            << "    outer loop\n"
            << "      vertex 0 0 5\n"
            << "      vertex 10 0 5\n"
            << "      vertex 10 20 5\n"
            << "    endloop\n"
            << "  endfacet\n"
            << "  facet normal 0 0 1\n"
            << "    outer loop\n"
            << "      vertex 0 0 5\n"
            << "      vertex 10 20 5\n"
            << "      vertex 0 20 5\n"
            << "    endloop\n"
            << "  endfacet\n"
            << "endsolid quad\n";
    }
    auto asciiMesh = ImmutableRawMesh::loadFromFile(asciiPath.u8string(), &err);
    assert(asciiMesh != nullptr && err.empty());
    assert(!asciiMesh->wasBinary());
    assert(asciiMesh->triangleCount() == 2);
    assert(asciiMesh->contentDigest64() == binMesh->contentDigest64());

    // 1d. Non-finite triangle skipped cleanly without corrupting bounds
    std::vector<uint8_t> dirtyBody = body;
    const float badV[3] = {std::numeric_limits<float>::quiet_NaN(), 1.0f, 2.0f};
    writeBinaryTriRecord(dirtyBody, n, badV, b, c);
    const fs::path dirtyPath = dir / "with_nan.stl";
    writeBinaryStlFile(dirtyPath, "NaN test", 3, dirtyBody);

    auto cleanMesh = ImmutableRawMesh::loadFromFile(dirtyPath.u8string(), &err);
    assert(cleanMesh != nullptr);
    assert(cleanMesh->triangleCount() == 2);
    assert(cleanMesh->skippedNonFiniteTriangles() == 1);
    assert(cleanMesh->contentDigest64() == binMesh->contentDigest64());

    // 1e. Truncated binary STL returns clear binary truncation error (never falls into ASCII parser)
    const fs::path truncPath = dir / "truncated_binary.stl";
    writeBinaryStlFile(truncPath, "Truncated binary header", 10, body); // declares 10 tris, only 2 written
    auto truncMesh = ImmutableRawMesh::loadFromFile(truncPath.u8string(), &err);
    assert(truncMesh == nullptr);
    assert(err.find("binary") != std::string::npos || err.find("Truncated") != std::string::npos);

    // 1f. fromTriangleSoup filters non-finite triangles and normalizes raw normals
    std::vector<float> soupVerts = {
        0.0f, 0.0f, 0.0f,  10.0f, 0.0f, 0.0f,  0.0f, 10.0f, 0.0f,
        std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f,  1.0f, 0.0f, 0.0f,  0.0f, 1.0f, 0.0f
    };
    std::vector<float> soupNormals = {0.0f, 0.0f, 5.0f,  0.0f, 0.0f, 1.0f};
    auto soupMesh = ImmutableRawMesh::fromTriangleSoup(soupVerts, soupNormals);
    assert(soupMesh != nullptr);
    assert(soupMesh->triangleCount() == 1);
    assert(soupMesh->skippedNonFiniteTriangles() == 1);
    assert(std::abs(soupMesh->faceNormals()[2] - 1.0f) <= 1e-5f);

    std::cout << "  PASS: Binary, ASCII, 'solid'-header binary, truncation, and NaN filtering verified.\n";
}

fs::path generate500kSyntheticBinaryStl(const fs::path& dir)
{
    // 500 x 500 grid = 250,000 quads = 500,000 triangles on a curved sheet [0..500] x [0..500]
    constexpr int kGrid = 500;
    constexpr uint32_t kTris = static_cast<uint32_t>(kGrid * kGrid * 2);
    const fs::path stlPath = dir / "synthetic_500k.stl";

    std::vector<uint8_t> body;
    body.reserve(static_cast<size_t>(kTris) * 50ULL);

    auto makeZ = [](int ix, int iy) -> float {
        return 25.0f * std::sin(static_cast<float>(ix) * 0.025f) *
               std::cos(static_cast<float>(iy) * 0.025f);
    };

    const float zeroN[3] = {0.0f, 0.0f, 1.0f};
    for (int iy = 0; iy < kGrid; ++iy) {
        const float y0 = static_cast<float>(iy);
        const float y1 = static_cast<float>(iy + 1);
        for (int ix = 0; ix < kGrid; ++ix) {
            const float x0 = static_cast<float>(ix);
            const float x1 = static_cast<float>(ix + 1);
            const float v00[3] = {x0, y0, makeZ(ix, iy)};
            const float v10[3] = {x1, y0, makeZ(ix + 1, iy)};
            const float v11[3] = {x1, y1, makeZ(ix + 1, iy + 1)};
            const float v01[3] = {x0, y1, makeZ(ix, iy + 1)};
            writeBinaryTriRecord(body, zeroN, v00, v10, v11);
            writeBinaryTriRecord(body, zeroN, v00, v11, v01);
        }
    }

    writeBinaryStlFile(stlPath, "TubeCAD 500k curved sheet benchmark", kTris, body);
    return stlPath;
}

void test500kRawVsLodIsolationAndSpeed(const fs::path& stl500kPath)
{
    std::cout << "[2/4] Testing 500,000-triangle load + GridLodBuilder (target=40k) raw immutability & <2.0s speed...\n";

    const auto t0 = std::chrono::steady_clock::now();
    std::string err;
    auto raw = ImmutableRawMesh::loadFromFile(stl500kPath.u8string(), &err);
    const auto t1 = std::chrono::steady_clock::now();
    assert(raw != nullptr && err.empty());
    assert(raw->triangleCount() == 500000ULL);
    assert(raw->wasBinary());

    const uint64_t digestBefore = raw->contentDigest64();
    assert(digestBefore == ImmutableRawMesh::computeDigest64(raw->vertices()));

    // Snapshot 16 spread-out raw vertices before LOD build
    const size_t totalFloats = raw->vertices().size();
    std::vector<size_t> probeOffsets;
    std::vector<float> probeValues;
    for (size_t k = 0; k < 16; ++k) {
        const size_t idx = (k * (totalFloats / 16)) - ((k * (totalFloats / 16)) % 3);
        probeOffsets.push_back(idx);
        probeValues.push_back(raw->vertices()[idx]);
        probeValues.push_back(raw->vertices()[idx + 1]);
        probeValues.push_back(raw->vertices()[idx + 2]);
    }

    const DisplayLodMesh lod = GridLodBuilder::build(*raw, 40000U);
    const auto t2 = std::chrono::steady_clock::now();

    const double loadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double lodMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    const double totalMs = loadMs + lodMs;

    std::cout << "  500k synthetic: rawLoad=" << std::fixed << std::setprecision(1) << loadMs
              << " ms, lodBuild=" << lodMs << " ms, total=" << totalMs
              << " ms, lodTris=" << lod.lodTriangleCount << ", cellMm=" << lod.cellSizeMm << "\n";

    assert(lod.wasDecimated);
    assert(lod.sourceTriangleCount == 500000ULL);
    assert(lod.lodTriangleCount > 0ULL && lod.lodTriangleCount <= 120000ULL);
    assert(lod.indices.size() == lod.lodTriangleCount * 3ULL);
    assert(totalMs < 2000.0);

    // Every LOD vertex must be finite and inside raw.bounds()
    const auto& rb = raw->bounds();
    for (size_t i = 0; i < lod.vertices.size(); i += 3) {
        const float x = lod.vertices[i];
        const float y = lod.vertices[i + 1];
        const float z = lod.vertices[i + 2];
        assert(std::isfinite(x) && std::isfinite(y) && std::isfinite(z));
        assert(x >= rb.min[0] - 1e-4f && x <= rb.max[0] + 1e-4f);
        assert(y >= rb.min[1] - 1e-4f && y <= rb.max[1] + 1e-4f);
        assert(z >= rb.min[2] - 1e-4f && z <= rb.max[2] + 1e-4f);
    }

    // Raw mesh digest & sample coordinates must be 100% unchanged!
    assert(raw->contentDigest64() == digestBefore);
    assert(ImmutableRawMesh::computeDigest64(raw->vertices()) == digestBefore);
    for (size_t k = 0; k < 16; ++k) {
        const size_t idx = probeOffsets[k];
        assert(raw->vertices()[idx] == probeValues[k * 3 + 0]);
        assert(raw->vertices()[idx + 1] == probeValues[k * 3 + 1]);
        assert(raw->vertices()[idx + 2] == probeValues[k * 3 + 2]);
    }
    std::cout << "  PASS: Raw mesh 100% immutable and LOD built within <2.0s budget.\n";
}

void testStlLoaderRawVsDisplayIsolation(const fs::path& stl500kPath, const fs::path& smallStlPath)
{
    std::cout << "[3/4] Testing StlLoader::loadSyncEx rawMesh isolation vs decimated VTK display LOD...\n";

    StlLoader loader;
    StlLoader::LoadOptions opts;
    opts.enableDecimation = true;
    opts.decimationThreshold = 100000;
    opts.targetDisplayTriangles = 40000;
    opts.computeNormals = true;

    const auto res = loader.loadSyncEx(QString::fromUtf8(stl500kPath.u8string().c_str()), opts);
    assert(res.rawMesh != nullptr);
    assert(res.rawMesh->triangleCount() == 500000ULL);
    assert(res.originalTriangles == 500000LL);
    assert(res.wasDecimated);
    assert(res.originalData == nullptr); // Must NEVER alias decimated LOD onto originalData!
    assert(res.data != nullptr);
    assert(res.displayTriangles > 0LL && res.displayTriangles <= 120000LL);
    assert(res.displayTriangles == res.data->GetNumberOfPolys());
    assert(res.rawMesh->contentDigest64() == ImmutableRawMesh::computeDigest64(res.rawMesh->vertices()));

    // Small file below threshold -> pass-through without decimation
    const auto smallRes = loader.loadSyncEx(QString::fromUtf8(smallStlPath.u8string().c_str()), opts);
    assert(smallRes.rawMesh != nullptr);
    assert(!smallRes.wasDecimated);
    assert(smallRes.originalTriangles == 2LL);
    assert(smallRes.displayTriangles == 2LL);
    assert(smallRes.data != nullptr && smallRes.data->GetNumberOfPolys() == 2LL);

    std::cout << "  PASS: StlLoader preserves full-res rawMesh separately from decimated VTK display LOD.\n";
}

int runRealStlBenchmark(const std::string& stlPath)
{
    std::cout << "=== Real STL Benchmark: " << stlPath << " ===\n";
    const auto t0 = std::chrono::steady_clock::now();
    std::string err;
    auto raw = ImmutableRawMesh::loadFromFile(stlPath, &err);
    const auto t1 = std::chrono::steady_clock::now();
    if (!raw) {
        std::cerr << "FAIL: Could not load benchmark STL: " << err << "\n";
        return 1;
    }

    const uint64_t digestBefore = raw->contentDigest64();
    const DisplayLodMesh lod = GridLodBuilder::build(*raw, 400000U);
    const auto t2 = std::chrono::steady_clock::now();

    const uint64_t digestAfter = ImmutableRawMesh::computeDigest64(raw->vertices());
    assert(raw->contentDigest64() == digestBefore);
    assert(digestAfter == digestBefore);
    assert(lod.lodTriangleCount > 0ULL && lod.lodTriangleCount <= 450000ULL);

    const auto& rb = raw->bounds();
    for (size_t i = 0; i < lod.vertices.size(); i += 3) {
        assert(std::isfinite(lod.vertices[i]) && std::isfinite(lod.vertices[i + 1]) && std::isfinite(lod.vertices[i + 2]));
        assert(lod.vertices[i] >= rb.min[0] - 1e-3f && lod.vertices[i] <= rb.max[0] + 1e-3f);
        assert(lod.vertices[i + 1] >= rb.min[1] - 1e-3f && lod.vertices[i + 1] <= rb.max[1] + 1e-3f);
        assert(lod.vertices[i + 2] >= rb.min[2] - 1e-3f && lod.vertices[i + 2] <= rb.max[2] + 1e-3f);
    }

    const double loadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double lodMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::cout << "  File size:      " << std::fixed << std::setprecision(2)
              << (static_cast<double>(raw->fileSizeBytes()) / (1024.0 * 1024.0)) << " MB\n"
              << "  Raw triangles:  " << raw->triangleCount() << "\n"
              << "  LOD triangles:  " << lod.lodTriangleCount << " (cellSize=" << lod.cellSizeMm << " mm)\n"
              << "  Raw load time:  " << std::setprecision(1) << loadMs << " ms\n"
              << "  LOD build time: " << lodMs << " ms\n"
              << "  Total time:     " << (loadMs + lodMs) << " ms\n"
              << "  Raw digest64:   0x" << std::hex << digestBefore << std::dec << " (UNCHANGED)\n";
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc >= 3 && std::string(argv[1]) == "--bench-stl") {
        return runRealStlBenchmark(argv[2]);
    }

    TempDirGuard tmp("b3t2");
    testBinaryAsciiAndSolidHeaderBinary(tmp.path);
    const fs::path stl500k = generate500kSyntheticBinaryStl(tmp.path);
    test500kRawVsLodIsolationAndSpeed(stl500k);
    testStlLoaderRawVsDisplayIsolation(stl500k, tmp.path / "quad_binary.stl");
    std::cout << "[4/4] ALL ScanRawVsLodIsolationTest CHECKS PASSED!\n";
    return 0;
}
