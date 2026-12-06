// libs/TubeCAD.TubeCore/src/WeldingJigStlBuilder.cpp
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include "TubeFabGeomHelpers.h"
#include "TubeNotchRadialMath.h"

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <StlAPI_Writer.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Vec.hxx>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore {

namespace {

constexpr double kDegToRad = M_PI / 180.0;
constexpr double kBoolFuzzyMm = 1e-4;

void clampSleeveSpans(const detail::TubeArmSpan& raw, double armLengthMm, double otherRadiusMm,
                      double& outNegMm, double& outPosMm) noexcept
{
    if (!raw.hasSegment) {
        outNegMm = armLengthMm;
        outPosMm = armLengthMm;
        return;
    }
    outPosMm = std::min(armLengthMm, std::max(10.0, raw.availPosMm));
    outNegMm = (raw.availNegMm > otherRadiusMm + 2.0)
        ? std::min(armLengthMm, raw.availNegMm)
        : std::min(armLengthMm, std::max(0.0, 0.25 * otherRadiusMm));
}

bool makeOpenSlotWedge(const Eigen::Vector3d& centerPt,
                       const Eigen::Vector3d& axisDir,
                       const Eigen::Vector3d& upNormal,
                       double negSpanMm, double posSpanMm,
                       double wedgeRadiusMm, double openSlotAngleDeg,
                       TopoDS_Shape& outWedge, QString& err)
{
    const Eigen::Vector3d sideDir = upNormal.cross(axisDir).normalized();
    const double halfRad = 0.5 * openSlotAngleDeg * kDegToRad;
    const double sinH = std::sin(halfRad);
    const double cosH = std::cos(halfRad);

    const double pad = 25.0;
    const Eigen::Vector3d baseStart = centerPt - (negSpanMm + pad) * axisDir;
    const double totalLen = negSpanMm + posSpanMm + 2.0 * pad;

    const Eigen::Vector3d v0 = baseStart;
    const Eigen::Vector3d v1 = baseStart + wedgeRadiusMm * (-sinH * sideDir + cosH * upNormal);
    const Eigen::Vector3d v2 = baseStart + wedgeRadiusMm * (1.0 + std::max(0.2, cosH)) * upNormal;
    const Eigen::Vector3d v3 = baseStart + wedgeRadiusMm * (sinH * sideDir + cosH * upNormal);

    try {
        BRepBuilderAPI_MakeEdge e0(detail::toOcctPnt(v0), detail::toOcctPnt(v1));
        BRepBuilderAPI_MakeEdge e1(detail::toOcctPnt(v1), detail::toOcctPnt(v2));
        BRepBuilderAPI_MakeEdge e2(detail::toOcctPnt(v2), detail::toOcctPnt(v3));
        BRepBuilderAPI_MakeEdge e3(detail::toOcctPnt(v3), detail::toOcctPnt(v0));
        if (!e0.IsDone() || !e1.IsDone() || !e2.IsDone() || !e3.IsDone()) {
            err = QStringLiteral("Failed to create open-slot wedge edges.");
            return false;
        }
        BRepBuilderAPI_MakeWire wm(e0.Edge(), e1.Edge(), e2.Edge(), e3.Edge());
        if (!wm.IsDone()) {
            err = QStringLiteral("Failed to create open-slot wedge wire.");
            return false;
        }
        BRepBuilderAPI_MakeFace fm(wm.Wire(), Standard_True);
        if (!fm.IsDone() || fm.Face().IsNull()) {
            err = QStringLiteral("Failed to create open-slot wedge face.");
            return false;
        }
        const gp_Vec extrude(totalLen * axisDir.x(), totalLen * axisDir.y(), totalLen * axisDir.z());
        BRepPrimAPI_MakePrism prism(fm.Face(), extrude, Standard_True);
        prism.Build();
        if (!prism.IsDone() || prism.Shape().IsNull()) {
            err = QStringLiteral("Failed to extrude open-slot wedge prism.");
            return false;
        }
        outWedge = prism.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT wedge exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

int countShapeTriangles(const TopoDS_Shape& shape)
{
    int count = 0;
    try {
        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face face = TopoDS::Face(exp.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
            if (!tri.IsNull()) count += tri->NbTriangles();
        }
    } catch (const Standard_Failure&) {
        return 0;
    }
    return count;
}

} // namespace

WeldingJigResult WeldingJigStlBuilder::buildJunctionJig(
    const TubeFrameMember& tubeA,
    const TubeFrameMember& tubeB,
    const WeldingJigRequest& req)
{
    WeldingJigResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false;
        res.errorCode = code;
        res.message = msg;
        return res;
    };

    if (!std::isfinite(req.armLengthMm) || req.armLengthMm < 10.0 ||
        !std::isfinite(req.wallThicknessMm) || req.wallThicknessMm < 2.0 ||
        !std::isfinite(req.fdmClearanceMm) || req.fdmClearanceMm < 0.0 || req.fdmClearanceMm > 5.0 ||
        !std::isfinite(req.openSlotAngleDeg) || req.openSlotAngleDeg < 30.0 || req.openSlotAngleDeg > 170.0 ||
        !std::isfinite(req.meshDeflectionMm) || req.meshDeflectionMm <= 1e-4) {
        return fail(QStringLiteral("ERR_INVALID_JIG_PARAMS"),
                    QStringLiteral("Welding jig request parameters are outside valid physical bounds."));
    }

    // F1: Use boundingRadiusMm() for outer sleeves & hub so SHS/RHS 4 corners stay fully enclosed!
    const double rA = tubeA.boundingRadiusMm();
    const double rB = tubeB.boundingRadiusMm();
    if (rA <= 0.5 || rB <= 0.5) {
        return fail(QStringLiteral("ERR_INVALID_TUBE_RADII"),
                    QStringLiteral("Both tubes must have positive section dimensions."));
    }

    const std::vector<CenterlineJunctionInfo> junctions =
        detail::findAllCenterlineJunctions(tubeA, tubeB, rA + rB + 5.0);
    if (junctions.empty()) {
        return fail(QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"),
                    QStringLiteral("Selected tubes do not form a junction for welding jig generation."));
    }

    const CenterlineJunctionInfo& j = junctions.front();
    const detail::TubeArmSpan rawA = detail::resolveTubeArmSpan(tubeA, j.pointOnA, j.segIndexA, j.segAIsArc, j.tangentA);
    const detail::TubeArmSpan rawB = detail::resolveTubeArmSpan(tubeB, j.pointOnB, j.segIndexB, j.segBIsArc, j.tangentB);
    const Eigen::Vector3d crossAB = rawA.dir.cross(rawB.dir);
    if (crossAB.norm() < 0.1) {
        return fail(QStringLiteral("ERR_PARALLEL_TUBES"),
                    QStringLiteral("Cannot build junction jig for parallel or collinear tubes."));
    }
    const Eigen::Vector3d nHat = crossAB.normalized();

    double negA = 0.0, posA = 0.0, negB = 0.0, posB = 0.0;
    clampSleeveSpans(rawA, req.armLengthMm, rB, negA, posA);
    clampSleeveSpans(rawB, req.armLengthMm, rA, negB, posB);

    const double rOuterA = rA + req.fdmClearanceMm + req.wallThicknessMm;
    const double rOuterB = rB + req.fdmClearanceMm + req.wallThicknessMm;
    const double rHub = std::max(rOuterA, rOuterB) + 0.5;

    TopoDS_Shape sleeveA, sleeveB, hubSphere, outerBody;
    QString err;
    if (!detail::makeCylinderSolidSafe(j.pointOnA - negA * rawA.dir, rawA.dir, rOuterA, negA + posA, sleeveA, err) ||
        !detail::makeCylinderSolidSafe(j.pointOnB - negB * rawB.dir, rawB.dir, rOuterB, negB + posB, sleeveB, err)) {
        return fail(QStringLiteral("ERR_JIG_SLEEVE_FAILED"), err);
    }

    try {
        BRepPrimAPI_MakeSphere sphereMaker(detail::toOcctPnt(j.junctionPoint), rHub);
        sphereMaker.Build();
        if (!sphereMaker.IsDone() || sphereMaker.Shape().IsNull()) {
            return fail(QStringLiteral("ERR_JIG_HUB_FAILED"), QStringLiteral("Failed to build junction hub sphere."));
        }
        hubSphere = sphereMaker.Shape();
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXCEPTION"),
                    QStringLiteral("OCCT hub sphere exception: %1").arg(ex.GetMessageString()));
    }

    if (!detail::runNonDestructiveFuse(hubSphere, sleeveA, kBoolFuzzyMm, outerBody, err) ||
        !detail::runNonDestructiveFuse(outerBody, sleeveB, kBoolFuzzyMm, outerBody, err)) {
        return fail(QStringLiteral("ERR_JIG_FUSE_FAILED"), err);
    }

    const double extMm = std::max(25.0, req.armLengthMm);
    const double rCutA = tubeA.outerRadiusMm() + req.fdmClearanceMm;
    const double rCutB = tubeB.outerRadiusMm() + req.fdmClearanceMm;
    TopoDS_Shape boreA, boreB, hollowed;
    if (!TubeSolidBuilder::buildExtendedSolidCutter(tubeA, rCutA, extMm, boreA, err) ||
        !TubeSolidBuilder::buildExtendedSolidCutter(tubeB, rCutB, extMm, boreB, err)) {
        return fail(QStringLiteral("ERR_JIG_BORE_CUTTER_FAILED"), err);
    }
    if (!detail::runNonDestructiveCut(outerBody, boreA, kBoolFuzzyMm, hollowed, err) ||
        !detail::runNonDestructiveCut(hollowed, boreB, kBoolFuzzyMm, hollowed, err)) {
        return fail(QStringLiteral("ERR_JIG_BORE_CUT_FAILED"), err);
    }

    const double wedgeR = 2.5 * (rHub + 15.0);
    TopoDS_Shape wedgeA, wedgeB, slotted;
    if (!makeOpenSlotWedge(j.pointOnA, rawA.dir, nHat, negA, posA, wedgeR, req.openSlotAngleDeg, wedgeA, err) ||
        !makeOpenSlotWedge(j.pointOnB, rawB.dir, nHat, negB, posB, wedgeR, req.openSlotAngleDeg, wedgeB, err)) {
        return fail(QStringLiteral("ERR_JIG_SLOT_BUILD_FAILED"), err);
    }
    if (!detail::runNonDestructiveCut(hollowed, wedgeA, kBoolFuzzyMm, slotted, err) ||
        !detail::runNonDestructiveCut(slotted, wedgeB, kBoolFuzzyMm, slotted, err)) {
        return fail(QStringLiteral("ERR_JIG_SLOT_CUT_FAILED"), err);
    }

    if (!detail::validateOrFixSolid(slotted)) {
        return fail(QStringLiteral("ERR_JIG_INVALID_BREP"),
                    QStringLiteral("Welding jig solid failed BRepCheck_Analyzer validation."));
    }

    // Stage B-4 (B4-03): Avoid adjacent solid obstacles (e.g. Corner Gussets) with +0.5mm FDM relief & >60% safety guard
    int avoidedObstacles = 0;
    if (req.avoidAdjacentSolids && !req.obstacleShapes.empty()) {
        const double preObsVol = TubeSolidBuilder::computeSolidVolumeMm3(slotted);
        Bnd_Box jigBox;
        BRepBndLib::Add(slotted, jigBox);
        for (const auto& obs : req.obstacleShapes) {
            if (obs.IsNull()) continue;
            Bnd_Box obsBox;
            BRepBndLib::Add(obs, obsBox);
            if (obsBox.IsVoid() || jigBox.IsVoid()) continue;
            obsBox.Enlarge(0.5);
            if (jigBox.IsOut(obsBox)) continue;

            // Inflate obstacle slightly (+0.5 mm clearance) via uniform scale around COM (fast & robust on arbitrary B-Reps)
            TopoDS_Shape cutterObs = obs;
            try {
                GProp_GProps gp;
                BRepGProp::VolumeProperties(obs, gp);
                double ox0, oy0, oz0, ox1, oy1, oz1;
                obsBox.Get(ox0, oy0, oz0, ox1, oy1, oz1);
                const double minDim = std::max(2.0, std::min({ox1 - ox0, oy1 - oy0, oz1 - oz0}));
                const double scale = 1.0 + std::min(0.25, 1.0 / minDim);
                gp_Trsf tr;
                tr.SetScale(gp.CentreOfMass(), scale);
                cutterObs = BRepBuilderAPI_Transform(obs, tr, Standard_True).Shape();
            } catch (const Standard_Failure&) {}

            TopoDS_Shape relieved;
            QString relErr;
            if (detail::runNonDestructiveCut(slotted, cutterObs, kBoolFuzzyMm, relieved, relErr) &&
                detail::validateOrFixSolid(relieved)) {
                const double postVol = TubeSolidBuilder::computeSolidVolumeMm3(relieved);
                if (postVol >= 0.40 * preObsVol && postVol < preObsVol - 1.0) {
                    slotted = relieved;
                    ++avoidedObstacles;
                }
            }
        }
    }

    try {
        BRepMesh_IncrementalMesh mesher(slotted, req.meshDeflectionMm, Standard_False, 0.5, Standard_True);
        if (!mesher.IsDone()) {
            return fail(QStringLiteral("ERR_JIG_MESH_FAILED"), QStringLiteral("OCCT jig tessellation failed."));
        }
        Bnd_Box bnd;
        BRepBndLib::Add(slotted, bnd);
        if (!bnd.IsVoid()) {
            double x0 = 0.0, y0 = 0.0, z0 = 0.0, x1 = 0.0, y1 = 0.0, z1 = 0.0;
            bnd.Get(x0, y0, z0, x1, y1, z1);
            res.bboxMin = Eigen::Vector3d(x0, y0, z0);
            res.bboxMax = Eigen::Vector3d(x1, y1, z1);
        }
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXCEPTION"),
                    QStringLiteral("OCCT jig mesh/bbox error: %1").arg(ex.GetMessageString()));
    }

    res.jigShape = slotted;
    res.triangleCount = countShapeTriangles(slotted);
    res.volumeMm3 = TubeSolidBuilder::computeSolidVolumeMm3(slotted);
    if (res.triangleCount <= 0 || res.volumeMm3 <= 1e-3) {
        return fail(QStringLiteral("ERR_JIG_EMPTY_RESULT"),
                    QStringLiteral("Welding jig produced empty mesh or zero solid volume."));
    }

    res.success = true;
    res.message = QStringLiteral("Welding jig built (%1 tris, vol=%2 cm3, FDM +%3 mm, slot=%4 deg).")
        .arg(res.triangleCount).arg(res.volumeMm3 * 1e-3, 0, 'f', 1)
        .arg(req.fdmClearanceMm, 0, 'f', 2).arg(req.openSlotAngleDeg, 0, 'f', 0);
    return res;
}

