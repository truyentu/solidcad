// libs/TubeCAD.Model/src/Sketch/SketchChainOffsetOps.cpp
// Pure Layer 2 2D Chain Offset (Single / Open Chain L-U / Closed Loop, Bi-directional, Cap Ends Arcs/Lines).
#include <TubeCAD/Model/Sketch/SketchChainOffsetOps.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

using Detail::ccwDelta;
using Detail::computeLoopSignedArea;
using Detail::cross2;
using Detail::edgeSignedSweep;
using Detail::intersectCurvePair;
using Detail::kPi;
using Detail::kTwoPi;
using Detail::RawCurve;
using Detail::wrap2Pi;

constexpr double kGeomTol = 1e-4;
constexpr double kCos15Deg = 0.9659258262890683;

ProfileEdge2D elemToProfileEdge(const OffsetChainElement& el)
{
    return {el.kind, el.entityId, el.start, el.end, el.center, el.radius, el.startAngle, el.endAngle, el.ccw};
}

OffsetChainElement flipElement(OffsetChainElement el)
{
    std::swap(el.start, el.end);
    std::swap(el.startAngle, el.endAngle);
    el.ccw = !el.ccw;
    return el;
}

Eigen::Vector2d elementTangent(const OffsetChainElement& el, bool atEnd)
{
    if (el.kind == ProfileEdgeKind::Line) {
        const Eigen::Vector2d d = el.end - el.start;
        return (d.norm() > 1e-9) ? d.normalized() : Eigen::Vector2d(1.0, 0.0);
    }
    const double a = atEnd ? el.endAngle : el.startAngle;
    return el.ccw ? Eigen::Vector2d(-std::sin(a), std::cos(a)) : Eigen::Vector2d(std::sin(a), -std::cos(a));
}

Eigen::Vector2d elementMidpoint(const OffsetChainElement& el)
{
    if (el.kind == ProfileEdgeKind::Line) return 0.5 * (el.start + el.end);
    if (el.kind == ProfileEdgeKind::FullCircle) return el.center + Eigen::Vector2d(el.radius, 0.0);
    const double midA = el.startAngle + 0.5 * edgeSignedSweep(elemToProfileEdge(el));
    return el.center + el.radius * Eigen::Vector2d(std::cos(midA), std::sin(midA));
}

Eigen::Vector2d elementMidRightNormal(const OffsetChainElement& el)
{
    if (el.kind == ProfileEdgeKind::FullCircle) return Eigen::Vector2d(1.0, 0.0);
    if (el.kind == ProfileEdgeKind::Line) {
        const Eigen::Vector2d t = elementTangent(el, false);
        return Eigen::Vector2d(t.y(), -t.x());
    }
    const double midA = el.startAngle + 0.5 * edgeSignedSweep(elemToProfileEdge(el));
    const Eigen::Vector2d rad(std::cos(midA), std::sin(midA));
    return el.ccw ? rad : -rad;
}

bool makeElementFromEntity(const ISketchEntity* e, OffsetChainElement& out)
{
    if (!e) return false;
    out = {};
    out.entityId = e->id();
    if (e->type() == SketchEntityType::Line) {
        const auto* ln = static_cast<const SketchLine*>(e);
        if (!ln->startPoint() || !ln->endPoint()) return false;
        out.kind = ProfileEdgeKind::Line;
        out.start = {ln->startPoint()->x(), ln->startPoint()->y()};
        out.end = {ln->endPoint()->x(), ln->endPoint()->y()};
        return (out.end - out.start).norm() > kGeomTol;
    }
    if (e->type() == SketchEntityType::Arc) {
        const auto* arc = static_cast<const SketchArc*>(e);
        if (!arc->center() || !arc->startPoint() || !arc->endPoint()) return false;
        out.kind = ProfileEdgeKind::Arc;
        out.center = {arc->center()->x(), arc->center()->y()};
        out.start = {arc->startPoint()->x(), arc->startPoint()->y()};
        out.end = {arc->endPoint()->x(), arc->endPoint()->y()};
        out.radius = (out.start - out.center).norm();
        if (out.radius <= 1e-3) return false;
        out.startAngle = wrap2Pi(std::atan2(out.start.y() - out.center.y(), out.start.x() - out.center.x()));
        out.endAngle = wrap2Pi(std::atan2(out.end.y() - out.center.y(), out.end.x() - out.center.x()));
        out.ccw = true;
        return true;
    }
    if (e->type() == SketchEntityType::Circle) {
        const auto* cir = static_cast<const SketchCircle*>(e);
        if (!cir->center() || cir->radius() <= 1e-3) return false;
        out.kind = ProfileEdgeKind::FullCircle;
        out.center = {cir->center()->x(), cir->center()->y()};
        out.radius = cir->radius();
        out.start = out.end = out.center + Eigen::Vector2d(out.radius, 0.0);
        out.startAngle = 0.0; out.endAngle = kTwoPi; out.ccw = true;
        return true;
    }
    return false;
}

