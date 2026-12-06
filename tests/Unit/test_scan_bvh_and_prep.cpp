// tests/Unit/test_scan_bvh_and_prep.cpp
// Headless Layer-1 TDD for ScanBvh, ScanTransform, SmartStlInspector, and ScanPrepOps.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrepOps.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/Scan/SmartStlInspector.h>

#include <Eigen/Geometry>

#include <algorithm>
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
using namespace TubeCAD::Scan;
constexpr double kPi = 3.14159265358979323846;

struct TempDirGuard {
    fs::path path;
    explicit TempDirGuard(const std::string& suffix)
    {
        path = fs::temp_directory_path() / ("tubecad_b5_t12_" + suffix);
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDirGuard() { std::error_code ec; fs::remove_all(path, ec); }
};

void pushTri(std::vector<float>& v, const Eigen::Vector3f& a, const Eigen::Vector3f& b, const Eigen::Vector3f& c)
{
    v.insert(v.end(), {a.x(), a.y(), a.z(), b.x(), b.y(), b.z(), c.x(), c.y(), c.z()});
}

void appendBox(std::vector<float>& verts, const Eigen::Vector3f& lo, const Eigen::Vector3f& hi)
{
    const Eigen::Vector3f p[8] = {
        {lo.x(), lo.y(), lo.z()}, {hi.x(), lo.y(), lo.z()}, {hi.x(), hi.y(), lo.z()}, {lo.x(), hi.y(), lo.z()},
        {lo.x(), lo.y(), hi.z()}, {hi.x(), lo.y(), hi.z()}, {hi.x(), hi.y(), hi.z()}, {lo.x(), hi.y(), hi.z()}
    };
    const int f[12][3] = {
        {0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
        {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}
    };
    for (const auto& tri : f) pushTri(verts, p[tri[0]], p[tri[1]], p[tri[2]]);
}

void appendClosedCylinder(std::vector<float>& verts, float r, float z0, float z1, int nRad, int nH)
{
    auto pt = [&](int i, int j) {
        const double a = 2.0 * kPi * static_cast<double>(i % nRad) / static_cast<double>(nRad);
        const float z = z0 + (z1 - z0) * (static_cast<float>(j) / static_cast<float>(nH));
        return Eigen::Vector3f(r * static_cast<float>(std::cos(a)), r * static_cast<float>(std::sin(a)), z);
    };
    for (int j = 0; j < nH; ++j) {
        for (int i = 0; i < nRad; ++i) {
            pushTri(verts, pt(i, j), pt(i + 1, j), pt(i + 1, j + 1));
            pushTri(verts, pt(i, j), pt(i + 1, j + 1), pt(i, j + 1));
        }
    }
    const Eigen::Vector3f bot(0.0f, 0.0f, z0), top(0.0f, 0.0f, z1);
    for (int i = 0; i < nRad; ++i) {
        pushTri(verts, bot, pt(i + 1, 0), pt(i, 0));
        pushTri(verts, top, pt(i, nH), pt(i + 1, nH));
    }
}

bool bruteForceRaycast(const ImmutableRawMesh& mesh, const Eigen::Vector3d& o, const Eigen::Vector3d& d,
                       double& outT, Eigen::Vector3d& outPos)
{
    const float* verts = mesh.vertices().data();
    double bestT = std::numeric_limits<double>::infinity();
    bool hit = false;
    for (uint64_t t = 0; t < mesh.triangleCount(); ++t) {
        const float* p = verts + t * 9ULL;
        const Eigen::Vector3d v0(p[0], p[1], p[2]);
        const Eigen::Vector3d e1(double(p[3]) - p[0], double(p[4]) - p[1], double(p[5]) - p[2]);
        const Eigen::Vector3d e2(double(p[6]) - p[0], double(p[7]) - p[1], double(p[8]) - p[2]);
        const Eigen::Vector3d pvec = d.cross(e2);
        const double det = e1.dot(pvec);
        if (std::abs(det) < 1e-12) continue;
        const double inv = 1.0 / det;
        const Eigen::Vector3d tvec = o - v0;
        const double u = tvec.dot(pvec) * inv;
        if (!(u >= -1e-9 && u <= 1.0 + 1e-9)) continue;
        const Eigen::Vector3d qvec = tvec.cross(e1);
        const double v = d.dot(qvec) * inv;
        if (!(v >= -1e-9 && (u + v) <= 1.0 + 1e-9)) continue;
        const double dist = e2.dot(qvec) * inv;
        if (dist >= 1e-9 && dist < bestT) { bestT = dist; hit = true; }
    }
    if (hit) { outT = bestT; outPos = o + d * bestT; }
    return hit;
}

double bruteForceClosestDist(const ImmutableRawMesh& mesh, const Eigen::Vector3d& q)
{
    const float* verts = mesh.vertices().data();
    double bestSq = std::numeric_limits<double>::infinity();
    for (uint64_t t = 0; t < mesh.triangleCount(); ++t) {
        const float* p = verts + t * 9ULL;
        const Eigen::Vector3d a(p[0], p[1], p[2]), b(p[3], p[4], p[5]), c(p[6], p[7], p[8]);
        const Eigen::Vector3d ab = b - a, ac = c - a, ap = q - a;
        const double d1 = ab.dot(ap), d2 = ac.dot(ap);
        Eigen::Vector3d cp;
        if (d1 <= 0.0 && d2 <= 0.0) { cp = a; }
        else {
            const Eigen::Vector3d bp = q - b;
            const double d3 = ab.dot(bp), d4 = ac.dot(bp), vc = d1 * d4 - d3 * d2;
            if (d3 >= 0.0 && d4 <= d3) cp = b;
            else if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) cp = a + (d1 / (d1 - d3)) * ab;
            else {
                const Eigen::Vector3d cv = q - c;
                const double d5 = ab.dot(cv), d6 = ac.dot(cv);
                const double vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
                if (d6 >= 0.0 && d5 <= d6) cp = c;
                else if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) cp = a + (d2 / (d2 - d6)) * ac;
                else if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0)
                    cp = b + ((d4 - d3) / ((d4 - d3) + (d5 - d6))) * (c - b);
                else cp = a + ab * (vb / (va + vb + vc)) + ac * (vc / (va + vb + vc));
            }
        }
        bestSq = std::min(bestSq, (cp - q).squaredNorm());
    }
    return std::sqrt(bestSq);
}

