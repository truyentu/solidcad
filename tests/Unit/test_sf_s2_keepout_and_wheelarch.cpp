// tests/Unit/test_sf_s2_keepout_and_wheelarch.cpp
// SF-S2 Headless TDD Test Suite: KeepOutClearanceEngine + Auto Push-Out + 4 Wheel Arch Envelopes Q4 (GB-SF-06).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <unordered_map>
#include <vector>

using namespace TubeCAD::Scan;
using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Closed watertight outward-oriented cylinder mesh along Y axis centered at (cx, 0, cz)
CleanTriMesh makeClosedTubeMesh(double cx, double cz, double radiusMm, double lengthMm)
{
    CleanTriMesh m;
    const int nSeg = 32;
    const int nLen = 8;
    for (int j = 0; j <= nLen; ++j) {
        const double y = (static_cast<double>(j) / nLen - 0.5) * lengthMm;
        for (int i = 0; i < nSeg; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / nSeg;
            m.vertices.emplace_back(cx + radiusMm * std::cos(ang), y, cz + radiusMm * std::sin(ang));
        }
    }
    for (int j = 0; j < nLen; ++j) {
        for (int i = 0; i < nSeg; ++i) {
            const int in = (i + 1) % nSeg;
            const int v00 = j * nSeg + i;
            const int v10 = j * nSeg + in;
            const int v11 = (j + 1) * nSeg + in;
            const int v01 = (j + 1) * nSeg + i;
            // Outward normal: (+cos, 0, +sin)
            m.triangles.push_back({v00, v11, v10});
            m.triangles.push_back({v00, v01, v11});
        }
    }
    // End caps
    const int cBot = static_cast<int>(m.vertices.size());
    m.vertices.emplace_back(cx, -0.5 * lengthMm, cz);
    const int cTop = static_cast<int>(m.vertices.size());
    m.vertices.emplace_back(cx, 0.5 * lengthMm, cz);
    for (int i = 0; i < nSeg; ++i) {
        const int in = (i + 1) % nSeg;
        m.triangles.push_back({cBot, i, in});
        m.triangles.push_back({cTop, nLen * nSeg + in, nLen * nSeg + i});
    }
    return m;
}

CleanTriMesh makeClosedBoxMesh(const Eigen::Vector3d& bMin, const Eigen::Vector3d& bMax)
{
    CleanTriMesh m;
    m.vertices = {
        {bMin.x(), bMin.y(), bMin.z()}, {bMax.x(), bMin.y(), bMin.z()},
        {bMax.x(), bMax.y(), bMin.z()}, {bMin.x(), bMax.y(), bMin.z()},
        {bMin.x(), bMin.y(), bMax.z()}, {bMax.x(), bMin.y(), bMax.z()},
        {bMax.x(), bMax.y(), bMax.z()}, {bMin.x(), bMax.y(), bMax.z()}
    };
    m.triangles = {
        {0, 2, 1}, {0, 3, 2}, // -Z
        {4, 5, 6}, {4, 6, 7}, // +Z
        {0, 1, 5}, {0, 5, 4}, // -Y
        {2, 3, 7}, {2, 7, 6}, // +Y
        {0, 4, 7}, {0, 7, 3}, // -X
        {1, 2, 6}, {1, 6, 5}  // +X
    };
    return m;
}

