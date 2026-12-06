// libs/TubeCAD.Model/src/Sketch/SketchRelationOps.cpp
// Pure Layer 2 manual geometric relation evaluator & solver-safe applier (0% VTK / QtWidgets / QtGui).
#include <TubeCAD/Model/Sketch/SketchRelationOps.h>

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

bool isRound(const ISketchEntity* e)
{
    return e && (e->type() == SketchEntityType::Circle || e->type() == SketchEntityType::Arc);
}

SketchPoint* centerPointOf(const ISketchEntity* e)
{
    if (!e) return nullptr;
    if (e->type() == SketchEntityType::Circle) return static_cast<const SketchCircle*>(e)->center();
    if (e->type() == SketchEntityType::Arc) return static_cast<const SketchArc*>(e)->center();
    return nullptr;
}

RelationOption makeOpt(SketchRelationKind k, const char* id, const QString& glyph,
                       const char* label, const char* tooltip)
{
    return {k, QString::fromLatin1(id), glyph, QString::fromLatin1(label), QString::fromLatin1(tooltip), false};
}

std::vector<int> dedupValidIds(const Sketch& sk, const std::vector<int>& raw)
{
    std::vector<int> out;
    std::unordered_set<int> seen;
    for (int id : raw) {
        if (id > 0 && sk.entity(id) && seen.insert(id).second) out.push_back(id);
    }
    return out;
}

bool pickSymmetricAxisTriple(const Sketch& sk, const std::vector<int>& ids,
                             int& outE1, int& outE2, const SketchLine*& outAxis)
{
    if (ids.size() != 3) return false;
    const ISketchEntity* ents[3] = {sk.entity(ids[0]), sk.entity(ids[1]), sk.entity(ids[2])};
    if (!ents[0] || !ents[1] || !ents[2]) return false;

    auto tryAxisIdx = [&](int axIdx) -> bool {
        if (ents[axIdx]->type() != SketchEntityType::Line) return false;
        const int iA = (axIdx == 0) ? 1 : 0;
        const int iB = (axIdx == 2) ? 1 : 2;
        const bool samePts = (ents[iA]->type() == SketchEntityType::Point && ents[iB]->type() == SketchEntityType::Point);
        const bool sameLns = (ents[iA]->type() == SketchEntityType::Line && ents[iB]->type() == SketchEntityType::Line);
        const bool sameRnd = (isRound(ents[iA]) && isRound(ents[iB]));
        if (!samePts && !sameLns && !sameRnd) return false;
        outE1 = ids[iA];
        outE2 = ids[iB];
        outAxis = static_cast<const SketchLine*>(ents[axIdx]);
        return true;
    };

    // Priority 1: Construction Centerline
    for (int i = 0; i < 3; ++i) {
        if (ents[i]->type() == SketchEntityType::Line && ents[i]->isConstruction() && tryAxisIdx(i)) return true;
    }
    // Priority 2: Last selected line (3rd click) or unique line
    if (tryAxisIdx(2)) return true;
    for (int i = 0; i < 2; ++i) {
        if (tryAxisIdx(i)) return true;
    }
    return false;
}

bool axisIsValid(const SketchLine* axis)
{
    if (!axis || !axis->startPoint() || !axis->endPoint()) return false;
    const double dx = axis->endPoint()->x() - axis->startPoint()->x();
    const double dy = axis->endPoint()->y() - axis->startPoint()->y();
    return std::hypot(dx, dy) > 1e-4;
}

void reflectPointAcrossLine(double px, double py, const SketchLine* axis, double& outX, double& outY)
{
    const double x0 = axis->startPoint()->x(), y0 = axis->startPoint()->y();
    const double dx = axis->endPoint()->x() - x0, dy = axis->endPoint()->y() - y0;
    const double len2 = dx * dx + dy * dy;
    if (len2 <= 1e-12) { outX = px; outY = py; return; }
    const double t = ((px - x0) * dx + (py - y0) * dy) / len2;
    const double fx = x0 + t * dx, fy = y0 + t * dy;
    outX = 2.0 * fx - px;
    outY = 2.0 * fy - py;
}

} // namespace

