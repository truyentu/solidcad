// libs/TubeCAD.SheetMetalCore/src/SheetMetalPoly2D.cpp
// Internal Layer-2 pure 2D polygon math, intersection area, corner gap bisection & relief setbacks.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include "SheetMetalOcctHelpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <queue>

namespace TubeCAD::SheetMetalCore::detail {

double vLen(Vec2 a) noexcept {
    return std::hypot(a.x, a.y);
}

Vec2 vNorm(Vec2 a) noexcept {
    const double l = vLen(a);
    return (l > 1e-12) ? Vec2{a.x / l, a.y / l} : Vec2{1.0, 0.0};
}

double signedArea2D(const Poly2D& poly) noexcept {
    if (poly.size() < 3U) return 0.0;
    double area2 = 0.0;
    for (size_t i = 0; i < poly.size(); ++i) {
        const Vec2& a = poly[i];
        const Vec2& b = poly[(i + 1U) % poly.size()];
        area2 += (a.x * b.y - b.x * a.y);
    }
    return 0.5 * area2;
}

Poly2D ensureCCW(Poly2D poly) {
    if (signedArea2D(poly) < 0.0) {
        std::reverse(poly.begin(), poly.end());
    }
    return poly;
}

Poly2D ensureCW(Poly2D poly) {
    if (signedArea2D(poly) > 0.0) {
        std::reverse(poly.begin(), poly.end());
    }
    return poly;
}

bool pointInPolygon2D(Vec2 p, const Poly2D& poly) noexcept {
    bool inside = false;
    const size_t n = poly.size();
    for (size_t i = 0, j = n - 1U; i < n; j = i++) {
        const Vec2& pi = poly[i];
        const Vec2& pj = poly[j];
        const bool intersect = ((pi.y > p.y) != (pj.y > p.y)) &&
            (p.x < (pj.x - pi.x) * (p.y - pi.y) / ((pj.y - pi.y) + 1e-30) + pi.x);
        if (intersect) inside = !inside;
    }
    return inside;
}

double pointToSegmentDist2D(Vec2 p, Vec2 a, Vec2 b) noexcept {
    const Vec2 ab = vSub(b, a);
    const double l2 = vDot(ab, ab);
    if (l2 <= 1e-18) return vLen(vSub(p, a));
    const double t = std::clamp(vDot(vSub(p, a), ab) / l2, 0.0, 1.0);
    return vLen(vSub(p, vAdd(a, vMul(t, ab))));
}

namespace {

bool segmentsIntersect2D(Vec2 a, Vec2 b, Vec2 c, Vec2 d) noexcept {
    auto orient = [](Vec2 p, Vec2 q, Vec2 r) noexcept {
        return vCross(vSub(q, p), vSub(r, p));
    };
    const double o1 = orient(a, b, c), o2 = orient(a, b, d);
    const double o3 = orient(c, d, a), o4 = orient(c, d, b);
    return (((o1 > 1e-12 && o2 < -1e-12) || (o1 < -1e-12 && o2 > 1e-12)) &&
            ((o3 > 1e-12 && o4 < -1e-12) || (o3 < -1e-12 && o4 > 1e-12)));
}

double segmentToSegmentDist2D(Vec2 a, Vec2 b, Vec2 c, Vec2 d) noexcept {
    if (segmentsIntersect2D(a, b, c, d)) return 0.0;
    return std::min({pointToSegmentDist2D(a, c, d),
                     pointToSegmentDist2D(b, c, d),
                     pointToSegmentDist2D(c, a, b),
                     pointToSegmentDist2D(d, a, b)});
}

bool isConvexCCW(const Poly2D& p) noexcept {
    if (p.size() < 3U) return false;
    for (size_t i = 0; i < p.size(); ++i) {
        const Vec2 a = p[i];
        const Vec2 b = p[(i + 1U) % p.size()];
        const Vec2 c = p[(i + 2U) % p.size()];
        if (vCross(vSub(b, a), vSub(c, b)) < -1e-7) return false;
    }
    return true;
}

std::vector<std::array<Vec2, 3>> triangulateEarClip(Poly2D poly) {
    std::vector<std::array<Vec2, 3>> tris;
    poly = ensureCCW(std::move(poly));
    int guard = 0;
    while (poly.size() > 3U && guard < 1024) {
        ++guard;
        bool clipped = false;
        const size_t n = poly.size();
        for (size_t i = 0; i < n; ++i) {
            const Vec2 a = poly[(i + n - 1U) % n];
            const Vec2 b = poly[i];
            const Vec2 c = poly[(i + 1U) % n];
            if (vCross(vSub(b, a), vSub(c, b)) <= 1e-9) continue;
            bool hasInside = false;
            const Poly2D tri = {a, b, c};
            for (size_t k = 0; k < n; ++k) {
                if (k == i || k == (i + n - 1U) % n || k == (i + 1U) % n) continue;
                if (pointInPolygon2D(poly[k], tri)) { hasInside = true; break; }
            }
            if (!hasInside) {
                tris.push_back({a, b, c});
                poly.erase(poly.begin() + static_cast<ptrdiff_t>(i));
                clipped = true;
                break;
            }
        }
        if (!clipped) break;
    }
    if (poly.size() == 3U && signedArea2D(poly) > 1e-9) {
        tris.push_back({poly[0], poly[1], poly[2]});
    }
    return tris;
}

double convexIntersectArea(const Poly2D& aCCW, const Poly2D& bCCW, Vec2* outCent) {
    Poly2D subject = aCCW;
    for (size_t i = 0; i < bCCW.size() && !subject.empty(); ++i) {
        const Vec2 p0 = bCCW[i];
        const Vec2 p1 = bCCW[(i + 1U) % bCCW.size()];
        const Vec2 edge = vSub(p1, p0);
        const Vec2 inward = vNorm({-edge.y, edge.x});
        subject = clipPolygonHalfPlane(subject, p0, inward);
    }
    if (subject.size() < 3U) return 0.0;
    const double area = std::abs(signedArea2D(subject));
    if (outCent && area > 1e-9) {
        double cx = 0.0, cy = 0.0;
        for (const auto& p : subject) { cx += p.x; cy += p.y; }
        outCent->x = cx / static_cast<double>(subject.size());
        outCent->y = cy / static_cast<double>(subject.size());
    }
    return area;
}

} // namespace

double polygonToPolygonMinDist2D(const Poly2D& a, const Poly2D& b) noexcept {
    if (a.size() < 3U || b.size() < 3U) return std::numeric_limits<double>::infinity();
    for (const auto& p : a) {
        if (pointInPolygon2D(p, b)) return 0.0;
    }
    for (const auto& p : b) {
        if (pointInPolygon2D(p, a)) return 0.0;
    }
    double best = std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < a.size(); ++i) {
        const Vec2 a0 = a[i], a1 = a[(i + 1U) % a.size()];
        for (size_t j = 0; j < b.size(); ++j) {
            const Vec2 b0 = b[j], b1 = b[(j + 1U) % b.size()];
            best = std::min(best, segmentToSegmentDist2D(a0, a1, b0, b1));
        }
    }
    return best;
}

