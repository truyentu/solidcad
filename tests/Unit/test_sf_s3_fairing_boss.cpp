// tests/Unit/test_sf_s3_fairing_boss.cpp
// Layer 2 Headless TDD Suite for SF-S3 GB-SF-07 & GB-SF-NEG-02:
// Up-to-Body Fairing Boss (t=2.5, R=120, embed=+0.40 mm, draft=1.5 deg, OuterSkinUntouched <= 1e-6 mm),
// Fairing +6 mm bulge parametric rebuild, .tcproj v3 round-trip,
// and GB-SF-NEG-02 hard-block (t=0.5 embed=0.40 & local 0.30 dimple -> ERR_BOSS_BREACHED_OUTER_SKIN,
// 0 mutation, plus positive control t=0.5 embed=0.15 PASS).
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Cone.hxx>

#include <QCoreApplication>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;
using namespace TubeCAD::Model;
using namespace TubeCAD::Workspace;

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

// Builds a smooth cylindrical-arc fairing patch of radius R = 120 mm, span 120 x 120 mm, centered at (0,0,R+zOffset).
SubDCage makeCylindricalFairingPatch(double radiusMm, double spanMm, int nx, int ny, double zOffsetMm = 0.0)
{
    SubDCage cage;
    for (int j = 0; j <= ny; ++j) {
        const double y = -0.5 * spanMm + spanMm * (static_cast<double>(j) / static_cast<double>(ny));
        for (int i = 0; i <= nx; ++i) {
            const double u = -0.5 * spanMm + spanMm * (static_cast<double>(i) / static_cast<double>(nx));
            const double theta = u / radiusMm;
            const double x = radiusMm * std::sin(theta);
            const double z = radiusMm * std::cos(theta) + zOffsetMm;
            cage.addVertex({x, y, z});
        }
    }
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int v00 = j * (nx + 1) + i;
            const int v10 = v00 + 1;
            const int v11 = v00 + (nx + 1) + 1;
            const int v01 = v00 + (nx + 1);
            cage.addFace({v00, v10, v11, v01});
        }
    }
    return cage;
}

struct OuterFaceSnapshot {
    double area = 0.0;
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    std::vector<Eigen::Vector3d> samples;
};

std::vector<OuterFaceSnapshot> snapshotOuterSkinFaces(const IFeature& feat)
{
    std::vector<OuterFaceSnapshot> snaps;
    if (!feat.hasShape() || !feat.shapeHistory()) return snaps;
    TopTools_IndexedMapOfShape fMap;
    TopExp::MapShapes(feat.shape(), TopAbs_FACE, fMap);
    for (int i = 1; i <= fMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(fMap(i));
        SemanticFaceKey key;
        if (!feat.shapeHistory()->findFaceKey(f, key)) continue;
        if (key.role != TopoRole::SubDOuterSkin && key.role != TopoRole::SubDFlatPad &&
            key.role != TopoRole::SubDFlange) continue;

        GProp_GProps props;
        BRepGProp::SurfaceProperties(f, props);
        const gp_Pnt c = props.CentreOfMass();
        OuterFaceSnapshot s;
        s.area = props.Mass();
        s.centroid = {c.X(), c.Y(), c.Z()};

        Standard_Real u0 = 0, u1 = 0, v0 = 0, v1 = 0;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        BRepAdaptor_Surface surf(f, Standard_False);
        for (int iu = 1; iu <= 3; ++iu) {
            const double u = u0 + (u1 - u0) * (0.25 * static_cast<double>(iu));
            for (int iv = 1; iv <= 3; ++iv) {
                const double v = v0 + (v1 - v0) * (0.25 * static_cast<double>(iv));
                const gp_Pnt p = surf.Value(u, v);
                s.samples.emplace_back(p.X(), p.Y(), p.Z());
            }
        }
        snaps.push_back(std::move(s));
    }
    return snaps;
}

