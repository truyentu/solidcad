// libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include "TubeNotchRadialMath.h"

#include <BOPAlgo_Splitter.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::TubeCore {

namespace {

Eigen::Vector3d computeCenterOfMass(const TopoDS_Shape& shape)
{
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const gp_Pnt com = props.CentreOfMass();
        return Eigen::Vector3d(com.X(), com.Y(), com.Z());
    } catch (const Standard_Failure&) {
        return Eigen::Vector3d::Zero();
    }
}

TopoDS_Shape copyShapeClean(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    try {
        BRepBuilderAPI_Copy copier(shape, Standard_True);
        return (copier.IsDone() && !copier.Shape().IsNull()) ? copier.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) {
        return TopoDS_Shape();
    }
}

bool validateOrFixNotchedSolid(TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    try {
        if (BRepCheck_Analyzer(shape).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(shape) > 1e-6) {
            return true;
        }
        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(1e-4);
        fixer.SetMaxTolerance(1e-2);
        fixer.Perform();
        TopoDS_Shape fixed = fixer.Shape();
        if (fixed.IsNull()) return false;
        if (fixed.ShapeType() != TopAbs_SOLID) {
            TopExp_Explorer exp(fixed, TopAbs_SOLID);
            if (!exp.More()) return false;
            fixed = exp.Current();
        }
        if (BRepCheck_Analyzer(fixed).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(fixed) > 1e-6) {
            shape = fixed;
            return true;
        }
    } catch (const Standard_Failure&) {
        return false;
    }
    return false;
}

TopoDS_Shape selectKeptSolid(
    const TopoDS_Shape& shape,
    const detail::BranchCopeFrame& frame,
    double headerRadiusMm,
    int* outSolidCount = nullptr)
{
    std::vector<TopoDS_Solid> solids;
    try {
        for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
            const TopoDS_Solid cand = TopoDS::Solid(exp.Current());
            if (TubeSolidBuilder::computeSolidVolumeMm3(cand) > 1e-4) solids.push_back(cand);
        }
    } catch (const Standard_Failure&) {
        if (outSolidCount) *outSolidCount = 0;
        return TopoDS_Shape();
    }
    if (outSolidCount) *outSolidCount = static_cast<int>(solids.size());
    if (solids.empty()) return TopoDS_Shape();
    if (solids.size() == 1) return solids.front();

    // Probe inside wall on kept side: behind cut zone for long tubes, or trunk end for short oblique braces.
    const double sinAlpha = std::max(0.2, std::sin(frame.intersectionAngleRad));
    const double backOffset = (headerRadiusMm + frame.rOuter) / sinAlpha + 20.0;
    const double sProbe = (frame.sJunction > backOffset + 5.0)
        ? (frame.sJunction - backOffset)
        : std::min(5.0, 0.15 * std::max(0.0, frame.sJunction));
    const double rMidWall = 0.5 * (frame.rInner + frame.rOuter);
    const Eigen::Vector3d probePt = frame.origin + sProbe * frame.aHat + rMidWall * frame.uHat;

    TopoDS_Shape probeVertex;
    try {
        probeVertex = BRepBuilderAPI_MakeVertex(gp_Pnt(probePt.x(), probePt.y(), probePt.z())).Shape();
    } catch (const Standard_Failure&) {
        probeVertex.Nullify();
    }

    TopoDS_Solid best = solids.front();
    double bestDist = std::numeric_limits<double>::infinity();
    double bestVol = -1.0;
    for (const TopoDS_Solid& cand : solids) {
        double dist = std::numeric_limits<double>::infinity();
        if (!probeVertex.IsNull()) {
            try {
                BRepExtrema_DistShapeShape extrema(probeVertex, cand);
                if (extrema.IsDone()) dist = extrema.Value();
            } catch (const Standard_Failure&) {
                dist = (computeCenterOfMass(cand) - probePt).norm();
            }
        } else {
            dist = (computeCenterOfMass(cand) - probePt).norm();
        }
        const double vol = TubeSolidBuilder::computeSolidVolumeMm3(cand);
        if (dist + 1e-2 < bestDist || (std::abs(dist - bestDist) <= 1e-2 && vol > bestVol)) {
            bestDist = dist;
            bestVol = vol;
            best = cand;
        }
    }
    return best;
}

