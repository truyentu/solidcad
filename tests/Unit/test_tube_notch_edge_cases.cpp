// tests/Unit/test_tube_notch_edge_cases.cpp
// Batch 10 Pass-2 Headless Regression Suite: OD 6-case sweep, R_b > R_h, Offset Branch,
// Short Oblique Brace, Single-Solid Flip Guard, Parallel Guard, Miter on Bent Arc,
// U-Bend Opposite-Leg Guard, AutoNotch Tiers 2/3a + FlipOverrides + WARN_NEAR_MISS_GAP,
// Collinear PI Points, and Invalid Member Refusal/Rollback.
#include "../Support/RequireAssertions.h"

#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace TubeCAD::TubeCore;

namespace {

int addCw(TubeFrameAssembly& a, const char* name, TubeRole role,
          const Eigen::Vector3d& p0, const Eigen::Vector3d& p1, double od, double wall)
{
    CutWeldMemberSpec s;
    s.name = QString::fromLatin1(name); s.role = role;
    s.startPoint = p0; s.endPoint = p1; s.outerDiameterMm = od; s.wallThicknessMm = wall;
    return a.addCutWeldMember(s);
}

Eigen::Vector3d shapeCom(const TopoDS_Shape& shape)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt c = props.CentreOfMass();
    return Eigen::Vector3d(c.X(), c.Y(), c.Z());
}

struct ZHeaderRimCheck {
    int innerPts = 0;
    int outerPts = 0;
    double minInnerDist = std::numeric_limits<double>::infinity();
    double minOuterDist = std::numeric_limits<double>::infinity();
    double maxAxialS = -std::numeric_limits<double>::infinity();
};

ZHeaderRimCheck auditZHeaderNotch(
    const TopoDS_Shape& shape, const Eigen::Vector3d& origin, const Eigen::Vector3d& dir,
    double rIn, double rOut, double skipBelowS = 50.0)
{
    ZHeaderRimCheck out;
    for (TopExp_Explorer e(shape, TopAbs_EDGE); e.More(); e.Next()) {
        const TopoDS_Edge ed = TopoDS::Edge(e.Current());
        if (BRep_Tool::Degenerated(ed)) continue;
        BRepAdaptor_Curve c(ed);
        const double f = c.FirstParameter(), l = c.LastParameter();
        if (!std::isfinite(f) || !std::isfinite(l) || std::abs(l - f) <= 1e-9) continue;
        for (int i = 0; i <= 24; ++i) {
            const gp_Pnt gp = c.Value(f + (l - f) * (static_cast<double>(i) / 24.0));
            const Eigen::Vector3d p(gp.X(), gp.Y(), gp.Z());
            const Eigen::Vector3d rel = p - origin;
            const double s = rel.dot(dir);
            if (s < skipBelowS) continue;
            const double r = (rel - s * dir).norm();
            const double dZ = std::hypot(p.x(), p.y());
            if (std::abs(r - rIn) < 0.06) {
                ++out.innerPts;
                out.minInnerDist = std::min(out.minInnerDist, dZ);
                out.maxAxialS = std::max(out.maxAxialS, s);
            } else if (std::abs(r - rOut) < 0.06) {
                ++out.outerPts;
                out.minOuterDist = std::min(out.minOuterDist, dZ);
                out.maxAxialS = std::max(out.maxAxialS, s);
            }
        }
    }
    return out;
}