// Independently verifies 100% of pre-Fuse outer skin faces survive post-Fuse with <= 1e-6 mm deviation.
double measureOuterSkinDeviationMm(const std::vector<OuterFaceSnapshot>& beforeSnaps,
                                   const IFeature& fusedFeat,
                                   double& outMaxAreaDiffMm2)
{
    outMaxAreaDiffMm2 = 0.0;
    double maxSampleDev = 0.0;
    assert(!beforeSnaps.empty());
    assert(fusedFeat.hasShape() && fusedFeat.shapeHistory() != nullptr);

    std::vector<TopoDS_Face> afterOuterFaces;
    std::vector<Eigen::Vector3d> afterCentroids;
    std::vector<double> afterAreas;
    TopTools_IndexedMapOfShape fMap;
    TopExp::MapShapes(fusedFeat.shape(), TopAbs_FACE, fMap);
    for (int i = 1; i <= fMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(fMap(i));
        SemanticFaceKey key;
        if (fusedFeat.shapeHistory()->findFaceKey(f, key) &&
            (key.role == TopoRole::SubDOuterSkin || key.role == TopoRole::SubDFlatPad ||
             key.role == TopoRole::SubDFlange)) {
            GProp_GProps props;
            BRepGProp::SurfaceProperties(f, props);
            const gp_Pnt c = props.CentreOfMass();
            afterOuterFaces.push_back(f);
            afterCentroids.emplace_back(c.X(), c.Y(), c.Z());
            afterAreas.push_back(props.Mass());
        }
    }
    assert(afterOuterFaces.size() == beforeSnaps.size());

    for (const auto& b : beforeSnaps) {
        size_t bestIdx = 0;
        double bestDist = 1e18;
        for (size_t j = 0; j < afterCentroids.size(); ++j) {
            const double d = (afterCentroids[j] - b.centroid).norm();
            if (d < bestDist) {
                bestDist = d;
                bestIdx = j;
            }
        }
        outMaxAreaDiffMm2 = std::max(outMaxAreaDiffMm2, std::abs(afterAreas[bestIdx] - b.area));
        TopLoc_Location loc;
        Handle(Geom_Surface) surf = BRep_Tool::Surface(afterOuterFaces[bestIdx], loc);
        if (!loc.IsIdentity()) surf = Handle(Geom_Surface)::DownCast(surf->Transformed(loc.Transformation()));
        for (const auto& pt : b.samples) {
            GeomAPI_ProjectPointOnSurf proj(gp_Pnt(pt.x(), pt.y(), pt.z()), surf);
            assert(proj.NbPoints() > 0);
            maxSampleDev = std::max(maxSampleDev, proj.LowerDistance());
        }
    }
    return maxSampleDev;
}

bool hasConicalDraftFaceDeg(const TopoDS_Shape& shape, double expectedDeg, double tolDeg)
{
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        BRepAdaptor_Surface surf(TopoDS::Face(exp.Current()));
        if (surf.GetType() == GeomAbs_Cone) {
            const double halfAngleDeg = std::abs(surf.Cone().SemiAngle()) * kRadToDeg;
            if (std::abs(halfAngleDeg - expectedDeg) <= tolDeg) {
                return true;
            }
        }
    }
    return false;
}

