// libs/TubeCAD.SurfaceBRep/src/OcctTrimSplitCommon.cpp
// Shared Layer 2 topology helpers + ProjectionPlaneFrame methods.

#include "OcctTrimSplitCommon.h"
#include "OcctCutStripBuilder.h"

#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Poly_Triangulation.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopTools_MapIteratorOfMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <Eigen/Geometry>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace TubeCAD::SurfaceBRep {

ProjectionPlaneFrame ProjectionPlaneFrame::fromOriginUNormal(
    const Eigen::Vector3d& originPt,
    const Eigen::Vector3d& uAxisHint,
    const Eigen::Vector3d& normalHint)
{
    ProjectionPlaneFrame f;
    f.origin = originPt;
    if (!originPt.allFinite() || !normalHint.allFinite() || normalHint.norm() < 1e-12) {
        return f;
    }
    f.normal = normalHint.normalized();
    Eigen::Vector3d uProj = uAxisHint - uAxisHint.dot(f.normal) * f.normal;
    if (!uProj.allFinite() || uProj.norm() < 1e-9) {
        const Eigen::Vector3d fallback = (std::abs(f.normal.x()) < 0.9)
            ? Eigen::Vector3d::UnitX()
            : Eigen::Vector3d::UnitY();
        uProj = fallback - fallback.dot(f.normal) * f.normal;
    }
    f.uAxis = uProj.normalized();
    f.vAxis = f.normal.cross(f.uAxis).normalized();
    return f;
}

bool ProjectionPlaneFrame::isValid() const noexcept
{
    if (!origin.allFinite() || !uAxis.allFinite() || !vAxis.allFinite() || !normal.allFinite()) {
        return false;
    }
    if (std::abs(uAxis.norm() - 1.0) > 1e-3 ||
        std::abs(vAxis.norm() - 1.0) > 1e-3 ||
        std::abs(normal.norm() - 1.0) > 1e-3) {
        return false;
    }
    if (std::abs(uAxis.dot(vAxis)) > 1e-3 ||
        std::abs(uAxis.dot(normal)) > 1e-3 ||
        std::abs(vAxis.dot(normal)) > 1e-3) {
        return false;
    }
    return uAxis.cross(vAxis).dot(normal) > 0.999;
}

Eigen::Vector3d ProjectionPlaneFrame::toWorld(const Eigen::Vector2d& uv, double w) const noexcept
{
    return origin + uv.x() * uAxis + uv.y() * vAxis + w * normal;
}

Eigen::Vector2d ProjectionPlaneFrame::projectToPlane(const Eigen::Vector3d& worldPt) const noexcept
{
    const Eigen::Vector3d d = worldPt - origin;
    return Eigen::Vector2d(d.dot(uAxis), d.dot(vAxis));
}