Poly2D clipPolygonHalfPlane(const Poly2D& poly, Vec2 planePt, Vec2 keepNormal) {
    if (poly.empty()) return {};
    Poly2D out;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec2 a = poly[i];
        const Vec2 b = poly[(i + 1U) % n];
        const double da = vDot(vSub(a, planePt), keepNormal);
        const double db = vDot(vSub(b, planePt), keepNormal);
        const bool inA = da >= -1e-9;
        const bool inB = db >= -1e-9;
        if (inA && inB) {
            out.push_back(a);
        } else if (inA && !inB) {
            out.push_back(a);
            const double t = da / (da - db);
            out.push_back(vAdd(a, vMul(t, vSub(b, a))));
        } else if (!inA && inB) {
            const double t = da / (da - db);
            out.push_back(vAdd(a, vMul(t, vSub(b, a))));
        }
    }
    return out;
}

double convexOrGeneralPolyIntersectArea2D(const Poly2D& a, const Poly2D& b, Vec2* outCentroid) {
    if (a.size() < 3U || b.size() < 3U) return 0.0;
    const Poly2D aCCW = ensureCCW(a);
    const Poly2D bCCW = ensureCCW(b);
    if (isConvexCCW(aCCW) && isConvexCCW(bCCW)) {
        return convexIntersectArea(aCCW, bCCW, outCentroid);
    }
    const auto trisA = triangulateEarClip(aCCW);
    const auto trisB = triangulateEarClip(bCCW);
    double totalArea = 0.0;
    double wx = 0.0, wy = 0.0;
    for (const auto& ta : trisA) {
        const Poly2D pa = {ta[0], ta[1], ta[2]};
        for (const auto& tb : trisB) {
            const Poly2D pb = {tb[0], tb[1], tb[2]};
            Vec2 c;
            const double ar = convexIntersectArea(pa, pb, &c);
            if (ar > 1e-9) {
                totalArea += ar;
                wx += ar * c.x;
                wy += ar * c.y;
            }
        }
    }
    if (outCentroid && totalArea > 1e-9) {
        outCentroid->x = wx / totalArea;
        outCentroid->y = wy / totalArea;
    }
    return totalArea;
}

