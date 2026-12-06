// libs/TubeCAD.SurfaceBRep/src/OcctSeamGapMeasurer.cpp
// Private Layer 2 helper: honest 3D seam-wall gap verification across split Solid & Shell panels,
// including ruling-aligned measurement for tilted planes and steep curved fairing flanks.

#include "PanelUidMatcher.h"
#include "OcctFootprintValidator.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Poly_Triangulation.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <Eigen/Geometry>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

bool faceNormalAtUv(const TopoDS_Face& face, double u, double v, Eigen::Vector3d& outNormal)
{
    try {
        BRepAdaptor_Surface surf(face, Standard_False);
        BRepLProp_SLProps props(surf, u, v, 1, 1e-7);
        if (!props.IsNormalDefined()) return false;
        gp_Dir n = props.Normal();
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
        return outNormal.allFinite();
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool boxContainsWithMargin(const Bnd_Box& box, const Eigen::Vector3d& p, double margin)
{
    if (box.IsVoid()) return false;
    Standard_Real x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    box.Get(x0, y0, z0, x1, y1, z1);
    return (p.x() >= x0 - margin && p.x() <= x1 + margin &&
            p.y() >= y0 - margin && p.y() <= y1 + margin &&
            p.z() >= z0 - margin && p.z() <= z1 + margin);
}

std::vector<Eigen::Vector3d> collectFaceTriCentroids(const TopoDS_Face& face, size_t maxSamples)
{
    std::vector<Eigen::Vector3d> pts;
    TopLoc_Location loc;
    Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
    if (tri.IsNull() || tri->NbTriangles() == 0) return pts;
    const int nbT = tri->NbTriangles();
    const int stride = std::max(1, nbT / static_cast<int>(maxSamples));
    const gp_Trsf trsf = loc.Transformation();
    for (int ti = 1; ti <= nbT && pts.size() < maxSamples; ti += stride) {
        Standard_Integer n1 = 0, n2 = 0, n3 = 0;
        tri->Triangle(ti).Get(n1, n2, n3);
        gp_Pnt p1 = tri->Node(n1), p2 = tri->Node(n2), p3 = tri->Node(n3);
        if (!loc.IsIdentity()) {
            p1.Transform(trsf);
            p2.Transform(trsf);
            p3.Transform(trsf);
        }
        pts.emplace_back((p1.X() + p2.X() + p3.X()) / 3.0,
                         (p1.Y() + p2.Y() + p3.Y()) / 3.0,
                         (p1.Z() + p2.Z() + p3.Z()) / 3.0);
    }
    return pts;
}

bool evaluateOpposingWallDist(const Eigen::Vector3d& pA,
                              const Eigen::Vector3d& nA,
                              const TopoDS_Face& fb,
                              double minValidDist,
                              double maxSearchDist,
                              double& outDist)
{
    try {
        TopoDS_Shape vtxA = BRepBuilderAPI_MakeVertex(gp_Pnt(pA.x(), pA.y(), pA.z())).Vertex();
        BRepExtrema_DistShapeShape distCalc(vtxA, fb);
        distCalc.Perform();
        if (!distCalc.IsDone() || distCalc.NbSolution() == 0) return false;
        const double d = distCalc.Value();
        if (d < minValidDist || d > maxSearchDist) return false;
        if (distCalc.SupportTypeShape2(1) != BRepExtrema_IsInFace) return false;

        const gp_Pnt gpB = distCalc.PointOnShape2(1);
        const Eigen::Vector3d pB(gpB.X(), gpB.Y(), gpB.Z());
        const Eigen::Vector3d dir = (pB - pA) / d;
        if (dir.dot(nA) < 0.992) return false;

        Standard_Real ub = 0.0, vb = 0.0;
        distCalc.ParOnFaceS2(1, ub, vb);
        Eigen::Vector3d nB;
        if (!faceNormalAtUv(fb, ub, vb, nB)) return false;
        if (nA.dot(nB) > -0.95) return false;

        outDist = d;
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

GapMeasurementSummary measureSolidPanelSeamGaps(const std::vector<SplitPanelPiece>& panels,
                                                const Eigen::Vector3d& projDir,
                                                double expectedGapMm)
{
    GapMeasurementSummary out;
    const size_t n = panels.size();
    if (n < 2ULL) return out;
    const Eigen::Vector3d dHat = projDir.normalized();

    // Precompute face AABBs, triangulations, and sample centroids on thin curved seam walls
    std::vector<std::vector<Bnd_Box>> panelWallBoxes(n);
    std::vector<std::vector<std::vector<Eigen::Vector3d>>> panelWallCentroids(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t nW = panels[i].seamWallFaces.size();
        panelWallBoxes[i].resize(nW);
        panelWallCentroids[i].resize(nW);
        for (size_t k = 0; k < nW; ++k) {
            const TopoDS_Shape& wf = panels[i].seamWallFaces[k];
            BRepBndLib::Add(wf, panelWallBoxes[i][k]);
            try {
                BRepMesh_IncrementalMesh m(wf, 0.5, Standard_False, 0.5, Standard_True);
                m.Perform();
            } catch (const Standard_Failure&) {
            }
            panelWallCentroids[i][k] = collectFaceTriCentroids(TopoDS::Face(wf), 32ULL);
        }
    }

    const double maxSearchDist = expectedGapMm * 1.5 + 1.0;
    const double shearBoxMargin = maxSearchDist * 4.0 + 10.0;
    const double minValidDist = std::max(0.05, expectedGapMm * 0.2);
    double sumDist = 0.0;
    double minDist = std::numeric_limits<double>::infinity();
    double maxDist = 0.0;

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1ULL; j < n; ++j) {
            bool pairMeasured = false;
            for (size_t faIdx = 0; faIdx < panels[i].seamWallFaces.size(); ++faIdx) {
                const TopoDS_Face fa = TopoDS::Face(panels[i].seamWallFaces[faIdx]);
                BRepAdaptor_Surface surfA(fa, Standard_False);
                BRepTopAdaptor_FClass2d fclass(fa, 1e-5);

                std::vector<std::pair<double, double>> uvSamples;
                TopLoc_Location locA;
                Handle(Poly_Triangulation) triA = BRep_Tool::Triangulation(fa, locA);
                if (!triA.IsNull() && triA->NbTriangles() > 0) {
                    const int nbT = triA->NbTriangles();
                    const int stride = std::max(1, nbT / 24);
                    const gp_Trsf trsfA = locA.Transformation();
                    Handle(Geom_Surface) gSurfA = BRep_Tool::Surface(fa);
                    ShapeAnalysis_Surface sasA(gSurfA);
                    for (int ti = 1; ti <= nbT && uvSamples.size() < 24ULL; ti += stride) {
                        Standard_Integer n1 = 0, n2 = 0, n3 = 0;
                        triA->Triangle(ti).Get(n1, n2, n3);
                        gp_Pnt2d uv;
                        if (triA->HasUVNodes()) {
                            const gp_Pnt2d a = triA->UVNode(n1);
                            const gp_Pnt2d b = triA->UVNode(n2);
                            const gp_Pnt2d c = triA->UVNode(n3);
                            uv = gp_Pnt2d((a.X() + b.X() + c.X()) / 3.0, (a.Y() + b.Y() + c.Y()) / 3.0);
                        } else {
                            gp_Pnt p1 = triA->Node(n1), p2 = triA->Node(n2), p3 = triA->Node(n3);
                            if (!locA.IsIdentity()) {
                                p1.Transform(trsfA);
                                p2.Transform(trsfA);
                                p3.Transform(trsfA);
                            }
                            const gp_Pnt mid((p1.X() + p2.X() + p3.X()) / 3.0,
                                             (p1.Y() + p2.Y() + p3.Y()) / 3.0,
                                             (p1.Z() + p2.Z() + p3.Z()) / 3.0);
                            uv = sasA.ValueOfUV(mid, 1e-4);
                        }
                        if (fclass.Perform(uv) == TopAbs_IN) {
                            uvSamples.emplace_back(uv.X(), uv.Y());
                        }
                    }
                }
                if (uvSamples.empty()) {
                    Standard_Real u0 = 0, u1 = 0, v0 = 0, v1 = 0;
                    BRepTools::UVBounds(fa, u0, u1, v0, v1);
                    static constexpr double kUFracs[5] = {0.15, 0.325, 0.5, 0.675, 0.85};
                    static constexpr double kVFracs[3] = {0.25, 0.5, 0.75};
                    for (double uf : kUFracs) {
                        for (double vf : kVFracs) {
                            const double u = u0 + uf * (u1 - u0);
                            const double v = v0 + vf * (v1 - v0);
                            if (fclass.Perform(gp_Pnt2d(u, v)) == TopAbs_IN) {
                                uvSamples.emplace_back(u, v);
                            }
                        }
                    }
                }

                for (const auto& uvPair : uvSamples) {
                    const gp_Pnt gpA = surfA.Value(uvPair.first, uvPair.second);
                    const Eigen::Vector3d pA(gpA.X(), gpA.Y(), gpA.Z());
                    Eigen::Vector3d nA;
                    if (!faceNormalAtUv(fa, uvPair.first, uvPair.second, nA)) continue;

                    const bool isExtrudedWall = (std::abs(nA.dot(dHat)) < 0.05);
                    const Eigen::Vector3d tanDir = isExtrudedWall ? dHat.cross(nA).normalized() : Eigen::Vector3d::Zero();

                    for (size_t fbIdx = 0; fbIdx < panels[j].seamWallFaces.size(); ++fbIdx) {
                        if (!boxContainsWithMargin(panelWallBoxes[j][fbIdx], pA, shearBoxMargin)) {
                            continue;
                        }
                        const TopoDS_Face fb = TopoDS::Face(panels[j].seamWallFaces[fbIdx]);
                        double d = 0.0;
                        bool hit = false;
                        if (boxContainsWithMargin(panelWallBoxes[j][fbIdx], pA, maxSearchDist)) {
                            hit = evaluateOpposingWallDist(pA, nA, fb, minValidDist, maxSearchDist, d);
                        }
                        // Fallback for sheared opposing walls (tilted projection plane or steep >37 deg fairing flank):
                        // shift pA along the wall's extrusion ruling dHat to match fb's height at the same cut station.
                        if (!hit && isExtrudedWall && !panelWallCentroids[j][fbIdx].empty()) {
                            double bestStationErr = std::numeric_limits<double>::infinity();
                            double bestWShift = 0.0;
                            bool foundStation = false;
                            for (const auto& qB : panelWallCentroids[j][fbIdx]) {
                                const Eigen::Vector3d rel = qB - pA;
                                const double dPerp = rel.dot(nA);
                                if (dPerp < minValidDist || dPerp > maxSearchDist) continue;
                                const double dW = rel.dot(dHat);
                                if (std::abs(dW) > shearBoxMargin) continue;
                                const double dTan = std::abs(rel.dot(tanDir));
                                if (dTan < bestStationErr) {
                                    bestStationErr = dTan;
                                    bestWShift = dW;
                                    foundStation = true;
                                }
                            }
                            if (foundStation && bestStationErr <= 5.0) {
                                const Eigen::Vector3d pShifted = pA + bestWShift * dHat;
                                hit = evaluateOpposingWallDist(pShifted, nA, fb, minValidDist, maxSearchDist, d);
                            }
                        }
                        if (hit) {
                            minDist = std::min(minDist, d);
                            maxDist = std::max(maxDist, d);
                            sumDist += d;
                            out.sampleCount++;
                            pairMeasured = true;
                        }
                    }
                }
            }
            if (pairMeasured) out.pairCount++;
        }
    }

    if (out.sampleCount > 0) {
        out.minMm = minDist;
        out.maxMm = maxDist;
        out.meanMm = sumDist / static_cast<double>(out.sampleCount);
    }
    return out;
}

GapMeasurementSummary measureShellPanelSeamGaps(const std::vector<SplitPanelPiece>& panels,
                                                const ProjectionPlaneFrame& plane,
                                                const Eigen::Vector3d& projDir,
                                                double expectedGapMm)
{
    GapMeasurementSummary out;
    const size_t n = panels.size();
    if (n < 2ULL) return out;

    struct SampledSeg2D {
        Eigen::Vector2d p0;
        Eigen::Vector2d p1;
        Eigen::Vector2d tangent2d;
    };
    std::vector<std::vector<SampledSeg2D>> panelSegs(n);

    for (size_t i = 0; i < n; ++i) {
        TopTools_IndexedDataMapOfShapeListOfShape e2f;
        TopExp::MapShapesAndAncestors(panels[i].shape, TopAbs_EDGE, TopAbs_FACE, e2f);
        for (int ei = 1; ei <= e2f.Extent(); ++ei) {
            if (e2f.FindFromIndex(ei).Extent() != 1) continue; // Free boundary edge only
            const TopoDS_Edge edge = TopoDS::Edge(e2f.FindKey(ei));
            if (BRep_Tool::Degenerated(edge)) continue;
            try {
                BRepAdaptor_Curve c(edge);
                const double f = c.FirstParameter(), l = c.LastParameter();
                if (l <= f + 1e-9) continue;
                constexpr int kSub = 8;
                Eigen::Vector2d prevUv;
                bool hasPrev = false;
                for (int s = 0; s <= kSub; ++s) {
                    const gp_Pnt p = c.Value(f + (l - f) * static_cast<double>(s) / static_cast<double>(kSub));
                    Eigen::Vector2d uv;
                    double w = 0.0;
                    projectWorldPointAlongDir(plane, projDir, Eigen::Vector3d(p.X(), p.Y(), p.Z()), uv, w);
                    if (hasPrev) {
                        const Eigen::Vector2d d = uv - prevUv;
                        if (d.norm() > 1e-4) {
                            panelSegs[i].push_back({prevUv, uv, d.normalized()});
                        }
                    }
                    prevUv = uv;
                    hasPrev = true;
                }
            } catch (const Standard_Failure&) {
                continue;
            }
        }
    }

    const double maxSearch = expectedGapMm * 1.35 + 0.5;
    const double minSearch = std::max(0.1, expectedGapMm * 0.5);
    double sumDist = 0.0;
    double minDist = std::numeric_limits<double>::infinity();
    double maxDist = 0.0;

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1ULL; j < n; ++j) {
            bool pairMeasured = false;
            for (const auto& sa : panelSegs[i]) {
                const Eigen::Vector2d midA = 0.5 * (sa.p0 + sa.p1);
                double bestD = maxSearch + 1.0;
                for (const auto& sb : panelSegs[j]) {
                    if (std::abs(sa.tangent2d.dot(sb.tangent2d)) < 0.98) continue;
                    const Eigen::Vector2d ab = sb.p1 - sb.p0;
                    const double len2 = ab.squaredNorm();
                    if (len2 < 1e-12) continue;
                    const double t = (midA - sb.p0).dot(ab) / len2;
                    if (t <= 0.02 || t >= 0.98) continue;
                    const Eigen::Vector2d foot = sb.p0 + t * ab;
                    const Eigen::Vector2d delta = foot - midA;
                    const double d = delta.norm();
                    if (d < minSearch || d > maxSearch) continue;
                    if (std::abs((delta / d).dot(sa.tangent2d)) > 0.05) continue;
                    bestD = std::min(bestD, d);
                }
                if (bestD <= maxSearch) {
                    minDist = std::min(minDist, bestD);
                    maxDist = std::max(maxDist, bestD);
                    sumDist += bestD;
                    out.sampleCount++;
                    pairMeasured = true;
                }
            }
            if (pairMeasured) out.pairCount++;
        }
    }

    if (out.sampleCount > 0) {
        out.minMm = minDist;
        out.maxMm = maxDist;
        out.meanMm = sumDist / static_cast<double>(out.sampleCount);
    }
    return out;
}

} // namespace

GapMeasurementSummary measureOppositeSeamGaps(
    const std::vector<SplitPanelPiece>& panels,
    const ProjectionPlaneFrame& plane,
    const Eigen::Vector3d& projDir,
    double expectedGapMm)
{
    if (panels.size() < 2ULL) return {};
    if (panels.front().isSolid) {
        return measureSolidPanelSeamGaps(panels, projDir, expectedGapMm);
    }
    return measureShellPanelSeamGaps(panels, plane, projDir, expectedGapMm);
}

} // namespace TubeCAD::SurfaceBRep::Detail
