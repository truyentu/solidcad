// libs/TubeCAD.TubeCore/src/CornerGussetAndTabSlot.cpp
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include "TubeFabGeomHelpers.h"
#include "TubeNotchRadialMath.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <Standard_Failure.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore {

namespace {

constexpr double kRadToDeg = 180.0 / M_PI;
constexpr double kBoolFuzzyMm = 1e-4;

bool computePointToShapeDist(const Eigen::Vector3d& pt, const TopoDS_Shape& shape, double& outDist)
{
    try {
        const TopoDS_Shape vtx = BRepBuilderAPI_MakeVertex(detail::toOcctPnt(pt)).Shape();
        BRepExtrema_DistShapeShape ext(vtx, shape);
        if (!ext.IsDone() || ext.NbSolution() <= 0 || !std::isfinite(ext.Value())) return false;
        outDist = ext.Value();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool computeShapeToShapeDist(const TopoDS_Shape& a, const TopoDS_Shape& b, double& outDist)
{
    try {
        BRepExtrema_DistShapeShape ext(a, b);
        if (!ext.IsDone() || ext.NbSolution() <= 0 || !std::isfinite(ext.Value())) return false;
        outDist = ext.Value();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

CornerGussetResult CornerGussetBuilder::buildCornerGusset(
    const TubeFrameMember& tubeA,
    const TubeFrameMember& tubeB,
    const CornerGussetRequest& req)
{
    CornerGussetResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false;
        res.errorCode = code;
        res.message = msg;
        return res;
    };

    if (!std::isfinite(req.legLengthMm) || req.legLengthMm <= 5.0 ||
        !std::isfinite(req.thicknessMm) || req.thicknessMm <= 0.2 ||
        !std::isfinite(req.weldGapMm) || req.weldGapMm < 0.0 ||
        !std::isfinite(req.lighteningHoleDiaMm) || req.lighteningHoleDiaMm < 0.0) {
        return fail(QStringLiteral("ERR_INVALID_GUSSET_PARAMS"),
                    QStringLiteral("Gusset parameters must be finite and within valid physical bounds."));
    }

    const double maxSearch = tubeA.boundingRadiusMm() + tubeB.boundingRadiusMm() + std::max(5.0, req.weldGapMm + 2.0);
    if (tubeA.boundingRadiusMm() <= 0.5 || tubeB.boundingRadiusMm() <= 0.5) {
        return fail(QStringLiteral("ERR_INVALID_TUBE_RADII"),
                    QStringLiteral("Both tubes must have positive section dimensions."));
    }
    const std::vector<CenterlineJunctionInfo> junctions =
        detail::findAllCenterlineJunctions(tubeA, tubeB, maxSearch);
    if (junctions.empty()) {
        return fail(QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"),
                    QStringLiteral("Selected tubes do not form a valid corner junction."));
    }

    const CenterlineJunctionInfo& j = junctions.front();
    const Eigen::Vector3d pJ = j.junctionPoint;
    const Eigen::Vector3d tA = detail::resolveTubeArmSpan(
        tubeA, j.pointOnA, j.segIndexA, j.segAIsArc, j.tangentA, req.flipLegA).dir;
    const Eigen::Vector3d tB = detail::resolveTubeArmSpan(
        tubeB, j.pointOnB, j.segIndexB, j.segBIsArc, j.tangentB, req.flipLegB).dir;

    const Eigen::Vector3d crossAB = tA.cross(tB);
    const double sinAngle = crossAB.norm();
    if (!std::isfinite(sinAngle) || sinAngle < 0.1) {
        return fail(QStringLiteral("ERR_PARALLEL_TUBES"),
                    QStringLiteral("Cannot build corner gusset between parallel or collinear tubes."));
    }

    const Eigen::Vector3d nHat = crossAB / sinAngle;
    const Eigen::Vector3d mA = (tB - tB.dot(tA) * tA).normalized();
    const Eigen::Vector3d mB = (tA - tA.dot(tB) * tB).normalized();

    // F1: Exact directional half-extent ensures flush contact on both Round CHS and Box SHS/RHS!
    const double rA = tubeA.directionalHalfExtentMm(mA);
    const double rB = tubeB.directionalHalfExtentMm(mB);

    const double oA = (j.pointOnA - pJ).dot(mA) + rA + req.weldGapMm;
    const double oB = (j.pointOnB - pJ).dot(mB) + rB + req.weldGapMm;
    const double alpha0 = oB / sinAngle;
    const double beta0 = oA / sinAngle;

    const Eigen::Vector3d v0 = pJ + alpha0 * tA + beta0 * tB;
    const Eigen::Vector3d vA = v0 + req.legLengthMm * tA;
    const Eigen::Vector3d vB = v0 + req.legLengthMm * tB;
    const double rawSpan = std::max(req.legLengthMm, alpha0 + beta0 + req.legLengthMm);

    const Eigen::Vector3d pRaw0 = pJ - 0.5 * req.thicknessMm * nHat;
    const Eigen::Vector3d pRaw1 = pJ + rawSpan * tA - 0.5 * req.thicknessMm * nHat;
    const Eigen::Vector3d pRaw2 = pJ + rawSpan * tB - 0.5 * req.thicknessMm * nHat;

    TopoDS_Shape plate;
    try {
        BRepBuilderAPI_MakeEdge e0(detail::toOcctPnt(pRaw0), detail::toOcctPnt(pRaw1));
        BRepBuilderAPI_MakeEdge e1(detail::toOcctPnt(pRaw1), detail::toOcctPnt(pRaw2));
        BRepBuilderAPI_MakeEdge e2(detail::toOcctPnt(pRaw2), detail::toOcctPnt(pRaw0));
        if (!e0.IsDone() || !e1.IsDone() || !e2.IsDone()) {
            return fail(QStringLiteral("ERR_GUSSET_PROFILE"), QStringLiteral("Failed to build triangular gusset edges."));
        }
        BRepBuilderAPI_MakeWire wm(e0.Edge(), e1.Edge(), e2.Edge());
        if (!wm.IsDone()) {
            return fail(QStringLiteral("ERR_GUSSET_PROFILE"), QStringLiteral("Failed to build triangular gusset wire."));
        }
        BRepBuilderAPI_MakeFace fm(wm.Wire(), Standard_True);
        if (!fm.IsDone() || fm.Face().IsNull()) {
            return fail(QStringLiteral("ERR_GUSSET_PROFILE"), QStringLiteral("Failed to build triangular gusset face."));
        }
        const gp_Vec extrudeVec(req.thicknessMm * nHat.x(), req.thicknessMm * nHat.y(), req.thicknessMm * nHat.z());
        BRepPrimAPI_MakePrism prism(fm.Face(), extrudeVec, Standard_True);
        prism.Build();
        if (!prism.IsDone() || prism.Shape().IsNull()) {
            return fail(QStringLiteral("ERR_GUSSET_PRISM"), QStringLiteral("Failed to extrude triangular gusset prism."));
        }
        plate = prism.Shape();
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXCEPTION"),
                    QStringLiteral("OCCT gusset prism error: %1").arg(ex.GetMessageString()));
    }

    // Trim flush along perpendicular tangent planes at (R_A + weldGap) and (R_B + weldGap)
    // so every side wall stays strictly perpendicular to nHat for 1:1 2D laser DXF cutting.
    const double cutSpan = rawSpan * 2.5 + 100.0;
    const double cutThick = req.thicknessMm + 20.0;
    auto trimHalfSpace = [&](const Eigen::Vector3d& axisDir, const Eigen::Vector3d& keepNormal,
                             const Eigen::Vector3d& tubeRefPt, double offsetMm, QString& err) -> bool {
        const Eigen::Vector3d discardDir = -keepNormal;
        const Eigen::Vector3d zDir = (axisDir.cross(discardDir).dot(nHat) >= 0.0) ? nHat : -nHat;
        const Eigen::Vector3d yDir = zDir.cross(axisDir).normalized();
        const double depth = offsetMm + cutSpan;
        const Eigen::Vector3d planePt = tubeRefPt + offsetMm * keepNormal;
        const Eigen::Vector3d yShift = (yDir.dot(discardDir) >= 0.0)
            ? Eigen::Vector3d::Zero()
            : Eigen::Vector3d(-depth * yDir);
        const Eigen::Vector3d boxOrigin =
            planePt - 0.5 * cutSpan * axisDir + yShift - 0.5 * cutThick * zDir;

        TopoDS_Shape cutterBox, cutRes;
        if (!detail::makeOrientedBoxSolid(boxOrigin, axisDir, zDir, cutSpan, depth, cutThick, cutterBox, err) ||
            !detail::runNonDestructiveCut(plate, cutterBox, kBoolFuzzyMm, cutRes, err)) {
            return false;
        }
        plate = cutRes;
        return true;
    };

    QString trimErr;
    if (!trimHalfSpace(tA, mA, j.pointOnA, rA + req.weldGapMm, trimErr) ||
        !trimHalfSpace(tB, mB, j.pointOnB, rB + req.weldGapMm, trimErr)) {
        return fail(QStringLiteral("ERR_GUSSET_TRIM_FAILED"), trimErr);
    }

    // Stage B-4: Optional sharp-nose chamfer trim (clamped <= 0.45 * legLengthMm, DXF-compatible perpendicular walls)
    if (std::isfinite(req.chamferNoseMm) && req.chamferNoseMm > 0.2) {
        const double ch = std::min(req.chamferNoseMm, 0.45 * req.legLengthMm);
        const Eigen::Vector3d tipCutA = vA - ch * tA;
        const Eigen::Vector3d tipCutB = vB - ch * tB;
        QString chErr;
        trimHalfSpace(mA, -tA, tipCutA, 0.0, chErr);
        trimHalfSpace(mB, -tB, tipCutB, 0.0, chErr);
    }

    if (req.lighteningHoleDiaMm > 0.0) {
        const double sideA = (vA - vB).norm();
        const double sideB = (vB - v0).norm();
        const double sideC = (vA - v0).norm();
        const double perim = sideA + sideB + sideC;
        const double area = 0.5 * (vA - v0).cross(vB - v0).norm();
        const double inradius = (perim > 1e-6) ? (2.0 * area / perim) : 0.0;
        const double holeRadius = 0.5 * req.lighteningHoleDiaMm;
        if (holeRadius >= inradius - 1.5) {
            return fail(QStringLiteral("ERR_LIGHTENING_HOLE_TOO_LARGE"),
                        QStringLiteral("Lightening hole diameter (%1 mm) exceeds safe gusset web margin (max ~%2 mm).")
                            .arg(req.lighteningHoleDiaMm, 0, 'f', 1)
                            .arg(std::max(0.0, 2.0 * (inradius - 1.5)), 0, 'f', 1));
        }

        const Eigen::Vector3d incenter = (sideA * v0 + sideB * vA + sideC * vB) / perim;
        const Eigen::Vector3d cylStart = incenter - (0.5 * req.thicknessMm + 5.0) * nHat;
        TopoDS_Shape holeCyl, holed;
        QString holeErr;
        if (!detail::makeCylinderSolidSafe(cylStart, nHat, holeRadius, req.thicknessMm + 10.0, holeCyl, holeErr) ||
            !detail::runNonDestructiveCut(plate, holeCyl, kBoolFuzzyMm, holed, holeErr)) {
            return fail(QStringLiteral("ERR_GUSSET_HOLE_FAILED"), holeErr);
        }
        plate = holed;
    }

    if (!detail::validateOrFixSolid(plate)) {
        return fail(QStringLiteral("ERR_GUSSET_INVALID_BREP"),
                    QStringLiteral("Resulting corner gusset failed BRepCheck_Analyzer validation."));
    }

    res.success = true;
    res.gussetShape = plate;
    res.junctionPoint = pJ;
    res.planeNormal = nHat;
    res.dirA = tA;
    res.dirB = tB;
    res.cornerAngleDeg = std::acos(std::clamp(tA.dot(tB), -1.0, 1.0)) * kRadToDeg;
    res.message = QStringLiteral("Corner gusset built (%1 deg, leg=%2 mm, t=%3 mm, gap=%4 mm).")
        .arg(res.cornerAngleDeg, 0, 'f', 1)
        .arg(req.legLengthMm, 0, 'f', 1)
        .arg(req.thicknessMm, 0, 'f', 1)
        .arg(req.weldGapMm, 0, 'f', 2);
    return res;
}

TabAndSlotResult TabAndSlotBuilder::applyTabAndSlot(
    const TopoDS_Shape& plateShape,
    const TopoDS_Shape& receiverShape,
    const TabAndSlotRequest& req)
{
    TabAndSlotResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false;
        res.errorCode = code;
        res.message = msg;
        return res;
    };

    if (plateShape.IsNull() || receiverShape.IsNull()) {
        return fail(QStringLiteral("ERR_NULL_SHAPE"),
                    QStringLiteral("Both plate and receiver solids are required for Tab & Slot."));
    }
    if (!req.contactPoint.allFinite() || !req.tabProtrudeDir.allFinite() || !req.tabWidthDir.allFinite() ||
        req.tabProtrudeDir.norm() <= 1e-6 || req.tabWidthDir.norm() <= 1e-6) {
        return fail(QStringLiteral("ERR_INVALID_TAB_FRAME"),
                    QStringLiteral("Invalid contact point or tab orientation vectors."));
    }
    if (!std::isfinite(req.tabWidthMm) || req.tabWidthMm <= 1.0 ||
        !std::isfinite(req.tabDepthMm) || req.tabDepthMm <= 0.5 ||
        !std::isfinite(req.plateThicknessMm) || req.plateThicknessMm <= 0.5 ||
        !std::isfinite(req.fitClearanceMm) || req.fitClearanceMm < 0.0 || req.fitClearanceMm > 0.5) {
        return fail(QStringLiteral("ERR_INVALID_TAB_PARAMS"),
                    QStringLiteral("Tab dimensions or fitClearanceMm (must be in [0.0, 0.5] mm) are out of range."));
    }

    const Eigen::Vector3d pHat = req.tabProtrudeDir.normalized();
    const Eigen::Vector3d wProj = req.tabWidthDir - req.tabWidthDir.dot(pHat) * pHat;
    if (wProj.norm() <= 1e-6) {
        return fail(QStringLiteral("ERR_INVALID_TAB_FRAME"),
                    QStringLiteral("tabWidthDir cannot be parallel to tabProtrudeDir."));
    }
    const Eigen::Vector3d wHat = wProj.normalized();
    const Eigen::Vector3d tHat = pHat.cross(wHat).normalized();

    const double volPlateBefore = TubeSolidBuilder::computeSolidVolumeMm3(plateShape);
    const double volReceiverBefore = TubeSolidBuilder::computeSolidVolumeMm3(receiverShape);

    double distToPlate = 0.0;
    if (!computePointToShapeDist(req.contactPoint, plateShape, distToPlate)) distToPlate = 0.0;
    const double backEmbedMm = std::clamp(distToPlate + 1.5, 1.0, 15.0);

    const Eigen::Vector3d tabOrigin =
        req.contactPoint - backEmbedMm * pHat - 0.5 * req.tabWidthMm * wHat - 0.5 * req.plateThicknessMm * tHat;
    TopoDS_Shape tabBox, fusedPlate;
    QString err;
    if (!detail::makeOrientedBoxSolid(tabOrigin, pHat, tHat,
                                      backEmbedMm + req.tabDepthMm, req.tabWidthMm, req.plateThicknessMm,
                                      tabBox, err)) {
        return fail(QStringLiteral("ERR_TAB_SOLID_FAILED"), err);
    }
    if (!detail::runNonDestructiveFuse(plateShape, tabBox, kBoolFuzzyMm, fusedPlate, err) ||
        !detail::validateOrFixSolid(fusedPlate)) {
        return fail(QStringLiteral("ERR_TAB_FUSE_FAILED"),
                    err.isEmpty() ? QStringLiteral("Tabbed plate failed BRepCheck validation.") : err);
    }
    if (!(TubeSolidBuilder::computeSolidVolumeMm3(fusedPlate) > volPlateBefore + 1e-3)) {
        return fail(QStringLiteral("ERR_TAB_FUSE_NO_CHANGE"),
                    QStringLiteral("Tab fuse did not add volume to the plate solid."));
    }

    const double slotWidth = req.tabWidthMm + 2.0 * req.fitClearanceMm;
    const double slotThick = req.plateThicknessMm + 2.0 * req.fitClearanceMm;
    const Eigen::Vector3d slotOrigin =
        req.contactPoint - 2.0 * pHat - 0.5 * slotWidth * wHat - 0.5 * slotThick * tHat;
    TopoDS_Shape slotBox, slottedReceiver;
    if (!detail::makeOrientedBoxSolid(slotOrigin, pHat, tHat,
                                      req.tabDepthMm + 4.0, slotWidth, slotThick, slotBox, err)) {
        return fail(QStringLiteral("ERR_SLOT_SOLID_FAILED"), err);
    }
    if (!detail::runNonDestructiveCut(receiverShape, slotBox, kBoolFuzzyMm, slottedReceiver, err) ||
        !detail::validateOrFixSolid(slottedReceiver)) {
        return fail(QStringLiteral("ERR_SLOT_CUT_FAILED"),
                    err.isEmpty() ? QStringLiteral("Slotted receiver failed BRepCheck validation.") : err);
    }
    if (!(TubeSolidBuilder::computeSolidVolumeMm3(slottedReceiver) < volReceiverBefore - 1e-3)) {
        return fail(QStringLiteral("ERR_SLOT_CUT_NO_CHANGE"),
                    QStringLiteral("Slot cut did not remove material from the receiver solid."));
    }

    const double midDepth = 0.5 * req.tabDepthMm;
    double dWPos = 0.0, dWNeg = 0.0, dTPos = 0.0, dTNeg = 0.0;
    const bool okW =
        computePointToShapeDist(req.contactPoint + midDepth * pHat + 0.5 * req.tabWidthMm * wHat, slottedReceiver, dWPos) &&
        computePointToShapeDist(req.contactPoint + midDepth * pHat - 0.5 * req.tabWidthMm * wHat, slottedReceiver, dWNeg);
    const bool okT =
        computePointToShapeDist(req.contactPoint + midDepth * pHat + 0.5 * req.plateThicknessMm * tHat, slottedReceiver, dTPos) &&
        computePointToShapeDist(req.contactPoint + midDepth * pHat - 0.5 * req.plateThicknessMm * tHat, slottedReceiver, dTNeg);

    const Eigen::Vector3d tipOrigin =
        req.contactPoint + 0.05 * req.tabDepthMm * pHat - 0.5 * req.tabWidthMm * wHat - 0.5 * req.plateThicknessMm * tHat;
    TopoDS_Shape tabProtrusion;
    double tabToReceiverDist = 0.0;
    if (!detail::makeOrientedBoxSolid(tipOrigin, pHat, tHat,
                                      0.95 * req.tabDepthMm, req.tabWidthMm, req.plateThicknessMm,
                                      tabProtrusion, err) ||
        !computeShapeToShapeDist(tabProtrusion, slottedReceiver, tabToReceiverDist)) {
        return fail(QStringLiteral("ERR_CLEARANCE_CHECK_FAILED"),
                    QStringLiteral("Failed to verify BRepExtrema clearance between tab and slot."));
    }
    if (std::abs(tabToReceiverDist - req.fitClearanceMm) > 0.05) {
        return fail(QStringLiteral("ERR_TAB_SLOT_INTERFERENCE"),
                    QStringLiteral("Measured tab-to-slot clearance (%1 mm) deviates from target (%2 mm) by > 0.05 mm.")
                        .arg(tabToReceiverDist, 0, 'f', 3).arg(req.fitClearanceMm, 0, 'f', 3));
    }

    res.success = true;
    res.tabbedPlateShape = fusedPlate;
    res.slottedReceiverShape = slottedReceiver;
    res.tabToolShape = tabBox;
    res.slotToolShape = slotBox;
    res.measuredClearanceWidthMm = okW ? std::min(dWPos, dWNeg) : tabToReceiverDist;
    res.measuredClearanceThicknessMm = okT ? std::min(dTPos, dTNeg) : tabToReceiverDist;
    res.message = QStringLiteral("Tab & Slot applied (W=%1 mm, D=%2 mm, clearance=%3 mm).")
        .arg(req.tabWidthMm, 0, 'f', 1).arg(req.tabDepthMm, 0, 'f', 1).arg(tabToReceiverDist, 0, 'f', 3);
    return res;
}

MirrorTubeResult MirrorTubeOp::mirrorMember(
    const TubeFrameMember& src,
    const Geometry::Plane& mirrorPlane,
    int newId,
    const QString& newName)
{
    MirrorTubeResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false;
        res.errorCode = code;
        res.message = msg;
        return res;
    };

    const Eigen::Vector3d planeOrigin(
        mirrorPlane.origin().x(), mirrorPlane.origin().y(), mirrorPlane.origin().z());
    const Eigen::Vector3d planeNormalRaw(
        mirrorPlane.normal().x(), mirrorPlane.normal().y(), mirrorPlane.normal().z());
    if (!planeOrigin.allFinite() || !planeNormalRaw.allFinite() || planeNormalRaw.norm() <= 1e-9) {
        return fail(QStringLiteral("ERR_INVALID_MIRROR_PLANE"),
                    QStringLiteral("Mirror plane has invalid origin or degenerate normal."));
    }
    const Eigen::Vector3d nHat = planeNormalRaw.normalized();
    auto reflectPt = [&](const Eigen::Vector3d& p) -> Eigen::Vector3d {
        return p - 2.0 * (p - planeOrigin).dot(nHat) * nHat;
    };

    TubeFrameMember dst;
    dst.id = newId;
    dst.kind = src.kind;
    const QString resolvedName = newName.trimmed().isEmpty()
        ? (src.name() + QStringLiteral("_Mirror")) : newName.trimmed();

    QString buildErr;
    if (src.kind == TubeMemberKind::BentTube) {
        dst.bentSpec = src.bentSpec;
        dst.bentSpec.id = newId;
        dst.bentSpec.name = resolvedName;
        for (Eigen::Vector3d& pt : dst.bentSpec.piPoints) pt = reflectPt(pt);
        dst.bentValidation = BentTubeValidator::validate(dst.bentSpec);
        if (!dst.bentValidation.valid) {
            return fail(dst.bentValidation.errorCode.isEmpty()
                            ? QStringLiteral("ERR_MIRROR_INVALID_BENT")
                            : dst.bentValidation.errorCode,
                        dst.bentValidation.message);
        }
        if (!TubeSolidBuilder::buildBentTubeHollowSolid(dst.bentSpec, dst.bentValidation, dst.rawShape, buildErr, &dst.rawShapeHistory)) {
            return fail(QStringLiteral("ERR_MIRROR_SOLID_FAILED"), buildErr);
        }
    } else {
        dst.cutWeldSpec = src.cutWeldSpec;
        dst.cutWeldSpec.id = newId;
        dst.cutWeldSpec.name = resolvedName;
        dst.cutWeldSpec.startPoint = reflectPt(src.cutWeldSpec.startPoint);
        dst.cutWeldSpec.endPoint = reflectPt(src.cutWeldSpec.endPoint);
        // F2: Reflect box section reference up vector, flip LeftFlush <-> RightFlush, negate roll angle.
        if (src.cutWeldSpec.refUpHint.allFinite() && src.cutWeldSpec.refUpHint.norm() > 1e-6) {
            const Eigen::Vector3d rUp = src.cutWeldSpec.refUpHint - 2.0 * src.cutWeldSpec.refUpHint.dot(nHat) * nHat;
            dst.cutWeldSpec.refUpHint = (rUp.norm() > 1e-6) ? rUp.normalized() : Eigen::Vector3d::UnitZ();
        }
        if (src.cutWeldSpec.alignment == ProfileAlignment::LeftFlush) {
            dst.cutWeldSpec.alignment = ProfileAlignment::RightFlush;
        } else if (src.cutWeldSpec.alignment == ProfileAlignment::RightFlush) {
            dst.cutWeldSpec.alignment = ProfileAlignment::LeftFlush;
        }
        dst.cutWeldSpec.rotationDeg = -src.cutWeldSpec.rotationDeg;
        dst.bentValidation = BentTubeValidationReport{};
        if (!TubeSolidBuilder::buildCutWeldHollowSolid(dst.cutWeldSpec, dst.rawShape, buildErr, &dst.rawShapeHistory)) {
            return fail(QStringLiteral("ERR_MIRROR_SOLID_FAILED"), buildErr);
        }
    }

    try {
        if (dst.rawShape.IsNull() || BRepCheck_Analyzer(dst.rawShape).IsValid() != Standard_True) {
            return fail(QStringLiteral("ERR_MIRROR_INVALID_BREP"),
                        QStringLiteral("Mirrored tube solid failed BRepCheck_Analyzer."));
        }
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_EXCEPTION"),
                    QStringLiteral("OCCT mirror check error: %1").arg(ex.GetMessageString()));
    }

    if (!src.rawShape.IsNull()) {
        const double srcVol = TubeSolidBuilder::computeSolidVolumeMm3(src.rawShape);
        const double dstVol = TubeSolidBuilder::computeSolidVolumeMm3(dst.rawShape);
        if (srcVol > 1e-3 && std::abs(dstVol - srcVol) / srcVol > 1e-4) {
            return fail(QStringLiteral("ERR_MIRROR_VOLUME_MISMATCH"),
                        QStringLiteral("Mirrored solid volume diverged from source volume."));
        }
    }

    res.success = true;
    res.mirroredMember = std::move(dst);
    res.message = QStringLiteral("Mirrored '%1' to '%2'.").arg(src.name(), resolvedName);
    return res;
}

} // namespace TubeCAD::TubeCore
