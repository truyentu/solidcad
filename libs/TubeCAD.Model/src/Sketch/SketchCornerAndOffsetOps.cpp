// libs/TubeCAD.Model/src/Sketch/SketchCornerAndOffsetOps.cpp
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace Detail {
void pruneOrphanSketchPoint(Sketch& sketch, SketchPoint* pt);
} // namespace Detail

namespace {

using Detail::ccwDelta;
using Detail::computeLoopSignedArea;
using Detail::cross2;
using Detail::edgeSignedSweep;
using Detail::intersectCurvePair;
using Detail::kPi;
using Detail::kTwoPi;
using Detail::pruneOrphanSketchPoint;
using Detail::RawCurve;
using Detail::wrap2Pi;

constexpr double kGeomTol = 1e-4;

Eigen::Vector2d toVec2(const SketchPoint* pt) { return Eigen::Vector2d(pt->x(), pt->y()); }

struct SharedCornerInfo {
    SketchLine* line1 = nullptr;
    SketchLine* line2 = nullptr;
    SketchPoint* cornerPt1 = nullptr;
    SketchPoint* cornerPt2 = nullptr;
    SketchPoint* other1 = nullptr;
    SketchPoint* other2 = nullptr;
    bool cornerIsStart1 = false;
    bool cornerIsStart2 = false;
    bool constr1 = false;
    bool constr2 = false;
    Eigen::Vector2d vertex{0.0, 0.0};
    Eigen::Vector2d t1{1.0, 0.0};
    Eigen::Vector2d t2{0.0, 1.0};
    Eigen::Vector2d bHat{0.0, 0.0};
    double len1 = 0.0;
    double len2 = 0.0;
    double theta = 0.0;
};

bool findSharedCorner(Sketch& sketch, int line1Id, int line2Id,
                      SharedCornerInfo& out, QString& errCode)
{
    if (line1Id == line2Id) { errCode = "ERR_SAME_ENTITY"; return false; }
    ISketchEntity* e1 = sketch.entity(line1Id);
    ISketchEntity* e2 = sketch.entity(line2Id);
    if (!e1 || !e2 || e1->type() != SketchEntityType::Line || e2->type() != SketchEntityType::Line) {
        errCode = "ERR_ENTITY_NOT_FOUND";
        return false;
    }
    auto* l1 = static_cast<SketchLine*>(e1);
    auto* l2 = static_cast<SketchLine*>(e2);
    if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) {
        errCode = "ERR_INVALID_ENTITY";
        return false;
    }

    struct PairCand { SketchPoint *c1, *o1; bool s1; SketchPoint *c2, *o2; bool s2; };
    const PairCand cands[4] = {
        {l1->startPoint(), l1->endPoint(), true,  l2->startPoint(), l2->endPoint(), true },
        {l1->startPoint(), l1->endPoint(), true,  l2->endPoint(), l2->startPoint(), false},
        {l1->endPoint(), l1->startPoint(), false, l2->startPoint(), l2->endPoint(), true },
        {l1->endPoint(), l1->startPoint(), false, l2->endPoint(), l2->startPoint(), false}
    };

    int bestIdx = -1;
    double bestDist = kGeomTol + 1.0;
    for (int i = 0; i < 4; ++i) {
        const double d = (toVec2(cands[i].c1) - toVec2(cands[i].c2)).norm();
        if (d <= kGeomTol && d < bestDist) { bestDist = d; bestIdx = i; }
    }
    if (bestIdx < 0) { errCode = "ERR_NO_SHARED_CORNER"; return false; }

    const auto& chosen = cands[bestIdx];
    const Eigen::Vector2d V = 0.5 * (toVec2(chosen.c1) + toVec2(chosen.c2));
    const Eigen::Vector2d v1 = toVec2(chosen.o1) - V;
    const Eigen::Vector2d v2 = toVec2(chosen.o2) - V;
    const double len1 = v1.norm();
    const double len2 = v2.norm();
    if (!std::isfinite(len1) || !std::isfinite(len2) || len1 <= kGeomTol || len2 <= kGeomTol) {
        errCode = "ERR_DEGENERATE_LINE";
        return false;
    }

    const Eigen::Vector2d t1 = v1 / len1;
    const Eigen::Vector2d t2 = v2 / len2;
    const double sinT = std::abs(cross2(t1, t2));
    const double cosT = std::clamp(t1.dot(t2), -1.0, 1.0);
    const Eigen::Vector2d bSum = t1 + t2;
    if (sinT <= 1e-5 || bSum.norm() <= 1e-9) { errCode = "ERR_COLLINEAR_LINES"; return false; }