namespace Detail {

bool hasSolidSubshape(const TopoDS_Shape& shape)
{
    TopExp_Explorer exp(shape, TopAbs_SOLID);
    return exp.More() == Standard_True;
}

bool validateOrFixShape(TopoDS_Shape& shape,
                        bool isSolid,
                        double fuzzyTol,
                        TopTools_MapOfShape* trackedFaces,
                        TopTools_MapOfShape* trackedEdges)
{
    if (shape.IsNull()) return false;
    if (isSolid && SurfaceBRepOps::computeVolumeMm3(shape) < 0.0) {
        shape.Reverse();
    }
    if (BRepCheck_Analyzer(shape).IsValid() == Standard_True) return true;
    try {
        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(std::max(fuzzyTol, 1e-4));
        fixer.SetMaxTolerance(std::max(fuzzyTol * 10.0, 1e-2));
        fixer.Perform();
        TopoDS_Shape fixed = fixer.Shape();
        if (!fixed.IsNull()) {
            if (isSolid && SurfaceBRepOps::computeVolumeMm3(fixed) < 0.0) {
                fixed.Reverse();
            }
            if (BRepCheck_Analyzer(fixed).IsValid() == Standard_True) {
                Handle(ShapeBuild_ReShape) ctx = fixer.Context();
                auto remapSet = [&](TopTools_MapOfShape* mapPtr, TopAbs_ShapeEnum type) {
                    if (!mapPtr || ctx.IsNull()) return;
                    TopTools_MapOfShape remapped;
                    for (TopTools_MapIteratorOfMapOfShape it(*mapPtr); it.More(); it.Next()) {
                        const TopoDS_Shape applied = ctx->Apply(it.Key());
                        if (applied.IsNull()) continue;
                        for (TopExp_Explorer ex(applied, type); ex.More(); ex.Next()) {
                            remapped.Add(ex.Current());
                        }
                    }
                    *mapPtr = remapped;
                };
                remapSet(trackedFaces, TopAbs_FACE);
                remapSet(trackedEdges, TopAbs_EDGE);
                shape = fixed;
                return true;
            }
        }
    } catch (const Standard_Failure&) {
        // Keep original shape and report invalid
    }
    return false;
}

Eigen::Vector3d pickInteriorPointOnShape(const TopoDS_Shape& shape, const Eigen::Vector3d& fallbackPt)
{
    for (TopExp_Explorer fExp(shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face face = TopoDS::Face(fExp.Current());
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (!tri.IsNull() && tri->NbTriangles() > 0) {
            Standard_Integer n1 = 0, n2 = 0, n3 = 0;
            tri->Triangle((tri->NbTriangles() + 1) / 2).Get(n1, n2, n3);
            gp_Pnt p1 = tri->Node(n1), p2 = tri->Node(n2), p3 = tri->Node(n3);
            if (!loc.IsIdentity()) {
                const gp_Trsf tr = loc.Transformation();
                p1.Transform(tr);
                p2.Transform(tr);
                p3.Transform(tr);
            }
            return Eigen::Vector3d((p1.X() + p2.X() + p3.X()) / 3.0,
                                   (p1.Y() + p2.Y() + p3.Y()) / 3.0,
                                   (p1.Z() + p2.Z() + p3.Z()) / 3.0);
        }
        try {
            Standard_Real u0 = 0, u1 = 0, v0 = 0, v1 = 0;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            BRepAdaptor_Surface surf(face, Standard_False);
            const gp_Pnt p = surf.Value(0.5 * (u0 + u1), 0.5 * (v0 + v1));
            return Eigen::Vector3d(p.X(), p.Y(), p.Z());
        } catch (const Standard_Failure&) {
        }
    }
    return fallbackPt;
}

TopTools_MapOfShape collectSurvivingTargetFaces(const TopoDS_Shape& prevShape,
                                                const TopTools_MapOfShape* prevTrackedFaces,
                                                BRepBuilderAPI_MakeShape& algo)
{
    TopTools_MapOfShape nextTracked;
    for (TopExp_Explorer exp(prevShape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Shape& f = exp.Current();
        if (prevTrackedFaces && !prevTrackedFaces->Contains(f)) continue;
        if (algo.IsDeleted(f)) continue;
        const TopTools_ListOfShape& mod = algo.Modified(f);
        if (mod.IsEmpty()) {
            nextTracked.Add(f);
        } else {
            for (TopTools_ListIteratorOfListOfShape it(mod); it.More(); it.Next()) {
                nextTracked.Add(it.Value());
            }
        }
    }
    return nextTracked;
}

std::vector<TopoDS_Shape> extractConnectedShellComponents(const TopoDS_Shape& shape,
                                                          const TopTools_MapOfShape& blockedEdges,
                                                          double sewTol)
{
    std::vector<TopoDS_Shape> shells;
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    const int nF = faceMap.Extent();
    if (nF == 0) return shells;

    TopTools_IndexedDataMapOfShapeListOfShape e2f;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, e2f);

    std::vector<std::vector<int>> adj(static_cast<size_t>(nF + 1));
    for (int ei = 1; ei <= e2f.Extent(); ++ei) {
        const TopoDS_Shape& edge = e2f.FindKey(ei);
        if (blockedEdges.Contains(edge)) continue;
        const TopTools_ListOfShape& fl = e2f.FindFromIndex(ei);
        if (fl.Extent() < 2) continue;
        std::vector<int> fIds;
        for (TopTools_ListIteratorOfListOfShape it(fl); it.More(); it.Next()) {
            const int idx = faceMap.FindIndex(it.Value());
            if (idx > 0) fIds.push_back(idx);
        }
        for (size_t a = 0; a < fIds.size(); ++a) {
            for (size_t b = a + 1ULL; b < fIds.size(); ++b) {
                adj[static_cast<size_t>(fIds[a])].push_back(fIds[b]);
                adj[static_cast<size_t>(fIds[b])].push_back(fIds[a]);
            }
        }
    }

    std::vector<bool> vis(static_cast<size_t>(nF + 1), false);
    for (int start = 1; start <= nF; ++start) {
        if (vis[static_cast<size_t>(start)]) continue;
        std::queue<int> q;
        q.push(start);
        vis[static_cast<size_t>(start)] = true;
        std::vector<int> comp;
        while (!q.empty()) {
            const int u = q.front();
            q.pop();
            comp.push_back(u);
            for (int v : adj[static_cast<size_t>(u)]) {
                if (!vis[static_cast<size_t>(v)]) {
                    vis[static_cast<size_t>(v)] = true;
                    q.push(v);
                }
            }
        }

        BRep_Builder builder;
        TopoDS_Shell shell;
        builder.MakeShell(shell);
        for (int fi : comp) builder.Add(shell, faceMap.FindKey(fi));

        TopoDS_Shape outShell = shell;
        if (BRepCheck_Analyzer(outShell).IsValid() != Standard_True) {
            BRepBuilderAPI_Sewing sewer(std::max(sewTol, 1e-3));
            for (int fi : comp) sewer.Add(faceMap.FindKey(fi));
            sewer.Perform();
            if (!sewer.SewedShape().IsNull()) outShell = sewer.SewedShape();
        }
        shells.push_back(outShell);
    }
    return shells;
}

std::vector<TopoDS_Shape> extractPiecesFromShape(const TopoDS_Shape& shape,
                                                 bool isSolid,
                                                 const TopTools_MapOfShape& blockedEdges,
                                                 double fuzzyTol)
{
    if (isSolid) {
        std::vector<TopoDS_Shape> solids;
        for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
            solids.push_back(exp.Current());
        }
        return solids;
    }
    return extractConnectedShellComponents(shape, blockedEdges, fuzzyTol);
}

std::vector<TopoDS_Shape> collectCutBoundaryEdges(const TopoDS_Shape& resultShape,
                                                  bool isSolid,
                                                  const TopTools_MapOfShape& targetOrigOrModFaces,
                                                  const TopTools_MapOfShape& sectionEdges)
{
    std::vector<TopoDS_Shape> edges;
    TopTools_IndexedDataMapOfShapeListOfShape e2f;
    TopExp::MapShapesAndAncestors(resultShape, TopAbs_EDGE, TopAbs_FACE, e2f);

    for (int ei = 1; ei <= e2f.Extent(); ++ei) {
        const TopoDS_Edge edge = TopoDS::Edge(e2f.FindKey(ei));
        if (BRep_Tool::Degenerated(edge)) continue;
        if (sectionEdges.Contains(edge)) {
            edges.push_back(edge);
            continue;
        }
        const TopTools_ListOfShape& fl = e2f.FindFromIndex(ei);
        if (isSolid && fl.Extent() == 2) {
            const bool f0Orig = targetOrigOrModFaces.Contains(fl.First());
            const bool f1Orig = targetOrigOrModFaces.Contains(fl.Last());
            if (f0Orig != f1Orig) {
                edges.push_back(edge);
            }
        }
    }
    return edges;
}

int findClosestPieceIndex(const std::vector<TopoDS_Shape>& pieces, const Eigen::Vector3d& worldPt)
{
    if (pieces.empty()) return -1;
    const TopoDS_Shape vtx = BRepBuilderAPI_MakeVertex(gp_Pnt(worldPt.x(), worldPt.y(), worldPt.z())).Vertex();
    int bestIdx = -1;
    double bestDist = std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < pieces.size(); ++i) {
        try {
            BRepExtrema_DistShapeShape calc(vtx, pieces[i]);
            calc.Perform();
            if (calc.IsDone() && calc.Value() < bestDist) {
                bestDist = calc.Value();
                bestIdx = static_cast<int>(i);
            }
        } catch (const Standard_Failure&) {
            continue;
        }
    }
    return bestIdx;
}