bool runNonDestructiveCut(
    const TopoDS_Shape& target,
    const TopoDS_Shape& tool,
    double fuzzyValue,
    TopoDS_Shape& outShape,
    QString& err,
    TopoDS_Shape* outCopiedTarget = nullptr,
    Handle(BRepTools_History)* outHist = nullptr)
{
    try {
        BRepBuilderAPI_Copy targetCopy(target, Standard_True);
        BRepBuilderAPI_Copy toolCopy(tool, Standard_True);
        if (!targetCopy.IsDone() || !toolCopy.IsDone()) {
            err = QStringLiteral("Failed to copy operands for non-destructive cut.");
            return false;
        }
        TopTools_ListOfShape args, tools;
        args.Append(targetCopy.Shape());
        tools.Append(toolCopy.Shape());

        BRepAlgoAPI_Cut cut;
        cut.SetArguments(args);
        cut.SetTools(tools);
        cut.SetFuzzyValue(fuzzyValue);
        cut.SetNonDestructive(Standard_True);
        cut.Build();
        if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
            err = QStringLiteral("OCCT BRepAlgoAPI_Cut failed.");
            return false;
        }
        outShape = cut.Shape();
        if (outCopiedTarget) *outCopiedTarget = targetCopy.Shape();
        if (outHist) *outHist = cut.History();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT cut exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool buildMiterHalfSpaceBox(
    const TopoDS_Shape& branchShape,
    const Eigen::Vector3d& planePoint,
    const Eigen::Vector3d& discardNormal,
    TopoDS_Shape& outBox,
    QString& err)
{
    try {
        Bnd_Box bbox;
        BRepBndLib::Add(branchShape, bbox);
        double xMin = 0, yMin = 0, zMin = 0, xMax = 0, yMax = 0, zMax = 0;
        bbox.Get(xMin, yMin, zMin, xMax, yMax, zMax);
        const double diag = std::sqrt(
            (xMax - xMin) * (xMax - xMin) +
            (yMax - yMin) * (yMax - yMin) +
            (zMax - zMin) * (zMax - zMin));
        const double extent = std::max(500.0, 4.0 * diag);

        const Eigen::Vector3d nHat = discardNormal.normalized();
        const Eigen::Vector3d ref = (std::abs(nHat.z()) < 0.9)
            ? Eigen::Vector3d::UnitZ()
            : Eigen::Vector3d::UnitX();
        const Eigen::Vector3d uHat = (ref - ref.dot(nHat) * nHat).normalized();
        const Eigen::Vector3d vHat = nHat.cross(uHat).normalized();

        const Eigen::Vector3d boxOrigin = planePoint - 0.5 * extent * uHat - 0.5 * extent * vHat;
        const gp_Ax2 ax(
            gp_Pnt(boxOrigin.x(), boxOrigin.y(), boxOrigin.z()),
            gp_Dir(nHat.x(), nHat.y(), nHat.z()),
            gp_Dir(uHat.x(), uHat.y(), uHat.z()));

        BRepPrimAPI_MakeBox boxMaker(ax, extent, extent, extent);
        boxMaker.Build();
        if (!boxMaker.IsDone() || boxMaker.Shape().IsNull()) {
            err = QStringLiteral("Failed to build miter half-space box.");
            return false;
        }
        outBox = boxMaker.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT miter box exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

Eigen::Vector3d resolveHeaderTowardJunctionDir(
    const TubeFrameMember& header,
    const CenterlineJunctionInfo& junction,
    bool flipHeaderSide)
{
    bool foundSeg = false;
    Eigen::Vector3d segStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d segEnd = Eigen::Vector3d::Zero();
    if (header.kind == TubeMemberKind::CutWeldMember) {
        segStart = header.cutWeldSpec.startPoint;
        segEnd = header.cutWeldSpec.endPoint;
        foundSeg = true;
    } else if (!header.bentValidation.straightSegments.empty()) {
        for (const BendSegmentGeometry& seg : header.bentValidation.straightSegments) {
            if (!junction.segBIsArc && seg.segmentIndex == junction.segIndexB && seg.lengthMm > 1e-4) {
                segStart = seg.pStart;
                segEnd = seg.pEnd;
                foundSeg = true;
                break;
            }
        }
    }
    if (!foundSeg) {
        const double tNorm = junction.tangentB.norm();
        Eigen::Vector3d tB = (tNorm > 1e-9) ? Eigen::Vector3d(junction.tangentB / tNorm) : Eigen::Vector3d(0.0, 1.0, 0.0);
        if (junction.segBIsArc) {
            for (const BendSegmentGeometry& arc : header.bentValidation.bendArcs) {
                if (arc.segmentIndex == junction.segIndexB) {
                    const double dIn = (junction.pointOnB - arc.pTangentIn).norm();
                    const double dOut = (junction.pointOnB - arc.pTangentOut).norm();
                    if (dOut > dIn) tB = -tB;
                    break;
                }
            }
        }
        return flipHeaderSide ? -tB : tB;
    }
    const Eigen::Vector3d delta = segEnd - segStart;
    const double len = delta.norm();
    if (len <= 1e-6) return junction.tangentB.normalized();
    const Eigen::Vector3d dir = delta / len;
    const double proj = (junction.pointOnB - segStart).dot(dir);
    Eigen::Vector3d toward = (proj >= 0.5 * len) ? dir : -dir;
    if (flipHeaderSide) {
        const double otherSideLen = (proj >= 0.5 * len) ? (len - proj) : proj;
        if (otherSideLen > 0.5 * header.outerRadiusMm()) toward = -toward;
    }
    return toward;
}

} // namespace

std::vector<CenterlineJunctionInfo> TubeNotchEngine::findJunctions(
    const TubeFrameMember& memberA,
    const TubeFrameMember& memberB,
    double maxDistanceMm)
{
    return detail::findAllCenterlineJunctions(memberA, memberB, maxDistanceMm);
}

NotchResult TubeNotchEngine::applyNotch(
    const TubeFrameAssembly& assembly,
    const NotchRequest& request)
{
    NotchResult res;
    const TubeFrameMember* branch = assembly.member(request.branchId);
    const TubeFrameMember* header = assembly.member(request.headerId);
    if (!branch || !header || branch->id == header->id) {
        res.errorCode = QStringLiteral("ERR_INVALID_MEMBERS");
        res.diagnosticMessage = QStringLiteral("Valid distinct branch and header members are required.");
        return res;
    }
    return applyNotchToShape(*branch, branch->activeShape(), *header, request, &branch->activeShapeHistory());
}

NotchResult TubeNotchEngine::applyNotchToShape(
    const TubeFrameMember& branch,
    const TopoDS_Shape& branchCurrentShape,
    const TubeFrameMember& header,
    const NotchRequest& request,
    const Model::FeatureShapeHistory* branchHistory)
{
    const Model::FeatureShapeHistory* effBranchHist = branchHistory
        ? branchHistory
        : (branchCurrentShape.IsSame(branch.activeShape()) ? &branch.activeShapeHistory() : nullptr);
    NotchResult res;
    if (branchCurrentShape.IsNull()) {
        res.errorCode = QStringLiteral("ERR_INVALID_BRANCH_SHAPE");
        res.diagnosticMessage = QStringLiteral("Branch tube has no valid solid geometry.");
        return res;
    }
    if (!std::isfinite(request.weldGapMm) || request.weldGapMm < 0.0) {
        res.errorCode = QStringLiteral("ERR_INVALID_WELD_GAP");
        res.diagnosticMessage = QStringLiteral("Weld gap must be finite and non-negative.");
        return res;
    }

    const double rBranch = branch.boundingRadiusMm();
    const double rHeader = header.boundingRadiusMm();
    const double maxDist = rBranch + rHeader + request.weldGapMm - 1e-4;

    // Step 1: Fast Disjoint Guard (Spec 10 §4.2)
    const std::vector<CenterlineJunctionInfo> junctions =
        detail::findAllCenterlineJunctions(branch, header, maxDist);
    if (junctions.empty()) {
        res.errorCode = QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT");
        res.diagnosticMessage = QStringLiteral(
            "Centerline distance exceeds R_b + R_h + weldGap (%1 mm).").arg(maxDist, 0, 'f', 2);
        return res;
    }

    const CenterlineJunctionInfo* chosenJunction = &junctions.front();
    if (request.hasJunctionHint) {
        double bestDist = std::numeric_limits<double>::infinity();
        for (const CenterlineJunctionInfo& j : junctions) {
            const double d = (j.junctionPoint - request.junctionHint).norm();
            if (d < bestDist) {
                bestDist = d;
                chosenJunction = &j;
            }
        }
    } else if (request.hasPickPoint && junctions.size() > 1) {
        double bestDist = std::numeric_limits<double>::infinity();
        for (const CenterlineJunctionInfo& j : junctions) {
            const double d = (j.junctionPoint - request.pickPoint).norm();
            if (d < bestDist) {
                bestDist = d;
                chosenJunction = &j;
            }
        }
    }

    res.junctionPoint = chosenJunction->junctionPoint;
    res.intersectionAngleDeg = chosenJunction->intersectionAngleDeg;

    if (request.type == NotchType::Cope && chosenJunction->intersectionAngleDeg < 10.0) {
        res.errorCode = QStringLiteral("ERR_PARALLEL_TUBES");
        res.diagnosticMessage = QStringLiteral(
            "Intersection angle (%1 deg) is too shallow (< 10 deg) for a Cope notch.")
            .arg(chosenJunction->intersectionAngleDeg, 0, 'f', 1);
        return res;
    }

    const double volBefore = TubeSolidBuilder::computeSolidVolumeMm3(branchCurrentShape);
    const detail::BranchCopeFrame frame = detail::buildBranchCopeFrame(branch, *chosenJunction, request);
    const double fuzzy = std::min(1e-3, 1e-4 * std::min(rBranch, rHeader));

    // Step 3C: Miter Joint (Spec 10 §4.2 Step 4)
    if (request.type == NotchType::Miter) {
        const Eigen::Vector3d t1 = frame.aHat;
        const Eigen::Vector3d t2 = resolveHeaderTowardJunctionDir(header, *chosenJunction, request.flipKeepSide);
        Eigen::Vector3d bisector = t1 - t2;
        if (bisector.norm() <= 1e-6) bisector = t1;
        const Eigen::Vector3d nMiter = bisector.normalized();
        const Eigen::Vector3d planePoint = chosenJunction->junctionPoint - 0.5 * request.weldGapMm * nMiter;

        TopoDS_Shape miterBox;
        QString boxErr;
        if (!buildMiterHalfSpaceBox(branchCurrentShape, planePoint, nMiter, miterBox, boxErr)) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = boxErr;
            return res;
        }

        TopoDS_Shape cutResult, copiedArg;
        Handle(BRepTools_History) stepHist;
        QString cutErr;
        if (!runNonDestructiveCut(branchCurrentShape, miterBox, fuzzy, cutResult, cutErr, &copiedArg, &stepHist)) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = cutErr;
            return res;
        }

        TopoDS_Shape kept = selectKeptSolid(cutResult, frame, rHeader + request.weldGapMm);
        if (!validateOrFixNotchedSolid(kept) ||
            !(TubeSolidBuilder::computeSolidVolumeMm3(kept) < volBefore - 1e-3)) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = QStringLiteral("Miter cut produced invalid or uncut B-Rep solid.");
            return res;
        }

        res.notchedShape = copyShapeClean(kept);
        if (res.notchedShape.IsNull()) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = QStringLiteral("Failed to copy mitered solid.");
            return res;
        }
        TubeFeatureHistory::propagateTubeNotchHistory(
            branch.id, header.id, branchCurrentShape, effBranchHist, copiedArg, stepHist, kept, res.notchedShape, res.shapeHistory);
        res.success = true;
        res.diagnosticMessage = QStringLiteral("Miter joint applied at %1 deg.").arg(res.intersectionAngleDeg, 0, 'f', 1);
        return res;
    }

    // Step 2: Extended Header Cutter (Spec 10 §4.2 Step 2 + Stage B-4 D3 SHS/RHS Box OD Cope)
    const bool boxOdFallback = (branch.isBoxSection() || header.isBoxSection());
    const double cutterRadiusMm = header.outerRadiusMm() + request.weldGapMm;
    const double headerExtMm = std::max(15.0, 2.0 * rHeader);
    TopoDS_Shape extendedHeaderCutter;
    QString cutterErr;
    if (!TubeSolidBuilder::buildExtendedSolidCutter(header, cutterRadiusMm, headerExtMm, extendedHeaderCutter, cutterErr)) {
        res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
        res.diagnosticMessage = cutterErr;
        return res;
    }

    TopoDS_Shape rawNotched, copiedBranchArg;
    Handle(BRepTools_History) notchStepHist;
    std::vector<double> exactSafeS;

    if (request.wallMode == LaserWallMode::OuterDiameter || boxOdFallback) {
        // Step 3A: OuterDiameter direct non-destructive Boolean cut
        QString cutErr;
        if (!runNonDestructiveCut(branchCurrentShape, extendedHeaderCutter, fuzzy, rawNotched, cutErr, &copiedBranchArg, &notchStepHist)) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = cutErr;
            return res;
        }
    } else {
        // Step 3B: InnerDiameter 4-Axis Radial Laser Exact Cut
        const detail::RadialCutterBuildResult radial = detail::buildRadialLaserCutFace(
            frame, header, extendedHeaderCutter, cutterRadiusMm, headerExtMm);
        if (!radial.ok) {
            res.errorCode = (radial.error == QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"))
                ? radial.error
                : QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = radial.error;
            return res;
        }
        exactSafeS = radial.safeAxialSamples;

        try {
            BRepBuilderAPI_Copy branchCopy(branchCurrentShape, Standard_True);
            if (!branchCopy.IsDone() || branchCopy.Shape().IsNull()) {
                res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
                res.diagnosticMessage = QStringLiteral("Failed to copy branch solid for radial laser split.");
                return res;
            }
            copiedBranchArg = branchCopy.Shape();
            BOPAlgo_Splitter splitter;
            splitter.AddArgument(copiedBranchArg);
            splitter.AddTool(radial.cutFace);
            splitter.SetFuzzyValue(fuzzy);
            splitter.SetNonDestructive(Standard_True);
            splitter.SetToFillHistory(Standard_True);
            splitter.Perform();
            if (splitter.HasErrors() || splitter.Shape().IsNull()) {
                res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
                res.diagnosticMessage = QStringLiteral("OCCT BOPAlgo_Splitter failed on radial laser face.");
                return res;
            }
            rawNotched = splitter.Shape();
            notchStepHist = splitter.History();
        } catch (const Standard_Failure& ex) {
            res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
            res.diagnosticMessage = QStringLiteral("OCCT radial split exception: %1").arg(ex.GetMessageString());
            return res;
        }
    }

    // Step 4 & 5: Keep-Side Selection & BRepCheck Validation
    int solidCount = 0;
    TopoDS_Shape kept = selectKeptSolid(rawNotched, frame, cutterRadiusMm, &solidCount);
    if (request.flipKeepSide && solidCount < 2) {
        res.errorCode = QStringLiteral("ERR_NOTCH_CANNOT_FLIP_SINGLE_SOLID");
        res.diagnosticMessage = QStringLiteral("Cannot flip keep side because branch ends inside header (single solid).");
        return res;
    }
    if (!validateOrFixNotchedSolid(kept)) {
        res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
        res.diagnosticMessage = QStringLiteral("Notched branch failed BRepCheck_Analyzer validation.");
        return res;
    }
    const double volAfter = TubeSolidBuilder::computeSolidVolumeMm3(kept);
    if (!(volAfter < volBefore - 1e-3)) {
        res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
        res.diagnosticMessage = QStringLiteral("Notch Boolean did not remove material from branch tube.");
        return res;
    }

    res.notchedShape = copyShapeClean(kept);
    if (res.notchedShape.IsNull()) {
        res.errorCode = QStringLiteral("ERR_NOTCH_BOOLEAN_INVALID");
        res.diagnosticMessage = QStringLiteral("Failed to copy validated notched solid.");
        return res;
    }
    TubeFeatureHistory::propagateTubeNotchHistory(
        branch.id, header.id, branchCurrentShape, effBranchHist, copiedBranchArg, notchStepHist, kept, res.notchedShape, res.shapeHistory);
    const detail::NotchVerificationMetrics metrics = detail::measureNotchAccuracy(
        res.notchedShape, frame, header, extendedHeaderCutter,
        cutterRadiusMm, headerExtMm, request.wallMode, exactSafeS);
    res.minInnerWallPenetrationMm = metrics.maxInnerPenetrationMm;
    res.maxFitErrorMm = metrics.maxFitErrorMm;
    res.success = true;
    res.diagnosticMessage = boxOdFallback
        ? QStringLiteral("Box OD Cope applied at %1 deg (gap=%2 mm; Laser ID auto-switched for SHS/RHS).")
            .arg(res.intersectionAngleDeg, 0, 'f', 1).arg(request.weldGapMm, 0, 'f', 2)
        : QStringLiteral("%1 Cope applied at %2 deg (gap=%3 mm).")
            .arg(request.wallMode == LaserWallMode::InnerDiameter ? QStringLiteral("Laser ID") : QStringLiteral("OD"))
            .arg(res.intersectionAngleDeg, 0, 'f', 1)
            .arg(request.weldGapMm, 0, 'f', 2);
    return res;
}

} // namespace TubeCAD::TubeCore
