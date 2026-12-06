// libs/TubeCAD.TubeCore/src/TubeFeatureHistory.cpp
// Layer 2 Tier 1/2 TopoRef v2 provenance builder & BRepTools_History propagator for TubeFrameMember (ZERO VTK/QtGui).
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::TubeCore {

namespace {

constexpr int kEntStartCap = 1;
constexpr int kEntEndCap = 2;
constexpr int kEntOuterBase = 100;
constexpr int kEntInnerBase = 200;
constexpr int kEntBendOuterBase = 300;
constexpr int kEntBendInnerBase = 400;
constexpr int kEntNotchCutBase = 5000;

Eigen::Vector3d faceCentroid(const TopoDS_Face& face)
{
    GProp_GProps sp;
    BRepGProp::SurfaceProperties(face, sp);
    const gp_Pnt c = sp.CentreOfMass();
    return Eigen::Vector3d(c.X(), c.Y(), c.Z());
}

bool evalFaceMidPointAndOutwardNormal(const TopoDS_Face& face,
                                      Eigen::Vector3d& outPt,
                                      Eigen::Vector3d& outNormal)
{
    try {
        BRepAdaptor_Surface surf(face);
        const double uMid = 0.5 * (surf.FirstUParameter() + surf.LastUParameter());
        const double vMid = 0.5 * (surf.FirstVParameter() + surf.LastVParameter());
        BRepLProp_SLProps slp(surf, uMid, vMid, 1, 1e-6);
        if (!slp.IsNormalDefined()) return false;
        const gp_Pnt p = slp.Value();
        gp_Dir n = slp.Normal();
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        outPt = Eigen::Vector3d(p.X(), p.Y(), p.Z());
        outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
        return outPt.allFinite() && outNormal.allFinite();
    } catch (const Standard_Failure&) {
        return false;
    }
}

double distToSegment(const Eigen::Vector3d& p,
                     const Eigen::Vector3d& a,
                     const Eigen::Vector3d& b,
                     Eigen::Vector3d* outClosest = nullptr) noexcept
{
    const Eigen::Vector3d ab = b - a;
    const double lenSq = ab.squaredNorm();
    const double t = (lenSq > 1e-18) ? std::clamp((p - a).dot(ab) / lenSq, 0.0, 1.0) : 0.0;
    const Eigen::Vector3d q = a + t * ab;
    if (outClosest) *outClosest = q;
    return (p - q).norm();
}

double distToBendArc(const Eigen::Vector3d& p,
                     const BendSegmentGeometry& arc,
                     Eigen::Vector3d* outClosest = nullptr) noexcept
{
    const Eigen::Vector3d n = (arc.arcNormal.norm() > 1e-9)
        ? Eigen::Vector3d(arc.arcNormal.normalized())
        : Eigen::Vector3d::UnitZ();
    const Eigen::Vector3d v = p - arc.arcCenter;
    const Eigen::Vector3d vPl = v - v.dot(n) * n;
    const double rPl = vPl.norm();
    const Eigen::Vector3d uIn = (arc.pTangentIn - arc.arcCenter).normalized();
    const Eigen::Vector3d uMid = (arc.pArcMid - arc.arcCenter).normalized();
    if (rPl > 1e-9 && (vPl / rPl).dot(uMid) >= uIn.dot(uMid) - 1e-6) {
        const Eigen::Vector3d q = arc.arcCenter + arc.radiusMm * (vPl / rPl);
        if (outClosest) *outClosest = q;
        return (p - q).norm();
    }
    const double dIn = (p - arc.pTangentIn).norm();
    const double dOut = (p - arc.pTangentOut).norm();
    if (dIn <= dOut) {
        if (outClosest) *outClosest = arc.pTangentIn;
        return dIn;
    }
    if (outClosest) *outClosest = arc.pTangentOut;
    return dOut;
}

bool isCylinderInwardBore(const TopoDS_Face& face, const gp_Cylinder& cyl)
{
    Eigen::Vector3d pMid, nOut;
    if (evalFaceMidPointAndOutwardNormal(face, pMid, nOut)) {
        const gp_Pnt loc = cyl.Location();
        const gp_Dir ax = cyl.Axis().Direction();
        const Eigen::Vector3d o(loc.X(), loc.Y(), loc.Z());
        const Eigen::Vector3d d(ax.X(), ax.Y(), ax.Z());
        const Eigen::Vector3d rel = pMid - o;
        const Eigen::Vector3d radial = rel - rel.dot(d) * d;
        if (radial.norm() > 1e-6) {
            return nOut.dot(radial) < 0.0;
        }
    }
    const bool direct = cyl.Position().Direct();
    return direct ? (face.Orientation() == TopAbs_REVERSED)
                  : (face.Orientation() == TopAbs_FORWARD);
}

double distToMemberCenterline(const Eigen::Vector3d& p, const TubeFrameMember& m) noexcept
{
    if (m.kind == TubeMemberKind::CutWeldMember) {
        return distToSegment(p, m.cutWeldSpec.startPoint, m.cutWeldSpec.endPoint);
    }
    double best = std::numeric_limits<double>::infinity();
    for (const auto& s : m.bentValidation.straightSegments) {
        best = std::min(best, distToSegment(p, s.pStart, s.pEnd));
    }
    for (const auto& a : m.bentValidation.bendArcs) {
        best = std::min(best, distToBendArc(p, a));
    }
    return best;
}

Model::SemanticFaceKey makeDeserializedNotchKey(int creatorId,
                                                const TubeFrameMember* selfMember,
                                                const TopoDS_Face& face,
                                                const TubeFrameAssembly* assembly)
{
    if (selfMember != nullptr && assembly != nullptr) {
        const Eigen::Vector3d c = faceCentroid(face);
        int bestHeaderId = -1;
        double bestErr = std::numeric_limits<double>::infinity();
        for (const auto& other : assembly->members()) {
            if (other.id == selfMember->id) continue;
            const double d = distToMemberCenterline(c, other);
            const double rHdr = other.outerRadiusMm();
            const double maxReach = rHdr + selfMember->wallThicknessMm() + 12.0;
            if (d <= maxReach) {
                const double err = std::abs(d - rHdr);
                if (err < bestErr) {
                    bestErr = err;
                    bestHeaderId = other.id;
                }
            }
        }
        if (bestHeaderId > 0) {
            return {creatorId, Model::TopoRole::TubeNotchCut, bestHeaderId, kEntNotchCutBase + bestHeaderId, 0};
        }
    }
    return {creatorId, Model::TopoRole::TubeNotchCut, -1, -1, 0};
}

void classifyHollowStraightFaces(int creatorId,
                                 const Eigen::Vector3d& startPt,
                                 const Eigen::Vector3d& endPt,
                                 double rOut,
                                 double rIn,
                                 const TopoDS_Shape& shape,
                                 bool tagUnknownAsNotchCut,
                                 Model::FeatureShapeHistory& outHistory,
                                 const TubeFrameMember* selfMember = nullptr,
                                 const TubeFrameAssembly* assembly = nullptr)
{
    const Eigen::Vector3d delta = endPt - startPt;
    const double len = delta.norm();
    const Eigen::Vector3d axis = (len > 1e-9) ? Eigen::Vector3d(delta / len) : Eigen::Vector3d::UnitX();

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face face = TopoDS::Face(faceMap(i));
        if (face.IsNull()) continue;
        try {
            BRepAdaptor_Surface surf(face);
            const GeomAbs_SurfaceType st = surf.GetType();
            if (st == GeomAbs_Cylinder) {
                const gp_Cylinder cyl = surf.Cylinder();
                const gp_Dir ax = cyl.Axis().Direction();
                const Eigen::Vector3d cDir(ax.X(), ax.Y(), ax.Z());
                const bool axisAligned = std::abs(cDir.dot(axis)) >= 0.98;
                const double rad = cyl.Radius();
                const bool matchesOut = axisAligned && std::abs(rad - rOut) <= std::max(0.25, 0.25 * (rOut - rIn));
                const bool matchesIn = axisAligned && std::abs(rad - rIn) <= std::max(0.25, 0.25 * (rOut - rIn));
                if (matchesOut || matchesIn) {
                    const bool isInner = (matchesIn && !matchesOut)
                        ? true
                        : ((matchesOut && !matchesIn) ? false : isCylinderInwardBore(face, cyl));
                    outHistory.setFaceKey(face, {
                        creatorId,
                        isInner ? Model::TopoRole::TubeInnerWall : Model::TopoRole::TubeOuterWall,
                        0,
                        isInner ? kEntInnerBase : kEntOuterBase,
                        0
                    });
                    continue;
                }
            } else if (st == GeomAbs_Plane) {
                gp_Dir n = surf.Plane().Axis().Direction();
                if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                const Eigen::Vector3d nVec(n.X(), n.Y(), n.Z());
                const Eigen::Vector3d c = faceCentroid(face);
                if (nVec.dot(axis) <= -0.95 && std::abs((c - startPt).dot(axis)) <= 2.0) {
                    outHistory.setFaceKey(face, {creatorId, Model::TopoRole::TubeStartCap, 0, kEntStartCap, 0});
                    continue;
                }
                if (nVec.dot(axis) >= 0.95 && std::abs((c - endPt).dot(axis)) <= 2.0) {
                    outHistory.setFaceKey(face, {creatorId, Model::TopoRole::TubeEndCap, 0, kEntEndCap, 0});
                    continue;
                }
            }
            if (tagUnknownAsNotchCut) {
                outHistory.setFaceKey(face, makeDeserializedNotchKey(creatorId, selfMember, face, assembly));
            }
        } catch (const Standard_Failure&) {
        }
    }
}

void classifyHollowBentFaces(int creatorId,
                             const BentTubeSpec& spec,
                             const BentTubeValidationReport& report,
                             const TopoDS_Shape& shape,
                             bool tagUnknownAsNotchCut,
                             Model::FeatureShapeHistory& outHistory,
                             const TubeFrameMember* selfMember = nullptr,
                             const TubeFrameAssembly* assembly = nullptr)
{
    if (report.straightSegments.empty()) return;
    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    const double rMid = 0.5 * (rOut + rIn);
    const double rTol = std::max(0.4, 0.35 * spec.wallThicknessMm);

    const Eigen::Vector3d pStart = report.straightSegments.front().pStart;
    const Eigen::Vector3d dirStart = report.straightSegments.front().dir;
    const Eigen::Vector3d pEnd = report.straightSegments.back().pEnd;
    const Eigen::Vector3d dirEnd = report.straightSegments.back().dir;

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face face = TopoDS::Face(faceMap(i));
        if (face.IsNull()) continue;
        try {
            BRepAdaptor_Surface surf(face);
            const GeomAbs_SurfaceType st = surf.GetType();
            if (st == GeomAbs_Plane) {
                gp_Dir n = surf.Plane().Axis().Direction();
                if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                const Eigen::Vector3d nVec(n.X(), n.Y(), n.Z());
                const Eigen::Vector3d c = faceCentroid(face);
                if (nVec.dot(dirStart) <= -0.95 && (c - pStart).norm() <= rOut + 3.0) {
                    outHistory.setFaceKey(face, {creatorId, Model::TopoRole::TubeStartCap, 0, kEntStartCap, 0});
                    continue;
                }
                if (nVec.dot(dirEnd) >= 0.95 && (c - pEnd).norm() <= rOut + 3.0) {
                    outHistory.setFaceKey(face, {creatorId, Model::TopoRole::TubeEndCap, 0, kEntEndCap, 0});
                    continue;
                }
                if (tagUnknownAsNotchCut) {
                    outHistory.setFaceKey(face, makeDeserializedNotchKey(creatorId, selfMember, face, assembly));
                }
                continue;
            }

            Eigen::Vector3d samplePt, nOut;
            if (!evalFaceMidPointAndOutwardNormal(face, samplePt, nOut)) {
                samplePt = faceCentroid(face);
                nOut = Eigen::Vector3d::Zero();
            }

            int bestSegIdx = 0;
            bool bestIsArc = false;
            double bestCenterDist = std::numeric_limits<double>::infinity();
            Eigen::Vector3d bestCenterPt = samplePt;

            for (std::size_t k = 0; k < report.straightSegments.size(); ++k) {
                Eigen::Vector3d q;
                const double d = distToSegment(samplePt, report.straightSegments[k].pStart, report.straightSegments[k].pEnd, &q);
                if (d < bestCenterDist) {
                    bestCenterDist = d;
                    bestSegIdx = static_cast<int>(k);
                    bestIsArc = false;
                    bestCenterPt = q;
                }
            }
            for (std::size_t b = 0; b < report.bendArcs.size(); ++b) {
                Eigen::Vector3d q;
                const double d = distToBendArc(samplePt, report.bendArcs[b], &q);
                if (d < bestCenterDist) {
                    bestCenterDist = d;
                    bestSegIdx = static_cast<int>(b);
                    bestIsArc = true;
                    bestCenterPt = q;
                }
            }

            if (tagUnknownAsNotchCut &&
                std::abs(bestCenterDist - rOut) > rTol &&
                std::abs(bestCenterDist - rIn) > rTol) {
                outHistory.setFaceKey(face, makeDeserializedNotchKey(creatorId, selfMember, face, assembly));
                continue;
            }

            bool isInner = (bestCenterDist < rMid);
            if (st == GeomAbs_Cylinder) {
                const double rad = surf.Cylinder().Radius();
                isInner = (std::abs(rad - rIn) < std::abs(rad - rOut));
            } else if (nOut.squaredNorm() > 0.5) {
                const Eigen::Vector3d radial = samplePt - bestCenterPt;
                if (radial.norm() > 1e-4) {
                    isInner = (nOut.dot(radial) < 0.0);
                }
            }

            const Model::TopoRole role = bestIsArc
                ? (isInner ? Model::TopoRole::TubeBendInner : Model::TopoRole::TubeBendOuter)
                : (isInner ? Model::TopoRole::TubeInnerWall : Model::TopoRole::TubeOuterWall);
            const int entId = bestIsArc
                ? ((isInner ? kEntBendInnerBase : kEntBendOuterBase) + bestSegIdx)
                : ((isInner ? kEntInnerBase : kEntOuterBase) + bestSegIdx);
            outHistory.setFaceKey(face, {creatorId, role, bestSegIdx, entId, 0});
        } catch (const Standard_Failure&) {
        }
    }
}

} // namespace

