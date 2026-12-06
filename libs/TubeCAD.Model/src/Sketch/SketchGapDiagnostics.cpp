// libs/TubeCAD.Model/src/Sketch/SketchGapDiagnostics.cpp
// Pure Layer 2 Open Contour / Micro-Gap Diagnostics & Fixed-point-safe 1-Click Close Gaps.
#include <TubeCAD/Model/Sketch/SketchGapDiagnostics.h>

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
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

constexpr double kWeldTolMm = 1e-4;

struct EndpointRef {
    int pointId = -1;
    int curveId = -1;
    Eigen::Vector2d pos{0.0, 0.0};
};

bool linesMatchWithin(const SketchLine* a, const SketchLine* b, double tol)
{
    if (!a || !b || !a->startPoint() || !a->endPoint() || !b->startPoint() || !b->endPoint()) return false;
    const Eigen::Vector2d a0(a->startPoint()->x(), a->startPoint()->y());
    const Eigen::Vector2d a1(a->endPoint()->x(), a->endPoint()->y());
    const Eigen::Vector2d b0(b->startPoint()->x(), b->startPoint()->y());
    const Eigen::Vector2d b1(b->endPoint()->x(), b->endPoint()->y());
    const bool fwd = (a0 - b0).norm() <= tol && (a1 - b1).norm() <= tol;
    const bool rev = (a0 - b1).norm() <= tol && (a1 - b0).norm() <= tol;
    return fwd || rev;
}

bool circlesMatchWithin(const SketchCircle* a, const SketchCircle* b, double tol)
{
    if (!a || !b || !a->center() || !b->center()) return false;
    const double dc = std::hypot(a->center()->x() - b->center()->x(), a->center()->y() - b->center()->y());
    return dc <= tol && std::abs(a->radius() - b->radius()) <= tol;
}

bool arcsMatchWithin(const SketchArc* a, const SketchArc* b, double tol)
{
    if (!a || !b || !a->center() || !a->startPoint() || !a->endPoint() ||
        !b->center() || !b->startPoint() || !b->endPoint()) return false;
    const double dc = std::hypot(a->center()->x() - b->center()->x(), a->center()->y() - b->center()->y());
    const double ds = std::hypot(a->startPoint()->x() - b->startPoint()->x(), a->startPoint()->y() - b->startPoint()->y());
    const double de = std::hypot(a->endPoint()->x() - b->endPoint()->x(), a->endPoint()->y() - b->endPoint()->y());
    return dc <= tol && ds <= tol && de <= tol;
}

} // namespace

bool SketchGapDiagnostics::isPointFixed(const Sketch& sketch, int pointId)
{
    if (pointId < 0) return false;
    for (const auto& c : sketch.constraints()) {
        if (c.type == Solver::ConstraintType::Fixed &&
            (c.entity1Id == pointId || c.entity2Id == pointId)) {
            return true;
        }
    }
    return false;
}