struct RawOffsetElem {
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    Eigen::Vector2d p0{0.0, 0.0}, p1{0.0, 0.0}, dir{1.0, 0.0}, center{0.0, 0.0};
    double radius = 0.0, origSweep = 0.0;
    bool ccw = true;
};

bool intersectLineCircleNear(const Eigen::Vector2d& lp, const Eigen::Vector2d& ld,
                             const Eigen::Vector2d& c, double r, const Eigen::Vector2d& refPt, Eigen::Vector2d& out)
{
    const Eigen::Vector2d closest = lp + (c - lp).dot(ld) * ld;
    const double h = (c - closest).norm();
    if (h > r + kGeomTol) return false;
    const double ch = (h >= r) ? 0.0 : std::sqrt(std::max(0.0, r * r - h * h));
    const Eigen::Vector2d pA = closest - ch * ld, pB = closest + ch * ld;
    out = ((pA - refPt).squaredNorm() <= (pB - refPt).squaredNorm()) ? pA : pB;
    return true;
}

bool intersectCircleCircleNear(const Eigen::Vector2d& c1, double r1, const Eigen::Vector2d& c2, double r2,
                               const Eigen::Vector2d& refPt, Eigen::Vector2d& out)
{
    const Eigen::Vector2d diff = c2 - c1;
    const double d = diff.norm();
    if (d <= 1e-9 || d > r1 + r2 + kGeomTol || d < std::abs(r1 - r2) - kGeomTol) return false;
    const double x = (r1 * r1 - r2 * r2 + d * d) / (2.0 * d);
    const double h = std::sqrt(std::max(0.0, r1 * r1 - x * x));
    const Eigen::Vector2d u = diff / d, v(-u.y(), u.x());
    const Eigen::Vector2d pA = c1 + x * u + h * v, pB = c1 + x * u - h * v;
    out = ((pA - refPt).squaredNorm() <= (pB - refPt).squaredNorm()) ? pA : pB;
    return true;
}

bool hasChainSelfIntersection(const std::vector<ProfileEdge2D>& edges, bool isClosed)
{
    const size_t m = edges.size();
    if (m < 3) return false;
    std::vector<RawCurve> curves;
    curves.reserve(m);
    for (const auto& e : edges) {
        RawCurve rc;
        rc.kind = e.kind;
        if (e.kind == ProfileEdgeKind::Line) { rc.p0 = e.start; rc.p1 = e.end; }
        else {
            rc.center = e.center; rc.radius = e.radius;
            const double a0 = e.ccw ? wrap2Pi(e.startAngle) : wrap2Pi(e.endAngle);
            const double a1 = e.ccw ? wrap2Pi(e.endAngle) : wrap2Pi(e.startAngle);
            rc.startAngle = a0; rc.sweep = ccwDelta(a0, a1);
        }
        curves.push_back(rc);
    }
    std::vector<double> sa, sb;
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = i + 2; j < m; ++j) {
            if (isClosed && i == 0 && j == m - 1) continue;
            bool strictCross = false;
            sa.clear(); sb.clear();
            intersectCurvePair(curves[i], curves[j], kGeomTol, sa, sb, &strictCross);
            if (strictCross || !sa.empty()) return true;
        }
    }
    return false;
}

