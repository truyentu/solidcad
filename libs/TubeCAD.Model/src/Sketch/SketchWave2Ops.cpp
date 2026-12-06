// libs/TubeCAD.Model/src/Sketch/SketchWave2Ops.cpp
// Wave-2 2D Sketch Corner (Fillet/Chamfer with Virtual Sharp) & Polygon/3-Pt Rectangle Ops.
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

namespace Detail {
void pruneOrphanSketchPoint(Sketch& sketch, SketchPoint* pt);
} // namespace Detail

namespace {

constexpr double kGeomTol = 1e-4;
constexpr double kTwoPi = 2.0 * M_PI;

Eigen::Vector2d ptVec2(const SketchPoint* p) { return Eigen::Vector2d(p->x(), p->y()); }

double wrapAngle2Pi(double a)
{
    double r = std::fmod(a, kTwoPi);
    if (r < 0.0) r += kTwoPi;
    return r;
}

double ccwSweep(double a0, double a1) { return wrapAngle2Pi(a1 - a0); }

struct CornerPair {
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
    Eigen::Vector3d pad{0.0, 0.0, 0.0};
    Eigen::Vector2d t2{0.0, 1.0};
    Eigen::Vector2d bHat{0.0, 0.0};
    double len1 = 0.0;
    double len2 = 0.0;
    double theta = 0.0;
};

bool resolveSharedCorner(Sketch& sketch, int line1Id, int line2Id, CornerPair& out, QString& err)
{
    if (line1Id == line2Id) { err = QStringLiteral("ERR_SAME_ENTITY"); return false; }
    ISketchEntity* e1 = sketch.entity(line1Id);
    ISketchEntity* e2 = sketch.entity(line2Id);
    if (!e1 || !e2 || e1->type() != SketchEntityType::Line || e2->type() != SketchEntityType::Line) {
        err = QStringLiteral("ERR_ENTITY_NOT_FOUND");
        return false;
    }
    auto* l1 = static_cast<SketchLine*>(e1);
    auto* l2 = static_cast<SketchLine*>(e2);
    if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) {
        err = QStringLiteral("ERR_INVALID_ENTITY");
        return false;
    }

    struct Cand { SketchPoint *c1, *o1; bool s1; SketchPoint *c2, *o2; bool s2; };
    const Cand cands[4] = {
        {l1->startPoint(), l1->endPoint(), true,  l2->startPoint(), l2->endPoint(), true },
        {l1->startPoint(), l1->endPoint(), true,  l2->endPoint(), l2->startPoint(), false},
        {l1->endPoint(), l1->startPoint(), false, l2->startPoint(), l2->endPoint(), true },
        {l1->endPoint(), l1->startPoint(), false, l2->endPoint(), l2->startPoint(), false}
    };

    int best = -1;
    double bestDist = kGeomTol + 1.0;
    for (int i = 0; i < 4; ++i) {
        const double d = (ptVec2(cands[i].c1) - ptVec2(cands[i].c2)).norm();
        if (d <= kGeomTol && d < bestDist) { bestDist = d; best = i; }
    }
    if (best < 0) { err = QStringLiteral("ERR_NO_SHARED_CORNER"); return false; }

    const auto& ch = cands[best];
    const Eigen::Vector2d V = 0.5 * (ptVec2(ch.c1) + ptVec2(ch.c2));
    const Eigen::Vector2d v1 = ptVec2(ch.o1) - V;
    const Eigen::Vector2d v2 = ptVec2(ch.o2) - V;
    const double len1 = v1.norm(), len2 = v2.norm();
    if (!std::isfinite(len1) || !std::isfinite(len2) || len1 <= kGeomTol || len2 <= kGeomTol) {
        err = QStringLiteral("ERR_DEGENERATE_LINE");
        return false;
    }

    const Eigen::Vector2d t1 = v1 / len1, t2 = v2 / len2;
    const double sinT = std::abs(t1.x() * t2.y() - t1.y() * t2.x());
    const double cosT = std::clamp(t1.dot(t2), -1.0, 1.0);
    const Eigen::Vector2d bSum = t1 + t2;
    if (sinT <= 1e-5 || bSum.norm() <= 1e-9) {
        err = QStringLiteral("ERR_COLLINEAR_LINES");
        return false;
    }

    out.line1 = l1; out.line2 = l2;
    out.cornerPt1 = ch.c1; out.cornerPt2 = ch.c2;
    out.other1 = ch.o1; out.other2 = ch.o2;
    out.cornerIsStart1 = ch.s1; out.cornerIsStart2 = ch.s2;
    out.constr1 = l1->isConstruction(); out.constr2 = l2->isConstruction();
    out.vertex = V; out.t1 = t1; out.t2 = t2;
    out.bHat = bSum.normalized();
    out.len1 = len1; out.len2 = len2;
    out.theta = std::atan2(sinT, cosT);
    return true;
}

