// libs/TubeCAD.Model/src/Sketch/SketchFabOps.cpp
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Model {

namespace Detail {

void pruneOrphanSketchPoint(Sketch& sketch, SketchPoint* pt)
{
    if (!pt) return;
    const int pid = pt->id();
    for (ISketchEntity* ent : sketch.entities()) {
        if (!ent || ent->id() == pid) continue;
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            if (l->startPoint() == pt || l->endPoint() == pt) return;
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            if (a->center() == pt || a->startPoint() == pt || a->endPoint() == pt) return;
        } else if (ent->type() == SketchEntityType::Circle) {
            auto* c = static_cast<SketchCircle*>(ent);
            if (c->center() == pt) return;
        }
    }
    for (const auto& c : sketch.constraints()) {
        if (c.entity1Id == pid || c.entity2Id == pid) return;
    }
    for (const auto& d : sketch.dimensions()) {
        if (d.entity1Id == pid || d.entity2Id == pid) return;
    }
    sketch.removeEntity(pid);
}

} // namespace Detail

namespace {

using Detail::cross2;
using Detail::extractRawCurves;
using Detail::intersectCurvePair;
using Detail::kPi;
using Detail::kTwoPi;
using Detail::pruneOrphanSketchPoint;
using Detail::RawCurve;

constexpr double kGeomTol = 1e-4;

bool finite2(double x, double y) { return std::isfinite(x) && std::isfinite(y); }
Eigen::Vector2d toVec2(const SketchPoint* pt) { return Eigen::Vector2d(pt->x(), pt->y()); }

} // namespace

SketchOpResult SketchFabOps::addCenterRectangle(Sketch& sketch,
                                                double cx, double cy,
                                                double width, double height,
                                                bool construction)
{
    SketchOpResult res;
    if (!finite2(cx, cy) || !finite2(width, height) || width <= kGeomTol || height <= kGeomTol) {
        res.errorCode = "ERR_INVALID_DIMENSIONS";
        return res;
    }

    const double hw = 0.5 * width;
    const double hh = 0.5 * height;
    SketchPoint* pts[4] = {
        sketch.addPoint(cx - hw, cy - hh),
        sketch.addPoint(cx + hw, cy - hh),
        sketch.addPoint(cx + hw, cy + hh),
        sketch.addPoint(cx - hw, cy + hh)
    };
    for (SketchPoint* p : pts) p->setConstruction(construction);

    res.createdEntityIds.reserve(4);
    for (int i = 0; i < 4; ++i) {
        SketchLine* l = sketch.addLine(pts[i], pts[(i + 1) % 4]);
        l->setConstruction(construction);
        res.createdEntityIds.push_back(l->id());
    }
    res.success = true;
    return res;
}

SketchOpResult SketchFabOps::addSlot(Sketch& sketch,
                                     double x1, double y1,
                                     double x2, double y2,
                                     double width,
                                     bool construction)
{
    SketchOpResult res;
    if (!finite2(x1, y1) || !finite2(x2, y2) || !std::isfinite(width) || width <= kGeomTol) {
        res.errorCode = "ERR_INVALID_SLOT";
        return res;
    }
    const double dx = x2 - x1;
    const double dy = y2 - y1;
    const double length = std::hypot(dx, dy);
    if (!std::isfinite(length) || length <= kGeomTol) {
        res.errorCode = "ERR_INVALID_SLOT";
        return res;
    }

    const double r = 0.5 * width;
    const Eigen::Vector2d t(dx / length, dy / length);
    const Eigen::Vector2d n(-t.y(), t.x());
    const Eigen::Vector2d c1Pos(x1, y1);
    const Eigen::Vector2d c2Pos(x2, y2);

    const Eigen::Vector2d p1Right = c1Pos - r * n;
    const Eigen::Vector2d p2Right = c2Pos - r * n;
    const Eigen::Vector2d p2Left  = c2Pos + r * n;
    const Eigen::Vector2d p1Left  = c1Pos + r * n;

    SketchPoint* ptC1 = sketch.addPoint(c1Pos.x(), c1Pos.y());
    SketchPoint* ptC2 = sketch.addPoint(c2Pos.x(), c2Pos.y());
    SketchPoint* pt1R = sketch.addPoint(p1Right.x(), p1Right.y());
    SketchPoint* pt2R = sketch.addPoint(p2Right.x(), p2Right.y());
    SketchPoint* pt2L = sketch.addPoint(p2Left.x(), p2Left.y());
    SketchPoint* pt1L = sketch.addPoint(p1Left.x(), p1Left.y());
    for (SketchPoint* p : {ptC1, ptC2, pt1R, pt2R, pt2L, pt1L}) p->setConstruction(construction);

    // CCW closed obround: side1 -> right outward 180-deg arc -> side2 -> left outward 180-deg arc
    SketchLine* side1 = sketch.addLine(pt1R, pt2R);
    SketchArc* arc2   = sketch.addArc(ptC2, pt2R, pt2L);
    SketchLine* side2 = sketch.addLine(pt2L, pt1L);
    SketchArc* arc1   = sketch.addArc(ptC1, pt1L, pt1R);
    side1->setConstruction(construction);
    arc2->setConstruction(construction);
    side2->setConstruction(construction);
    arc1->setConstruction(construction);

    res.success = true;
    res.createdEntityIds = {side1->id(), arc2->id(), side2->id(), arc1->id()};
    return res;
}

