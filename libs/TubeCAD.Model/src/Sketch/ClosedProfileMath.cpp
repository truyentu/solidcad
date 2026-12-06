// libs/TubeCAD.Model/src/Sketch/ClosedProfileMath.cpp
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Model::Detail {

namespace {

bool finite2(const Eigen::Vector2d& p)
{
    return std::isfinite(p.x()) && std::isfinite(p.y());
}

void intersectLineLine(const RawCurve& a, const RawCurve& b, double tol,
                       std::vector<double>& sa, std::vector<double>& sb, bool* strictCross)
{
    const Eigen::Vector2d dA = a.p1 - a.p0;
    const Eigen::Vector2d dB = b.p1 - b.p0;
    const double lenA = dA.norm();
    const double lenB = dB.norm();
    const double denom = cross2(dA, dB);
    const double tolA = tol / lenA;
    const double tolB = tol / lenB;

    if (std::abs(denom) > 1e-10 * lenA * lenB) {
        const Eigen::Vector2d r = b.p0 - a.p0;
        const double t = cross2(r, dB) / denom;
        const double u = cross2(r, dA) / denom;
        if (t >= -tolA && t <= 1.0 + tolA && u >= -tolB && u <= 1.0 + tolB) {
            const double tc = std::clamp(t, 0.0, 1.0);
            const double uc = std::clamp(u, 0.0, 1.0);
            if ((a.evalParam(tc) - b.evalParam(uc)).norm() <= 2.5 * tol) {
                sa.push_back(tc);
                sb.push_back(uc);
                if (strictCross && t > tolA && t < 1.0 - tolA && u > tolB && u < 1.0 - tolB) {
                    *strictCross = true;
                }
            }
        }
        return;
    }

    const double perpDist = std::abs(cross2(b.p0 - a.p0, dA)) / lenA;
    if (perpDist > tol) return;
    const double t0 = (b.p0 - a.p0).dot(dA) / (lenA * lenA);
    const double t1 = (b.p1 - a.p0).dot(dA) / (lenA * lenA);
    const double tMin = std::min(t0, t1);
    const double tMax = std::max(t0, t1);
    if (tMax < -tolA || tMin > 1.0 + tolA) return;
    if (t0 >= -tolA && t0 <= 1.0 + tolA) sa.push_back(std::clamp(t0, 0.0, 1.0));
    if (t1 >= -tolA && t1 <= 1.0 + tolA) sa.push_back(std::clamp(t1, 0.0, 1.0));
    const double u0 = (a.p0 - b.p0).dot(dB) / (lenB * lenB);
    const double u1 = (a.p1 - b.p0).dot(dB) / (lenB * lenB);
    if (u0 >= -tolB && u0 <= 1.0 + tolB) sb.push_back(std::clamp(u0, 0.0, 1.0));
    if (u1 >= -tolB && u1 <= 1.0 + tolB) sb.push_back(std::clamp(u1, 0.0, 1.0));
    const double overlapLen = (std::min(1.0, tMax) - std::max(0.0, tMin)) * lenA;
    if (strictCross && overlapLen > 2.0 * tol) *strictCross = true;
}

void intersectLineArcOrCircle(const RawCurve& line, const RawCurve& curve, double tol,
                              std::vector<double>& sLine, std::vector<double>& sCurve,
                              bool* strictCross)
{
    const Eigen::Vector2d d = line.p1 - line.p0;
    const double len = d.norm();
    const Eigen::Vector2d dir = d / len;
    const double proj = (curve.center - line.p0).dot(dir);
    const Eigen::Vector2d closest = line.p0 + proj * dir;
    const double h = (curve.center - closest).norm();
    if (h > curve.radius + tol) return;

    const double chordHalf = (h >= curve.radius)
        ? 0.0 : std::sqrt(std::max(0.0, curve.radius * curve.radius - h * h));
    double roots[2];
    int rootCount = 0;
    if (chordHalf <= tol) {
        roots[rootCount++] = proj / len;
    } else {
        roots[rootCount++] = (proj - chordHalf) / len;
        roots[rootCount++] = (proj + chordHalf) / len;
    }

    const double tolT = tol / len;
    const double angTol = tol / std::max(curve.radius, 1e-6);
    for (int k = 0; k < rootCount; ++k) {
        const double t = roots[k];
        if (t < -tolT || t > 1.0 + tolT) continue;
        const double tc = std::clamp(t, 0.0, 1.0);
        const Eigen::Vector2d pt = line.evalParam(tc);
        const double ang = std::atan2(pt.y() - curve.center.y(), pt.x() - curve.center.x());
        double s = 0.0;
        if (!curve.angleToParam(ang, tol, s)) continue;
        if ((pt - curve.evalParam(s)).norm() > 2.5 * tol) continue;
        sLine.push_back(tc);
        sCurve.push_back(s);
        if (strictCross && t > tolT && t < 1.0 - tolT) {
            if (curve.kind == ProfileEdgeKind::FullCircle || (s > angTol && s < curve.sweep - angTol)) {
                *strictCross = true;
            }
        }
    }
}

void intersectArcOrCirclePair(const RawCurve& a, const RawCurve& b, double tol,
                              std::vector<double>& sa, std::vector<double>& sb,
                              bool* strictCross)
{
    const Eigen::Vector2d diff = b.center - a.center;
    const double dist = diff.norm();
    if (dist <= tol) {
        if (std::abs(a.radius - b.radius) > tol) return;
        auto projectEndpoints = [&](const RawCurve& src, const RawCurve& dst, std::vector<double>& sDst) {
            if (src.kind != ProfileEdgeKind::Arc) return;
            const double angs[2] = {src.startAngle, wrap2Pi(src.startAngle + src.sweep)};
            for (double ang : angs) {
                double param = 0.0;
                if (dst.angleToParam(ang, tol, param)) sDst.push_back(param);
            }
        };
        projectEndpoints(b, a, sa);
        projectEndpoints(a, b, sb);
        return;
    }
    if (dist > a.radius + b.radius + tol || dist < std::abs(a.radius - b.radius) - tol) return;

    const double x = (a.radius * a.radius - b.radius * b.radius + dist * dist) / (2.0 * dist);
    const double hSq = a.radius * a.radius - x * x;
    const double h = (hSq <= 0.0) ? 0.0 : std::sqrt(hSq);
    const Eigen::Vector2d uDir = diff / dist;
    const Eigen::Vector2d vDir(-uDir.y(), uDir.x());
    const Eigen::Vector2d mid = a.center + x * uDir;

    Eigen::Vector2d pts[2];
    int ptCount = 0;
    if (h <= tol) {
        pts[ptCount++] = mid;
    } else {
        pts[ptCount++] = mid + h * vDir;
        pts[ptCount++] = mid - h * vDir;
    }

    const double angTolA = tol / std::max(a.radius, 1e-6);
    const double angTolB = tol / std::max(b.radius, 1e-6);
    for (int k = 0; k < ptCount; ++k) {
        const double angA = std::atan2(pts[k].y() - a.center.y(), pts[k].x() - a.center.x());
        const double angB = std::atan2(pts[k].y() - b.center.y(), pts[k].x() - b.center.x());
        double pA = 0.0, pB = 0.0;
        if (!a.angleToParam(angA, tol, pA) || !b.angleToParam(angB, tol, pB)) continue;
        if ((a.evalParam(pA) - b.evalParam(pB)).norm() > 2.5 * tol) continue;
        sa.push_back(pA);
        sb.push_back(pB);
        if (strictCross) {
            const bool intA = (a.kind == ProfileEdgeKind::FullCircle) || (pA > angTolA && pA < a.sweep - angTolA);
            const bool intB = (b.kind == ProfileEdgeKind::FullCircle) || (pB > angTolB && pB < b.sweep - angTolB);
            if (intA && intB) *strictCross = true;
        }
    }
}

bool pointInPolygonWinding(const Eigen::Vector2d& pt, const std::vector<Eigen::Vector2d>& poly)
{
    int wn = 0;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1) % n];
        if (a.y() <= pt.y()) {
            if (b.y() > pt.y() && cross2(b - a, pt - a) > 0.0) ++wn;
        } else {
            if (b.y() <= pt.y() && cross2(b - a, pt - a) < 0.0) --wn;
        }
    }
    return wn != 0;
}