void testWheelArchEnvelopeBuilderQ4()
{
    std::cout << "[SF-S2-K1] WheelArchEnvelopeBuilder (4 closed envelopes < 15 ms, 8 extreme corners <= 0.50 mm, negative bounds)..." << std::endl;

    WheelArchParams p;
    p.tireOdMm = 680.0;
    p.tireWidthMm = 245.0;
    p.bumpMm = 90.0;
    p.reboundMm = 70.0;
    p.frontSteerDeg = 35.0;
    p.rearSteerDeg = 0.0;
    p.wheelbaseMm = 2600.0;
    p.trackFrontMm = 1580.0;
    p.trackRearMm = 1600.0;
    p.hubZMm = 340.0;

    const WheelArchBuildResult res = WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(p);
    assert(res.ok);
    assert(res.envelopes.size() == 4ULL);
    assert(res.buildTimeMs < 15.0);

    double maxCornerErrMm = 0.0;
    double maxShoulderOutMm = 0.0;
    for (const auto& env : res.envelopes) {
        assert(env.isClosedWatertight);
        assert(!env.mesh.empty());

        // Strict closed watertight manifold verification: every undirected edge shared by exactly 2 opposite half-edges!
        std::unordered_map<uint64_t, int> halfEdgeBalance;
        std::unordered_map<uint64_t, int> edgeCounts;
        for (const auto& t : env.mesh.triangles) {
            for (int k = 0; k < 3; ++k) {
                const int a = t[static_cast<size_t>(k)], b = t[static_cast<size_t>((k + 1) % 3)];
                const uint64_t key = SubDCage::makeEdgeKey(a, b);
                edgeCounts[key]++;
                halfEdgeBalance[key] += (a < b) ? 1 : -1;
            }
        }
        for (const auto& kv : edgeCounts) {
            assert(kv.second == 2);
            assert(halfEdgeBalance[kv.first] == 0);
        }

        auto raw = env.mesh.toImmutableRawMesh();
        auto bvh = ScanBvh::build(raw);
        assert(bvh && !bvh->empty());

        const auto corners = WheelArchEnvelopeBuilder::computeExtremeCorners(
            env.hubCenter, p.tireOdMm, p.tireWidthMm, p.bumpMm, p.reboundMm, env.steerDeg);
        for (const auto& c : corners) {
            ClosestPointHit hit;
            assert(bvh->closestPoint(c, hit));
            maxCornerErrMm = std::max(maxCornerErrMm, hit.distance);
        }

        // Verify TOP & BOTTOM swept tire tread shoulders (+/-W/2 rotated by +/-steerDeg at z_top & z_bot)
        // are NEVER undercut outside the envelope (regression for top-pole cone undercut bug!)
        const double R = 0.5 * p.tireOdMm, h = 0.5 * p.tireWidthMm;
        for (double sgnTh : {-1.0, 0.0, 1.0}) {
            const double th = sgnTh * env.steerDeg * kPi / 180.0;
            for (double sgnW : {-1.0, 1.0}) {
                for (double zTopBot : {env.hubCenter.z() + p.bumpMm + R, env.hubCenter.z() - p.reboundMm - R}) {
                    const Eigen::Vector3d shoulder(
                        env.hubCenter.x() - (sgnW * h) * std::sin(th),
                        env.hubCenter.y() + (sgnW * h) * std::cos(th),
                        zTopBot);
                    ClosestPointHit hit;
                    assert(bvh->closestPoint(shoulder, hit));
                    const double outDist = ((shoulder - hit.position).dot(hit.normal.normalized()) > 0.0) ? hit.distance : 0.0;
                    maxShoulderOutMm = std::max(maxShoulderOutMm, outDist);
                }
            }
        }
    }

    std::cout << "  4 Wheel Arches: timeMs=" << res.buildTimeMs
              << " ms, max8CornerErr=" << maxCornerErrMm
              << " mm, maxTreadShoulderOut=" << maxShoulderOutMm << " mm" << std::endl;
    assert(maxCornerErrMm <= 0.50);
    assert(maxShoulderOutMm <= 0.50);

    // Negative parameter bounds -> ERR_INVALID_WHEEL_ARCH_PARAMS
    auto checkInvalid = [](const WheelArchParams& bad) {
        const WheelArchBuildResult r = WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(bad);
        assert(!r.ok);
        assert(r.envelopes.empty());
        assert(r.diagnosticCode == "ERR_INVALID_WHEEL_ARCH_PARAMS");
    };
    { WheelArchParams b = p; b.tireOdMm = 0.0; checkInvalid(b); }
    { WheelArchParams b = p; b.tireOdMm = -680.0; checkInvalid(b); }
    { WheelArchParams b = p; b.tireWidthMm = 0.0; checkInvalid(b); }
    { WheelArchParams b = p; b.frontSteerDeg = 60.0; checkInvalid(b); }
    { WheelArchParams b = p; b.rearSteerDeg = -56.0; checkInvalid(b); }
    { WheelArchParams b = p; b.bumpMm = -5.0; checkInvalid(b); }
    { WheelArchParams b = p; b.tireOdMm = std::numeric_limits<double>::quiet_NaN(); checkInvalid(b); }
    { WheelArchParams b = p; b.tireWidthMm = std::numeric_limits<double>::infinity(); checkInvalid(b); }
    std::cout << "  PASS" << std::endl;
}