SketchOpResult SketchFabOps::addRegularPolygon(Sketch& sketch,
                                               double cx, double cy,
                                               double radius, int sides,
                                               double rotationDeg,
                                               bool construction)
{
    SketchOpResult res;
    if (!finite2(cx, cy) || !std::isfinite(radius) || !std::isfinite(rotationDeg) ||
        sides < 3 || sides > 64 || radius <= kGeomTol) {
        res.errorCode = "ERR_INVALID_POLYGON";
        return res;
    }

    const double rotRad = rotationDeg * kPi / 180.0;
    std::vector<SketchPoint*> pts;
    pts.reserve(static_cast<size_t>(sides));
    for (int i = 0; i < sides; ++i) {
        const double ang = rotRad + kTwoPi * static_cast<double>(i) / static_cast<double>(sides);
        SketchPoint* p = sketch.addPoint(cx + radius * std::cos(ang), cy + radius * std::sin(ang));
        p->setConstruction(construction);
        pts.push_back(p);
    }

    res.createdEntityIds.reserve(static_cast<size_t>(sides));
    for (int i = 0; i < sides; ++i) {
        SketchLine* l = sketch.addLine(pts[static_cast<size_t>(i)],
                                       pts[static_cast<size_t>((i + 1) % sides)]);
        l->setConstruction(construction);
        res.createdEntityIds.push_back(l->id());
    }
    res.success = true;
    return res;
}

SketchOpResult SketchFabOps::trimLineAtPoint(Sketch& sketch, int lineId, double pickX, double pickY)
{
    SketchOpResult res;
    if (!finite2(pickX, pickY)) {
        res.errorCode = "ERR_INVALID_PICK";
        return res;
    }
    ISketchEntity* ent = sketch.entity(lineId);
    if (!ent || ent->type() != SketchEntityType::Line) {
        res.errorCode = "ERR_ENTITY_NOT_FOUND";
        return res;
    }
    auto* target = static_cast<SketchLine*>(ent);
    if (!target->startPoint() || !target->endPoint()) {
        res.errorCode = "ERR_INVALID_ENTITY";
        return res;
    }

    SketchPoint* oldStart = target->startPoint();
    SketchPoint* oldEnd = target->endPoint();
    const bool constr = target->isConstruction();
    const Eigen::Vector2d p0 = toVec2(oldStart);
    const Eigen::Vector2d p1 = toVec2(oldEnd);
    const Eigen::Vector2d dir = p1 - p0;
    const double len = dir.norm();
    if (!std::isfinite(len) || len <= 1e-6) {
        res.errorCode = "ERR_DEGENERATE_LINE";
        return res;
    }

    RawCurve targetCurve;
    targetCurve.kind = ProfileEdgeKind::Line;
    targetCurve.entityId = lineId;
    targetCurve.p0 = p0;
    targetCurve.p1 = p1;

    std::vector<double> splits = {0.0, 1.0};
    const std::vector<RawCurve> others = extractRawCurves(sketch, kGeomTol);
    std::vector<double> sOther;
    for (const auto& oc : others) {
        if (oc.entityId == lineId) continue;
        sOther.clear();
        intersectCurvePair(targetCurve, oc, kGeomTol, splits, sOther);
    }

    const double tTol = kGeomTol / len;
    std::sort(splits.begin(), splits.end());
    splits.erase(std::unique(splits.begin(), splits.end(),
                             [tTol](double a, double b) { return std::abs(a - b) <= tTol; }),
                 splits.end());
    if (splits.front() > 1e-9) splits.insert(splits.begin(), 0.0);
    if (splits.back() < 1.0 - 1e-9) splits.push_back(1.0);

    const double tPick = std::clamp((Eigen::Vector2d(pickX, pickY) - p0).dot(dir) / (len * len), 0.0, 1.0);
    size_t segIdx = splits.size() - 2;
    for (size_t i = 0; i + 1 < splits.size(); ++i) {
        if (tPick <= splits[i + 1] + 1e-9) {
            segIdx = i;
            break;
        }
    }

    const double cutStart = splits[segIdx];
    const double cutEnd = splits[segIdx + 1];

    bool reusedStart = false;
    bool reusedEnd = false;
    if (cutStart * len > kGeomTol) {
        const Eigen::Vector2d q = p0 + cutStart * dir;
        SketchPoint* qPt = sketch.addPoint(q.x(), q.y());
        qPt->setConstruction(constr);
        SketchLine* leftLine = sketch.addLine(oldStart, qPt);
        leftLine->setConstruction(constr);
        res.createdEntityIds.push_back(leftLine->id());
        reusedStart = true;
    }
    if ((1.0 - cutEnd) * len > kGeomTol) {
        const Eigen::Vector2d q = p0 + cutEnd * dir;
        SketchPoint* qPt = sketch.addPoint(q.x(), q.y());
        qPt->setConstruction(constr);
        SketchLine* rightLine = sketch.addLine(qPt, oldEnd);
        rightLine->setConstruction(constr);
        res.createdEntityIds.push_back(rightLine->id());
        reusedEnd = true;
    }

    sketch.removeEntity(lineId);
    if (!reusedStart) pruneOrphanSketchPoint(sketch, oldStart);
    if (!reusedEnd && oldEnd != oldStart) pruneOrphanSketchPoint(sketch, oldEnd);

    res.success = true;
    res.removedEntityIds.push_back(lineId);
    return res;
}