bool WeldingJigStlBuilder::exportJigStl(
    const TopoDS_Shape& jigShape,
    const QString& stlPath,
    double deflectionMm,
    QString& err)
{
    err.clear();
    const QString trimmed = stlPath.trimmed();
    if (jigShape.IsNull()) { err = QStringLiteral("Cannot export null welding jig shape."); return false; }
    if (trimmed.isEmpty() || QFileInfo(trimmed).isDir()) { err = QStringLiteral("Invalid STL output path."); return false; }
    if (!std::isfinite(deflectionMm) || deflectionMm <= 1e-4) { err = QStringLiteral("Invalid STL deflection."); return false; }

    const QFileInfo fi(trimmed);
    if (!QDir().mkpath(fi.absolutePath())) {
        err = QStringLiteral("Cannot create output directory for STL export.");
        return false;
    }

    QTemporaryFile tmpFile(fi.absolutePath() + QStringLiteral("/.tubecad_jig_XXXXXX.stl"));
    tmpFile.setAutoRemove(true);
    if (!tmpFile.open()) {
        err = QStringLiteral("Cannot allocate temporary STL file: %1").arg(tmpFile.errorString());
        return false;
    }
    const QString tmpPath = tmpFile.fileName();
    tmpFile.close();

    try {
        BRepBuilderAPI_Copy copy(jigShape, Standard_True);
        if (!copy.IsDone() || copy.Shape().IsNull()) { err = QStringLiteral("Failed to copy jig shape."); return false; }
        TopoDS_Shape meshed = copy.Shape();
        BRepMesh_IncrementalMesh mesher(meshed, deflectionMm, Standard_False, 0.5, Standard_True);
        if (!mesher.IsDone()) { err = QStringLiteral("OCCT STL tessellation failed."); return false; }
        StlAPI_Writer writer;
        writer.ASCIIMode() = Standard_False;
        const QByteArray localPath = QFile::encodeName(tmpPath);
        if (writer.Write(meshed, localPath.constData()) != Standard_True) {
            err = QStringLiteral("OCCT StlAPI_Writer failed to write binary STL.");
            return false;
        }
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT STL export exception: %1").arg(ex.GetMessageString());
        return false;
    }

    QFile reader(tmpPath);
    if (!reader.open(QIODevice::ReadOnly)) { err = QStringLiteral("Cannot read temporary STL."); return false; }
    const QByteArray bytes = reader.readAll();
    reader.close();
    if (bytes.size() <= 84) {
        err = QStringLiteral("Generated binary STL is empty or truncated (%1 bytes).").arg(bytes.size());
        return false;
    }

    QSaveFile outFile(trimmed);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        err = QStringLiteral("Cannot open target STL path: %1").arg(outFile.errorString());
        return false;
    }
    if (outFile.write(bytes) != bytes.size()) {
        outFile.cancelWriting();
        err = QStringLiteral("Incomplete STL write.");
        return false;
    }
    if (!outFile.commit()) {
        err = QStringLiteral("Atomic STL commit failed: %1").arg(outFile.errorString());
        return false;
    }
    return true;
}

} // namespace TubeCAD::TubeCore