double minDistToPolygonEdges(const Eigen::Vector2d& pt, const std::vector<Eigen::Vector2d>& poly)
{
    double bestSq = std::numeric_limits<double>::max();
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1) % n];
        const Eigen::Vector2d ab = b - a;
        const double lenSq = ab.squaredNorm();
        const double t = (lenSq > 1e-18) ? std::clamp((pt - a).dot(ab) / lenSq, 0.0, 1.0) : 0.0;
        const double dSq = (pt - (a + t * ab)).squaredNorm();
        if (dSq < bestSq) bestSq = dSq;
    }
    return std::sqrt(bestSq);
}

Eigen::Vector2d findStrictlyInteriorPoint(const std::vector<ProfileEdge2D>& edges,
                                          const std::vector<Eigen::Vector2d>& poly)
{
    if (edges.size() == 1 && edges[0].kind == ProfileEdgeKind::FullCircle) return edges[0].center;
    const Eigen::Vector2d cen = computePolygonCentroid(poly);
    if (pointInPolygonWinding(cen, poly) && minDistToPolygonEdges(cen, poly) > 1e-4) return cen;

    std::vector<double> ys;
    ys.reserve(poly.size());
    for (const auto& p : poly) ys.push_back(p.y());
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end(), [](double a, double b) { return std::abs(a - b) <= 1e-7; }), ys.end());

    double bestSpan = -1.0;
    Eigen::Vector2d bestPt = cen;
    const size_t n = poly.size();
    for (size_t yi = 0; yi + 1 < ys.size(); ++yi) {
        const double y = 0.5 * (ys[yi] + ys[yi + 1]);
        std::vector<double> xs;
        for (size_t i = 0; i < n; ++i) {
            const auto& a = poly[i];
            const auto& b = poly[(i + 1) % n];
            if ((a.y() <= y && b.y() > y) || (b.y() <= y && a.y() > y)) {
                const double t = (y - a.y()) / (b.y() - a.y());
                xs.push_back(a.x() + t * (b.x() - a.x()));
            }
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const double span = xs[k + 1] - xs[k];
            if (span > bestSpan) {
                bestSpan = span;
                bestPt = Eigen::Vector2d(0.5 * (xs[k] + xs[k + 1]), y);
            }
        }
    }
    return bestPt;
}

} // namespace

