// libs/TubeCAD.SurfaceBRep/src/PanelUidMatcher.cpp
// Layer 2 headless panel geometric signatures, 2D oriented minimum panel width (convex hull calipers),
// and exact NaN-safe Hungarian panelUid matching across Master Shell rebuilds.

#include "PanelUidMatcher.h"
#include "OcctFootprintValidator.h"

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <unordered_set>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

double cross2D(const Eigen::Vector2d& o, const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}

std::vector<Eigen::Vector2d> buildConvexHull2D(std::vector<Eigen::Vector2d> pts)
{
    if (pts.size() <= 2ULL) return pts;
    std::sort(pts.begin(), pts.end(), [](const Eigen::Vector2d& a, const Eigen::Vector2d& b) {
        if (a.x() != b.x()) return a.x() < b.x();
        return a.y() < b.y();
    });
    pts.erase(std::unique(pts.begin(), pts.end(), [](const Eigen::Vector2d& a, const Eigen::Vector2d& b) {
        return (a - b).squaredNorm() < 1e-12;
    }), pts.end());
    if (pts.size() <= 2ULL) return pts;

    std::vector<Eigen::Vector2d> hull;
    hull.reserve(pts.size() * 2ULL);
    for (const auto& p : pts) {
        while (hull.size() >= 2ULL && cross2D(hull[hull.size() - 2ULL], hull.back(), p) <= 0.0) {
            hull.pop_back();
        }
        hull.push_back(p);
    }
    const size_t lowerSize = hull.size();
    for (size_t i = pts.size() - 1ULL; i > 0ULL; --i) {
        const auto& p = pts[i - 1ULL];
        while (hull.size() > lowerSize && cross2D(hull[hull.size() - 2ULL], hull.back(), p) <= 0.0) {
            hull.pop_back();
        }
        hull.push_back(p);
    }
    if (!hull.empty()) hull.pop_back();
    return hull;
}

std::vector<int> solveHungarianRowsLeqCols(const std::vector<std::vector<double>>& cost)
{
    const int r = static_cast<int>(cost.size());
    if (r == 0) return {};
    const int c = static_cast<int>(cost.front().size());
    if (c == 0) return std::vector<int>(static_cast<size_t>(r), -1);

    constexpr double kInf = std::numeric_limits<double>::infinity();
    constexpr double kBadCost = 1e9;
    std::vector<double> u(static_cast<size_t>(r + 1), 0.0);
    std::vector<double> v(static_cast<size_t>(c + 1), 0.0);
    std::vector<int> p(static_cast<size_t>(c + 1), 0);
    std::vector<int> way(static_cast<size_t>(c + 1), 0);

    for (int i = 1; i <= r; ++i) {
        p[0] = i;
        int j0 = 0;
        std::vector<double> minv(static_cast<size_t>(c + 1), kInf);
        std::vector<bool> used(static_cast<size_t>(c + 1), false);
        bool aborted = false;
        do {
            used[static_cast<size_t>(j0)] = true;
            const int i0 = p[static_cast<size_t>(j0)];
            double delta = kInf;
            int j1 = 0;
            for (int j = 1; j <= c; ++j) {
                if (used[static_cast<size_t>(j)]) continue;
                double raw = cost[static_cast<size_t>(i0 - 1)][static_cast<size_t>(j - 1)];
                if (!std::isfinite(raw)) raw = kBadCost;
                const double cur = raw - u[static_cast<size_t>(i0)] - v[static_cast<size_t>(j)];
                if (cur < minv[static_cast<size_t>(j)]) {
                    minv[static_cast<size_t>(j)] = cur;
                    way[static_cast<size_t>(j)] = j0;
                }
                if (minv[static_cast<size_t>(j)] < delta) {
                    delta = minv[static_cast<size_t>(j)];
                    j1 = j;
                }
            }
            if (j1 == 0 || !std::isfinite(delta)) {
                aborted = true;
                break;
            }
            for (int j = 0; j <= c; ++j) {
                if (used[static_cast<size_t>(j)]) {
                    u[static_cast<size_t>(p[static_cast<size_t>(j)])] += delta;
                    v[static_cast<size_t>(j)] -= delta;
                } else {
                    minv[static_cast<size_t>(j)] -= delta;
                }
            }
            j0 = j1;
        } while (p[static_cast<size_t>(j0)] != 0);

        if (aborted) continue;
        do {
            const int j1 = way[static_cast<size_t>(j0)];
            p[static_cast<size_t>(j0)] = p[static_cast<size_t>(j1)];
            j0 = j1;
        } while (j0 != 0);
    }

    std::vector<int> assignment(static_cast<size_t>(r), -1);
    for (int j = 1; j <= c; ++j) {
        if (p[static_cast<size_t>(j)] > 0) {
            assignment[static_cast<size_t>(p[static_cast<size_t>(j)] - 1)] = j - 1;
        }
    }
    return assignment;
}