void testOdSweepAllAnglesAndGaps()
{
    const double anglesDeg[3] = {45.0, 60.0, 90.0};
    const double gapsMm[2] = {0.0, 1.0};

    for (double angleDeg : anglesDeg) {
        for (double gapMm : gapsMm) {
            TubeFrameAssembly a;
            const int hId = addCw(a, "H48", TubeRole::MainHoop, {0, 0, -350}, {0, 0, 350}, 48.3, 3.0);
            const double alphaRad = angleDeg * (M_PI / 180.0);
            const Eigen::Vector3d bDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
            const Eigen::Vector3d p0 = -300.0 * bDir, p1 = 40.0 * bDir;
            const int bId = addCw(a, "B38", TubeRole::CrossBar, p0, p1, 38.0, 2.5);
            const double volRaw = TubeSolidBuilder::computeSolidVolumeMm3(a.member(bId)->activeShape());

            NotchRequest odReq;
            odReq.branchId = bId; odReq.headerId = hId;
            odReq.type = NotchType::Cope; odReq.wallMode = LaserWallMode::OuterDiameter; odReq.weldGapMm = gapMm;
            const NotchResult odRes = TubeNotchEngine::applyNotch(a, odReq);
            assert(odRes.success && !odRes.notchedShape.IsNull());
            assert(BRepCheck_Analyzer(odRes.notchedShape).IsValid() == Standard_True);
            const double volOd = TubeSolidBuilder::computeSolidVolumeMm3(odRes.notchedShape);
            assert(volOd < volRaw - 500.0);

            const double rCut = 24.15 + gapMm;
            const ZHeaderRimCheck chk = auditZHeaderNotch(odRes.notchedShape, p0, bDir, 16.5, 19.0);
            assert(chk.outerPts >= 16 && chk.minOuterDist >= rCut - 0.05);

            if (angleDeg < 89.0) {
                NotchRequest idReq = odReq; idReq.wallMode = LaserWallMode::InnerDiameter;
                const NotchResult idRes = TubeNotchEngine::applyNotch(a, idReq);
                assert(idRes.success && BRepCheck_Analyzer(idRes.notchedShape).IsValid() == Standard_True);
                assert(volOd > TubeSolidBuilder::computeSolidVolumeMm3(idRes.notchedShape) + 50.0);
            }
            std::cout << "[PASS] OD Cope (" << angleDeg << " deg, gap=" << gapMm
                      << " mm): minOuterDist=" << chk.minOuterDist << " mm (Rcut=" << rCut << ")\n";
        }
    }
}

void testBranchWiderThanHeaderAndOffsetBranch()
{
    // 1. Branch wider than header (OD 50.8x2.5 into OD 38.1x3.0) at 90 deg and 60 deg
    for (double angleDeg : {90.0, 60.0}) {
        TubeFrameAssembly a;
        const int hId = addCw(a, "H38", TubeRole::MainHoop, {0, 0, -350}, {0, 0, 350}, 38.1, 3.0);
        const double alphaRad = angleDeg * (M_PI / 180.0);
        const Eigen::Vector3d bDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
        const Eigen::Vector3d p0 = -300.0 * bDir, p1 = 40.0 * bDir;
        const int bId = addCw(a, "B50_8", TubeRole::CrossBar, p0, p1, 50.8, 2.5);
        const double volRaw = TubeSolidBuilder::computeSolidVolumeMm3(a.member(bId)->activeShape());

        NotchRequest req;
        req.branchId = bId; req.headerId = hId; req.wallMode = LaserWallMode::InnerDiameter;
        const NotchResult res = TubeNotchEngine::applyNotch(a, req);
        assert(res.success && BRepCheck_Analyzer(res.notchedShape).IsValid() == Standard_True);
        assert(TubeSolidBuilder::computeSolidVolumeMm3(res.notchedShape) < volRaw - 500.0);
        const ZHeaderRimCheck chk = auditZHeaderNotch(res.notchedShape, p0, bDir, 22.9, 25.4);
        assert(chk.innerPts >= 16 && chk.minInnerDist >= 19.05 - 1e-3 && chk.maxAxialS <= 339.9);
        std::cout << "[PASS] Wider Branch (50.8->38.1 @ " << angleDeg
                  << " deg): minInnerDist=" << chk.minInnerDist << " mm, maxS=" << chk.maxAxialS << "\n";
    }

    // 2. Offset branch (offset = 8.0 mm > 2.5 mm wall): OD 38.0x2.5 into OD 48.3x3.0
    {
        TubeFrameAssembly a;
        const int hId = addCw(a, "H48", TubeRole::MainHoop, {0, 0, -350}, {0, 0, 350}, 48.3, 3.0);
        const Eigen::Vector3d p0(-300.0, 8.0, 0.0), p1(40.0, 8.0, 0.0);
        const int bId = addCw(a, "OffsetB", TubeRole::CrossBar, p0, p1, 38.0, 2.5);
        const double volRaw = TubeSolidBuilder::computeSolidVolumeMm3(a.member(bId)->activeShape());

        NotchRequest req;
        req.branchId = bId; req.headerId = hId; req.wallMode = LaserWallMode::InnerDiameter;
        const NotchResult res = TubeNotchEngine::applyNotch(a, req);
        assert(res.success && BRepCheck_Analyzer(res.notchedShape).IsValid() == Standard_True);
        assert(TubeSolidBuilder::computeSolidVolumeMm3(res.notchedShape) < volRaw - 500.0);
        const ZHeaderRimCheck chk = auditZHeaderNotch(res.notchedShape, p0, Eigen::Vector3d::UnitX(), 16.5, 19.0);
        assert(chk.innerPts >= 16 && chk.minInnerDist >= 24.15 - 1e-3);
        std::cout << "[PASS] Offset Branch (offset=8 mm): minInnerDist=" << chk.minInnerDist << " mm\n";
    }
}

