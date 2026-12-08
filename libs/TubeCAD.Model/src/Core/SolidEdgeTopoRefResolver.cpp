// libs/TubeCAD.Model/src/Core/SolidEdgeTopoRefResolver.cpp
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <Eigen/Geometry>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Elips.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct EdgeSignatureV2 {
    TopoGeomKind geomKind = TopoGeomKind::Unknown;
    bool isClosedLoop = false;
    double curveRadius = 0.0;
    double length = 0.0;
    std::array<double, 3> centroid = {0.0, 0.0, 0.0};
    std::array<double, 3> invariantDir = {1.0, 0.0, 0.0};
};

bool computeEdgeSignatureV2(const TopoDS_Edge& edge, EdgeSignatureV2& out)
{
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return false;
    try {
        GProp_GProps props;
        BRepGProp::LinearProperties(edge, props);
        const double len = props.Mass();
        if (!std::isfinite(len) || len <= 1e-6) return false;

        const gp_Pnt c = props.CentreOfMass();
        out.centroid = {c.X(), c.Y(), c.Z()};
        out.length = len;

        BRepAdaptor_Curve crv(edge);
        const double u0 = crv.FirstParameter();
        const double u1 = crv.LastParameter();
        const gp_Pnt p0 = crv.Value(u0);
        const gp_Pnt p1 = crv.Value(u1);
        out.isClosedLoop = BRep_Tool::IsClosed(edge) || (p0.Distance(p1) <= 1e-5);

        switch (crv.GetType()) {
        case GeomAbs_Circle: {
            out.geomKind = TopoGeomKind::Circle;
            const gp_Circ circ = crv.Circle();
            const gp_Dir ax = circ.Axis().Direction();
            out.invariantDir = {ax.X(), ax.Y(), ax.Z()};
            out.curveRadius = circ.Radius();
            if (std::abs((u1 - u0) - 2.0 * kPi) <= 1e-3) {
                out.isClosedLoop = true;
                const gp_Pnt loc = circ.Location();
                out.centroid = {loc.X(), loc.Y(), loc.Z()};
            }
            return true;
        }
        case GeomAbs_Ellipse: {
            out.geomKind = TopoGeomKind::Ellipse;
            const gp_Elips el = crv.Ellipse();
            const gp_Dir ax = el.Axis().Direction();
            out.invariantDir = {ax.X(), ax.Y(), ax.Z()};
            out.curveRadius = el.MajorRadius();
            if (std::abs((u1 - u0) - 2.0 * kPi) <= 1e-3) {
                out.isClosedLoop = true;
                const gp_Pnt loc = el.Location();
                out.centroid = {loc.X(), loc.Y(), loc.Z()};
            }
            return true;
        }
        case GeomAbs_Line: {
            out.geomKind = TopoGeomKind::Line;
            const gp_Dir d = crv.Line().Direction();
            out.invariantDir = {d.X(), d.Y(), d.Z()};
            out.isClosedLoop = false;
            return true;
        }
        case GeomAbs_BSplineCurve:
        case GeomAbs_BezierCurve:
            out.geomKind = TopoGeomKind::BSplineCurve;
            break;
        default:
            out.geomKind = TopoGeomKind::OtherCurve;
            break;
        }

        if (out.isClosedLoop) {
            const gp_Pnt pa = crv.Value(u0 + (u1 - u0) / 3.0);
            const gp_Pnt pb = crv.Value(u0 + 2.0 * (u1 - u0) / 3.0);
            const gp_Vec nVec = gp_Vec(p0, pa).Crossed(gp_Vec(p0, pb));
            if (nVec.Magnitude() > 1e-7) {
                const gp_Dir nd(nVec);
                out.invariantDir = {nd.X(), nd.Y(), nd.Z()};
                return true;
            }
        }

        gp_Pnt pMid;
        gp_Vec d1;
        crv.D1(0.5 * (u0 + u1), pMid, d1);
        const double mag = d1.Magnitude();
        if (std::isfinite(mag) && mag > 1e-9) {
            out.invariantDir = {d1.X() / mag, d1.Y() / mag, d1.Z() / mag};
        } else {
            out.invariantDir = {1.0, 0.0, 0.0};
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool evalOutwardNormalOnFaceAtEdgeParam(
    const TopoDS_Edge& rawEdge,
    double uParam,
    const TopoDS_Face& orientedFace,
    Eigen::Vector3d& outNormal)
{
    try {
        const TopoDS_Face rawFace = TopoDS::Face(orientedFace.Oriented(TopAbs_FORWARD));
        BRepAdaptor_Surface surf(rawFace);
        if (surf.GetType() == GeomAbs_Plane) {
            gp_Dir n = surf.Plane().Axis().Direction();
            if (orientedFace.Orientation() == TopAbs_REVERSED) n.Reverse();
            outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
            return true;
        }
        BRepAdaptor_Curve2d pcurve(rawEdge, rawFace);
        const gp_Pnt2d uv = pcurve.Value(uParam);
        BRepLProp_SLProps slp(surf, uv.X(), uv.Y(), 1, 1e-6);
        if (!slp.IsNormalDefined()) return false;
        gp_Dir n = slp.Normal();
        if (orientedFace.Orientation() == TopAbs_REVERSED) n.Reverse();
        outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

DihedralConvexity classifyEdgeConvexityWithMap(
    const TopTools_IndexedDataMapOfShapeListOfShape& edgeFaceMap,
    const TopoDS_Edge& edge)
{
    if (edge.IsNull() || BRep_Tool::Degenerated(edge) || !edgeFaceMap.Contains(edge)) {
        return DihedralConvexity::Unknown;
    }
    try {
        const TopTools_ListOfShape& adj = edgeFaceMap.FindFromKey(edge);
        if (adj.Extent() < 2) return DihedralConvexity::Unknown;

        TopoDS_Face f1 = TopoDS::Face(adj.First());
        TopoDS_Face f2;
        for (TopTools_ListIteratorOfListOfShape it(adj); it.More(); it.Next()) {
            const TopoDS_Face cand = TopoDS::Face(it.Value());
            if (!cand.IsSame(f1)) { f2 = cand; break; }
        }
        if (f2.IsNull()) return DihedralConvexity::Smooth;

        const TopoDS_Edge rawEdge = TopoDS::Edge(edge.Oriented(TopAbs_FORWARD));
        BRepAdaptor_Curve rawCrv(rawEdge);
        const double uMid = 0.5 * (rawCrv.FirstParameter() + rawCrv.LastParameter());
        gp_Pnt pMid;
        gp_Vec rawD1;
        rawCrv.D1(uMid, pMid, rawD1);
        if (rawD1.Magnitude() <= 1e-9) return DihedralConvexity::Unknown;
        Eigen::Vector3d t1 = Eigen::Vector3d(rawD1.X(), rawD1.Y(), rawD1.Z()).normalized();

        bool foundCoEdge = false;
        for (TopExp_Explorer exp(f1, TopAbs_EDGE); exp.More(); exp.Next()) {
            if (exp.Current().IsSame(edge)) {
                if (exp.Current().Orientation() == TopAbs_REVERSED) t1 = -t1;
                foundCoEdge = true;
                break;
            }
        }
        if (!foundCoEdge) return DihedralConvexity::Unknown;

        Eigen::Vector3d n1, n2;
        if (!evalOutwardNormalOnFaceAtEdgeParam(rawEdge, uMid, f1, n1) ||
            !evalOutwardNormalOnFaceAtEdgeParam(rawEdge, uMid, f2, n2)) {
            return DihedralConvexity::Unknown;
        }

        if (n1.dot(n2) >= 0.9961947) return DihedralConvexity::Smooth;

        const double sinDihedral = n1.cross(n2).dot(t1);
        if (sinDihedral > 1e-4) return DihedralConvexity::Convex;
        if (sinDihedral < -1e-4) return DihedralConvexity::Concave;
        return (n1.cross(t1).dot(n2) < 0.0) ? DihedralConvexity::Convex : DihedralConvexity::Concave;
    } catch (const Standard_Failure&) {
        return DihedralConvexity::Unknown;
    }
}

bool extractCanonicalEdgeFacePair(
    const TopTools_IndexedDataMapOfShapeListOfShape& edgeFaceMap,
    const FeatureShapeHistory& history,
    const TopoDS_Edge& edge,
    SemanticFaceKey& outA,
    SemanticFaceKey& outB)
{
    if (!edgeFaceMap.Contains(edge)) return false;
    const TopTools_ListOfShape& adj = edgeFaceMap.FindFromKey(edge);
    if (adj.Extent() < 2) return false;

    const TopoDS_Face f1 = TopoDS::Face(adj.First());
    TopoDS_Face f2;
    for (TopTools_ListIteratorOfListOfShape it(adj); it.More(); it.Next()) {
        const TopoDS_Face cand = TopoDS::Face(it.Value());
        if (!cand.IsSame(f1)) { f2 = cand; break; }
    }
    if (f2.IsNull()) return false;

    SemanticFaceKey k1, k2;
    if (!history.findFaceKey(f1, k1) || !history.findFaceKey(f2, k2)) return false;
    if (k2 < k1) std::swap(k1, k2);
    outA = k1;
    outB = k2;
    return outA.isMeaningful() || outB.isMeaningful();
}

bool semanticKeyPairMatches(
    const SemanticFaceKey& candA, const SemanticFaceKey& candB,
    const SemanticFaceKey& refA, const SemanticFaceKey& refB)
{
    auto matchOne = [](const SemanticFaceKey& c, const SemanticFaceKey& r) {
        if (c.creatorFeatureId != r.creatorFeatureId || c.role != r.role ||
            c.instanceIndex != r.instanceIndex) return false;
        if (r.sketchEntityId >= 0) return c.sketchEntityId == r.sketchEntityId;
        return (r.profileIndex < 0 || c.profileIndex < 0 || c.profileIndex == r.profileIndex);
    };
    return (matchOne(candA, refA) && matchOne(candB, refB)) ||
           (matchOne(candA, refB) && matchOne(candB, refA));
}

double dist3Arr(const std::array<double, 3>& a, const std::array<double, 3>& b)
{
    const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

DihedralConvexity SolidEdgeSelector::classifyEdgeConvexity(
    const TopoDS_Shape& ownerShape,
    const TopoDS_Edge& edge)
{
    if (ownerShape.IsNull() || edge.IsNull()) return DihedralConvexity::Unknown;
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
    TopExp::MapShapesAndAncestors(ownerShape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);
    return classifyEdgeConvexityWithMap(edgeFaceMap, edge);
}

TopoRef SolidEdgeSelector::captureEdgeRef(
    int bodyId, int creatorFeatureId, const TopoDS_Edge& edge)
{
    return captureEdgeRef(bodyId, creatorFeatureId, edge, TopoDS_Shape(), nullptr);
}

TopoRef SolidEdgeSelector::captureEdgeRef(
    int bodyId,
    int creatorFeatureId,
    const TopoDS_Edge& edge,
    const TopoDS_Shape& ownerShape,
    const FeatureShapeHistory* history)
{
    TopoRef ref;
    EdgeSignatureV2 sig;
    if (!computeEdgeSignatureV2(edge, sig)) return ref;

    ref.schemaVer = 2;
    ref.bodyId = bodyId;
    ref.creatorFeatureId = std::max(0, creatorFeatureId);
    ref.role = TopoRole::GenericEdge;
    ref.geomKind = sig.geomKind;
    ref.isClosedLoop = sig.isClosedLoop;
    ref.curveRadius = sig.curveRadius;
    ref.centroid = sig.centroid;
    ref.normal = sig.invariantDir;
    ref.areaOrLength = sig.length;

    if (!ownerShape.IsNull()) {
        if (TopoRefResolver::computeNormalizedBBoxCoords(ownerShape, ref.centroid, ref.bboxNormalizedCentroid)) {
            ref.hasBboxNormalized = true;
        }
        if (ownerShape.ShapeType() == TopAbs_WIRE) {
            TopTools_IndexedMapOfShape wireEdges;
            TopExp::MapShapes(ownerShape, TopAbs_EDGE, wireEdges);
            const int idx = wireEdges.FindIndex(edge);
            if (idx >= 1) ref.localEdgeIndex = idx;
        }
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
        TopExp::MapShapesAndAncestors(ownerShape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);
        ref.convexity = classifyEdgeConvexityWithMap(edgeFaceMap, edge);
        if (history != nullptr) {
            extractCanonicalEdgeFacePair(edgeFaceMap, *history, edge, ref.adjFaceA, ref.adjFaceB);
        }
    }
    return ref;
}

void SolidEdgeSelector::enrichEdgeRefFromShape(
    TopoRef& ref,
    const TopoDS_Shape& ownerShape,
    const FeatureShapeHistory* history)
{
    if (ownerShape.IsNull() || !ref.isValidRef()) return;
    if (ref.hasBboxNormalized && (history == nullptr || ref.adjFaceA.isMeaningful())) return;

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(ownerShape, TopAbs_EDGE, edgeMap);
    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge cand = TopoDS::Edge(edgeMap(i));
        EdgeSignatureV2 sig;
        if (!computeEdgeSignatureV2(cand, sig)) continue;
        if (dist3Arr(sig.centroid, ref.centroid) <= 1e-3 &&
            std::abs(sig.length - ref.areaOrLength) <= 1e-2) {
            const TopoRef enriched = captureEdgeRef(ref.bodyId, ref.creatorFeatureId, cand, ownerShape, history);
            if (enriched.isValidRef()) ref = enriched;
            return;
        }
    }
}

TopoResolveResult SolidEdgeSelector::resolveEdge(
    const TopoRef& ref,
    const TopoDS_Shape& currentShape,
    const FeatureShapeHistory* history)
{
    TopoResolveResult out;
    if (!ref.isValidRef() || currentShape.IsNull()) {
        out.diagnostic = QStringLiteral("Invalid edge reference or empty target solid.");
        return out;
    }

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(currentShape, TopAbs_EDGE, edgeMap);
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
    TopExp::MapShapesAndAncestors(currentShape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);

    const Eigen::Vector3d refC(ref.centroid[0], ref.centroid[1], ref.centroid[2]);
    Eigen::Vector3d refU(ref.normal[0], ref.normal[1], ref.normal[2]);
    if (refU.norm() > 1e-9) refU.normalize();
    const double refLen = std::max(0.1, ref.areaOrLength);

    // === Tier 1 & Tier 2: BRepTools_History Removal + Semantic Face-Pair Provenance ===
    if (history != nullptr && ref.bodyId < 0 && !history->recordedCreatorIds().empty() &&
        !history->hasCreatorProvenance(ref.creatorFeatureId)) {
        out.state = TopoRefState::StaleMissingRef;
        out.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced tube member does not match target tube history.");
        return out;
    }
    const bool hasEdgeProvenance = (history != nullptr) &&
        (ref.adjFaceA.isMeaningful() || ref.adjFaceB.isMeaningful());
    if (currentShape.ShapeType() == TopAbs_WIRE && history != nullptr &&
        ref.role == TopoRole::GenericEdge && ref.localEdgeIndex >= 1 &&
        ref.localEdgeIndex <= edgeMap.Extent() &&
        history->hasCreatorProvenance(ref.creatorFeatureId)) {
        out.state = TopoRefState::Valid;
        out.shape = TopoDS::Edge(edgeMap(ref.localEdgeIndex));
        return out;
    }
    if (hasEdgeProvenance) {
        const auto faceKeyGone = [&](const SemanticFaceKey& fk) {
            if (!fk.isMeaningful()) return false;
            if (history->wasFaceKeyRemoved(fk)) return true;
            return history->hasCreatorProvenance(fk.creatorFeatureId) &&
                   history->findFacesMatching(currentShape, fk).empty();
        };
        if (faceKeyGone(ref.adjFaceA) || faceKeyGone(ref.adjFaceB)) {
            out.state = TopoRefState::StaleMissingRef;
            out.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Adjacent parent face of referenced 3D edge was deleted.");
            return out;
        }

        const bool hasUniqueEdgeProvenance =
            (ref.adjFaceA.sketchEntityId >= 0 && ref.adjFaceB.sketchEntityId >= 0);
        bool sawRawPairMatch = false;
        struct SemCand { TopoDS_Edge edge; double score; };
        std::vector<SemCand> semCands;
        for (int i = 1; i <= edgeMap.Extent(); ++i) {
            const TopoDS_Edge cand = TopoDS::Edge(edgeMap(i));
            SemanticFaceKey ka, kb;
            if (!extractCanonicalEdgeFacePair(edgeFaceMap, *history, cand, ka, kb)) continue;
            if (!semanticKeyPairMatches(ka, kb, ref.adjFaceA, ref.adjFaceB)) continue;
            sawRawPairMatch = true;

            EdgeSignatureV2 sig;
            if (!computeEdgeSignatureV2(cand, sig)) continue;
            if (ref.geomKind != TopoGeomKind::Unknown && sig.geomKind != ref.geomKind) continue;

            double posErr = (Eigen::Vector3d(sig.centroid[0], sig.centroid[1], sig.centroid[2]) - refC).norm() /
                            std::max(10.0, refLen);
            if (ref.hasBboxNormalized) {
                std::array<double, 3> candNorm = {0.5, 0.5, 0.5};
                if (TopoRefResolver::computeNormalizedBBoxCoords(currentShape, sig.centroid, candNorm)) {
                    posErr = std::min(posErr, dist3Arr(candNorm, ref.bboxNormalizedCentroid) * 2.0);
                }
            }
            const Eigen::Vector3d candU(sig.invariantDir[0], sig.invariantDir[1], sig.invariantDir[2]);
            const double align = std::abs(candU.dot(refU));
            const double radLogErr = (ref.curveRadius > 1e-6 && sig.curveRadius > 1e-6)
                ? std::abs(std::log(sig.curveRadius / ref.curveRadius))
                : 0.0;
            if (!hasUniqueEdgeProvenance) {
                if (!std::isfinite(align) || align < 0.85) continue;
                if (ref.convexity != DihedralConvexity::Unknown) {
                    const DihedralConvexity candConv = classifyEdgeConvexityWithMap(edgeFaceMap, cand);
                    if (candConv != DihedralConvexity::Unknown && candConv != ref.convexity) continue;
                }
                if (posErr > 0.50) continue;
            }
            semCands.push_back({cand, posErr + 0.5 * (1.0 - align) + 0.5 * radLogErr});
        }

        if (!semCands.empty()) {
            std::sort(semCands.begin(), semCands.end(),
                      [](const SemCand& a, const SemCand& b) { return a.score < b.score; });
            if (semCands.size() >= 2 && std::abs(semCands[1].score - semCands[0].score) <= 1e-4) {
                out.state = TopoRefState::Ambiguous;
                out.shape = semCands[0].edge;
                out.diagnostic = QStringLiteral("WARN_AMBIGUOUS_TOPOREF: Multiple edges match adjacent-face provenance equally.");
                return out;
            }
            out.state = TopoRefState::Valid;
            out.shape = semCands[0].edge;
            return out;
        }

        if (sawRawPairMatch ||
            (history->hasCreatorProvenance(ref.adjFaceA.creatorFeatureId) &&
             history->hasCreatorProvenance(ref.adjFaceB.creatorFeatureId))) {
            out.state = TopoRefState::StaleMissingRef;
            out.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced face-pair intersection edge no longer exists.");
            return out;
        }
    }

    // === Tier 3: BRepNet Invariant Geometric Fallback (Axis/Tangent + Convexity + Normalized BBox) ===
    struct ScoredEdge { TopoDS_Edge edge; double score; };
    std::vector<ScoredEdge> candidates;

    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge cand = TopoDS::Edge(edgeMap(i));
        EdgeSignatureV2 sig;
        if (!computeEdgeSignatureV2(cand, sig)) continue;

        if (ref.geomKind != TopoGeomKind::Unknown && sig.geomKind != ref.geomKind) continue;
        if (ref.geomKind != TopoGeomKind::Unknown && sig.isClosedLoop != ref.isClosedLoop) continue;

        double radLogErr = 0.0;
        if (ref.curveRadius > 1e-6 && sig.curveRadius > 1e-6) {
            radLogErr = std::abs(std::log(sig.curveRadius / ref.curveRadius));
            if (radLogErr > std::log(2.5)) continue;
        }

        if (ref.convexity != DihedralConvexity::Unknown) {
            const DihedralConvexity candConv = classifyEdgeConvexityWithMap(edgeFaceMap, cand);
            if (candConv != DihedralConvexity::Unknown && candConv != ref.convexity) continue;
        }

        const Eigen::Vector3d candC(sig.centroid[0], sig.centroid[1], sig.centroid[2]);
        const Eigen::Vector3d candU(sig.invariantDir[0], sig.invariantDir[1], sig.invariantDir[2]);
        const double align = std::abs(candU.dot(refU));
        if (align < 0.85) continue;

        const double worldDist = (candC - refC).norm();
        const double maxWorldDist = std::max(15.0, 0.75 * refLen);
        const double lenRel = std::abs(sig.length - refLen) / refLen;

        bool matchedViaNormBBox = false;
        double normDist = 1e9;
        if (ref.hasBboxNormalized) {
            std::array<double, 3> candNorm = {0.5, 0.5, 0.5};
            if (TopoRefResolver::computeNormalizedBBoxCoords(currentShape, sig.centroid, candNorm)) {
                normDist = dist3Arr(candNorm, ref.bboxNormalizedCentroid);
                if (normDist <= 0.30) matchedViaNormBBox = true;
            }
        }

        if (!matchedViaNormBBox) {
            if (worldDist > maxWorldDist || lenRel > 0.85) continue;
        } else {
            if (std::abs(std::log(std::max(1e-6, sig.length) / refLen)) > std::log(12.0)) continue;
        }

        const double posScore = (matchedViaNormBBox
            ? std::min(worldDist + 10.0 * lenRel,
                       normDist * 35.0 + 3.0 * std::abs(std::log(std::max(1e-6, sig.length) / refLen)))
            : (worldDist + 10.0 * lenRel)) + 6.0 * radLogErr;
        candidates.push_back({cand, posScore + 15.0 * (1.0 - align)});
    }

    if (candidates.empty()) {
        out.state = TopoRefState::StaleMissingRef;
        out.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced 3D edge no longer exists.");
        return out;
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const ScoredEdge& a, const ScoredEdge& b) { return a.score < b.score; });

    if (candidates.size() >= 2 && std::abs(candidates[1].score - candidates[0].score) <= 1e-4) {
        out.state = TopoRefState::Ambiguous;
        out.shape = candidates[0].edge;
        out.diagnostic = QStringLiteral("WARN_AMBIGUOUS_TOPOREF: Multiple 3D edges match geometric signature equally.");
        return out;
    }

    out.state = TopoRefState::Valid;
    out.shape = candidates[0].edge;
    return out;
}

} // namespace TubeCAD::Model