Poly2D makeCirclePolyCW(Vec2 center, double radiusMm, int segments) {
    Poly2D pts;
    const int n = std::max(8, segments);
    pts.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double ang = -2.0 * kPi * static_cast<double>(i) / static_cast<double>(n);
        pts.push_back({center.x + radiusMm * std::cos(ang), center.y + radiusMm * std::sin(ang)});
    }
    return pts;
}

Poly2D makeSlotPolyCW(Vec2 center, double lengthMm, double widthMm, double angleRad, int arcSegs) {
    const double r = 0.5 * widthMm;
    const double halfStraight = std::max(0.0, 0.5 * lengthMm - r);
    const double ca = std::cos(angleRad);
    const double sa = std::sin(angleRad);
    auto toWorld = [&](double lx, double ly) -> Vec2 {
        return {center.x + lx * ca - ly * sa, center.y + lx * sa + ly * ca};
    };
    Poly2D pts;
    const int n = std::max(6, arcSegs);
    for (int i = 0; i <= n; ++i) {
        const double th = 0.5 * kPi - kPi * static_cast<double>(i) / static_cast<double>(n);
        pts.push_back(toWorld(halfStraight + r * std::cos(th), r * std::sin(th)));
    }
    for (int i = 0; i <= n; ++i) {
        const double th = -0.5 * kPi - kPi * static_cast<double>(i) / static_cast<double>(n);
        pts.push_back(toWorld(-halfStraight + r * std::cos(th), r * std::sin(th)));
    }
    return ensureCW(std::move(pts));
}

bool solveCornerTrimForGap(double alphaRad,
                           double thicknessMm,
                           double gapMm,
                           int mode,
                           double overlapRatio,
                           double& outTrimFromOuterCornerA,
                           double& outTrimFromOuterCornerB) {
    if (!std::isfinite(alphaRad) || alphaRad < 25.0 * kDegToRad || alphaRad > 155.0 * kDegToRad ||
        thicknessMm <= 0.0 || gapMm < 0.0) {
        return false;
    }
    const Vec2 uA{1.0, 0.0};
    const Vec2 nA{0.0, 1.0};
    const Vec2 uB{std::cos(alphaRad), std::sin(alphaRad)};
    const Vec2 nB{std::sin(alphaRad), -std::cos(alphaRad)};
    constexpr double kBigSpan = 200.0;

    auto makeWallPoly = [](Vec2 u, Vec2 n, double trimStart, double t) -> Poly2D {
        const Vec2 p0 = vMul(trimStart, u);
        const Vec2 p1 = vMul(trimStart + kBigSpan, u);
        const Vec2 p2 = vAdd(p1, vMul(t, n));
        const Vec2 p3 = vAdd(p0, vMul(t, n));
        return ensureCCW({p0, p1, p2, p3});
    };

    const double sinA = std::sin(alphaRad);
    const double innerCornerDist = thicknessMm * (1.0 + std::cos(alphaRad)) / std::max(0.1, sinA);
    const double baseTrim = std::max(0.0, innerCornerDist);

    if (mode == 0) {
        double lo = 0.0;
        double hi = baseTrim + gapMm + 4.0 * thicknessMm + 10.0;
        for (int iter = 0; iter < 50; ++iter) {
            const double mid = 0.5 * (lo + hi);
            const double d = polygonToPolygonMinDist2D(
                makeWallPoly(uA, nA, mid, thicknessMm),
                makeWallPoly(uB, nB, mid, thicknessMm));
            if (d < gapMm) lo = mid;
            else hi = mid;
        }
        outTrimFromOuterCornerA = 0.5 * (lo + hi);
        outTrimFromOuterCornerB = outTrimFromOuterCornerA;
        return true;
    }

    const double ratio = std::clamp(overlapRatio, 0.0, 1.0);
    const double fixedTrim = std::max(0.0, baseTrim - ratio * thicknessMm);
    double lo = 0.0;
    double hi = baseTrim + gapMm + 6.0 * thicknessMm + 10.0;
    const Poly2D fixedPoly = (mode == 1)
        ? makeWallPoly(uA, nA, fixedTrim, thicknessMm)
        : makeWallPoly(uB, nB, fixedTrim, thicknessMm);
    for (int iter = 0; iter < 50; ++iter) {
        const double mid = 0.5 * (lo + hi);
        const Poly2D movingPoly = (mode == 1)
            ? makeWallPoly(uB, nB, mid, thicknessMm)
            : makeWallPoly(uA, nA, mid, thicknessMm);
        const double d = polygonToPolygonMinDist2D(fixedPoly, movingPoly);
        if (d < gapMm) lo = mid;
        else hi = mid;
    }
    const double solvedTrim = 0.5 * (lo + hi);
    if (mode == 1) {
        outTrimFromOuterCornerA = fixedTrim;
        outTrimFromOuterCornerB = solvedTrim;
    } else {
        outTrimFromOuterCornerA = solvedTrim;
        outTrimFromOuterCornerB = fixedTrim;
    }
    return true;
}