bool computeSingleSideOffset(const CollectedChain2D& chain, double signedOff,
                             std::vector<ProfileEdge2D>& outEdges, QString& errCode)
{
    outEdges.clear();
    if (!chain.isValid()) { errCode = QStringLiteral("ERR_EMPTY_CHAIN"); return false; }

    if (chain.elements.size() == 1 && chain.elements[0].kind == ProfileEdgeKind::FullCircle) {
        const double newR = chain.elements[0].radius + signedOff;
        if (newR <= 1e-3) { errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false; }
        const Eigen::Vector2d c = chain.elements[0].center;
        const Eigen::Vector2d pt = c + Eigen::Vector2d(newR, 0.0);
        outEdges.push_back({ProfileEdgeKind::FullCircle, -1, pt, pt, c, newR, 0.0, kTwoPi, true});
        return true;
    }

    const size_t n = chain.elements.size();
    std::vector<RawOffsetElem> raw(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& el = chain.elements[i];
        RawOffsetElem oe;
        oe.kind = el.kind;
        if (el.kind == ProfileEdgeKind::Line) {
            const Eigen::Vector2d d = el.end - el.start;
            const double len = d.norm();
            if (len <= kGeomTol) { errCode = QStringLiteral("ERR_DEGENERATE_CHAIN"); return false; }
            oe.dir = d / len;
            const Eigen::Vector2d nRight(oe.dir.y(), -oe.dir.x());
            oe.p0 = el.start + signedOff * nRight;
            oe.p1 = el.end + signedOff * nRight;
        } else {
            const double newR = el.ccw ? (el.radius + signedOff) : (el.radius - signedOff);
            if (newR <= 1e-3) { errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false; }
            oe.center = el.center; oe.radius = newR; oe.ccw = el.ccw;
            oe.origSweep = std::abs(edgeSignedSweep(elemToProfileEdge(el)));
            oe.p0 = el.center + newR * Eigen::Vector2d(std::cos(el.startAngle), std::sin(el.startAngle));
            oe.p1 = el.center + newR * Eigen::Vector2d(std::cos(el.endAngle), std::sin(el.endAngle));
        }
        raw[i] = oe;
    }

    struct JoinInfo {
        bool valid = false, hasBridge = false;
        Eigen::Vector2d pt{0.0, 0.0}, bCenter{0.0, 0.0}, bStart{0.0, 0.0}, bEnd{0.0, 0.0};
    };
    std::vector<JoinInfo> startJoins(n);
    for (size_t i = chain.isClosedLoop ? 0 : 1; i < n; ++i) {
        const RawOffsetElem& prev = raw[(i + n - 1) % n];
        const RawOffsetElem& cur = raw[i];
        const Eigen::Vector2d refPt = 0.5 * (prev.p1 + cur.p0);
        startJoins[i].valid = true;
        if ((prev.p1 - cur.p0).norm() <= kGeomTol) { startJoins[i].pt = refPt; continue; }

        bool hit = false;
        if (prev.kind == ProfileEdgeKind::Line && cur.kind == ProfileEdgeKind::Line) {
            const double denom = cross2(prev.dir, cur.dir);
            startJoins[i].pt = (std::abs(denom) > 1e-9)
                ? (prev.p0 + (cross2(cur.p0 - prev.p0, cur.dir) / denom) * prev.dir) : refPt;
            hit = true;
        } else if (prev.kind == ProfileEdgeKind::Line && cur.kind == ProfileEdgeKind::Arc) {
            hit = intersectLineCircleNear(prev.p0, prev.dir, cur.center, cur.radius, refPt, startJoins[i].pt);
        } else if (prev.kind == ProfileEdgeKind::Arc && cur.kind == ProfileEdgeKind::Line) {
            hit = intersectLineCircleNear(cur.p0, cur.dir, prev.center, prev.radius, refPt, startJoins[i].pt);
        } else {
            hit = intersectCircleCircleNear(prev.center, prev.radius, cur.center, cur.radius, refPt, startJoins[i].pt);
        }
        if (!hit) {
            if (chain.isClosedLoop && signedOff <= 0.0) { errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false; }
            startJoins[i].hasBridge = true;
            startJoins[i].bCenter = chain.elements[i].start;
            startJoins[i].bStart = prev.p1; startJoins[i].bEnd = cur.p0;
        }
    }

    outEdges.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        const auto& jS = startJoins[i];
        if (jS.valid && jS.hasBridge) {
            const double aS = wrap2Pi(std::atan2(jS.bStart.y() - jS.bCenter.y(), jS.bStart.x() - jS.bCenter.x()));
            const double aE = wrap2Pi(std::atan2(jS.bEnd.y() - jS.bCenter.y(), jS.bEnd.x() - jS.bCenter.x()));
            outEdges.push_back({ProfileEdgeKind::Arc, -1, jS.bStart, jS.bEnd, jS.bCenter,
                                std::abs(signedOff), aS, aE, ccwDelta(aS, aE) <= kPi});
        }
        const Eigen::Vector2d sPt = !jS.valid ? raw[i].p0 : (jS.hasBridge ? jS.bEnd : jS.pt);
        Eigen::Vector2d ePt = raw[i].p1;
        if (chain.isClosedLoop || i + 1 < n) {
            const auto& jE = startJoins[(i + 1) % n];
            if (jE.valid) ePt = jE.hasBridge ? jE.bStart : jE.pt;
        }
        const RawOffsetElem& oe = raw[i];
        if (oe.kind == ProfileEdgeKind::Line) {
            if ((ePt - sPt).dot(oe.dir) <= kGeomTol) { errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false; }
            outEdges.push_back({ProfileEdgeKind::Line, -1, sPt, ePt, {}, 0.0, 0.0, 0.0, true});
        } else {
            if ((ePt - sPt).norm() <= kGeomTol) { errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false; }
            const double aS = wrap2Pi(std::atan2(sPt.y() - oe.center.y(), sPt.x() - oe.center.x()));
            const double aE = wrap2Pi(std::atan2(ePt.y() - oe.center.y(), ePt.x() - oe.center.x()));
            ProfileEdge2D pe{ProfileEdgeKind::Arc, -1, sPt, ePt, oe.center, oe.radius, aS, aE, oe.ccw};
            const double newSweep = std::abs(edgeSignedSweep(pe));
            if (newSweep <= 1e-5 || newSweep >= kTwoPi - 1e-5 || std::abs(newSweep - oe.origSweep) >= kPi) {
                errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false;
            }
            outEdges.push_back(pe);
        }
    }

    if (hasChainSelfIntersection(outEdges, chain.isClosedLoop)) {
        errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false;
    }
    if (chain.isClosedLoop) {
        std::vector<ProfileEdge2D> origEdges;
        origEdges.reserve(n);
        for (const auto& el : chain.elements) origEdges.push_back(elemToProfileEdge(el));
        const double origArea = computeLoopSignedArea(origEdges);
        const double newArea = computeLoopSignedArea(outEdges);
        if (!std::isfinite(newArea) || newArea <= kGeomTol ||
            (signedOff > 0.0 && newArea <= origArea + kGeomTol) ||
            (signedOff < 0.0 && newArea >= origArea - kGeomTol)) {
            errCode = QStringLiteral("ERR_OFFSET_COLLAPSED"); return false;
        }
    }
    return true;
}

