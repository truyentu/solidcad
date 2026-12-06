// tests/Unit/test_w1_gate_g2_bracket.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <GeomLProp_SLProps.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <QCoreApplication>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD;

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

int countSolids(const TopoDS_Shape& shape)
{
    int count = 0;
    for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) ++count;
    return count;
}

Model::StlExtrudeTarget buildTiltedScan22Deg(double& outSlope)
{
    outSlope = std::tan(22.0 * kPi / 180.0);
    auto evalZ = [outSlope](double x) { return 48.0 + outSlope * x; };
    std::vector<float> verts, normals;
    constexpr int nx = 44, ny = 36;
    const double xMin = -75.0, xMax = 75.0, yMin = -55.0, yMax = 55.0;
    const double dx = (xMax - xMin) / nx, dy = (yMax - yMin) / ny;
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
        for (const auto& p : {a, b, c}) {
            verts.push_back(static_cast<float>(p.x())); verts.push_back(static_cast<float>(p.y())); verts.push_back(static_cast<float>(p.z()));
        }
        normals.push_back(static_cast<float>(n.x())); normals.push_back(static_cast<float>(n.y())); normals.push_back(static_cast<float>(n.z()));
    };
    for (int ix = 0; ix < nx; ++ix) {
        const double x0 = xMin + ix * dx, x1 = x0 + dx;
        for (int iy = 0; iy < ny; ++iy) {
            const double y0 = yMin + iy * dy, y1 = y0 + dy;
            const Eigen::Vector3d p00(x0, y0, evalZ(x0)), p10(x1, y0, evalZ(x1));
            const Eigen::Vector3d p11(x1, y1, evalZ(x1)), p01(x0, y1, evalZ(x0));
            pushTri(p00, p10, p11); pushTri(p00, p11, p01);
        }
    }
    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    assert(rawMesh && !rawMesh->empty());
    auto bvh = Scan::ScanBvh::build(rawMesh);
    assert(bvh && !bvh->empty());
    Model::StlExtrudeTarget target; target.rawMesh = rawMesh; target.bvh = bvh;
    return target;
}