GapDiagnosticReport SketchGapDiagnostics::diagnoseOpenContours(
    const Sketch& sketch, double maxGapMm, double microSegTolMm, double dupTolMm)
{
    GapDiagnosticReport rep;
    std::vector<const SketchLine*> lines;
    std::vector<const SketchArc*> arcs;
    std::vector<const SketchCircle*> circles;

    for (const ISketchEntity* e : sketch.entities()) {
        if (!e || e->isConstruction()) continue;
        if (e->type() == SketchEntityType::Line) {
            const auto* ln = static_cast<const SketchLine*>(e);
            if (ln->startPoint() && ln->endPoint()) lines.push_back(ln);
        } else if (e->type() == SketchEntityType::Arc) {
            const auto* arc = static_cast<const SketchArc*>(e);
            if (arc->center() && arc->startPoint() && arc->endPoint()) arcs.push_back(arc);
        } else if (e->type() == SketchEntityType::Circle) {
            const auto* cir = static_cast<const SketchCircle*>(e);
            if (cir->center()) circles.push_back(cir);
        }
    }

    rep.nonConstructionCurveCount = static_cast<int>(lines.size() + arcs.size() + circles.size());
    rep.closedProfileCount = static_cast<int>(ClosedProfileFinder::findProfiles(sketch).size());

    std::unordered_set<int> flagged;

    // 1. Flag micro-segments (< microSegTolMm)
    for (const auto* ln : lines) {
        const double len = std::hypot(ln->endPoint()->x() - ln->startPoint()->x(),
                                      ln->endPoint()->y() - ln->startPoint()->y());
        if (len < microSegTolMm) {
            rep.microSegmentIds.push_back(ln->id());
            flagged.insert(ln->id());
        }
    }
    for (const auto* arc : arcs) {
        const double chord = std::hypot(arc->endPoint()->x() - arc->startPoint()->x(),
                                        arc->endPoint()->y() - arc->startPoint()->y());
        const double r = std::hypot(arc->startPoint()->x() - arc->center()->x(),
                                    arc->startPoint()->y() - arc->center()->y());
        if (chord < microSegTolMm && r < microSegTolMm) {
            rep.microSegmentIds.push_back(arc->id());
            flagged.insert(arc->id());
        }
    }

    // 2. Flag duplicate / overlapping curves (keep lower entity ID)
    for (size_t i = 0; i < lines.size(); ++i) {
        if (flagged.count(lines[i]->id())) continue;
        for (size_t j = i + 1; j < lines.size(); ++j) {
            if (flagged.count(lines[j]->id())) continue;
            if (linesMatchWithin(lines[i], lines[j], dupTolMm)) {
                const int dupId = std::max(lines[i]->id(), lines[j]->id());
                rep.duplicateEntityIds.push_back(dupId);
                flagged.insert(dupId);
            }
        }
    }
    for (size_t i = 0; i < arcs.size(); ++i) {
        if (flagged.count(arcs[i]->id())) continue;
        for (size_t j = i + 1; j < arcs.size(); ++j) {
            if (flagged.count(arcs[j]->id())) continue;
            if (arcsMatchWithin(arcs[i], arcs[j], dupTolMm)) {
                const int dupId = std::max(arcs[i]->id(), arcs[j]->id());
                rep.duplicateEntityIds.push_back(dupId);
                flagged.insert(dupId);
            }
        }
    }
    for (size_t i = 0; i < circles.size(); ++i) {
        if (flagged.count(circles[i]->id())) continue;
        for (size_t j = i + 1; j < circles.size(); ++j) {
            if (flagged.count(circles[j]->id())) continue;
            if (circlesMatchWithin(circles[i], circles[j], dupTolMm)) {
                const int dupId = std::max(circles[i]->id(), circles[j]->id());
                rep.duplicateEntityIds.push_back(dupId);
                flagged.insert(dupId);
            }
        }
    }

    // 3. Collect remaining Line/Arc endpoints and cluster within kWeldTolMm to find degree-1 open endpoints
    std::vector<EndpointRef> endpoints;
    for (const auto* ln : lines) {
        if (flagged.count(ln->id())) continue;
        endpoints.push_back({ln->startPoint()->id(), ln->id(), {ln->startPoint()->x(), ln->startPoint()->y()}});
        endpoints.push_back({ln->endPoint()->id(), ln->id(), {ln->endPoint()->x(), ln->endPoint()->y()}});
    }
    for (const auto* arc : arcs) {
        if (flagged.count(arc->id())) continue;
        endpoints.push_back({arc->startPoint()->id(), arc->id(), {arc->startPoint()->x(), arc->startPoint()->y()}});
        endpoints.push_back({arc->endPoint()->id(), arc->id(), {arc->endPoint()->x(), arc->endPoint()->y()}});
    }

    struct Cluster {
        Eigen::Vector2d pos{0.0, 0.0};
        std::vector<EndpointRef> members;
    };
    std::vector<Cluster> clusters;
    for (const auto& ep : endpoints) {
        bool merged = false;
        for (auto& cl : clusters) {
            bool sameId = false;
            for (const auto& m : cl.members) {
                if (m.pointId == ep.pointId) { sameId = true; break; }
            }
            if (sameId || (cl.pos - ep.pos).norm() <= kWeldTolMm) {
                cl.members.push_back(ep);
                merged = true;
                break;
            }
        }
        if (!merged) clusters.push_back({ep.pos, {ep}});
    }

    for (const auto& cl : clusters) {
        if (cl.members.size() == 1) {
            const auto& m = cl.members.front();
            rep.openEndpoints.push_back({m.pointId, m.curveId, m.pos});
        }
    }

    // 4. Pair open endpoints within (kWeldTolMm, maxGapMm] greedily by shortest distance
    struct CandPair {
        size_t i = 0;
        size_t j = 0;
        double dist = 0.0;
    };
    std::vector<CandPair> cands;
    for (size_t i = 0; i < rep.openEndpoints.size(); ++i) {
        for (size_t j = i + 1; j < rep.openEndpoints.size(); ++j) {
            if (rep.openEndpoints[i].curveEntityId == rep.openEndpoints[j].curveEntityId) continue;
            const double d = (rep.openEndpoints[i].pos - rep.openEndpoints[j].pos).norm();
            if (d > kWeldTolMm && d <= maxGapMm) {
                cands.push_back({i, j, d});
            }
        }
    }
    std::sort(cands.begin(), cands.end(), [](const CandPair& a, const CandPair& b) { return a.dist < b.dist; });

    std::vector<bool> used(rep.openEndpoints.size(), false);
    for (const auto& cp : cands) {
        if (used[cp.i] || used[cp.j]) continue;
        used[cp.i] = used[cp.j] = true;
        const auto& a = rep.openEndpoints[cp.i];
        const auto& b = rep.openEndpoints[cp.j];
        rep.microGaps.push_back({a.pointId, b.pointId, a.curveEntityId, b.curveEntityId,
                                 a.pos, b.pos, 0.5 * (a.pos + b.pos), cp.dist});
    }

    return rep;
}

