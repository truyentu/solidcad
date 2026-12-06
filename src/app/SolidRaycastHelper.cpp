/**
 * @file SolidRaycastHelper.cpp
 * @brief Implements TopLoc_Location-aware OCCT B-Rep solid raycasting (Face/Cyl/Cone/Edge/Vertex/ArcCenter)
 */

#include "SolidRaycastHelper.h"

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GeomAbs_CurveType.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Sphere.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

bool rayHitsAabb(const TopoDS_Shape& shape, const Eigen::Vector3d& o, const Eigen::Vector3d& d, double padMm)
{
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid()) return false;
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    box.Get(x0, y0, z0, x1, y1, z1);
    const double bmin[3] = {x0 - padMm, y0 - padMm, z0 - padMm};
    const double bmax[3] = {x1 + padMm, y1 + padMm, z1 + padMm};
    double tMin = 0.0, tMax = 1e12;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-12) {
            if (o[i] < bmin[i] || o[i] > bmax[i]) return false;
        } else {
            double t1 = (bmin[i] - o[i]) / d[i];
            double t2 = (bmax[i] - o[i]) / d[i];
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax) return false;
        }
    }
    return tMax > 1e-4;
}

int findFaceIndex(const TopoDS_Shape& shape, const TopoDS_Face& target)
{
    int idx = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next(), ++idx) {
        if (ex.Current().IsSame(target)) return idx;
    }
    return -1;
}

} // namespace

bool raycastSolidBody(const TopoDS_Shape& shape,
                      const Eigen::Vector3d& origin,
                      const Eigen::Vector3d& dir,
                      double& outT,
                      Eigen::Vector3d& outPoint,
                      Eigen::Vector3d& outNormal)
{
    BRepFaceRayHit hit;
    if (!raycastSolidBodyDetailed(shape, origin, dir, -1, -1, 0, nullptr, hit)) return false;
    outT = hit.rayT;
    outPoint = hit.hitPointWorld;
    outNormal = hit.normalOutwardWorld;
    return true;
}