void testGbSf07FairingBossAndBulgeRebuild()
{
    std::cout << "[SF-S3-3] GB-SF-07 Fairing Boss (t=2.5, R=120, embed=+0.40, draft=1.5 deg, +6 mm bulge, .tcproj v3)..." << std::endl;

    CadWorkspaceDocument ws;
    PartDocument& doc = ws.partDocument();

    SubDCage fairingCage = makeCylindricalFairingPatch(120.0, 120.0, 6, 6, 0.0);
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.rimProfile = RimProfile::SoftBevel;

    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("FairingR120"));
    subd->setCage(fairingCage);
    subd->setThickenEnabled(true);
    subd->setThickenOptions(tOpts);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));
    doc.recompute();

    assert(subdPtr->isValid() && subdPtr->hasShape() && subdPtr->isSolid());
    const auto outerBefore = snapshotOuterSkinFaces(*subdPtr);
    const double fairingVolBefore = SurfaceBRepOps::computeVolumeMm3(subdPtr->shape());
    assert(!outerBefore.empty() && fairingVolBefore > 1000.0);

    // Boss sketch at z = 95.0 mm (22.5 mm below inner skin at z = 117.5 mm), Ø12 mm circle extruding +Z
    const TubeCAD::Geometry::Plane bossPlane(
        TubeCAD::Geometry::Point3(0.0, 0.0, 95.0),
        TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
        TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
    Sketch* bossSk = doc.addSketch(bossPlane);
    bossSk->setName(QStringLiteral("BossSketch"));
    bossSk->addCircle(0.0, 0.0, 6.0);

    auto boss = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    boss->setName(QStringLiteral("MountingBoss"));
    boss->setSketch(bossSk);
    boss->setDirectionMode(ExtrudeDirection::UpToBody);
    boss->setMergeResult(true);
    boss->setMergeTargetFeature(subdPtr);
    boss->setDraftAngle(1.5);
    boss->setDraftOutward(false);
    boss->setUpToBodyEmbed(0.40);
    boss->setEnforceOuterSkinUntouched(true);
    ExtrudeFeature* bossPtr = boss.get();
    doc.addFeature(std::move(boss));
    doc.recompute();

    assert(bossPtr->isValid() && bossPtr->hasShape());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(bossPtr->shape()).IsValid() == Standard_True);
    assert(hasConicalDraftFaceDeg(bossPtr->shape(), 1.5, 0.15));

    double maxAreaDiff = 0.0;
    const double maxOuterDev = measureOuterSkinDeviationMm(outerBefore, *bossPtr, maxAreaDiff);
    const double fusedVolBefore = SurfaceBRepOps::computeVolumeMm3(bossPtr->shape());
    assert(fusedVolBefore > fairingVolBefore + 1500.0);
    std::cout << "  Initial Boss fused: activeBodies=" << doc.bodyRegistry().activeCount()
              << " outerDev=" << maxOuterDev << " mm"
              << " outerAreaDiff=" << maxAreaDiff << " mm^2"
              << " volAdded=" << (fusedVolBefore - fairingVolBefore) << " mm^3" << std::endl;
    assert(maxOuterDev <= 1e-6);
    assert(maxAreaDiff <= 1e-6);

    // Parametric Fairing bulge +6.0 mm upward -> boss MUST automatically lengthen and stay seamlessly fused!
    SubDCage bulgedCage = makeCylindricalFairingPatch(120.0, 120.0, 6, 6, 6.0);
    subdPtr->setCage(bulgedCage);
    doc.markDirty(subdPtr->id());
    doc.recompute();

    assert(subdPtr->isValid() && bossPtr->isValid() && bossPtr->hasShape());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(bossPtr->shape()).IsValid() == Standard_True);
    const auto outerBulged = snapshotOuterSkinFaces(*subdPtr);
    double maxAreaDiffBulged = 0.0;
    const double maxOuterDevBulged = measureOuterSkinDeviationMm(outerBulged, *bossPtr, maxAreaDiffBulged);
    const double fusedVolBulged = SurfaceBRepOps::computeVolumeMm3(bossPtr->shape());
    const double addedBossVolDelta = fusedVolBulged - fusedVolBefore;
    std::cout << "  After +6 mm Fairing bulge: volDelta=" << addedBossVolDelta
              << " mm^3 outerDev=" << maxOuterDevBulged << " mm" << std::endl;
    assert(addedBossVolDelta > 400.0); // Ø12 x 6 mm cylinder adds ~600 mm^3
    assert(maxOuterDevBulged <= 1e-6);
    assert(maxAreaDiffBulged <= 1e-6);

    // .tcproj v3 round-trip via CadWorkspaceDocument
    const QJsonObject jsonV3 = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    CadWorkspaceDocument reloadedWs;
    QString err;
    assert(reloadedWs.deserializeFromJson(jsonV3, QString(), &err));
    const auto* reloadedBoss = dynamic_cast<const ExtrudeFeature*>(reloadedWs.partDocument().feature(bossPtr->id()));
    assert(reloadedBoss != nullptr && reloadedBoss->isValid() && reloadedBoss->hasShape());
    assert(std::abs(reloadedBoss->upToBodyEmbed() - 0.40) <= 1e-9);
    assert(reloadedBoss->enforceOuterSkinUntouched() == true);
    assert(std::abs(reloadedBoss->draftAngle() - 1.5) <= 1e-9);
    assert(reloadedWs.partDocument().bodyRegistry().activeCount() == 1);
    const double reloadedVol = SurfaceBRepOps::computeVolumeMm3(reloadedBoss->shape());
    assert(std::abs(reloadedVol - fusedVolBulged) / fusedVolBulged < 1e-4);
    std::cout << "  PASS" << std::endl;
}

