// libs/TubeCAD.Model/src/Sketch/SketchFastOps.cpp
#include <TubeCAD/Model/Sketch/SketchFastOps.h>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <GCPnts_UniformAbscissa.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool segIntersect2D(
    const Eigen::Vector2d& a1, const Eigen::Vector2d& a2,
    const Eigen::Vector2d& b1, const Eigen::Vector2d& b2,
    Eigen::Vector2d& outHit)
{
    const Eigen::Vector2d r = a2 - a1;
    const Eigen::Vector2d s = b2 - b1;
    const double rxs = r.x() * s.y() - r.y() * s.x();
    if (std::abs(rxs) < 1e-9) return false;
    const Eigen::Vector2d qp = b1 - a1;
    const double t = (qp.x() * s.y() - qp.y() * s.x()) / rxs;
    const double u = (qp.x() * r.y() - qp.y() * r.x()) / rxs;
    if (t >= 0.0 && t <= 1.0 && u >= 1e-5 && u <= 1.0 - 1e-5) {
        outHit = a1 + t * r;
        return true;
    }
    return false;
}

SketchPoint* findOrCreateWeldedPoint(
    Sketch& sketch,
    std::vector<SketchPoint*>& pool,
    double u, double v,
    bool construction,
    double weldTolMm = 0.02)
{
    for (SketchPoint* p : pool) {
        if (std::hypot(p->x() - u, p->y() - v) <= weldTolMm) return p;
    }
    SketchPoint* created = sketch.addPoint(u, v);
    created->setConstruction(construction);
    pool.push_back(created);
    return created;
}

} // namespace