void verifyEndCapClearance(const TopoDS_Shape& shape, double slope, double expectedGapMm, double tolMm, const char* label)
{
    assert(!shape.IsNull() && BRepCheck_Analyzer(shape).IsValid() == Standard_True);
    int samples = 0; double maxAbsErr = 0.0;
    for (TopExp_Explorer fExp(shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face face = TopoDS::Face(fExp.Current());
        GProp_GProps fProps; BRepGProp::SurfaceProperties(face, fProps);
        if (fProps.CentreOfMass().Z() < 15.0) continue;
        BRepAdaptor_Surface surf(face);
        double u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0; BRepTools::UVBounds(face, u1, u2, v1, v2);
        GeomLProp_SLProps sl(surf.Surface().Surface(), 0.5 * (u1 + u2), 0.5 * (v1 + v2), 1, 1e-6);
        if (!sl.IsNormalDefined() || std::abs(sl.Normal().Z()) < 0.70) continue;
        BRepTopAdaptor_FClass2d fclass(face, 1e-4);
        for (int iu = 0; iu < 7; ++iu) {
            const double u = u1 + (u2 - u1) * (static_cast<double>(iu) + 0.5) / 7.0;
            for (int iv = 0; iv < 7; ++iv) {
                const double v = v1 + (v2 - v1) * (static_cast<double>(iv) + 0.5) / 7.0;
                const TopAbs_State st = fclass.Perform(gp_Pnt2d(u, v));
                if (st != TopAbs_IN && st != TopAbs_ON) continue;
                const gp_Pnt p = surf.Value(u, v);
                maxAbsErr = std::max(maxAbsErr, std::abs((48.0 + slope * p.X() - p.Z()) - expectedGapMm));
                ++samples;
            }
        }
    }
    std::cout << "  [" << label << "] samples=" << samples << " maxErr=" << maxAbsErr << " mm" << std::endl;
    assert(samples >= 15 && maxAbsErr <= tolMm);
}

struct ParsedDxfStats {
    bool hasSection = false, hasEntities = false, hasEof = false, hasAc1009 = false, hasInsUnitsMm = false;
    int lineCount = 0, circleCount = 0, arcCount = 0;
    struct Circ { double cx, cy, r; }; struct Arc { double cx, cy, r, a0, a1; }; struct Seg { double x1, y1, x2, y2; };
    std::vector<Circ> circles; std::vector<Arc> arcs; std::vector<Seg> lines;
};

ParsedDxfStats parseAsciiDxf(const QString& path)
{
    QFile file(path); assert(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList rawLines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    std::vector<std::pair<int, QString>> pairs;
    for (int i = 0; i + 1 < rawLines.size(); i += 2) {
        const QString codeStr = rawLines[i].trimmed();
        bool ok = false; const int code = codeStr.toInt(&ok);
        if (!codeStr.isEmpty() && ok) pairs.emplace_back(code, rawLines[i + 1].trimmed());
    }
    ParsedDxfStats st; bool inEntities = false;
    for (size_t i = 0; i < pairs.size(); ++i) {
        const int code = pairs[i].first; const QString& val = pairs[i].second;
        if (code == 0 && val == QLatin1String("SECTION")) st.hasSection = true;
        if (code == 1 && val == QLatin1String("AC1009")) st.hasAc1009 = true;
        if (code == 9 && val == QLatin1String("$INSUNITS") && i + 1 < pairs.size() &&
            pairs[i + 1].first == 70 && pairs[i + 1].second == QLatin1String("4")) st.hasInsUnitsMm = true;
        if (code == 2 && val == QLatin1String("ENTITIES")) { st.hasEntities = true; inEntities = true; }
        if (code == 0 && val == QLatin1String("ENDSEC") && inEntities) inEntities = false;
        if (code == 0 && val == QLatin1String("EOF")) st.hasEof = true;
        if (!inEntities || code != 0) continue;
        if (val == QLatin1String("LINE")) {
            ParsedDxfStats::Seg seg{0, 0, 0, 0};
            for (size_t j = i + 1; j < pairs.size() && pairs[j].first != 0; ++j) {
                if (pairs[j].first == 10) seg.x1 = pairs[j].second.toDouble();
                else if (pairs[j].first == 20) seg.y1 = pairs[j].second.toDouble();
                else if (pairs[j].first == 11) seg.x2 = pairs[j].second.toDouble();
                else if (pairs[j].first == 21) seg.y2 = pairs[j].second.toDouble();
            }
            st.lines.push_back(seg); ++st.lineCount;
        } else if (val == QLatin1String("CIRCLE")) {
            ParsedDxfStats::Circ c{0, 0, 0};
            for (size_t j = i + 1; j < pairs.size() && pairs[j].first != 0; ++j) {
                if (pairs[j].first == 10) c.cx = pairs[j].second.toDouble();
                else if (pairs[j].first == 20) c.cy = pairs[j].second.toDouble();
                else if (pairs[j].first == 40) c.r = pairs[j].second.toDouble();
            }
            st.circles.push_back(c); ++st.circleCount;
        } else if (val == QLatin1String("ARC")) {
            ParsedDxfStats::Arc a{0, 0, 0, 0, 0};
            for (size_t j = i + 1; j < pairs.size() && pairs[j].first != 0; ++j) {
                if (pairs[j].first == 10) a.cx = pairs[j].second.toDouble();
                else if (pairs[j].first == 20) a.cy = pairs[j].second.toDouble();
                else if (pairs[j].first == 40) a.r = pairs[j].second.toDouble();
                else if (pairs[j].first == 50) a.a0 = pairs[j].second.toDouble();
                else if (pairs[j].first == 51) a.a1 = pairs[j].second.toDouble();
            }
            st.arcs.push_back(a); ++st.arcCount;
        }
    }
    return st;
}

void testWorkflowW1BracketGateG2()
{
    std::cout << "[Gate G2 / W1] End-to-end Scan -> Datum -> Sketch -> UpToStl -> Hole -> Split -> .tcproj -> STEP..."
              << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // 1. Synthetic tilted 22 deg scan + BVH + FitPlaneIrls (<= 0.05 deg)
    double slope = 0.0;
    const auto stlTarget = buildTiltedScan22Deg(slope);
    const Eigen::Vector3d expectedNormal = Eigen::Vector3d(-slope, 0.0, 1.0).normalized();

    std::vector<Eigen::Vector3d> samplePts;
    const float* vp = stlTarget.rawMesh->vertices().data();
    const size_t totalVerts = stlTarget.rawMesh->vertices().size() / 3ULL;
    for (size_t i = 0; i < totalVerts; i += 7) {
        samplePts.emplace_back(vp[i * 3], vp[i * 3 + 1], vp[i * 3 + 2]);
    }
    // Inject ~5% weld-spatter outliers (+6 mm off-plane) to prove IRLS robustness
    for (size_t i = 0; i < samplePts.size(); i += 20) {
        samplePts[i] += 6.0 * expectedNormal;
    }
    Scan::PlaneFitOptions fitOpts;
    fitOpts.preferredNormalHint = Eigen::Vector3d(0.0, 0.0, 1.0);
    const auto planeFit = Scan::fitPlaneIrls(samplePts, fitOpts);
    assert(planeFit.valid);
    const double angleErrDeg = std::acos(std::clamp(std::abs(planeFit.normal.dot(expectedNormal)), 0.0, 1.0)) * 180.0 / kPi;
    std::cout << "  [1. FitPlaneIrls] angleErr=" << angleErrDeg << " deg rms=" << planeFit.rmsErrorMm << " mm" << std::endl;
    assert(angleErrDeg <= 0.05);

    // 2. LiveSectionSlicer + Datum Plane + 80x50 Sketch with Mouse Hole relief + UpToStl (1.5 mm)
    const auto section = Scan::sliceMeshWithPlane(
        *stlTarget.rawMesh, *stlTarget.bvh,
        Eigen::Vector3d(0.0, 0.0, 0.0), Eigen::Vector3d(0.0, 1.0, 0.0));
    assert(section.valid);
    assert(!section.polylines.empty());
    assert(section.polylines.front().points3D.size() >= 10);
    for (const auto& pt : section.polylines.front().points3D) {
        assert(std::abs(pt.z() - (48.0 + slope * pt.x())) <= 1e-3);
    }

    Model::PartDocument doc;
    doc.setName(QStringLiteral("W1_GateG2_MountingBracket"));

    const Geometry::Plane datumPlane(Geometry::Point3(0.0, 0.0, 0.0),
                                     Geometry::Vector3(0.0, 0.0, 1.0),
                                     Geometry::Vector3(1.0, 0.0, 0.0));
    const int datumId = doc.addReferencePlane(QStringLiteral("BracketBaseDatum"), datumPlane);
    assert(doc.referencePlane(datumId) != nullptr);

    Model::Sketch* sk = doc.addSketch(datumPlane);
    const auto rectRes = Model::SketchFabOps::addCenterRectangle(*sk, 0.0, 0.0, 80.0, 50.0);
    assert(rectRes.success);
    const auto lines = sk->lines();
    assert(lines.size() == 4);
    const auto mouseRes = Model::SketchFabOps::addCornerReliefMouseHole(*sk, lines[0]->id(), lines[1]->id(), 6.0, 0.0);
    assert(mouseRes.success);
    assert(sk->isClosed());

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDirectionMode(Model::ExtrudeDirection::UpToStl);
    ext->setWeldOffsetGap(1.5);
    ext->setStlTarget(stlTarget);
    auto* extPtr = ext.get();
    const int extId = ext->id();
    doc.addFeature(std::move(ext));

    // 3. Fillet (R=2.0 mm) + HoleWizard (M10 Counterbore) + VirtualWrenchClearance + SplitBody (clampGap=2.0 mm)
    auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
    fil->setBaseFeature(extPtr); fil->setRadius(2.0); fil->setFilletAllEdges(true);
    auto* filPtr = fil.get(); doc.addFeature(std::move(fil));

    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(filPtr); hole->setHoleType(Model::HoleType::Counterbore); hole->setBoltSize(QStringLiteral("M10"));
    hole->setEntryPoint(Eigen::Vector3d(20.0, 0.0, 0.0)); hole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, 1.0));
    hole->setThroughAll(true);
    auto* holePtr = hole.get(); doc.addFeature(std::move(hole));

    const auto wrenchRep = Model::VirtualWrenchClearanceChecker::check(
        holePtr->entryPoint(), -holePtr->holeAxis(), holePtr->socketClearanceRadiusMm(), 50.0, &stlTarget, {});
    assert(wrenchRep.clear && !wrenchRep.stlCollision);

    auto split = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
    split->setTargetBody(holePtr); split->setSplitPlane(Geometry::Plane::YZ()); split->setClampGapMm(2.0);
    auto* splitPtr = split.get(); const int splitId = split->id();
    doc.addFeature(std::move(split));

    doc.recompute();
    assert(extPtr->isValid() && filPtr->isValid() && holePtr->isValid() && splitPtr->isValid());
    assert(doc.bodyRegistry().activeCount() == 2);
    verifyEndCapClearance(extPtr->shape(), slope, 1.5, 0.15, "W1_UpToStl_1.5mm");
    for (const auto& half : doc.bodyRegistry().activeBodies()) {
        assert(BRepCheck_Analyzer(half.shape).IsValid() == Standard_True && shapeVolume(half.shape) > 10000.0);
    }

    // 4. Parametric edit: change weldOffsetGap 1.5 mm -> 2.5 mm and rebuild()
    extPtr->setWeldOffsetGap(2.5);
    doc.rebuild();
    assert(extPtr->isValid() && filPtr->isValid() && holePtr->isValid() && splitPtr->isValid());
    assert(doc.bodyRegistry().activeCount() == 2);
    verifyEndCapClearance(extPtr->shape(), slope, 2.5, 0.15, "W1_UpToStl_Edited_2.5mm");
    const double volAfterEdit = shapeVolume(doc.shape());

    // 5. .tcproj v2 save -> reload -> rebindUpToStlTargets()
    const QString projPath = tempDir.filePath(QStringLiteral("w1_gate_g2_bracket.tcproj"));
    Model::ProjectMetadataV2 saveMeta, loadMeta; QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, saveMeta, projPath, &err) && err.isEmpty());
    Model::PartDocument reloaded;
    assert(Model::ProjectSerializerV2::loadFromFile(reloaded, loadMeta, projPath, &err) && err.isEmpty());
    assert(reloaded.rebindUpToStlTargets(stlTarget) == 1);
    assert(reloaded.feature(extId)->isValid() && reloaded.feature(splitId)->isValid());
    assert(reloaded.bodyRegistry().activeCount() == 2 && std::abs(shapeVolume(reloaded.shape()) - volAfterEdit) <= 1.0);

    // 6. Export STEP -> re-import via StepHardwareImporter verifying solid count & volume
    const QString stepPath = tempDir.filePath(QStringLiteral("w1_clamp_halves.step"));
    const auto stepRes = Model::StepPartExporter::exportDocument(reloaded, stepPath);
    assert(stepRes.ok && stepRes.exportedBodyCount == 2);
    TopoDS_Shape reimported;
    assert(Model::StepHardwareImporter::importStepFile(stepPath, reimported, err));
    assert(countSolids(reimported) == 2 && std::abs(shapeVolume(reimported) - stepRes.totalVolumeMm3) <= 1.0);

    const QString badBracketDxf = tempDir.filePath(QStringLiteral("tilted_bracket.dxf"));
    const auto tiltedDxfRep = Model::FlatPlateDxfExporter::exportShapeToDxf(
        reloaded.bodyRegistry().activeBodies().front().shape, badBracketDxf);
    assert(!tiltedDxfRep.success && tiltedDxfRep.errorCode == QStringLiteral("ERR_NOT_A_FLAT_PLATE"));
}