void testShortObliqueBraceAndFlipSingleSolid()
{
    TubeFrameAssembly a;
    const int hId = addCw(a, "H48", TubeRole::MainHoop, {0, 0, -350}, {0, 0, 350}, 48.3, 3.0);

    // 30-deg short oblique brace: sJunction = 95 < backOffset = (24.15+19)/0.5 + 20 = 106.3 mm
    // p1 = +60*bDir extends past header (creating 2 solids) while p0 (-95*bDir) is the kept trunk.
    const double alphaRad = 30.0 * (M_PI / 180.0);
    const Eigen::Vector3d bDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
    const Eigen::Vector3d p0 = -95.0 * bDir, p1 = 60.0 * bDir;
    const int shortId = addCw(a, "ShortBrace30", TubeRole::GussetBrace, p0, p1, 38.0, 2.5);
    const double volRaw = TubeSolidBuilder::computeSolidVolumeMm3(a.member(shortId)->activeShape());

    NotchRequest req;
    req.branchId = shortId; req.headerId = hId; req.wallMode = LaserWallMode::InnerDiameter;
    const NotchResult res = TubeNotchEngine::applyNotch(a, req);
    assert(res.success && BRepCheck_Analyzer(res.notchedShape).IsValid() == Standard_True);
    assert(TubeSolidBuilder::computeSolidVolumeMm3(res.notchedShape) < volRaw - 500.0);
    const double sCom = (shapeCom(res.notchedShape) - p0).dot(bDir);
    assert(sCom > 0.0 && sCom < 55.0); // Kept trunk near origin, NOT scrap piece at s > 110!
    const ZHeaderRimCheck chk = auditZHeaderNotch(res.notchedShape, p0, bDir, 16.5, 19.0, 5.0);
    assert(chk.innerPts >= 12 && chk.minInnerDist >= 24.15 - 1e-3);

    // Single-solid flipKeepSide rejection: branch ends inside header (x = +10 < R_h = 24.15)
    const int endInsideId = addCw(a, "EndInside", TubeRole::CrossBar, {-300, 0, 0}, {10, 0, 0}, 38.0, 2.5);
    for (LaserWallMode wm : {LaserWallMode::InnerDiameter, LaserWallMode::OuterDiameter}) {
        NotchRequest flipReq;
        flipReq.branchId = endInsideId; flipReq.headerId = hId;
        flipReq.wallMode = wm; flipReq.flipKeepSide = true;
        const NotchResult fRes = TubeNotchEngine::applyNotch(a, flipReq);
        assert(!fRes.success && fRes.errorCode == QStringLiteral("ERR_NOTCH_CANNOT_FLIP_SINGLE_SOLID"));
    }

    std::cout << "[PASS] Short Oblique 30-deg Brace (sCom=" << sCom
              << " mm, minInnerDist=" << chk.minInnerDist << " mm) & ERR_NOTCH_CANNOT_FLIP_SINGLE_SOLID\n";
}