ProfileEdge2D makeCapArcOutward(const Eigen::Vector2d& pA, const Eigen::Vector2d& pB,
                                const Eigen::Vector2d& center, double radius,
                                const Eigen::Vector2d& outwardDir)
{
    const double aA = wrap2Pi(std::atan2(pA.y() - center.y(), pA.x() - center.x()));
    const double aB = wrap2Pi(std::atan2(pB.y() - center.y(), pB.x() - center.x()));
    const double aM = wrap2Pi(std::atan2(outwardDir.y(), outwardDir.x()));
    const bool ccwFromA = (ccwDelta(aA, aM) < ccwDelta(aA, aB));
    return {ProfileEdgeKind::Arc, -1, ccwFromA ? pA : pB, ccwFromA ? pB : pA,
            center, radius, ccwFromA ? aA : aB, ccwFromA ? aB : aA, true};
}

} // namespace

CollectedChain2D SketchChainOffsetOps::collectConnectedChain(
    const Sketch& sketch, int seedEntityId, bool selectChain, double weldTolMm)
{
    CollectedChain2D out;
    const ISketchEntity* seedEnt = sketch.entity(seedEntityId);
    OffsetChainElement seedEl;
    if (!makeElementFromEntity(seedEnt, seedEl)) return out;

    if (seedEl.kind == ProfileEdgeKind::FullCircle) {
        out.elements.push_back(seedEl); out.isClosedLoop = true; return out;
    }
    if (!selectChain) {
        out.elements.push_back(seedEl);
        out.isClosedLoop = ((seedEl.start - seedEl.end).norm() <= weldTolMm);
        return out;
    }

    const bool matchConstr = seedEnt->isConstruction();
    std::vector<OffsetChainElement> pool;
    for (const ISketchEntity* e : sketch.entities()) {
        if (!e || e->id() == seedEntityId || e->isConstruction() != matchConstr) continue;
        if (e->type() != SketchEntityType::Line && e->type() != SketchEntityType::Arc) continue;
        OffsetChainElement el;
        if (makeElementFromEntity(e, el)) pool.push_back(el);
    }

    std::vector<OffsetChainElement> chain{seedEl};
    std::unordered_set<int> used{seedEntityId};

    auto pickNextAt = [&](const Eigen::Vector2d& tipPt, const Eigen::Vector2d& tipTan,
                          bool walkForward, OffsetChainElement& chosen) -> bool {
        struct Cand { OffsetChainElement oriented; double cosTurn; };
        std::vector<Cand> cands;
        for (const auto& el : pool) {
            if (used.count(el.entityId) != 0) continue;
            const double dS = (el.start - tipPt).norm(), dE = (el.end - tipPt).norm();
            if (dS > weldTolMm && dE > weldTolMm) continue;
            OffsetChainElement ori = ((walkForward && dE < dS) || (!walkForward && dS < dE)) ? flipElement(el) : el;
            cands.push_back({ori, tipTan.dot(elementTangent(ori, !walkForward))});
        }
        if (cands.empty()) return false;
        if (cands.size() == 1) { chosen = cands[0].oriented; return true; }
        auto bestIt = std::max_element(cands.begin(), cands.end(),
                                       [](const Cand& a, const Cand& b) { return a.cosTurn < b.cosTurn; });
        if (bestIt->cosTurn >= kCos15Deg) { chosen = bestIt->oriented; return true; }
        return false;
    };

    for (;;) {
        if ((chain.back().end - chain.front().start).norm() <= weldTolMm && chain.size() >= 2) {
            out.isClosedLoop = true; break;
        }
        OffsetChainElement nextEl;
        if (!pickNextAt(chain.back().end, elementTangent(chain.back(), true), true, nextEl)) break;
        used.insert(nextEl.entityId);
        chain.push_back(nextEl);
    }
    if (!out.isClosedLoop) {
        for (;;) {
            if ((chain.back().end - chain.front().start).norm() <= weldTolMm && chain.size() >= 2) {
                out.isClosedLoop = true; break;
            }
            OffsetChainElement prevEl;
            if (!pickNextAt(chain.front().start, elementTangent(chain.front(), false), false, prevEl)) break;
            used.insert(prevEl.entityId);
            chain.insert(chain.begin(), prevEl);
        }
    }

    // Canonicalize closed loops to CCW so right-hand normal (+distance) ALWAYS points outward!
    if (out.isClosedLoop) {
        std::vector<ProfileEdge2D> edges;
        edges.reserve(chain.size());
        for (const auto& el : chain) edges.push_back(elemToProfileEdge(el));
        if (computeLoopSignedArea(edges) < 0.0) {
            std::reverse(chain.begin(), chain.end());
            for (auto& el : chain) el = flipElement(el);
        }
    }
    out.elements = std::move(chain);
    return out;
}

