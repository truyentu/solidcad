// tests/Unit/test_sf_w2_s3_g2_curve3d_persist.cpp
// Layer 2 Headless TDD Suite for Surface / Sub-D Wave 2 Chặng W2-S3:
//   GB-SF-W2-08: OcctCadG2CurvatureMatcher (Cylinder + Torus + TopLoc/Reversed/Pin: G0<=0.05mm, G1<=0.5deg, G2<=5%)
//   GB-SF-W2-09: OcctSubD3DCurveExtractor + SubD3DCurveFeature (C2 cubic <=0.01mm, crease>=10 split, -> SweepFeature Ø8mm + auto-update)
//   GB-SF-W2-10: .tcproj v3 wave2Ext (LOD L2 + PowerShell + Dimensions) + SubD3DCurveFeature + SweepFeature + SHA invalidation + Wave 1 compat + VerifierLoop Oracles 6-7
//   GB-SF-W2-NEG-04: 1-ring / pinned-ring2 G2 -> WARN_G2_UNDERCONSTRAINED_RING + corrupt/NaN wave2Ext rejected with zero mutation
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDWave2Primitives.h>
#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include <TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_PointsToBSplineSurface.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_Shape.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Plane.hxx>
#include <Geom_ToroidalSurface.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;
using namespace TubeCAD::Model;
using namespace TubeCAD::Workspace;

namespace {

constexpr double kPi = 3.14159265358979323846;

bool hasDiagCode(const SandboxVerifyReport& rep, const QString& code)
{
    for (const auto& d : rep.diagnostics) {
        if (d.code == code) return true;
    }
    return false;
}

Eigen::Vector3d shapeCentroid(const TopoDS_Shape& shape)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt c = props.CentreOfMass();
    return {c.X(), c.Y(), c.Z()};
}

SubDCage makeCylExtensionPatch(double R, double uMin, double uMax, double zStart,
                               int nU, int nV, double posPerturbMm, double bowMm)
{
    SubDCage patch;
    for (int j = 0; j <= nV; ++j) {
        const double z = zStart + 16.0 * static_cast<double>(j);
        for (int i = 0; i <= nU; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(nU);
            const double theta = uMin + (uMax - uMin) * frac;
            double rOff = 0.0;
            if (j == 0) rOff = posPerturbMm;
            else if (j == 1) rOff = posPerturbMm + 3.5;
            else if (j == 2) rOff = bowMm;
            else rOff = bowMm * 0.5;
            const double zOff = (j == 0) ? (1.5 * std::sin(kPi * frac)) : 0.0;
            patch.addVertex({(R + rOff) * std::cos(theta), (R + rOff) * std::sin(theta), z + zOff});
        }
    }
    for (int j = 0; j < nV; ++j) {
        for (int i = 0; i < nU; ++i) {
            const int v00 = j * (nU + 1) + i;
            patch.addFace({v00, v00 + 1, v00 + nU + 2, v00 + nU + 1});
        }
    }
    return patch;
}

void testGbSfW208G2CurvatureMatchCylinderAndTorus()
{
    std::cout << "[W2-S3-1] GB-SF-W2-08 G2 Curvature Match on Cylinder, Torus & Transformed/Reversed Face...\n";

    // A. Cylinder R = 80 mm (kappa_theta = -1/80, kappa_z = 0)
    const double R = 80.0;
    const double uMin = -kPi / 6.0, uMax = +kPi / 6.0;
    const double vMin = -30.0, vMax = +30.0;
    Handle(Geom_CylindricalSurface) cylSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), R);
    BRepBuilderAPI_MakeFace cylMaker(cylSurf, uMin, uMax, vMin, vMax, 1e-6);
    assert(cylMaker.IsDone());
    const TopoDS_Face cylFace = cylMaker.Face();

    TopoDS_Edge cylTopEdge;
    for (TopExp_Explorer eExp(cylFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        GProp_GProps props; BRepGProp::LinearProperties(e, props);
        if (props.Mass() > 10.0 && std::abs(props.CentreOfMass().Z() - vMax) < 1.0) {
            cylTopEdge = e; break;
        }
    }
    assert(!cylTopEdge.IsNull());

    const int nU = 6, nV = 4;
    SubDCage cylPatch = makeCylExtensionPatch(R, uMin, uMax, vMax, nU, nV, 2.5, 9.0);
    std::vector<int> borderChain;
    for (int i = 0; i <= nU; ++i) borderChain.push_back(i);

    const CadG2MatchResult cylRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(cylPatch, borderChain, cylTopEdge, cylFace);
    std::cout << "  Cylinder G2: ok=" << cylRes.ok << " iters=" << cylRes.iterations
              << " maxG0=" << cylRes.maxG0ErrorMm << "mm maxG1=" << cylRes.maxG1AngleDeg
              << "deg maxG2Rel=" << (cylRes.maxG2RelError * 100.0) << "% maxG2Abs=" << cylRes.maxG2AbsDiffInvMm
              << " (r0/r1/r2=" << cylRes.ring0Count << "/" << cylRes.ring1Count << "/" << cylRes.ring2Count
              << ") code=" << cylRes.diagnosticCode << std::endl;
    assert(cylRes.ok && !cylRes.underconstrainedRing && cylRes.ring2Count > 0);
    assert(cylRes.meetsG0Tol && cylRes.maxG0ErrorMm <= 0.05);
    assert(cylRes.meetsG1Tol && cylRes.maxG1AngleDeg <= 0.5);
    assert(cylRes.meetsG2Tol && cylRes.maxG2RelError <= 0.05 && cylRes.maxG2AbsDiffInvMm <= 0.002);

    // B. Doubly-curved Torus (R_major = 100 mm, r_minor = 35 mm) — non-zero curvature in BOTH directions!
    const double Rmaj = 100.0, rMin = 35.0;
    const double tu0 = -kPi / 8.0, tu1 = +kPi / 8.0;
    const double tv0 = -kPi / 4.0, tv1 = +kPi / 9.0; // +20 deg minor angle seam
    Handle(Geom_ToroidalSurface) torSurf = new Geom_ToroidalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), Rmaj, rMin);
    BRepBuilderAPI_MakeFace torMaker(torSurf, tu0, tu1, tv0, tv1, 1e-6);
    assert(torMaker.IsDone());
    const TopoDS_Face torFace = torMaker.Face();

    const double expectedSeamZ = rMin * std::sin(tv1);
    TopoDS_Edge torSeamEdge;
    for (TopExp_Explorer eExp(torFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        GProp_GProps props; BRepGProp::LinearProperties(e, props);
        if (props.Mass() > 15.0 && std::abs(props.CentreOfMass().Z() - expectedSeamZ) < 1.5) {
            torSeamEdge = e; break;
        }
    }
    assert(!torSeamEdge.IsNull());

    // Build 6x4 patch extending past tv1 with perturbed pos, tangent & flattened minor curvature
    SubDCage torPatch;
    for (int j = 0; j <= nV; ++j) {
        const double tv = tv1 + (kPi / 12.0) * static_cast<double>(j);
        for (int i = 0; i <= nU; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(nU);
            const double tu = tu0 + (tu1 - tu0) * frac;
            // Deliberately distort minor radius (+2 mm at j=0, +5 mm flattened at j=2)
            const double rEff = rMin + ((j == 0) ? 2.0 : ((j == 1) ? 4.0 : ((j == 2) ? 6.5 : 3.0)));
            const double rho = Rmaj + rEff * std::cos(tv);
            const double z = rEff * std::sin(tv) + ((j == 0) ? 1.0 * std::sin(kPi * frac) : 0.0);
            torPatch.addVertex({rho * std::cos(tu), rho * std::sin(tu), z});
        }
    }
    for (int j = 0; j < nV; ++j) {
        for (int i = 0; i < nU; ++i) {
            const int v00 = j * (nU + 1) + i;
            torPatch.addFace({v00, v00 + 1, v00 + nU + 2, v00 + nU + 1});
        }
    }

    const CadG2MatchResult torRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(torPatch, borderChain, torSeamEdge, torFace);
    std::cout << "  Torus G2: ok=" << torRes.ok << " iters=" << torRes.iterations
              << " maxG0=" << torRes.maxG0ErrorMm << "mm maxG1=" << torRes.maxG1AngleDeg
              << "deg maxG2Rel=" << (torRes.maxG2RelError * 100.0) << "% maxG2Abs=" << torRes.maxG2AbsDiffInvMm
              << " code=" << torRes.diagnosticCode << std::endl;
    assert(torRes.ok && !torRes.underconstrainedRing);
    assert(torRes.meetsG0Tol && torRes.maxG0ErrorMm <= 0.05);
    assert(torRes.meetsG1Tol && torRes.maxG1AngleDeg <= 0.5);
    assert(torRes.meetsG2Tol && torRes.maxG2RelError <= 0.05);

    // C. Rigid-transformed + TopAbs_REVERSED cylinder face + pinned ring-3 protection
    gp_Trsf trsf;
    trsf.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 0.45);
    gp_Trsf trTrans;
    trTrans.SetTranslation(gp_Vec(40.0, -25.0, 15.0));
    trsf.PreMultiply(trTrans);
    const TopoDS_Face movedRevFace = TopoDS::Face(BRepBuilderAPI_Transform(cylFace, trsf, Standard_True).Shape().Reversed());
    const TopoDS_Edge movedEdge = TopoDS::Edge(BRepBuilderAPI_Transform(cylTopEdge, trsf, Standard_True).Shape());
    SubDCage movedPatch = cylPatch;
    for (auto& v : movedPatch.vertices()) {
        gp_Pnt p(v.x(), v.y(), v.z());
        p.Transform(trsf);
        v = {p.X(), p.Y(), p.Z()};
    }
    const int pinnedV = 3 * (nU + 1) + 3; // ring-3 interior vertex
    movedPatch.setVertexPinned(pinnedV, true);
    const Eigen::Vector3d pinnedPosBefore = movedPatch.vertices()[static_cast<size_t>(pinnedV)];

    const CadG2MatchResult movedRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(movedPatch, borderChain, movedEdge, movedRevFace);
    assert(movedRes.ok && movedRes.maxG0ErrorMm <= 0.05 && movedRes.maxG1AngleDeg <= 0.5 && movedRes.maxG2RelError <= 0.05);
    assert((movedRes.matchedCage.vertices()[static_cast<size_t>(pinnedV)] - pinnedPosBefore).norm() == 0.0);

    // D. Closed 360° cylindrical sleeve (chainIsClosed == true -> ALL faces evaluate both kB & kP!)
    {
        BRepBuilderAPI_MakeFace fullCylMaker(cylSurf, 0.0, 2.0 * kPi, vMin, vMax, 1e-6);
        assert(fullCylMaker.IsDone());
        const TopoDS_Face fullCylFace = fullCylMaker.Face();
        TopoDS_Edge fullTopEdge;
        for (TopExp_Explorer eExp(fullCylFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
            GProp_GProps props; BRepGProp::LinearProperties(e, props);
            if (props.Mass() > 100.0 && std::abs(props.CentreOfMass().Z() - vMax) < 1.0) { fullTopEdge = e; break; }
        }
        assert(!fullTopEdge.IsNull());

        const int nSeg = 12, nRings = 4;
        SubDCage sleeve;
        for (int j = 0; j <= nRings; ++j) {
            const double z = vMax + 15.0 * static_cast<double>(j);
            const double rOff = (j == 0) ? 2.0 : ((j == 1) ? 4.5 : ((j == 2) ? 7.0 : 3.5));
            for (int i = 0; i < nSeg; ++i) {
                const double th = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(nSeg);
                sleeve.addVertex({(R + rOff) * std::cos(th), (R + rOff) * std::sin(th), z});
            }
        }
        for (int j = 0; j < nRings; ++j) {
            for (int i = 0; i < nSeg; ++i) {
                const int iNext = (i + 1) % nSeg;
                sleeve.addFace({j * nSeg + i, j * nSeg + iNext, (j + 1) * nSeg + iNext, (j + 1) * nSeg + i});
            }
        }
        std::vector<int> closedChain;
        for (int i = 0; i <= nSeg; ++i) closedChain.push_back(i % nSeg);
        const CadG2MatchResult closedRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(sleeve, closedChain, fullTopEdge, fullCylFace);
        std::cout << "  Closed360 G2: ok=" << closedRes.ok << " iters=" << closedRes.iterations
                  << " maxG0=" << closedRes.maxG0ErrorMm << "mm maxG1=" << closedRes.maxG1AngleDeg
                  << "deg maxG2Rel=" << (closedRes.maxG2RelError * 100.0) << "% (r0/r1/r2="
                  << closedRes.ring0Count << "/" << closedRes.ring1Count << "/" << closedRes.ring2Count << ")\n";
        assert(closedRes.ok && !closedRes.underconstrainedRing);
        assert(closedRes.maxG0ErrorMm <= 0.05 && closedRes.maxG1AngleDeg <= 0.5 && closedRes.maxG2RelError <= 0.05);
    }
    std::cout << "  PASS (Cylinder + Torus + Transformed/Reversed/Pinned + Closed360)\n";
}