void testParallelGuardMiterOnBentArcAndUBend()
{
    TubeFrameAssembly a;
    const int hId = addCw(a, "H48", TubeRole::MainHoop, {0, 0, -350}, {0, 0, 350}, 48.3, 3.0);

    // 0-deg parallel and 5-deg near-parallel Cope rejection
    const int parId = addCw(a, "Par0", TubeRole::CrossBar, {25, 0, -200}, {25, 0, 200}, 38.0, 2.5);
    NotchRequest parReq; parReq.branchId = parId; parReq.headerId = hId; parReq.type = NotchType::Cope;
    const NotchResult parRes = TubeNotchEngine::applyNotch(a, parReq);
    assert(!parRes.success && parRes.errorCode == QStringLiteral("ERR_PARALLEL_TUBES"));

    const double a5 = 5.0 * (M_PI / 180.0);
    const Eigen::Vector3d d5(std::sin(a5), 0.0, std::cos(a5));
    const int nearParId = addCw(a, "Par5", TubeRole::CrossBar, -200.0 * d5, 200.0 * d5, 38.0, 2.5);
    parReq.branchId = nearParId;
    const NotchResult nearParRes = TubeNotchEngine::applyNotch(a, parReq);
    assert(!nearParRes.success && nearParRes.errorCode == QStringLiteral("ERR_PARALLEL_TUBES"));

    // Miter on BentTube bend arc (proving resolveHeaderTowardJunctionDir uses tangentB, not UnitY)
    BentTubeSpec hoop;
    hoop.name = QStringLiteral("MainHoop"); hoop.role = TubeRole::MainHoop;
    hoop.outerDiameterMm = 48.3; hoop.wallThicknessMm = 3.0; hoop.clrMm = 145.0; hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {{-400, 0, 0}, {-400, 0, 600}, {400, 0, 600}, {400, 0, 0}};
    const int hoopId = a.addBentTube(hoop);
    assert(hoopId > 0);
    const Eigen::Vector3d bendMid(-255.0 - 145.0 * std::sqrt(0.5), 0.0, 455.0 + 145.0 * std::sqrt(0.5));
    const int arcMiterId = addCw(a, "ArcMiter", TubeRole::Custom,
                                 bendMid + Eigen::Vector3d(0, 300, 0), bendMid - Eigen::Vector3d(0, 30, 0), 38.0, 2.5);
    const double arcRawVol = TubeSolidBuilder::computeSolidVolumeMm3(a.member(arcMiterId)->activeShape());
    NotchRequest amReq; amReq.branchId = arcMiterId; amReq.headerId = hoopId; amReq.type = NotchType::Miter;
    const NotchResult amRes = TubeNotchEngine::applyNotch(a, amReq);
    assert(amRes.success && BRepCheck_Analyzer(amRes.notchedShape).IsValid() == Standard_True);
    assert(TubeSolidBuilder::computeSolidVolumeMm3(amRes.notchedShape) < arcRawVol - 500.0);
    Bnd_Box amBox; BRepBndLib::Add(amRes.notchedShape, amBox);
    double x0, y0, z0, x1, y1, z1; amBox.Get(x0, y0, z0, x1, y1, z1);
    const double amYMin = y0;
    assert(amYMin > -25.0 && amYMin < 5.0);

    // Tight U-bend opposite-leg protection (wider branch meeting leg 1 must never hit leg 2)
    BentTubeSpec uBend;
    uBend.name = QStringLiteral("TightUBend"); uBend.role = TubeRole::MainHoop;
    uBend.outerDiameterMm = 38.1; uBend.wallThicknessMm = 2.5; uBend.clrMm = 114.0; uBend.minClampLengthMm = 65.0;
    uBend.piPoints = {{-200, 600, 0}, {-200, 600, 400}, {200, 600, 400}, {200, 600, 0}};
    const int uId = a.addBentTube(uBend);
    assert(uId > 0);
    const int uBranchId = addCw(a, "UBranchWide", TubeRole::CrossBar, {-450, 600, 150}, {-160, 600, 150}, 50.8, 2.5);
    NotchRequest uReq; uReq.branchId = uBranchId; uReq.headerId = uId; uReq.wallMode = LaserWallMode::InnerDiameter;
    const NotchResult uRes = TubeNotchEngine::applyNotch(a, uReq);
    assert(uRes.success && BRepCheck_Analyzer(uRes.notchedShape).IsValid() == Standard_True);
    Bnd_Box uBox; BRepBndLib::Add(uRes.notchedShape, uBox);
    uBox.Get(x0, y0, z0, x1, y1, z1);
    assert(x1 < -170.0); // Cleanly cut at leg 1 (x=-200), never jumped to leg 2 (x=+200)!

    std::cout << "[PASS] ERR_PARALLEL_TUBES (0/5 deg), Miter on Bent Arc (yMin=" << amYMin
              << " mm), & U-Bend Leg Guard (xMax=" << x1 << " mm)\n";
}

