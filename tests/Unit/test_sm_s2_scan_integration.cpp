// tests/Unit/test_sm_s2_scan_integration.cpp
// SM-S2 Scan Integration TDD Suite: GB-SM-13 (Base Flange on 18 deg STL FitPlane + Edge Flange Up-to-STL
// with Weld Gap = 1.000 +/- 0.050 mm, zero negative penetration, StlCollisionClearanceMap green +1.0mm).
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>

#include <Eigen/Geometry>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

constexpr double kPi = 3.14159265358979323846;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

void expectNear(double actual, double expected, double tol, const char* msg) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
        std::cerr << "[FAIL] " << msg << ": actual=" << actual
                  << ", expected=" << expected << ", tol=" << tol << "\n";
        std::exit(1);
    }
}

void pushTri(std::vector<float>& verts, std::vector<float>& normals,
             const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
    const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
    const Eigen::Vector3d pts[3] = {a, b, c};
    for (const auto& p : pts) {
        verts.push_back(static_cast<float>(p.x()));
        verts.push_back(static_cast<float>(p.y()));
        verts.push_back(static_cast<float>(p.z()));
    }
    normals.push_back(static_cast<float>(n.x()));
    normals.push_back(static_cast<float>(n.y()));
    normals.push_back(static_cast<float>(n.z()));
}