double wrap2Pi(double a)
{
    a = std::fmod(a, kTwoPi);
    if (a < 0.0) a += kTwoPi;
    if (a >= kTwoPi - 1e-12) a = 0.0;
    return a;
}

double wrapPi(double a)
{
    a = std::fmod(a + kPi, kTwoPi);
    if (a < 0.0) a += kTwoPi;
    a -= kPi;
    if (a <= -kPi + 1e-12) a = kPi;
    return a;
}

double ccwDelta(double a0, double a1)
{
    double d = wrap2Pi(a1 - a0);
    if (d <= 1e-12) d = kTwoPi;
    return d;
}

double edgeSignedSweep(const ProfileEdge2D& e)
{
    if (e.kind == ProfileEdgeKind::FullCircle) return e.ccw ? kTwoPi : -kTwoPi;
    if (e.kind != ProfileEdgeKind::Arc) return 0.0;
    return e.ccw ? ccwDelta(e.startAngle, e.endAngle) : -ccwDelta(e.endAngle, e.startAngle);
}

double cross2(const Eigen::Vector2d& a, const Eigen::Vector2d& b)
{
    return a.x() * b.y() - a.y() * b.x();
}

Eigen::Vector2d RawCurve::evalAngle(double ang) const
{
    return center + radius * Eigen::Vector2d(std::cos(ang), std::sin(ang));
}

Eigen::Vector2d RawCurve::evalParam(double s) const
{
    if (kind == ProfileEdgeKind::Line) return p0 + s * (p1 - p0);
    if (kind == ProfileEdgeKind::FullCircle) return evalAngle(s);
    return evalAngle(startAngle + s);
}

bool RawCurve::angleToParam(double ang, double tolMm, double& outParam) const
{
    if (kind == ProfileEdgeKind::FullCircle) {
        outParam = wrap2Pi(ang);
        return true;
    }
    const double angTol = tolMm / std::max(radius, 1e-6);
    const double rel = wrap2Pi(ang - startAngle);
    if (rel <= sweep + angTol) {
        outParam = std::clamp(rel, 0.0, sweep);
        return true;
    }
    if (rel >= kTwoPi - angTol) {
        outParam = 0.0;
        return true;
    }
    return false;
}

