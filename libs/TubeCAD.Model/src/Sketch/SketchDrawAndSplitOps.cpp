// libs/TubeCAD.Model/src/Sketch/SketchDrawAndSplitOps.cpp
// Pure Layer 2 math for Tangent Arc (Line A-Arc), 3-Point Arc, Corner Rect H/V, Midpoint Line & Split Entities.
#include <TubeCAD/Model/Sketch/SketchDrawAndSplitOps.h>

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap2Pi(double a)
{
    double r = std::fmod(a, kTwoPi);
    return (r < 0.0) ? (r + kTwoPi) : r;
}

double ccwDelta(double a0, double a1)
{
    double d = wrap2Pi(a1) - wrap2Pi(a0);
    if (d <= 1e-12) d += kTwoPi;
    return d;
}

} // namespace

ArcGeom2D SketchDrawAndSplitOps::computeTangentArcGeometry(
    const Eigen::Vector2d& startPt,
    const Eigen::Vector2d& tangentDir,
    const Eigen::Vector2d& endPt)
{
    ArcGeom2D out;
    const double tLen = tangentDir.norm();
    const Eigen::Vector2d chord = endPt - startPt;
    const double chord2 = chord.squaredNorm();
    if (tLen <= 1e-9 || chord2 <= 1e-6) return out;

    const Eigen::Vector2d t = tangentDir / tLen;
    const Eigen::Vector2d nLeft(-t.y(), t.x());
    const double projN = chord.dot(nLeft);
    if (std::abs(projN) <= 1e-5 * std::sqrt(chord2)) return out;

    const double signedR = chord2 / (2.0 * projN);
    const double r = std::abs(signedR);
    if (!std::isfinite(r) || r <= 1e-3 || r > 1e6) return out;

    out.center = startPt + signedR * nLeft;
    out.radius = r;
    out.ccw = (signedR > 0.0);
    out.startAngle = wrap2Pi(std::atan2(startPt.y() - out.center.y(), startPt.x() - out.center.x()));
    out.endAngle = wrap2Pi(std::atan2(endPt.y() - out.center.y(), endPt.x() - out.center.x()));
    out.valid = true;
    return out;
}

ArcGeom2D SketchDrawAndSplitOps::computeThreePointArc(
    const Eigen::Vector2d& p1,
    const Eigen::Vector2d& p2,
    const Eigen::Vector2d& p3)
{
    ArcGeom2D out;
    const Eigen::Vector2d d12 = p2 - p1;
    const Eigen::Vector2d d13 = p3 - p1;
    const double l12 = d12.norm(), l13 = d13.norm(), l23 = (p3 - p2).norm();
    if (l12 <= 1e-4 || l13 <= 1e-4 || l23 <= 1e-4) return out;

    const double det = 2.0 * (d12.x() * d13.y() - d12.y() * d13.x());
    if (std::abs(det) <= 1e-4 * l12 * l13) return out; // collinear

    const double a2 = d12.squaredNorm();
    const double b2 = d13.squaredNorm();
    const double ux = (d13.y() * a2 - d12.y() * b2) / det;
    const double uy = (d12.x() * b2 - d13.x() * a2) / det;
    const Eigen::Vector2d center = p1 + Eigen::Vector2d(ux, uy);
    const double r = (p1 - center).norm();
    if (!std::isfinite(r) || r <= 1e-3 || r > 1e6) return out;

    const double a1 = wrap2Pi(std::atan2(p1.y() - center.y(), p1.x() - center.x()));
    const double a2Ang = wrap2Pi(std::atan2(p2.y() - center.y(), p2.x() - center.x()));
    const double a3 = wrap2Pi(std::atan2(p3.y() - center.y(), p3.x() - center.x()));

    out.center = center;
    out.radius = r;
    out.startAngle = a1;
    out.endAngle = a2Ang;
    out.ccw = (ccwDelta(a1, a3) < ccwDelta(a1, a2Ang));
    out.valid = true;
    return out;
}

