// libs/TubeCAD.SurfaceBRep/src/OcctSketchCurveValidator.cpp
// Layer 2 headless sketch curve completeness validation, 2D region classification,
// projection direction resolution, and redundant edge knot cleanup.

#include "OcctCutStripBuilder.h"
#include "OcctFootprintValidator.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_Ellipse.hxx>
#include <Standard_Failure.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return a.x() * b.y() - a.y() * b.x();
}

double distSqPointToSegment2D(const Eigen::Vector2d& p,
                              const Eigen::Vector2d& a,
                              const Eigen::Vector2d& b,
                              Eigen::Vector2d* outClosest = nullptr) noexcept
{
    const Eigen::Vector2d ab = b - a;
    const double len2 = ab.squaredNorm();
    double t = 0.0;
    if (len2 > 1e-18) {
        t = std::clamp((p - a).dot(ab) / len2, 0.0, 1.0);
    }
    const Eigen::Vector2d q = a + t * ab;
    if (outClosest) *outClosest = q;
    return (p - q).squaredNorm();
}

bool pointInSinglePolygon2D(const Eigen::Vector2d& p, const std::vector<Eigen::Vector2d>& pts)
{
    const size_t n = pts.size();
    if (n < 3ULL) return false;
    bool inside = false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const Eigen::Vector2d& pi = pts[i];
        const Eigen::Vector2d& pj = pts[j];
        if ((pi.y() > p.y()) != (pj.y() > p.y())) {
            const double xInter = pj.x() + (p.y() - pj.y()) * (pi.x() - pj.x()) / (pi.y() - pj.y());
            if (p.x() < xInter) inside = !inside;
        }
    }
    return inside;
}

bool isSmoothCurvedPolyline(const std::vector<Eigen::Vector2d>& pts, bool closed)
{
    if (pts.size() < 12ULL) return false;
    const size_t n = pts.size();
    const size_t segs = closed ? n : (n - 1ULL);
    double minSeg = std::numeric_limits<double>::infinity();
    double maxSeg = 0.0;
    for (size_t i = 0; i < segs; ++i) {
        const double l = (pts[(i + 1ULL) % n] - pts[i]).norm();
        if (l < 1e-6) return false;
        minSeg = std::min(minSeg, l);
        maxSeg = std::max(maxSeg, l);
    }
    if (maxSeg > 3.5 * minSeg) return false;

    const size_t start = closed ? 0ULL : 1ULL;
    const size_t end = closed ? n : (n - 1ULL);
    constexpr double kMaxTurnCos = 0.951056516; // cos(18 deg)
    for (size_t i = start; i < end; ++i) {
        const Eigen::Vector2d& prev = pts[(i + n - 1ULL) % n];
        const Eigen::Vector2d& curr = pts[i];
        const Eigen::Vector2d& next = pts[(i + 1ULL) % n];
        const Eigen::Vector2d d0 = curr - prev;
        const Eigen::Vector2d d1 = next - curr;
        const double l0 = d0.norm();
        const double l1 = d1.norm();
        if (l0 < 1e-6 || l1 < 1e-6) return false;
        if (std::max(l0, l1) > 2.2 * std::min(l0, l1)) return false;
        if (d0.dot(d1) / (l0 * l1) < kMaxTurnCos) return false;
    }
    return true;
}

