// libs/TubeCAD.Model/src/Sketch/ClosedProfileFinder.cpp
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>
#include <queue>

namespace TubeCAD::Model {

namespace {

using namespace Detail;

struct ElemEdge {
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    int entityId = -1;
    int u = -1;
    int v = -1;
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double startAngle = 0.0;
    double endAngle = 0.0;
    bool alive = true;
};

struct HalfEdge {
    int edgeIdx = -1;
    int origin = -1;
    int dest = -1;
    int twin = -1;
    bool forward = true;
    double theta = 0.0;
    double kappa = 0.0;
};

void sortOutgoingHalfEdges(std::vector<int>& out, const std::vector<HalfEdge>& halfEdges)
{
    const size_t n = out.size();
    if (n <= 1) return;
    std::sort(out.begin(), out.end(), [&](int a, int b) {
        return halfEdges[a].theta < halfEdges[b].theta;
    });

    size_t startIdx = 0;
    double maxGap = -1.0;
    for (size_t i = 0; i < n; ++i) {
        const size_t next = (i + 1) % n;
        const double gap = (next > i)
            ? (halfEdges[out[next]].theta - halfEdges[out[i]].theta)
            : ((halfEdges[out.front()].theta + kTwoPi) - halfEdges[out.back()].theta);
        if (gap > maxGap) {
            maxGap = gap;
            startIdx = next;
        }
    }
    if (startIdx != 0) {
        std::rotate(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(startIdx), out.end());
    }

    auto circAngleDiff = [](double a, double b) -> double {
        double d = std::fmod(std::abs(b - a), kTwoPi);
        if (d > kPi) d = kTwoPi - d;
        return d;
    };

    size_t i = 0;
    while (i < n) {
        size_t j = i + 1;
        while (j < n && circAngleDiff(halfEdges[out[j]].theta, halfEdges[out[i]].theta) <= 1e-6) {
            ++j;
        }
        if (j - i > 1) {
            std::sort(out.begin() + static_cast<std::ptrdiff_t>(i),
                      out.begin() + static_cast<std::ptrdiff_t>(j),
                      [&](int a, int b) { return halfEdges[a].kappa < halfEdges[b].kappa; });
        }
        i = j;
    }
}

void pruneDanglingEdges(std::vector<ElemEdge>& elemEdges, size_t numVerts)
{
    std::vector<int> deg(numVerts, 0);
    std::vector<std::vector<int>> inc(numVerts);
    for (size_t ei = 0; ei < elemEdges.size(); ++ei) {
        deg[elemEdges[ei].u]++;
        deg[elemEdges[ei].v]++;
        inc[elemEdges[ei].u].push_back(static_cast<int>(ei));
        inc[elemEdges[ei].v].push_back(static_cast<int>(ei));
    }
    std::queue<int> q;
    for (size_t v = 0; v < numVerts; ++v) {
        if (deg[v] == 1) q.push(static_cast<int>(v));
    }
    while (!q.empty()) {
        const int v = q.front();
        q.pop();
        if (deg[v] != 1) continue;
        for (int ei : inc[v]) {
            if (!elemEdges[ei].alive) continue;
            elemEdges[ei].alive = false;
            const int w = (elemEdges[ei].u == v) ? elemEdges[ei].v : elemEdges[ei].u;
            deg[v]--;
            deg[w]--;
            if (deg[w] == 1) q.push(w);
            break;
        }
    }
}

void extractMinimalHalfEdgeFaces(const std::vector<ElemEdge>& elemEdges,
                                 const std::vector<Eigen::Vector2d>& verts,
                                 std::vector<LoopCandidate>& outLoops)
{
    std::vector<HalfEdge> halfEdges;
    std::vector<std::vector<int>> outgoing(verts.size());
    for (size_t ei = 0; ei < elemEdges.size(); ++ei) {
        const auto& e = elemEdges[ei];
        if (!e.alive) continue;
        const int fId = static_cast<int>(halfEdges.size());
        const int bId = fId + 1;
        HalfEdge hf{static_cast<int>(ei), e.u, e.v, bId, true, 0.0, 0.0};
        HalfEdge hb{static_cast<int>(ei), e.v, e.u, fId, false, 0.0, 0.0};
        if (e.kind == ProfileEdgeKind::Line) {
            const Eigen::Vector2d d = verts[e.v] - verts[e.u];
            hf.theta = wrapPi(std::atan2(d.y(), d.x()));
            hb.theta = wrapPi(std::atan2(-d.y(), -d.x()));
        } else {
            hf.theta = wrapPi(e.startAngle + 0.5 * kPi);
            hf.kappa = +1.0 / e.radius;
            hb.theta = wrapPi(e.endAngle - 0.5 * kPi);
            hb.kappa = -1.0 / e.radius;
        }
        halfEdges.push_back(hf);
        halfEdges.push_back(hb);
        outgoing[e.u].push_back(fId);
        outgoing[e.v].push_back(bId);
    }

    std::vector<int> slotInOutgoing(halfEdges.size(), -1);
    for (size_t v = 0; v < verts.size(); ++v) {
        sortOutgoingHalfEdges(outgoing[v], halfEdges);
        for (size_t s = 0; s < outgoing[v].size(); ++s) {
            slotInOutgoing[outgoing[v][s]] = static_cast<int>(s);
        }
    }

    std::vector<bool> visited(halfEdges.size(), false);
    const size_t maxSteps = halfEdges.size() + 4;
    for (size_t startId = 0; startId < halfEdges.size(); ++startId) {
        if (visited[startId]) continue;
        std::vector<int> cycle;
        int cur = static_cast<int>(startId);
        bool closed = false;
        for (size_t step = 0; step < maxSteps; ++step) {
            if (visited[cur]) break;
            visited[cur] = true;
            cycle.push_back(cur);
            const auto& outList = outgoing[halfEdges[cur].dest];
            if (outList.empty()) break;
            const int tSlot = slotInOutgoing[halfEdges[cur].twin];
            const int deg = static_cast<int>(outList.size());
            cur = outList[(tSlot + deg - 1) % deg];
            if (cur == static_cast<int>(startId)) {
                closed = true;
                break;
            }
        }
        if (!closed || cycle.size() < 2) continue;

        std::vector<ProfileEdge2D> loopEdges;
        loopEdges.reserve(cycle.size());
        for (int heId : cycle) {
            const auto& he = halfEdges[heId];
            const auto& ee = elemEdges[he.edgeIdx];
            ProfileEdge2D pe;
            pe.kind = ee.kind;
            pe.sourceEntityId = ee.entityId;
            pe.start = verts[he.origin];
            pe.end = verts[he.dest];
            pe.center = ee.center;
            pe.radius = ee.radius;
            pe.ccw = he.forward;
            pe.startAngle = he.forward ? ee.startAngle : ee.endAngle;
            pe.endAngle = he.forward ? ee.endAngle : ee.startAngle;
            loopEdges.push_back(pe);
        }
        const double area = computeLoopSignedArea(loopEdges);
        if (area > 1e-6) outLoops.push_back(makeLoopCandidate(std::move(loopEdges), area));
    }
}

std::vector<SketchProfile> buildNestedProfiles(std::vector<LoopCandidate>& boundedLoops)
{
    std::sort(boundedLoops.begin(), boundedLoops.end(),
              [](const LoopCandidate& a, const LoopCandidate& b) { return a.signedArea > b.signedArea; });

    const size_t nLoops = boundedLoops.size();
    std::vector<int> parent(nLoops, -1);
    for (size_t i = 0; i < nLoops; ++i) {
        for (int j = static_cast<int>(i) - 1; j >= 0; --j) {
            if (boundedLoops[j].signedArea <= boundedLoops[i].signedArea + 1e-6) continue;
            if (loopContainsPoint(boundedLoops[j], boundedLoops[i].samplePt)) {
                parent[i] = j;
                break;
            }
        }
    }

    std::vector<int> depth(nLoops, 0);
    for (size_t i = 0; i < nLoops; ++i) {
        int d = 0;
        for (int p = parent[i]; p >= 0; p = parent[p]) ++d;
        depth[i] = d;
    }

    std::vector<SketchProfile> profiles;
    for (size_t i = 0; i < nLoops; ++i) {
        if (depth[i] % 2 != 0) continue;
        SketchProfile prof;
        prof.outerEdges = boundedLoops[i].edges;
        prof.outerAreaMm2 = boundedLoops[i].signedArea;
        prof.netAreaMm2 = prof.outerAreaMm2;
        prof.outerPolygon2D = boundedLoops[i].polygon;

        Eigen::Vector2d centroidAccum = prof.outerAreaMm2 * computePolygonCentroid(prof.outerPolygon2D);
        for (size_t c = 0; c < nLoops; ++c) {
            if (parent[c] != static_cast<int>(i)) continue;
            prof.innerHoleLoops.push_back(reverseLoopToCW(boundedLoops[c].edges));
            auto cwPoly = boundedLoops[c].polygon;
            std::reverse(cwPoly.begin(), cwPoly.end());
            prof.innerPolygons2D.push_back(std::move(cwPoly));
            prof.netAreaMm2 -= boundedLoops[c].signedArea;
            centroidAccum -= boundedLoops[c].signedArea * computePolygonCentroid(boundedLoops[c].polygon);
        }
        prof.centroid2D = (prof.netAreaMm2 > 1e-9)
            ? (centroidAccum / prof.netAreaMm2)
            : computePolygonCentroid(prof.outerPolygon2D);
        if (prof.netAreaMm2 > 1e-6) profiles.push_back(std::move(prof));
    }

    std::sort(profiles.begin(), profiles.end(), [](const SketchProfile& a, const SketchProfile& b) {
        if (std::abs(a.netAreaMm2 - b.netAreaMm2) > 1e-6) return a.netAreaMm2 > b.netAreaMm2;
        if (std::abs(a.centroid2D.x() - b.centroid2D.x()) > 1e-6) return a.centroid2D.x() < b.centroid2D.x();
        return a.centroid2D.y() < b.centroid2D.y();
    });
    for (size_t i = 0; i < profiles.size(); ++i) profiles[i].profileId = static_cast<int>(i);
    return profiles;
}

} // namespace

std::vector<SketchProfile> ClosedProfileFinder::findProfiles(const Sketch& sketch, double mergeTolMm)
{
    const double tol = std::max(1e-7, mergeTolMm);
    const std::vector<RawCurve> curves = extractRawCurves(sketch, tol);
    if (curves.empty()) return {};

    std::vector<std::vector<double>> splits(curves.size());
    for (size_t i = 0; i < curves.size(); ++i) {
        if (curves[i].kind == ProfileEdgeKind::Line) splits[i] = {0.0, 1.0};
        else if (curves[i].kind == ProfileEdgeKind::Arc) splits[i] = {0.0, curves[i].sweep};
    }
    for (size_t i = 0; i < curves.size(); ++i) {
        for (size_t j = i + 1; j < curves.size(); ++j) {
            intersectCurvePair(curves[i], curves[j], tol, splits[i], splits[j]);
        }
    }

    std::vector<Eigen::Vector2d> verts;
    auto getOrAddVertex = [&](const Eigen::Vector2d& p) -> int {
        for (size_t i = 0; i < verts.size(); ++i) {
            if ((verts[i] - p).norm() <= tol) return static_cast<int>(i);
        }
        verts.push_back(p);
        return static_cast<int>(verts.size() - 1);
    };

    std::vector<LoopCandidate> boundedLoops;
    std::vector<ElemEdge> elemEdges;
    auto addUniqueEdge = [&](const ElemEdge& cand) {
        if (cand.u == cand.v) return;
        const int lo = std::min(cand.u, cand.v);
        const int hi = std::max(cand.u, cand.v);
        Eigen::Vector2d candMid = 0.5 * (verts[cand.u] + verts[cand.v]);
        if (cand.kind == ProfileEdgeKind::Arc) {
            const double ma = cand.startAngle + 0.5 * ccwDelta(cand.startAngle, cand.endAngle);
            candMid = cand.center + cand.radius * Eigen::Vector2d(std::cos(ma), std::sin(ma));
        }
        for (const auto& ex : elemEdges) {
            if (ex.kind != cand.kind) continue;
            if (std::min(ex.u, ex.v) != lo || std::max(ex.u, ex.v) != hi) continue;
            if (cand.kind == ProfileEdgeKind::Line) return;
            const double ma = ex.startAngle + 0.5 * ccwDelta(ex.startAngle, ex.endAngle);
            const Eigen::Vector2d exMid = ex.center + ex.radius * Eigen::Vector2d(std::cos(ma), std::sin(ma));
            if ((exMid - candMid).norm() <= 2.5 * tol) return;
        }
        elemEdges.push_back(cand);
    };

    for (size_t i = 0; i < curves.size(); ++i) {
        const RawCurve& c = curves[i];
        auto& sp = splits[i];
        if (c.kind == ProfileEdgeKind::FullCircle) {
            if (sp.empty()) {
                bool dupCircle = false;
                for (const auto& prev : boundedLoops) {
                    if (prev.edges.size() == 1 && prev.edges[0].kind == ProfileEdgeKind::FullCircle &&
                        (c.center - prev.edges[0].center).norm() <= tol &&
                        std::abs(c.radius - prev.edges[0].radius) <= tol) {
                        dupCircle = true;
                        break;
                    }
                }
                if (dupCircle) continue;
                ProfileEdge2D fc;
                fc.kind = ProfileEdgeKind::FullCircle;
                fc.sourceEntityId = c.entityId;
                fc.center = c.center;
                fc.radius = c.radius;
                fc.start = c.center + Eigen::Vector2d(c.radius, 0.0);
                fc.end = fc.start;
                fc.startAngle = 0.0;
                fc.endAngle = kTwoPi;
                fc.ccw = true;
                boundedLoops.push_back(makeLoopCandidate({fc}, kPi * c.radius * c.radius));
                continue;
            }
            const double angTol = tol / std::max(c.radius, 1e-6);
            for (double& a : sp) a = wrap2Pi(a);
            std::sort(sp.begin(), sp.end());
            sp.erase(std::unique(sp.begin(), sp.end(), [&](double a, double b) { return std::abs(a - b) <= angTol; }), sp.end());
            if (sp.size() >= 2 && (kTwoPi - sp.back() + sp.front()) <= angTol) sp.pop_back();
            if (sp.size() == 1) {
                sp.push_back(wrap2Pi(sp[0] + kPi));
                std::sort(sp.begin(), sp.end());
            }
            for (size_t k = 0; k < sp.size(); ++k) {
                const double a0 = sp[k];
                const double a1 = sp[(k + 1) % sp.size()];
                if (c.radius * ccwDelta(a0, a1) <= tol) continue;
                ElemEdge e{ProfileEdgeKind::Arc, c.entityId,
                           getOrAddVertex(c.evalAngle(a0)), getOrAddVertex(c.evalAngle(a1)),
                           c.center, c.radius, a0, a1, true};
                addUniqueEdge(e);
            }
        } else if (c.kind == ProfileEdgeKind::Arc) {
            const double angTol = tol / std::max(c.radius, 1e-6);
            std::sort(sp.begin(), sp.end());
            sp.erase(std::unique(sp.begin(), sp.end(), [&](double a, double b) { return std::abs(a - b) <= angTol; }), sp.end());
            for (size_t k = 0; k + 1 < sp.size(); ++k) {
                if (c.radius * (sp[k + 1] - sp[k]) <= tol) continue;
                const double a0 = wrap2Pi(c.startAngle + sp[k]);
                const double a1 = wrap2Pi(c.startAngle + sp[k + 1]);
                ElemEdge e{ProfileEdgeKind::Arc, c.entityId,
                           getOrAddVertex(c.evalAngle(a0)), getOrAddVertex(c.evalAngle(a1)),
                           c.center, c.radius, a0, a1, true};
                addUniqueEdge(e);
            }
        } else {
            const double len = (c.p1 - c.p0).norm();
            const double tTol = tol / len;
            std::sort(sp.begin(), sp.end());
            sp.erase(std::unique(sp.begin(), sp.end(), [&](double a, double b) { return std::abs(a - b) <= tTol; }), sp.end());
            for (size_t k = 0; k + 1 < sp.size(); ++k) {
                if (len * (sp[k + 1] - sp[k]) <= tol) continue;
                ElemEdge e{ProfileEdgeKind::Line, c.entityId,
                           getOrAddVertex(c.evalParam(sp[k])), getOrAddVertex(c.evalParam(sp[k + 1])),
                           Eigen::Vector2d::Zero(), 0.0, 0.0, 0.0, true};
                addUniqueEdge(e);
            }
        }
    }

    if (!elemEdges.empty()) {
        pruneDanglingEdges(elemEdges, verts.size());
        extractMinimalHalfEdgeFaces(elemEdges, verts, boundedLoops);
    }
    if (boundedLoops.empty()) return {};
    return buildNestedProfiles(boundedLoops);
}

bool ClosedProfileFinder::hasSelfIntersections(const Sketch& sketch, double tolMm)
{
    const double tol = std::max(1e-7, tolMm);
    const std::vector<RawCurve> curves = extractRawCurves(sketch, tol);
    std::vector<double> dummyA, dummyB;
    for (size_t i = 0; i < curves.size(); ++i) {
        for (size_t j = i + 1; j < curves.size(); ++j) {
            bool strictCross = false;
            dummyA.clear();
            dummyB.clear();
            intersectCurvePair(curves[i], curves[j], tol, dummyA, dummyB, &strictCross);
            if (strictCross) return true;
        }
    }
    return false;
}

std::vector<SketchPoint*> ClosedProfileFinder::findOpenEndpoints(const Sketch& sketch, double mergeTolMm)
{
    const double tol = std::max(1e-7, mergeTolMm);
    struct Cluster {
        Eigen::Vector2d pos;
        int degree = 0;
        SketchPoint* point = nullptr;
    };
    std::vector<Cluster> clusters;
    auto recordPoint = [&](SketchPoint* pt) {
        if (!pt) return;
        const Eigen::Vector2d p(pt->x(), pt->y());
        for (auto& c : clusters) {
            if (c.point == pt || (c.pos - p).norm() <= tol) {
                c.degree++;
                return;
            }
        }
        clusters.push_back({p, 1, pt});
    };

    for (ISketchEntity* ent : sketch.entities()) {
        if (!ent || ent->isConstruction()) continue;
        if (ent->type() == SketchEntityType::Line) {
            auto* l = static_cast<SketchLine*>(ent);
            recordPoint(l->startPoint());
            recordPoint(l->endPoint());
        } else if (ent->type() == SketchEntityType::Arc) {
            auto* a = static_cast<SketchArc*>(ent);
            recordPoint(a->startPoint());
            recordPoint(a->endPoint());
        }
    }

    std::vector<SketchPoint*> result;
    for (const auto& c : clusters) {
        if (c.degree == 1 && c.point) result.push_back(c.point);
    }
    return result;
}

} // namespace TubeCAD::Model