OffsetPreviewResult SketchChainOffsetOps::computeOffsetPreview(
    const Sketch& sketch, int seedEntityId, const OffsetChainOptions& opts)
{
    OffsetPreviewResult out;
    if (!std::isfinite(opts.distanceMm) || opts.distanceMm <= kGeomTol) {
        out.errorCode = QStringLiteral("ERR_INVALID_OFFSET"); return out;
    }
    const CollectedChain2D chain = collectConnectedChain(sketch, seedEntityId, opts.selectChain);
    if (!chain.isValid()) {
        out.errorCode = QStringLiteral("ERR_ENTITY_NOT_FOUND"); return out;
    }

    out.isClosedLoop = chain.isClosedLoop;
    for (const auto& el : chain.elements) out.sourceEntityIds.push_back(el.entityId);

    const double sign = opts.reverseDirection ? -1.0 : 1.0;
    const double signedPrimary = sign * opts.distanceMm;
    out.effectiveSignedOffsetMm = signedPrimary;
    out.arrowOrigin = elementMidpoint(chain.elements.front());
    out.arrowDirection = sign * elementMidRightNormal(chain.elements.front());

    if (!computeSingleSideOffset(chain, signedPrimary, out.primaryEdges, out.errorCode)) return out;
    if (opts.bidirectional && !computeSingleSideOffset(chain, -signedPrimary, out.secondaryEdges, out.errorCode)) return out;

    if (!chain.isClosedLoop && opts.capEnds != OffsetCapEnds::None && !out.primaryEdges.empty()) {
        const Eigen::Vector2d baseStart = chain.elements.front().start;
        const Eigen::Vector2d baseEnd = chain.elements.back().end;
        const Eigen::Vector2d tStartOut = -elementTangent(chain.elements.front(), false);
        const Eigen::Vector2d tEndOut = elementTangent(chain.elements.back(), true);
        const Eigen::Vector2d pStart = out.primaryEdges.front().start;
        const Eigen::Vector2d pEnd = out.primaryEdges.back().end;

        if (opts.bidirectional && !out.secondaryEdges.empty()) {
            const Eigen::Vector2d qStart = out.secondaryEdges.front().start;
            const Eigen::Vector2d qEnd = out.secondaryEdges.back().end;
            if (opts.capEnds == OffsetCapEnds::Lines) {
                out.capEdges.push_back({ProfileEdgeKind::Line, -1, pEnd, qEnd, {}, 0.0, 0.0, 0.0, true});
                out.capEdges.push_back({ProfileEdgeKind::Line, -1, qStart, pStart, {}, 0.0, 0.0, 0.0, true});
            } else {
                out.capEdges.push_back(makeCapArcOutward(pEnd, qEnd, baseEnd, opts.distanceMm, tEndOut));
                out.capEdges.push_back(makeCapArcOutward(pStart, qStart, baseStart, opts.distanceMm, tStartOut));
            }
        } else {
            if (opts.capEnds == OffsetCapEnds::Lines) {
                out.capEdges.push_back({ProfileEdgeKind::Line, -1, baseEnd, pEnd, {}, 0.0, 0.0, 0.0, true});
                out.capEdges.push_back({ProfileEdgeKind::Line, -1, pStart, baseStart, {}, 0.0, 0.0, 0.0, true});
            } else {
                out.capEdges.push_back(makeCapArcOutward(baseEnd, pEnd, 0.5 * (baseEnd + pEnd), 0.5 * opts.distanceMm, tEndOut));
                out.capEdges.push_back(makeCapArcOutward(baseStart, pStart, 0.5 * (baseStart + pStart), 0.5 * opts.distanceMm, tStartOut));
            }
        }
    }

    out.success = true;
    return out;
}