SketchPoint* SketchDrawAndSplitOps::createOrientedArc(
    Sketch& sketch,
    const Eigen::Vector2d& center,
    SketchPoint* startPt,
    SketchPoint* endPt,
    bool wantCCW,
    int* outArcId)
{
    if (!startPt || !endPt) return nullptr;
    const Eigen::Vector2d sVec(startPt->x() - center.x(), startPt->y() - center.y());
    const Eigen::Vector2d eVec(endPt->x() - center.x(), endPt->y() - center.y());
    const double r = sVec.norm();
    const double eLen = eVec.norm();
    if (r <= 1e-4 || eLen <= 1e-6) return nullptr;

    // Project endPt strictly onto the exact circle radius so SolveSpace converges cleanly (|S-C| == |E-C| <= 1e-9)
    const Eigen::Vector2d exactEnd = center + (eVec / eLen) * r;
    sketch.setPointPosition(endPt->id(), exactEnd.x(), exactEnd.y());

    SketchPoint* cPt = sketch.addPoint(center.x(), center.y());
    SketchArc* arc = wantCCW
        ? sketch.addArc(cPt, startPt, endPt)
        : sketch.addArc(cPt, endPt, startPt);
    if (!arc) return nullptr;
    if (outArcId) *outArcId = arc->id();
    return endPt;
}

SketchOpResult SketchDrawAndSplitOps::addCornerRectConstrained(
    Sketch& sketch, double x1, double y1, double x2, double y2)
{
    SketchOpResult res;
    if (std::abs(x2 - x1) <= 1e-3 || std::abs(y2 - y1) <= 1e-3) {
        res.errorCode = QStringLiteral("ERR_DEGENERATE_RECT");
        return res;
    }

    auto* p1 = sketch.addPoint(x1, y1);
    auto* p2 = sketch.addPoint(x2, y1);
    auto* p3 = sketch.addPoint(x2, y2);
    auto* p4 = sketch.addPoint(x1, y2);
    auto* lBottom = sketch.addLine(p1, p2);
    auto* lRight  = sketch.addLine(p2, p3);
    auto* lTop    = sketch.addLine(p3, p4);
    auto* lLeft   = sketch.addLine(p4, p1);
    if (!lBottom || !lRight || !lTop || !lLeft) {
        res.errorCode = QStringLiteral("ERR_CREATE_FAILED");
        return res;
    }

    sketch.addHorizontalConstraint(lBottom->id());
    sketch.addHorizontalConstraint(lTop->id());
    sketch.addVerticalConstraint(lRight->id());
    sketch.addVerticalConstraint(lLeft->id());
    sketch.solve();

    res.createdEntityIds = {lBottom->id(), lRight->id(), lTop->id(), lLeft->id()};
    res.success = true;
    return res;
}

SketchOpResult SketchDrawAndSplitOps::addMidpointLine(
    Sketch& sketch, const Eigen::Vector2d& midPt, const Eigen::Vector2d& endPt, bool construction)
{
    SketchOpResult res;
    const Eigen::Vector2d half = endPt - midPt;
    if (half.norm() <= 1e-3) {
        res.errorCode = QStringLiteral("ERR_DEGENERATE_LINE");
        return res;
    }
    const Eigen::Vector2d startPt = midPt - half;
    auto* pS = sketch.addPoint(startPt.x(), startPt.y());
    auto* pE = sketch.addPoint(endPt.x(), endPt.y());
    auto* pM = sketch.addPoint(midPt.x(), midPt.y());
    auto* ln = sketch.addLine(pS, pE);
    if (!ln || !pM) {
        res.errorCode = QStringLiteral("ERR_CREATE_FAILED");
        return res;
    }
    if (construction) ln->setConstruction(true);
    sketch.addMidpointConstraint(pM->id(), ln->id());
    sketch.solve();

    res.createdEntityIds = {ln->id(), pM->id()};
    res.success = true;
    return res;
}