bool getPolygonEdgeFrame(const Poly2D& polyCCW,
                         int edgeIndex,
                         Vec2& outP0,
                         Vec2& outP1,
                         Vec2& outTangent,
                         Vec2& outOutward,
                         double& outLength) {
    if (polyCCW.size() < 3U || edgeIndex < 0 || static_cast<size_t>(edgeIndex) >= polyCCW.size()) {
        return false;
    }
    outP0 = polyCCW[static_cast<size_t>(edgeIndex)];
    outP1 = polyCCW[(static_cast<size_t>(edgeIndex) + 1U) % polyCCW.size()];
    const Vec2 d = vSub(outP1, outP0);
    outLength = vLen(d);
    if (outLength <= 1e-5) return false;
    outTangent = {d.x / outLength, d.y / outLength};
    outOutward = {outTangent.y, -outTangent.x};
    return true;
}

Poly2D applyEdgeSetbackAndRelief(const Poly2D& polyCCW,
                                 int edgeIndex,
                                 double startInsetMm,
                                 double endInsetMm,
                                 double setbackMm,
                                 bool addStartRelief,
                                 bool addEndRelief,
                                 double reliefWidthMm,
                                 double reliefDepthMm) {
    Vec2 p0, p1, t, outN;
    double edgeLen = 0.0;
    if (!getPolygonEdgeFrame(polyCCW, edgeIndex, p0, p1, t, outN, edgeLen)) return polyCCW;
    if (setbackMm <= 1e-6 && !addStartRelief && !addEndRelief) return polyCCW;

    const size_t n = polyCCW.size();
    const size_t idx = static_cast<size_t>(edgeIndex);
    const bool isFullEdge = (startInsetMm <= 1e-4 && endInsetMm <= 1e-4);

    if (isFullEdge) {
        Poly2D res = polyCCW;
        const size_t prevIdx = (idx + n - 1U) % n;
        const size_t nextIdx = (idx + 1U) % n;
        const size_t next2Idx = (idx + 2U) % n;
        const Vec2 linePt = vSub(p0, vMul(setbackMm, outN));
        auto intersectLine = [&](Vec2 a, Vec2 b) -> Vec2 {
            const Vec2 ab = vSub(b, a);
            const double denom = vDot(ab, outN);
            if (std::abs(denom) <= 1e-9) return vSub(b, vMul(setbackMm, outN));
            const double s = vDot(vSub(linePt, a), outN) / denom;
            return vAdd(a, vMul(s, ab));
        };
        res[idx] = intersectLine(polyCCW[prevIdx], polyCCW[idx]);
        res[nextIdx] = intersectLine(polyCCW[next2Idx], polyCCW[nextIdx]);
        return res;
    }

    const double rw = std::max(0.5, reliefWidthMm);
    const double rd = std::max(setbackMm, reliefDepthMm);
    const size_t prevIdx = (idx + n - 1U) % n;
    const size_t nextIdx = (idx + 1U) % n;
    const size_t next2Idx = (idx + 2U) % n;
    const Vec2 linePt = vSub(p0, vMul(setbackMm, outN));
    auto intersectLine = [&](Vec2 a, Vec2 b) -> Vec2 {
        const Vec2 ab = vSub(b, a);
        const double denom = vDot(ab, outN);
        if (std::abs(denom) <= 1e-9) return vSub(b, vMul(setbackMm, outN));
        const double s = vDot(vSub(linePt, a), outN) / denom;
        return vAdd(a, vMul(s, ab));
    };

    const double sStart = std::max(0.0, startInsetMm);
    const double sEnd = std::min(edgeLen, edgeLen - std::max(0.0, endInsetMm));
    const bool shiftEndCorner = !(addEndRelief && (edgeLen - sEnd) > rw + 0.1) && !(sEnd < edgeLen - 1e-4);

    Poly2D res;
    res.reserve(n + 10U);
    for (size_t i = 0; i < n; ++i) {
        if (shiftEndCorner && i == nextIdx && nextIdx != 0U) {
            res.push_back(intersectLine(polyCCW[next2Idx], polyCCW[nextIdx]));
            continue;
        }
        res.push_back(polyCCW[i]);
        if (i != idx) continue;
        auto ptAt = [&](double s, double depthIn) -> Vec2 {
            return vSub(vAdd(p0, vMul(s, t)), vMul(depthIn, outN));
        };
        if (addStartRelief && sStart > rw + 0.1) {
            res.push_back(ptAt(sStart - rw, 0.0));
            res.push_back(ptAt(sStart - rw, rd));
            res.push_back(ptAt(sStart, rd));
            if (rd > setbackMm + 1e-4) res.push_back(ptAt(sStart, setbackMm));
        } else if (sStart > 1e-4) {
            res.push_back(ptAt(sStart, 0.0));
            res.push_back(ptAt(sStart, setbackMm));
        } else {
            res.back() = intersectLine(polyCCW[prevIdx], polyCCW[idx]);
        }
        if (addEndRelief && (edgeLen - sEnd) > rw + 0.1) {
            if (rd > setbackMm + 1e-4) res.push_back(ptAt(sEnd, setbackMm));
            res.push_back(ptAt(sEnd, rd));
            res.push_back(ptAt(sEnd + rw, rd));
            res.push_back(ptAt(sEnd + rw, 0.0));
        } else if (sEnd < edgeLen - 1e-4) {
            res.push_back(ptAt(sEnd, setbackMm));
            res.push_back(ptAt(sEnd, 0.0));
        } else if (nextIdx == 0U && !res.empty()) {
            res[0] = intersectLine(polyCCW[next2Idx], polyCCW[0]);
        }
    }
    return res;
}