void testFlatPlateDxfExporterGateG2()
{
    std::cout << "[Gate G2 / DXF] 100x60x5 flat plate + 2x Dia10.5 holes + 4x R5 corner fillets..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    Model::PartDocument plateDoc;
    Model::Sketch* sk = plateDoc.addSketch(Geometry::Plane::XY());
    const auto rect = Model::SketchFabOps::addCenterRectangle(*sk, 0.0, 0.0, 100.0, 60.0);
    assert(rect.success);
    // Apply R5 2D fillets to all 4 corners (query live line IDs after each corner replacement)
    const std::pair<double, double> corners[4] = {
        {50.0, -30.0}, {50.0, 30.0}, {-50.0, 30.0}, {-50.0, -30.0}
    };
    for (const auto& [cx, cy] : corners) {
        std::vector<int> cornerLines;
        for (const auto* line : sk->lines()) {
            const auto* s = line->startPoint();
            const auto* e = line->endPoint();
            const bool touchesStart = s && std::hypot(s->x() - cx, s->y() - cy) < 1e-4;
            const bool touchesEnd   = e && std::hypot(e->x() - cx, e->y() - cy) < 1e-4;
            if (touchesStart || touchesEnd) cornerLines.push_back(line->id());
        }
        assert(cornerLines.size() == 2);
        assert(Model::SketchFabOps::filletCorner2D(*sk, cornerLines[0], cornerLines[1], 5.0).success);
    }

    // Add 2x Dia 10.5 mm (R = 5.25 mm) bolt holes
    sk->addCircle(-30.0, 0.0, 5.25);
    sk->addCircle(30.0, 0.0, 5.25);
    assert(sk->isClosed());

    auto ext = std::make_unique<Model::ExtrudeFeature>(plateDoc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(5.0);
    const int extId = ext->id();
    plateDoc.addFeature(std::move(ext));
    plateDoc.recompute();
    assert(plateDoc.bodyRegistry().activeCount() == 1);

    const QString dxfPath = tempDir.filePath(QStringLiteral("mounting_plate_1to1.dxf"));
    const auto rep = Model::FlatPlateDxfExporter::exportPartToDxf(plateDoc, dxfPath, extId);
    std::cout << "  [DXF] ok=" << rep.success << " t=" << rep.thicknessMm
              << " outer=" << rep.outerEntityCount << " holes=" << rep.holeLoopCount
              << " total=" << rep.totalEntityCount << std::endl;
    assert(rep.success);
    assert(std::abs(rep.thicknessMm - 5.0) <= 1e-4);
    assert(rep.holeLoopCount == 2);
    assert(rep.outerEntityCount == 8);
    assert(rep.totalEntityCount == 10);

    const ParsedDxfStats parsed = parseAsciiDxf(dxfPath);
    assert(parsed.hasSection && parsed.hasEntities && parsed.hasEof && parsed.hasAc1009 && parsed.hasInsUnitsMm);
    assert(parsed.circleCount == 2);
    assert(parsed.arcCount == 4);
    assert(parsed.lineCount == 4);
    for (const auto& c : parsed.circles) assert(std::abs(c.r - 5.25) <= 1e-4);
    assert(std::hypot(parsed.circles[0].cx - parsed.circles[1].cx,
                      parsed.circles[0].cy - parsed.circles[1].cy) > 50.0); // 60 mm spacing, 0 duplicate circles
    for (const auto& a : parsed.arcs) {
        assert(std::abs(a.r - 5.0) <= 1e-4);
        double sweep = std::fmod(a.a1 - a.a0 + 360.0, 360.0);
        if (sweep <= 1e-6) sweep = 360.0;
        assert(std::abs(sweep - 90.0) <= 1e-2);
    }
    for (size_t i = 0; i < parsed.arcs.size(); ++i) {
        for (size_t j = i + 1; j < parsed.arcs.size(); ++j) {
            assert(std::hypot(parsed.arcs[i].cx - parsed.arcs[j].cx,
                              parsed.arcs[i].cy - parsed.arcs[j].cy) > 1.0); // 0 duplicate arcs
        }
    }

    // Verify 0 duplicate LINE entities
    for (size_t i = 0; i < parsed.lines.size(); ++i) {
        for (size_t j = i + 1; j < parsed.lines.size(); ++j) {
            const auto& a = parsed.lines[i];
            const auto& b = parsed.lines[j];
            const bool same = std::hypot(a.x1 - b.x1, a.y1 - b.y1) <= 1e-4 &&
                              std::hypot(a.x2 - b.x2, a.y2 - b.y2) <= 1e-4;
            const bool rev  = std::hypot(a.x1 - b.x2, a.y1 - b.y2) <= 1e-4 &&
                              std::hypot(a.x2 - b.x1, a.y2 - b.y1) <= 1e-4;
            assert(!same && !rev);
        }
    }

    // Negative check: reject sphere solid with ERR_NOT_A_FLAT_PLATE
    BRepPrimAPI_MakeSphere sphereMaker(20.0);
    sphereMaker.Build();
    assert(sphereMaker.IsDone());
    const auto sphereRep = Model::FlatPlateDxfExporter::exportShapeToDxf(
        sphereMaker.Shape(), tempDir.filePath(QStringLiteral("sphere_reject.dxf")));
    assert(!sphereRep.success && sphereRep.errorCode == QStringLiteral("ERR_NOT_A_FLAT_PLATE"));

    // Regression 1: reject flat plate with 2 deg tilted hole (ERR_NOT_A_FLAT_PLATE)
    {
        Model::PartDocument tiltDoc;
        Model::Sketch* tSk = tiltDoc.addSketch(Geometry::Plane::XY());
        assert(Model::SketchFabOps::addCenterRectangle(*tSk, 0.0, 0.0, 100.0, 60.0).success);
        auto tExt = std::make_unique<Model::ExtrudeFeature>(tiltDoc.nextObjectId());
        tExt->setSketch(tSk); tExt->setDepth(12.0);
        auto* tExtPtr = tExt.get(); tiltDoc.addFeature(std::move(tExt));
        auto tHole = std::make_unique<Model::HoleWizardFeature>(tiltDoc.nextObjectId());
        tHole->setTargetBody(tExtPtr); tHole->setHoleType(Model::HoleType::Simple);
        tHole->setBoltSize(QStringLiteral("M6")); tHole->setEntryPoint(Eigen::Vector3d(0.0, 0.0, 0.0));
        tHole->setHoleAxis(Eigen::Vector3d(std::sin(2.0 * kPi / 180.0), 0.0, std::cos(2.0 * kPi / 180.0)));
        tHole->setThroughAll(true);
        tiltDoc.addFeature(std::move(tHole)); tiltDoc.recompute();
        assert(tiltDoc.bodyRegistry().activeCount() == 1);
        const auto tiltRep = Model::FlatPlateDxfExporter::exportPartToDxf(
            tiltDoc, tempDir.filePath(QStringLiteral("tilted_hole_2deg.dxf")));
        assert(!tiltRep.success && tiltRep.errorCode == QStringLiteral("ERR_NOT_A_FLAT_PLATE"));
    }

    // Regression 2: reject stepped/counterbored plate (ERR_NOT_A_FLAT_PLATE)
    {
        Model::PartDocument cbDoc;
        Model::Sketch* cSk = cbDoc.addSketch(Geometry::Plane::XY());
        assert(Model::SketchFabOps::addCenterRectangle(*cSk, 0.0, 0.0, 100.0, 60.0).success);
        auto cExt = std::make_unique<Model::ExtrudeFeature>(cbDoc.nextObjectId());
        cExt->setSketch(cSk); cExt->setDepth(12.0);
        auto* cExtPtr = cExt.get(); cbDoc.addFeature(std::move(cExt));
        auto cbHole = std::make_unique<Model::HoleWizardFeature>(cbDoc.nextObjectId());
        cbHole->setTargetBody(cExtPtr); cbHole->setHoleType(Model::HoleType::Counterbore);
        cbHole->setBoltSize(QStringLiteral("M6")); cbHole->setEntryPoint(Eigen::Vector3d(0.0, 0.0, 0.0));
        cbHole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, 1.0)); cbHole->setThroughAll(true);
        cbDoc.addFeature(std::move(cbHole)); cbDoc.recompute();
        assert(cbDoc.bodyRegistry().activeCount() == 1);
        const auto cbRep = Model::FlatPlateDxfExporter::exportPartToDxf(
            cbDoc, tempDir.filePath(QStringLiteral("counterbore_plate.dxf")));
        assert(!cbRep.success && cbRep.errorCode == QStringLiteral("ERR_NOT_A_FLAT_PLATE"));
    }

    // Regression 3: accept rotated (37 deg) flat plate transformed by TransformBodyFeature (Mouse Hole >180 deg + bolt hole)
    {
        Model::PartDocument rotDoc;
        Model::Sketch* rSk = rotDoc.addSketch(Geometry::Plane::XY());
        assert(Model::SketchFabOps::addCenterRectangle(*rSk, 0.0, 0.0, 80.0, 50.0).success);
        const auto rLines = rSk->lines();
        assert(rLines.size() == 4);
        assert(Model::SketchFabOps::addCornerReliefMouseHole(*rSk, rLines[0]->id(), rLines[1]->id(), 6.0, 0.0).success);
        rSk->addCircle(-15.0, 0.0, 4.0);
        assert(rSk->isClosed());
        auto rExt = std::make_unique<Model::ExtrudeFeature>(rotDoc.nextObjectId());
        rExt->setSketch(rSk); rExt->setDepth(6.0);
        auto* rExtPtr = rExt.get(); rotDoc.addFeature(std::move(rExt));
        auto xf = std::make_unique<Model::TransformBodyFeature>(rotDoc.nextObjectId());
        xf->setTargetBody(rExtPtr); xf->setRotationEulerDeg(Geometry::Vector3(19.0, 37.0, 11.0));
        auto* xfPtr = xf.get(); rotDoc.addFeature(std::move(xf)); rotDoc.recompute();
        assert(xfPtr->isValid());
        const QString rotDxf = tempDir.filePath(QStringLiteral("rotated_37deg_plate.dxf"));
        const auto rotRep = Model::FlatPlateDxfExporter::exportShapeToDxf(xfPtr->shape(), rotDxf);
        assert(rotRep.success && std::abs(rotRep.thicknessMm - 6.0) <= 1e-4 && rotRep.holeLoopCount == 1);
        const ParsedDxfStats rotParsed = parseAsciiDxf(rotDxf);
        assert(rotParsed.circleCount == 1 && std::abs(rotParsed.circles[0].r - 4.0) <= 1e-4);
        bool foundLargeMouseArc = false;
        for (const auto& a : rotParsed.arcs) {
            double sweep = std::fmod(a.a1 - a.a0 + 360.0, 360.0);
            if (sweep <= 1e-6) sweep = 360.0;
            if (std::abs(a.r - 6.0) <= 1e-3 && sweep > 180.0) foundLargeMouseArc = true;
        }
        assert(foundLargeMouseArc);
    }

    // Regression 4: accept TopLoc_Location-moved (37 deg) plate with GeomAbs_BSplineSurface side wall
    {
        auto buildWireAtZ = [](double z) {
            TColgp_Array1OfPnt pts(1, 4);
            pts.SetValue(1, gp_Pnt(0.0, 0.0, z)); pts.SetValue(2, gp_Pnt(20.0, 4.0, z));
            pts.SetValue(3, gp_Pnt(40.0, -3.0, z)); pts.SetValue(4, gp_Pnt(60.0, 0.0, z));
            GeomAPI_PointsToBSpline bsp(pts); assert(bsp.IsDone());
            BRepBuilderAPI_MakeWire wm;
            wm.Add(BRepBuilderAPI_MakeEdge(bsp.Curve()));
            wm.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(60.0, 0.0, z), gp_Pnt(60.0, 30.0, z)));
            wm.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(60.0, 30.0, z), gp_Pnt(0.0, 30.0, z)));
            wm.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(0.0, 30.0, z), gp_Pnt(0.0, 0.0, z)));
            assert(wm.IsDone()); return wm.Wire();
        };
        BRepOffsetAPI_ThruSections loft(Standard_True, Standard_True);
        loft.AddWire(buildWireAtZ(0.0)); loft.AddWire(buildWireAtZ(5.0)); loft.Build();
        assert(loft.IsDone());
        gp_Trsf rot37; rot37.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 1.0, 0.0)), 37.0 * kPi / 180.0);
        const TopoDS_Shape movedBsp = loft.Shape().Moved(TopLoc_Location(rot37));
        bool sawMovedBsplineFace = false;
        for (TopExp_Explorer fExp(movedBsp, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            if (BRepAdaptor_Surface(f).GetType() == GeomAbs_BSplineSurface && !f.Location().IsIdentity()) {
                sawMovedBsplineFace = true;
            }
        }
        assert(sawMovedBsplineFace);
        const auto bspRep = Model::FlatPlateDxfExporter::exportShapeToDxf(
            movedBsp, tempDir.filePath(QStringLiteral("rotated_37deg_bspline_plate.dxf")));
        assert(bspRep.success && std::abs(bspRep.thicknessMm - 5.0) <= 1e-4);
    }
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testWorkflowW1BracketGateG2();
    testFlatPlateDxfExporterGateG2();
    std::cout << "ALL W1GateG2BracketTest assertions PASSED." << std::endl;
    return 0;
}