void testAutoNotchTiersFlipOverridesAndNearMiss()
{
    // 1. Tier 2 (Topology), Tier 3a (GeometryOD), and WARN_NEAR_MISS_GAP (proximityToleranceMm = 2.0)
    {
        TubeFrameAssembly a;
        // Tier 2: same role Custom, equal OD 38.0 -> continuous (t2Cont) is Header, ending (t2End) is Branch
        const int t2Cont = addCw(a, "T2_Cont", TubeRole::Custom, {-300, 0, 0}, {300, 0, 0}, 38.0, 2.5);
        const int t2End  = addCw(a, "T2_End",  TubeRole::Custom, {0, -250, 0}, {0, 10, 0}, 38.0, 2.5);

        // Tier 3a: same role Custom, both ending near (0, 400, 0), OD 48.3 vs 38.0 -> 48.3 is Header
        const int t3Big = addCw(a, "T3_Big48",   TubeRole::Custom, {-250, 400, 0}, {15, 400, 0}, 48.3, 3.0);
        const int t3Sml = addCw(a, "T3_Small38", TubeRole::Custom, {0, 150, 0}, {0, 415, 0}, 38.0, 2.5);

        // Near-miss air gap = 1.2 mm (R_a + R_b = 24.15 + 19.0 = 43.15; dist = 44.35 in [43.15, 45.15))
        addCw(a, "NM_A", TubeRole::Custom, {500, 0, -200}, {500, 0, 200}, 48.3, 3.0);
        addCw(a, "NM_B", TubeRole::Custom, {300, 44.35, 0}, {700, 44.35, 0}, 38.0, 2.5);

        AutoNotchOptions opts;
        opts.wallMode = LaserWallMode::InnerDiameter;
        opts.weldGapMm = 0.0;
        opts.proximityToleranceMm = 2.0;

        const AutoNotchReport rep = AutoNotchSolver::solve(a, opts);
        assert(rep.failed == 0 && rep.succeeded == 2 && rep.warnings >= 1);
        assert(!a.member(t2Cont)->hasNotch && a.member(t2End)->hasNotch);
        assert(!a.member(t3Big)->hasNotch && a.member(t3Sml)->hasNotch);

        bool sawTopology = false, sawGeomOd = false, sawNearMiss = false;
        for (const auto& rec : rep.junctions) {
            if (rec.success && rec.priorityReason == QStringLiteral("Topology") &&
                rec.branchId == t2End && rec.headerId == t2Cont) sawTopology = true;
            if (rec.success && rec.priorityReason == QStringLiteral("GeometryOD") &&
                rec.branchId == t3Sml && rec.headerId == t3Big) sawGeomOd = true;
            if (rec.warning && rec.errorCode == QStringLiteral("WARN_NEAR_MISS_GAP")) sawNearMiss = true;
        }
        assert(sawTopology && sawGeomOd && sawNearMiss);
    }

    // 2. flipOverrides on Cope AND symmetric flipOverrides on Miter
    {
        TubeFrameAssembly a;
        const int hId = addCw(a, "Header", TubeRole::MainHoop, {0, 0, -250}, {0, 0, 250}, 48.3, 3.0);
        const int bId = addCw(a, "Cross",  TubeRole::CrossBar, {-250, 0, 0}, {250, 0, 0}, 38.0, 2.5);

        AutoNotchOptions normOpts;
        assert(AutoNotchSolver::solve(a, normOpts).failed == 0);
        const double xNorm = shapeCom(a.member(bId)->activeShape()).x();

        AutoNotchOptions flipOpts;
        flipOpts.flipOverrides[{bId, hId}] = true;
        assert(AutoNotchSolver::solve(a, flipOpts).failed == 0);
        const double xFlip = shapeCom(a.member(bId)->activeShape()).x();
        assert(xNorm * xFlip < -1000.0);

        // Symmetric Miter flipOverride (overhang +26 mm <= 1.5*R=28.5 triggers GeometryMiter)
        TubeFrameAssembly mAsm;
        const int m1 = addCw(mAsm, "M1", TubeRole::Custom, {-250, 0, 0}, {26, 0, 0}, 38.0, 2.5);
        const int m2 = addCw(mAsm, "M2", TubeRole::Custom, {0, -250, 0}, {0, 26, 0}, 38.0, 2.5);
        AutoNotchOptions mOpts;
        mOpts.weldGapMm = 1.0;
        mOpts.flipOverrides[{m1, m2}] = true;
        const AutoNotchReport mRep = AutoNotchSolver::solve(mAsm, mOpts);
        assert(mRep.failed == 0 && mRep.succeeded == 1);
        assert(shapeCom(mAsm.member(m1)->activeShape()).x() > 0.0);
        assert(shapeCom(mAsm.member(m2)->activeShape()).y() > 0.0);
        BRepExtrema_DistShapeShape dist(mAsm.member(m1)->activeShape(), mAsm.member(m2)->activeShape());
        assert(dist.IsDone() && dist.Value() >= 0.9 && dist.Value() <= 1.15);
    }

    std::cout << "[PASS] AutoNotch Tiers 2 (Topology) & 3a (GeometryOD), flipOverrides (Cope + symmetric Miter), & WARN_NEAR_MISS_GAP\n";
}