Poly2D buildCornerReliefCutPoly2D(const CornerReliefRecord& rec) {
    const double d = std::max(0.5, rec.diameterOrWidthMm);
    if (rec.kind == CornerReliefKind::Rectangular || rec.kind == CornerReliefKind::ConstantWidth) {
        const double h = 0.5 * d;
        return ensureCCW({
            {rec.centerLocal2D.x - h, rec.centerLocal2D.y - h},
            {rec.centerLocal2D.x + h, rec.centerLocal2D.y - h},
            {rec.centerLocal2D.x + h, rec.centerLocal2D.y + h},
            {rec.centerLocal2D.x - h, rec.centerLocal2D.y + h}
        });
    }
    if (rec.kind == CornerReliefKind::Obround) {
        return ensureCCW(makeSlotPolyCW(rec.centerLocal2D, std::max(d, rec.depthMm), d, 0.0, 8));
    }
    return ensureCCW(makeCirclePolyCW(rec.centerLocal2D, 0.5 * d, 16));
}

void shiftParentEdgeForSetbackDelta(FlangeFaceNode& parent,
                                    const FlangeFaceNode& child,
                                    double oldParentSetbackMm,
                                    double deltaSetbackMm) {
    if (std::abs(deltaSetbackMm) <= 1e-6 || parent.outerPolygon2D.size() < 3U) return;
    const Vec2 outN = vNorm(child.attachOutwardParent2D);
    const Vec2 oldTan0 = vSub(child.attachStartParent2D, vMul(oldParentSetbackMm, outN));
    const Vec2 oldTan1 = vSub(child.attachEndParent2D, vMul(oldParentSetbackMm, outN));
    const Vec2 tan = vNorm(vSub(oldTan1, oldTan0));
    const double segLen = vLen(vSub(oldTan1, oldTan0));
    for (Vec2& p : parent.outerPolygon2D) {
        const Vec2 rel = vSub(p, oldTan0);
        const double dn = vDot(rel, outN);
        const double ds = vDot(rel, tan);
        if (std::abs(dn) <= 0.05 && ds >= -0.5 && ds <= segLen + 0.5) {
            p = vSub(p, vMul(deltaSetbackMm, outN));
        }
    }
    parent.outerPolygon2D = ensureCCW(std::move(parent.outerPolygon2D));
}