bool SketchDrawAndSplitOps::endpointOutwardTangent(
    const Sketch& sketch, int curveId, int endpointId, Eigen::Vector2d& outTangent)
{
    const ISketchEntity* ent = sketch.entity(curveId);
    if (!ent) return false;
    if (ent->type() == SketchEntityType::Line) {
        const auto* ln = static_cast<const SketchLine*>(ent);
        if (!ln->startPoint() || !ln->endPoint()) return false;
        const Eigen::Vector2d s(ln->startPoint()->x(), ln->startPoint()->y());
        const Eigen::Vector2d e(ln->endPoint()->x(), ln->endPoint()->y());
        const Eigen::Vector2d d = e - s;
        if (d.norm() <= 1e-6) return false;
        if (ln->endPoint()->id() == endpointId) { outTangent = d.normalized(); return true; }
        if (ln->startPoint()->id() == endpointId) { outTangent = (-d).normalized(); return true; }
        return false;
    }
    if (ent->type() == SketchEntityType::Arc) {
        const auto* arc = static_cast<const SketchArc*>(ent);
        if (!arc->center() || !arc->startPoint() || !arc->endPoint()) return false;
        const Eigen::Vector2d c(arc->center()->x(), arc->center()->y());
        if (arc->endPoint()->id() == endpointId) {
            const Eigen::Vector2d r = Eigen::Vector2d(arc->endPoint()->x(), arc->endPoint()->y()) - c;
            if (r.norm() <= 1e-6) return false;
            outTangent = Eigen::Vector2d(-r.y(), r.x()).normalized(); // CCW outward tangent at end
            return true;
        }
        if (arc->startPoint()->id() == endpointId) {
            const Eigen::Vector2d r = Eigen::Vector2d(arc->startPoint()->x(), arc->startPoint()->y()) - c;
            if (r.norm() <= 1e-6) return false;
            outTangent = Eigen::Vector2d(r.y(), -r.x()).normalized(); // reverse-CCW outward tangent at start
            return true;
        }
    }
    return false;
}

SketchOpResult SketchDrawAndSplitOps::addTangentArcFromEndpoint(
    Sketch& sketch, int existingCurveId, int endpointId,
    const Eigen::Vector2d& targetPt2D, int* outNewEndPointId)
{
    SketchOpResult res;
    auto* ep = dynamic_cast<SketchPoint*>(sketch.entity(endpointId));
    Eigen::Vector2d tanDir;
    if (!ep || !endpointOutwardTangent(sketch, existingCurveId, endpointId, tanDir)) {
        res.errorCode = QStringLiteral("ERR_INVALID_ENDPOINT");
        return res;
    }

    const ArcGeom2D geom = computeTangentArcGeometry({ep->x(), ep->y()}, tanDir, targetPt2D);
    if (!geom.valid) {
        res.errorCode = QStringLiteral("ERR_DEGENERATE_ARC");
        return res;
    }

    SketchPoint* endPt = sketch.addPoint(targetPt2D.x(), targetPt2D.y());
    int arcId = -1;
    if (!createOrientedArc(sketch, geom.center, ep, endPt, geom.ccw, &arcId) || arcId < 0) {
        res.errorCode = QStringLiteral("ERR_CREATE_ARC_FAILED");
        return res;
    }
    sketch.addTangentConstraint(existingCurveId, arcId);
    sketch.solve();

    if (outNewEndPointId) *outNewEndPointId = endPt->id();
    res.createdEntityIds = {arcId};
    res.success = true;
    return res;
}