std::vector<RawCurve> extractRawCurves(const Sketch& sketch, double mergeTolMm)
{
    std::vector<RawCurve> out;
    for (ISketchEntity* ent : sketch.entities()) {
        if (!ent || ent->isConstruction()) continue;
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (!l->startPoint() || !l->endPoint()) continue;
            Eigen::Vector2d a(l->startPoint()->x(), l->startPoint()->y());
            Eigen::Vector2d b(l->endPoint()->x(), l->endPoint()->y());
            if (!finite2(a) || !finite2(b) || (b - a).norm() <= mergeTolMm) continue;
            RawCurve c;
            c.kind = ProfileEdgeKind::Line;
            c.entityId = l->id();
            c.p0 = a;
            c.p1 = b;
            out.push_back(c);
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(ent);
            if (!arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
            Eigen::Vector2d cen(arc->center()->x(), arc->center()->y());
            Eigen::Vector2d st(arc->startPoint()->x(), arc->startPoint()->y());
            Eigen::Vector2d en(arc->endPoint()->x(), arc->endPoint()->y());
            const double r = (st - cen).norm();
            if (!finite2(cen) || !finite2(st) || !finite2(en) || !std::isfinite(r) || r <= mergeTolMm) continue;
            if ((en - st).norm() <= mergeTolMm) continue;
            const double a0 = wrap2Pi(std::atan2(st.y() - cen.y(), st.x() - cen.x()));
            const double a1 = wrap2Pi(std::atan2(en.y() - cen.y(), en.x() - cen.x()));
            const double sw = ccwDelta(a0, a1);
            if (sw <= 1e-9 || kTwoPi - sw <= 1e-9) continue;
            RawCurve c;
            c.kind = ProfileEdgeKind::Arc;
            c.entityId = arc->id();
            c.center = cen;
            c.radius = r;
            c.startAngle = a0;
            c.sweep = sw;
            out.push_back(c);
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* circ = static_cast<SketchCircle*>(ent);
            if (!circ->center()) continue;
            Eigen::Vector2d cen(circ->center()->x(), circ->center()->y());
            const double r = circ->radius();
            if (!finite2(cen) || !std::isfinite(r) || r <= mergeTolMm) continue;
            RawCurve c;
            c.kind = ProfileEdgeKind::FullCircle;
            c.entityId = circ->id();
            c.center = cen;
            c.radius = r;
            c.startAngle = 0.0;
            c.sweep = kTwoPi;
            out.push_back(c);
        }
    }
    return out;
}

void intersectCurvePair(const RawCurve& a, const RawCurve& b, double tol,
                        std::vector<double>& sa, std::vector<double>& sb, bool* strictCross)
{
    const bool aLine = (a.kind == ProfileEdgeKind::Line);
    const bool bLine = (b.kind == ProfileEdgeKind::Line);
    if (aLine && bLine) intersectLineLine(a, b, tol, sa, sb, strictCross);
    else if (aLine && !bLine) intersectLineArcOrCircle(a, b, tol, sa, sb, strictCross);
    else if (!aLine && bLine) intersectLineArcOrCircle(b, a, tol, sb, sa, strictCross);
    else intersectArcOrCirclePair(a, b, tol, sa, sb, strictCross);
}

double computeLoopSignedArea(const std::vector<ProfileEdge2D>& edges)
{
    double area = 0.0;
    for (const auto& e : edges) {
        if (e.kind == ProfileEdgeKind::FullCircle) {
            area += (e.ccw ? 1.0 : -1.0) * kPi * e.radius * e.radius;
        } else if (e.kind == ProfileEdgeKind::Line) {
            area += 0.5 * cross2(e.start, e.end);
        } else {
            const double delta = edgeSignedSweep(e);
            area += 0.5 * cross2(e.start, e.end) + 0.5 * e.radius * e.radius * (delta - std::sin(delta));
        }
    }
    return area;
}