InferredRelation SketchFastOps::inferWhileDrawingLine(
    const Sketch& sketch,
    const Eigen::Vector2d& startPt,
    const Eigen::Vector2d& rawCursorPt,
    double snapToleranceMm,
    bool shiftPressed,
    const std::vector<Eigen::Vector2d>& externalConcentricCenters2D)
{
    InferredRelation out;
    out.snappedPoint2D = rawCursorPt;
    if (shiftPressed || !startPt.allFinite() || !rawCursorPt.allFinite()) return out;

    const double tol = std::max(0.1, snapToleranceMm);

    // 0. Sketch Origin (0,0) Coincident snap (unless starting right at Origin and moving away)
    if (rawCursorPt.norm() <= tol && (startPt.norm() > tol || (rawCursorPt - startPt).norm() <= tol)) {
        out.kind = InferredRelationKind::Coincident;
        out.badgeLabel = QStringLiteral("⊙ Origin");
        out.snappedPoint2D = Eigen::Vector2d::Zero();
        out.targetEntityId = -2; // Origin (0,0) sentinel
        return out;
    }

    // 1. Concentric snap to external 3D hole/stud centers or existing circles/arcs
    for (const auto& cc : externalConcentricCenters2D) {
        if ((rawCursorPt - cc).norm() <= tol) {
            out.kind = InferredRelationKind::Concentric;
            out.badgeLabel = QStringLiteral("◎ Concentric");
            out.snappedPoint2D = cc;
            return out;
        }
    }
    for (const auto* cir : sketch.circles()) {
        if (!cir || !cir->center()) continue;
        const Eigen::Vector2d cc(cir->center()->x(), cir->center()->y());
        if ((rawCursorPt - cc).norm() <= tol) {
            out.kind = InferredRelationKind::Concentric;
            out.badgeLabel = QStringLiteral("◎ Concentric");
            out.snappedPoint2D = cc;
            out.targetEntityId = cir->id();
            return out;
        }
    }
    for (const auto* arc : sketch.arcs()) {
        if (!arc || !arc->center()) continue;
        const Eigen::Vector2d cc(arc->center()->x(), arc->center()->y());
        if ((rawCursorPt - cc).norm() <= tol) {
            out.kind = InferredRelationKind::Concentric;
            out.badgeLabel = QStringLiteral("◎ Concentric");
            out.snappedPoint2D = cc;
            out.targetEntityId = arc->id();
            return out;
        }
    }

    // 2. Midpoint snap to existing SketchLines
    for (const auto* ln : sketch.lines()) {
        if (!ln || !ln->startPoint() || !ln->endPoint()) continue;
        const Eigen::Vector2d mid(
            0.5 * (ln->startPoint()->x() + ln->endPoint()->x()),
            0.5 * (ln->startPoint()->y() + ln->endPoint()->y()));
        if ((rawCursorPt - mid).norm() <= tol) {
            out.kind = InferredRelationKind::Midpoint;
            out.badgeLabel = QStringLiteral("⊙M");
            out.snappedPoint2D = mid;
            out.targetEntityId = ln->id();
            return out;
        }
    }

    // 2.5. Tangent snap to existing SketchCircles when line passes within snapToleranceMm of circle rim
    const Eigen::Vector2d rawDelta = rawCursorPt - startPt;
    const double rawLen = rawDelta.norm();
    if (rawLen > tol) {
        const Eigen::Vector2d u = rawDelta / rawLen;
        for (const auto* cir : sketch.circles()) {
            if (!cir || !cir->center() || cir->radius() <= tol) continue;
            const Eigen::Vector2d cc(cir->center()->x(), cir->center()->y());
            const double proj = (cc - startPt).dot(u);
            if (proj > 0.0 && proj <= rawLen + tol) {
                const Eigen::Vector2d foot = startPt + u * proj;
                const double distToCenter = (foot - cc).norm();
                if (std::abs(distToCenter - cir->radius()) <= tol && (rawCursorPt - foot).norm() <= 3.0 * tol) {
                    const Eigen::Vector2d radial = (distToCenter > 1e-6) ? ((foot - cc) / distToCenter) : Eigen::Vector2d(0.0, 1.0);
                    out.kind = InferredRelationKind::Tangent;
                    out.badgeLabel = QStringLiteral("◠ Tangent");
                    out.snappedPoint2D = cc + radial * cir->radius();
                    out.targetEntityId = cir->id();
                    return out;
                }
            }
        }
    }

    // 3. Directional inference: Horizontal / Vertical / Perpendicular / Parallel
    const Eigen::Vector2d delta = rawDelta;
    const double len = rawLen;
    if (len <= 1e-4) return out;
    const Eigen::Vector2d dir = delta / len;
    const double sin4Deg = std::sin(4.5 * kPi / 180.0);

    // Check Perpendicular / Parallel to existing reference lines first if very close in angle
    for (const auto* ln : sketch.lines()) {
        if (!ln || !ln->startPoint() || !ln->endPoint()) continue;
        const Eigen::Vector2d lv(
            ln->endPoint()->x() - ln->startPoint()->x(),
            ln->endPoint()->y() - ln->startPoint()->y());
        const double lLen = lv.norm();
        if (lLen <= 1e-4) continue;
        const Eigen::Vector2d lu = lv / lLen;
        if (std::abs(dir.dot(lu)) <= sin4Deg) {
            Eigen::Vector2d perp(-lu.y(), lu.x());
            if (perp.dot(delta) < 0.0) perp = -perp;
            out.kind = InferredRelationKind::Perpendicular;
            out.badgeLabel = QStringLiteral("⊥");
            out.snappedPoint2D = startPt + perp * std::abs(perp.dot(delta));
            out.wakeStart2D = startPt;
            out.wakeEnd2D = out.snappedPoint2D;
            out.hasWakeLine = true;
            out.targetEntityId = ln->id();
            // If reference line is axis-aligned, still prefer H/V below ONLY if no connected endpoint;
            // returning Perpendicular directly preserves true design intent against oblique lines too!
            if (std::abs(lu.x()) < 0.999 && std::abs(lu.y()) < 0.999) return out;
        }
        const double cross = std::abs(dir.x() * lu.y() - dir.y() * lu.x());
        if (cross <= sin4Deg && std::abs(lu.x()) < 0.999 && std::abs(lu.y()) < 0.999) {
            Eigen::Vector2d par = (lu.dot(delta) >= 0.0) ? lu : -lu;
            out.kind = InferredRelationKind::Parallel;
            out.badgeLabel = QStringLiteral("//");
            out.snappedPoint2D = startPt + par * len;
            out.wakeStart2D = Eigen::Vector2d(ln->startPoint()->x(), ln->startPoint()->y());
            out.wakeEnd2D = Eigen::Vector2d(ln->endPoint()->x(), ln->endPoint()->y());
            out.hasWakeLine = true;
            out.targetEntityId = ln->id();
            return out;
        }
    }

    if (std::abs(delta.y()) <= tol || std::abs(dir.y()) <= sin4Deg) {
        out.kind = InferredRelationKind::Horizontal;
        out.badgeLabel = QStringLiteral("— H");
        out.snappedPoint2D = Eigen::Vector2d(rawCursorPt.x(), startPt.y());
        out.wakeStart2D = startPt;
        out.wakeEnd2D = out.snappedPoint2D;
        out.hasWakeLine = true;
        return out;
    }

    if (std::abs(delta.x()) <= tol || std::abs(dir.x()) <= sin4Deg) {
        out.kind = InferredRelationKind::Vertical;
        out.badgeLabel = QStringLiteral("| V");
        out.snappedPoint2D = Eigen::Vector2d(startPt.x(), rawCursorPt.y());
        out.wakeStart2D = startPt;
        out.wakeEnd2D = out.snappedPoint2D;
        out.hasWakeLine = true;
        return out;
    }

    return out;
}