void addVirtualSharpWitness(Sketch& sketch, const Eigen::Vector2d& vertex,
                            SketchPoint* t1Pt, SketchPoint* t2Pt, std::vector<int>& outCreatedIds)
{
    SketchPoint* sharpPt = sketch.addPoint(vertex.x(), vertex.y());
    sharpPt->setConstruction(true);
    SketchLine* witness1 = sketch.addLine(sharpPt, t1Pt);
    SketchLine* witness2 = sketch.addLine(sharpPt, t2Pt);
    witness1->setConstruction(true);
    witness2->setConstruction(true);
    outCreatedIds.push_back(sharpPt->id());
    outCreatedIds.push_back(witness1->id());
    outCreatedIds.push_back(witness2->id());
}

} // namespace

SketchOpResult SketchWave2Ops::filletCornerKeepSharp2D(
    Sketch& sketch, int line1Id, int line2Id, double radiusMm,
    bool keepVirtualSharp, int equalRefArcId, int* outCreatedArcId)
{
    if (outCreatedArcId) *outCreatedArcId = -1;
    SketchOpResult res;
    if (!std::isfinite(radiusMm) || radiusMm <= kGeomTol) {
        res.errorCode = QStringLiteral("ERR_INVALID_RADIUS");
        return res;
    }

    CornerPair info;
    if (!resolveSharedCorner(sketch, line1Id, line2Id, info, res.errorCode)) return res;

    const double halfTheta = 0.5 * info.theta;
    const double setback = radiusMm / std::tan(halfTheta);
    if (!std::isfinite(setback) || setback <= kGeomTol ||
        setback >= info.len1 - kGeomTol || setback >= info.len2 - kGeomTol) {
        res.errorCode = QStringLiteral("ERR_FILLET_TOO_LARGE");
        return res;
    }

    const Eigen::Vector2d center = info.vertex + (radiusMm / std::sin(halfTheta)) * info.bHat;
    const Eigen::Vector2d T1 = info.vertex + setback * info.t1;
    const Eigen::Vector2d T2 = info.vertex + setback * info.t2;
    const double a1 = std::atan2(T1.y() - center.y(), T1.x() - center.x());
    const double a2 = std::atan2(T2.y() - center.y(), T2.x() - center.x());
    const bool arcFromT1ToT2 = (ccwSweep(a1, a2) < M_PI);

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

    const int old1 = info.line1->id(), old2 = info.line2->id();
    sketch.removeEntity(old1);
    sketch.removeEntity(old2);
    Detail::pruneOrphanSketchPoint(sketch, info.cornerPt1);
    if (info.cornerPt2 != info.cornerPt1) Detail::pruneOrphanSketchPoint(sketch, info.cornerPt2);

    res.createdEntityIds = {newL1->id(), newL2->id(), arc->id()};
    res.removedEntityIds = {old1, old2};
    if (keepVirtualSharp) addVirtualSharpWitness(sketch, info.vertex, t1Pt, t2Pt, res.createdEntityIds);
    if (equalRefArcId > 0 && sketch.entity(equalRefArcId) != nullptr) {
        sketch.addEqualConstraint(equalRefArcId, arc->id());
    } else {
        sketch.addRadiusConstraint(arc->id(), radiusMm);
    }
    if (outCreatedArcId) *outCreatedArcId = arc->id();
    res.success = true;
    return res;
}

SketchOpResult SketchWave2Ops::chamferCorner2D(
    Sketch& sketch, int line1Id, int line2Id, double dist1Mm, double dist2Mm,
    bool useAngleDistance, double angleDeg, bool keepVirtualSharp)
{
    SketchOpResult res;
    if (!std::isfinite(dist1Mm) || dist1Mm <= kGeomTol) {
        res.errorCode = QStringLiteral("ERR_INVALID_CHAMFER");
        return res;
    }

    CornerPair info;
    if (!resolveSharedCorner(sketch, line1Id, line2Id, info, res.errorCode)) return res;

    const double d1 = dist1Mm;
    double d2 = dist2Mm;
    if (useAngleDistance) {
        if (!std::isfinite(angleDeg) || angleDeg <= 1.0 || angleDeg >= 179.0) {
            res.errorCode = QStringLiteral("ERR_INVALID_CHAMFER_ANGLE");
            return res;
        }
        const double alpha = angleDeg * M_PI / 180.0;
        const double oppAngle = M_PI - info.theta - alpha;
        if (oppAngle <= 1e-4) {
            res.errorCode = QStringLiteral("ERR_INVALID_CHAMFER_ANGLE");
            return res;
        }
        d2 = d1 * std::sin(alpha) / std::sin(oppAngle);
    }
    if (!std::isfinite(d2) || d2 <= kGeomTol ||
        d1 >= info.len1 - kGeomTol || d2 >= info.len2 - kGeomTol) {
        res.errorCode = QStringLiteral("ERR_CHAMFER_TOO_LARGE");
        return res;
    }

    const Eigen::Vector2d T1 = info.vertex + d1 * info.t1;
    const Eigen::Vector2d T2 = info.vertex + d2 * info.t2;
    const bool bothConstr = info.constr1 && info.constr2;

    SketchPoint* t1Pt = sketch.addPoint(T1.x(), T1.y());
    SketchPoint* t2Pt = sketch.addPoint(T2.x(), T2.y());
    t1Pt->setConstruction(info.constr1);
    t2Pt->setConstruction(info.constr2);

    SketchLine* newL1 = info.cornerIsStart1 ? sketch.addLine(t1Pt, info.other1) : sketch.addLine(info.other1, t1Pt);
    SketchLine* newL2 = info.cornerIsStart2 ? sketch.addLine(t2Pt, info.other2) : sketch.addLine(info.other2, t2Pt);
    SketchLine* chamfLine = sketch.addLine(t1Pt, t2Pt);
    newL1->setConstruction(info.constr1);
    newL2->setConstruction(info.constr2);
    chamfLine->setConstruction(bothConstr);

    const int old1 = info.line1->id(), old2 = info.line2->id();
    sketch.removeEntity(old1);
    sketch.removeEntity(old2);
    Detail::pruneOrphanSketchPoint(sketch, info.cornerPt1);
    if (info.cornerPt2 != info.cornerPt1) Detail::pruneOrphanSketchPoint(sketch, info.cornerPt2);

    res.createdEntityIds = {newL1->id(), newL2->id(), chamfLine->id()};
    res.removedEntityIds = {old1, old2};
    if (keepVirtualSharp) addVirtualSharpWitness(sketch, info.vertex, t1Pt, t2Pt, res.createdEntityIds);
    res.success = true;
    return res;
}