    out = {l1, l2, chosen.c1, chosen.c2, chosen.o1, chosen.o2,
           chosen.s1, chosen.s2, l1->isConstruction(), l2->isConstruction(),
           V, t1, t2, bSum.normalized(), len1, len2, std::atan2(sinT, cosT)};
    return true;
}

SketchOpResult replaceCornerWithArc(Sketch& sketch, const SharedCornerInfo& info,
                                    const Eigen::Vector2d& T1, const Eigen::Vector2d& T2,
                                    const Eigen::Vector2d& center, bool arcFromT1ToT2)
{
    SketchOpResult res;
    const bool arcConstr = info.constr1 && info.constr2;
    SketchPoint* t1Pt = sketch.addPoint(T1.x(), T1.y());
    SketchPoint* t2Pt = sketch.addPoint(T2.x(), T2.y());
    SketchPoint* cPt = sketch.addPoint(center.x(), center.y());
    t1Pt->setConstruction(info.constr1);
    t2Pt->setConstruction(info.constr2);
    cPt->setConstruction(arcConstr);

    SketchLine* newL1 = info.cornerIsStart1 ? sketch.addLine(t1Pt, info.other1) : sketch.addLine(info.other1, t1Pt);
    SketchLine* newL2 = info.cornerIsStart2 ? sketch.addLine(t2Pt, info.other2) : sketch.addLine(info.other2, t2Pt);
    SketchArc* arc = arcFromT1ToT2 ? sketch.addArc(cPt, t1Pt, t2Pt) : sketch.addArc(cPt, t2Pt, t1Pt);
    newL1->setConstruction(info.constr1);
    newL2->setConstruction(info.constr2);
    arc->setConstruction(arcConstr);

    const int oldId1 = info.line1->id();
    const int oldId2 = info.line2->id();
    sketch.removeEntity(oldId1);
    sketch.removeEntity(oldId2);
    pruneOrphanSketchPoint(sketch, info.cornerPt1);
    if (info.cornerPt2 != info.cornerPt1) pruneOrphanSketchPoint(sketch, info.cornerPt2);

    res.success = true;
    res.createdEntityIds = {newL1->id(), newL2->id(), arc->id()};
    res.removedEntityIds = {oldId1, oldId2};
    return res;
}

struct OffsetElem {
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    Eigen::Vector2d p0{0.0, 0.0};
    Eigen::Vector2d p1{0.0, 0.0};
    Eigen::Vector2d dir{1.0, 0.0};
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double origSweep = 0.0;
    bool ccw = true;
};

bool intersectLineCircleNearest(const Eigen::Vector2d& lineP, const Eigen::Vector2d& lineDir,
                                const Eigen::Vector2d& center, double radius,
                                const Eigen::Vector2d& refPt, Eigen::Vector2d& outPt)
{
    const double proj = (center - lineP).dot(lineDir);
    const Eigen::Vector2d closest = lineP + proj * lineDir;
    const double h = (center - closest).norm();
    if (h > radius + kGeomTol) return false;
    const double ch = (h >= radius) ? 0.0 : std::sqrt(std::max(0.0, radius * radius - h * h));
    const Eigen::Vector2d c1 = closest - ch * lineDir;
    const Eigen::Vector2d c2 = closest + ch * lineDir;
    outPt = ((c1 - refPt).squaredNorm() <= (c2 - refPt).squaredNorm()) ? c1 : c2;
    return true;
}

bool intersectCircleCircleNearest(const Eigen::Vector2d& c1, double r1,
                                  const Eigen::Vector2d& c2, double r2,
                                  const Eigen::Vector2d& refPt, Eigen::Vector2d& outPt)
{
    const Eigen::Vector2d diff = c2 - c1;
    const double dist = diff.norm();
    if (dist <= 1e-9 || dist > r1 + r2 + kGeomTol || dist < std::abs(r1 - r2) - kGeomTol) return false;
    const double x = (r1 * r1 - r2 * r2 + dist * dist) / (2.0 * dist);
    const double h = std::sqrt(std::max(0.0, r1 * r1 - x * x));
    const Eigen::Vector2d u = diff / dist;
    const Eigen::Vector2d v(-u.y(), u.x());
    const Eigen::Vector2d pA = c1 + x * u + h * v;
    const Eigen::Vector2d pB = c1 + x * u - h * v;
    outPt = ((pA - refPt).squaredNorm() <= (pB - refPt).squaredNorm()) ? pA : pB;
    return true;
}

