// tests/Unit/test_sf_s3_flatten_pin_match.cpp
// Layer 2 Headless TDD Suite for SF-S3 GB-SF-05:
// Flatten (SubDFlatPad <= 0.01 mm) -> Thicken 2.5 -> OcctPatchBridge FaceProvenanceMap ->
// Hole Wizard M8 -> Edit curved neighbors +/-8 mm -> Rebuild (0 WARN_MISSING_TOPOREF, <= 0.05 mm)
// + OcctCadBoundaryMatcher (G0 <= 0.05 mm, G1 <= 1.0 deg) + Delete & Knit (WARN_CAD_MATCH_GAP).
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Trsf.hxx>

#include <QCoreApplication>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_set>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

double measureFaceFlatnessMm(const TopoDS_Face& face, const Eigen::Vector3d& planeOrigin, const Eigen::Vector3d& planeNormal)
{
    Standard_Real u0 = 0.0, u1 = 0.0, v0 = 0.0, v1 = 0.0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    BRepAdaptor_Surface surf(face, Standard_False);
    double maxDist = 0.0;
    for (int iu = 0; iu <= 6; ++iu) {
        const double u = u0 + (u1 - u0) * (static_cast<double>(iu) / 6.0);
        for (int iv = 0; iv <= 6; ++iv) {
            const double v = v0 + (v1 - v0) * (static_cast<double>(iv) / 6.0);
            const gp_Pnt p = surf.Value(u, v);
            const Eigen::Vector3d pt(p.X(), p.Y(), p.Z());
            maxDist = std::max(maxDist, std::abs((pt - planeOrigin).dot(planeNormal)));
        }
    }
    return maxDist;
}

Eigen::Vector3d faceCentroid(const TopoDS_Face& face)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    const gp_Pnt c = props.CentreOfMass();
    return Eigen::Vector3d(c.X(), c.Y(), c.Z());
}

bool findHoleCylinderAxisCenter(const TopoDS_Shape& shape,
                                const Eigen::Vector3d& expectedCenter,
                                double expectedRadiusMm,
                                Eigen::Vector3d& outClosestAxisPt)
{
    bool found = false;
    double bestErr = 1e9;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face f = TopoDS::Face(exp.Current());
        BRepAdaptor_Surface surf(f);
        if (surf.GetType() != GeomAbs_Cylinder) continue;
        const gp_Cylinder cyl = surf.Cylinder();
        if (std::abs(cyl.Radius() - expectedRadiusMm) > 0.25) continue;
        const gp_Pnt loc = cyl.Location();
        const gp_Dir dir = cyl.Axis().Direction();
        const Eigen::Vector3d a0(loc.X(), loc.Y(), loc.Z());
        const Eigen::Vector3d d(dir.X(), dir.Y(), dir.Z());
        const Eigen::Vector3d proj = a0 + ((expectedCenter - a0).dot(d)) * d;
        const double err = (proj - expectedCenter).norm();
        if (err < bestErr) {
            bestErr = err;
            outClosestAxisPt = proj;
            found = true;
        }
    }
    return found;
}