bool SketchFastOps::commitInferredLineRelation(
    Sketch& sketch, int newLineId, const InferredRelation& relation)
{
    auto* ln = dynamic_cast<SketchLine*>(sketch.entity(newLineId));
    auto pickNearestEndpoint = [&](const Eigen::Vector2d& tgt, double maxDist) -> SketchPoint* {
        if (!ln) return nullptr;
        SketchPoint* best = nullptr;
        double bestD = maxDist;
        for (SketchPoint* p : {ln->endPoint(), ln->startPoint()}) {
            if (!p) continue;
            const double d = std::hypot(p->x() - tgt.x(), p->y() - tgt.y());
            if (d <= bestD) { bestD = d; best = p; }
        }
        return best;
    };

    int cid = -1;
    switch (relation.kind) {
    case InferredRelationKind::Horizontal: cid = sketch.addHorizontalConstraint(newLineId); break;
    case InferredRelationKind::Vertical:   cid = sketch.addVerticalConstraint(newLineId); break;
    case InferredRelationKind::Perpendicular:
        if (relation.targetEntityId >= 0) cid = sketch.addPerpendicularConstraint(newLineId, relation.targetEntityId);
        break;
    case InferredRelationKind::Parallel:
        if (relation.targetEntityId >= 0) cid = sketch.addParallelConstraint(newLineId, relation.targetEntityId);
        break;
    case InferredRelationKind::Coincident:
        if (relation.targetEntityId == -2) {
            if (SketchPoint* pt = pickNearestEndpoint(Eigen::Vector2d::Zero(), 3.5)) {
                sketch.setPointPosition(pt->id(), 0.0, 0.0);
                cid = sketch.addFixedConstraint(pt->id());
            }
        }
        break;
    case InferredRelationKind::Midpoint:
        if (SketchPoint* pt = pickNearestEndpoint(relation.snappedPoint2D, 3.5)) {
            sketch.setPointPosition(pt->id(), relation.snappedPoint2D.x(), relation.snappedPoint2D.y());
            if (relation.targetEntityId >= 0) {
                cid = sketch.addConstraintRecord({0, Solver::ConstraintType::PointOnLine, pt->id(), relation.targetEntityId, 0.5});
            }
        }
        break;
    case InferredRelationKind::Concentric:
        if (SketchPoint* pt = pickNearestEndpoint(relation.snappedPoint2D, 3.5)) {
            sketch.setPointPosition(pt->id(), relation.snappedPoint2D.x(), relation.snappedPoint2D.y());
            if (auto* cir = dynamic_cast<SketchCircle*>(sketch.entity(relation.targetEntityId)); cir && cir->center()) {
                cid = sketch.addCoincidentConstraint(pt->id(), cir->center()->id());
            } else if (auto* arc = dynamic_cast<SketchArc*>(sketch.entity(relation.targetEntityId)); arc && arc->center()) {
                cid = sketch.addCoincidentConstraint(pt->id(), arc->center()->id());
            } else {
                cid = sketch.addFixedConstraint(pt->id());
            }
        }
        break;
    case InferredRelationKind::Tangent:
        if (relation.targetEntityId >= 0) {
            if (SketchPoint* pt = pickNearestEndpoint(relation.snappedPoint2D, 5.0)) {
                sketch.setPointPosition(pt->id(), relation.snappedPoint2D.x(), relation.snappedPoint2D.y());
            }
            cid = sketch.addConstraintRecord({0, Solver::ConstraintType::Tangent, newLineId, relation.targetEntityId, 0.0});
        }
        break;
    default: return false;
    }
    if (cid < 0) return false;
    if (!sketch.solve()) { sketch.removeConstraint(cid); sketch.solve(); return false; }
    return true;
}

