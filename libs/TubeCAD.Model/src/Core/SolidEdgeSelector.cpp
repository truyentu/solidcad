// libs/TubeCAD.Model/src/Core/SolidEdgeSelector.cpp
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool tangentAtVertex(const TopoDS_Edge& edge, const TopoDS_Vertex& vtx, Eigen::Vector3d& outDirAwayFromVtx)
{
    try {
        TopoDS_Vertex vFirst, vLast;
        TopExp::Vertices(edge, vFirst, vLast);
        BRepAdaptor_Curve crv(edge);
        const double u0 = crv.FirstParameter();
        const double u1 = crv.LastParameter();
        const bool atStart = vFirst.IsSame(vtx);
        const bool atEnd = vLast.IsSame(vtx);
        if (!atStart && !atEnd) return false;

        gp_Pnt p;
        gp_Vec d1;
        crv.D1(atStart ? u0 : u1, p, d1);
        Eigen::Vector3d t(d1.X(), d1.Y(), d1.Z());
        if (t.norm() <= 1e-9) return false;
        t.normalize();
        outDirAwayFromVtx = atStart ? t : (-t);
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

PickedEdgeHit SolidEdgeSelector::pickClosestEdgeAlongRay(
    const TopoDS_Shape& solidShape,
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayUnitDir,
    double maxRayDistanceMm)
{
    PickedEdgeHit best;
    if (solidShape.IsNull() || !rayOrigin.allFinite() || !rayUnitDir.allFinite() || rayUnitDir.norm() <= 1e-9) {
        return best;
    }

    const Eigen::Vector3d dir = rayUnitDir.normalized();
    const gp_Pnt p0(rayOrigin.x(), rayOrigin.y(), rayOrigin.z());
    const Eigen::Vector3d farPt = rayOrigin + dir * 50000.0;
    const gp_Pnt p1(farPt.x(), farPt.y(), farPt.z());

    TopoDS_Edge rayEdge;
    try {
        rayEdge = BRepBuilderAPI_MakeEdge(p0, p1).Edge();
    } catch (const Standard_Failure&) {
        return best;
    }

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(solidShape, TopAbs_EDGE, edgeMap);

    const double tol = std::max(0.05, maxRayDistanceMm);
    double bestScore = 1e18;

    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge cand = TopoDS::Edge(edgeMap(i));
        if (cand.IsNull() || BRep_Tool::Degenerated(cand)) continue;
        try {
            BRepExtrema_DistShapeShape ext(cand, rayEdge);
            if (!ext.IsDone() || ext.NbSolution() < 1) continue;
            const double d = ext.Value();
            if (!std::isfinite(d) || d > tol) continue;

            const gp_Pnt onEdge = ext.PointOnShape1(1);
            const Eigen::Vector3d pe(onEdge.X(), onEdge.Y(), onEdge.Z());
            const double t = (pe - rayOrigin).dot(dir);
            if (t < 0.0) continue;

            const double score = d + 1e-4 * t;
            if (score < bestScore) {
                bestScore = score;
                best.valid = true;
                best.edgeIndex1Based = i;
                best.edge = cand;
                best.closestPointOnEdge = pe;
                best.rayDistanceMm = d;
                best.rayParamT = t;
            }
        } catch (const Standard_Failure&) {
            continue;
        }
    }
    return best;
}

std::vector<TopoDS_Edge> SolidEdgeSelector::collectTangentEdgeChain(
    const TopoDS_Shape& solidShape,
    const TopoDS_Edge& seedEdge,
    double maxAngleDiffDeg)
{
    std::vector<TopoDS_Edge> chain;
    if (solidShape.IsNull() || seedEdge.IsNull()) return chain;

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(solidShape, TopAbs_EDGE, edgeMap);
    const int seedIdx = edgeMap.FindIndex(seedEdge);
    if (seedIdx <= 0) {
        chain.push_back(seedEdge);
        return chain;
    }

    TopTools_IndexedDataMapOfShapeListOfShape vtxToEdges;
    TopExp::MapShapesAndAncestors(solidShape, TopAbs_VERTEX, TopAbs_EDGE, vtxToEdges);

    const double cosTol = std::cos(std::clamp(maxAngleDiffDeg, 0.1, 30.0) * kPi / 180.0);
    std::unordered_set<int> visited;
    std::queue<int> q;
    visited.insert(seedIdx);
    q.push(seedIdx);

    while (!q.empty()) {
        const int curIdx = q.front();
        q.pop();
        const TopoDS_Edge curEdge = TopoDS::Edge(edgeMap(curIdx));
        chain.push_back(curEdge);

        TopoDS_Vertex vFirst, vLast;
        TopExp::Vertices(curEdge, vFirst, vLast);
        for (const TopoDS_Vertex& sharedVtx : {vFirst, vLast}) {
            if (sharedVtx.IsNull() || !vtxToEdges.Contains(sharedVtx)) continue;
            Eigen::Vector3d tCur;
            if (!tangentAtVertex(curEdge, sharedVtx, tCur)) continue;

            const TopTools_ListOfShape& adj = vtxToEdges.FindFromKey(sharedVtx);
            for (TopTools_ListIteratorOfListOfShape it(adj); it.More(); it.Next()) {
                const TopoDS_Edge nbr = TopoDS::Edge(it.Value());
                const int nbrIdx = edgeMap.FindIndex(nbr);
                if (nbrIdx <= 0 || visited.count(nbrIdx)) continue;

                Eigen::Vector3d tNbr;
                if (!tangentAtVertex(nbr, sharedVtx, tNbr)) continue;
                if (tCur.dot(tNbr) <= -cosTol) {
                    visited.insert(nbrIdx);
                    q.push(nbrIdx);
                }
            }
        }
    }
    return chain;
}

ConcentricSnapHit SolidEdgeSelector::findConcentricCenterNearPoint(
    const TopoDS_Shape& solidShape,
    const Eigen::Vector3d& pickPointWorld,
    double snapRadiusMm)
{
    ConcentricSnapHit hit;
    if (solidShape.IsNull() || !pickPointWorld.allFinite()) return hit;

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(solidShape, TopAbs_EDGE, edgeMap);

    double bestDist = std::max(0.5, snapRadiusMm);
    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeMap(i));
        if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
        try {
            BRepAdaptor_Curve crv(edge);
            if (crv.GetType() != GeomAbs_Circle) continue;
            const gp_Circ c = crv.Circle();
            const gp_Pnt loc = c.Location();
            const gp_Dir ax = c.Axis().Direction();
            const Eigen::Vector3d center(loc.X(), loc.Y(), loc.Z());
            const Eigen::Vector3d axis(ax.X(), ax.Y(), ax.Z());

            const double axialOffset = std::abs((pickPointWorld - center).dot(axis));
            if (axialOffset > 3.0) continue;
            const double radialDist = ((pickPointWorld - center) - axis * (pickPointWorld - center).dot(axis)).norm();
            const double dScore = std::min(radialDist, std::abs(radialDist - c.Radius()));
            if (dScore <= bestDist) {
                bestDist = dScore;
                hit.valid = true;
                hit.centerWorld = center;
                hit.axisWorld = axis;
                hit.radiusMm = c.Radius();
            }
        } catch (const Standard_Failure&) {
            continue;
        }
    }
    return hit;
}

} // namespace TubeCAD::Model
