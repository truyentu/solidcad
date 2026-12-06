// libs/TubeCAD.Workspace/src/BRepTopologyEdgeBuilder.cpp
// Private Layer 2 helper: O(E) edge graph & TopoRef v2 extraction (ZERO VTK/QtGui).
#include "BRepTopologyEdgeBuilder.h"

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
#include <tuple>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr double kPi = 3.14159265358979323846;

long long qCoord(double v) noexcept
{
    return static_cast<long long>(std::llround(v * 100.0));
}

bool evalFaceOutwardNormalAtEdgeMid(const TopoDS_Edge& rawEdge,
                                    double uParam,
                                    const TopoDS_Face& orientedFace,
                                    Eigen::Vector3d& outN)
{
    try {
        const TopoDS_Face rawFace = TopoDS::Face(orientedFace.Oriented(TopAbs_FORWARD));
        BRepAdaptor_Surface surf(rawFace);
        if (surf.GetType() == GeomAbs_Plane) {
            gp_Dir n = surf.Plane().Axis().Direction();
            if (orientedFace.Orientation() == TopAbs_REVERSED) n.Reverse();
            outN = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
            return true;
        }
        BRepAdaptor_Curve2d pcurve(rawEdge, rawFace);
        const gp_Pnt2d uv = pcurve.Value(uParam);
        BRepLProp_SLProps slp(surf, uv.X(), uv.Y(), 1, 1e-6);
        if (!slp.IsNormalDefined()) return false;
        gp_Dir n = slp.Normal();
        if (orientedFace.Orientation() == TopAbs_REVERSED) n.Reverse();
        outN = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

Model::DihedralConvexity classifyConvexityFromAdj(
    const TopoDS_Edge& edge,
    const TopoDS_Edge& rawEdge,
    const TopoDS_Face& f1,
    const TopoDS_Face& f2,
    const Eigen::Vector3d& n1,
    const Eigen::Vector3d& n2,
    double rawMid,
    const BRepAdaptor_Curve& rawCrv)
{
    if (f1.IsNull()) return Model::DihedralConvexity::Unknown;
    if (f2.IsNull()) return Model::DihedralConvexity::Smooth;
    if (n1.dot(n2) >= 0.9961947) return Model::DihedralConvexity::Smooth;

    gp_Pnt pMid;
    gp_Vec rawD1;
    rawCrv.D1(rawMid, pMid, rawD1);
    if (rawD1.Magnitude() <= 1e-9) return Model::DihedralConvexity::Unknown;
    Eigen::Vector3d t1 = Eigen::Vector3d(rawD1.X(), rawD1.Y(), rawD1.Z()).normalized();

    bool foundCoEdge = false;
    for (TopExp_Explorer exp(f1, TopAbs_EDGE); exp.More(); exp.Next()) {
        if (exp.Current().IsSame(edge)) {
            if (exp.Current().Orientation() == TopAbs_REVERSED) t1 = -t1;
            foundCoEdge = true;
            break;
        }
    }
    if (!foundCoEdge) return Model::DihedralConvexity::Unknown;

    const double sinDihedral = n1.cross(n2).dot(t1);
    if (sinDihedral > 1e-4) return Model::DihedralConvexity::Convex;
    if (sinDihedral < -1e-4) return Model::DihedralConvexity::Concave;
    return (n1.cross(t1).dot(n2) < 0.0) ? Model::DihedralConvexity::Convex : Model::DihedralConvexity::Concave;
}

struct RawExtractedEdge {
    TopoDS_Edge edge;
    BRepEdgeNode node;
    int mapIndex = 0;
};

} // namespace

bool CachedOwnerBBox::normalize(const std::array<double, 3>& pt, std::array<double, 3>& outNorm) const noexcept
{
    if (!valid) return false;
    for (int k = 0; k < 3; ++k) {
        const double span = mx[static_cast<size_t>(k)] - mn[static_cast<size_t>(k)];
        outNorm[static_cast<size_t>(k)] = (std::isfinite(span) && span > 1e-6)
            ? std::clamp((pt[static_cast<size_t>(k)] - mn[static_cast<size_t>(k)]) / span, 0.0, 1.0)
            : 0.5;
    }
    return true;
}

void extractSingleShapeEdgesFast(
    const QString& handlePrefix,
    int bodyRefId,
    int creatorFeatureId,
    const TopoDS_Shape& shape,
    const TopoDS_Shape& topoOwnerShape,
    const CachedOwnerBBox& ownerBox,
    const Model::FeatureShapeHistory* history,
    const NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher>& faceShapeToHandle,
    BodyWingedGraph& outGraph,
    std::map<QString, Model::TopoRef>& outHandleMap,
    EntityShapeLookup* outLookup)
{
    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(shape, TopAbs_EDGE, edgeMap);
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);

    const bool sameOwner = topoOwnerShape.IsNull() || topoOwnerShape.IsSame(shape);
    TopTools_IndexedDataMapOfShapeListOfShape ownerEdgeFaceMap;
    if (!sameOwner) {
        TopExp::MapShapesAndAncestors(topoOwnerShape, TopAbs_EDGE, TopAbs_FACE, ownerEdgeFaceMap);
    }
    const auto& refEdgeFaceMap = sameOwner ? edgeFaceMap : ownerEdgeFaceMap;

    std::vector<RawExtractedEdge> rawEdges;
    rawEdges.reserve(static_cast<std::size_t>(edgeMap.Extent()));

    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeMap(i));
        if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
        try {
            GProp_GProps lprops;
            BRepGProp::LinearProperties(edge, lprops);
            const double len = lprops.Mass();
            if (!std::isfinite(len) || len <= 1e-6) continue;

            BRepEdgeNode en;
            en.lengthMm = len;
            const gp_Pnt c = lprops.CentreOfMass();
            en.centroidMm = Eigen::Vector3d(c.X(), c.Y(), c.Z());

            BRepAdaptor_Curve crv(edge);
            const double u0 = crv.FirstParameter();
            const double u1 = crv.LastParameter();
            const double uMid = 0.5 * (u0 + u1);
            const gp_Pnt p0 = crv.Value(u0);
            const gp_Pnt p1 = crv.Value(u1);
            const gp_Pnt pMid = crv.Value(uMid);
            en.samplePointMm = Eigen::Vector3d(pMid.X(), pMid.Y(), pMid.Z());
            en.isClosed = BRep_Tool::IsClosed(edge) || (p0.Distance(p1) <= 1e-5);

            Model::TopoGeomKind geomKind = Model::TopoGeomKind::OtherCurve;
            std::array<double, 3> invDir = {1.0, 0.0, 0.0};
            std::array<double, 3> refCentroid = {c.X(), c.Y(), c.Z()};
            bool refIsClosed = en.isClosed;
            double refRadius = 0.0;
            bool needGenericDir = false;

            switch (crv.GetType()) {
                case GeomAbs_Line: {
                    en.curveType = QStringLiteral("Line");
                    geomKind = Model::TopoGeomKind::Line;
                    const gp_Dir d = crv.Line().Direction();
                    en.tangentOrAxis = Eigen::Vector3d(d.X(), d.Y(), d.Z()).normalized();
                    invDir = {d.X(), d.Y(), d.Z()};
                    en.isClosed = false;
                    refIsClosed = false;
                    break;
                }
                case GeomAbs_Circle: {
                    en.curveType = QStringLiteral("Circle");
                    geomKind = Model::TopoGeomKind::Circle;
                    const gp_Circ circ = crv.Circle();
                    en.radiusMm = circ.Radius();
                    refRadius = circ.Radius();
                    const gp_Dir ax = circ.Axis().Direction();
                    en.tangentOrAxis = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
                    invDir = {ax.X(), ax.Y(), ax.Z()};
                    if (std::abs((u1 - u0) - 2.0 * kPi) <= 1e-3) {
                        en.isClosed = true;
                        refIsClosed = true;
                        const gp_Pnt loc = circ.Location();
                        en.centroidMm = Eigen::Vector3d(loc.X(), loc.Y(), loc.Z());
                        refCentroid = {loc.X(), loc.Y(), loc.Z()};
                    }
                    break;
                }
                case GeomAbs_Ellipse: {
                    en.curveType = QStringLiteral("Ellipse");
                    geomKind = Model::TopoGeomKind::Ellipse;
                    const gp_Elips el = crv.Ellipse();
                    en.radiusMm = el.MajorRadius();
                    refRadius = el.MajorRadius();
                    const gp_Dir ax = el.Axis().Direction();
                    en.tangentOrAxis = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
                    invDir = {ax.X(), ax.Y(), ax.Z()};
                    if (std::abs((u1 - u0) - 2.0 * kPi) <= 1e-3) {
                        refIsClosed = true;
                        const gp_Pnt loc = el.Location();
                        refCentroid = {loc.X(), loc.Y(), loc.Z()};
                    }
                    break;
                }
                case GeomAbs_BSplineCurve:
                case GeomAbs_BezierCurve:
                    en.curveType = QStringLiteral("BSplineCurve");
                    geomKind = Model::TopoGeomKind::BSplineCurve;
                    needGenericDir = true;
                    break;
                default:
                    en.curveType = QStringLiteral("OtherCurve");
                    needGenericDir = true;
                    break;
            }

            if (needGenericDir) {
                bool gotLoopNormal = false;
                if (refIsClosed) {
                    const gp_Pnt pa = crv.Value(u0 + (u1 - u0) / 3.0);
                    const gp_Pnt pb = crv.Value(u0 + 2.0 * (u1 - u0) / 3.0);
                    const gp_Vec nVec = gp_Vec(p0, pa).Crossed(gp_Vec(p0, pb));
                    if (nVec.Magnitude() > 1e-7) {
                        const gp_Dir nd(nVec);
                        invDir = {nd.X(), nd.Y(), nd.Z()};
                        gotLoopNormal = true;
                    }
                }
                if (!gotLoopNormal) {
                    gp_Pnt pm;
                    gp_Vec d1;
                    crv.D1(uMid, pm, d1);
                    const double mag = d1.Magnitude();
                    if (std::isfinite(mag) && mag > 1e-9) {
                        invDir = {d1.X() / mag, d1.Y() / mag, d1.Z() / mag};
                    }
                }
            }

            TopoDS_Face f1, f2;
            if (edgeFaceMap.Contains(edge)) {
                const TopTools_ListOfShape& adj = edgeFaceMap.FindFromKey(edge);
                for (TopTools_ListIteratorOfListOfShape it(adj); it.More(); it.Next()) {
                    const TopoDS_Face cf = TopoDS::Face(it.Value());
                    if (faceShapeToHandle.IsBound(cf)) {
                        const QString fh = faceShapeToHandle.Find(cf);
                        if (!en.adjacentFaceIds.contains(fh)) en.adjacentFaceIds.append(fh);
                    }
                    if (f1.IsNull()) f1 = cf;
                    else if (f2.IsNull() && !cf.IsSame(f1)) f2 = cf;
                }
                en.adjacentFaceIds.sort();

                if (adj.Extent() >= 2) {
                    if (f2.IsNull()) {
                        en.convexity = Model::DihedralConvexity::Smooth;
                    } else {
                        const TopoDS_Edge rawEdge = TopoDS::Edge(edge.Oriented(TopAbs_FORWARD));
                        BRepAdaptor_Curve rawCrv(rawEdge);
                        const double rawMid = 0.5 * (rawCrv.FirstParameter() + rawCrv.LastParameter());
                        Eigen::Vector3d n1, n2;
                        if (evalFaceOutwardNormalAtEdgeMid(rawEdge, rawMid, f1, n1) &&
                            evalFaceOutwardNormalAtEdgeMid(rawEdge, rawMid, f2, n2)) {
                            en.convexity = classifyConvexityFromAdj(edge, rawEdge, f1, f2, n1, n2, rawMid, rawCrv);
                            const double dotVal = std::clamp(n1.dot(n2), -1.0, 1.0);
                            en.normalAngleDeg = std::acos(dotVal) * (180.0 / kPi);
                            if (en.convexity == Model::DihedralConvexity::Smooth) en.dihedralDeg = 180.0;
                            else if (en.convexity == Model::DihedralConvexity::Concave) en.dihedralDeg = 180.0 + en.normalAngleDeg;
                            else en.dihedralDeg = 180.0 - en.normalAngleDeg;
                        }
                    }
                }
            }

            Model::TopoRef& tr = en.topoRef;
            tr.schemaVer = 2;
            tr.bodyId = bodyRefId;
            tr.creatorFeatureId = std::max(0, creatorFeatureId);
            tr.role = Model::TopoRole::GenericEdge;
            tr.geomKind = geomKind;
            tr.isClosedLoop = refIsClosed;
            tr.curveRadius = refRadius;
            tr.centroid = refCentroid;
            tr.normal = invDir;
            tr.areaOrLength = len;
            tr.hasBboxNormalized = ownerBox.normalize(tr.centroid, tr.bboxNormalizedCentroid);
            tr.convexity = en.convexity;

            if (history != nullptr && refEdgeFaceMap.Contains(edge)) {
                const TopTools_ListOfShape& radj = refEdgeFaceMap.FindFromKey(edge);
                if (radj.Extent() >= 2) {
                    const TopoDS_Face rf1 = TopoDS::Face(radj.First());
                    TopoDS_Face rf2;
                    for (TopTools_ListIteratorOfListOfShape it(radj); it.More(); it.Next()) {
                        const TopoDS_Face cand = TopoDS::Face(it.Value());
                        if (!cand.IsSame(rf1)) { rf2 = cand; break; }
                    }
                    if (!rf2.IsNull()) {
                        Model::SemanticFaceKey k1, k2;
                        if (history->findFaceKey(rf1, k1) && history->findFaceKey(rf2, k2)) {
                            if (k2 < k1) std::swap(k1, k2);
                            if (k1.isMeaningful() || k2.isMeaningful()) {
                                tr.adjFaceA = k1;
                                tr.adjFaceB = k2;
                            }
                        }
                    }
                }
            }

            rawEdges.push_back({edge, std::move(en), i});
        } catch (const Standard_Failure&) {
        }
    }

    std::sort(rawEdges.begin(), rawEdges.end(), [](const RawExtractedEdge& a, const RawExtractedEdge& b) {
        return std::make_tuple(qCoord(a.node.centroidMm.z()), qCoord(a.node.centroidMm.y()), qCoord(a.node.centroidMm.x()),
                               qCoord(a.node.lengthMm), a.mapIndex)
             < std::make_tuple(qCoord(b.node.centroidMm.z()), qCoord(b.node.centroidMm.y()), qCoord(b.node.centroidMm.x()),
                               qCoord(b.node.lengthMm), b.mapIndex);
    });

    outGraph.edges.reserve(rawEdges.size());
    if (outLookup) outLookup->orderedEdges.reserve(rawEdges.size());
    for (std::size_t idx = 0; idx < rawEdges.size(); ++idx) {
        BRepEdgeNode en = std::move(rawEdges[idx].node);
        en.id = QStringLiteral("%1.E%2").arg(handlePrefix).arg(static_cast<int>(idx + 1));
        if (outLookup) {
            outLookup->edgeShapeToHandle.Bind(rawEdges[idx].edge, en.id);
            outLookup->orderedEdges.push_back(rawEdges[idx].edge);
        }
        outHandleMap[en.id] = en.topoRef;
        outGraph.edges.push_back(std::move(en));
    }
}

} // namespace TubeCAD::Workspace::detail