std::vector<RelationOption> SketchRelationOps::evaluateValidRelations(
    const Sketch& sk, const std::vector<int>& rawIds)
{
    std::vector<RelationOption> opts;
    const auto ids = dedupValidIds(sk, rawIds);
    if (ids.empty()) return opts;

    if (ids.size() == 1) {
        const ISketchEntity* e = sk.entity(ids[0]);
        if (e->type() == SketchEntityType::Point) {
            opts.push_back(makeOpt(SketchRelationKind::Fix, "fix", QStringLiteral("\u2693"), "Fix", "Fix point coordinates"));
        } else if (e->type() == SketchEntityType::Line) {
            opts.push_back(makeOpt(SketchRelationKind::Horizontal, "horiz", QStringLiteral("\u2014"), "Horizontal", "Make line horizontal"));
            opts.push_back(makeOpt(SketchRelationKind::Vertical, "vert", QStringLiteral("|"), "Vertical", "Make line vertical"));
            opts.push_back(makeOpt(SketchRelationKind::Fix, "fix", QStringLiteral("\u2693"), "Fix", "Fix both endpoints of line"));
            opts.push_back(makeOpt(SketchRelationKind::ToggleConstruction, "constr", QStringLiteral("\u292D"), "Construction", "Toggle construction geometry [X]"));
        } else if (isRound(e)) {
            opts.push_back(makeOpt(SketchRelationKind::Fix, "fix", QStringLiteral("\u2693"), "Fix Center", "Fix circle/arc center"));
            opts.push_back(makeOpt(SketchRelationKind::ToggleConstruction, "constr", QStringLiteral("\u292D"), "Construction", "Toggle construction geometry [X]"));
        }
        return opts;
    }

    if (ids.size() == 2) {
        const ISketchEntity* e1 = sk.entity(ids[0]);
        const ISketchEntity* e2 = sk.entity(ids[1]);
        const auto t1 = e1->type(), t2 = e2->type();

        if (t1 == SketchEntityType::Point && t2 == SketchEntityType::Point) {
            opts.push_back(makeOpt(SketchRelationKind::Coincident, "coinc", QStringLiteral("\u25CF"), "Coincident", "Merge two points"));
            opts.push_back(makeOpt(SketchRelationKind::Horizontal, "horiz", QStringLiteral("\u2014"), "Horizontal", "Align two points horizontally"));
            opts.push_back(makeOpt(SketchRelationKind::Vertical, "vert", QStringLiteral("|"), "Vertical", "Align two points vertically"));
        } else if ((t1 == SketchEntityType::Point && t2 == SketchEntityType::Line) ||
                   (t2 == SketchEntityType::Point && t1 == SketchEntityType::Line)) {
            opts.push_back(makeOpt(SketchRelationKind::Coincident, "coinc", QStringLiteral("\u25CF"), "Coincident", "Place point on line"));
            opts.push_back(makeOpt(SketchRelationKind::Midpoint, "mid", QStringLiteral("\u2299M"), "Midpoint", "Place point at line midpoint"));
        } else if ((t1 == SketchEntityType::Point && isRound(e2)) ||
                   (t2 == SketchEntityType::Point && isRound(e1))) {
            opts.push_back(makeOpt(SketchRelationKind::PointOnCurve, "on_cir", QStringLiteral("\u25CF"), "On Circle", "Place point on circle/arc"));
            opts.push_back(makeOpt(SketchRelationKind::Concentric, "conc", QStringLiteral("\u25CE"), "Concentric", "Align point to circle/arc center"));
        } else if (t1 == SketchEntityType::Line && t2 == SketchEntityType::Line) {
            opts.push_back(makeOpt(SketchRelationKind::Parallel, "par", QStringLiteral("//"), "Parallel", "Make lines parallel"));
            opts.push_back(makeOpt(SketchRelationKind::Perpendicular, "perp", QStringLiteral("\u22A5"), "Perpendicular", "Make lines perpendicular"));
            opts.push_back(makeOpt(SketchRelationKind::Equal, "eq", QStringLiteral("="), "Equal", "Make line lengths equal"));
            opts.push_back(makeOpt(SketchRelationKind::Collinear, "coll", QStringLiteral("\u2261"), "Collinear", "Make lines collinear"));
            opts.push_back(makeOpt(SketchRelationKind::ToggleConstruction, "constr", QStringLiteral("\u292D"), "Construction", "Toggle construction [X]"));
        } else if ((t1 == SketchEntityType::Line && isRound(e2)) ||
                   (t2 == SketchEntityType::Line && isRound(e1))) {
            opts.push_back(makeOpt(SketchRelationKind::Tangent, "tan", QStringLiteral("\u25E0"), "Tangent", "Make line tangent to circle/arc"));
        } else if (isRound(e1) && isRound(e2)) {
            opts.push_back(makeOpt(SketchRelationKind::Equal, "eq", QStringLiteral("="), "Equal", "Make radii equal"));
            opts.push_back(makeOpt(SketchRelationKind::Concentric, "conc", QStringLiteral("\u25CE"), "Concentric", "Make centers concentric"));
            opts.push_back(makeOpt(SketchRelationKind::Tangent, "tan", QStringLiteral("\u25E0"), "Tangent", "Make circles/arcs tangent"));
        }
        return opts;
    }

    if (ids.size() == 3) {
        int e1 = -1, e2 = -1;
        const SketchLine* axis = nullptr;
        if (pickSymmetricAxisTriple(sk, ids, e1, e2, axis) && axisIsValid(axis)) {
            opts.push_back(makeOpt(SketchRelationKind::Symmetric, "sym", QStringLiteral("\u2AFC"), "Symmetric", "Make entities symmetric about centerline"));
        }
        return opts;
    }

    return opts;
}