void testGbSfW209SubD3DCurveAndSweepAutoUpdate()
{
    std::cout << "[W2-S3-2] GB-SF-W2-09 SubD3DCurveExtractor + SubD3DCurveFeature -> SweepFeature Ø8mm + Auto-Update...\n";

    // Hard invariant: FeatureRegistry::allDefinitions().size() == 17 & SubD3DCurveFeature in surfaceDefinitions
    const auto& reg = FeatureRegistry::instance();
    assert(reg.allDefinitions().size() == 17ULL);
    assert(reg.surfaceDefinitions().size() == 4ULL);
    assert(reg.findByTypeId(QStringLiteral("surface.subd_3d_curve")) != nullptr);

    // 1. Open smooth curved edge chain fed in SCRAMBLED order -> Sweep Ø8mm -> Edit parent -> Auto-recompute!
    PartDocument doc;
    SubDCage cage = SubDCage::makeCurvedOpenPatch(200.0, 140.0, 6, 4, 22.0);
    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("CurvedFairing"));
    subd->setCage(cage);
    subd->setKeepOpenShell(true);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));

    // Middle row j=2 vertices: 2*7 + i (i = 0..6), pass edges in SCRAMBLED order & reversed directions!
    const int row2 = 2 * 7;
    const std::vector<EdgePair> scrambledEdges = {
        {row2 + 2, row2 + 3}, {row2 + 1, row2 + 0}, {row2 + 4, row2 + 5},
        {row2 + 1, row2 + 2}, {row2 + 4, row2 + 3}, {row2 + 5, row2 + 6}
    };

    auto curveFeat = std::make_unique<SubD3DCurveFeature>(doc.nextObjectId());
    curveFeat->setName(QStringLiteral("FairingTrimCurve3D"));
    curveFeat->setSourceFeature(subdPtr);
    curveFeat->setSelectedEdges(scrambledEdges);
    SubD3DCurveFeature* curvePtr = curveFeat.get();
    doc.addFeature(std::move(curveFeat));
    doc.recompute();

    assert(subdPtr->isValid() && curvePtr->isValid() && curvePtr->hasShape());
    assert(!curvePtr->isClosed() && curvePtr->edgeCount() == 1);
    assert(curvePtr->orderedEdges().size() == 6ULL);
    assert(curvePtr->maxDeviationMm() <= 0.01);
    assert(BRepCheck_Analyzer(curvePtr->shape()).IsValid() == Standard_True);
    // SubD3DCurveFeature MUST NOT pollute BodyRegistry as a Solid/Shell!
    assert(doc.bodyRegistry().activeCount() == 1);

    // Verify underlying edge is C2 cubic B-Spline
    {
        TopTools_IndexedMapOfShape eMap;
        TopExp::MapShapes(curvePtr->shape(), TopAbs_EDGE, eMap);
        assert(eMap.Extent() == 1);
        double f = 0.0, l = 0.0;
        Handle(Geom_Curve) gc = BRep_Tool::Curve(TopoDS::Edge(eMap(1)), f, l);
        Handle(Geom_BSplineCurve) bs = Handle(Geom_BSplineCurve)::DownCast(gc);
        assert(!bs.IsNull() && bs->Degree() == 3 && bs->Continuity() >= GeomAbs_C2);
    }

    // Feed directly into SweepFeature::setPathEdgeRefs(...) with CircularProfile Ø8.0 mm!
    const std::vector<TopoRef> pathRefs = curvePtr->capturePathEdgeRefs();
    assert(pathRefs.size() == 1ULL && pathRefs.front().role == TopoRole::GenericEdge);

    auto sweep = std::make_unique<SweepFeature>(doc.nextObjectId());
    sweep->setName(QStringLiteral("RubberBeadSweep8mm"));
    sweep->setProfileMode(SweepProfileMode::CircularProfile);
    sweep->setCircularDiameterMm(8.0);
    sweep->setPathEdgeRefs(pathRefs, curvePtr);
    SweepFeature* sweepPtr = sweep.get();
    doc.addFeature(std::move(sweep));
    doc.recompute();

    assert(sweepPtr->isValid() && sweepPtr->hasShape());
    assert(BRepCheck_Analyzer(sweepPtr->shape()).IsValid() == Standard_True);
    const double volBefore = SurfaceBRepOps::computeVolumeMm3(sweepPtr->shape());
    const double expectedVol = kPi * 16.0 * curvePtr->totalLengthMm();
    const double volDiffPct = std::abs(volBefore - expectedVol) / expectedVol * 100.0;
    const Eigen::Vector3d cenBefore = shapeCentroid(sweepPtr->shape());
    std::cout << "  Curve3D dev=" << curvePtr->maxDeviationMm() << "mm len=" << curvePtr->totalLengthMm()
              << "mm | Sweep Ø8 vol=" << volBefore << " mm3 (analytic diff=" << volDiffPct << "%)" << std::endl;
    assert(volDiffPct < 2.0);
    assert(doc.bodyRegistry().activeCount() == 2); // Open fairing shell + Swept rubber bead solid

    // Edit parent SubDSurfaceFeature: pull middle ridge up +20 mm in Z & stretch bulge -> BOTH curve & sweep MUST auto-update!
    SubDCage editedCage = cage;
    for (int i = 0; i <= 6; ++i) {
        editedCage.vertices()[static_cast<size_t>(row2 + i)].z() += 20.0;
    }
    subdPtr->setCage(editedCage);
    doc.markDirty(subdPtr->id());
    doc.recompute();

    assert(subdPtr->isValid() && curvePtr->isValid() && sweepPtr->isValid());
    assert(BRepCheck_Analyzer(curvePtr->shape()).IsValid() == Standard_True);
    assert(BRepCheck_Analyzer(sweepPtr->shape()).IsValid() == Standard_True);
    assert(curvePtr->maxDeviationMm() <= 0.01);
    const Eigen::Vector3d cenAfter = shapeCentroid(sweepPtr->shape());
    const double zShift = cenAfter.z() - cenBefore.z();
    std::cout << "  After parent Sub-D edit (+20mm Z): sweep centroid dZ=" << zShift << " mm\n";
    assert(zShift > 12.0 && zShift < 25.0);

    // 2. Hard corner splitting: closed boundary loop on 4x4 patch (4 sharp corners) + transverse crease >= 10.0
    {
        SubDCage rectPatch = SubDCage::makeCurvedOpenPatch(160.0, 120.0, 4, 4, 15.0);
        std::vector<EdgePair> bdyEdges;
        for (int i = 0; i < 4; ++i) bdyEdges.emplace_back(i, i + 1);
        for (int j = 0; j < 4; ++j) bdyEdges.emplace_back(j * 5 + 4, (j + 1) * 5 + 4);
        for (int i = 4; i > 0; --i) bdyEdges.emplace_back(4 * 5 + i, 4 * 5 + i - 1);
        for (int j = 4; j > 0; --j) bdyEdges.emplace_back(j * 5, (j - 1) * 5);
        const auto loopRes = OcctSubD3DCurveExtractor::extract(rectPatch, bdyEdges);
        assert(loopRes.ok && loopRes.isClosed && loopRes.isBRepValid);
        assert(loopRes.sharpCornerPoints3D.size() == 4ULL && loopRes.edgeCount == 4);
        assert(loopRes.maxDeviationMm <= 0.01);

        // Transverse hard crease (>= 10.0) crossing middle horizontal row at vertex (j=2, i=2) = 12
        rectPatch.setEdgeCrease(7, 12, 10.0);
        rectPatch.setEdgeCrease(12, 17, 10.0);
        const std::vector<EdgePair> crossRow = {{10, 11}, {11, 12}, {12, 13}, {13, 14}};
        const auto creaseRes = OcctSubD3DCurveExtractor::extract(rectPatch, crossRow);
        assert(creaseRes.ok && creaseRes.isBRepValid && creaseRes.edgeCount == 2);
        assert(creaseRes.sharpCornerVertexIndices.size() == 1ULL && creaseRes.sharpCornerVertexIndices.front() == 12);
        assert(creaseRes.maxDeviationMm <= 0.01);

        // Multi-edge SubD3DCurveFeature (2 edges split at crease>=10) -> SweepFeature::setPathEdgeRefs!
        {
            PartDocument multiDoc;
            auto mSubd = std::make_unique<SubDSurfaceFeature>(multiDoc.nextObjectId());
            mSubd->setCage(rectPatch);
            mSubd->setKeepOpenShell(true);
            SubDSurfaceFeature* mSubdPtr = mSubd.get();
            multiDoc.addFeature(std::move(mSubd));

            auto mCrv = std::make_unique<SubD3DCurveFeature>(multiDoc.nextObjectId());
            mCrv->setSourceFeature(mSubdPtr);
            mCrv->setSelectedEdges(crossRow);
            SubD3DCurveFeature* mCrvPtr = mCrv.get();
            multiDoc.addFeature(std::move(mCrv));
            multiDoc.recompute();
            assert(mCrvPtr->isValid() && mCrvPtr->edgeCount() == 2);
            const std::vector<TopoRef> multiRefs = mCrvPtr->capturePathEdgeRefs();
            assert(multiRefs.size() == 2ULL);

            auto mSw = std::make_unique<SweepFeature>(multiDoc.nextObjectId());
            mSw->setProfileMode(SweepProfileMode::CircularProfile);
            mSw->setCircularDiameterMm(4.0);
            mSw->setPathEdgeRefs(multiRefs, mCrvPtr);
            SweepFeature* mSwPtr = mSw.get();
            multiDoc.addFeature(std::move(mSw));
            multiDoc.recompute();
            assert(mSwPtr->isValid() && mSwPtr->hasShape() && BRepCheck_Analyzer(mSwPtr->shape()).IsValid() == Standard_True);
            assert(SurfaceBRepOps::computeVolumeMm3(mSwPtr->shape()) > 500.0);
        }

        // Smooth closed circular creased rim on a cylinder (NO transverse creases -> 1 periodic C2 B-Spline!)
        SubDCage cylCage = SubDCage::makeCylinder(50.0, 80.0, 12, 4, false);
        std::vector<EdgePair> rimLoop;
        for (int i = 0; i < 12; ++i) {
            const int v0 = i, v1 = (i + 1) % 12;
            cylCage.setEdgeCrease(v0, v1, 10.0);
            rimLoop.emplace_back(v0, v1);
        }
        const auto smoothLoopRes = OcctSubD3DCurveExtractor::extract(cylCage, rimLoop);
        assert(smoothLoopRes.ok && smoothLoopRes.isClosed && smoothLoopRes.isBRepValid);
        assert(smoothLoopRes.sharpCornerPoints3D.empty() && smoothLoopRes.edgeCount == 1);
        assert(smoothLoopRes.maxDeviationMm <= 0.01);

        // Negative topology: branching edges & disconnected edges rejected cleanly
        const auto branchRes = OcctSubD3DCurveExtractor::extract(rectPatch, {{10, 11}, {11, 12}, {11, 6}});
        assert(!branchRes.ok && branchRes.diagnosticCode == "ERR_SUBD_CURVE_BRANCHING_EDGES");
        const auto disconnRes = OcctSubD3DCurveExtractor::extract(rectPatch, {{0, 1}, {18, 19}});
        assert(!disconnRes.ok && disconnRes.diagnosticCode == "ERR_SUBD_CURVE_DISCONNECTED");
    }

    // 3. Undo/Redo lifecycle slots 19-20 for SubD3DCurveFeature & SweepFeature::pathSourceBody
    {
        DetachedFeatureRecord detCurve = doc.detachFeatureForUndo(curvePtr->id());
        assert(detCurve.feature != nullptr && sweepPtr->pathSourceBody() == nullptr);
        assert(doc.restoreDetachedFeature(std::move(detCurve)));
        assert(sweepPtr->pathSourceBody() == curvePtr && sweepPtr->isValid());

        DetachedFeatureRecord detSubd = doc.detachFeatureForUndo(subdPtr->id());
        assert(detSubd.feature != nullptr && curvePtr->sourceFeature() == nullptr);
        assert(doc.restoreDetachedFeature(std::move(detSubd)));
        assert(curvePtr->sourceFeature() == subdPtr && curvePtr->isValid() && sweepPtr->isValid());
    }
    std::cout << "  PASS\n";
}