bool hasLoopSelfIntersection(const std::vector<ProfileEdge2D>& edges)
{
    const size_t m = edges.size();
    if (m < 4) return false;
    std::vector<RawCurve> curves;
    curves.reserve(m);
    for (const auto& e : edges) {
        RawCurve rc;
        rc.kind = e.kind;
        if (e.kind == ProfileEdgeKind::Line) {
            rc.p0 = e.start;
            rc.p1 = e.end;
        } else {
            rc.center = e.center;
            rc.radius = e.radius;
            const double a0 = e.ccw ? wrap2Pi(e.startAngle) : wrap2Pi(e.endAngle);
            const double a1 = e.ccw ? wrap2Pi(e.endAngle) : wrap2Pi(e.startAngle);
            rc.startAngle = a0;
            rc.sweep = ccwDelta(a0, a1);
        }
        curves.push_back(rc);
    }

    std::vector<double> sa, sb;
    for (size_t i = 0; i < m; ++i) {
        for (size_t j = i + 2; j < m; ++j) {
            if (i == 0 && j == m - 1) continue;
            bool strictCross = false;
            sa.clear();
            sb.clear();
            intersectCurvePair(curves[i], curves[j], kGeomTol, sa, sb, &strictCross);
            if (strictCross || !sa.empty()) return true;
        }
    }
    return false;
}

} // namespace