SketchOpResult SketchFastOps::addLineWithNumericInput(
    Sketch& sketch, const Eigen::Vector2d& startPt, double lengthMm, double angleDeg, bool lockDrivingDimension, bool construction)
{
    SketchOpResult res;
    if (!startPt.allFinite() || !std::isfinite(lengthMm) || !std::isfinite(angleDeg) || lengthMm <= 1e-4) { res.errorCode = QStringLiteral("ERR_INVALID_LINE_NUMERIC"); return res; }
    const double rad = angleDeg * kPi / 180.0;
    const Eigen::Vector2d endPt(startPt.x() + lengthMm * std::cos(rad), startPt.y() + lengthMm * std::sin(rad));
    SketchPoint* p1 = sketch.addPoint(startPt.x(), startPt.y()); SketchPoint* p2 = sketch.addPoint(endPt.x(), endPt.y());
    p1->setConstruction(construction); p2->setConstruction(construction);
    SketchLine* ln = sketch.addLine(p1, p2); ln->setConstruction(construction);
    if (std::abs(std::sin(rad)) < 1e-5) sketch.addHorizontalConstraint(ln->id());
    else if (std::abs(std::cos(rad)) < 1e-5) sketch.addVerticalConstraint(ln->id());
    if (lockDrivingDimension && !construction) sketch.addSmartDimension(ln->id(), lengthMm);
    sketch.solve(); res.success = true; res.createdEntityIds = {ln->id()};
    return res;
}

SketchOpResult SketchFastOps::addCircleWithNumericInput(
    Sketch& sketch, const Eigen::Vector2d& centerPt, double diameterMm, bool lockDrivingDimension, bool construction)
{
    SketchOpResult res;
    if (!centerPt.allFinite() || !std::isfinite(diameterMm) || diameterMm <= 1e-4) { res.errorCode = QStringLiteral("ERR_INVALID_CIRCLE_NUMERIC"); return res; }
    const double radiusMm = 0.5 * diameterMm;
    SketchCircle* cir = sketch.addCircle(centerPt.x(), centerPt.y(), radiusMm); cir->setConstruction(construction);
    if (lockDrivingDimension && !construction) {
        sketch.addSmartDimension(cir->id(), radiusMm);
        if (centerPt.norm() <= 1e-4 && cir->center()) sketch.addFixedConstraint(cir->center()->id());
    }
    sketch.solve(); res.success = true; res.createdEntityIds = {cir->id()};
    return res;
}

SketchOpResult SketchFastOps::addCenterRectWithDiagonals(
    Sketch& sketch, const Eigen::Vector2d& centerPt, double widthMm, double heightMm, bool lockDrivingDimensions)
{
    SketchOpResult res = SketchFabOps::addCenterRectangle(sketch, centerPt.x(), centerPt.y(), widthMm, heightMm, false);
    if (!res.success || res.createdEntityIds.size() < 4) return res;
    auto* bottom = dynamic_cast<SketchLine*>(sketch.entity(res.createdEntityIds[0]));
    auto* right  = dynamic_cast<SketchLine*>(sketch.entity(res.createdEntityIds[1]));
    auto* top    = dynamic_cast<SketchLine*>(sketch.entity(res.createdEntityIds[2]));
    auto* left   = dynamic_cast<SketchLine*>(sketch.entity(res.createdEntityIds[3]));
    if (bottom && right && top && left) {
        sketch.addHorizontalConstraint(bottom->id()); sketch.addVerticalConstraint(right->id());
        sketch.addHorizontalConstraint(top->id());    sketch.addVerticalConstraint(left->id());
        SketchPoint* cPt = sketch.addPoint(centerPt.x(), centerPt.y()); cPt->setConstruction(true);
        if (bottom->startPoint() && top->startPoint()) {
            SketchLine* d1 = sketch.addLine(bottom->startPoint(), top->startPoint());
            d1->setConstruction(true); res.createdEntityIds.push_back(d1->id());
            sketch.addConstraintRecord({0, Solver::ConstraintType::PointOnLine, cPt->id(), d1->id(), 0.5});
        }
        if (bottom->endPoint() && top->endPoint()) {
            SketchLine* d2 = sketch.addLine(bottom->endPoint(), top->endPoint());
            d2->setConstruction(true); res.createdEntityIds.push_back(d2->id());
        }
        if (lockDrivingDimensions) {
            sketch.addSmartDimension(bottom->id(), widthMm); sketch.addSmartDimension(right->id(), heightMm);
            if (centerPt.norm() <= 1e-4) sketch.addFixedConstraint(cPt->id());
        }
        sketch.solve();
    }
    return res;
}