SketchOpResult SketchChainOffsetOps::commitOffsetChain(
    Sketch& sketch, int seedEntityId, const OffsetChainOptions& opts)
{
    SketchOpResult res;
    const OffsetPreviewResult prev = computeOffsetPreview(sketch, seedEntityId, opts);
    if (!prev.success) { res.errorCode = prev.errorCode; return res; }

    std::vector<SketchPoint*> weldPool;
    if (!prev.isClosedLoop && !opts.bidirectional && opts.capEnds != OffsetCapEnds::None) {
        for (SketchPoint* p : sketch.points()) { if (p) weldPool.push_back(p); }
    }
    auto getOrCreatePt = [&](const Eigen::Vector2d& pt) -> SketchPoint* {
        for (SketchPoint* ex : weldPool) {
            if (std::hypot(ex->x() - pt.x(), ex->y() - pt.y()) <= kGeomTol) return ex;
        }
        SketchPoint* created = sketch.addPoint(pt.x(), pt.y());
        weldPool.push_back(created);
        return created;
    };
    auto emitEdges = [&](const std::vector<ProfileEdge2D>& edges) {
        for (const auto& e : edges) {
            if (e.kind == ProfileEdgeKind::FullCircle) {
                res.createdEntityIds.push_back(sketch.addCircle(e.center.x(), e.center.y(), e.radius)->id());
            } else if (e.kind == ProfileEdgeKind::Line) {
                res.createdEntityIds.push_back(sketch.addLine(getOrCreatePt(e.start), getOrCreatePt(e.end))->id());
            } else {
                SketchPoint* a = getOrCreatePt(e.start);
                SketchPoint* b = getOrCreatePt(e.end);
                SketchPoint* cp = sketch.addPoint(e.center.x(), e.center.y());
                res.createdEntityIds.push_back((e.ccw ? sketch.addArc(cp, a, b) : sketch.addArc(cp, b, a))->id());
            }
        }
    };

    emitEdges(prev.primaryEdges);
    emitEdges(prev.secondaryEdges);
    emitEdges(prev.capEdges);

    const bool convertBase = opts.makeBaseConstruction ||
        (!prev.isClosedLoop && opts.bidirectional && opts.capEnds != OffsetCapEnds::None);
    if (convertBase) {
        for (int id : prev.sourceEntityIds) {
            if (auto* ent = sketch.entity(id)) ent->setConstruction(true);
        }
    }

    res.success = !res.createdEntityIds.empty();
    return res;
}

} // namespace TubeCAD::Model