void testGbSfW210PersistenceWave2ExtCompatAndOracles()
{
    std::cout << "[W2-S3-3] GB-SF-W2-10 .tcproj v3 wave2Ext (LOD L2 + PowerShell + Dimensions) + SubD3DCurve + SHA + Wave 1 Compat + Oracles 6-7...\n";

    CadWorkspaceDocument ws;
    PartDocument& doc = ws.partDocument();

    // Build 4x4 curved open patch with 2 user regions for PowerShell variable-t
    SubDCage baseCage = SubDCage::makeCurvedOpenPatch(160.0, 160.0, 4, 4, 16.0);
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 4; ++i) {
            const int regId = (i < 2) ? 1 : 2;
            baseCage.setFaceBoundaryGroup(j * 4 + i, SubDCage::packFaceGroup(SubDCage::kSkinOuter, regId));
        }
    }
    baseCage.setVertexPinned(0, true);

    // 1. Dimension constraints: EdgeLengthMm (0->1 = 42.0 mm) + PlaneOffsetMm (v=12 at z=18.0 mm)
    SubDDimensionConstraint cLen;
    cLen.id = 1; cLen.kind = SubDDimConstraintKind::EdgeLengthMm;
    cLen.vA = 0; cLen.vB = 1; cLen.targetValue = 42.0;

    SubDDimensionConstraint cPln;
    cPln.id = 2; cPln.kind = SubDDimConstraintKind::PlaneOffsetMm;
    cPln.vertexIndices = {12}; cPln.planeOrigin = {0.0, 0.0, 0.0};
    cPln.planeNormal = {0.0, 0.0, 1.0}; cPln.targetValue = 18.0;

    // 2. Multi-Res LOD L2 hierarchy with non-zero sparse Darboux detail on L1 & L2
    MultiResLodHierarchy lod;
    lod.baseCage = baseCage;
    lod.activeEditLevel = 2;
    lod.levels.push_back({1, {{5, Eigen::Vector3d(0.0, 0.0, 1.2)}, {10, Eigen::Vector3d(0.1, -0.1, 0.8)}}});
    lod.levels.push_back({2, {{20, Eigen::Vector3d(0.0, 0.0, 0.65)}, {35, Eigen::Vector3d(0.05, 0.05, -0.4)}}});

    // 3. PowerShell 5.0 with variable region thickness (2.0 mm vs 3.5 mm)
    PowerShellOptions psOpts;
    psOpts.baseOptions.thicknessMm = 2.5;
    psOpts.baseOptions.inward = true;
    psOpts.baseOptions.rimProfile = RimProfile::SoftBevel;
    psOpts.regionThicknessMm[1] = 2.0;
    psOpts.regionThicknessMm[2] = 3.5;
    psOpts.maxTransitionSlopeMmPerEdge = 0.50;
    psOpts.enableLocalPinchRelief = true;

    SubDWave2ExtState w2Ext;
    w2Ext.dimensionConstraints = {cLen, cPln};
    w2Ext.dimensionsEnabled = true;
    w2Ext.multiResLod = lod;
    w2Ext.powerShellOptions = psOpts;
    w2Ext.powerShellEnabled = true;

    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("Wave2PowerFairing"));
    subd->setCage(baseCage);
    subd->setWave2Ext(w2Ext);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));

    // Attach SubD3DCurveFeature on bottom border + SweepFeature Ø6mm
    auto crv = std::make_unique<SubD3DCurveFeature>(doc.nextObjectId());
    crv->setName(QStringLiteral("Wave2BorderCurve"));
    crv->setSourceFeature(subdPtr);
    crv->setSelectedEdges({{0, 1}, {1, 2}, {2, 3}, {3, 4}});
    SubD3DCurveFeature* crvPtr = crv.get();
    doc.addFeature(std::move(crv));
    doc.recompute();

    assert(subdPtr->isValid() && subdPtr->hasShape() && subdPtr->isSolid());
    assert(subdPtr->lastDimensionMaxDistResidualMm() <= 0.01);
    assert(crvPtr->isValid() && crvPtr->hasShape() && crvPtr->maxDeviationMm() <= 0.01);

    auto sw = std::make_unique<SweepFeature>(doc.nextObjectId());
    sw->setName(QStringLiteral("Wave2TrimBead"));
    sw->setProfileMode(SweepProfileMode::CircularProfile);
    sw->setCircularDiameterMm(6.0);
    sw->setPathEdgeRefs(crvPtr->capturePathEdgeRefs(), crvPtr);
    SweepFeature* swPtr = sw.get();
    doc.addFeature(std::move(sw));
    doc.recompute();
    assert(swPtr->isValid() && swPtr->hasShape() && BRepCheck_Analyzer(swPtr->shape()).IsValid() == Standard_True);

    const double subdVol = SurfaceBRepOps::computeVolumeMm3(subdPtr->shape());
    const double sweepVol = SurfaceBRepOps::computeVolumeMm3(swPtr->shape());
    const QString shaBefore = subdPtr->computeCageSha256();
    assert(subdVol > 1000.0 && sweepVol > 100.0 && !shaBefore.isEmpty());

    // Verify VerifierLoop Oracles 6 & 7 pass cleanly on healthy Wave 2 workspace
    {
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(ws);
        assert(rep.geometryValid);
        assert(!hasDiagCode(rep, QStringLiteral("ERR_SUBD_3D_CURVE_INVALID")));
        assert(!hasDiagCode(rep, QStringLiteral("ERR_SUBD_3D_CURVE_DEVIATION")));
        assert(!hasDiagCode(rep, QStringLiteral("ERR_SUBD_DIM_OVERCONSTRAINED")));
        assert(!hasDiagCode(rep, QStringLiteral("ERR_SUBD_DIM_RESIDUAL_EXCEEDED")));
    }

    // Round-trip A: .tcproj v3 Cache ON
    ws.setEmbedCachedBrepZ(true);
    const QJsonObject jsonOn = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    CadWorkspaceDocument wsReloadOn;
    QString err;
    assert(wsReloadOn.deserializeFromJson(jsonOn, QString(), &err));
    assert(wsReloadOn.lastLoadWarnings().empty());

    const auto* rSubd = dynamic_cast<const SubDSurfaceFeature*>(wsReloadOn.partDocument().feature(subdPtr->id()));
    const auto* rCrv = dynamic_cast<const SubD3DCurveFeature*>(wsReloadOn.partDocument().feature(crvPtr->id()));
    const auto* rSw = dynamic_cast<const SweepFeature*>(wsReloadOn.partDocument().feature(swPtr->id()));
    assert(rSubd && rSubd->isValid() && rSubd->lastRecomputeUsedCache());
    assert(rSubd->computeCageSha256() == shaBefore);
    assert(rSubd->wave2Ext().dimensionsEnabled && rSubd->wave2Ext().dimensionConstraints.size() == 2ULL);
    assert(rSubd->wave2Ext().multiResLod.has_value() && rSubd->wave2Ext().multiResLod->activeEditLevel == 2);
    assert(rSubd->wave2Ext().multiResLod->levels.size() == 2ULL);
    assert(rSubd->wave2Ext().powerShellEnabled && rSubd->wave2Ext().powerShellOptions.has_value());
    assert(std::abs(rSubd->wave2Ext().powerShellOptions->regionThicknessMm.at(2) - 3.5) < 1e-9);
    assert(rCrv && rCrv->isValid() && rCrv->hasShape() && rCrv->maxDeviationMm() <= 0.01);
    assert(rSw && rSw->isValid() && rSw->hasShape());

    const double volRelErr = std::abs(SurfaceBRepOps::computeVolumeMm3(rSubd->shape()) - subdVol) / subdVol;
    const double swVolRelErr = std::abs(SurfaceBRepOps::computeVolumeMm3(rSw->shape()) - sweepVol) / sweepVol;
    std::cout << "  Wave2 .tcproj v3 Cache ON: volRelErr=" << volRelErr << " sweepVolRelErr=" << swVolRelErr << "\n";
    assert(volRelErr < 1e-6 && swVolRelErr < 1e-6);

    // Round-trip B: .tcproj v3 Cache OFF (deterministic full rebuild from SubDCage + wave2Ext)
    ws.setEmbedCachedBrepZ(false);
    const QJsonObject jsonOff = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    CadWorkspaceDocument wsReloadOff;
    assert(wsReloadOff.deserializeFromJson(jsonOff, QString(), &err));
    const auto* rSubdOff = dynamic_cast<const SubDSurfaceFeature*>(wsReloadOff.partDocument().feature(subdPtr->id()));
    assert(rSubdOff && rSubdOff->isValid() && !rSubdOff->lastRecomputeUsedCache());
    const double offVolRelErr = std::abs(SurfaceBRepOps::computeVolumeMm3(rSubdOff->shape()) - subdVol) / subdVol;
    assert(offVolRelErr < 1e-6);

    // SHA-256 cache invalidation on wave2Ext edit (LOD delta / region thickness / dimension target)
    auto* mutSubd = dynamic_cast<SubDSurfaceFeature*>(wsReloadOn.partDocument().feature(subdPtr->id()));
    SubDWave2ExtState editedW2 = mutSubd->wave2Ext();
    editedW2.powerShellOptions->regionThicknessMm[2] = 4.2;
    mutSubd->setWave2Ext(editedW2);
    assert(mutSubd->computeCageSha256() != shaBefore);
    assert(!mutSubd->hasValidCachedBrep());
    wsReloadOn.partDocument().markDirty(mutSubd->id());
    wsReloadOn.partDocument().recompute();
    assert(mutSubd->isValid() && !mutSubd->lastRecomputeUsedCache());
    assert(SurfaceBRepOps::computeVolumeMm3(mutSubd->shape()) > subdVol);

    // Backward compatibility: Wave 1 file (no "wave2Ext" key) opens cleanly with cache hit & 0 warnings
    {
        CadWorkspaceDocument w1Ws;
        auto w1Subd = std::make_unique<SubDSurfaceFeature>(w1Ws.partDocument().nextObjectId());
        w1Subd->setCage(SubDCage::makeCurvedOpenPatch(120.0, 120.0, 4, 4, 12.0));
        w1Subd->setThickenEnabled(true);
        ThickenOptions th; th.thicknessMm = 2.5;
        w1Subd->setThickenOptions(th);
        const int w1Id = w1Subd->id();
        w1Ws.partDocument().addFeature(std::move(w1Subd));
        w1Ws.partDocument().recompute();
        const double w1Vol = SurfaceBRepOps::computeVolumeMm3(w1Ws.partDocument().feature(w1Id)->shape());

        const QJsonObject w1Json = w1Ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
        const QJsonArray feats = w1Json.value(QStringLiteral("features")).toArray();
        assert(feats.size() == 1 && !feats[0].toObject().contains(QStringLiteral("wave2Ext")));

        CadWorkspaceDocument w1Reload;
        QString w1Err;
        assert(w1Reload.deserializeFromJson(w1Json, QString(), &w1Err));
        assert(w1Reload.lastLoadWarnings().empty());
        const auto* rw1 = dynamic_cast<const SubDSurfaceFeature*>(w1Reload.partDocument().feature(w1Id));
        assert(rw1 && rw1->isValid() && rw1->lastRecomputeUsedCache() && !rw1->wave2Ext().hasAnyWave2Data());
        assert(std::abs(SurfaceBRepOps::computeVolumeMm3(rw1->shape()) - w1Vol) / w1Vol < 1e-6);
    }

    // VerifierLoop Oracles 6 & 7 negative detection
    {
        CadWorkspaceDocument badDimWs;
        auto ds = std::make_unique<SubDSurfaceFeature>(badDimWs.partDocument().nextObjectId());
        ds->setCage(SubDCage::makePlaneGrid(100.0, 100.0, 2, 2));
        ds->setKeepOpenShell(true);
        SubDDimensionConstraint ca, cb;
        ca.id = 10; ca.kind = SubDDimConstraintKind::EdgeLengthMm; ca.vA = 0; ca.vB = 1; ca.targetValue = 50.0;
        cb.id = 11; cb.kind = SubDDimConstraintKind::EdgeLengthMm; cb.vA = 0; cb.vB = 1; cb.targetValue = 80.0;
        ds->setDimensionConstraints({ca, cb}, true);
        badDimWs.partDocument().addFeature(std::move(ds));
        badDimWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(badDimWs);
        assert(!rep.geometryValid && hasDiagCode(rep, QStringLiteral("ERR_SUBD_DIM_OVERCONSTRAINED")));
    }
    {
        CadWorkspaceDocument badCrvWs;
        auto bs = std::make_unique<SubDSurfaceFeature>(badCrvWs.partDocument().nextObjectId());
        bs->setCage(SubDCage::makePlaneGrid(100.0, 100.0, 2, 2));
        bs->setKeepOpenShell(true);
        SubDSurfaceFeature* bsPtr = bs.get();
        badCrvWs.partDocument().addFeature(std::move(bs));
        auto bc = std::make_unique<SubD3DCurveFeature>(badCrvWs.partDocument().nextObjectId());
        bc->setSourceFeature(bsPtr);
        bc->setSelectedEdges({{0, 1}, {1, 2}, {1, 4}}); // branching invalid edges
        badCrvWs.partDocument().addFeature(std::move(bc));
        badCrvWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(badCrvWs);
        assert(!rep.geometryValid && hasDiagCode(rep, QStringLiteral("ERR_SUBD_CURVE_BRANCHING_EDGES")));
    }
    std::cout << "  PASS\n";
}