void sortPanelIndicesSpatially(const std::vector<PanelSignature>& panels, std::vector<size_t>& indices)
{
    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        const auto& ca = panels[a].normalizedCentroid;
        const auto& cb = panels[b].normalizedCentroid;
        const double axVal = std::isfinite(ca.x()) ? ca.x() : 0.0;
        const double bxVal = std::isfinite(cb.x()) ? cb.x() : 0.0;
        const int ax = static_cast<int>(std::llround(axVal * 1000.0));
        const int bx = static_cast<int>(std::llround(bxVal * 1000.0));
        if (ax != bx) return ax < bx;
        const double ayVal = std::isfinite(ca.y()) ? ca.y() : 0.0;
        const double byVal = std::isfinite(cb.y()) ? cb.y() : 0.0;
        const int ay = static_cast<int>(std::llround(ayVal * 1000.0));
        const int by = static_cast<int>(std::llround(byVal * 1000.0));
        if (ay != by) return ay < by;
        const double azVal = std::isfinite(ca.z()) ? ca.z() : 0.0;
        const double bzVal = std::isfinite(cb.z()) ? cb.z() : 0.0;
        return azVal < bzVal;
    });
}

} // namespace

ShapeGeometryStats computeShapeGeometryStats(const TopoDS_Shape& shape, bool isSolid)
{
    ShapeGeometryStats st;
    if (shape.IsNull()) return st;
    try {
        GProp_GProps surfProps;
        BRepGProp::SurfaceProperties(shape, surfProps);
        st.surfaceAreaMm2 = std::max(0.0, surfProps.Mass());
        const gp_Pnt c = surfProps.CentreOfMass();
        st.centroid = Eigen::Vector3d(c.X(), c.Y(), c.Z());

        if (isSolid) {
            GProp_GProps volProps;
            BRepGProp::VolumeProperties(shape, volProps);
            st.volumeMm3 = std::abs(volProps.Mass());
            if (st.volumeMm3 > 1e-9) {
                const gp_Pnt vc = volProps.CentreOfMass();
                st.centroid = Eigen::Vector3d(vc.X(), vc.Y(), vc.Z());
            }
        }

        Bnd_Box box;
        BRepBndLib::AddOptimal(shape, box, Standard_True, Standard_False);
        if (!box.IsVoid()) {
            Standard_Real x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
            box.Get(x0, y0, z0, x1, y1, z1);
            st.bboxMin = Eigen::Vector3d(x0, y0, z0);
            st.bboxMax = Eigen::Vector3d(x1, y1, z1);
            st.hasBbox = true;
        }
    } catch (const Standard_Failure&) {
        // Return partial stats
    }
    return st;
}

double computeMinProjectedExtentMm(const TopoDS_Shape& shape,
                                   const ProjectionPlaneFrame& plane,
                                   const Eigen::Vector3d& projDir)
{
    if (shape.IsNull() || !plane.isValid()) return 0.0;
    try {
        BRepMesh_IncrementalMesh mesher(shape, 1.0, Standard_False, 0.5, Standard_True);
        mesher.Perform();
    } catch (const Standard_Failure&) {
    }

    std::vector<Eigen::Vector2d> pts2;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(exp.Current()), loc);
        if (tri.IsNull() || tri->NbNodes() == 0) continue;
        const gp_Trsf trsf = loc.Transformation();
        const int nNodes = tri->NbNodes();
        pts2.reserve(pts2.size() + static_cast<size_t>(nNodes));
        for (int i = 1; i <= nNodes; ++i) {
            gp_Pnt gp = tri->Node(i);
            if (!loc.IsIdentity()) gp.Transform(trsf);
            Eigen::Vector2d uv;
            double w = 0.0;
            if (projectWorldPointAlongDir(plane, projDir, Eigen::Vector3d(gp.X(), gp.Y(), gp.Z()), uv, w)) {
                pts2.push_back(uv);
            }
        }
    }
    if (pts2.size() < 3ULL) {
        for (TopExp_Explorer vExp(shape, TopAbs_VERTEX); vExp.More(); vExp.Next()) {
            const gp_Pnt gp = BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current()));
            Eigen::Vector2d uv;
            double w = 0.0;
            if (projectWorldPointAlongDir(plane, projDir, Eigen::Vector3d(gp.X(), gp.Y(), gp.Z()), uv, w)) {
                pts2.push_back(uv);
            }
        }
    }
    if (pts2.size() < 3ULL) return 0.0;

    // Exact minimum oriented width via convex hull edge calipers (catches diagonal narrow strips!)
    const std::vector<Eigen::Vector2d> hull = buildConvexHull2D(std::move(pts2));
    if (hull.size() < 3ULL) return 0.0;

    double minWidth = std::numeric_limits<double>::infinity();
    const size_t nh = hull.size();
    for (size_t i = 0; i < nh; ++i) {
        const Eigen::Vector2d e = hull[(i + 1ULL) % nh] - hull[i];
        const double len = e.norm();
        if (len < 1e-9) continue;
        const Eigen::Vector2d n(-e.y() / len, e.x() / len);
        double pMin = std::numeric_limits<double>::infinity();
        double pMax = -std::numeric_limits<double>::infinity();
        for (const auto& q : hull) {
            const double proj = q.dot(n);
            pMin = std::min(pMin, proj);
            pMax = std::max(pMax, proj);
        }
        minWidth = std::min(minWidth, pMax - pMin);
    }
    return std::isfinite(minWidth) ? minWidth : 0.0;
}