bool raycastSolidBodyDetailed(const TopoDS_Shape& shape,
                              const Eigen::Vector3d& origin,
                              const Eigen::Vector3d& dir,
                              int bodyId,
                              int featureOrMemberId,
                              int domainKind,
                              const TubeCAD::Model::FeatureShapeHistory* shapeHistory,
                              BRepFaceRayHit& outHit)
{
    outHit = BRepFaceRayHit{};
    if (shape.IsNull() || !origin.allFinite() || !dir.allFinite() || dir.norm() <= 1e-9) return false;
    const Eigen::Vector3d unitDir = dir.normalized();
    if (!rayHitsAabb(shape, origin, unitDir, 1.0)) return false;

    try {
        const gp_Lin ray(gp_Pnt(origin.x(), origin.y(), origin.z()), gp_Dir(unitDir.x(), unitDir.y(), unitDir.z()));
        IntCurvesFace_ShapeIntersector inter;
        inter.Load(shape, 1e-4);
        inter.PerformNearest(ray, 1e-4, 1e7);
        if (!inter.IsDone() || inter.NbPnt() <= 0) return false;

        const double t = inter.WParameter(1);
        if (!std::isfinite(t) || t <= 1e-4) return false;

        const gp_Pnt p = inter.Pnt(1);
        const TopoDS_Face face = inter.Face(1);
        outHit.hit = true;
        outHit.rayT = t;
        outHit.domainKind = domainKind;
        outHit.bodyId = bodyId;
        outHit.featureOrMemberId = featureOrMemberId;
        outHit.faceIndex = findFaceIndex(shape, face);
        outHit.face = face;
        outHit.hitPointWorld = {p.X(), p.Y(), p.Z()};
        outHit.normalOutwardWorld = -unitDir;

        BRepAdaptor_Surface surf(face);
        outHit.surfaceType = surf.GetType();
        BRepLProp_SLProps props(surf, inter.UParameter(1), inter.VParameter(1), 1, 1e-6);
        if (props.IsNormalDefined()) {
            const gp_Dir n = props.Normal();
            Eigen::Vector3d nv(n.X(), n.Y(), n.Z());
            if (face.Orientation() == TopAbs_REVERSED) nv = -nv;
            if (nv.allFinite() && nv.norm() > 1e-6) outHit.normalOutwardWorld = nv.normalized();
        }
        if (outHit.surfaceType == GeomAbs_Cylinder) {
            const gp_Cylinder cyl = surf.Cylinder();
            const gp_Ax1 ax = cyl.Axis();
            outHit.axisOriginWorld = {ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
            outHit.axisDirWorld = Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()).normalized();
            outHit.radiusMm = cyl.Radius();
        } else if (outHit.surfaceType == GeomAbs_Cone) {
            const gp_Cone cone = surf.Cone();
            const gp_Ax1 ax = cone.Axis();
            outHit.axisOriginWorld = {ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
            outHit.axisDirWorld = Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()).normalized();
            outHit.radiusMm = cone.RefRadius();
        } else if (outHit.surfaceType == GeomAbs_Sphere) {
            const gp_Sphere sph = surf.Sphere();
            outHit.axisOriginWorld = {sph.Location().X(), sph.Location().Y(), sph.Location().Z()};
            outHit.radiusMm = sph.Radius();
        }
        if (domainKind == 0 && bodyId >= 0 && featureOrMemberId >= 0) {
            outHit.faceRef = TubeCAD::Model::TopoRefResolver::captureFaceRef(
                bodyId, featureOrMemberId, TubeCAD::Model::TopoRole::GenericFace, -1, face, shape, shapeHistory);
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool raycastSolidEdgeOrVertex(const TopoDS_Shape& shape,
                              const Eigen::Vector3d& origin,
                              const Eigen::Vector3d& dir,
                              double maxPerpDistMm,
                              double maxOcclusionT,
                              int bodyId,
                              int featureOrMemberId,
                              int domainKind,
                              const TubeCAD::Model::FeatureShapeHistory* shapeHistory,
                              bool allowVertices,
                              bool allowEdges,
                              bool preferArcCenter,
                              BRepEdgeOrVertexRayHit& outHit)
{
    outHit = BRepEdgeOrVertexRayHit{};
    if (shape.IsNull() || !origin.allFinite() || !dir.allFinite() || dir.norm() <= 1e-9) return false;
    const Eigen::Vector3d unitDir = dir.normalized();
    if (!rayHitsAabb(shape, origin, unitDir, maxPerpDistMm + 2.0)) return false;

    double bestScore = maxPerpDistMm;
    try {
        if (allowVertices) {
            TopTools_IndexedMapOfShape vMap;
            TopExp::MapShapes(shape, TopAbs_VERTEX, vMap);
            for (int i = 1; i <= vMap.Extent(); ++i) {
                const TopoDS_Vertex v = TopoDS::Vertex(vMap(i));
                const gp_Pnt gp = BRep_Tool::Pnt(v);
                const Eigen::Vector3d pt(gp.X(), gp.Y(), gp.Z());
                const double t = (pt - origin).dot(unitDir);
                if (t <= 1e-4 || t > maxOcclusionT) continue;
                const double dist = (pt - (origin + unitDir * t)).norm();
                if (dist < bestScore) {
                    bestScore = dist;
                    outHit = BRepEdgeOrVertexRayHit{};
                    outHit.hit = true;
                    outHit.kind = BRepEdgeOrVertexRayHit::Kind::Vertex;
                    outHit.rayT = t;
                    outHit.perpDistMm = dist;
                    outHit.domainKind = domainKind;
                    outHit.bodyId = bodyId;
                    outHit.featureOrMemberId = featureOrMemberId;
                    outHit.vertex = v;
                    outHit.pointWorld = pt;
                }
            }
        }

        if (allowEdges && !outHit.hit) {
            TopTools_IndexedMapOfShape eMap;
            TopExp::MapShapes(shape, TopAbs_EDGE, eMap);
            for (int i = 1; i <= eMap.Extent(); ++i) {
                const TopoDS_Edge edge = TopoDS::Edge(eMap(i));
                if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
                BRepAdaptor_Curve curve(edge);
                const double u0 = curve.FirstParameter(), u1 = curve.LastParameter();
                if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) continue;
                const GeomAbs_CurveType ct = curve.GetType();
                constexpr int kSamples = 16;
                double minEdgeDist = 1e30, bestU = 0.5 * (u0 + u1), bestT = 1e30;
                Eigen::Vector3d bestPt = Eigen::Vector3d::Zero();
                for (int s = 0; s <= kSamples; ++s) {
                    const double frac = static_cast<double>(s) / kSamples;
                    const double u = u0 + frac * (u1 - u0);
                    const gp_Pnt gp = curve.Value(u);
                    const Eigen::Vector3d pt(gp.X(), gp.Y(), gp.Z());
                    const double t = (pt - origin).dot(unitDir);
                    if (t <= 1e-4 || t > maxOcclusionT) continue;
                    const double dist = (pt - (origin + unitDir * t)).norm();
                    if (dist < minEdgeDist) {
                        minEdgeDist = dist;
                        bestU = u;
                        bestT = t;
                        bestPt = pt;
                    }
                }
                if (minEdgeDist < bestScore) {
                    bestScore = minEdgeDist;
                    outHit = BRepEdgeOrVertexRayHit{};
                    outHit.hit = true;
                    outHit.rayT = bestT;
                    outHit.perpDistMm = minEdgeDist;
                    outHit.domainKind = domainKind;
                    outHit.bodyId = bodyId;
                    outHit.featureOrMemberId = featureOrMemberId;
                    outHit.edge = edge;
                    outHit.curveParamNormalized = std::clamp((bestU - u0) / (u1 - u0), 0.0, 1.0);
                    if (ct == GeomAbs_Circle && preferArcCenter) {
                        const gp_Circ circ = curve.Circle();
                        const gp_Pnt c = circ.Location();
                        const gp_Dir n = circ.Axis().Direction();
                        outHit.kind = BRepEdgeOrVertexRayHit::Kind::CircularEdgeCenter;
                        outHit.pointWorld = {c.X(), c.Y(), c.Z()};
                        outHit.dirWorld = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
                        outHit.radiusMm = circ.Radius();
                    } else if (ct == GeomAbs_Line) {
                        const gp_Pnt pA = curve.Value(u0), pB = curve.Value(u1);
                        const Eigen::Vector3d dLine(pB.X() - pA.X(), pB.Y() - pA.Y(), pB.Z() - pA.Z());
                        outHit.kind = BRepEdgeOrVertexRayHit::Kind::LinearEdge;
                        outHit.pointWorld = bestPt;
                        outHit.dirWorld = (dLine.norm() > 1e-9) ? dLine.normalized() : Eigen::Vector3d::UnitZ();
                    } else {
                        outHit.kind = BRepEdgeOrVertexRayHit::Kind::CurveEdge;
                        outHit.pointWorld = bestPt;
                    }
                    if (domainKind == 0 && bodyId >= 0 && featureOrMemberId >= 0) {
                        outHit.topoRef = TubeCAD::Model::SolidEdgeSelector::captureEdgeRef(
                            bodyId, featureOrMemberId, edge, shape, shapeHistory);
                    }
                }
            }
        }
        return outHit.hit;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace TubeCAD::AppShell