FlatBlankMetrics computeFlatMetricsQuick(const SheetMetalPart& part) {
    FlatBlankMetrics m;
    if (part.flangeTree.empty()) return m;
    struct Tf2 {
        Vec2 o{0.0, 0.0}, x{1.0, 0.0}, y{0.0, 1.0};
        Vec2 pt(Vec2 p) const { return {o.x + p.x * x.x + p.y * y.x, o.y + p.x * x.y + p.y * y.y}; }
        Vec2 dir(Vec2 d) const { return {d.x * x.x + d.y * y.x, d.x * x.y + d.y * y.y}; }
    };
    std::map<int, std::vector<const FlangeFaceNode*>> kids;
    for (const auto& fn : part.flangeTree) {
        if (fn.parentId >= 0) kids[fn.parentId].push_back(&fn);
    }
    std::map<int, Tf2> frames;
    frames[part.flangeTree[0].id] = Tf2{};

    double minX = 1e30, maxX = -1e30, minY = 1e30, maxY = -1e30, area = 0.0;
    auto acc = [&](const FlangeFaceNode& fn, const Tf2& tf) {
        area += std::abs(signedArea2D(fn.outerPolygon2D));
        for (const Vec2& p : fn.outerPolygon2D) {
            const Vec2 q = tf.pt(p);
            minX = std::min(minX, q.x); maxX = std::max(maxX, q.x);
            minY = std::min(minY, q.y); maxY = std::max(maxY, q.y);
        }
    };
    acc(part.flangeTree[0], Tf2{});
    std::queue<int> q;
    q.push(part.flangeTree[0].id);
    while (!q.empty()) {
        const int pid = q.front();
        q.pop();
        const Tf2 ptf = frames[pid];
        for (const FlangeFaceNode* fn : kids[pid]) {
            const BendNode* bend = part.findBendById(fn->parentBendId);
            if (!bend || bend->edgeState == BendEdgeState::Rip) continue;
            const double ba = bend->computedAllowanceMm;
            const Vec2 outL = vNorm(fn->attachOutwardParent2D);
            const Vec2 tanL = vNorm(vSub(fn->attachEndParent2D, fn->attachStartParent2D));
            const Vec2 baseL = vSub(fn->attachStartParent2D, vMul(fn->parentSetbackMm, outL));
            const Vec2 outF = vNorm(ptf.dir(outL)), tanF = vNorm(ptf.dir(tanL)), baseF = ptf.pt(baseL);
            area += ba * fn->bendWidthMm;
            const Tf2 ctf{vAdd(baseF, vMul(ba, outF)), outF, tanF};
            frames[fn->id] = ctf;
            acc(*fn, ctf);
            q.push(fn->id);
        }
    }
    const double sx = std::max(0.0, maxX - minX), sy = std::max(0.0, maxY - minY);
    m.valid = (minX <= maxX);
    m.developedLengthMm = std::max(sx, sy);
    m.developedWidthMm = std::min(sx, sy);
    m.flatAreaMm2 = area;
    m.bendCount = static_cast<int>(part.bendTree.size());
    return m;
}

} // namespace TubeCAD::SheetMetalCore::detail