void testGbSf05FlattenProvenanceAndHoleRebuild()
{
    std::cout << "[SF-S3-1] GB-SF-05 Flatten (SubDFlatPad <= 0.01 mm) -> Thicken 2.5 -> Provenance -> Hole M8 -> +/-8 mm Rebuild...\n";

    // Default BRepConversionOptions MUST enable Bfr G1 refinement
    BRepConversionOptions defaultOpts;
    assert(defaultOpts.enableBfrG1Refinement == true);

    // Build 12x12 curved open patch (240 x 240 mm, bulge 20 mm)
    SubDCage openCage = SubDCage::makeCurvedOpenPatch(240.0, 240.0, 12, 12, 20.0);
    // Select center 2x2 faces: rows 5,6 and cols 5,6 in 12x12 grid
    const std::vector<int> padFaces = {5 * 12 + 5, 5 * 12 + 6, 6 * 12 + 5, 6 * 12 + 6};
    FlattenOptions fOpts;
    fOpts.mode = FlattenPlaneMode::BestFit;
    fOpts.includeOneRingForLimitFlatness = true;
    fOpts.tagAsSubDFlatPad = true;
    const FlattenResult fRes = SubDTopologyOps::flattenToPlane(openCage, padFaces, fOpts);
    assert(fRes.ok);
    assert(fRes.maxSignedDistAfterMm <= 0.010);

    // Collect vertices belonging to pad + its 1-ring (protected from the +/-8 mm curved edit)
    std::unordered_set<int> padVerts;
    for (int fi : padFaces) {
        for (int vi : openCage.faces()[static_cast<size_t>(fi)]) padVerts.insert(vi);
    }
    std::unordered_set<int> padAndOneRingVerts = padVerts;
    for (const auto& f : openCage.faces()) {
        bool touch = false;
        for (int vi : f) if (padVerts.count(vi)) { touch = true; break; }
        if (touch) {
            for (int vi : f) padAndOneRingVerts.insert(vi);
        }
    }

    // Build thickened cage directly first to check OcctPatchBridge provenance 100% coverage
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.rimProfile = RimProfile::SoftBevel;
    const ThickenResult thRes = SubDCageThickener::thicken(openCage, tOpts);
    assert(thRes.ok);

    OcctPatchBridge bridge;
    const BRepConversionResult conv = bridge.convert(thRes.closedCage, defaultOpts);
    assert(conv.ok && conv.isSolid && conv.isBRepValid);
    assert(static_cast<int>(conv.faceProvenance.size()) == conv.faceCount);

    int flatPadFaceCount = 0;
    int outerSkinFaceCount = 0;
    int innerSkinFaceCount = 0;
    int rimFaceCount = 0;
    for (const auto& entry : conv.faceProvenance) {
        assert(entry.faceIndex >= 1 && entry.faceIndex <= conv.faceCount);
        assert(!entry.baseFaceIds.empty());
        if (entry.skinLayer == SubDCage::kSkinOuter && entry.userRegionId == SubDCage::kRegionFlatPad) {
            flatPadFaceCount++;
        } else if (entry.skinLayer == SubDCage::kSkinOuter) {
            outerSkinFaceCount++;
        } else if (entry.skinLayer == SubDCage::kSkinInner) {
            innerSkinFaceCount++;
        } else if (entry.skinLayer == SubDCage::kSkinRim) {
            rimFaceCount++;
        }
    }
    assert(flatPadFaceCount >= 1);
    assert(outerSkinFaceCount >= 1);
    assert(innerSkinFaceCount >= 1);
    assert(rimFaceCount >= 1);

    // Now test full PartDocument Path A workflow: SubDSurfaceFeature + HoleWizardFeature M8
    PartDocument doc;
    auto subdFeat = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subdFeat->setName(QStringLiteral("FairingWithPad"));
    subdFeat->setCage(openCage);
    subdFeat->setThickenEnabled(true);
    subdFeat->setThickenOptions(tOpts);
    SubDSurfaceFeature* subdPtr = subdFeat.get();
    doc.addFeature(std::move(subdFeat));
    doc.recompute();

    assert(subdPtr->isValid() && subdPtr->hasShape());
    assert(!subdPtr->isOpenShell());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(doc.bodyRegistry().activeBodies().front().kind == BodyKind::Solid);
    assert(subdPtr->shapeHistory() != nullptr);

    // Find the SubDFlatPad face via FeatureShapeHistory
    TopoDS_Face flatPadFace;
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(subdPtr->shape(), TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(faceMap(i));
        SemanticFaceKey key;
        if (subdPtr->shapeHistory()->findFaceKey(f, key) && key.role == TopoRole::SubDFlatPad) {
            flatPadFace = f;
            break;
        }
    }
    assert(!flatPadFace.IsNull());

    const double brepPadFlatness = measureFaceFlatnessMm(flatPadFace, fRes.planeOrigin, fRes.planeNormal);
    std::cout << "  SubDFlatPad B-Rep flatness = " << brepPadFlatness << " mm (<= 0.010 mm)\n";
    assert(brepPadFlatness <= 0.010);
    const Eigen::Vector3d padCenterBefore = faceCentroid(flatPadFace);

    // Attach Hole Wizard M8 (Ø8.5 mm) at center of SubDFlatPad using FaceUV TopoRef v2
    HoleHostSupport hostSupport;
    TubeCAD::Geometry::Plane hostPlane;
    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    assert(HoleWizardHostOps::captureHostSupport(*subdPtr, bodyId, flatPadFace, hostSupport, hostPlane));
    assert(hostSupport.hostFaceRef.role == TopoRole::SubDFlatPad);

    auto holeFeat = std::make_unique<HoleWizardFeature>(doc.nextObjectId());
    holeFeat->setName(QStringLiteral("MountHoleM8"));
    holeFeat->setTargetBody(subdPtr);
    holeFeat->setBoltSize(QStringLiteral("M8"));
    holeFeat->setCustomDiameter(8.5);
    holeFeat->setHoleType(HoleType::Simple);
    holeFeat->setThroughAll(true);
    holeFeat->setPositionMode(HolePositionMode::FaceUV);
    holeFeat->setHostSupport(hostSupport);
    holeFeat->setLocalUVPositions({Eigen::Vector2d(0.0, 0.0)});
    HoleWizardFeature* holePtr = holeFeat.get();
    doc.addFeature(std::move(holeFeat));
    doc.recompute();

    assert(holePtr->isValid() && holePtr->hasShape());
    assert(BRepCheck_Analyzer(holePtr->shape()).IsValid() == Standard_True);
    assert(doc.missingTopoRefFeatures().empty());

    Eigen::Vector3d holeAxisBefore;
    assert(findHoleCylinderAxisCenter(holePtr->shape(), padCenterBefore, 4.25, holeAxisBefore));
    assert((holeAxisBefore - padCenterBefore).norm() <= 0.050);

    // Now pull curved vertices outside the flat pad + 1-ring by +8.0 mm (left) and -8.0 mm (right)
    SubDCage editedCage = openCage;
    int movedCount = 0;
    for (int vi = 0; vi < static_cast<int>(editedCage.vertexCount()); ++vi) {
        if (padAndOneRingVerts.count(vi)) continue;
        auto& p = editedCage.vertices()[static_cast<size_t>(vi)];
        if (p.x() < -50.0) { p.z() += 8.0; movedCount++; }
        else if (p.x() > 50.0) { p.z() -= 8.0; movedCount++; }
    }
    assert(movedCount > 20);

    subdPtr->setCage(editedCage);
    doc.markDirty(subdPtr->id());
    doc.recompute();

    assert(subdPtr->isValid() && subdPtr->hasShape());
    assert(holePtr->isValid() && holePtr->hasShape());
    assert(BRepCheck_Analyzer(holePtr->shape()).IsValid() == Standard_True);
    assert(doc.missingTopoRefFeatures().empty());
    assert(!holePtr->errorMessage().contains(QLatin1String("TOPOREF"), Qt::CaseInsensitive));

    // Measure rebuilt hole center vs rebuilt SubDFlatPad center
    TopoDS_Face flatPadAfter;
    TopTools_IndexedMapOfShape faceMapAfter;
    TopExp::MapShapes(subdPtr->shape(), TopAbs_FACE, faceMapAfter);
    for (int i = 1; i <= faceMapAfter.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(faceMapAfter(i));
        SemanticFaceKey key;
        if (subdPtr->shapeHistory()->findFaceKey(f, key) && key.role == TopoRole::SubDFlatPad) {
            flatPadAfter = f;
            break;
        }
    }
    assert(!flatPadAfter.IsNull());
    const Eigen::Vector3d padCenterAfter = faceCentroid(flatPadAfter);
    Eigen::Vector3d holeAxisAfter;
    assert(findHoleCylinderAxisCenter(holePtr->shape(), padCenterAfter, 4.25, holeAxisAfter));
    const double holeErrMm = (holeAxisAfter - padCenterAfter).norm();
    std::cout << "  Rebuilt M8 hole center error after +/-8 mm curved edit = " << holeErrMm << " mm (<= 0.050 mm)\n";
    assert(holeErrMm <= 0.050);
    std::cout << "  PASS\n";
}