SketchOpResult SketchFabOps::offsetClosedProfile2D(Sketch& sketch, int profileIndex, double offsetMm)
{
    SketchOpResult res;
    if (!std::isfinite(offsetMm) || std::abs(offsetMm) <= kGeomTol) {
        res.errorCode = "ERR_INVALID_OFFSET";
        return res;
    }

    const auto profiles = ClosedProfileFinder::findProfiles(sketch);
    if (profileIndex < 0 || static_cast<size_t>(profileIndex) >= profiles.size()) {
        res.errorCode = "ERR_PROFILE_NOT_FOUND";
        return res;
    }

    const SketchProfile& profile = profiles[static_cast<size_t>(profileIndex)];
    const auto& outer = profile.outerEdges;
    if (outer.empty()) {
        res.errorCode = "ERR_PROFILE_NOT_FOUND";
        return res;
    }

    if (outer.size() == 1 && outer[0].kind == ProfileEdgeKind::FullCircle) {
        const double newR = outer[0].radius + offsetMm;
        if (newR <= 1e-3) { res.errorCode = "ERR_OFFSET_COLLAPSED"; return res; }
        SketchCircle* c = sketch.addCircle(outer[0].center.x(), outer[0].center.y(), newR);
        res.success = true;
        res.createdEntityIds.push_back(c->id());
        return res;
    }

    const size_t n = outer.size();
    std::vector<OffsetElem> rawOff(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& e = outer[i];
        OffsetElem oe;
        oe.kind = e.kind;
        if (e.kind == ProfileEdgeKind::Line) {
            const Eigen::Vector2d d = e.end - e.start;
            const double len = d.norm();
            if (len <= kGeomTol) { res.errorCode = "ERR_DEGENERATE_PROFILE"; return res; }
            oe.dir = d / len;
            const Eigen::Vector2d nOut(oe.dir.y(), -oe.dir.x());
            oe.p0 = e.start + offsetMm * nOut;
            oe.p1 = e.end + offsetMm * nOut;
        } else {
            const double newR = e.ccw ? (e.radius + offsetMm) : (e.radius - offsetMm);
            if (newR <= 1e-3) { res.errorCode = "ERR_OFFSET_COLLAPSED"; return res; }
            oe.center = e.center;
            oe.radius = newR;
            oe.ccw = e.ccw;
            oe.origSweep = std::abs(edgeSignedSweep(e));
            oe.p0 = e.center + newR * Eigen::Vector2d(std::cos(e.startAngle), std::sin(e.startAngle));
            oe.p1 = e.center + newR * Eigen::Vector2d(std::cos(e.endAngle), std::sin(e.endAngle));
        }
        rawOff[i] = oe;
    }

    struct CornerJoin {
        bool hasBridge = false;
        Eigen::Vector2d point{0.0, 0.0};
        Eigen::Vector2d bridgeCenter{0.0, 0.0};
        Eigen::Vector2d bridgeStart{0.0, 0.0};
        Eigen::Vector2d bridgeEnd{0.0, 0.0};
    };
    std::vector<CornerJoin> joins(n);

    for (size_t i = 0; i < n; ++i) {
        const OffsetElem& prev = rawOff[(i + n - 1) % n];
        const OffsetElem& cur = rawOff[i];
        const Eigen::Vector2d refPt = 0.5 * (prev.p1 + cur.p0);

        if ((prev.p1 - cur.p0).norm() <= kGeomTol) {
            joins[i].point = refPt;
            continue;
        }
        bool hit = false;
        if (prev.kind == ProfileEdgeKind::Line && cur.kind == ProfileEdgeKind::Line) {
            const double denom = cross2(prev.dir, cur.dir);
            joins[i].point = (std::abs(denom) > 1e-9)
                ? (prev.p0 + (cross2(cur.p0 - prev.p0, cur.dir) / denom) * prev.dir)
                : refPt;
            hit = true;
        } else if (prev.kind == ProfileEdgeKind::Line && cur.kind == ProfileEdgeKind::Arc) {
            hit = intersectLineCircleNearest(prev.p0, prev.dir, cur.center, cur.radius, refPt, joins[i].point);
        } else if (prev.kind == ProfileEdgeKind::Arc && cur.kind == ProfileEdgeKind::Line) {
            hit = intersectLineCircleNearest(cur.p0, cur.dir, prev.center, prev.radius, refPt, joins[i].point);
        } else {
            hit = intersectCircleCircleNearest(prev.center, prev.radius, cur.center, cur.radius, refPt, joins[i].point);
        }

        if (!hit) {
            if (offsetMm <= 0.0) { res.errorCode = "ERR_OFFSET_COLLAPSED"; return res; }
            joins[i].hasBridge = true;
            joins[i].bridgeCenter = outer[i].start;
            joins[i].bridgeStart = prev.p1;
            joins[i].bridgeEnd = cur.p0;
        }
    }

    std::vector<ProfileEdge2D> outEdges;
    outEdges.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        const auto& jStart = joins[i];
        const auto& jEnd = joins[(i + 1) % n];

        if (jStart.hasBridge) {
            ProfileEdge2D br;
            br.kind = ProfileEdgeKind::Arc;
            br.center = jStart.bridgeCenter;
            br.radius = std::abs(offsetMm);
            br.start = jStart.bridgeStart;
            br.end = jStart.bridgeEnd;
            br.startAngle = wrap2Pi(std::atan2(br.start.y() - br.center.y(), br.start.x() - br.center.x()));
            br.endAngle = wrap2Pi(std::atan2(br.end.y() - br.center.y(), br.end.x() - br.center.x()));
            br.ccw = true;
            outEdges.push_back(br);
        }

        const Eigen::Vector2d sPt = jStart.hasBridge ? jStart.bridgeEnd : jStart.point;
        const Eigen::Vector2d ePt = jEnd.hasBridge ? jEnd.bridgeStart : jEnd.point;
        const OffsetElem& oe = rawOff[i];

        if (oe.kind == ProfileEdgeKind::Line) {
            if ((ePt - sPt).dot(oe.dir) <= kGeomTol) { res.errorCode = "ERR_OFFSET_COLLAPSED"; return res; }
            ProfileEdge2D pe;
            pe.kind = ProfileEdgeKind::Line;
            pe.start = sPt;
            pe.end = ePt;
            outEdges.push_back(pe);
        } else {
            if ((ePt - sPt).norm() <= kGeomTol) { res.errorCode = "ERR_OFFSET_COLLAPSED"; return res; }
            ProfileEdge2D pe;
            pe.kind = ProfileEdgeKind::Arc;
            pe.center = oe.center;
            pe.radius = oe.radius;
            pe.start = sPt;
            pe.end = ePt;
            pe.startAngle = wrap2Pi(std::atan2(sPt.y() - oe.center.y(), sPt.x() - oe.center.x()));
            pe.endAngle = wrap2Pi(std::atan2(ePt.y() - oe.center.y(), ePt.x() - oe.center.x()));
            pe.ccw = oe.ccw;
            const double newSweep = std::abs(edgeSignedSweep(pe));
            if (newSweep <= 1e-5 || newSweep >= kTwoPi - 1e-5 || std::abs(newSweep - oe.origSweep) >= kPi) {
                res.errorCode = "ERR_OFFSET_COLLAPSED";
                return res;
            }
            outEdges.push_back(pe);
        }
    }

    const double newArea = computeLoopSignedArea(outEdges);
    if (!std::isfinite(newArea) || newArea <= kGeomTol ||
        (offsetMm > 0.0 && newArea <= profile.outerAreaMm2 + kGeomTol) ||
        (offsetMm < 0.0 && newArea >= profile.outerAreaMm2 - kGeomTol) ||
        hasLoopSelfIntersection(outEdges)) {
        res.errorCode = "ERR_OFFSET_COLLAPSED";
        return res;
    }

    const size_t m = outEdges.size();
    std::vector<SketchPoint*> verts(m, nullptr);
    for (size_t i = 0; i < m; ++i) verts[i] = sketch.addPoint(outEdges[i].start.x(), outEdges[i].start.y());

    res.createdEntityIds.reserve(m);
    for (size_t i = 0; i < m; ++i) {
        const auto& e = outEdges[i];
        SketchPoint* v0 = verts[i];
        SketchPoint* v1 = verts[(i + 1) % m];
        if (e.kind == ProfileEdgeKind::Line) {
            res.createdEntityIds.push_back(sketch.addLine(v0, v1)->id());
        } else {
            SketchPoint* cp = sketch.addPoint(e.center.x(), e.center.y());
            SketchArc* a = e.ccw ? sketch.addArc(cp, v0, v1) : sketch.addArc(cp, v1, v0);
            res.createdEntityIds.push_back(a->id());
        }
    }
    res.success = true;
    return res;
}