void writeBinaryStl(const fs::path& filePath, const std::vector<float>& verts, uint32_t headerOverride = 0)
{
    const uint32_t triCount = static_cast<uint32_t>(verts.size() / 9ULL);
    const uint32_t hdrTris = (headerOverride > 0U) ? headerOverride : triCount;
    uint8_t header[84] = {};
    std::memcpy(header, "TubeCAD B5 Inspector Test", 25);
    header[80] = static_cast<uint8_t>(hdrTris & 0xFFU);
    header[81] = static_cast<uint8_t>((hdrTris >> 8) & 0xFFU);
    header[82] = static_cast<uint8_t>((hdrTris >> 16) & 0xFFU);
    header[83] = static_cast<uint8_t>((hdrTris >> 24) & 0xFFU);
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    assert(out.is_open());
    out.write(reinterpret_cast<const char*>(header), 84);
    for (uint32_t t = 0; t < triCount; ++t) {
        uint8_t rec[50] = {};
        std::memcpy(rec + 12, verts.data() + static_cast<size_t>(t) * 9ULL, 36);
        out.write(reinterpret_cast<const char*>(rec), 50);
    }
    assert(out.good());
}

void testBvhQueriesAndAntiBleed()
{
    std::cout << "[1/5] Testing ScanBvh 200-ray accuracy, anti-bleed, spatial queries & degenerate fallback...\n";
    std::vector<float> verts;
    appendClosedCylinder(verts, 40.0f, 0.0f, 120.0f, 32, 12);
    appendBox(verts, {60.0f, -15.0f, 20.0f}, {90.0f, 15.0f, 80.0f});
    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    assert(mesh != nullptr);
    const uint64_t digestBefore = mesh->contentDigest64();
    auto bvh = ScanBvh::build(mesh);
    assert(bvh != nullptr && !bvh->empty() && bvh->triangleCount() == mesh->triangleCount());

    const auto t0 = std::chrono::steady_clock::now();
    int hitCount = 0;
    for (int i = 0; i < 200; ++i) {
        const double th = 2.0 * kPi * (static_cast<double>(i) * 0.61803398875);
        const double z = -20.0 + 160.0 * (static_cast<double>(i) / 199.0);
        const Eigen::Vector3d origin(180.0 * std::cos(th), 180.0 * std::sin(th), z);
        const Eigen::Vector3d dir = (Eigen::Vector3d((i % 5 == 0) ? 75.0 : 0.0, 0.0, z * 0.8 + 10.0) - origin).normalized();
        RayHit h; double bt = 0.0; Eigen::Vector3d bp;
        const bool okBvh = bvh->raycast(origin, dir, h);
        const bool okBrute = bruteForceRaycast(*mesh, origin, dir, bt, bp);
        assert(okBvh == okBrute);
        if (okBvh) {
            ++hitCount;
            assert(std::abs(h.t - bt) <= 1e-5 && (h.position - bp).norm() <= 1e-5);
        }
    }
    const double rayMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    assert(hitCount > 100 && (rayMs / 200.0) < 0.1);

    // Anti-bleed front-facing check: back-facing wall at z=12 in front of front-facing wall at z=10
    std::vector<float> sheet;
    pushTri(sheet, {-10.0f, -10.0f, 12.0f}, {-10.0f, 10.0f, 12.0f}, {10.0f, 10.0f, 12.0f});
    pushTri(sheet, {-10.0f, -10.0f, 10.0f}, {10.0f, 10.0f, 10.0f}, {-10.0f, 10.0f, 10.0f});
    auto sheetBvh = ScanBvh::build(ImmutableRawMesh::fromTriangleSoup(sheet, {}));
    RayHit hAll, hFront;
    assert(sheetBvh->raycast({-2.0, 2.0, 50.0}, {0.0, 0.0, -1.0}, hAll) && std::abs(hAll.position.z() - 12.0) <= 1e-5);
    QueryFilter ff; ff.frontFacingOnly = true; ff.minFacingCos = 0.258819;
    assert(sheetBvh->raycast({-2.0, 2.0, 50.0}, {0.0, 0.0, -1.0}, hFront, &ff) && std::abs(hFront.position.z() - 10.0) <= 1e-5);

    // queryBox, queryRadius, queryPlane, closestPoint
    BoundingBox3f qBox{{55.0f, -20.0f, 15.0f}, {95.0f, 20.0f, 85.0f}, true};
    std::vector<uint32_t> boxTris, radTris, planeTris, brutePlane;
    bvh->queryBox(qBox, boxTris); assert(boxTris.size() == 12ULL);
    bvh->queryRadius({75.0, 0.0, 50.0}, 32.0, radTris); assert(radTris.size() == 12ULL);
    bvh->queryPlane({0.0, 0.0, 60.0}, {0.0, 0.0, 1.0}, planeTris);
    const float* rv = mesh->vertices().data();
    for (uint32_t t = 0; t < static_cast<uint32_t>(mesh->triangleCount()); ++t) {
        const float* v = rv + static_cast<size_t>(t) * 9ULL;
        if (std::min({v[2], v[5], v[8]}) <= 60.0f + 1e-5f && std::max({v[2], v[5], v[8]}) >= 60.0f - 1e-5f)
            brutePlane.push_back(t);
    }
    std::sort(planeTris.begin(), planeTris.end());
    std::sort(brutePlane.begin(), brutePlane.end());
    assert(planeTris == brutePlane && !planeTris.empty());

    for (int k = 0; k < 25; ++k) {
        const Eigen::Vector3d q(-60.0 + k * 7.0, -50.0 + (k % 5) * 25.0, -10.0 + k * 5.5);
        ClosestPointHit cp;
        assert(bvh->closestPoint(q, cp) && std::abs(cp.distance - bruteForceClosestDist(*mesh, q)) <= 1e-5);
    }
    ClosestPointHit capped;
    assert(!bvh->closestPoint({500.0, 500.0, 500.0}, capped, 5.0));

    // Degenerate coincident triangles fallback
    std::vector<float> degen;
    for (int i = 0; i < 64; ++i) pushTri(degen, {1.0f, 2.0f, 3.0f}, {2.0f, 2.0f, 3.0f}, {1.0f, 3.0f, 3.0f});
    auto degenBvh = ScanBvh::build(ImmutableRawMesh::fromTriangleSoup(degen, {}));
    assert(degenBvh != nullptr && !degenBvh->empty() && mesh->contentDigest64() == digestBefore);

    // Metric tiny triangle raycast (1e-4 m) with non-unit ray direction
    std::vector<float> tinyTri;
    pushTri(tinyTri, {0.0f, 0.0f, 0.0f}, {1e-4f, 0.0f, 0.0f}, {0.0f, 1e-4f, 0.0f});
    auto tinyBvh = ScanBvh::build(ImmutableRawMesh::fromTriangleSoup(tinyTri, {}));
    RayHit tinyHit;
    const Eigen::Vector3d tinyOrig(2e-5, 2e-5, 1.0);
    const Eigen::Vector3d tinyDir(0.0, 0.0, -2.0);
    assert(tinyBvh->raycast(tinyOrig, tinyDir, tinyHit));
    assert(std::abs(tinyHit.position.z()) <= 1e-9 && std::abs(tinyHit.t - 0.5) <= 1e-9);
    assert(((tinyOrig + tinyDir * tinyHit.t) - tinyHit.position).norm() <= 1e-9);

    // closestPoint with cropBox must reject triangle closest points falling outside cropBox
    std::vector<float> bigTri;
    pushTri(bigTri, {0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, {0.0f, 100.0f, 0.0f});
    auto bigBvh = ScanBvh::build(ImmutableRawMesh::fromTriangleSoup(bigTri, {}));
    BoundingBox3f partialCrop{{0.0f, 0.0f, -1.0f}, {10.0f, 10.0f, 1.0f}, true};
    QueryFilter cropFilter;
    cropFilter.cropBox = &partialCrop;
    ClosestPointHit cpOut, cpIn;
    assert(!bigBvh->closestPoint({80.0, 5.0, 1.0}, cpOut, std::numeric_limits<double>::infinity(), &cropFilter));
    assert(bigBvh->closestPoint({5.0, 2.0, 1.0}, cpIn, std::numeric_limits<double>::infinity(), &cropFilter));
    assert(std::abs(cpIn.distance - 1.0) <= 1e-6);

    std::cout << "  PASS: 200-ray BVH (" << std::fixed << std::setprecision(4) << (rayMs / 200.0)
              << " ms/ray), anti-bleed, spatial queries, metric raycast & crop closestPoint verified.\n";
}

void testSmartStlInspector(const fs::path& dir)
{
    std::cout << "[2/5] Testing SmartStlInspector unit heuristics & truncation guard...\n";
    std::vector<float> mmBox, mBox, inBox;
    appendBox(mmBox, {0.0f, 0.0f, 0.0f}, {200.0f, 100.0f, 50.0f});
    appendBox(mBox, {0.0f, 0.0f, 0.0f}, {1.8f, 0.8f, 0.5f});
    appendBox(inBox, {0.0f, 0.0f, 0.0f}, {40.0f, 20.0f, 10.0f});

    const fs::path pMm = dir / "mm.stl", pM = dir / "m.stl", pIn = dir / "in.stl", pTr = dir / "tr.stl";
    writeBinaryStl(pMm, mmBox); writeBinaryStl(pM, mBox);
    writeBinaryStl(pIn, inBox); writeBinaryStl(pTr, mmBox, 999U);

    const auto sMm = inspectStlFile(pMm.u8string());
    assert(sMm.ok && sMm.isBinary && sMm.triangleCount == 12ULL && sMm.suggestedUnit == "mm" &&
           std::abs(sMm.suggestedScaleToMm - 1.0) <= 1e-9 && std::abs(sMm.bounds.extentX() - 200.0f) <= 1e-4f);
    const auto sM = inspectStlFile(pM.u8string());
    assert(sM.ok && sM.suggestedUnit == "m" && std::abs(sM.suggestedScaleToMm - 1000.0) <= 1e-9);
    const auto sIn = inspectStlFile(pIn.u8string());
    assert(sIn.ok && sIn.suggestedUnit == "inch" && std::abs(sIn.suggestedScaleToMm - 25.4) <= 1e-9);
    assert(!inspectStlFile(pTr.u8string()).ok);

    const fs::path pAsc = dir / "asc.stl";
    {
        std::ofstream out(pAsc, std::ios::trunc);
        out << "solid t\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 150 0 0\n"
            << "   vertex 0 100 0\n  endloop\n endfacet\nendsolid t\n";
    }
    const auto sAsc = inspectStlFile(pAsc.u8string());
    assert(sAsc.ok && !sAsc.isBinary && sAsc.triangleCount == 1ULL && sAsc.suggestedUnit == "mm");
    std::cout << "  PASS: SmartStlInspector mm/m/inch/ASCII/truncation verified.\n";
}

void testCaliperCropAndCleanIslands()
{
    std::cout << "[3/5] Testing CaliperScale, CropBox Filtered LOD & CleanIslands...\n";
    std::vector<float> verts;
    appendClosedCylinder(verts, 50.0f, 0.0f, 200.0f, 36, 16);
    const uint64_t mainTris = verts.size() / 9ULL;
    appendBox(verts, {140.0f, 0.0f, 10.0f}, {145.0f, 5.0f, 15.0f});
    appendBox(verts, {-145.0f, 20.0f, 50.0f}, {-140.0f, 25.0f, 55.0f});
    appendBox(verts, {0.0f, 150.0f, 90.0f}, {5.0f, 155.0f, 95.0f});

    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    assert(raw != nullptr);
    const uint64_t digestBefore = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);

    ScanTransform xf;
    const auto cal = computeCaliperScale({0.0, 0.0, 0.0}, {100.0, 0.0, 0.0}, 254.0, xf);
    assert(cal.ok && std::abs(cal.scaleFactor - 2.54) <= 1e-6 && std::abs(cal.updatedTransform.scale - 2.54) <= 1e-6);
    const Eigen::Vector3d wA = cal.updatedTransform.rawToWorld({0.0, 0.0, 0.0});
    const Eigen::Vector3d wB = cal.updatedTransform.rawToWorld({100.0, 0.0, 0.0});
    assert(std::abs((wB - wA).norm() - 254.0) <= 1e-6);
    assert((cal.updatedTransform.worldToRaw(wB) - Eigen::Vector3d(100.0, 0.0, 0.0)).norm() <= 1e-9);
    Eigen::Vector3d rO, rD;
    assert(cal.updatedTransform.worldRayToRaw({10.0, 20.0, 30.0}, {0.0, 0.0, -5.0}, rO, rD) && std::abs(rD.norm() - 1.0) <= 1e-12);
    // Tiny worldDir at 1000x scale must still normalize cleanly in worldRayToRaw
    ScanTransform metricXf;
    metricXf.scale = 1000.0;
    assert(metricXf.worldRayToRaw({100.0, 200.0, 300.0}, {0.0, 0.0, -1e-10}, rO, rD));
    assert((rO - Eigen::Vector3d(0.1, 0.2, 0.3)).norm() <= 1e-12 && (rD - Eigen::Vector3d(0.0, 0.0, -1.0)).norm() <= 1e-12);
    ScanTransform badXf;
    badXf.scale = 0.0;
    Eigen::Matrix4d badInv;
    assert(!badXf.tryInverseWorldMatrix(badInv));
    // Caliper rescale preserves 3-2-1 aligned origin at (0,0,0)
    ScanTransform alignedXf;
    alignedXf.scale = 2.0;
    const Eigen::Matrix3d rotAlign = Eigen::AngleAxisd(0.4, Eigen::Vector3d::UnitZ()).toRotationMatrix();
    const Eigen::Vector3d rawOrigin(15.0, -25.0, 40.0);
    alignedXf.alignmentMatrix.block<3, 3>(0, 0) = rotAlign;
    alignedXf.alignmentMatrix.block<3, 1>(0, 3) = -rotAlign * (alignedXf.scale * rawOrigin);
    assert(alignedXf.rawToWorld(rawOrigin).norm() <= 1e-9);
    const auto rescaled = computeCaliperScale({0.0, 0.0, 0.0}, {50.0, 0.0, 0.0}, 250.0, alignedXf);
    assert(rescaled.ok && std::abs(rescaled.updatedTransform.scale - 5.0) <= 1e-9);
    assert(rescaled.updatedTransform.rawToWorld(rawOrigin).norm() <= 1e-9);
    assert(!computeCaliperScale({1.0, 1.0, 1.0}, {1.0, 1.0, 1.0}, 10.0, xf).ok);
    assert(!computeCaliperScale({0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}, -5.0, xf).ok);

    const auto islands = detectIslands(*raw, 0.005, 500ULL);
    assert(islands.ok && islands.componentCount == 4ULL && islands.largestComponentTriangles == mainTris);
    assert(islands.hiddenIslandCount == 3ULL && islands.hiddenTriangleCount == 36ULL);
    for (uint64_t t = 0; t < mainTris; ++t) assert(islands.hiddenTriangleFlags[t] == 0U);
    for (uint64_t t = mainTris; t < raw->triangleCount(); ++t) assert(islands.hiddenTriangleFlags[t] == 1U);

    QueryFilter hf; hf.hiddenFlags = &islands.hiddenTriangleFlags;
    RayHit islandHit;
    assert(bvh->raycast({142.5, 2.5, 50.0}, {0.0, 0.0, -1.0}, islandHit));
    assert(!bvh->raycast({142.5, 2.5, 50.0}, {0.0, 0.0, -1.0}, islandHit, &hf));

    BoundingBox3f crop{{-60.0f, -60.0f, 40.0f}, {60.0f, 60.0f, 160.0f}, true};
    const DisplayLodMesh cropped = buildFilteredLod(*raw, bvh.get(), &crop, &islands.hiddenTriangleFlags, 250U);
    assert(cropped.lodTriangleCount > 0ULL && cropped.lodTriangleCount <= 250ULL);
    for (size_t i = 0; i < cropped.vertices.size(); i += 3) {
        assert(cropped.vertices[i + 0] >= crop.min[0] - 1e-4f && cropped.vertices[i + 0] <= crop.max[0] + 1e-4f);
        assert(cropped.vertices[i + 1] >= crop.min[1] - 1e-4f && cropped.vertices[i + 1] <= crop.max[1] + 1e-4f);
        assert(cropped.vertices[i + 2] >= crop.min[2] - 1e-4f && cropped.vertices[i + 2] <= crop.max[2] + 1e-4f);
    }
    assert(raw->contentDigest64() == digestBefore && ImmutableRawMesh::computeDigest64(raw->vertices()) == digestBefore);
    std::cout << "  PASS: Caliper, CropBox LOD, and CleanIslands verified with immutable raw digest.\n";
}