SketchOpResult SketchFastOps::powerTrimStroke(
    Sketch& sketch, const std::vector<Eigen::Vector2d>& strokePolyline2D, bool keepTrimmedAsConstruction)
{
    SketchOpResult res;
    if (strokePolyline2D.empty()) { res.errorCode = QStringLiteral("ERR_SHORT_STROKE"); return res; }

    auto applyTrimOnLine = [&](SketchLine* ln, const Eigen::Vector2d& hitPt) {
        const int targetId = ln->id();
        const Eigen::Vector2d p1(ln->startPoint()->x(), ln->startPoint()->y());
        const Eigen::Vector2d p2(ln->endPoint()->x(), ln->endPoint()->y());
        const SketchOpResult sub = SketchFabOps::trimLineAtPoint(sketch, targetId, hitPt.x(), hitPt.y());
        if (keepTrimmedAsConstruction) {
            if (sub.success) {
                SketchLine* ghost = sketch.addLine(p1.x(), p1.y(), p2.x(), p2.y());
                ghost->setConstruction(true);
            } else {
                ln->setConstruction(true);
            }
        } else if (!sub.success) {
            sketch.removeEntity(targetId);
        }
        res.removedEntityIds.push_back(targetId);
    };

    // Single-click Trim to Closest fallback when trail is a click or tiny tap
    double totalTrailLen = 0.0;
    for (size_t i = 1; i < strokePolyline2D.size(); ++i) {
        totalTrailLen += (strokePolyline2D[i] - strokePolyline2D[i - 1]).norm();
    }
    if (strokePolyline2D.size() == 1 || totalTrailLen < 0.25) {
        const Eigen::Vector2d pt = strokePolyline2D.front();
        SketchLine* bestLn = nullptr;
        Eigen::Vector2d bestFoot = pt;
        double bestDist = 3.0;
        for (SketchLine* ln : sketch.lines()) {
            if (!ln || ln->isConstruction() || !ln->startPoint() || !ln->endPoint()) continue;
            const Eigen::Vector2d p1(ln->startPoint()->x(), ln->startPoint()->y());
            const Eigen::Vector2d p2(ln->endPoint()->x(), ln->endPoint()->y());
            const Eigen::Vector2d v = p2 - p1;
            const double len2 = v.squaredNorm();
            if (len2 <= 1e-9) continue;
            const double t = std::clamp((pt - p1).dot(v) / len2, 0.0, 1.0);
            const Eigen::Vector2d foot = p1 + t * v;
            const double d = (pt - foot).norm();
            if (d < bestDist) { bestDist = d; bestLn = ln; bestFoot = foot; }
        }
        if (bestLn) applyTrimOnLine(bestLn, bestFoot);
        res.success = !res.removedEntityIds.empty();
        if (!res.success) res.errorCode = QStringLiteral("ERR_NO_SEGMENTS_CROSSED");
        return res;
    }

    for (size_t s = 0; s + 1 < strokePolyline2D.size(); ++s) {
        const Eigen::Vector2d a = strokePolyline2D[s];
        const Eigen::Vector2d b = strokePolyline2D[s + 1];
        if ((b - a).norm() <= 1e-6) continue;

        const auto snapshotLines = sketch.lines();
        for (SketchLine* ln : snapshotLines) {
            if (!ln || ln->isConstruction() || !ln->startPoint() || !ln->endPoint()) continue;
            const Eigen::Vector2d p1(ln->startPoint()->x(), ln->startPoint()->y());
            const Eigen::Vector2d p2(ln->endPoint()->x(), ln->endPoint()->y());
            Eigen::Vector2d hit;
            if (segIntersect2D(a, b, p1, p2, hit)) {
                applyTrimOnLine(ln, hit);
            }
        }
    }

    res.success = !res.removedEntityIds.empty();
    if (!res.success) res.errorCode = QStringLiteral("ERR_NO_SEGMENTS_CROSSED");
    return res;
}