RelationApplyResult SketchRelationOps::applyRelation(
    Sketch& sk, SketchRelationKind kind, const std::vector<int>& rawIds)
{
    RelationApplyResult res;
    const auto ids = dedupValidIds(sk, rawIds);
    if (ids.empty()) { res.message = QStringLiteral("No entities selected."); return res; }

    auto recordOne = [&](int cid, const QString& okMsg) -> RelationApplyResult {
        if (cid > 0) {
            res.success = true;
            res.createdConstraintIds.push_back(cid);
            res.message = okMsg;
        } else {
            res.message = QStringLiteral("Relation could not be applied to selected entities.");
        }
        return res;
    };

    if (kind == SketchRelationKind::ToggleConstruction) {
        int count = 0;
        for (int id : ids) {
            if (auto* e = sk.entity(id)) {
                e->setConstruction(!e->isConstruction());
                ++count;
            }
        }
        res.success = (count > 0);
        res.message = QStringLiteral("Toggled construction on %1 entity(s).").arg(count);
        return res;
    }

    if (kind == SketchRelationKind::Fix) {
        for (int id : ids) {
            auto* e = sk.entity(id);
            if (!e) continue;
            if (e->type() == SketchEntityType::Point) {
                const int cid = sk.addFixedConstraint(id);
                if (cid > 0) res.createdConstraintIds.push_back(cid);
            } else if (e->type() == SketchEntityType::Line) {
                auto* ln = static_cast<SketchLine*>(e);
                if (ln->startPoint()) {
                    const int c1 = sk.addFixedConstraint(ln->startPoint()->id());
                    if (c1 > 0) res.createdConstraintIds.push_back(c1);
                }
                if (ln->endPoint()) {
                    const int c2 = sk.addFixedConstraint(ln->endPoint()->id());
                    if (c2 > 0) res.createdConstraintIds.push_back(c2);
                }
            } else if (auto* cp = centerPointOf(e)) {
                const int cid = sk.addFixedConstraint(cp->id());
                if (cid > 0) res.createdConstraintIds.push_back(cid);
            }
        }
        res.success = !res.createdConstraintIds.empty();
        res.message = res.success ? QStringLiteral("Added Fix constraint.") : QStringLiteral("Failed to Fix selection.");
        return res;
    }

    if (kind == SketchRelationKind::Horizontal || kind == SketchRelationKind::Vertical) {
        const auto ct = (kind == SketchRelationKind::Horizontal)
            ? Solver::ConstraintType::Horizontal : Solver::ConstraintType::Vertical;
        const QString name = (kind == SketchRelationKind::Horizontal)
            ? QStringLiteral("Horizontal") : QStringLiteral("Vertical");
        if (ids.size() == 1 && sk.entity(ids[0])->type() == SketchEntityType::Line) {
            const int cid = (ct == Solver::ConstraintType::Horizontal)
                ? sk.addHorizontalConstraint(ids[0]) : sk.addVerticalConstraint(ids[0]);
            return recordOne(cid, QStringLiteral("Added %1 relation.").arg(name));
        }
        if (ids.size() == 2 && sk.entity(ids[0])->type() == SketchEntityType::Point &&
            sk.entity(ids[1])->type() == SketchEntityType::Point) {
            const int cid = sk.addConstraintRecord({0, ct, ids[0], ids[1], 0.0});
            return recordOne(cid, QStringLiteral("Added %1 point alignment.").arg(name));
        }
        res.message = QStringLiteral("%1 requires 1 line or 2 points.").arg(name);
        return res;
    }

    if (ids.size() == 2) {
        auto* e1 = sk.entity(ids[0]);
        auto* e2 = sk.entity(ids[1]);
        switch (kind) {
            case SketchRelationKind::Coincident:
                if (e1->type() == SketchEntityType::Point && e2->type() == SketchEntityType::Point)
                    return recordOne(sk.addCoincidentConstraint(ids[0], ids[1]), QStringLiteral("Added Coincident relation."));
                if (e1->type() == SketchEntityType::Point && e2->type() == SketchEntityType::Line)
                    return recordOne(sk.addPointOnLineConstraint(ids[0], ids[1]), QStringLiteral("Added Point-on-Line relation."));
                if (e2->type() == SketchEntityType::Point && e1->type() == SketchEntityType::Line)
                    return recordOne(sk.addPointOnLineConstraint(ids[1], ids[0]), QStringLiteral("Added Point-on-Line relation."));
                break;
            case SketchRelationKind::Midpoint:
                if (e1->type() == SketchEntityType::Point && e2->type() == SketchEntityType::Line)
                    return recordOne(sk.addMidpointConstraint(ids[0], ids[1]), QStringLiteral("Added Midpoint relation."));
                if (e2->type() == SketchEntityType::Point && e1->type() == SketchEntityType::Line)
                    return recordOne(sk.addMidpointConstraint(ids[1], ids[0]), QStringLiteral("Added Midpoint relation."));
                break;
            case SketchRelationKind::PointOnCurve:
                if (e1->type() == SketchEntityType::Point && isRound(e2))
                    return recordOne(sk.addPointOnCircleConstraint(ids[0], ids[1]), QStringLiteral("Added Point-on-Circle relation."));
                if (e2->type() == SketchEntityType::Point && isRound(e1))
                    return recordOne(sk.addPointOnCircleConstraint(ids[1], ids[0]), QStringLiteral("Added Point-on-Circle relation."));
                break;
            case SketchRelationKind::Parallel:
                return recordOne(sk.addParallelConstraint(ids[0], ids[1]), QStringLiteral("Added Parallel relation."));
            case SketchRelationKind::Perpendicular:
                return recordOne(sk.addPerpendicularConstraint(ids[0], ids[1]), QStringLiteral("Added Perpendicular relation."));
            case SketchRelationKind::Equal:
                return recordOne(sk.addEqualConstraint(ids[0], ids[1]), QStringLiteral("Added Equal relation."));
            case SketchRelationKind::Tangent:
                return recordOne(sk.addTangentConstraint(ids[0], ids[1]), QStringLiteral("Added Tangent relation."));
            case SketchRelationKind::Collinear:
                return recordOne(sk.addCollinearConstraint(ids[0], ids[1]), QStringLiteral("Added Collinear relation."));
            case SketchRelationKind::Concentric:
                return recordOne(sk.addConcentricConstraint(ids[0], ids[1]), QStringLiteral("Added Concentric relation."));
            default:
                break;
        }
        res.message = QStringLiteral("Invalid 2-entity relation combination.");
        return res;
    }

    if (kind == SketchRelationKind::Symmetric && ids.size() == 3) {
        int id1 = -1, id2 = -1;
        const SketchLine* axis = nullptr;
        if (!pickSymmetricAxisTriple(sk, ids, id1, id2, axis) || !axisIsValid(axis) || id1 == id2) {
            res.message = QStringLiteral("Symmetric requires 2 matching entities and a non-degenerate axis line.");
            return res;
        }
        auto* e1 = sk.entity(id1);
        auto* e2 = sk.entity(id2);
        if (e1->type() == SketchEntityType::Point && e2->type() == SketchEntityType::Point) {
            return recordOne(sk.addSymmetricConstraint(id1, id2, axis->id()), QStringLiteral("Added Symmetric points relation."));
        }
        if (e1->type() == SketchEntityType::Line && e2->type() == SketchEntityType::Line) {
            auto* l1 = static_cast<SketchLine*>(e1);
            auto* l2 = static_cast<SketchLine*>(e2);
            if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) return res;
            // Anti-180-deg twist pairing: reflect L1.start across axis and pair with nearest L2 endpoint
            double rx = 0.0, ry = 0.0;
            reflectPointAcrossLine(l1->startPoint()->x(), l1->startPoint()->y(), axis, rx, ry);
            const double dStart = std::hypot(l2->startPoint()->x() - rx, l2->startPoint()->y() - ry);
            const double dEnd = std::hypot(l2->endPoint()->x() - rx, l2->endPoint()->y() - ry);
            const int pairA = (dStart <= dEnd) ? l2->startPoint()->id() : l2->endPoint()->id();
            const int pairB = (dStart <= dEnd) ? l2->endPoint()->id() : l2->startPoint()->id();
            const int c1 = sk.addSymmetricConstraint(l1->startPoint()->id(), pairA, axis->id());
            const int c2 = sk.addSymmetricConstraint(l1->endPoint()->id(), pairB, axis->id());
            if (c1 > 0) res.createdConstraintIds.push_back(c1);
            if (c2 > 0) res.createdConstraintIds.push_back(c2);
            res.success = (res.createdConstraintIds.size() == 2);
            res.message = res.success ? QStringLiteral("Added Symmetric lines relation.") : QStringLiteral("Failed Symmetric lines.");
            return res;
        }
        if (isRound(e1) && isRound(e2)) {
            auto* cp1 = centerPointOf(e1);
            auto* cp2 = centerPointOf(e2);
            if (!cp1 || !cp2 || cp1->id() == cp2->id()) return res;
            const int cSym = sk.addSymmetricConstraint(cp1->id(), cp2->id(), axis->id());
            const int cEq = sk.addEqualConstraint(id1, id2);
            if (cSym > 0) res.createdConstraintIds.push_back(cSym);
            if (cEq > 0) res.createdConstraintIds.push_back(cEq);
            res.success = (res.createdConstraintIds.size() == 2);
            res.message = res.success ? QStringLiteral("Added Symmetric circles/arcs relation.") : QStringLiteral("Failed Symmetric circles.");
            return res;
        }
    }

    res.message = QStringLiteral("Unsupported relation combination.");
    return res;
}

} // namespace TubeCAD::Model