std::vector<Eigen::Vector2d> tessellateLoop(const std::vector<ProfileEdge2D>& edges)
{
    std::vector<Eigen::Vector2d> poly;
    auto pushUnique = [&](const Eigen::Vector2d& p) {
        if (poly.empty() || (poly.back() - p).squaredNorm() > 1e-12) poly.push_back(p);
    };
    for (const auto& e : edges) {
        if (e.kind == ProfileEdgeKind::FullCircle) {
            constexpr int kSteps = 72;
            const double sign = e.ccw ? 1.0 : -1.0;
            for (int i = 0; i < kSteps; ++i) {
                const double a = sign * (kTwoPi * static_cast<double>(i) / static_cast<double>(kSteps));
                pushUnique(e.center + e.radius * Eigen::Vector2d(std::cos(a), std::sin(a)));
            }
        } else if (e.kind == ProfileEdgeKind::Line) {
            pushUnique(e.start);
        } else {
            const double delta = edgeSignedSweep(e);
            const int steps = std::max(4, static_cast<int>(std::ceil(std::abs(delta) / (3.0 * kPi / 180.0))));
            for (int i = 0; i < steps; ++i) {
                const double a = e.startAngle + delta * (static_cast<double>(i) / static_cast<double>(steps));
                pushUnique(e.center + e.radius * Eigen::Vector2d(std::cos(a), std::sin(a)));
            }
        }
    }
    if (poly.size() >= 2 && (poly.front() - poly.back()).squaredNorm() <= 1e-12) poly.pop_back();
    return poly;
}

Eigen::Vector2d computePolygonCentroid(const std::vector<Eigen::Vector2d>& poly)
{
    if (poly.empty()) return Eigen::Vector2d::Zero();
    double a2 = 0.0;
    Eigen::Vector2d acc(0.0, 0.0);
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& p = poly[i];
        const auto& q = poly[(i + 1) % n];
        const double c = cross2(p, q);
        a2 += c;
        acc += (p + q) * c;
    }
    if (std::abs(a2) <= 1e-12) {
        Eigen::Vector2d avg(0.0, 0.0);
        for (const auto& p : poly) avg += p;
        return avg / static_cast<double>(n);
    }
    return acc / (3.0 * a2);
}

LoopCandidate makeLoopCandidate(std::vector<ProfileEdge2D> edges, double area)
{
    LoopCandidate lc;
    lc.edges = std::move(edges);
    lc.signedArea = area;
    lc.polygon = tessellateLoop(lc.edges);
    if (!lc.polygon.empty()) {
        lc.bboxMin = lc.polygon[0];
        lc.bboxMax = lc.polygon[0];
        for (const auto& p : lc.polygon) {
            lc.bboxMin = lc.bboxMin.cwiseMin(p);
            lc.bboxMax = lc.bboxMax.cwiseMax(p);
        }
    }
    lc.samplePt = findStrictlyInteriorPoint(lc.edges, lc.polygon);
    return lc;
}

bool loopContainsPoint(const LoopCandidate& loop, const Eigen::Vector2d& pt)
{
    if (loop.edges.size() == 1 && loop.edges[0].kind == ProfileEdgeKind::FullCircle) {
        const double r = std::max(0.0, loop.edges[0].radius - 1e-5);
        return (pt - loop.edges[0].center).squaredNorm() < r * r;
    }
    if (pt.x() < loop.bboxMin.x() - 1e-6 || pt.x() > loop.bboxMax.x() + 1e-6 ||
        pt.y() < loop.bboxMin.y() - 1e-6 || pt.y() > loop.bboxMax.y() + 1e-6) {
        return false;
    }
    return pointInPolygonWinding(pt, loop.polygon);
}

std::vector<ProfileEdge2D> reverseLoopToCW(const std::vector<ProfileEdge2D>& ccwEdges)
{
    std::vector<ProfileEdge2D> cw = ccwEdges;
    std::reverse(cw.begin(), cw.end());
    for (auto& e : cw) {
        if (e.kind == ProfileEdgeKind::FullCircle) {
            e.ccw = !e.ccw;
        } else {
            std::swap(e.start, e.end);
            std::swap(e.startAngle, e.endAngle);
            e.ccw = !e.ccw;
        }
    }
    return cw;
}

} // namespace TubeCAD::Model::Detail