PanelSignature buildPanelSignature(const ShapeGeometryStats& panelStats,
                                   const Eigen::Vector3d& masterBboxMin,
                                   const Eigen::Vector3d& masterBboxMax,
                                   double totalPanelsAreaMm2)
{
    PanelSignature sig;
    sig.surfaceAreaMm2 = panelStats.surfaceAreaMm2;
    sig.volumeMm3 = panelStats.volumeMm3;
    sig.normalizedArea = (totalPanelsAreaMm2 > 1e-9)
        ? (panelStats.surfaceAreaMm2 / totalPanelsAreaMm2)
        : 0.0;
    const Eigen::Vector3d span = (masterBboxMax - masterBboxMin).cwiseMax(Eigen::Vector3d::Constant(1e-6));
    sig.normalizedCentroid = (panelStats.centroid - masterBboxMin).cwiseQuotient(span);
    return sig;
}

std::vector<int> solveHungarianMinCost(const std::vector<std::vector<double>>& costMatrix)
{
    const size_t m = costMatrix.size();
    if (m == 0ULL) return {};
    const size_t n = costMatrix.front().size();
    if (n == 0ULL) return std::vector<int>(m, -1);

    if (m <= n) {
        return solveHungarianRowsLeqCols(costMatrix);
    }

    std::vector<std::vector<double>> trans(n, std::vector<double>(m, 0.0));
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = 0; j < n; ++j) {
            trans[j][i] = costMatrix[i][j];
        }
    }
    const std::vector<int> colToRow = solveHungarianRowsLeqCols(trans);
    std::vector<int> rowToCol(m, -1);
    for (size_t j = 0; j < n; ++j) {
        if (colToRow[j] >= 0 && static_cast<size_t>(colToRow[j]) < m) {
            rowToCol[static_cast<size_t>(colToRow[j])] = static_cast<int>(j);
        }
    }
    return rowToCol;
}

std::vector<uint64_t> matchPanelUidsHungarian(
    const std::vector<PanelSignature>& previousPanels,
    const std::vector<PanelSignature>& newPanels,
    uint64_t nextUidSeed)
{
    const size_t nNew = newPanels.size();
    std::vector<uint64_t> assigned(nNew, 0ULL);
    if (nNew == 0ULL) return assigned;

    uint64_t nextUid = std::max<uint64_t>(nextUidSeed, 1ULL);
    for (const auto& prev : previousPanels) {
        if (prev.panelUid >= nextUid) nextUid = prev.panelUid + 1ULL;
    }

    if (!previousPanels.empty()) {
        const size_t nPrev = previousPanels.size();
        constexpr double kUnmatchableCost = 1e6;
        std::vector<std::vector<double>> cost(nPrev, std::vector<double>(nNew, kUnmatchableCost));
        for (size_t i = 0; i < nPrev; ++i) {
            const auto& pp = previousPanels[i];
            if (pp.panelUid == 0ULL || !pp.normalizedCentroid.allFinite() || !std::isfinite(pp.normalizedArea)) {
                continue;
            }
            for (size_t j = 0; j < nNew; ++j) {
                const auto& np = newPanels[j];
                if (!np.normalizedCentroid.allFinite() || !std::isfinite(np.normalizedArea)) {
                    continue;
                }
                const double dCent = (pp.normalizedCentroid - np.normalizedCentroid).norm();
                const double dArea = std::abs(pp.normalizedArea - np.normalizedArea);
                const double cVal = dCent + 0.5 * dArea;
                if (std::isfinite(cVal)) cost[i][j] = cVal;
            }
        }

        constexpr double kMaxMatchCost = 0.75;
        const std::vector<int> prevToNew = solveHungarianMinCost(cost);
        std::unordered_set<uint64_t> usedUids;
        for (size_t i = 0; i < nPrev; ++i) {
            const int j = prevToNew[i];
            const uint64_t uid = previousPanels[i].panelUid;
            if (uid == 0ULL || usedUids.count(uid) > 0ULL) continue;
            if (j >= 0 && static_cast<size_t>(j) < nNew && cost[i][static_cast<size_t>(j)] <= kMaxMatchCost) {
                assigned[static_cast<size_t>(j)] = uid;
                usedUids.insert(uid);
            }
        }
    }

    // Assign fresh deterministic UIDs in spatial centroid order to all unmatched new panels
    std::vector<size_t> unmatched;
    for (size_t j = 0; j < nNew; ++j) {
        if (assigned[j] == 0ULL) unmatched.push_back(j);
    }
    sortPanelIndicesSpatially(newPanels, unmatched);
    for (size_t idx : unmatched) {
        assigned[idx] = nextUid++;
    }
    return assigned;
}

} // namespace TubeCAD::SurfaceBRep::Detail