void TubeFeatureHistory::recordCutWeldTubeProvenance(
    int memberId,
    const CutWeldMemberSpec& spec,
    const TopoDS_Shape& hollowSolid,
    const Handle(BRepTools_History)& cutHist,
    Model::FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    if (hollowSolid.IsNull()) return;
    const int creatorId = tubeCreatorFeatureId(memberId);
    outHistory.recordCreatorFeature(creatorId);
    if (!cutHist.IsNull()) {
        outHistory.setStepHistory(cutHist);
    }
    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    classifyHollowStraightFaces(
        creatorId, spec.startPoint, spec.endPoint, rOut, rIn, hollowSolid, false, outHistory);
}

void TubeFeatureHistory::recordBentTubeProvenance(
    int memberId,
    const BentTubeSpec& spec,
    const BentTubeValidationReport& report,
    const TopoDS_Shape& hollowSolid,
    const Handle(BRepTools_History)& cutHist,
    Model::FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    if (hollowSolid.IsNull()) return;
    const int creatorId = tubeCreatorFeatureId(memberId);
    outHistory.recordCreatorFeature(creatorId);
    if (!cutHist.IsNull()) {
        outHistory.setStepHistory(cutHist);
    }
    if (report.bendArcs.empty() && !report.straightSegments.empty()) {
        const double rOut = 0.5 * spec.outerDiameterMm;
        const double rIn = rOut - spec.wallThicknessMm;
        classifyHollowStraightFaces(
            creatorId,
            report.straightSegments.front().pStart,
            report.straightSegments.back().pEnd,
            rOut, rIn, hollowSolid, false, outHistory);
        return;
    }
    classifyHollowBentFaces(creatorId, spec, report, hollowSolid, false, outHistory);
}