SketchOpResult SketchFabOps::filletCorner2D(Sketch& sketch, int line1Id, int line2Id, double radiusMm)
{
    SketchOpResult res;
    if (!std::isfinite(radiusMm) || radiusMm <= kGeomTol) { res.errorCode = "ERR_INVALID_RADIUS"; return res; }

    SharedCornerInfo info;
    if (!findSharedCorner(sketch, line1Id, line2Id, info, res.errorCode)) return res;

    const double halfTheta = 0.5 * info.theta;
    const double setback = radiusMm / std::tan(halfTheta);
    if (!std::isfinite(setback) || setback <= kGeomTol ||
        setback >= info.len1 - kGeomTol || setback >= info.len2 - kGeomTol) {
        res.errorCode = "ERR_FILLET_TOO_LARGE";
        return res;
    }

    const Eigen::Vector2d center = info.vertex + (radiusMm / std::sin(halfTheta)) * info.bHat;
    const Eigen::Vector2d T1 = info.vertex + setback * info.t1;
    const Eigen::Vector2d T2 = info.vertex + setback * info.t2;
    const double a1 = std::atan2(T1.y() - center.y(), T1.x() - center.x());
    const double a2 = std::atan2(T2.y() - center.y(), T2.x() - center.x());
    return replaceCornerWithArc(sketch, info, T1, T2, center, ccwDelta(a1, a2) < kPi);
}

SketchOpResult SketchFabOps::addCornerReliefMouseHole(Sketch& sketch,
                                                      int line1Id, int line2Id,
                                                      double radiusMm,
                                                      double offsetAlongBisectorMm)
{
    SketchOpResult res;
    if (!std::isfinite(radiusMm) || !std::isfinite(offsetAlongBisectorMm) || radiusMm <= kGeomTol) {
        res.errorCode = "ERR_INVALID_RADIUS";
        return res;
    }
    if (std::abs(offsetAlongBisectorMm) >= radiusMm - kGeomTol) {
        res.errorCode = "ERR_RELIEF_OFFSET_TOO_LARGE";
        return res;
    }

    SharedCornerInfo info;
    if (!findSharedCorner(sketch, line1Id, line2Id, info, res.errorCode)) return res;

    const double halfTheta = 0.5 * info.theta;
    const double sinHalf = std::sin(halfTheta);
    const double cosHalf = std::cos(halfTheta);
    const double disc = radiusMm * radiusMm - offsetAlongBisectorMm * offsetAlongBisectorMm * sinHalf * sinHalf;
    if (disc <= 1e-10) { res.errorCode = "ERR_RELIEF_NO_INTERSECTION"; return res; }

    const double setback = -offsetAlongBisectorMm * cosHalf + std::sqrt(disc);
    if (!std::isfinite(setback) || setback <= kGeomTol ||
        setback >= info.len1 - kGeomTol || setback >= info.len2 - kGeomTol) {
        res.errorCode = "ERR_RELIEF_TOO_LARGE";
        return res;
    }

    const Eigen::Vector2d center = info.vertex - offsetAlongBisectorMm * info.bHat;
    const Eigen::Vector2d T1 = info.vertex + setback * info.t1;
    const Eigen::Vector2d T2 = info.vertex + setback * info.t2;
    const double a1 = std::atan2(T1.y() - center.y(), T1.x() - center.x());
    const double a2 = std::atan2(T2.y() - center.y(), T2.x() - center.x());
    const double aOut = std::atan2(-info.bHat.y(), -info.bHat.x());
    return replaceCornerWithArc(sketch, info, T1, T2, center, wrap2Pi(aOut - a1) < ccwDelta(a1, a2));
}

} // namespace TubeCAD::Model