void testCadBoundaryMatchG0G1AndDeleteKnit()
{
    std::cout << "[SF-S3-2] OcctCadBoundaryMatcher G0 <= 0.05 mm, G1 <= 1.0 deg & Delete & Knit (WARN_CAD_MATCH_GAP)...\n";

    // Build curved cylindrical CAD face: radius 80 mm around Z axis, theta in [-30, +30] deg, z in [-30, +30] mm
    const double R = 80.0;
    Handle(Geom_CylindricalSurface) cylSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), R);
    const double uMin = -kPi / 6.0;
    const double uMax = +kPi / 6.0;
    const double vMin = -30.0;
    const double vMax = +30.0;
    BRepBuilderAPI_MakeFace cylFaceMaker(cylSurf, uMin, uMax, vMin, vMax, 1e-6);
    assert(cylFaceMaker.IsDone());
    const TopoDS_Face cylFace = cylFaceMaker.Face();

    // Build a 4x4 open Sub-D patch extending from the z = +30 mm circular rim upward to z = +90 mm,
    // deliberately perturbed in position (~3 mm) and tangent (~15 deg) along the bottom border (row j=0).
    const int nU = 6;
    const int nV = 4;
    SubDCage patch;
    for (int j = 0; j <= nV; ++j) {
        const double z = vMax + 15.0 * static_cast<double>(j);
        for (int i = 0; i <= nU; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(nU);
            const double theta = uMin + (uMax - uMin) * frac;
            // Perturb radius outward by 3 mm at j=0 and tilt outward at j=1 (~15 deg tilt)
            const double rPerturb = (j == 0) ? (R + 3.0) : ((j == 1) ? (R + 6.5) : (R + 4.0 * static_cast<double>(j)));
            const double zPerturb = (j == 0) ? (z + 2.0 * std::sin(kPi * frac)) : z;
            patch.addVertex({rPerturb * std::cos(theta), rPerturb * std::sin(theta), zPerturb});
        }
    }
    for (int j = 0; j < nV; ++j) {
        for (int i = 0; i < nU; ++i) {
            const int v00 = j * (nU + 1) + i;
            const int v10 = v00 + 1;
            const int v11 = v00 + (nU + 1) + 1;
            const int v01 = v00 + (nU + 1);
            patch.addFace({v00, v10, v11, v01});
        }
    }

    // Border chain along j = 0 (vertices 0..nU)
    std::vector<int> borderChain;
    for (int i = 0; i <= nU; ++i) borderChain.push_back(i);

    // Find the top circular edge of cylFace (z == vMax)
    TopoDS_Edge targetEdge;
    for (TopExp_Explorer eExp(cylFace, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        GProp_GProps props;
        BRepGProp::LinearProperties(e, props);
        if (props.Mass() > 10.0 && std::abs(props.CentreOfMass().Z() - vMax) < 1.0) {
            targetEdge = e;
            break;
        }
    }
    assert(!targetEdge.IsNull());

    CadBoundaryMatchOptions mOpts;
    mOpts.continuity = CadMatchContinuity::G1;
    mOpts.g0TolMm = 0.05;
    mOpts.g1TolDeg = 1.0;
    const CadBoundaryMatchResult mRes =
        OcctCadBoundaryMatcher::matchBoundaryG0G1(patch, borderChain, targetEdge, cylFace, mOpts);
    std::cout << "  CAD Match G0/G1: ok=" << mRes.ok
              << " maxG0=" << mRes.maxG0ErrorMm << " mm"
              << " maxG1=" << mRes.maxG1AngleDeg << " deg"
              << " err=" << mRes.errorMessage << std::endl;
    assert(mRes.ok);
    assert(mRes.meetsG0Tol && mRes.maxG0ErrorMm <= 0.050);
    assert(mRes.meetsG1Tol && mRes.maxG1AngleDeg <= 1.0);

    // Delete & Knit: positive (exact flush replacement) vs negative (0.5 mm gap -> WARN_CAD_MATCH_GAP)
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(-30.0, -30.0, 0.0), gp_Pnt(30.0, 30.0, 40.0)).Shape();
    TopoDS_Face topFace;
    for (TopExp_Explorer fExp(box, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face f = TopoDS::Face(fExp.Current());
        if (std::abs(faceCentroid(f).z() - 40.0) < 1e-3) {
            topFace = f;
            break;
        }
    }
    assert(!topFace.IsNull());

    SubDCage topPatch = SubDCage::makePlaneGrid(60.0, 60.0, 2, 2);
    for (auto& p : topPatch.vertices()) p.z() += 40.0;
    OcctPatchBridge bridge;
    BRepConversionOptions shellOpts;
    shellOpts.makeSolidIfClosed = false;
    const BRepConversionResult flushRep = bridge.convert(topPatch, shellOpts);
    assert(flushRep.ok && flushRep.isBRepValid);

    DeleteAndKnitOptions knitOpts;
    knitOpts.sewingToleranceMm = 1e-3;
    knitOpts.makeSolidIfClosed = true;
    const DeleteAndKnitResult knitOk =
        OcctCadBoundaryMatcher::deleteAndKnit(box, {topFace}, flushRep.shape, knitOpts);
    std::cout << "  Delete & Knit (flush): ok=" << knitOk.ok << " isSolid=" << knitOk.isSolid
              << " valid=" << knitOk.isBRepValid << " warn=" << knitOk.diagnosticCode << "\n";
    assert(knitOk.ok && knitOk.isSolid && knitOk.isBRepValid && !knitOk.hasGapWarning);

    // Deliberately introduce +0.50 mm gap (> sewingToleranceMm = 1e-3 mm) -> MUST emit WARN_CAD_MATCH_GAP, NO broken solid!
    SubDCage gappedPatch = topPatch;
    for (auto& p : gappedPatch.vertices()) p.z() += 0.50;
    const BRepConversionResult gappedRep = bridge.convert(gappedPatch, shellOpts);
    assert(gappedRep.ok && gappedRep.isBRepValid);

    const DeleteAndKnitResult knitGap =
        OcctCadBoundaryMatcher::deleteAndKnit(box, {topFace}, gappedRep.shape, knitOpts);
    std::cout << "  Delete & Knit (0.5mm gap): ok=" << knitGap.ok << " isSolid=" << knitGap.isSolid
              << " hasGapWarning=" << knitGap.hasGapWarning
              << " code=" << knitGap.diagnosticCode
              << " maxGap=" << knitGap.maxGapMm << " mm"
              << " gapPts=" << knitGap.gapLocations3D.size() << "\n";
    assert(!knitGap.ok);
    assert(!knitGap.isSolid);
    assert(knitGap.hasGapWarning);
    assert(knitGap.diagnosticCode == "WARN_CAD_MATCH_GAP");
    assert(knitGap.maxGapMm >= 0.45);
    assert(!knitGap.gapLocations3D.empty());

    // Regression: tilted replacement patch touching at midpoint (0,0,40) with ~0.60 mm corner lift MUST be caught!
    gp_Trsf tiltTrsf;
    tiltTrsf.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 40.0), gp_Dir(1.0, 0.0, 0.0)), 0.022); // ~0.66 mm at y=+/-30
    const TopoDS_Shape tiltedRep = BRepBuilderAPI_Transform(flushRep.shape, tiltTrsf, Standard_True).Shape();
    const DeleteAndKnitResult knitTilted =
        OcctCadBoundaryMatcher::deleteAndKnit(box, {topFace}, tiltedRep, knitOpts);
    std::cout << "  Delete & Knit (midpoint-touching tilted patch): ok=" << knitTilted.ok
              << " code=" << knitTilted.diagnosticCode << " maxGap=" << knitTilted.maxGapMm << " mm\n";
    assert(!knitTilted.ok && !knitTilted.isSolid);
    assert(knitTilted.hasGapWarning && knitTilted.diagnosticCode == "WARN_CAD_MATCH_GAP");
    assert(knitTilted.maxGapMm >= 0.45 && !knitTilted.gapLocations3D.empty());

    // Regression: open-shell deleteAndKnit (makeSolidIfClosed=false) MUST pass when interior patch is flush,
    // and fail with WARN_CAD_MATCH_GAP when interior patch is offset +0.50 mm!
    SubDCage openGrid = SubDCage::makePlaneGrid(90.0, 90.0, 3, 3);
    BRepConversionOptions open1to1 = shellOpts;
    open1to1.packingMode = FacePackingMode::OneToOne;
    const BRepConversionResult hostOpenShell = bridge.convert(openGrid, open1to1);
    assert(hostOpenShell.ok && !hostOpenShell.isSolid && hostOpenShell.isBRepValid);
    TopoDS_Face centerFace;
    for (TopExp_Explorer fExp(hostOpenShell.shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face f = TopoDS::Face(fExp.Current());
        const Eigen::Vector3d c = faceCentroid(f);
        if (std::hypot(c.x(), c.y()) < 5.0) { centerFace = f; break; }
    }
    assert(!centerFace.IsNull());

    SubDCage centerPatch = SubDCage::makePlaneGrid(30.0, 30.0, 1, 1);
    const BRepConversionResult centerRep = bridge.convert(centerPatch, open1to1);
    assert(centerRep.ok && centerRep.isBRepValid);

    DeleteAndKnitOptions openKnitOpts;
    openKnitOpts.sewingToleranceMm = 1e-3;
    openKnitOpts.makeSolidIfClosed = false;
    const DeleteAndKnitResult openKnitOk =
        OcctCadBoundaryMatcher::deleteAndKnit(hostOpenShell.shape, {centerFace}, centerRep.shape, openKnitOpts);
    std::cout << "  Delete & Knit (open shell flush): ok=" << openKnitOk.ok
              << " isSolid=" << openKnitOk.isSolid << " valid=" << openKnitOk.isBRepValid << "\n";
    assert(openKnitOk.ok && !openKnitOk.isSolid && openKnitOk.isBRepValid && !openKnitOk.hasGapWarning);

    SubDCage centerGapPatch = centerPatch;
    for (auto& v : centerGapPatch.vertices()) v.z() += 0.50;
    const BRepConversionResult centerGapRep = bridge.convert(centerGapPatch, open1to1);
    const DeleteAndKnitResult openKnitGap =
        OcctCadBoundaryMatcher::deleteAndKnit(hostOpenShell.shape, {centerFace}, centerGapRep.shape, openKnitOpts);
    assert(!openKnitGap.ok && openKnitGap.hasGapWarning && openKnitGap.diagnosticCode == "WARN_CAD_MATCH_GAP");
    assert(openKnitGap.maxGapMm >= 0.45 && !openKnitGap.gapLocations3D.empty());

    // Regression: thickened SubDFlange MUST keep kSkinInner as SubDInnerSkin and kSkinRim as SubDRim!
    SubDCage flangeCage = SubDCage::makePlaneGrid(80.0, 80.0, 2, 2);
    for (size_t fi = 0; fi < flangeCage.faceCount(); ++fi) {
        flangeCage.setFaceBoundaryGroup(static_cast<int>(fi),
            SubDCage::packFaceGroup(SubDCage::kSkinOuter, SubDCage::kRegionFlange));
    }
    PartDocument flangeDoc;
    auto flangeFeat = std::make_unique<SubDSurfaceFeature>(flangeDoc.nextObjectId());
    flangeFeat->setCage(flangeCage);
    flangeFeat->setThickenEnabled(true);
    ThickenOptions fTh;
    fTh.thicknessMm = 2.5;
    flangeFeat->setThickenOptions(fTh);
    SubDSurfaceFeature* flangePtr = flangeFeat.get();
    flangeDoc.addFeature(std::move(flangeFeat));
    flangeDoc.recompute();
    assert(flangePtr->isValid() && flangePtr->hasShape() && flangePtr->shapeHistory() != nullptr);
    int nFlangeOuter = 0, nFlangeInner = 0, nFlangeRim = 0;
    TopTools_IndexedMapOfShape flMap;
    TopExp::MapShapes(flangePtr->shape(), TopAbs_FACE, flMap);
    for (int i = 1; i <= flMap.Extent(); ++i) {
        SemanticFaceKey k;
        assert(flangePtr->shapeHistory()->findFaceKey(TopoDS::Face(flMap(i)), k));
        if (k.role == TopoRole::SubDFlange) ++nFlangeOuter;
        else if (k.role == TopoRole::SubDInnerSkin) ++nFlangeInner;
        else if (k.role == TopoRole::SubDRim) ++nFlangeRim;
    }
    std::cout << "  Thickened SubDFlange role split: FlangeOuter=" << nFlangeOuter
              << " InnerSkin=" << nFlangeInner << " Rim=" << nFlangeRim << "\n";
    assert(nFlangeOuter >= 1 && nFlangeInner >= 1 && nFlangeRim >= 1);
    std::cout << "  PASS\n";
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testGbSf05FlattenProvenanceAndHoleRebuild();
    testCadBoundaryMatchG0G1AndDeleteKnit();
    std::cout << "ALL SubDFlattenPinMatchTest CHECKS PASSED!\n";
    return 0;
}