SketchOpResult SketchFabOps::extendLineToNearestBoundary(Sketch& sketch, int lineId, bool fromEnd)
{
    SketchOpResult res;
    ISketchEntity* ent = sketch.entity(lineId);
    if (!ent || ent->type() != SketchEntityType::Line) {
        res.errorCode = "ERR_ENTITY_NOT_FOUND";
        return res;
    }
    auto* target = static_cast<SketchLine*>(ent);
    if (!target->startPoint() || !target->endPoint()) {
        res.errorCode = "ERR_INVALID_ENTITY";
        return res;
    }

    SketchPoint* oldStart = target->startPoint();
    SketchPoint* oldEnd = target->endPoint();
    const bool constr = target->isConstruction();
    const Eigen::Vector2d p0 = toVec2(oldStart);
    const Eigen::Vector2d p1 = toVec2(oldEnd);
    const double len = (p1 - p0).norm();
    if (!std::isfinite(len) || len <= 1e-6) {
        res.errorCode = "ERR_DEGENERATE_LINE";
        return res;
    }

    const Eigen::Vector2d rayOrigin = fromEnd ? p1 : p0;
    const Eigen::Vector2d rayDir = fromEnd ? ((p1 - p0) / len) : ((p0 - p1) / len);

    constexpr double kMinRayT = 1e-6;
    double bestT = std::numeric_limits<double>::infinity();
    const std::vector<RawCurve> others = extractRawCurves(sketch, kGeomTol);

    for (const auto& oc : others) {
        if (oc.entityId == lineId) continue;
        if (oc.kind == ProfileEdgeKind::Line) {
            const Eigen::Vector2d seg = oc.p1 - oc.p0;
            const double segLen = seg.norm();
            if (segLen <= 1e-9) continue;
            const double denom = cross2(rayDir, seg);
            if (std::abs(denom) > 1e-10 * segLen) {
                const Eigen::Vector2d r = oc.p0 - rayOrigin;
                const double t = cross2(r, seg) / denom;
                const double u = cross2(r, rayDir) / denom;
                const double uTol = kGeomTol / segLen;
                if (t > kMinRayT && u >= -uTol && u <= 1.0 + uTol && t < bestT) bestT = t;
            } else if (std::abs(cross2(oc.p0 - rayOrigin, rayDir)) <= kGeomTol) {
                const double tA = (oc.p0 - rayOrigin).dot(rayDir);
                const double tB = (oc.p1 - rayOrigin).dot(rayDir);
                if (tA > kMinRayT && tA < bestT) bestT = tA;
                if (tB > kMinRayT && tB < bestT) bestT = tB;
            }
        } else {
            const double proj = (oc.center - rayOrigin).dot(rayDir);
            const Eigen::Vector2d closest = rayOrigin + proj * rayDir;
            const double h = (oc.center - closest).norm();
            if (h > oc.radius + kGeomTol) continue;
            const double chordHalf = (h >= oc.radius)
                ? 0.0 : std::sqrt(std::max(0.0, oc.radius * oc.radius - h * h));
            const double cands[2] = {proj - chordHalf, proj + chordHalf};
            const int count = (chordHalf <= 1e-9) ? 1 : 2;
            for (int k = 0; k < count; ++k) {
                const double t = cands[k];
                if (t <= kMinRayT || t >= bestT) continue;
                const Eigen::Vector2d hit = rayOrigin + t * rayDir;
                if (oc.kind == ProfileEdgeKind::Arc) {
                    const double ang = std::atan2(hit.y() - oc.center.y(), hit.x() - oc.center.x());
                    double param = 0.0;
                    if (!oc.angleToParam(ang, kGeomTol, param)) continue;
                }
                bestT = t;
            }
        }
    }

    if (!std::isfinite(bestT)) {
        res.errorCode = "ERR_NO_BOUNDARY_HIT";
        return res;
    }

    const Eigen::Vector2d hitPt = rayOrigin + bestT * rayDir;
    SketchPoint* newPt = sketch.addPoint(hitPt.x(), hitPt.y());
    newPt->setConstruction(constr);
    SketchLine* newLine = fromEnd ? sketch.addLine(oldStart, newPt) : sketch.addLine(newPt, oldEnd);
    newLine->setConstruction(constr);

    sketch.removeEntity(lineId);
    pruneOrphanSketchPoint(sketch, fromEnd ? oldEnd : oldStart);

    res.success = true;
    res.createdEntityIds.push_back(newLine->id());
    res.removedEntityIds.push_back(lineId);
    return res;
}

} // namespace TubeCAD::Model