void testGbSfW2Neg04UnderconstrainedG2AndCorruptWave2Json()
{
    std::cout << "[W2-S3-4] GB-SF-W2-NEG-04 1-Ring G2 Warning & Corrupt/NaN wave2Ext Rejection...\n";

    // A. 1-ring strip (nV = 1 -> 0 ring-2 vertices) on cylinder -> WARN_G2_UNDERCONSTRAINED_RING, no crash
    const double R = 80.0, uMin = -kPi / 6.0, uMax = +kPi / 6.0, vMin = -30.0, vMax = +30.0;
    Handle(Geom_CylindricalSurface) cylSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), R);
    const TopoDS_Face cylFace = BRepBuilderAPI_MakeFace(cylSurf, uMin, uMax, vMin, vMax, 1e-6).Face();
    TopoDS_Edge cylTopEdge;
    for (TopExp_Explorer eExp(cylFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        GProp_GProps props; BRepGProp::LinearProperties(e, props);
        if (props.Mass() > 10.0 && std::abs(props.CentreOfMass().Z() - vMax) < 1.0) { cylTopEdge = e; break; }
    }
    const int nU = 6;
    SubDCage oneRingStrip = makeCylExtensionPatch(R, uMin, uMax, vMax, nU, /*nV=*/1, 2.0, 0.0);
    std::vector<int> borderChain;
    for (int i = 0; i <= nU; ++i) borderChain.push_back(i);

    const CadG2MatchResult uRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(oneRingStrip, borderChain, cylTopEdge, cylFace);
    std::cout << "  1-ring G2 fallback: ok=" << uRes.ok << " code=" << uRes.diagnosticCode
              << " r0/r1/r2=" << uRes.ring0Count << "/" << uRes.ring1Count << "/" << uRes.ring2Count
              << " maxG0=" << uRes.maxG0ErrorMm << "mm maxG1=" << uRes.maxG1AngleDeg << "deg" << std::endl;
    assert(uRes.underconstrainedRing && uRes.ring2Count == 0);
    assert(uRes.diagnosticCode == "WARN_G2_UNDERCONSTRAINED_RING");
    assert(uRes.ok && uRes.meetsG0Tol && uRes.meetsG1Tol);

    // A2. Cage with 2-ring completely pinned -> also WARN_G2_UNDERCONSTRAINED_RING & 0.0 mm move on pinned CVs
    SubDCage pinnedR2Patch = makeCylExtensionPatch(R, uMin, uMax, vMax, nU, /*nV=*/3, 2.0, 5.0);
    for (int i = 0; i <= nU; ++i) pinnedR2Patch.setVertexPinned(2 * (nU + 1) + i, true);
    const Eigen::Vector3d r2Before = pinnedR2Patch.vertices()[static_cast<size_t>(2 * (nU + 1) + 3)];
    const CadG2MatchResult pRes = OcctCadG2CurvatureMatcher::matchBoundaryG2(pinnedR2Patch, borderChain, cylTopEdge, cylFace);
    assert(pRes.underconstrainedRing && pRes.diagnosticCode == "WARN_G2_UNDERCONSTRAINED_RING");
    assert((pRes.matchedCage.vertices()[static_cast<size_t>(2 * (nU + 1) + 3)] - r2Before).norm() == 0.0);

    // B. Corrupt / NaN wave2Ext JSON rejection with staged zero-mutation guarantee
    CadWorkspaceDocument baseWs;
    auto baseSubd = std::make_unique<SubDSurfaceFeature>(baseWs.partDocument().nextObjectId());
    baseSubd->setCage(SubDCage::makePlaneGrid(100.0, 100.0, 2, 2));
    baseSubd->setKeepOpenShell(true);
    baseWs.partDocument().addFeature(std::move(baseSubd));
    baseWs.partDocument().recompute();
    const QJsonObject validJson = baseWs.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);

    // Pre-populated target workspace that MUST remain untouched on every failed load
    CadWorkspaceDocument liveWs;
    auto guardSubd = std::make_unique<SubDSurfaceFeature>(liveWs.partDocument().nextObjectId());
    guardSubd->setName(QStringLiteral("UntouchedGuard"));
    guardSubd->setCage(SubDCage::makePlaneGrid(80.0, 80.0, 2, 2));
    guardSubd->setKeepOpenShell(true);
    liveWs.partDocument().addFeature(std::move(guardSubd));
    liveWs.partDocument().recompute();
    const QString guardHashBefore = liveWs.computeWorkspaceStateHash();

    auto assertCorruptWave2Rejected = [&](const char* label, const QJsonValue& badWave2) {
        QJsonObject badJson = validJson;
        QJsonArray feats = badJson.value(QStringLiteral("features")).toArray();
        QJsonObject fo = feats[0].toObject();
        fo[QStringLiteral("wave2Ext")] = badWave2;
        feats[0] = fo;
        badJson[QStringLiteral("features")] = feats;

        QString err;
        const bool ok = liveWs.deserializeFromJson(badJson, QString(), &err);
        std::cout << "  Corrupt wave2Ext [" << label << "]: rejected=" << (!ok) << " err=" << err.toStdString() << "\n";
        assert(!ok && !err.isEmpty());
        assert(liveWs.computeWorkspaceStateHash() == guardHashBefore);
    };

    auto nestedArr = [](const QJsonArray& inner) {
        QJsonArray outer;
        outer.append(inner);
        return outer;
    };

    assertCorruptWave2Rejected("non-object", QJsonValue(42));
    assertCorruptWave2Rejected("lod-level-3", QJsonObject{
        {QStringLiteral("multiResLod"), QJsonObject{{QStringLiteral("activeEditLevel"), 3}}}
    });
    assertCorruptWave2Rejected("lod-delta-NaN", QJsonObject{
        {QStringLiteral("multiResLod"), QJsonObject{
            {QStringLiteral("activeEditLevel"), 1},
            {QStringLiteral("levels"), QJsonArray{QJsonObject{
                {QStringLiteral("level"), 1},
                {QStringLiteral("sparseDeltas"), nestedArr(QJsonArray{0, std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0})}
            }}}
        }}
    });
    assertCorruptWave2Rejected("powershell-neg-thickness", QJsonObject{
        {QStringLiteral("powerShellEnabled"), true},
        {QStringLiteral("powerShellOptions"), QJsonObject{
            {QStringLiteral("regionThicknessMm"), nestedArr(QJsonArray{1, -2.0})}
        }}
    });
    assertCorruptWave2Rejected("dim-target-NaN-string", QJsonObject{
        {QStringLiteral("dimensionsEnabled"), true},
        {QStringLiteral("dimensionConstraints"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), 1}, {QStringLiteral("kind"), 1}, {QStringLiteral("vA"), 0}, {QStringLiteral("vB"), 1},
            {QStringLiteral("targetValue"), QStringLiteral("NaN")}
        }}}
    });
    assertCorruptWave2Rejected("dim-zero-plane-normal", QJsonObject{
        {QStringLiteral("dimensionsEnabled"), true},
        {QStringLiteral("dimensionConstraints"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), 2}, {QStringLiteral("kind"), 2}, {QStringLiteral("vertexIndices"), QJsonArray{0}},
            {QStringLiteral("planeOrigin"), QJsonArray{0.0, 0.0, 0.0}},
            {QStringLiteral("planeNormal"), QJsonArray{0.0, 0.0, 0.0}},
            {QStringLiteral("targetValue"), 10.0}
        }}}
    });
    std::cout << "  PASS\n";
}