bool tryBuildAnalyticCircleOrEllipseWireXY(const std::vector<Eigen::Vector2d>& pts,
                                           TopoDS_Wire& outWire)
{
    constexpr double kTwoPi = 6.28318530717958647692;
    constexpr double kPi = 3.14159265358979323846;
    if (pts.size() < 24ULL) return false;
    Eigen::Vector2d minP = pts.front(), maxP = pts.front();
    for (const auto& p : pts) {
        minP = minP.cwiseMin(p);
        maxP = maxP.cwiseMax(p);
    }
    const Eigen::Vector2d c = 0.5 * (minP + maxP);
    const double rx = 0.5 * (maxP.x() - minP.x());
    const double ry = 0.5 * (maxP.y() - minP.y());
    if (rx < 1e-3 || ry < 1e-3) return false;

    double totalSignedAngle = 0.0;
    double prevAng = 0.0;
    const size_t n = pts.size();
    for (size_t i = 0; i <= n; ++i) {
        const auto& p = pts[i % n];
        const double nx = (p.x() - c.x()) / rx;
        const double ny = (p.y() - c.y()) / ry;
        if (i < n && std::abs(std::hypot(nx, ny) - 1.0) * std::max(rx, ry) > 1e-2) return false;
        const double ang = std::atan2(ny, nx);
        if (i > 0ULL) {
            double da = ang - prevAng;
            while (da > kPi) da -= kTwoPi;
            while (da < -kPi) da += kTwoPi;
            if (std::abs(da) > 0.2706) return false; // > 15.5 deg step -> polygon or chord-cut arc!
            totalSignedAngle += da;
        }
        prevAng = ang;
    }
    if (std::abs(std::abs(totalSignedAngle) - kTwoPi) > 0.02) return false;

    try {
        Handle(Geom_Curve) curve;
        if (std::abs(rx - ry) <= 1e-4) {
            curve = new Geom_Circle(gp_Ax2(gp_Pnt(c.x(), c.y(), 0.0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)),
                                    0.5 * (rx + ry));
        } else if (rx > ry) {
            curve = new Geom_Ellipse(gp_Ax2(gp_Pnt(c.x(), c.y(), 0.0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)), rx, ry);
        } else {
            curve = new Geom_Ellipse(gp_Ax2(gp_Pnt(c.x(), c.y(), 0.0), gp_Dir(0, 0, 1), gp_Dir(0, 1, 0)), ry, rx);
        }
        BRepBuilderAPI_MakeEdge em(curve);
        if (!em.IsDone()) return false;
        BRepBuilderAPI_MakeWire wm(em.Edge());
        if (!wm.IsDone()) return false;
        outWire = wm.Wire();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool splineStaysCloseToPolyline(const Handle(Geom_BSplineCurve)& bsc,
                                const std::vector<Eigen::Vector2d>& pts,
                                bool closed)
{
    if (bsc.IsNull()) return false;
    const int nK = bsc->NbKnots();
    const size_t segs = closed ? pts.size() : (pts.size() - 1ULL);
    if (nK < static_cast<int>(segs) + 1) return false;
    for (size_t i = 0; i < segs; ++i) {
        const double uMid = 0.5 * (bsc->Knot(static_cast<int>(i) + 1) + bsc->Knot(static_cast<int>(i) + 2));
        const gp_Pnt gp = bsc->Value(uMid);
        const Eigen::Vector2d a = pts[i];
        const Eigen::Vector2d b = pts[(i + 1ULL) % pts.size()];
        const double segLen = (b - a).norm();
        const double dev = (Eigen::Vector2d(gp.X(), gp.Y()) - 0.5 * (a + b)).norm();
        if (dev > std::min(0.15 * segLen, 0.5)) return false;
    }
    return true;
}

} // namespace

bool buildWireXYFromPolyline(const std::vector<Eigen::Vector2d>& pts,
                             bool closed,
                             TopoDS_Wire& outWire)
{
    if (pts.size() < (closed ? 3ULL : 2ULL)) return false;
    if (closed && tryBuildAnalyticCircleOrEllipseWireXY(pts, outWire)) return true;
    try {
        if (isSmoothCurvedPolyline(pts, closed)) {
            const int n = static_cast<int>(pts.size());
            Handle(TColgp_HArray1OfPnt) arr = new TColgp_HArray1OfPnt(1, n);
            for (int i = 0; i < n; ++i) {
                const auto& p = pts[static_cast<size_t>(i)];
                arr->SetValue(i + 1, gp_Pnt(p.x(), p.y(), 0.0));
            }
            GeomAPI_Interpolate interp(arr, closed ? Standard_True : Standard_False, 1e-6);
            interp.Perform();
            if (interp.IsDone() && splineStaysCloseToPolyline(interp.Curve(), pts, closed)) {
                BRepBuilderAPI_MakeEdge em(interp.Curve());
                if (em.IsDone()) {
                    BRepBuilderAPI_MakeWire wm(em.Edge());
                    if (wm.IsDone()) {
                        outWire = wm.Wire();
                        return true;
                    }
                }
            }
        }
        BRepBuilderAPI_MakeWire wm;
        const size_t n = pts.size();
        const size_t segs = closed ? n : (n - 1ULL);
        for (size_t i = 0; i < segs; ++i) {
            const auto& a = pts[i];
            const auto& b = pts[(i + 1ULL) % n];
            if ((b - a).norm() < 1e-6) continue;
            BRepBuilderAPI_MakeEdge em(gp_Pnt(a.x(), a.y(), 0.0), gp_Pnt(b.x(), b.y(), 0.0));
            if (!em.IsDone()) return false;
            wm.Add(em.Edge());
        }
        if (!wm.IsDone()) return false;
        outWire = wm.Wire();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

CurveValidationOutput validateSketchCurvesCompleteness(
    const ProjectedFootprint2D& footprint,
    const std::vector<SketchCurve2D>& rawCurves,
    bool forwardOnly,
    double snapTolMm,
    double boundaryMarginMm)
{
    CurveValidationOutput out;
    if (rawCurves.empty()) {
        out.validInput = false;
        out.errorMessage = "Sketch curve list is empty.";
        return out;
    }

    for (size_t ci = 0; ci < rawCurves.size(); ++ci) {
        const auto& rc = rawCurves[ci];
        if (rc.points.size() < 2ULL) {
            out.validInput = false;
            out.errorMessage = "Sketch curve " + std::to_string(ci) + " has fewer than 2 points.";
            return out;
        }
        SketchCurve2D clean;
        clean.closed = rc.closed;
        for (const auto& pt : rc.points) {
            if (!pt.allFinite()) {
                out.validInput = false;
                out.errorMessage = "Sketch curve " + std::to_string(ci) + " contains non-finite coordinates.";
                return out;
            }
            if (clean.points.empty() || (pt - clean.points.back()).norm() > 1e-4) {
                clean.points.push_back(pt);
            }
        }
        if (clean.points.size() >= 3ULL && (clean.points.front() - clean.points.back()).norm() <= 1e-3) {
            clean.closed = true;
            clean.points.pop_back();
        }
        if (clean.closed && clean.points.size() < 3ULL) {
            out.validInput = false;
            out.errorMessage = "Closed sketch curve " + std::to_string(ci) + " has fewer than 3 distinct points.";
            return out;
        }
        if (!clean.closed && clean.points.size() < 2ULL) {
            out.validInput = false;
            out.errorMessage = "Open sketch curve " + std::to_string(ci) + " is degenerate (zero length).";
            return out;
        }
        out.cleanedCurves.push_back(std::move(clean));
    }

    const size_t nCurves = out.cleanedCurves.size();
    out.startSnappedToOther.assign(nCurves, false);
    out.endSnappedToOther.assign(nCurves, false);

    const double snapTol2 = snapTolMm * snapTolMm;
    auto trySnapToOtherCurve = [&](size_t skipIdx, const Eigen::Vector2d& p, Eigen::Vector2d& snappedPt) -> bool {
        double bestD2 = snapTol2 + 1.0;
        Eigen::Vector2d bestQ = p;
        for (size_t j = 0; j < nCurves; ++j) {
            if (j == skipIdx) continue;
            const auto& other = out.cleanedCurves[j];
            const size_t m = other.points.size();
            const size_t segCount = other.closed ? m : (m - 1ULL);
            for (size_t s = 0; s < segCount; ++s) {
                Eigen::Vector2d q;
                const double d2 = distSqPointToSegment2D(p, other.points[s], other.points[(s + 1ULL) % m], &q);
                if (d2 <= snapTol2 && d2 < bestD2) {
                    bestD2 = d2;
                    bestQ = q;
                }
            }
        }
        if (bestD2 <= snapTol2) {
            snappedPt = bestQ;
            return true;
        }
        return false;
    };

    for (size_t i = 0; i < nCurves; ++i) {
        auto& c = out.cleanedCurves[i];
        if (c.closed) continue;

        for (int endIdx = 0; endIdx < 2; ++endIdx) {
            Eigen::Vector2d& ep = (endIdx == 0) ? c.points.front() : c.points.back();
            Eigen::Vector2d snapped;
            if (trySnapToOtherCurve(i, ep, snapped)) {
                ep = snapped;
                if (endIdx == 0) out.startSnappedToOther[i] = true;
                else out.endSnappedToOther[i] = true;
                continue;
            }
            const bool insideOrOn = footprint.pointInsideOrNearFootprint(ep, boundaryMarginMm);
            const bool inHole = !insideOrOn && footprint.pointTrappedInInteriorHole(ep);
            if (insideOrOn || inHole) {
                out.dangling2D.push_back(ep);
                Eigen::Vector3d pt3;
                footprint.liftPointToSurface3D(ep, forwardOnly, pt3);
                out.dangling3D.push_back(pt3);
            }
        }
    }

    for (const auto& c : out.cleanedCurves) {
        const size_t m = c.points.size();
        const size_t segCount = c.closed ? m : (m - 1ULL);
        for (size_t s = 0; s < segCount; ++s) {
            if (footprint.segmentIntersectsFootprint(c.points[s], c.points[(s + 1ULL) % m])) {
                out.hasFootprintIntersection = true;
                out.hasBoundaryCrossing = true;
                break;
            }
        }
        if (out.hasBoundaryCrossing) break;
    }
    if (!out.hasFootprintIntersection && !footprint.tris.empty()) {
        const Eigen::Vector2d sample = (footprint.tris.front().a + footprint.tris.front().b + footprint.tris.front().c) / 3.0;
        if (isPointInsideClosedCurves2D(sample, out.cleanedCurves)) {
            out.hasFootprintIntersection = true;
        }
    }

    out.complete = out.dangling2D.empty();
    if (!out.complete) {
        out.errorMessage = "Open sketch curve has " + std::to_string(out.dangling2D.size()) +
                           " incomplete endpoint(s) inside target footprint.";
    }
    return out;
}

void chainEndToEndSplitCurves(std::vector<SketchCurve2D>& curves,
                              double snapTolMm,
                              std::vector<bool>& outStartTSnapped,
                              std::vector<bool>& outEndTSnapped)
{
    const double tol2 = snapTolMm * snapTolMm;
    bool mergedAny = true;
    while (mergedAny) {
        mergedAny = false;
        double bestAlign = -2.0;
        size_t bestI = 0, bestJ = 0;
        bool bestRevI = false, bestRevJ = false;

        for (size_t i = 0; i < curves.size(); ++i) {
            if (curves[i].closed || curves[i].points.size() < 2ULL) continue;
            for (size_t j = i + 1ULL; j < curves.size(); ++j) {
                if (curves[j].closed || curves[j].points.size() < 2ULL) continue;
                const auto& pi = curves[i].points;
                const auto& pj = curves[j].points;
                struct PairOpt {
                    Eigen::Vector2d ei, ej, ti, tj;
                    bool revI, revJ;
                };
                const PairOpt opts[4] = {
                    {pi.back(),  pj.front(), pi.back() - pi[pi.size() - 2ULL],  pj[1] - pj.front(), false, false},
                    {pi.back(),  pj.back(),  pi.back() - pi[pi.size() - 2ULL],  pj[pj.size() - 2ULL] - pj.back(), false, true},
                    {pi.front(), pj.front(), pi.front() - pi[1],                pj[1] - pj.front(), true, false},
                    {pi.front(), pj.back(),  pi.front() - pi[1],                pj[pj.size() - 2ULL] - pj.back(), true, true}
                };
                for (const auto& op : opts) {
                    if ((op.ei - op.ej).squaredNorm() > tol2) continue;
                    const double li = op.ti.norm(), lj = op.tj.norm();
                    const double align = (li > 1e-9 && lj > 1e-9) ? (op.ti.dot(op.tj) / (li * lj)) : 0.0;
                    if (align > bestAlign) {
                        bestAlign = align;
                        bestI = i; bestJ = j;
                        bestRevI = op.revI; bestRevJ = op.revJ;
                        mergedAny = true;
                    }
                }
            }
        }
        if (mergedAny) {
            auto& ci = curves[bestI].points;
            auto& cj = curves[bestJ].points;
            if (bestRevI) std::reverse(ci.begin(), ci.end());
            if (bestRevJ) std::reverse(cj.begin(), cj.end());
            const Eigen::Vector2d mid = 0.5 * (ci.back() + cj.front());
            ci.back() = mid;
            for (size_t k = 1; k < cj.size(); ++k) {
                if ((cj[k] - ci.back()).norm() > 1e-4) ci.push_back(cj[k]);
            }
            if (ci.size() >= 3ULL && (ci.front() - ci.back()).squaredNorm() <= tol2) {
                curves[bestI].closed = true;
                ci.pop_back();
            }
            curves.erase(curves.begin() + static_cast<std::ptrdiff_t>(bestJ));
        }
    }

    const size_t nC = curves.size();
    outStartTSnapped.assign(nC, false);
    outEndTSnapped.assign(nC, false);
    for (size_t i = 0; i < nC; ++i) {
        if (curves[i].closed || curves[i].points.size() < 2ULL) continue;
        for (int endIdx = 0; endIdx < 2; ++endIdx) {
            Eigen::Vector2d& ep = (endIdx == 0) ? curves[i].points.front() : curves[i].points.back();
            double bestD2 = tol2 + 1.0;
            Eigen::Vector2d bestQ = ep;
            for (size_t j = 0; j < nC; ++j) {
                if (j == i) continue;
                const auto& o = curves[j];
                const size_t m = o.points.size();
                const size_t segs = o.closed ? m : (m - 1ULL);
                for (size_t s = 0; s < segs; ++s) {
                    Eigen::Vector2d q;
                    const double d2 = distSqPointToSegment2D(ep, o.points[s], o.points[(s + 1ULL) % m], &q);
                    if (d2 <= tol2 && d2 < bestD2) {
                        bestD2 = d2;
                        bestQ = q;
                    }
                }
            }
            if (bestD2 <= tol2) {
                ep = bestQ;
                if (endIdx == 0) outStartTSnapped[i] = true;
                else outEndTSnapped[i] = true;
            }
        }
    }
}

bool isPointInsideSingleCurve2D(const Eigen::Vector2d& p, const SketchCurve2D& curve)
{
    return curve.closed && curve.points.size() >= 3ULL && pointInSinglePolygon2D(p, curve.points);
}

bool isPointInsideClosedCurves2D(const Eigen::Vector2d& p,
                                 const std::vector<SketchCurve2D>& curves)
{
    bool inside = false;
    for (const auto& c : curves) {
        if (isPointInsideSingleCurve2D(p, c)) {
            inside = !inside;
        }
    }
    return inside;
}

double signedSideOfOpenCurve2D(const Eigen::Vector2d& p, const SketchCurve2D& curve)
{
    if (curve.points.size() < 2ULL) return 1.0;
    double bestD2 = std::numeric_limits<double>::infinity();
    double bestSign = 1.0;
    for (size_t i = 0; i + 1ULL < curve.points.size(); ++i) {
        const Eigen::Vector2d& a = curve.points[i];
        const Eigen::Vector2d& b = curve.points[i + 1ULL];
        const double d2 = distSqPointToSegment2D(p, a, b);
        if (d2 < bestD2) {
            bestD2 = d2;
            const double cr = cross2D(b - a, p - a);
            bestSign = (cr >= 0.0) ? 1.0 : -1.0;
        }
    }
    return bestSign;
}

} // namespace TubeCAD::SurfaceBRep::Detail
