// tests/Unit/test_tube_notch_id_od_and_auto.cpp
// Spec 10 §4.2, §4.3 & §5.3 Headless TDD Gate: 2-Click Notch (4-Axis Laser ID vs OD),
// Bent Header IntCurvesFace, Miter, Flip Keep Side, Disjoint Guard & Auto-Notch All Roll Cage.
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
#include <gp_Vec.hxx>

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

Eigen::Vector3d computeCom(const TopoDS_Shape& shape)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt c = props.CentreOfMass();
    return Eigen::Vector3d(c.X(), c.Y(), c.Z());
}

struct IndependentRimAudit {
    int innerRimPoints = 0;
    int outerRimPoints = 0;
    double minInnerHeaderDistMm = std::numeric_limits<double>::infinity();
    double maxInnerHeaderDistMm = 0.0;
    double minOuterHeaderDistMm = std::numeric_limits<double>::infinity();
    double maxInnerPenetrationMm = 0.0;
    double maxContourFitErrMm = 0.0;
    double maxInnerAxialS = -std::numeric_limits<double>::infinity();
};

// Independently audits raw OCCT B-Rep cut edges against exact analytic straight-header formula.
IndependentRimAudit auditStraightNotchBRep(
    const TopoDS_Shape& notchedShape,
    const Eigen::Vector3d& branchOrigin,
    const Eigen::Vector3d& branchDir,
    double sJunction,
    double rInner,
    double rOuter,
    double alphaRad,
    double rCut)
{
    IndependentRimAudit audit;
    const Eigen::Vector3d hAxis = Eigen::Vector3d::UnitZ();
    const Eigen::Vector3d uHat = (hAxis - hAxis.dot(branchDir) * branchDir).normalized();
    const Eigen::Vector3d vHat = branchDir.cross(uHat).normalized();
    const double sinA = std::sin(alphaRad);
    const double cosA = std::cos(alphaRad);

    auto exactSafeS = [&](double phi) -> double {
        const double c = std::cos(phi);
        const double s = std::sin(phi);
        const double tauId = (rInner * c * cosA - std::sqrt(std::max(0.0, rCut * rCut - rInner * rInner * s * s))) / sinA;
        const double tauOd = (rOuter * c * cosA - std::sqrt(std::max(0.0, rCut * rCut - rOuter * rOuter * s * s))) / sinA;
        return sJunction + std::min(tauId, tauOd);
    };

    for (TopExp_Explorer eExp(notchedShape, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
        if (BRep_Tool::Degenerated(edge)) continue;

        BRepAdaptor_Curve curve(edge);
        const double first = curve.FirstParameter();
        const double last = curve.LastParameter();
        if (!std::isfinite(first) || !std::isfinite(last) || std::abs(last - first) <= 1e-9) continue;

        // Exclude longitudinal cylinder seam edges.
        gp_Pnt pMid;
        gp_Vec d1;
        curve.D1(0.5 * (first + last), pMid, d1);
        if (d1.Magnitude() > 1e-9) {
            const Eigen::Vector3d tan(d1.X(), d1.Y(), d1.Z());
            if (std::abs(tan.normalized().dot(branchDir)) > 0.995) continue;
        }

        constexpr int kSamples = 32;
        for (int i = 0; i <= kSamples; ++i) {
            const double u = first + (last - first) * (static_cast<double>(i) / kSamples);
            const gp_Pnt gp = curve.Value(u);
            const Eigen::Vector3d p(gp.X(), gp.Y(), gp.Z());
            const Eigen::Vector3d rel = p - branchOrigin;
            const double s = rel.dot(branchDir);
            if (s < 50.0) continue; // Skip untouched kept end-cap at s = 0

            const Eigen::Vector3d radial = rel - s * branchDir;
            const double r = radial.norm();
            const double dHeader = std::hypot(p.x(), p.y()); // Header axis is Z-axis
            const double phi = std::atan2(radial.dot(vHat), radial.dot(uHat));
            const double sExpected = exactSafeS(phi);

            if (std::abs(r - rInner) < 0.05) {
                ++audit.innerRimPoints;
                audit.minInnerHeaderDistMm = std::min(audit.minInnerHeaderDistMm, dHeader);
                audit.maxInnerHeaderDistMm = std::max(audit.maxInnerHeaderDistMm, dHeader);
                audit.maxInnerPenetrationMm = std::max(audit.maxInnerPenetrationMm, std::max(0.0, rCut - dHeader));
                audit.maxContourFitErrMm = std::max(audit.maxContourFitErrMm, std::abs(s - sExpected));
                audit.maxInnerAxialS = std::max(audit.maxInnerAxialS, s);
            } else if (std::abs(r - rOuter) < 0.05) {
                ++audit.outerRimPoints;
                audit.minOuterHeaderDistMm = std::min(audit.minOuterHeaderDistMm, dHeader);
                audit.maxContourFitErrMm = std::max(audit.maxContourFitErrMm, std::abs(s - sExpected));
            }
        }
    }
    return audit;
}

void testSpec10GateIdNotchAnglesAndGaps()
{
    const double anglesDeg[3] = {45.0, 60.0, 90.0};
    const double gapsMm[2] = {0.0, 1.0};

    for (double angleDeg : anglesDeg) {
        for (double gapMm : gapsMm) {
            TubeFrameAssembly assembly;

            CutWeldMemberSpec header;
            header.name = QStringLiteral("Header_48_3");
            header.role = TubeRole::MainHoop;
            header.startPoint = Eigen::Vector3d(0.0, 0.0, -350.0);
            header.endPoint = Eigen::Vector3d(0.0, 0.0, 350.0);
            header.outerDiameterMm = 48.3;
            header.wallThicknessMm = 3.0;
            const int headerId = assembly.addCutWeldMember(header);

            const double alphaRad = angleDeg * (M_PI / 180.0);
            const Eigen::Vector3d branchDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
            const Eigen::Vector3d branchStart = -300.0 * branchDir;
            const Eigen::Vector3d branchEnd = 40.0 * branchDir;

            CutWeldMemberSpec branch;
            branch.name = QStringLiteral("Branch_38");
            branch.role = TubeRole::CrossBar;
            branch.startPoint = branchStart;
            branch.endPoint = branchEnd;
            branch.outerDiameterMm = 38.0;
            branch.wallThicknessMm = 2.5;
            const int branchId = assembly.addCutWeldMember(branch);

            NotchRequest req;
            req.branchId = branchId;
            req.headerId = headerId;
            req.type = NotchType::Cope;
            req.wallMode = LaserWallMode::InnerDiameter;
            req.weldGapMm = gapMm;

            const NotchResult res = TubeNotchEngine::applyNotch(assembly, req);
            assert(res.success);
            assert(!res.notchedShape.IsNull());
            assert(BRepCheck_Analyzer(res.notchedShape).IsValid() == Standard_True);
            assert(std::abs(res.intersectionAngleDeg - angleDeg) < 0.1);
            assert(res.minInnerWallPenetrationMm == 0.0);
            assert(res.maxFitErrorMm <= 0.05);

            const double rCut = 0.5 * header.outerDiameterMm + gapMm;
            const IndependentRimAudit audit = auditStraightNotchBRep(
                res.notchedShape, branchStart, branchDir, 300.0, 16.5, 19.0, alphaRad, rCut);

            assert(audit.innerRimPoints >= 20);
            assert(audit.outerRimPoints >= 20);
            // Spec 10 §5.3 Gate: EXACT ZERO inner wall penetration & <= 0.05 mm contour fit error!
            assert(audit.minInnerHeaderDistMm >= rCut);
            assert(audit.minOuterHeaderDistMm >= rCut);
            assert(audit.maxInnerPenetrationMm == 0.0);
            assert(audit.maxContourFitErrMm <= 0.05);

            std::cout << "[PASS] Spec 10 §5.3 ID Cope (" << angleDeg << " deg, gap=" << gapMm
                      << " mm): minInnerDist=" << audit.minInnerHeaderDistMm
                      << " mm (Rcut=" << rCut << "), pen=" << audit.maxInnerPenetrationMm
                      << " mm, fitErr=" << audit.maxContourFitErrMm << " mm\n";
        }
    }
}

void testOdVsIdPhysicalDistinctionAt45Deg()
{
    TubeFrameAssembly assembly;

    CutWeldMemberSpec header;
    header.name = QStringLiteral("Header");
    header.startPoint = Eigen::Vector3d(0.0, 0.0, -350.0);
    header.endPoint = Eigen::Vector3d(0.0, 0.0, 350.0);
    header.outerDiameterMm = 48.3;
    header.wallThicknessMm = 3.0;
    const int headerId = assembly.addCutWeldMember(header);

    const double alphaRad = 45.0 * (M_PI / 180.0);
    const Eigen::Vector3d branchDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
    const Eigen::Vector3d branchStart = -300.0 * branchDir;
    const Eigen::Vector3d branchEnd = 40.0 * branchDir;

    CutWeldMemberSpec branch;
    branch.name = QStringLiteral("Branch45");
    branch.startPoint = branchStart;
    branch.endPoint = branchEnd;
    branch.outerDiameterMm = 38.0;
    branch.wallThicknessMm = 2.5;
    const int branchId = assembly.addCutWeldMember(branch);

    NotchRequest idReq;
    idReq.branchId = branchId;
    idReq.headerId = headerId;
    idReq.wallMode = LaserWallMode::InnerDiameter;
    const NotchResult idRes = TubeNotchEngine::applyNotch(assembly, idReq);
    assert(idRes.success);
    assert(BRepCheck_Analyzer(idRes.notchedShape).IsValid() == Standard_True);

    NotchRequest odReq = idReq;
    odReq.wallMode = LaserWallMode::OuterDiameter;
    const NotchResult odRes = TubeNotchEngine::applyNotch(assembly, odReq);
    assert(odRes.success);
    assert(BRepCheck_Analyzer(odRes.notchedShape).IsValid() == Standard_True);

    const double volId = TubeSolidBuilder::computeSolidVolumeMm3(idRes.notchedShape);
    const double volOd = TubeSolidBuilder::computeSolidVolumeMm3(odRes.notchedShape);
    assert(volId < volOd - 100.0);

    const double rCut = 0.5 * header.outerDiameterMm;
    const IndependentRimAudit idAudit = auditStraightNotchBRep(
        idRes.notchedShape, branchStart, branchDir, 300.0, 16.5, 19.0, alphaRad, rCut);
    const IndependentRimAudit odAudit = auditStraightNotchBRep(
        odRes.notchedShape, branchStart, branchDir, 300.0, 16.5, 19.0, alphaRad, rCut);

    // At 45 deg obtuse heel, OD inner rim stays right on R_cut (24.15 mm) while ID inner rim
    // pulls back radially to ~25.92 mm from header axis (so OD inner rim is strictly closer).
    assert(odAudit.maxInnerHeaderDistMm < idAudit.maxInnerHeaderDistMm - 1.0);

    std::cout << "[PASS] Test 2: ID vs OD physical distinction at 45 deg"
              << " (volID=" << volId << " < volOD=" << volOd
              << ", OD_maxInnerDist=" << odAudit.maxInnerHeaderDistMm
              << " < ID_maxInnerDist=" << idAudit.maxInnerHeaderDistMm << ")\n";
}

void testBentHeaderCurvedAndStraightNotch()
{
    TubeFrameAssembly assembly;
    BentTubeSpec hoop;
    hoop.name = QStringLiteral("BentMainHoop"); hoop.role = TubeRole::MainHoop;
    hoop.outerDiameterMm = 48.3; hoop.wallThicknessMm = 3.0; hoop.clrMm = 145.0; hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {{-400.0, 0.0, 0.0}, {-400.0, 0.0, 600.0}, {400.0, 0.0, 600.0}, {400.0, 0.0, 0.0}};
    const int hoopId = assembly.addBentTube(hoop);
    assert(hoopId > 0);

    // Branch A: meets curved 90-deg bend arc (center (-255,0,455), R=145)
    const Eigen::Vector3d bendMid(-255.0 - 145.0 * std::sqrt(0.5), 0.0, 455.0 + 145.0 * std::sqrt(0.5));
    const int braceBendId = addCw(assembly, "BraceOnBend", TubeRole::GussetBrace,
                                  bendMid + Eigen::Vector3d(0.0, 300.0, 0.0),
                                  bendMid - Eigen::Vector3d(0.0, 30.0, 0.0), 38.0, 2.5);
    NotchRequest bendReq;
    bendReq.branchId = braceBendId; bendReq.headerId = hoopId;
    bendReq.type = NotchType::Cope; bendReq.wallMode = LaserWallMode::InnerDiameter;
    const NotchResult bendRes = TubeNotchEngine::applyNotch(assembly, bendReq);
    assert(bendRes.success && BRepCheck_Analyzer(bendRes.notchedShape).IsValid() == Standard_True);
    assert(bendRes.minInnerWallPenetrationMm <= 0.01);

    auto independentInnerMinDist = [](const TopoDS_Shape& shape, auto skipPt, auto branchRad, auto headerDist) {
        double minDist = std::numeric_limits<double>::infinity();
        int count = 0;
        for (TopExp_Explorer e(shape, TopAbs_EDGE); e.More(); e.Next()) {
            const TopoDS_Edge ed = TopoDS::Edge(e.Current());
            if (BRep_Tool::Degenerated(ed)) continue;
            BRepAdaptor_Curve c(ed);
            const double f = c.FirstParameter(), l = c.LastParameter();
            if (!std::isfinite(f) || !std::isfinite(l) || std::abs(l - f) <= 1e-9) continue;
            for (int i = 0; i <= 24; ++i) {
                const gp_Pnt gp = c.Value(f + (l - f) * (static_cast<double>(i) / 24.0));
                const Eigen::Vector3d p(gp.X(), gp.Y(), gp.Z());
                if (skipPt(p) || std::abs(branchRad(p) - 16.5) >= 0.06) continue;
                ++count;
                minDist = std::min(minDist, headerDist(p));
            }
        }
        assert(count >= 16);
        return minDist;
    };

    const Eigen::Vector3d arcCenter(-255.0, 0.0, 455.0);
    const double minBendInnerDist = independentInnerMinDist(
        bendRes.notchedShape,
        [](const Eigen::Vector3d& p) { return p.y() > 200.0; },
        [&](const Eigen::Vector3d& p) { return std::hypot(p.x() - bendMid.x(), p.z() - bendMid.z()); },
        [&](const Eigen::Vector3d& p) { return std::hypot(std::hypot(p.x() - arcCenter.x(), p.z() - arcCenter.z()) - 145.0, p.y()); });
    assert(minBendInnerDist >= 24.15 - 1e-3);

    // Branch B: meets the straight leg of MainHoop
    const int braceLegId = addCw(assembly, "BraceOnLeg", TubeRole::CrossBar, {-100.0, 0.0, 300.0}, {-410.0, 0.0, 300.0}, 38.0, 2.5);
    NotchRequest legReq = bendReq; legReq.branchId = braceLegId;
    const NotchResult legRes = TubeNotchEngine::applyNotch(assembly, legReq);
    assert(legRes.success && BRepCheck_Analyzer(legRes.notchedShape).IsValid() == Standard_True);
    assert(legRes.minInnerWallPenetrationMm <= 0.005);

    const double minLegInnerDist = independentInnerMinDist(
        legRes.notchedShape,
        [](const Eigen::Vector3d& p) { return p.x() > -200.0; },
        [](const Eigen::Vector3d& p) { return std::hypot(p.y(), p.z() - 300.0); },
        [](const Eigen::Vector3d& p) { return std::hypot(p.x() + 400.0, p.y()); });
    assert(minLegInnerDist >= 24.15 - 1e-3);

    std::cout << "[PASS] Test 3: BentTube Header (toroidal + straight) ID Cope"
              << " (indepBendDist=" << minBendInnerDist << " mm, indepLegDist=" << minLegInnerDist << " mm)\n";
}

void testMiterFlipAndDisjointGuard()
{
    TubeFrameAssembly assembly;
    const int id1 = addCw(assembly, "Miter1", TubeRole::Custom, {-300.0, 0.0, 0.0}, {30.0, 0.0, 0.0}, 38.0, 2.5);
    const int id2 = addCw(assembly, "Miter2", TubeRole::Custom, {0.0, -300.0, 0.0}, {0.0, 30.0, 0.0}, 38.0, 2.5);
    const double volRaw1 = TubeSolidBuilder::computeSolidVolumeMm3(assembly.member(id1)->activeShape());
    const double volRaw2 = TubeSolidBuilder::computeSolidVolumeMm3(assembly.member(id2)->activeShape());

    NotchRequest miterReq1;
    miterReq1.branchId = id1; miterReq1.headerId = id2; miterReq1.type = NotchType::Miter; miterReq1.weldGapMm = 1.0;
    const NotchResult mr1 = TubeNotchEngine::applyNotch(assembly, miterReq1);
    assert(mr1.success && BRepCheck_Analyzer(mr1.notchedShape).IsValid() == Standard_True);
    assert(TubeSolidBuilder::computeSolidVolumeMm3(mr1.notchedShape) < volRaw1 - 500.0);
    Bnd_Box b1; BRepBndLib::Add(mr1.notchedShape, b1);
    double x0, y0, z0, x1, y1, z1; b1.Get(x0, y0, z0, x1, y1, z1);
    assert(x1 < 22.0 && computeCom(mr1.notchedShape).x() < -50.0);

    NotchRequest miterReq2 = miterReq1; miterReq2.branchId = id2; miterReq2.headerId = id1;
    const NotchResult mr2 = TubeNotchEngine::applyNotch(assembly, miterReq2);
    assert(mr2.success && BRepCheck_Analyzer(mr2.notchedShape).IsValid() == Standard_True);
    assert(TubeSolidBuilder::computeSolidVolumeMm3(mr2.notchedShape) < volRaw2 - 500.0);
    Bnd_Box b2; BRepBndLib::Add(mr2.notchedShape, b2);
    b2.Get(x0, y0, z0, x1, y1, z1);
    assert(y1 < 22.0 && computeCom(mr2.notchedShape).y() < -50.0);

    BRepExtrema_DistShapeShape miterGap(mr1.notchedShape, mr2.notchedShape);
    assert(miterGap.IsDone() && miterGap.Value() >= 0.9 && miterGap.Value() <= 1.15);

    const int vhId = addCw(assembly, "VertHeader", TubeRole::MainHoop, {0.0, 500.0, -250.0}, {0.0, 500.0, 250.0}, 48.3, 3.0);
    const int cbId = addCw(assembly, "CrossBranch", TubeRole::CrossBar, {-250.0, 500.0, 0.0}, {250.0, 500.0, 0.0}, 38.0, 2.5);
    NotchRequest flipReq;
    flipReq.branchId = cbId; flipReq.headerId = vhId; flipReq.type = NotchType::Cope; flipReq.wallMode = LaserWallMode::InnerDiameter;
    const NotchResult normalRes = TubeNotchEngine::applyNotch(assembly, flipReq);
    assert(normalRes.success && BRepCheck_Analyzer(normalRes.notchedShape).IsValid() == Standard_True);
    flipReq.flipKeepSide = true;
    const NotchResult flippedRes = TubeNotchEngine::applyNotch(assembly, flipReq);
    assert(flippedRes.success && BRepCheck_Analyzer(flippedRes.notchedShape).IsValid() == Standard_True);
    const Eigen::Vector3d comNormal = computeCom(normalRes.notchedShape), comFlipped = computeCom(flippedRes.notchedShape);
    assert(comNormal.x() * comFlipped.x() < -1000.0);

    const int farId = addCw(assembly, "FarTube", TubeRole::Custom, {1000.0, 1000.0, 0.0}, {1000.0, 1500.0, 0.0}, 38.0, 2.5);
    NotchRequest disjointReq; disjointReq.branchId = farId; disjointReq.headerId = vhId;
    const NotchResult disjointRes = TubeNotchEngine::applyNotch(assembly, disjointReq);
    assert(!disjointRes.success && disjointRes.errorCode == QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"));

    std::cout << "[PASS] Test 4: Miter Joint (90 deg, gap=" << miterGap.Value()
              << " mm), Flip Keep Side (COM.x=" << comNormal.x() << " vs " << comFlipped.x()
              << ") & Disjoint ERR_TUBES_DO_NOT_INTERSECT\n";
}

void testAutoNotchAllRollCageFrame()
{
    TubeFrameAssembly assembly;
    BentTubeSpec hoop;
    hoop.name = QStringLiteral("MainHoop"); hoop.role = TubeRole::MainHoop;
    hoop.outerDiameterMm = 48.3; hoop.wallThicknessMm = 3.0; hoop.clrMm = 145.0; hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {{-400.0, 0.0, 0.0}, {-400.0, 0.0, 750.0}, {400.0, 0.0, 750.0}, {400.0, 0.0, 0.0}};
    const int hoopId = assembly.addBentTube(hoop);
    const int crossId = addCw(assembly, "CrossBar", TubeRole::CrossBar, {-410.0, 0.0, 350.0}, {410.0, 0.0, 350.0}, 38.0, 2.5);
    const int doorId = addCw(assembly, "DoorBar", TubeRole::DoorBar, {-400.0, 300.0, 200.0}, {-400.0, -10.0, 510.0}, 38.0, 2.5);
    const int miterAId = addCw(assembly, "MiterCornerA", TubeRole::Custom, {-250.0, 500.0, 0.0}, {25.0, 500.0, 0.0}, 38.0, 2.5);
    const int miterBId = addCw(assembly, "MiterCornerB", TubeRole::Custom, {0.0, 250.0, 0.0}, {0.0, 525.0, 0.0}, 38.0, 2.5);

    AutoNotchOptions opts; opts.wallMode = LaserWallMode::InnerDiameter; opts.weldGapMm = 0.0;
    const AutoNotchReport report = AutoNotchSolver::solve(assembly, opts);
    assert(report.failed == 0 && report.succeeded >= 4 && report.totalJunctions == report.succeeded);
    assert(assembly.member(hoopId) != nullptr && !assembly.member(hoopId)->hasNotch);

    const TubeFrameMember* crossMember = assembly.member(crossId);
    assert(crossMember != nullptr && crossMember->hasNotch);
    Bnd_Box crossBox; BRepBndLib::Add(crossMember->activeShape(), crossBox);
    double xMin = 0, yMin = 0, zMin = 0, xMax = 0, yMax = 0, zMax = 0;
    crossBox.Get(xMin, yMin, zMin, xMax, yMax, zMax);
    assert(xMin > -385.0 && xMin < -370.0 && xMax > 370.0 && xMax < 385.0);
    assert(assembly.member(doorId)->hasNotch && assembly.member(miterAId)->hasNotch && assembly.member(miterBId)->hasNotch);

    bool sawMiterRecord = false;
    for (const AutoNotchJunctionRecord& rec : report.junctions) {
        assert(rec.success);
        if (rec.resolvedType == NotchType::Miter) sawMiterRecord = true;
    }
    assert(sawMiterRecord);
    for (const TubeFrameMember& m : assembly.members()) {
        assert(!m.activeShape().IsNull() && BRepCheck_Analyzer(m.activeShape()).IsValid() == Standard_True);
    }

    std::cout << "[PASS] Test 5: Auto-Notch All Roll Cage Frame"
              << " (total=" << report.totalJunctions << ", succeeded=" << report.succeeded
              << ", failed=" << report.failed << ", CrossBar X=[" << xMin << ", " << xMax << "])\n";
}

} // namespace

int main()
{
    testSpec10GateIdNotchAnglesAndGaps();
    testOdVsIdPhysicalDistinctionAt45Deg();
    testBentHeaderCurvedAndStraightNotch();
    testMiterFlipAndDisjointGuard();
    testAutoNotchAllRollCageFrame();

    std::cout << "ALL TubeNotchIdOdAndAutoTest checks PASSED!\n";
    return 0;
}