SketchOpResult SketchWave2Ops::addPolygonWithCircleMode(
    Sketch& sketch, double cx, double cy, double circleDiameterMm,
    int sides, bool inscribedAcrossFlats, double rotationDeg)
{
    SketchOpResult res;
    if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(circleDiameterMm) ||
        circleDiameterMm <= kGeomTol || sides < 3 || sides > 40) {
        res.errorCode = QStringLiteral("ERR_INVALID_POLYGON");
        return res;
    }

    const double rCircle = 0.5 * circleDiameterMm;
    const double cosHalf = std::cos(M_PI / static_cast<double>(sides));
    const double rVertex = inscribedAcrossFlats ? (rCircle / cosHalf) : rCircle;

    res = SketchFabOps::addRegularPolygon(sketch, cx, cy, rVertex, sides, rotationDeg, false);
    if (!res.success) return res;

    SketchCircle* guideCircle = sketch.addCircle(cx, cy, rCircle);
    guideCircle->setConstruction(true);
    res.createdEntityIds.push_back(guideCircle->id());
    return res;
}

SketchOpResult SketchWave2Ops::addThreePointRectangle(
    Sketch& sketch, const Eigen::Vector2d& p1, const Eigen::Vector2d& p2,
    const Eigen::Vector2d& p3, bool addConstructionDiagonals)
{
    SketchOpResult res;
    if (!p1.allFinite() || !p2.allFinite() || !p3.allFinite()) {
        res.errorCode = QStringLiteral("ERR_INVALID_RECTANGLE");
        return res;
    }
    const Eigen::Vector2d edge1 = p2 - p1;
    const double len1 = edge1.norm();
    if (len1 <= kGeomTol) { res.errorCode = QStringLiteral("ERR_DEGENERATE_RECTANGLE"); return res; }
    const Eigen::Vector2d u = edge1 / len1;
    const Eigen::Vector2d nPerp(-u.y(), u.x());
    const double widthProj = (p3 - p2).dot(nPerp);
    if (std::abs(widthProj) <= kGeomTol) { res.errorCode = QStringLiteral("ERR_DEGENERATE_RECTANGLE"); return res; }

    const Eigen::Vector2d c2 = p2 + widthProj * nPerp;
    const Eigen::Vector2d c3 = p1 + widthProj * nPerp;

    SketchPoint* v0 = sketch.addPoint(p1.x(), p1.y());
    SketchPoint* v1 = sketch.addPoint(p2.x(), p2.y());
    SketchPoint* v2 = sketch.addPoint(c2.x(), c2.y());
    SketchPoint* v3 = sketch.addPoint(c3.x(), c3.y());

    SketchLine* l0 = sketch.addLine(v0, v1);
    SketchLine* l1 = sketch.addLine(v1, v2);
    SketchLine* l2 = sketch.addLine(v2, v3);
    SketchLine* l3 = sketch.addLine(v3, v0);

    sketch.addParallelConstraint(l0->id(), l2->id());
    sketch.addParallelConstraint(l1->id(), l3->id());
    sketch.addPerpendicularConstraint(l0->id(), l1->id());

    res.createdEntityIds = {l0->id(), l1->id(), l2->id(), l3->id()};
    if (addConstructionDiagonals) {
        SketchLine* d1 = sketch.addLine(v0, v2);
        SketchLine* d2 = sketch.addLine(v1, v3);
        d1->setConstruction(true);
        d2->setConstruction(true);
        res.createdEntityIds.push_back(d1->id());
        res.createdEntityIds.push_back(d2->id());
    }
    res.success = true;
    return res;
}

} // namespace TubeCAD::Model