TopoDS_Shape combineShapes(const std::vector<TopoDS_Shape>& pieces)
{
    if (pieces.empty()) return TopoDS_Shape();
    if (pieces.size() == 1ULL) return pieces.front();
    BRep_Builder builder;
    TopoDS_Compound comp;
    builder.MakeCompound(comp);
    for (const auto& s : pieces) builder.Add(comp, s);
    return comp;
}

bool resolveProjectionDirection(const ProjectionPlaneFrame& plane,
                                ProjectionDirectionMode mode,
                                const Eigen::Vector3d& customDir,
                                Eigen::Vector3d& outProjDir,
                                std::string& outError)
{
    if (!plane.isValid()) {
        outError = "Invalid ProjectionPlaneFrame (axes must be finite, unit, right-handed orthonormal).";
        return false;
    }
    if (mode == ProjectionDirectionMode::Forward || mode == ProjectionDirectionMode::Bidirectional) {
        outProjDir = plane.normal.normalized();
        return true;
    }
    if (!customDir.allFinite() || customDir.norm() < 1e-9) {
        outError = "Custom projection direction must be finite and non-zero.";
        return false;
    }
    Eigen::Vector3d d = customDir.normalized();
    const double nd = d.dot(plane.normal);
    if (std::abs(nd) < 1e-4) {
        outError = "Custom projection direction is parallel to the sketch plane.";
        return false;
    }
    if (nd < 0.0) d = -d;
    outProjDir = d;
    return true;
}