CloseGapsResult SketchGapDiagnostics::closeAllGaps(
    Sketch& sketch, double maxGapMm, double microSegTolMm, double dupTolMm)
{
    CloseGapsResult res;

    // Pass 1: clean duplicates and micro-segments first
    const GapDiagnosticReport initial = diagnoseOpenContours(sketch, maxGapMm, microSegTolMm, dupTolMm);
    for (int id : initial.duplicateEntityIds) {
        if (sketch.removeEntity(id)) ++res.removedDuplicates;
    }
    for (int id : initial.microSegmentIds) {
        if (sketch.removeEntity(id)) ++res.removedMicroSegments;
    }

    // Pass 2: re-diagnose remaining micro-gaps and close them with Fixed-point protection
    const GapDiagnosticReport rep = diagnoseOpenContours(sketch, maxGapMm, microSegTolMm, dupTolMm);
    for (const auto& gap : rep.microGaps) {
        const bool fixedA = isPointFixed(sketch, gap.pointAId);
        const bool fixedB = isPointFixed(sketch, gap.pointBId);
        if (fixedA && fixedB) {
            // Both endpoints are locked Fixed -> do not over-constrain SolveSpace
            continue;
        }
        if (fixedA && !fixedB) {
            sketch.setPointPosition(gap.pointBId, gap.posA.x(), gap.posA.y());
        } else if (fixedB && !fixedA) {
            sketch.setPointPosition(gap.pointAId, gap.posB.x(), gap.posB.y());
        } else {
            sketch.setPointPosition(gap.pointAId, gap.midpoint.x(), gap.midpoint.y());
            sketch.setPointPosition(gap.pointBId, gap.midpoint.x(), gap.midpoint.y());
        }
        sketch.addCoincidentConstraint(gap.pointAId, gap.pointBId);
        ++res.closedGapCount;
    }

    res.solverOk = sketch.solve();
    res.closedProfilesAfter = static_cast<int>(ClosedProfileFinder::findProfiles(sketch).size());
    res.success = (res.closedGapCount > 0 || res.removedMicroSegments > 0 || res.removedDuplicates > 0);
    return res;
}

} // namespace TubeCAD::Model