void testGbSfNeg02HardBlockAndPositiveControl()
{
    std::cout << "[SF-S3-4] GB-SF-NEG-02 Thin t=0.5/embed=0.40 & Local 0.30 Dimple Hard-Block + Positive Control t=0.5/embed=0.15..." << std::endl;

    // Case 1: Uniform thin fairing t = 0.50 mm, embed = 0.40 mm (> 0.40 * 0.50 = 0.20 mm) -> HARD BLOCK
    PartDocument doc;
    SubDCage thinCage = makeCylindricalFairingPatch(120.0, 120.0, 6, 6, 0.0);
    ThickenOptions thinOpts;
    thinOpts.thicknessMm = 0.50;
    thinOpts.inward = true;
    thinOpts.rimProfile = RimProfile::SoftBevel;

    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("ThinFairing0p5"));
    subd->setCage(thinCage);
    subd->setThickenEnabled(true);
    subd->setThickenOptions(thinOpts);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));
    doc.recompute();
    assert(subdPtr->isValid() && subdPtr->hasShape());
    const double untouchedFairingVol = SurfaceBRepOps::computeVolumeMm3(subdPtr->shape());

    const TubeCAD::Geometry::Plane bossPlane(
        TubeCAD::Geometry::Point3(0.0, 0.0, 95.0),
        TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
        TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
    Sketch* bossSk = doc.addSketch(bossPlane);
    bossSk->addCircle(0.0, 0.0, 6.0);

    auto boss = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    boss->setName(QStringLiteral("BreachingBoss"));
    boss->setSketch(bossSk);
    boss->setDirectionMode(ExtrudeDirection::UpToBody);
    boss->setMergeResult(true);
    boss->setMergeTargetFeature(subdPtr);
    boss->setUpToBodyEmbed(0.40);
    boss->setEnforceOuterSkinUntouched(true);
    ExtrudeFeature* bossPtr = boss.get();
    doc.addFeature(std::move(boss));
    doc.recompute();

    std::cout << "  Case 1 (t=0.5, embed=0.40): valid=" << bossPtr->isValid()
              << " code=" << bossPtr->diagnosticCode().toStdString()
              << " activeBodies=" << doc.bodyRegistry().activeCount() << std::endl;
    assert(!bossPtr->isValid());
    assert(!bossPtr->hasShape());
    assert(bossPtr->diagnosticCode() == QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN"));
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(doc.bodyRegistry().activeBodies().front().sourceFeatureId == subdPtr->id());
    assert(std::abs(SurfaceBRepOps::computeVolumeMm3(doc.bodyRegistry().activeBodies().front().shape) - untouchedFairingVol) <= 1e-6);

    // Case 3 (Positive Control): Reduce embed to 0.15 mm (<= 0.40 * 0.50 = 0.20 mm) -> MUST PASS cleanly!
    bossPtr->setUpToBodyEmbed(0.15);
    doc.markDirty(bossPtr->id());
    doc.recompute();
    std::cout << "  Case 3 (Positive Control t=0.5, embed=0.15): valid=" << bossPtr->isValid()
              << " activeBodies=" << doc.bodyRegistry().activeCount() << std::endl;
    assert(bossPtr->isValid() && bossPtr->hasShape());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(bossPtr->shape()).IsValid() == Standard_True);
    const auto thinOuterBefore = snapshotOuterSkinFaces(*subdPtr);
    double thinAreaDiff = 0.0;
    const double thinOuterDev = measureOuterSkinDeviationMm(thinOuterBefore, *bossPtr, thinAreaDiff);
    assert(thinOuterDev <= 1e-6 && thinAreaDiff <= 1e-6);

    // Case 2: Local 0.30 mm thin dimple directly above boss on a nominal 2.5 mm fairing -> MUST HARD BLOCK!
    PartDocument dimpleDoc;
    SubDCage baseOpen = makeCylindricalFairingPatch(120.0, 120.0, 6, 6, 0.0);
    ThickenOptions nomOpts;
    nomOpts.thicknessMm = 2.5;
    nomOpts.inward = true;
    nomOpts.rimProfile = RimProfile::SoftBevel;
    const ThickenResult thBase = SubDCageThickener::thicken(baseOpen, nomOpts);
    assert(thBase.ok);
    SubDCage dimpledClosed = thBase.closedCage;
    // Push inner-skin vertices near (0,0) upward by +2.20 mm so local thickness above boss is ~0.30 mm!
    const size_t nOpenV = baseOpen.vertexCount();
    int pushedInnerVerts = 0;
    for (size_t vi = nOpenV; vi < dimpledClosed.vertexCount(); ++vi) {
        auto& p = dimpledClosed.vertices()[vi];
        if (std::hypot(p.x(), p.y()) <= 25.0) {
            p.z() += 2.20;
            pushedInnerVerts++;
        }
    }
    assert(pushedInnerVerts >= 1);

    auto dimpleSubd = std::make_unique<SubDSurfaceFeature>(dimpleDoc.nextObjectId());
    dimpleSubd->setName(QStringLiteral("LocalDimpleFairing"));
    dimpleSubd->setCage(dimpledClosed);
    dimpleSubd->setThickenEnabled(false); // already closed thickened cage with local 0.30 mm dimple
    SubDSurfaceFeature* dimpleSubdPtr = dimpleSubd.get();
    dimpleDoc.addFeature(std::move(dimpleSubd));
    dimpleDoc.recompute();
    assert(dimpleSubdPtr->isValid() && dimpleSubdPtr->hasShape() && dimpleSubdPtr->isSolid());

    Sketch* dSk = dimpleDoc.addSketch(bossPlane);
    dSk->addCircle(0.0, 0.0, 6.0);
    auto dBoss = std::make_unique<ExtrudeFeature>(dimpleDoc.nextObjectId());
    dBoss->setName(QStringLiteral("DimpleBreachingBoss"));
    dBoss->setSketch(dSk);
    dBoss->setDirectionMode(ExtrudeDirection::UpToBody);
    dBoss->setMergeResult(true);
    dBoss->setMergeTargetFeature(dimpleSubdPtr);
    dBoss->setUpToBodyEmbed(0.40);
    dBoss->setEnforceOuterSkinUntouched(true);
    ExtrudeFeature* dBossPtr = dBoss.get();
    dimpleDoc.addFeature(std::move(dBoss));
    dimpleDoc.recompute();

    std::cout << "  Case 2 (Local 0.30 mm dimple, embed=0.40): valid=" << dBossPtr->isValid()
              << " code=" << dBossPtr->diagnosticCode().toStdString()
              << " activeBodies=" << dimpleDoc.bodyRegistry().activeCount() << std::endl;
    assert(!dBossPtr->isValid());
    assert(!dBossPtr->hasShape());
    assert(dBossPtr->diagnosticCode() == QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN"));
    assert(dimpleDoc.bodyRegistry().activeCount() == 1);
    assert(dimpleDoc.bodyRegistry().activeBodies().front().sourceFeatureId == dimpleSubdPtr->id());
    std::cout << "  PASS" << std::endl;
}

void testFairingBossAdversarialRegressions()
{
    std::cout << "[SF-S3-4b] Adversarial Fairing Boss Regressions (300mm tall draft, hollow annular boss, perimeter dimple, SubDFlange)..." << std::endl;

    // 1. Tall 300 mm fairing + Ø12 mm 1.5 deg inward draft boss (local inner wall 22.5 mm above sketch).
    //    Old global-AABB prismLen (330 mm > R/tan(1.5)=229.1 mm) caused false ERR_DRAFT_APEX_COLLAPSE!
    {
        PartDocument tallDoc;
        SubDCage tallCage = SubDCage::makePlaneGrid(120.0, 200.0, 4, 8);
        for (auto& v : tallCage.vertices()) {
            // Flat landing zone at y <= 20 (z = 120 mm), curving sharply up to z = 420 mm at y = +100 mm
            if (v.y() > 20.0) {
                const double t = (v.y() - 20.0) / 80.0;
                v.z() = 120.0 + 300.0 * t * t;
            } else {
                v.z() = 120.0;
            }
        }
        // Also tag landing zone as SubDFlange to test flange outer-skin protection simultaneously
        for (size_t fi = 0; fi < tallCage.faceCount(); ++fi) {
            double yc = 0.0;
            for (int vi : tallCage.faces()[fi]) yc += tallCage.vertices()[static_cast<size_t>(vi)].y();
            if (yc / 4.0 <= 20.0) {
                tallCage.setFaceBoundaryGroup(static_cast<int>(fi),
                    SubDCage::packFaceGroup(SubDCage::kSkinOuter, SubDCage::kRegionFlange));
            }
        }
        auto tallSubd = std::make_unique<SubDSurfaceFeature>(tallDoc.nextObjectId());
        tallSubd->setCage(tallCage);
        tallSubd->setThickenEnabled(true);
        ThickenOptions th;
        th.thicknessMm = 2.5;
        th.inward = true;
        tallSubd->setThickenOptions(th);
        SubDSurfaceFeature* tallSubdPtr = tallSubd.get();
        tallDoc.addFeature(std::move(tallSubd));
        tallDoc.recompute();
        assert(tallSubdPtr->isValid() && tallSubdPtr->hasShape());
        const auto tallOuterBefore = snapshotOuterSkinFaces(*tallSubdPtr);

        const TubeCAD::Geometry::Plane tallPlane(
            TubeCAD::Geometry::Point3(0.0, -40.0, 95.0),
            TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
            TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
        Sketch* tSk = tallDoc.addSketch(tallPlane);
        tSk->addCircle(0.0, 0.0, 6.0);
        auto tBoss = std::make_unique<ExtrudeFeature>(tallDoc.nextObjectId());
        tBoss->setSketch(tSk);
        tBoss->setDirectionMode(ExtrudeDirection::UpToBody);
        tBoss->setMergeResult(true);
        tBoss->setMergeTargetFeature(tallSubdPtr);
        tBoss->setDraftAngle(1.5);
        tBoss->setDraftOutward(false);
        tBoss->setUpToBodyEmbed(0.40);
        tBoss->setEnforceOuterSkinUntouched(true);
        ExtrudeFeature* tBossPtr = tBoss.get();
        tallDoc.addFeature(std::move(tBoss));
        tallDoc.recompute();

        std::cout << "  Tall 300mm fairing + 1.5 deg draft + SubDFlange: valid=" << tBossPtr->isValid()
                  << " err=" << tBossPtr->errorMessage().toStdString() << std::endl;
        assert(tBossPtr->isValid() && tBossPtr->hasShape());
        assert(tallDoc.bodyRegistry().activeCount() == 1);
        assert(hasConicalDraftFaceDeg(tBossPtr->shape(), 1.5, 0.15));
        double areaDiff = 0.0;
        const double dev = measureOuterSkinDeviationMm(tallOuterBefore, *tBossPtr, areaDiff);
        assert(dev <= 1e-6 && areaDiff <= 1e-6);
    }

    // 2. Hollow annular boss (R_out=12, R_in=7) over a fairing with a 0.30 mm dimple ONLY at center r <= 3 mm (inside empty bore)
    //    MUST PASS because in-face FClass2d ray sampling does not cast rays through the empty hole!
    {
        PartDocument annDoc;
        SubDCage flatOpen = SubDCage::makePlaneGrid(120.0, 120.0, 12, 12);
        for (auto& v : flatOpen.vertices()) v.z() = 120.0;
        ThickenOptions nom;
        nom.thicknessMm = 2.5;
        nom.inward = true;
        const ThickenResult thRes = SubDCageThickener::thicken(flatOpen, nom);
        assert(thRes.ok);
        SubDCage centerDimpleCage = thRes.closedCage;
        const size_t nOpenV = flatOpen.vertexCount();
        // Push ONLY the exact center inner vertex (0,0) upward by +2.15 mm (dimple localized inside empty r<7 bore)
        for (size_t vi = nOpenV; vi < centerDimpleCage.vertexCount(); ++vi) {
            auto& p = centerDimpleCage.vertices()[vi];
            if (std::hypot(p.x(), p.y()) < 1.0) p.z() += 2.15;
        }
        auto annSubd = std::make_unique<SubDSurfaceFeature>(annDoc.nextObjectId());
        annSubd->setCage(centerDimpleCage);
        annSubd->setThickenEnabled(false);
        SubDSurfaceFeature* annSubdPtr = annSubd.get();
        annDoc.addFeature(std::move(annSubd));
        annDoc.recompute();
        assert(annSubdPtr->isValid() && annSubdPtr->hasShape());

        const TubeCAD::Geometry::Plane annPlane(
            TubeCAD::Geometry::Point3(0.0, 0.0, 95.0),
            TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
            TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
        Sketch* aSk = annDoc.addSketch(annPlane);
        aSk->addCircle(0.0, 0.0, 14.0);
        aSk->addCircle(0.0, 0.0, 9.5);
        auto aBoss = std::make_unique<ExtrudeFeature>(annDoc.nextObjectId());
        aBoss->setSketch(aSk);
        aBoss->setDirectionMode(ExtrudeDirection::UpToBody);
        aBoss->setMergeResult(true);
        aBoss->setMergeTargetFeature(annSubdPtr);
        aBoss->setUpToBodyEmbed(0.40);
        aBoss->setEnforceOuterSkinUntouched(true);
        ExtrudeFeature* aBossPtr = aBoss.get();
        annDoc.addFeature(std::move(aBoss));
        annDoc.recompute();
        std::cout << "  Hollow annular boss (dimple inside empty bore): valid=" << aBossPtr->isValid()
                  << " err=" << aBossPtr->errorMessage().toStdString() << std::endl;
        assert(aBossPtr->isValid() && aBossPtr->hasShape());
        assert(annDoc.bodyRegistry().activeCount() == 1);
    }

    // 3. Perimeter-only 0.30 mm thin dimple at x = +10 mm on a solid R=10 mm boss (full 2.5 mm thickness at center)
    //    MUST HARD-BLOCK with ERR_BOSS_BREACHED_OUTER_SKIN via perimeter ray sampling!
    {
        PartDocument perimDoc;
        SubDCage flatOpen = SubDCage::makePlaneGrid(120.0, 120.0, 24, 24);
        for (auto& v : flatOpen.vertices()) v.z() = 120.0;
        ThickenOptions nom;
        nom.thicknessMm = 2.5;
        nom.inward = true;
        const ThickenResult thRes = SubDCageThickener::thicken(flatOpen, nom);
        assert(thRes.ok);
        SubDCage perimDimpleCage = thRes.closedCage;
        const size_t nOpenV = flatOpen.vertexCount();
        // Push (10,0) + its 1-ring on the 5 mm pitch grid so the Catmull-Clark limit surface truly rises +2.20 mm
        // (local thickness = 0.30 mm at x=+10 perimeter, while center (0,0) stays untouched at 2.50 mm!)
        for (size_t vi = nOpenV; vi < perimDimpleCage.vertexCount(); ++vi) {
            auto& p = perimDimpleCage.vertices()[vi];
            if (std::hypot(p.x() - 10.5, p.y()) <= 7.5) p.z() += 2.20;
        }
        auto pSubd = std::make_unique<SubDSurfaceFeature>(perimDoc.nextObjectId());
        pSubd->setCage(perimDimpleCage);
        pSubd->setThickenEnabled(false);
        SubDSurfaceFeature* pSubdPtr = pSubd.get();
        perimDoc.addFeature(std::move(pSubd));
        perimDoc.recompute();
        assert(pSubdPtr->isValid() && pSubdPtr->hasShape());

        const TubeCAD::Geometry::Plane pPlane(
            TubeCAD::Geometry::Point3(0.0, 0.0, 95.0),
            TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
            TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
        Sketch* pSk = perimDoc.addSketch(pPlane);
        pSk->addCircle(0.0, 0.0, 10.0);
        auto pBoss = std::make_unique<ExtrudeFeature>(perimDoc.nextObjectId());
        pBoss->setSketch(pSk);
        pBoss->setDirectionMode(ExtrudeDirection::UpToBody);
        pBoss->setMergeResult(true);
        pBoss->setMergeTargetFeature(pSubdPtr);
        pBoss->setUpToBodyEmbed(0.40);
        pBoss->setEnforceOuterSkinUntouched(true);
        ExtrudeFeature* pBossPtr = pBoss.get();
        perimDoc.addFeature(std::move(pBoss));
        perimDoc.recompute();
        std::cout << "  Perimeter-only thin dimple (x=+10 on R=10 boss): valid=" << pBossPtr->isValid()
                  << " code=" << pBossPtr->diagnosticCode().toStdString() << std::endl;
        assert(!pBossPtr->isValid() && !pBossPtr->hasShape());
        assert(pBossPtr->diagnosticCode() == QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN"));
        assert(perimDoc.bodyRegistry().activeCount() == 1);
    }

    std::cout << "  PASS" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testGbSf07FairingBossAndBulgeRebuild();
    testGbSfNeg02HardBlockAndPositiveControl();
    testFairingBossAdversarialRegressions();
    std::cout << "ALL FairingBossOuterSkinTest CHECKS PASSED!" << std::endl;
    return 0;
}