gp_Trsf makeLocalToWorldTrsf(const ProjectionPlaneFrame& plane)
{
    gp_Trsf trsf;
    trsf.SetValues(
        plane.uAxis.x(), plane.vAxis.x(), plane.normal.x(), plane.origin.x(),
        plane.uAxis.y(), plane.vAxis.y(), plane.normal.y(), plane.origin.y(),
        plane.uAxis.z(), plane.vAxis.z(), plane.normal.z(), plane.origin.z());
    return trsf;
}

void simplifyRedundantEdgeKnots(const TopoDS_Shape& shape,
                                double tol,
                                const TopTools_MapOfShape* skipEdges)
{
    if (shape.IsNull()) return;
    BRep_Builder updater;
    for (TopExp_Explorer eExp(shape, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
        if (skipEdges && skipEdges->Contains(edge)) continue;
        if (BRep_Tool::Degenerated(edge)) continue;
        TopLoc_Location loc;
        Standard_Real first = 0.0, last = 0.0;
        Handle(Geom_Curve) c3d = BRep_Tool::Curve(edge, loc, first, last);
        Handle(Geom_BSplineCurve) bsc = Handle(Geom_BSplineCurve)::DownCast(c3d);
        if (bsc.IsNull() || bsc->NbKnots() <= 2) continue;

        Handle(Geom_BSplineCurve) copy = Handle(Geom_BSplineCurve)::DownCast(bsc->Copy());
        bool changed = false;
        for (int ki = copy->NbKnots() - 1; ki >= 2; --ki) {
            if (copy->RemoveKnot(ki, 0, tol)) {
                changed = true;
            }
        }
        if (changed) {
            updater.UpdateEdge(edge, copy, loc, tol);
        }
    }
}

} // namespace Detail
} // namespace TubeCAD::SurfaceBRep