void testW2S3AdversarialHardeningRegressions()
{
    std::cout << "[W2-S3-5] Adversarial Hardening Regressions (Flat/NURBS/NullEdge/EdgeOnly/EV/Scale/1-Corner/4-CornerSweep/StaleCage/Wave1Disk/Oracle5)...\n";
    auto check = [&](const char* name, bool cond, const std::string& detail = {}) {
        std::cout << (cond ? "  [PASS] " : "  [FAIL] ") << name;
        if (!detail.empty()) std::cout << " :: " << detail;
        std::cout << std::endl;
        assert(cond);
    };

    // PROBE 1: G2 Matcher on FLAT PLANE with bowed un-converged patch (false-positive meetsG2Tol bug)
    {
        Handle(Geom_Plane) pln = new Geom_Plane(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)));
        TopoDS_Face plnFace = BRepBuilderAPI_MakeFace(pln, -100.0, 100.0, -100.0, 0.0, 1e-6).Face();
        TopoDS_Edge seamEdge;
        for (TopExp_Explorer eExp(plnFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
            GProp_GProps props; BRepGProp::LinearProperties(e, props);
            if (props.Mass() > 150.0 && std::abs(props.CentreOfMass().Y()) < 1.0) { seamEdge = e; break; }
        }
        SubDCage bowed;
        const int nU = 6, nV = 3;
        for (int j = 0; j <= nV; ++j) {
            for (int i = 0; i <= nU; ++i) {
                const double x = -100.0 + 200.0 * static_cast<double>(i) / nU;
                const double y = 20.0 * static_cast<double>(j);
                const double z = (j == 2) ? 18.0 : ((j == 3) ? 30.0 : 0.0); // huge cross-curvature!
                bowed.addVertex({x, y, z});
            }
        }
        for (int j = 0; j < nV; ++j) {
            for (int i = 0; i < nU; ++i) {
                const int v00 = j * (nU + 1) + i;
                bowed.addFace({v00, v00 + 1, v00 + nU + 2, v00 + nU + 1});
            }
        }
        std::vector<int> chain;
        for (int i = 0; i <= nU; ++i) chain.push_back(i);
        // Pin ring2 partially (all except 1 vertex, or maxIterations=1) so curvature error is huge (>0.01 mm^-1)
        CadG2MatchOptions o1;
        o1.maxIterations = 1;
        o1.wG2 = 0.1;
        const auto rFlatBad = OcctCadG2CurvatureMatcher::matchBoundaryG2(bowed, chain, seamEdge, plnFace, o1);
        check("Probe1a: Flat plane huge curvature error MUST fail meetsG2Tol",
              (rFlatBad.maxG2AbsDiffInvMm > 0.002) ? (!rFlatBad.meetsG2Tol && !rFlatBad.ok) : true,
              "maxG2Abs=" + std::to_string(rFlatBad.maxG2AbsDiffInvMm) +
              " maxG2Rel=" + std::to_string(rFlatBad.maxG2RelError) +
              " meetsG2=" + std::to_string(rFlatBad.meetsG2Tol));

        // Now full solve on flat plane
        const auto rFlatGood = OcctCadG2CurvatureMatcher::matchBoundaryG2(bowed, chain, seamEdge, plnFace);
        check("Probe1b: Flat plane full G2 solve converges <= 0.002 mm^-1",
              rFlatGood.ok && rFlatGood.meetsG0Tol && rFlatGood.meetsG1Tol && rFlatGood.meetsG2Tol &&
              rFlatGood.maxG2AbsDiffInvMm <= 0.002,
              "ok=" + std::to_string(rFlatGood.ok) + " G0=" + std::to_string(rFlatGood.maxG0ErrorMm) +
              " G1=" + std::to_string(rFlatGood.maxG1AngleDeg) + " G2Abs=" + std::to_string(rFlatGood.maxG2AbsDiffInvMm));
    }

    // PROBE 2: G2 Matcher on FREEFORM NURBS (Geom_BSplineSurface saddle / inflection)
    {
        const int nu = 7, nv = 7;
        TColgp_Array2OfPnt poles(1, nu, 1, nv);
        auto zFunc = [](double x, double y) {
            return 14.0 * std::sin(kPi * x / 160.0) + 0.0012 * (y * y - 0.5 * x * x);
        };
        for (int iu = 1; iu <= nu; ++iu) {
            const double x = -80.0 + 160.0 * static_cast<double>(iu - 1) / (nu - 1);
            for (int iv = 1; iv <= nv; ++iv) {
                const double y = -80.0 + 80.0 * static_cast<double>(iv - 1) / (nv - 1); // y in [-80, 0]
                poles.SetValue(iu, iv, gp_Pnt(x, y, zFunc(x, y)));
            }
        }
        GeomAPI_PointsToBSplineSurface bspBuilder(poles, 3, 3, GeomAbs_C2, 1e-4);
        Handle(Geom_BSplineSurface) bspSurf = bspBuilder.Surface();
        TopoDS_Face nurbsFace = BRepBuilderAPI_MakeFace(bspSurf, 1e-6).Face();
        TopoDS_Edge nurbsSeam;
        for (TopExp_Explorer eExp(nurbsFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
            GProp_GProps props; BRepGProp::LinearProperties(e, props);
            if (props.Mass() > 100.0 && std::abs(props.CentreOfMass().Y()) < 2.0) { nurbsSeam = e; break; }
        }
        SubDCage nPatch;
        const int nU = 8, nV = 4;
        for (int j = 0; j <= nV; ++j) {
            const double y = 16.0 * static_cast<double>(j);
            for (int i = 0; i <= nU; ++i) {
                const double x = -80.0 + 160.0 * static_cast<double>(i) / nU;
                const double z = zFunc(x, y) + ((j == 0) ? 2.0 : ((j == 1) ? 4.0 : ((j == 2) ? 6.0 : 2.0)));
                nPatch.addVertex({x, y, z});
            }
        }
        for (int j = 0; j < nV; ++j) {
            for (int i = 0; i < nU; ++i) {
                const int v00 = j * (nU + 1) + i;
                nPatch.addFace({v00, v00 + 1, v00 + nU + 2, v00 + nU + 1});
            }
        }
        std::vector<int> chain;
        for (int i = 0; i <= nU; ++i) chain.push_back(i);
        const auto rNurbs = OcctCadG2CurvatureMatcher::matchBoundaryG2(nPatch, chain, nurbsSeam, nurbsFace);
        check("Probe2: Freeform NURBS (saddle/inflection) G2 match",
              rNurbs.ok && rNurbs.meetsG0Tol && rNurbs.meetsG1Tol && rNurbs.meetsG2Tol,
              "ok=" + std::to_string(rNurbs.ok) + " G0=" + std::to_string(rNurbs.maxG0ErrorMm) +
              " G1=" + std::to_string(rNurbs.maxG1AngleDeg) + " G2Rel=" + std::to_string(rNurbs.maxG2RelError * 100.0) +
              "% G2Abs=" + std::to_string(rNurbs.maxG2AbsDiffInvMm));
    }

    // PROBE 3: G2 Matcher with TRUE non-identity TopLoc_Location (Moved), null targetEdge, EdgeOnly, Irregular EV (valence 3 & 5), coarse nU=4, subset chain
    {
        const double R = 80.0, uMin = -kPi / 6.0, uMax = +kPi / 6.0, vMin = -30.0, vMax = +30.0;
        Handle(Geom_CylindricalSurface) cylSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), R);
        TopoDS_Face cylFace = BRepBuilderAPI_MakeFace(cylSurf, uMin, uMax, vMin, vMax, 1e-6).Face();
        TopoDS_Edge cylTopEdge;
        for (TopExp_Explorer eExp(cylFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
            GProp_GProps props; BRepGProp::LinearProperties(e, props);
            if (props.Mass() > 10.0 && std::abs(props.CentreOfMass().Z() - vMax) < 1.0) { cylTopEdge = e; break; }
        }

        // 3a: True TopLoc_Location (Moved, NOT copied!)
        gp_Trsf trsf;
        trsf.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 1, 0)), 0.6);
        gp_Trsf trT; trT.SetTranslation(gp_Vec(30.0, 50.0, -20.0));
        trsf.PreMultiply(trT);
        const TopLoc_Location loc(trsf);
        const TopoDS_Face locFace = TopoDS::Face(cylFace.Moved(loc).Reversed());
        const TopoDS_Edge locEdge = TopoDS::Edge(cylTopEdge.Moved(loc));
        SubDCage locPatch = makeCylExtensionPatch(R, uMin, uMax, vMax, 6, 4, 2.0, 7.0);
        for (auto& v : locPatch.vertices()) {
            gp_Pnt p(v.x(), v.y(), v.z()); p.Transform(trsf); v = {p.X(), p.Y(), p.Z()};
        }
        std::vector<int> chain6; for (int i = 0; i <= 6; ++i) chain6.push_back(i);
        const auto rLoc = OcctCadG2CurvatureMatcher::matchBoundaryG2(locPatch, chain6, locEdge, locFace);
        check("Probe3a: True non-identity TopLoc_Location + REVERSED G2",
              rLoc.ok && rLoc.maxG0ErrorMm <= 0.05 && rLoc.maxG1AngleDeg <= 0.5 && rLoc.maxG2RelError <= 0.05,
              "ok=" + std::to_string(rLoc.ok) + " G0=" + std::to_string(rLoc.maxG0ErrorMm) +
              " G1=" + std::to_string(rLoc.maxG1AngleDeg) + " G2Rel=" + std::to_string(rLoc.maxG2RelError * 100.0) + "%");

        // 3b: Null targetEdge (project onto targetFace directly)
        SubDCage nullEdgePatch = makeCylExtensionPatch(R, uMin, uMax, vMax, 6, 4, 2.0, 7.0);
        const auto rNullEdge = OcctCadG2CurvatureMatcher::matchBoundaryG2(nullEdgePatch, chain6, TopoDS_Edge(), cylFace);
        check("Probe3b: Null targetEdge G2 match directly to face",
              rNullEdge.ok && rNullEdge.maxG0ErrorMm <= 0.05 && rNullEdge.maxG1AngleDeg <= 0.5 && rNullEdge.maxG2RelError <= 0.05,
              "ok=" + std::to_string(rNullEdge.ok) + " G0=" + std::to_string(rNullEdge.maxG0ErrorMm) +
              " G1=" + std::to_string(rNullEdge.maxG1AngleDeg) + " G2Rel=" + std::to_string(rNullEdge.maxG2RelError * 100.0) + "%");

        // 3c: BoundaryInterpolation::EdgeOnly
        CadG2MatchOptions eoOpts;
        eoOpts.boundaryMode = BoundaryInterpolation::EdgeOnly;
        const auto rEdgeOnly = OcctCadG2CurvatureMatcher::matchBoundaryG2(nullEdgePatch, chain6, cylTopEdge, cylFace, eoOpts);
        check("Probe3c: BoundaryInterpolation::EdgeOnly G2",
              rEdgeOnly.ok && rEdgeOnly.maxG0ErrorMm <= 0.05 && rEdgeOnly.maxG1AngleDeg <= 0.5 && rEdgeOnly.maxG2RelError <= 0.05,
              "ok=" + std::to_string(rEdgeOnly.ok) + " G0=" + std::to_string(rEdgeOnly.maxG0ErrorMm) +
              " G1=" + std::to_string(rEdgeOnly.maxG1AngleDeg) + " G2Rel=" + std::to_string(rEdgeOnly.maxG2RelError * 100.0) + "%");

        // 3d: Irregular valence-3 & valence-5 vertices inside ring-1 / ring-2 (split one interior quad into 3-quad diamond pole or 5-valence)
        SubDCage evPatch = makeCylExtensionPatch(R, uMin, uMax, vMax, 6, 4, 2.0, 6.0);
        // Replace face (j=1, i=3) + (j=2, i=3) with a valence-3/5 quad refinement:
        // Take quad f = 1*6 + 3 = 9 (between ring-1 & ring-2): verts (a,b,c,d). Add 1 center + 2 edge midpoints? Simpler: subdivide 1 quad into 3 quads? No, inset 1 quad -> 4 valence-3 & 4 valence-5 vertices!
        {
            const int targetFaceIdx = 1 * 6 + 3; // touches ring-1 and ring-2!
            const auto origF = evPatch.faces()[static_cast<size_t>(targetFaceIdx)];
            const Eigen::Vector3d p0 = evPatch.vertices()[static_cast<size_t>(origF[0])];
            const Eigen::Vector3d p1 = evPatch.vertices()[static_cast<size_t>(origF[1])];
            const Eigen::Vector3d p2 = evPatch.vertices()[static_cast<size_t>(origF[2])];
            const Eigen::Vector3d p3 = evPatch.vertices()[static_cast<size_t>(origF[3])];
            const Eigen::Vector3d cen = 0.25 * (p0 + p1 + p2 + p3);
            const int q0 = evPatch.addVertex(0.5 * p0 + 0.5 * cen);
            const int q1 = evPatch.addVertex(0.5 * p1 + 0.5 * cen);
            const int q2 = evPatch.addVertex(0.5 * p2 + 0.5 * cen);
            const int q3 = evPatch.addVertex(0.5 * p3 + 0.5 * cen);
            evPatch.faces()[static_cast<size_t>(targetFaceIdx)] = {q0, q1, q2, q3};
            evPatch.addFace({origF[0], origF[1], q1, q0});
            evPatch.addFace({origF[1], origF[2], q2, q1});
            evPatch.addFace({origF[2], origF[3], q3, q2});
            evPatch.addFace({origF[3], origF[0], q0, q3});
        }
        CageTopologyStats evStats{};
        const bool evValid = evPatch.validate(evStats);
        const auto rEv = OcctCadG2CurvatureMatcher::matchBoundaryG2(evPatch, chain6, cylTopEdge, cylFace);
        check("Probe3d: Irregular valence 3 & 5 in ring-1/ring-2 G2",
              evValid && evStats.valence3Count > 0 && evStats.valence5PlusCount > 0 &&
              rEv.ok && rEv.maxG0ErrorMm <= 0.05 && rEv.maxG1AngleDeg <= 0.5 && rEv.maxG2RelError <= 0.05,
              "v3=" + std::to_string(evStats.valence3Count) + " v5=" + std::to_string(evStats.valence5PlusCount) +
              " ok=" + std::to_string(rEv.ok) + " G0=" + std::to_string(rEv.maxG0ErrorMm) +
              " G1=" + std::to_string(rEv.maxG1AngleDeg) + " G2Rel=" + std::to_string(rEv.maxG2RelError * 100.0) + "%");

        // 3e: Small scale (R = 12 mm) and Large scale (R = 400 mm)
        {
            Handle(Geom_CylindricalSurface) smallSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 12.0);
            TopoDS_Face smallFace = BRepBuilderAPI_MakeFace(smallSurf, uMin, uMax, -10.0, 10.0, 1e-6).Face();
            TopoDS_Edge smallEdge;
            for (TopExp_Explorer eExp(smallFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
                const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
                GProp_GProps props; BRepGProp::LinearProperties(e, props);
                if (props.Mass() > 5.0 && std::abs(props.CentreOfMass().Z() - 10.0) < 0.5) { smallEdge = e; break; }
            }
            SubDCage sPatch;
            for (int j = 0; j <= 4; ++j) {
                for (int i = 0; i <= 6; ++i) {
                    const double th = uMin + (uMax - uMin) * static_cast<double>(i) / 6.0;
                    const double rOff = (j == 0) ? 0.5 : ((j == 1) ? 1.0 : ((j == 2) ? 1.5 : 0.8));
                    sPatch.addVertex({(12.0 + rOff) * std::cos(th), (12.0 + rOff) * std::sin(th), 10.0 + 3.0 * j});
                }
            }
            for (int j = 0; j < 4; ++j) for (int i = 0; i < 6; ++i) { int v = j * 7 + i; sPatch.addFace({v, v + 1, v + 8, v + 7}); }
            const auto rSmall = OcctCadG2CurvatureMatcher::matchBoundaryG2(sPatch, chain6, smallEdge, smallFace);
            check("Probe3e-small: R=12mm cylinder G2",
                  rSmall.ok && rSmall.maxG0ErrorMm <= 0.05 && rSmall.maxG1AngleDeg <= 0.5 && rSmall.maxG2RelError <= 0.05,
                  "ok=" + std::to_string(rSmall.ok) + " G0=" + std::to_string(rSmall.maxG0ErrorMm) +
                  " G1=" + std::to_string(rSmall.maxG1AngleDeg) + " G2Rel=" + std::to_string(rSmall.maxG2RelError * 100.0) + "%");
        }
        {
            Handle(Geom_CylindricalSurface) bigSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 400.0);
            TopoDS_Face bigFace = BRepBuilderAPI_MakeFace(bigSurf, uMin, uMax, -100.0, 100.0, 1e-6).Face();
            TopoDS_Edge bigEdge;
            for (TopExp_Explorer eExp(bigFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
                const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
                GProp_GProps props; BRepGProp::LinearProperties(e, props);
                if (props.Mass() > 50.0 && std::abs(props.CentreOfMass().Z() - 100.0) < 2.0) { bigEdge = e; break; }
            }
            const int nUBig = 10;
            SubDCage bPatch;
            for (int j = 0; j <= 4; ++j) {
                for (int i = 0; i <= nUBig; ++i) {
                    const double th = uMin + (uMax - uMin) * static_cast<double>(i) / static_cast<double>(nUBig);
                    const double rOff = (j == 0) ? 5.0 : ((j == 1) ? 10.0 : ((j == 2) ? 18.0 : 9.0));
                    bPatch.addVertex({(400.0 + rOff) * std::cos(th), (400.0 + rOff) * std::sin(th), 100.0 + 60.0 * j});
                }
            }
            for (int j = 0; j < 4; ++j) for (int i = 0; i < nUBig; ++i) {
                int v = j * (nUBig + 1) + i;
                bPatch.addFace({v, v + 1, v + nUBig + 2, v + nUBig + 1});
            }
            std::vector<int> chainBig; for (int i = 0; i <= nUBig; ++i) chainBig.push_back(i);
            const auto rBig = OcctCadG2CurvatureMatcher::matchBoundaryG2(bPatch, chainBig, bigEdge, bigFace);
            check("Probe3e-big: R=400mm cylinder (nU=10) G2",
                  rBig.ok && rBig.meetsG0Tol && rBig.meetsG1Tol && rBig.meetsG2Tol &&
                  rBig.maxG0ErrorMm <= 0.05 && rBig.maxG1AngleDeg <= 0.5 &&
                  (rBig.maxG2RelError <= 0.05 || rBig.maxG2AbsDiffInvMm <= 0.002),
                  "ok=" + std::to_string(rBig.ok) + " G0=" + std::to_string(rBig.maxG0ErrorMm) +
                  " G1=" + std::to_string(rBig.maxG1AngleDeg) + " G2Rel=" + std::to_string(rBig.maxG2RelError * 100.0) +
                  "% G2Abs=" + std::to_string(rBig.maxG2AbsDiffInvMm));
        }
    }

    // PROBE 4: OcctSubD3DCurveExtractor - Closed loop with EXACTLY 1 sharp corner!
    {
        SubDCage cyl = SubDCage::makeCylinder(50.0, 80.0, 12, 4, false);
        cyl.setEdgeCrease(0, 12, 10.0); // single transverse hard crease at vertex 0!
        std::vector<EdgePair> rim;
        for (int i = 0; i < 12; ++i) rim.emplace_back(i, (i + 1) % 12);
        const auto r1Corner = OcctSubD3DCurveExtractor::extract(cyl, rim);
        const double expLen = 2.0 * kPi * 50.0;
        check("Probe4: Closed loop with EXACTLY 1 sharp corner",
              r1Corner.ok && r1Corner.isClosed && r1Corner.isBRepValid && r1Corner.edgeCount == 1 &&
              r1Corner.sharpCornerVertexIndices.size() == 1ULL &&
              r1Corner.totalLengthMm > 0.9 * expLen && r1Corner.maxDeviationMm <= 0.01,
              "ok=" + std::to_string(r1Corner.ok) + " valid=" + std::to_string(r1Corner.isBRepValid) +
              " len=" + std::to_string(r1Corner.totalLengthMm) + " dev=" + std::to_string(r1Corner.maxDeviationMm) +
              " code=" + r1Corner.diagnosticCode + " err=" + r1Corner.errorMessage);
    }

    // PROBE 5: Closed 4-corner 90 deg rect loop -> SubD3DCurveFeature -> SweepFeature -> .tcproj v3 Round-Trip!
    {
        CadWorkspaceDocument ws;
        PartDocument& doc = ws.partDocument();
        SubDCage rectPatch = SubDCage::makeCurvedOpenPatch(160.0, 120.0, 4, 4, 15.0);
        auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
        subd->setCage(rectPatch);
        subd->setKeepOpenShell(true);
        SubDSurfaceFeature* subdPtr = subd.get();
        doc.addFeature(std::move(subd));

        std::vector<EdgePair> bdyEdges;
        for (int i = 0; i < 4; ++i) bdyEdges.emplace_back(i, i + 1);
        for (int j = 0; j < 4; ++j) bdyEdges.emplace_back(j * 5 + 4, (j + 1) * 5 + 4);
        for (int i = 4; i > 0; --i) bdyEdges.emplace_back(4 * 5 + i, 4 * 5 + i - 1);
        for (int j = 4; j > 0; --j) bdyEdges.emplace_back(j * 5, (j - 1) * 5);

        auto crv = std::make_unique<SubD3DCurveFeature>(doc.nextObjectId());
        crv->setSourceFeature(subdPtr);
        crv->setSelectedEdges(bdyEdges);
        SubD3DCurveFeature* crvPtr = crv.get();
        doc.addFeature(std::move(crv));
        doc.recompute();

        const auto pathRefs5 = crvPtr->capturePathEdgeRefs();
        assert(crvPtr->isValid() && crvPtr->isClosed() && crvPtr->edgeCount() == 4 && pathRefs5.size() == 4ULL);
        auto sw = std::make_unique<SweepFeature>(doc.nextObjectId());
        sw->setProfileMode(SweepProfileMode::CircularProfile);
        sw->setCircularDiameterMm(6.0);
        sw->setPathEdgeRefs(pathRefs5, crvPtr);
        SweepFeature* swPtr = sw.get();
        doc.addFeature(std::move(sw));
        doc.recompute();

        const bool swOk = swPtr->isValid() && swPtr->hasShape() && BRepCheck_Analyzer(swPtr->shape()).IsValid() == Standard_True;
        const double vol0 = swOk ? SurfaceBRepOps::computeVolumeMm3(swPtr->shape()) : 0.0;
        const QJsonObject j = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
        CadWorkspaceDocument ws2;
        QString err;
        const bool loadOk = ws2.deserializeFromJson(j, QString(), &err);
        const auto* sw2 = dynamic_cast<const SweepFeature*>(ws2.partDocument().feature(swPtr->id()));
        const bool rtOk = loadOk && sw2 && sw2->isValid() && sw2->hasShape() &&
                          std::abs(SurfaceBRepOps::computeVolumeMm3(sw2->shape()) - vol0) / std::max(1.0, vol0) < 1e-4;
        check("Probe5: Closed 4-corner 90deg SubD3DCurve -> Sweep -> .tcproj v3 round-trip",
              swOk && rtOk,
              "swOk=" + std::to_string(swOk) + " vol=" + std::to_string(vol0) +
              " err=" + swPtr->errorMessage().toStdString() + " rtOk=" + std::to_string(rtOk));
    }

    // PROBE 6: OcctSubD3DCurveExtractor on Cone pureQuadCap tiny ring (1e-2 mm) & flat straight edge
    {
        ConePrimitiveOptions co;
        co.bottomRadiusMm = 40.0; co.topRadiusMm = 0.0; co.heightMm = 80.0;
        co.radialSegs = 8; co.heightSegs = 3; co.capped = true; co.pureQuadCap = true;
        const auto coneRes = SubDWave2Primitives::makeCone(co);
        if (coneRes.ok) {
            // Pick a vertical meridian edge chain from bottom to near-apex
            const auto eMap = coneRes.cage.buildEdgeMap();
            std::vector<EdgePair> tinyEdges;
            for (const auto& [k, inc] : eMap) {
                const double len = (coneRes.cage.vertices()[static_cast<size_t>(inc.v0)] -
                                    coneRes.cage.vertices()[static_cast<size_t>(inc.v1)]).norm();
                if (len < 0.05) { tinyEdges.emplace_back(inc.v0, inc.v1); break; }
            }
            if (!tinyEdges.empty()) {
                const auto rTiny = OcctSubD3DCurveExtractor::extract(coneRes.cage, tinyEdges);
                check("Probe6a: Cone pureQuadCap tiny edge (1e-2 mm) curve extraction",
                      rTiny.ok && rTiny.isBRepValid && rTiny.maxDeviationMm <= 0.01,
                      "ok=" + std::to_string(rTiny.ok) + " len=" + std::to_string(rTiny.totalLengthMm) +
                      " code=" + rTiny.diagnosticCode + " err=" + rTiny.errorMessage);
            }
        }
        SubDCage flat = SubDCage::makePlaneGrid(100.0, 100.0, 4, 4);
        const auto rFlatCrv = OcctSubD3DCurveExtractor::extract(flat, {{0, 1}, {1, 2}, {2, 3}, {3, 4}});
        TopTools_IndexedMapOfShape em;
        if (rFlatCrv.ok) TopExp::MapShapes(rFlatCrv.wire, TopAbs_EDGE, em);
        bool isC2Deg3 = false;
        if (em.Extent() == 1) {
            double f = 0, l = 0;
            Handle(Geom_BSplineCurve) bs = Handle(Geom_BSplineCurve)::DownCast(BRep_Tool::Curve(TopoDS::Edge(em(1)), f, l));
            isC2Deg3 = !bs.IsNull() && bs->Degree() == 3 && bs->Continuity() >= GeomAbs_C2;
        }
        check("Probe6b: Straight planar edge -> C2 cubic B-Spline",
              rFlatCrv.ok && rFlatCrv.isBRepValid && isC2Deg3 && rFlatCrv.maxDeviationMm <= 0.01,
              "ok=" + std::to_string(rFlatCrv.ok) + " isC2Deg3=" + std::to_string(isC2Deg3) +
              " dev=" + std::to_string(rFlatCrv.maxDeviationMm));
    }

    // PROBE 7: SubDSurfaceFeature stale evaluatedBaseCage / evaluatedSurfaceCage after mutation!
    {
        SubDSurfaceFeature sf(1);
        SubDCage cA = SubDCage::makePlaneGrid(100.0, 100.0, 2, 2);
        sf.setCage(cA);
        sf.setKeepOpenShell(true);
        assert(sf.recompute());
        const double zBefore = sf.evaluatedSurfaceCage().vertices()[0].z();

        SubDCage cB = cA;
        for (auto& v : cB.vertices()) v.z() += 50.0;
        sf.setCage(cB); // mutated, NOT yet recomputed!
        const double zAfterSet = sf.evaluatedSurfaceCage().vertices()[0].z();
        const double zBaseAfterSet = sf.evaluatedBaseCage().vertices()[0].z();
        check("Probe7a: evaluatedSurfaceCage/BaseCage immediately reflects setCage() without stale cache",
              std::abs(zAfterSet - (zBefore + 50.0)) < 1e-6 && std::abs(zBaseAfterSet - (zBefore + 50.0)) < 1e-6,
              "zBefore=" + std::to_string(zBefore) + " zSurfAfter=" + std::to_string(zAfterSet) +
              " zBaseAfter=" + std::to_string(zBaseAfterSet));

        // Also test cache-hit path after recomputing cB then reverting to cA with cached BRep
        sf.recompute();
        const TopoDS_Shape shapeB = sf.shape();
        const auto provB = sf.faceProvenance();
        const QString shaB = sf.computeCageSha256();
        sf.setCage(cA);
        sf.recompute(); // now m_evaluatedSurfaceCage holds cA
        sf.setCage(cB);
        sf.setCachedBrep(shapeB, provB, shaB, false);
        sf.recompute(); // CACHE HIT for cB!
        const double zAfterCacheHit = sf.evaluatedSurfaceCage().vertices()[0].z();
        check("Probe7b: evaluatedSurfaceCage reflects cB after cache-hit recompute()",
              sf.lastRecomputeUsedCache() && std::abs(zAfterCacheHit - (zBefore + 50.0)) < 1e-6,
              "usedCache=" + std::to_string(sf.lastRecomputeUsedCache()) + " z=" + std::to_string(zAfterCacheHit));
    }

    // PROBE 8: SubD3DCurveFeature with Live Symmetry + LOD L2->L0 switch
    {
        PartDocument doc;
        // Half patch x in [0, 80] mirrored across X=0
        SubDCage halfPatch;
        for (int j = 0; j <= 3; ++j) {
            for (int i = 0; i <= 3; ++i) {
                halfPatch.addVertex({20.0 * i, 20.0 * j, 10.0 * std::sin(kPi * i / 3.0)});
            }
        }
        for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) { int v = j * 4 + i; halfPatch.addFace({v, v + 1, v + 5, v + 4}); }
        SymmetryPlaneSpec sym;
        sym.origin = {0, 0, 0}; sym.normal = {1, 0, 0}; sym.mode = SymmetryMode::MirrorDuplicate;

        auto sf = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
        sf->setCage(halfPatch);
        sf->setSymmetryPlane(sym);
        sf->setKeepOpenShell(true);
        SubDSurfaceFeature* sfPtr = sf.get();
        doc.addFeature(std::move(sf));

        // Curve along centerline x=0 (vertices 0, 4, 8, 12)
        auto crv = std::make_unique<SubD3DCurveFeature>(doc.nextObjectId());
        crv->setSourceFeature(sfPtr);
        crv->setSelectedEdges({{0, 4}, {4, 8}, {8, 12}});
        SubD3DCurveFeature* crvPtr = crv.get();
        doc.addFeature(std::move(crv));
        doc.recompute();
        check("Probe8a: SubD3DCurveFeature on LiveMirror SubDSurfaceFeature centerline",
              sfPtr->isValid() && crvPtr->isValid() && crvPtr->hasShape(),
              "valid=" + std::to_string(crvPtr->isValid()) + " dev=" + std::to_string(crvPtr->maxDeviationMm()));

        // LOD L2 -> L0 switch with useActiveLodCage = true & Sweep depending on it
        SubDWave2ExtState w2;
        MultiResLodHierarchy lod;
        lod.baseCage = halfPatch;
        lod.activeEditLevel = 2;
        w2.multiResLod = lod;
        sfPtr->setSymmetryPlane(std::nullopt);
        sfPtr->setWave2Ext(w2);
        doc.markDirty(sfPtr->id());
        doc.recompute();
        const SubDCage l2Cage = sfPtr->evaluatedSurfaceCage();
        const auto l2Edges = l2Cage.buildEdgeMap();
        // Pick an edge with vertex index >= halfPatch.vertexCount() (only exists at L2!)
        EdgePair highIdxEdge{-1, -1};
        for (const auto& [k, inc] : l2Edges) {
            if (inc.v0 >= static_cast<int>(halfPatch.vertexCount()) && inc.v1 >= static_cast<int>(halfPatch.vertexCount())) {
                highIdxEdge = {inc.v0, inc.v1}; break;
            }
        }
        crvPtr->setUseActiveLodCage(true);
        crvPtr->setSelectedEdges({highIdxEdge});
        doc.markDirty(crvPtr->id());
        doc.recompute();
        const bool okAtL2 = crvPtr->isValid() && crvPtr->hasShape();
        // Now downgrade LOD L2 -> L0
        w2.multiResLod->activeEditLevel = 0;
        sfPtr->setWave2Ext(w2);
        doc.markDirty(sfPtr->id());
        doc.recompute();
        check("Probe8b: LOD L2->L0 switch fails SubD3DCurve gracefully with no stale shape",
              okAtL2 && !crvPtr->isValid() && !crvPtr->hasShape() && !crvPtr->diagnosticCode().isEmpty(),
              "okAtL2=" + std::to_string(okAtL2) + " validAtL0=" + std::to_string(crvPtr->isValid()) +
              " code=" + crvPtr->diagnosticCode().toStdString());
    }

    // PROBE 9: Real historical Wave 1 .tcproj files + Solid-edge Sweep round-trip + Wrong-type link + Validation gaps!
    {
        auto testRealWave1File = [&](const char* relPath) {
            QFile f(QString::fromLatin1(relPath));
            if (!f.exists()) {
                std::cout << "  [SKIP] Historical file not found: " << relPath << "\n";
                return;
            }
            assert(f.open(QIODevice::ReadOnly));
            const QJsonDocument jdoc = QJsonDocument::fromJson(f.readAll());
            assert(jdoc.isObject());
            CadWorkspaceDocument ws;
            QString err;
            const bool ok = ws.deserializeFromJson(jdoc.object(), QString(), &err);
            check(relPath, ok && ws.lastLoadWarnings().empty(),
                  "ok=" + std::to_string(ok) + " warns=" + std::to_string(ws.lastLoadWarnings().size()) +
                  " err=" + err.toStdString());
        };
        testRealWave1File("C:/Users/PC/Documents/stl_CAD/debug_output/surface-s7/live_audit_q2.tcproj");
        testRealWave1File("C:/Users/PC/Documents/stl_CAD/debug_output/surface-s7/live_audit_q2_p3.tcproj");

        // Solid-edge SweepFeature (ExtrudeFeature -> SweepFeature along solid edge) round-trip .tcproj v3
        {
            CadWorkspaceDocument ws;
            PartDocument& doc = ws.partDocument();
            Sketch* skPtr = doc.addSketch(TubeCAD::Geometry::Plane::XY());
            auto* p0 = skPtr->addPoint(0, 0); auto* p1 = skPtr->addPoint(60, 0);
            auto* p2 = skPtr->addPoint(60, 40); auto* p3 = skPtr->addPoint(0, 40);
            skPtr->addLine(p0, p1); skPtr->addLine(p1, p2); skPtr->addLine(p2, p3); skPtr->addLine(p3, p0);

            auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
            ext->setSketch(skPtr);
            ext->setDepth(30.0);
            ExtrudeFeature* extPtr = ext.get();
            doc.addFeature(std::move(ext));
            doc.recompute();
            assert(extPtr->isValid() && extPtr->hasShape());

            TopoDS_Edge topLongEdge;
            for (TopExp_Explorer eExp(extPtr->shape(), TopAbs_EDGE); eExp.More(); eExp.Next()) {
                const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
                GProp_GProps props; BRepGProp::LinearProperties(e, props);
                if (props.Mass() > 55.0 && std::abs(props.CentreOfMass().Z() - 30.0) < 0.5) {
                    topLongEdge = e; break;
                }
            }
            assert(!topLongEdge.IsNull());
            const TopoRef edgeRef = SolidEdgeSelector::captureEdgeRef(
                0, extPtr->id(), topLongEdge, extPtr->shape(), extPtr->shapeHistory());

            auto sw = std::make_unique<SweepFeature>(doc.nextObjectId());
            sw->setProfileMode(SweepProfileMode::CircularProfile);
            sw->setCircularDiameterMm(6.0);
            sw->setPathEdgeRefs({edgeRef}, extPtr);
            SweepFeature* swPtr = sw.get();
            doc.addFeature(std::move(sw));
            doc.recompute();
            const double vBefore = swPtr->isValid() ? SurfaceBRepOps::computeVolumeMm3(swPtr->shape()) : 0.0;

            const QJsonObject j = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
            CadWorkspaceDocument ws2;
            QString err;
            const bool loaded = ws2.deserializeFromJson(j, QString(), &err);
            const auto* sw2 = dynamic_cast<const SweepFeature*>(ws2.partDocument().feature(swPtr->id()));
            const bool ok = loaded && sw2 && sw2->isValid() && sw2->hasShape() &&
                            std::abs(SurfaceBRepOps::computeVolumeMm3(sw2->shape()) - vBefore) / std::max(1.0, vBefore) < 1e-5;
            check("Probe9b: Solid-edge SweepFeature (Extrude->Sweep) .tcproj v3 round-trip",
                  ok, "vBefore=" + std::to_string(vBefore) + " loaded=" + std::to_string(loaded) + " err=" + err.toStdString());
        }

        // Validation gap checks in ProjectSerializerV2SurfaceWave2Codec & SurfaceCodec:
        {
            CadWorkspaceDocument baseWs;
            Sketch* skPtr = baseWs.partDocument().addSketch(TubeCAD::Geometry::Plane::XY());
            auto* p0 = skPtr->addPoint(0, 0); auto* p1 = skPtr->addPoint(20, 0);
            auto* p2 = skPtr->addPoint(20, 20); auto* p3 = skPtr->addPoint(0, 20);
            skPtr->addLine(p0, p1); skPtr->addLine(p1, p2); skPtr->addLine(p2, p3); skPtr->addLine(p3, p0);
            auto ext = std::make_unique<ExtrudeFeature>(baseWs.partDocument().nextObjectId());
            ext->setSketch(skPtr); ext->setDepth(10.0);
            const int extId = ext->id();
            baseWs.partDocument().addFeature(std::move(ext));
            auto subd = std::make_unique<SubDSurfaceFeature>(baseWs.partDocument().nextObjectId());
            subd->setCage(SubDCage::makePlaneGrid(100, 100, 2, 2));
            subd->setKeepOpenShell(true);
            SubDSurfaceFeature* subdPtr = subd.get();
            baseWs.partDocument().addFeature(std::move(subd));
            auto crv = std::make_unique<SubD3DCurveFeature>(baseWs.partDocument().nextObjectId());
            crv->setSourceFeature(subdPtr);
            crv->setSelectedEdges({{0, 1}, {1, 2}});
            baseWs.partDocument().addFeature(std::move(crv));
            baseWs.partDocument().recompute();

            const QJsonObject valid = baseWs.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);

            // 9c: SubD3DCurveFeature pointing to ExtrudeFeature (wrong feature type!)
            {
                QJsonObject bad = valid;
                QJsonArray feats = bad[QStringLiteral("features")].toArray();
                QJsonObject crvObj = feats[2].toObject();
                crvObj[QStringLiteral("sourceSubDFeatureId")] = extId;
                feats[2] = crvObj;
                bad[QStringLiteral("features")] = feats;
                CadWorkspaceDocument dst; QString err;
                const bool ok = dst.deserializeFromJson(bad, QString(), &err);
                check("Probe9c: SubD3DCurveFeature linking to non-SubD feature MUST be rejected",
                      !ok, "rejected=" + std::to_string(!ok) + " err=" + err.toStdString());
            }

            // 9d: dimensionConstraint kind=1 (EdgeLengthMm) with missing/negative vA/vB
            {
                QJsonObject bad = valid;
                QJsonArray feats = bad[QStringLiteral("features")].toArray();
                QJsonObject sfObj = feats[1].toObject();
                sfObj[QStringLiteral("wave2Ext")] = QJsonObject{
                    {QStringLiteral("dimensionsEnabled"), true},
                    {QStringLiteral("dimensionConstraints"), QJsonArray{QJsonObject{
                        {QStringLiteral("id"), 1}, {QStringLiteral("kind"), 1}, {QStringLiteral("targetValue"), 50.0}
                    }}}
                };
                feats[1] = sfObj;
                bad[QStringLiteral("features")] = feats;
                CadWorkspaceDocument dst; QString err;
                const bool ok = dst.deserializeFromJson(bad, QString(), &err);
                check("Probe9d: wave2Ext EdgeLengthMm missing vA/vB MUST be rejected",
                      !ok, "rejected=" + std::to_string(!ok) + " err=" + err.toStdString());
            }

            // 9e: dimensionSolveOptions.symmetryPlane with zero normal [0,0,0]
            {
                QJsonObject bad = valid;
                QJsonArray feats = bad[QStringLiteral("features")].toArray();
                QJsonObject sfObj = feats[1].toObject();
                sfObj[QStringLiteral("wave2Ext")] = QJsonObject{
                    {QStringLiteral("dimensionsEnabled"), true},
                    {QStringLiteral("dimensionSolveOptions"), QJsonObject{
                        {QStringLiteral("useSymmetryPlane"), true},
                        {QStringLiteral("symmetryPlane"), QJsonObject{
                            {QStringLiteral("origin"), QJsonArray{0, 0, 0}},
                            {QStringLiteral("normal"), QJsonArray{0, 0, 0}}
                        }}
                    }}
                };
                feats[1] = sfObj;
                bad[QStringLiteral("features")] = feats;
                CadWorkspaceDocument dst; QString err;
                const bool ok = dst.deserializeFromJson(bad, QString(), &err);
                check("Probe9e: wave2Ext symmetryPlane zero normal MUST be rejected",
                      !ok, "rejected=" + std::to_string(!ok) + " err=" + err.toStdString());
            }

            // 9f: multiResLod duplicate level=1 entries
            {
                QJsonObject bad = valid;
                QJsonArray feats = bad[QStringLiteral("features")].toArray();
                QJsonObject sfObj = feats[1].toObject();
                sfObj[QStringLiteral("wave2Ext")] = QJsonObject{
                    {QStringLiteral("multiResLod"), QJsonObject{
                        {QStringLiteral("activeEditLevel"), 1},
                        {QStringLiteral("levels"), QJsonArray{
                            QJsonObject{{QStringLiteral("level"), 1}},
                            QJsonObject{{QStringLiteral("level"), 1}}
                        }}
                    }}
                };
                feats[1] = sfObj;
                bad[QStringLiteral("features")] = feats;
                CadWorkspaceDocument dst; QString err;
                const bool ok = dst.deserializeFromJson(bad, QString(), &err);
                check("Probe9f: wave2Ext duplicate multiResLod level MUST be rejected",
                      !ok, "rejected=" + std::to_string(!ok) + " err=" + err.toStdString());
            }

            // 9g: powerShellEnabled=true without powerShellOptions
            {
                QJsonObject bad = valid;
                QJsonArray feats = bad[QStringLiteral("features")].toArray();
                QJsonObject sfObj = feats[1].toObject();
                sfObj[QStringLiteral("wave2Ext")] = QJsonObject{
                    {QStringLiteral("powerShellEnabled"), true}
                };
                feats[1] = sfObj;
                bad[QStringLiteral("features")] = feats;
                CadWorkspaceDocument dst; QString err;
                const bool ok = dst.deserializeFromJson(bad, QString(), &err);
                check("Probe9g: wave2Ext powerShellEnabled=true missing options MUST be rejected",
                      !ok, "rejected=" + std::to_string(!ok) + " err=" + err.toStdString());
            }
        }
    }

    // PROBE 10: VerifierLoop Oracle 5 KeepOut MUST respect Wave 2 Dimensions + PowerShell thickness!
    {
        CadWorkspaceDocument ws;
        PartDocument& doc = ws.partDocument();
        // Obstacle box at Z in [-25, -5], X/Y in [-40, 40]
        Sketch* skPtr = doc.addSketch(TubeCAD::Geometry::Plane(TubeCAD::Geometry::Point3(0, 0, -25.0), TubeCAD::Geometry::Vector3(0, 0, 1)));
        auto* p0 = skPtr->addPoint(-40, -40); auto* p1 = skPtr->addPoint(40, -40);
        auto* p2 = skPtr->addPoint(40, 40); auto* p3 = skPtr->addPoint(-40, 40);
        skPtr->addLine(p0, p1); skPtr->addLine(p1, p2); skPtr->addLine(p2, p3); skPtr->addLine(p3, p0);

        auto box = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
        box->setSketch(skPtr); box->setDepth(20.0); // top at Z = -5 mm
        const int boxId = box->id();
        doc.addFeature(std::move(box));

        // Base Sub-D plane at Z = +15 mm (20 mm clearance from box top at -5 mm -> well clear!)
        SubDCage cage = SubDCage::makePlaneGrid(100.0, 100.0, 2, 2);
        for (auto& v : cage.vertices()) v.z() += 15.0;
        // Dimension constraint pulls center vertex (4) down to Z = -10 mm (PENETRATING obstacle box!)
        SubDDimensionConstraint pullDown;
        pullDown.id = 1; pullDown.kind = SubDDimConstraintKind::PlaneOffsetMm;
        pullDown.vertexIndices = {4}; pullDown.planeOrigin = {0, 0, 0};
        pullDown.planeNormal = {0, 0, 1}; pullDown.targetValue = -10.0;

        auto sf = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
        sf->setCage(cage);
        sf->setKeepOpenShell(true);
        sf->setDimensionConstraints({pullDown}, true);
        sf->setKeepOutRefs({{boxId, QStringLiteral("ObstacleBox"), 5.0, true}});
        doc.addFeature(std::move(sf));
        doc.recompute();

        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(ws);
        check("Probe10a: VerifierLoop Oracle 5 KeepOut detects collision caused by Wave 2 Dimension constraint",
              hasDiagCode(rep, QStringLiteral("ERR_KEEPOUT_COLLISION")),
              "diagCount=" + std::to_string(rep.diagnostics.size()));

        // Probe10b: PowerShell variable-t inward thickness causing KeepOut collision when thickenEnabled == false!
        CadWorkspaceDocument wsPs;
        PartDocument& docPs = wsPs.partDocument();
        Sketch* skPs = docPs.addSketch(TubeCAD::Geometry::Plane(TubeCAD::Geometry::Point3(0, 0, -20.0), TubeCAD::Geometry::Vector3(0, 0, 1)));
        auto* q0 = skPs->addPoint(-40, -40); auto* q1 = skPs->addPoint(40, -40);
        auto* q2 = skPs->addPoint(40, 40); auto* q3 = skPs->addPoint(-40, 40);
        skPs->addLine(q0, q1); skPs->addLine(q1, q2); skPs->addLine(q2, q3); skPs->addLine(q3, q0);
        auto boxPs = std::make_unique<ExtrudeFeature>(docPs.nextObjectId());
        boxPs->setSketch(skPs); boxPs->setDepth(18.0); // top at Z = -2 mm
        const int boxPsId = boxPs->id();
        docPs.addFeature(std::move(boxPs));

        // Base Sub-D plane at Z = +1.0 mm (3 mm above box top -> clear as 0-thickness sheet,
        // but 6.0 mm inward PowerShell penetrates box by -3.0 mm!)
        SubDCage cagePs = SubDCage::makePlaneGrid(100.0, 100.0, 2, 2);
        for (auto& v : cagePs.vertices()) v.z() += 1.0;
        for (size_t fi = 0; fi < cagePs.faceCount(); ++fi) {
            cagePs.setFaceBoundaryGroup(static_cast<int>(fi), SubDCage::packFaceGroup(SubDCage::kSkinOuter, 1));
        }
        PowerShellOptions psKeep;
        psKeep.baseOptions.thicknessMm = 2.0;
        psKeep.baseOptions.inward = true;
        psKeep.regionThicknessMm[1] = 6.0;

        auto sfPs = std::make_unique<SubDSurfaceFeature>(docPs.nextObjectId());
        sfPs->setCage(cagePs);
        sfPs->setThickenEnabled(false);
        sfPs->setKeepOpenShell(false);
        sfPs->setPowerShellOptions(psKeep, true);
        sfPs->setKeepOutRefs({{boxPsId, QStringLiteral("PowerShellObstacle"), 2.0, true}});
        docPs.addFeature(std::move(sfPs));
        docPs.recompute();

        const SandboxVerifyReport repPs = VerifierLoop::evaluateWorkspace(wsPs);
        check("Probe10b: VerifierLoop Oracle 5 KeepOut accounts for Wave 2 PowerShell variable-t thickness",
              hasDiagCode(repPs, QStringLiteral("ERR_KEEPOUT_COLLISION")),
              "diagCount=" + std::to_string(repPs.diagnostics.size()));
    }
    std::cout << "  PASS\n";
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testGbSfW208G2CurvatureMatchCylinderAndTorus();
    testGbSfW209SubD3DCurveAndSweepAutoUpdate();
    testGbSfW210PersistenceWave2ExtCompatAndOracles();
    testGbSfW2Neg04UnderconstrainedG2AndCorruptWave2Json();
    testW2S3AdversarialHardeningRegressions();
    std::cout << "ALL SurfaceWave2G2CurvePersistTest CHECKS PASSED!\n";
    return 0;
}