void TubeFeatureHistory::propagateTubeNotchHistory(
    int branchId,
    int headerId,
    const TopoDS_Shape& beforeCopyShape,
    const Model::FeatureShapeHistory* beforeHistory,
    const TopoDS_Shape& copiedArgShape,
    const Handle(BRepTools_History)& notchStepHist,
    const TopoDS_Shape& keptSolid,
    const TopoDS_Shape& finalCopiedSolid,
    Model::FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    if (keptSolid.IsNull() || finalCopiedSolid.IsNull()) return;

    const int creatorId = tubeCreatorFeatureId(branchId);
    Model::FeatureShapeHistory argHist;
    if (beforeHistory != nullptr && !beforeCopyShape.IsNull() && !copiedArgShape.IsNull()) {
        argHist.propagateAcrossCopy(beforeCopyShape, beforeHistory, copiedArgShape);
    }
    argHist.recordCreatorFeature(creatorId);

    Model::FeatureShapeHistory keptHist;
    keptHist.propagateFromParent(
        copiedArgShape,
        &argHist,
        notchStepHist,
        keptSolid,
        creatorId,
        Model::TopoRole::TubeNotchCut,
        headerId);

    // Assign deterministic semantic entity ID to newly generated TubeNotchCut faces for Tier 2 survival.
    TopTools_IndexedMapOfShape keptFaces;
    TopExp::MapShapes(keptSolid, TopAbs_FACE, keptFaces);
    for (int i = 1; i <= keptFaces.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(keptFaces(i));
        Model::SemanticFaceKey fk;
        if (keptHist.findFaceKey(f, fk) &&
            fk.creatorFeatureId == creatorId &&
            fk.role == Model::TopoRole::TubeNotchCut &&
            fk.profileIndex == headerId &&
            fk.sketchEntityId < 0) {
            fk.sketchEntityId = kEntNotchCutBase + std::max(0, headerId);
            fk.instanceIndex = 0;
            keptHist.setFaceKey(f, fk);
        }
    }

    // Mark parent faces discarded when selectKeptSolid drops the cutoff scrap solid (Tier 1 removal).
    if (!copiedArgShape.IsNull()) {
        TopTools_IndexedMapOfShape parentFaces;
        TopExp::MapShapes(copiedArgShape, TopAbs_FACE, parentFaces);
        for (int i = 1; i <= parentFaces.Extent(); ++i) {
            Model::SemanticFaceKey pk;
            if (argHist.findFaceKey(TopoDS::Face(parentFaces(i)), pk) &&
                pk.isMeaningful() &&
                keptHist.findFacesMatching(keptSolid, pk).empty()) {
                keptHist.markFaceKeyRemoved(pk);
            }
        }
    }

    outHistory.propagateAcrossCopy(keptSolid, &keptHist, finalCopiedSolid);
}

void TubeFeatureHistory::classifyDeserializedNotchedTube(
    const TubeFrameMember& member,
    const TopoDS_Shape& notchedShape,
    Model::FeatureShapeHistory& outHistory,
    const TubeFrameAssembly* assembly)
{
    outHistory.clear();
    if (notchedShape.IsNull()) return;
    const int creatorId = tubeCreatorFeatureId(member.id);
    outHistory.recordCreatorFeature(creatorId);

    if (member.kind == TubeMemberKind::CutWeldMember) {
        const double rOut = member.outerRadiusMm();
        const double rIn = member.innerRadiusMm();
        classifyHollowStraightFaces(
            creatorId,
            member.cutWeldSpec.startPoint,
            member.cutWeldSpec.endPoint,
            rOut, rIn, notchedShape, true, outHistory, &member, assembly);
    } else if (!member.bentValidation.straightSegments.empty()) {
        classifyHollowBentFaces(creatorId, member.bentSpec, member.bentValidation, notchedShape, true, outHistory, &member, assembly);
    }
}

} // namespace TubeCAD::TubeCore