SketchOpResult SketchDrawAndSplitOps::splitEntityAtPoint(
    Sketch& sketch, int entityId, const Eigen::Vector2d& pickPt2D)
{
    SketchOpResult res;
    ISketchEntity* ent = sketch.entity(entityId);
    if (!ent) {
        res.errorCode = QStringLiteral("ERR_ENTITY_NOT_FOUND");
        return res;
    }
    const bool wasConstruction = ent->isConstruction();

    if (ent->type() == SketchEntityType::Line) {
        auto* ln = static_cast<SketchLine*>(ent);
        SketchPoint* p0 = ln->startPoint();
        SketchPoint* p1 = ln->endPoint();
        if (!p0 || !p1) { res.errorCode = QStringLiteral("ERR_INVALID_LINE"); return res; }
        const Eigen::Vector2d a(p0->x(), p0->y()), b(p1->x(), p1->y());
        const Eigen::Vector2d ab = b - a;
        const double len2 = ab.squaredNorm();
        if (len2 <= 1e-6) { res.errorCode = QStringLiteral("ERR_DEGENERATE_LINE"); return res; }
        const double t = std::clamp((pickPt2D - a).dot(ab) / len2, 0.0, 1.0);
        if (t <= 0.02 || t >= 0.98) { res.errorCode = QStringLiteral("ERR_SPLIT_NEAR_ENDPOINT"); return res; }
        const Eigen::Vector2d mid = a + t * ab;
        sketch.removeEntity(entityId);
        SketchPoint* pSplit = sketch.addPoint(mid.x(), mid.y());
        auto* l1 = sketch.addLine(p0, pSplit);
        auto* l2 = sketch.addLine(pSplit, p1);
        l1->setConstruction(wasConstruction);
        l2->setConstruction(wasConstruction);
        res.createdEntityIds = {l1->id(), l2->id()};
        res.removedEntityIds = {entityId};
        res.success = true;
        return res;
    }

    if (ent->type() == SketchEntityType::Arc) {
        auto* arc = static_cast<SketchArc*>(ent);
        SketchPoint* cp = arc->center();
        SketchPoint* p0 = arc->startPoint();
        SketchPoint* p1 = arc->endPoint();
        if (!cp || !p0 || !p1) { res.errorCode = QStringLiteral("ERR_INVALID_ARC"); return res; }
        const Eigen::Vector2d c(cp->x(), cp->y());
        const double r = std::hypot(p0->x() - c.x(), p0->y() - c.y());
        if (r <= 1e-4) { res.errorCode = QStringLiteral("ERR_DEGENERATE_ARC"); return res; }
        const double a0 = wrap2Pi(std::atan2(p0->y() - c.y(), p0->x() - c.x()));
        const double a1 = wrap2Pi(std::atan2(p1->y() - c.y(), p1->x() - c.x()));
        const double ap = wrap2Pi(std::atan2(pickPt2D.y() - c.y(), pickPt2D.x() - c.x()));
        const double sweep = ccwDelta(a0, a1);
        const double sub = ccwDelta(a0, ap);
        const double frac = sub / sweep;
        if (frac <= 0.02 || frac >= 0.98) { res.errorCode = QStringLiteral("ERR_SPLIT_OUTSIDE_ARC"); return res; }
        const Eigen::Vector2d sp = c + r * Eigen::Vector2d(std::cos(ap), std::sin(ap));
        sketch.removeEntity(entityId);
        SketchPoint* pSplit = sketch.addPoint(sp.x(), sp.y());
        SketchPoint* c1 = sketch.addPoint(c.x(), c.y());
        SketchPoint* c2 = sketch.addPoint(c.x(), c.y());
        auto* arc1 = sketch.addArc(c1, p0, pSplit);
        auto* arc2 = sketch.addArc(c2, pSplit, p1);
        arc1->setConstruction(wasConstruction);
        arc2->setConstruction(wasConstruction);
        res.createdEntityIds = {arc1->id(), arc2->id()};
        res.removedEntityIds = {entityId};
        res.success = true;
        return res;
    }

    if (ent->type() == SketchEntityType::Circle) {
        auto* cir = static_cast<SketchCircle*>(ent);
        if (!cir->center() || cir->radius() <= 1e-4) { res.errorCode = QStringLiteral("ERR_INVALID_CIRCLE"); return res; }
        const Eigen::Vector2d c(cir->center()->x(), cir->center()->y());
        const double r = cir->radius();
        const double a0 = std::atan2(pickPt2D.y() - c.y(), pickPt2D.x() - c.x());
        const double a1 = a0 + kPi;
        const Eigen::Vector2d ptA = c + r * Eigen::Vector2d(std::cos(a0), std::sin(a0));
        const Eigen::Vector2d ptB = c + r * Eigen::Vector2d(std::cos(a1), std::sin(a1));
        sketch.removeEntity(entityId);
        SketchPoint* pA = sketch.addPoint(ptA.x(), ptA.y());
        SketchPoint* pB = sketch.addPoint(ptB.x(), ptB.y());
        SketchPoint* c1 = sketch.addPoint(c.x(), c.y());
        SketchPoint* c2 = sketch.addPoint(c.x(), c.y());
        auto* arc1 = sketch.addArc(c1, pA, pB);
        auto* arc2 = sketch.addArc(c2, pB, pA);
        arc1->setConstruction(wasConstruction);
        arc2->setConstruction(wasConstruction);
        res.createdEntityIds = {arc1->id(), arc2->id()};
        res.removedEntityIds = {entityId};
        res.success = true;
        return res;
    }

    res.errorCode = QStringLiteral("ERR_UNSUPPORTED_ENTITY");
    return res;
}

} // namespace TubeCAD::Model