void testCollinearPiPointsAndInvalidMemberRefusal()
{
    // 1. All-collinear 4 PI points (total length 600 mm, 0 bends, exact volume preserved)
    BentTubeSpec straight4;
    straight4.name = QStringLiteral("Collinear4");
    straight4.outerDiameterMm = 38.1; straight4.wallThicknessMm = 2.5;
    straight4.clrMm = 114.0; straight4.minClampLengthMm = 65.0;
    straight4.piPoints = {{0, 0, 0}, {0, 0, 100}, {0, 0, 250}, {0, 0, 600}};
    const BentTubeValidationReport r4 = BentTubeValidator::validate(straight4);
    assert(r4.valid && !r4.hasClampViolation && r4.bendArcs.empty());
    assert(std::abs(r4.totalDevelopedLengthMm - 600.0) < 1e-6);

    TopoDS_Shape s4; QString err;
    assert(TubeSolidBuilder::buildBentTubeHollowSolid(straight4, r4, s4, err));
    assert(BRepCheck_Analyzer(s4).IsValid() == Standard_True);
    const double rOut = 0.5 * 38.1, rIn = rOut - 2.5;
    const double expVol = M_PI * (rOut * rOut - rIn * rIn) * 600.0;
    const double relErr = std::abs(TubeSolidBuilder::computeSolidVolumeMm3(s4) - expVol) / expVol;
    assert(relErr < 1e-4);

    // 2. 2-bend U-hoop with extra collinear PI point 30 mm after Bend 1 (ZERO false overlap/clamp error!)
    BentTubeSpec hoopCollinear;
    hoopCollinear.name = QStringLiteral("HoopCollinear");
    hoopCollinear.outerDiameterMm = 48.3; hoopCollinear.wallThicknessMm = 3.0;
    hoopCollinear.clrMm = 145.0; hoopCollinear.minClampLengthMm = 75.0;
    hoopCollinear.piPoints = {{-400, 0, 0}, {-400, 0, 600}, {-370, 0, 600}, {400, 0, 600}, {400, 0, 0}};
    const BentTubeValidationReport rHoop = BentTubeValidator::validate(hoopCollinear);
    assert(rHoop.valid && !rHoop.hasClampViolation && rHoop.bendArcs.size() == 2);
    assert(rHoop.bendArcs[0].afterStraightIndex == 0 && rHoop.bendArcs[1].afterStraightIndex == 1);
    assert(std::abs(rHoop.ybcTable[0].feedY_mm - 455.0) < 1e-6);
    assert(std::abs(rHoop.ybcTable[1].feedY_mm - 510.0) < 1e-6);
    TopoDS_Shape sHoop;
    assert(TubeSolidBuilder::buildBentTubeHollowSolid(hoopCollinear, rHoop, sHoop, err));
    assert(BRepCheck_Analyzer(sHoop).IsValid() == Standard_True);

    // 3. Invalid member refusal & update rollback (ZERO ghost null-shape members!)
    TubeFrameAssembly a;
    BentTubeSpec badOverlap = hoopCollinear;
    badOverlap.piPoints = {{0, 0, 0}, {0, 0, 300}, {200, 0, 300}, {200, 0, 0}};
    assert(a.addBentTube(badOverlap, &err) < 0 && a.members().empty());

    CutWeldMemberSpec badZeroLen;
    badZeroLen.startPoint = Eigen::Vector3d::Zero(); badZeroLen.endPoint = Eigen::Vector3d::Zero();
    assert(a.addCutWeldMember(badZeroLen, &err) < 0 && a.members().empty());

    const int goodId = addCw(a, "Good", TubeRole::CrossBar, {0, 0, 0}, {300, 0, 0}, 38.0, 2.5);
    assert(goodId > 0 && a.members().size() == 1);
    CutWeldMemberSpec badWall = a.member(goodId)->cutWeldSpec;
    badWall.wallThicknessMm = 25.0; // >= OD / 2
    assert(!a.updateCutWeldMember(goodId, badWall, &err));
    assert(!a.member(goodId)->activeShape().IsNull());
    assert(std::abs(a.member(goodId)->wallThicknessMm() - 2.5) < 1e-6);

    std::cout << "[PASS] Collinear PI Points (4-pt straight relErr=" << relErr
              << ", U-hoop 0 false violations) & Invalid Member Refusal/Rollback\n";
}

} // namespace

int main()
{
    testOdSweepAllAnglesAndGaps();
    testBranchWiderThanHeaderAndOffsetBranch();
    testShortObliqueBraceAndFlipSingleSolid();
    testParallelGuardMiterOnBentArcAndUBend();
    testAutoNotchTiersFlipOverridesAndNearMiss();
    testCollinearPiPointsAndInvalidMemberRefusal();

    std::cout << "ALL TubeNotchEdgeCasesTest checks PASSED!\n";
    return 0;
}