void testGbSm13TiltedFitPlaneAndUpToStlEdgeFlange() {
    // Build a realistic 18-deg tilted chassis floor + oblique curved overhead frame STL mesh
    const double tiltRad = 18.0 * kPi / 180.0;
    const Eigen::Vector3d nFloor(std::sin(tiltRad), 0.0, std::cos(tiltRad));
    const Eigen::Vector3d uFloor(std::cos(tiltRad), 0.0, -std::sin(tiltRad));
    const Eigen::Vector3d vFloor(0.0, 1.0, 0.0);
    const Eigen::Vector3d originFloor(10.0, -5.0, 20.0);

    std::vector<Eigen::Vector3d> floorPts;
    std::vector<float> roofVerts;
    std::vector<float> roofNormals;

    for (int i = 0; i < 6; ++i) {
        for (int j = 0; j < 6; ++j) {
            const double u = i * 20.0;
            const double v = j * 16.0;
            floorPts.push_back(originFloor + u * uFloor + v * vFloor);
        }
    }

    // 1. FitPlane1 via IRLS on 18-deg floor
    Scan::PlaneFitOptions fitOpts;
    fitOpts.preferredNormalHint = nFloor;
    const Scan::PlaneFitResult fit = Scan::fitPlaneIrls(floorPts, fitOpts);
    expect(fit.valid && fit.rmsErrorMm < 0.01, "FitPlane1 18 deg valid");

    bool planeOk = false;
    const Geometry::Plane fitPlane = BaseFlangeBuilder::planeFromScanFit(fit, &planeOk);
    expect(planeOk, "planeFromScanFit valid");

    // Build overhead slanted STL chassis rail directly above fitPlane's u in [60, 140], v in [-10, 95]
    // height H(v) = 42.0 + 0.15 * v (sloped 42 -> 54 mm across 80 mm edge width)
    const int nu = 20;
    const int nv = 24;
    const Geometry::Vector3 fitNorm = fitPlane.normal();
    auto evalRoof = [&](double u, double v) -> Eigen::Vector3d {
        const double h = 42.0 + 0.15 * v;
        const Geometry::Point3 wp = fitPlane.toWorld3D(u, v) + fitNorm * h;
        return Eigen::Vector3d(wp.x(), wp.y(), wp.z());
    };
    for (int iu = 0; iu < nu; ++iu) {
        const double u0 = 60.0 + iu * 4.0;
        const double u1 = u0 + 4.0;
        for (int iv = 0; iv < nv; ++iv) {
            const double v0 = -10.0 + iv * 4.5;
            const double v1 = v0 + 4.5;
            const Eigen::Vector3d p00 = evalRoof(u0, v0);
            const Eigen::Vector3d p10 = evalRoof(u1, v0);
            const Eigen::Vector3d p11 = evalRoof(u1, v1);
            const Eigen::Vector3d p01 = evalRoof(u0, v1);
            pushTri(roofVerts, roofNormals, p00, p11, p10);
            pushTri(roofVerts, roofNormals, p00, p01, p11);
        }
    }

    auto roofMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(roofVerts), std::move(roofNormals));
    expect(roofMesh && !roofMesh->empty(), "Synthetic STL roof mesh valid");
    auto roofBvh = Scan::ScanBvh::build(roofMesh);
    expect(roofBvh && !roofBvh->empty(), "Roof ScanBvh built");

    // 2. Build Base Flange (100 x 80 x 2.0 mm) on FitPlane1
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("ScanBracket_SM1");
    part.activeRule = rule;

    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {100.0, 0.0}, {100.0, 80.0}, {0.0, 80.0}}};
    bf.hostPlane = fitPlane;
    bf.hostReferenceName = QStringLiteral("FitPlane1 (STL 18 deg)");

    SheetOpRecord op1;
    op1.id = 1;
    op1.kind = SheetOpKind::BaseFlange;
    op1.name = QStringLiteral("Base-Flange1");
    op1.baseFlange = bf;
    part.operations.push_back(op1);

    QString err;
    expect(part.rebuild(&err), "GB-SM-13 Base Flange on FitPlane1 rebuild PASS");

    // 3. Bend Edge Flange in Up-to-STL mode with Weld Gap = 1.00 mm
    EdgeFlangeScanTarget scanTarget;
    scanTarget.rawMesh = roofMesh;
    scanTarget.bvh = roofBvh;

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {1}; // Edge at u = 100, v in [0..80] directly beneath sloped STL roof
    ef.angleDeg = 90.0;
    ef.lengthMm = 50.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.endCondition = EdgeFlangeEndCondition::UpToStl;
    ef.weldGapMm = 1.00;
    ef.direction = BendDirection::Up;

    const EdgeFlangeResult res = EdgeFlangeBuilder::apply(part, ef, &scanTarget, 2);
    expect(res.valid, "GB-SM-13 Edge Flange Up-to-STL must succeed");
    expect(BRepCheck_Analyzer(res.foldedShape).IsValid(), "GB-SM-13 BRepCheck PASS");
    expectNear(res.minStlClearanceMm, 1.000, 0.050, "GB-SM-13 min STL clearance = 1.000 +/- 0.050 mm");
    expectNear(res.maxStlClearanceMm, 1.000, 0.050, "GB-SM-13 max STL clearance = 1.000 +/- 0.050 mm");
    expect(res.minStlClearanceMm >= 0.950, "GB-SM-13 zero negative penetration (>= +0.95 mm)");

    // Verify 2D flange node retains sloped/trimmed top profile along width
    const FlangeFaceNode* child = part.findFlangeById(res.addedFlangeIds.front());
    expect(child != nullptr && !child->stlProfileHeightsMm.empty(),
           "GB-SM-13 flange node preserves Up-to-STL trimmed top contour");
    expect(child->stlProfileHeightsMm.back() - child->stlProfileHeightsMm.front() > 8.0,
           "GB-SM-13 sloped top profile follows oblique STL roof (~12 mm rise across 80 mm)");

    // 4. Cross-verify with TubeCore::StlCollisionClearanceMap (zero collisions, positive clearance ~ +1.0 mm)
    TubeCore::StlClearanceContext ctx;
    ctx.rawMesh = roofMesh;
    ctx.bvh = roofBvh;
    const auto cmap = TubeCore::StlCollisionClearanceMap::evaluate({part.foldedShape}, ctx, 4.0, 0.5);
    expect(cmap.valid, "GB-SM-13 StlCollisionClearanceMap valid");
    expect(cmap.collisionCount == 0, "GB-SM-13 zero negative STL collisions");
    expect(cmap.minClearanceMm >= 0.90 && cmap.minClearanceMm <= 1.15,
           "GB-SM-13 StlCollisionClearanceMap reports green ~ +1.0 mm clearance");

    // 5. Degenerate case: Up-to-STL with rays missing STL entirely returns explicit error
    EdgeFlangeSpec missSpec = ef;
    missSpec.edgeIndices = {3}; // Edge at u = 0 where no roof mesh exists
    SheetMetalPart missPart = part;
    const EdgeFlangeResult missRes = EdgeFlangeBuilder::apply(missPart, missSpec, &scanTarget, 3);
    expect(!missRes.valid && missRes.errorCode == QStringLiteral("ERR_STL_NO_INTERSECTION"),
           "Up-to-STL with no STL hit must return ERR_STL_NO_INTERSECTION");

    std::cout << "[PASS] GB-SM-13 FitPlane (18 deg) + Edge Flange Up-to-STL (1.000 +/- 0.050 mm) + ClearanceMap\n";
}

} // namespace

int main() {
    testGbSm13TiltedFitPlaneAndUpToStlEdgeFlange();
    std::cout << "[ALL PASS] SheetMetalScanIntegrationTest (SM-S2)\n";
    return 0;
}