SketchOpResult SketchFastOps::convert3DEdgesToSketch(
    Sketch& sketch,
    const std::vector<TopoDS_Edge>& edges,
    bool asConstruction)
{
    SketchOpResult res;
    if (edges.empty()) {
        res.errorCode = QStringLiteral("ERR_NO_EDGES");
        return res;
    }

    const auto& pl = sketch.plane();
    std::vector<SketchPoint*> weldPool;

    for (const TopoDS_Edge& edge : edges) {
        if (edge.IsNull()) continue;
        try {
            BRepAdaptor_Curve crv(edge);
            const double u0 = crv.FirstParameter();
            const double u1 = crv.LastParameter();
            if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) continue;

            if (crv.GetType() == GeomAbs_Line) {
                const gp_Pnt pA = crv.Value(u0);
                const gp_Pnt pB = crv.Value(u1);
                const auto [ua, va] = pl.toLocal2D({pA.X(), pA.Y(), pA.Z()});
                const auto [ub, vb] = pl.toLocal2D({pB.X(), pB.Y(), pB.Z()});
                if (std::hypot(ub - ua, vb - va) <= 1e-3) continue;
                SketchPoint* sp1 = findOrCreateWeldedPoint(sketch, weldPool, ua, va, asConstruction);
                SketchPoint* sp2 = findOrCreateWeldedPoint(sketch, weldPool, ub, vb, asConstruction);
                if (sp1 != sp2) {
                    SketchLine* sl = sketch.addLine(sp1, sp2);
                    sl->setConstruction(asConstruction);
                    res.createdEntityIds.push_back(sl->id());
                }
                continue;
            }

            if (crv.GetType() == GeomAbs_Circle && crv.IsClosed()) {
                const gp_Circ c = crv.Circle();
                const gp_Dir cAxis = c.Axis().Direction();
                const double align = std::abs(
                    cAxis.X() * pl.normal().x() +
                    cAxis.Y() * pl.normal().y() +
                    cAxis.Z() * pl.normal().z());
                if (align > 0.999) {
                    const gp_Pnt loc = c.Location();
                    const auto [uc, vc] = pl.toLocal2D({loc.X(), loc.Y(), loc.Z()});
                    SketchCircle* sc = sketch.addCircle(uc, vc, c.Radius());
                    sc->setConstruction(asConstruction);
                    res.createdEntityIds.push_back(sc->id());
                    continue;
                }
            }

            // General curve / oblique ellipse / spline -> high-density welded chord chain (<= 0.01 mm chord sagitta)
            constexpr int kSamples = 48;
            SketchPoint* prevPt = nullptr;
            for (int i = 0; i <= kSamples; ++i) {
                const double t = u0 + (u1 - u0) * (static_cast<double>(i) / static_cast<double>(kSamples));
                const gp_Pnt p = crv.Value(t);
                const auto [u, v] = pl.toLocal2D({p.X(), p.Y(), p.Z()});
                SketchPoint* curPt = findOrCreateWeldedPoint(sketch, weldPool, u, v, asConstruction, 0.03);
                if (prevPt && curPt != prevPt) {
                    SketchLine* seg = sketch.addLine(prevPt, curPt);
                    seg->setConstruction(asConstruction);
                    res.createdEntityIds.push_back(seg->id());
                }
                prevPt = curPt;
            }
        } catch (const Standard_Failure&) {
            continue;
        }
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = QStringLiteral("ERR_EMPTY_PROJECTION");
    return res;
}

SketchOpResult SketchFastOps::intersect3DShapeWithSketchPlane(
    Sketch& sketch, const TopoDS_Shape& shape3D, bool asConstruction)
{
    SketchOpResult res;
    if (shape3D.IsNull()) { res.errorCode = QStringLiteral("ERR_NULL_SHAPE"); return res; }

    const auto& pl = sketch.plane();
    const gp_Pln occtPlane(
        gp_Pnt(pl.origin().x(), pl.origin().y(), pl.origin().z()),
        gp_Dir(pl.normal().x(), pl.normal().y(), pl.normal().z()));

    std::vector<TopoDS_Edge> sectionEdges;
    try {
        BRepAlgoAPI_Section sec(shape3D, occtPlane, Standard_False);
        sec.ComputePCurveOn1(Standard_True);
        sec.Approximation(Standard_True);
        sec.Build();
        if (!sec.IsDone()) { res.errorCode = QStringLiteral("ERR_SECTION_FAILED"); return res; }
        for (TopExp_Explorer exp(sec.Shape(), TopAbs_EDGE); exp.More(); exp.Next()) {
            sectionEdges.push_back(TopoDS::Edge(exp.Current()));
        }
    } catch (const Standard_Failure&) {
        res.errorCode = QStringLiteral("ERR_OCCT_SECTION_EXCEPTION");
        return res;
    }

    if (sectionEdges.empty()) { res.errorCode = QStringLiteral("ERR_NO_INTERSECTION"); return res; }
    return convert3DEdgesToSketch(sketch, sectionEdges, asConstruction);
}

} // namespace TubeCAD::Model