void testKeepOutClearanceAndAutoPushOut()
{
    std::cout << "[SF-S2-K2] GB-SF-06 KeepOutClearanceEngine + Auto Push-Out + Positive Control + 2-Sided Pinch..." << std::endl;

    // 1. Tube Ø32 (R=16 mm) centered at z = -12.0 -> top of tube reaches z = +4.0 mm, penetrating -4.0 mm through z = 0 fairing!
    KeepOutSourceMesh tubeSrc;
    tubeSrc.name = "TubeFrame_32";
    tubeSrc.triMesh = makeClosedTubeMesh(0.0, -12.0, 16.0, 220.0);
    tubeSrc.isClosedObstacle = true;

    // Also include 4 wheel arches in Unified Keep-Out BVH (far at vehicle hubs so they don't block the fairing test)
    WheelArchParams wp;
    const auto wheelRes = WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(wp);
    assert(wheelRes.ok);

    KeepOutClearanceEngine engine;
    std::string err;
    assert(engine.buildUnifiedBvh({tubeSrc}, wheelRes.envelopes, &err));
    assert(engine.isReady());

    // Open fairing shell at z = 0 (outward normal +Z), so tube top (+4.0 mm) penetrates -4.0 mm!
    SubDCage fairing = SubDCage::makePlaneGrid(160.0, 140.0, 12, 10);

    KeepOutQueryOptions qOpts;
    qOpts.minClearanceMm = 10.0;
    qOpts.includeThickness = true;
    qOpts.inwardThicknessMm = 2.5;

    const KeepOutQueryResult qr = engine.queryClearance(fairing, qOpts);
    std::cout << "  Before Push-Out: queryMs=" << qr.queryTimeMs
              << " ms, minEffClr=" << qr.minEffectiveClearanceMm
              << " mm, violatingVerts=" << qr.violatingVertices.size()
              << " code=" << qr.diagnosticCode << std::endl;

    assert(qr.ok);
    assert(qr.queryTimeMs < 10.0);
    assert(qr.warnKeepOutClearance);
    assert(qr.diagnosticCode == "WARN_KEEPOUT_CLEARANCE");
    assert(!qr.violatingVertices.empty());
    assert(qr.minEffectiveClearanceMm <= -5.5 && qr.minEffectiveClearanceMm >= -7.5); // ~ -6.5 mm!

    // Run Auto Push-Out -> min(dist - t) >= 9.95 mm, 0 1-ring fold, 0 self-intersect!
    AutoPushOutOptions poOpts;
    poOpts.minClearanceMm = 10.0;
    poOpts.includeThickness = true;
    poOpts.inwardThicknessMm = 2.5;

    const AutoPushOutResult po = engine.autoPushOut(fairing, poOpts);
    std::cout << "  After Push-Out: minClrAfter=" << po.minClearanceAfterMm
              << " mm, maxDisp=" << po.maxDisplacementMm
              << " mm, moved=" << po.movedVertexCount
              << " folds=" << po.oneRingFoldCount
              << " solveMs=" << po.solveTimeMs << " ms" << std::endl;

    assert(po.ok);
    assert(!po.warnPushOutPinched);
    assert(po.minClearanceAfterMm >= 9.95);
    assert(po.oneRingFoldCount == 0);
    assert(po.stats.nonManifoldEdgeCount == 0ULL);
    assert(SubDTopologyOps::checkSelfIntersection(po.pushedCage).ok);

    // 2. Positive control: shell already 14.0 mm above tube top (z = +18.0 mm => c_eff = 14.0 - 2.5 = 11.5 >= 10.0 mm)
    SubDCage clearShell = SubDCage::makePlaneGrid(160.0, 140.0, 10, 8);
    for (auto& v : clearShell.vertices()) v.z() += 18.0;
    const KeepOutQueryResult qrClear = engine.queryClearance(clearShell, qOpts);
    assert(qrClear.ok && !qrClear.warnKeepOutClearance && qrClear.violatingVertices.empty());
    assert(qrClear.minEffectiveClearanceMm >= 11.0);
    const AutoPushOutResult poClear = engine.autoPushOut(clearShell, poOpts);
    assert(poClear.ok && poClear.movedVertexCount == 0 && poClear.maxDisplacementMm <= 1e-9);

    // 3. 2-Sided Pinch test: shell at z = 0 trapped between lower slab (z in [-20, -6]) and upper slab (z in [+6, +20])
    //    Total gap = 12 mm < 2 * (10 + 2.5) = 25 mm -> physically impossible to satisfy both sides -> WARN_PUSHOUT_PINCHED!
    KeepOutSourceMesh lowerSlab{"LowerSlab", nullptr, makeClosedBoxMesh({-100, -100, -20}, {100, 100, -6}), true};
    KeepOutSourceMesh upperSlab{"UpperSlab", nullptr, makeClosedBoxMesh({-100, -100, 6}, {100, 100, 20}), true};
    KeepOutClearanceEngine pinchEngine;
    assert(pinchEngine.buildUnifiedBvh({lowerSlab, upperSlab}, {}, &err));

    SubDCage trapped = SubDCage::makePlaneGrid(80.0, 80.0, 6, 6);
    for (auto& v : trapped.vertices()) v.z() = -2.0; // closer to lower slab, trapped below upper slab
    const AutoPushOutResult poPinch = pinchEngine.autoPushOut(trapped, poOpts);
    std::cout << "  2-Sided Pinch: warnPinched=" << poPinch.warnPushOutPinched
              << " code=" << poPinch.diagnosticCode
              << " pinchedVerts=" << poPinch.pinchedVertices.size()
              << " minClrAfter=" << poPinch.minClearanceAfterMm << " mm" << std::endl;
    assert(poPinch.ok);
    assert(poPinch.warnPushOutPinched);
    assert(poPinch.diagnosticCode == "WARN_PUSHOUT_PINCHED");
    assert(!poPinch.pinchedVertices.empty());
    assert(poPinch.oneRingFoldCount == 0);
    assert(SubDTopologyOps::checkSelfIntersection(poPinch.pushedCage).ok);
    // 4. Deep center-crossing tube penetration (tube R=16 centered at z=+10, z in [-6, +26], cage at z=0, normal +Z):
    //    MUST NOT falsely emit WARN_PUSHOUT_PINCHED (no opposing obstacle exists!) and MUST exit above z=+26 cleanly!
    {
        KeepOutSourceMesh deepTube{"DeepTube", nullptr, makeClosedTubeMesh(0.0, 10.0, 16.0, 220.0), true};
        // Also mix an open background scan sheet far away (z = -60) to test ray-parity filter on open vs closed meshes
        CleanTriMesh openBg;
        openBg.vertices = {{-200, -200, -60}, {200, -200, -60}, {200, 200, -60}, {-200, 200, -60}};
        openBg.triangles = {{0, 1, 2}, {0, 2, 3}};
        KeepOutSourceMesh openSrc{"OpenScanBg", nullptr, openBg, false};
        KeepOutClearanceEngine deepEngine;
        assert(deepEngine.buildUnifiedBvh({deepTube, openSrc}, {}, &err));

        SubDCage deepFairing = SubDCage::makePlaneGrid(160.0, 140.0, 12, 10);
        AutoPushOutOptions deepOpts = poOpts;
        deepOpts.maxIterations = 16;
        const AutoPushOutResult poDeep = deepEngine.autoPushOut(deepFairing, deepOpts);
        std::cout << "  Deep Center-Crossing Tube: minClrAfter=" << poDeep.minClearanceAfterMm
                  << " mm, warnPinched=" << poDeep.warnPushOutPinched
                  << " folds=" << poDeep.oneRingFoldCount << std::endl;
        assert(poDeep.ok);
        assert(!poDeep.warnPushOutPinched);
        assert(poDeep.minClearanceAfterMm >= 9.95);
        assert(poDeep.oneRingFoldCount == 0);
        assert(SubDTopologyOps::checkSelfIntersection(poDeep.pushedCage).ok);
    }
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testWheelArchEnvelopeBuilderQ4();
    testKeepOutClearanceAndAutoPushOut();
    std::cout << "\nALL KeepOutAndWheelArchTest CHECKS PASSED!" << std::endl;
    return 0;
}