void testMeasure3D()
{
    std::cout << "[4/5] Testing Measure3D distance, angle, and 3-point circle...\n";
    const auto d = measureDistance({1.0, 2.0, 3.0}, {4.0, 6.0, 15.0});
    assert(d.ok && std::abs(d.dx - 3.0) <= 1e-9 && std::abs(d.dy - 4.0) <= 1e-9 &&
           std::abs(d.dz - 12.0) <= 1e-9 && std::abs(d.distance - 13.0) <= 1e-9);
    const auto a90 = measureAngle({10.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 10.0, 0.0});
    assert(a90.ok && std::abs(a90.angleDeg - 90.0) <= 1e-9);
    const double r37 = 37.0 * kPi / 180.0;
    const auto a37 = measureAngle({10.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {10.0 * std::cos(r37), 10.0 * std::sin(r37), 0.0});
    assert(a37.ok && std::abs(a37.angleDeg - 37.0) <= 1e-6);
    assert(!measureAngle({1.0, 2.0, 3.0}, {1.0, 2.0, 3.0}, {4.0, 5.0, 6.0}).ok);

    const Eigen::Vector3d cTrue(15.0, -20.0, 35.0);
    const Eigen::Vector3d nTrue = Eigen::Vector3d(0.3, -0.5, 0.8).normalized();
    const Eigen::Vector3d uRaw = Eigen::Vector3d(1.0, 2.0, -1.0).normalized();
    const Eigen::Vector3d uO = (uRaw - uRaw.dot(nTrue) * nTrue).normalized();
    const Eigen::Vector3d vO = nTrue.cross(uO);
    auto pt = [&](double deg) {
        const double r = deg * kPi / 180.0;
        return cTrue + 25.0 * (std::cos(r) * uO + std::sin(r) * vO);
    };
    const auto arc = measureThreePointCircle(pt(10.0), pt(125.0), pt(250.0));
    assert(arc.ok && std::abs(arc.radius - 25.0) <= 1e-6 && std::abs(arc.diameter - 50.0) <= 1e-6 &&
           (arc.center - cTrue).norm() <= 1e-6 && std::abs(std::abs(arc.normal.dot(nTrue)) - 1.0) <= 1e-9);
    assert(!measureThreePointCircle({0.0, 0.0, 0.0}, {5.0, 5.0, 5.0}, {10.0, 10.0, 10.0}).ok);
    assert(!measureThreePointCircle({0.0, 0.0, 0.0}, {std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, {1.0, 1.0, 0.0}).ok);
    std::cout << "  PASS: Measure3D distance, angle, 3-point circle & collinear rejection verified.\n";
}

int runRealStlBvhBenchmark(const std::string& stlPath)
{
    std::cout << "=== Real STL BVH & Islands Benchmark: " << stlPath << " ===\n";
    const auto inspect = inspectStlFile(stlPath);
    if (!inspect.ok) { std::cerr << "FAIL: inspect: " << inspect.errorMessage << "\n"; return 1; }
    std::cout << "  Inspect:  tris=" << inspect.triangleCount << ", unit=" << inspect.suggestedUnit
              << ", maxExtent=" << std::fixed << std::setprecision(2) << inspect.bounds.maxExtent() << " mm\n";
    std::string err;
    auto raw = ImmutableRawMesh::loadFromFile(stlPath, &err);
    if (!raw) { std::cerr << "FAIL: load: " << err << "\n"; return 1; }
    const uint64_t digestBefore = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);
    assert(bvh != nullptr && !bvh->empty());

    const auto& b = raw->bounds();
    const Eigen::Vector3d center(0.5 * (b.min[0] + b.max[0]), 0.5 * (b.min[1] + b.max[1]), 0.5 * (b.min[2] + b.max[2]));
    const double rad = static_cast<double>(b.maxExtent()) * 0.9;
    constexpr int kRays = 1000;
    int hits = 0;
    const auto tRay0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kRays; ++i) {
        const double phi = 2.0 * kPi * (static_cast<double>(i) * 0.61803398875);
        const double cosT = 1.0 - 2.0 * ((static_cast<double>(i) + 0.5) / static_cast<double>(kRays));
        const double sinT = std::sqrt(std::max(0.0, 1.0 - cosT * cosT));
        const Eigen::Vector3d o = center + rad * Eigen::Vector3d(sinT * std::cos(phi), sinT * std::sin(phi), cosT);
        RayHit hit;
        if (bvh->raycast(o, (center - o).normalized(), hit)) ++hits;
    }
    const double avgRayMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tRay0).count() / kRays;
    const auto islands = detectIslands(*raw, 0.005, 500ULL);
    assert(islands.ok && raw->contentDigest64() == digestBefore &&
           ImmutableRawMesh::computeDigest64(raw->vertices()) == digestBefore);

    std::cout << "  Raw tris:      " << raw->triangleCount() << "\n"
              << "  BVH nodes:     " << bvh->nodeCount() << "\n"
              << "  BVH build:     " << std::setprecision(1) << bvh->buildTimeMs() << " ms\n"
              << "  1000 raycasts: " << std::setprecision(4) << avgRayMs << " ms/ray (hits=" << hits << "/" << kRays << ")\n"
              << "  CleanIslands:  " << std::setprecision(1) << islands.buildTimeMs << " ms (components="
              << islands.componentCount << ", largest=" << islands.largestComponentTriangles
              << ", hiddenIslands=" << islands.hiddenIslandCount << ", hiddenTris=" << islands.hiddenTriangleCount << ")\n"
              << "  Raw digest64:  0x" << std::hex << digestBefore << std::dec << " (UNCHANGED)\n";
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc >= 3 && std::string(argv[1]) == "--bench-bvh") return runRealStlBvhBenchmark(argv[2]);
    TempDirGuard tmp("scan");
    testBvhQueriesAndAntiBleed();
    testSmartStlInspector(tmp.path);
    testCaliperCropAndCleanIslands();
    testMeasure3D();
    std::cout << "[5/5] ALL ScanBvhAndPrepTest CHECKS PASSED!\n";
    return 0;
}
