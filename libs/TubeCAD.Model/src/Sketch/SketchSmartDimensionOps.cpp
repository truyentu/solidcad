// libs/TubeCAD.Model/src/Sketch/SketchSmartDimensionOps.cpp
// Pure Layer 2 classification, sign-safe math & geometry builder for Smart Dimension (0% VTK / QtWidgets / QtGui).
#include <TubeCAD/Model/Sketch/SketchSmartDimensionOps.h>

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kSinHalfDeg = 0.008726535498373935; // sin(0.5 deg)

bool isRoundEntity(const ISketchEntity* e)
{
    return e && (e->type() == SketchEntityType::Circle || e->type() == SketchEntityType::Arc);
}

bool roundCenterRadius(const ISketchEntity* e, double& cx, double& cy, double& r)
{
    if (!e) return false;
    if (e->type() == SketchEntityType::Circle) {
        const auto* c = static_cast<const SketchCircle*>(e);
        if (!c->center()) return false;
        cx = c->center()->x(); cy = c->center()->y(); r = c->radius();
        return r > 1e-6;
    }
    if (e->type() == SketchEntityType::Arc) {
        const auto* a = static_cast<const SketchArc*>(e);
        if (!a->center() || !a->startPoint()) return false;
        cx = a->center()->x(); cy = a->center()->y();
        r = std::hypot(a->startPoint()->x() - cx, a->startPoint()->y() - cy);
        return r > 1e-6;
    }
    return false;
}

bool pointOrRoundCenter(const ISketchEntity* e, double& x, double& y, double& r, bool& isRound)
{
    isRound = false; r = 0.0;
    if (!e) return false;
    if (e->type() == SketchEntityType::Point) {
        const auto* p = static_cast<const SketchPoint*>(e);
        x = p->x(); y = p->y();
        return true;
    }
    if (roundCenterRadius(e, x, y, r)) { isRound = true; return true; }
    return false;
}

void projectPointToLine(double px, double py, double x1, double y1, double x2, double y2, double& fx, double& fy)
{
    const double dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
    if (len2 < 1e-12) { fx = x1; fy = y1; return; }
    const double t = ((px - x1) * dx + (py - y1) * dy) / len2;
    fx = x1 + t * dx; fy = y1 + t * dy;
}

double normalizeAngleRad(double a)
{
    while (a <= -kPi) a += kTwoPi;
    while (a > kPi) a -= kTwoPi;
    return a;
}

double positiveAngleDelta(double fromRad, double toRad)
{
    double d = toRad - fromRad;
    while (d < 0.0) d += kTwoPi;
    while (d >= kTwoPi) d -= kTwoPi;
    return d;
}

SmartDimOrientation pickLinearOrientation(double x1, double y1, double x2, double y2,
                                          double curX, double curY, SmartDimOrientation locked)
{
    if (locked != SmartDimOrientation::Auto) return locked;
    const double dx = std::abs(x2 - x1), dy = std::abs(y2 - y1), len = std::hypot(dx, dy);
    if (len < 1e-6 || dy <= 1e-3 * std::max(1.0, len) || dx <= 1e-3 * std::max(1.0, len)) {
        return SmartDimOrientation::Aligned;
    }
    const double minX = std::min(x1, x2), maxX = std::max(x1, x2);
    const double minY = std::min(y1, y2), maxY = std::max(y1, y2);
    if (curX >= minX - 0.15 * dx && curX <= maxX + 0.15 * dx && (curY > maxY || curY < minY)) return SmartDimOrientation::Horizontal;
    if (curY >= minY - 0.15 * dy && curY <= maxY + 0.15 * dy && (curX > maxX || curX < minX)) return SmartDimOrientation::Vertical;
    return SmartDimOrientation::Aligned;
}

void fillLinearDimLines(SmartDimPreview& out, double ax1, double ay1, double ax2, double ay2, double curX, double curY)
{
    out.anchor1X = ax1; out.anchor1Y = ay1;
    out.anchor2X = ax2; out.anchor2Y = ay2;
    out.textX = curX; out.textY = curY;
    if (out.type == DimensionType::HorizontalDistance) {
        out.dimLine1X = ax1; out.dimLine1Y = curY; out.dimLine2X = ax2; out.dimLine2Y = curY;
    } else if (out.type == DimensionType::VerticalDistance) {
        out.dimLine1X = curX; out.dimLine1Y = ay1; out.dimLine2X = curX; out.dimLine2Y = ay2;
    } else {
        const double dx = ax2 - ax1, dy = ay2 - ay1, len = std::hypot(dx, dy);
        if (len > 1e-6) {
            const double nx = -dy / len, ny = dx / len;
            const double off = (curX - ax1) * nx + (curY - ay1) * ny;
            out.dimLine1X = ax1 + nx * off; out.dimLine1Y = ay1 + ny * off;
            out.dimLine2X = ax2 + nx * off; out.dimLine2Y = ay2 + ny * off;
        } else {
            out.dimLine1X = ax1; out.dimLine1Y = ay1; out.dimLine2X = ax2; out.dimLine2Y = ay2;
        }
    }
}

void classifyLinePair(const SketchLine* l1, const SketchLine* l2, double curX, double curY, SmartDimPreview& out)
{
    if (!l1->startPoint() || !l1->endPoint() || !l2->startPoint() || !l2->endPoint()) return;
    const double x1a = l1->startPoint()->x(), y1a = l1->startPoint()->y();
    const double x1b = l1->endPoint()->x(),   y1b = l1->endPoint()->y();
    const double x2a = l2->startPoint()->x(), y2a = l2->startPoint()->y();
    const double x2b = l2->endPoint()->x(),   y2b = l2->endPoint()->y();
    const double len1 = std::hypot(x1b - x1a, y1b - y1a), len2 = std::hypot(x2b - x2a, y2b - y2a);
    if (len1 < 1e-6 || len2 < 1e-6) return;

    const double u1x = (x1b - x1a) / len1, u1y = (y1b - y1a) / len1;
    const double u2x = (x2b - x2a) / len2, u2y = (y2b - y2a) / len2;
    const double cross = u1x * u2y - u1y * u2x;

    // Parallel lines -> Parallel Distance or Centerline Diametral (Ø 2x)
    if (std::abs(cross) <= kSinHalfDeg) {
        const double sDist12 = SketchSmartDimensionOps::signedPointLineDistance(x1a, y1a, x2a, y2a, x2b, y2b);
        const double dist = std::abs(sDist12);
        if (dist <= 1e-6) return;
        out.constraintSign = (sDist12 < 0.0) ? -1.0 : 1.0;

        bool diametral = false;
        const SketchLine* cl = nullptr;
        const SketchLine* prof = nullptr;
        if (l1->isConstruction() != l2->isConstruction()) {
            cl = l1->isConstruction() ? l1 : l2;
            prof = l1->isConstruction() ? l2 : l1;
            const double sideProf = SketchSmartDimensionOps::signedPointLineDistance(
                prof->startPoint()->x(), prof->startPoint()->y(),
                cl->startPoint()->x(), cl->startPoint()->y(), cl->endPoint()->x(), cl->endPoint()->y());
            const double sideCur = SketchSmartDimensionOps::signedPointLineDistance(
                curX, curY, cl->startPoint()->x(), cl->startPoint()->y(), cl->endPoint()->x(), cl->endPoint()->y());
            if (sideProf * sideCur < 0.0) diametral = true;
        }

        double fx = 0.0, fy = 0.0;
        const double mx1 = 0.5 * (x1a + x1b), my1 = 0.5 * (y1a + y1b);
        projectPointToLine(mx1, my1, x2a, y2a, x2b, y2b, fx, fy);
        out.valid = true;
        out.isDiametralCrossed = diametral;
        if (diametral && cl && prof) {
            out.type = DimensionType::Diametral;
            out.measuredValue = 2.0 * dist;
            const double pmx = 0.5 * (prof->startPoint()->x() + prof->endPoint()->x());
            const double pmy = 0.5 * (prof->startPoint()->y() + prof->endPoint()->y());
            double cfx = 0.0, cfy = 0.0;
            projectPointToLine(pmx, pmy, cl->startPoint()->x(), cl->startPoint()->y(),
                               cl->endPoint()->x(), cl->endPoint()->y(), cfx, cfy);
            fillLinearDimLines(out, pmx, pmy, 2.0 * cfx - pmx, 2.0 * cfy - pmy, curX, curY);
        } else {
            out.type = DimensionType::Distance;
            out.measuredValue = dist;
            fillLinearDimLines(out, mx1, my1, fx, fy, curX, curY);
        }
        return;
    }

    // Intersecting lines -> 4-Quadrant Angle (°)
    const double t = ((x2a - x1a) * u2y - (y2a - y1a) * u2x) / cross;
    const double ix = x1a + t * u1x, iy = y1a + t * u1y;
    struct Ray { double angle; int lineIdx; int sign; };
    std::array<Ray, 4> rays = {{
        {normalizeAngleRad(std::atan2(u1y, u1x)),   1,  1},
        {normalizeAngleRad(std::atan2(-u1y, -u1x)), 1, -1},
        {normalizeAngleRad(std::atan2(u2y, u2x)),   2,  1},
        {normalizeAngleRad(std::atan2(-u2y, -u2x)), 2, -1}
    }};
    std::sort(rays.begin(), rays.end(), [](const Ray& a, const Ray& b) { return a.angle < b.angle; });

    const double curAng = normalizeAngleRad(std::atan2(curY - iy, curX - ix));
    int secIdx = 3;
    for (int i = 0; i < 4; ++i) {
        const double a0 = rays[static_cast<size_t>(i)].angle;
        const double a1 = rays[static_cast<size_t>((i + 1) % 4)].angle;
        if (positiveAngleDelta(a0, curAng) <= positiveAngleDelta(a0, a1) + 1e-9) { secIdx = i; break; }
    }
    const Ray& rA = rays[static_cast<size_t>(secIdx)];
    const Ray& rB = rays[static_cast<size_t>((secIdx + 1) % 4)];
    const int s1 = (rA.lineIdx == 1) ? rA.sign : rB.sign;
    const int s2 = (rA.lineIdx == 2) ? rA.sign : rB.sign;
    const double dot = std::clamp((s1 * u1x) * (s2 * u2x) + (s1 * u1y) * (s2 * u2y), -1.0, 1.0);
    const double sweep = positiveAngleDelta(rA.angle, rB.angle);
    const double rArc = std::max(10.0, std::hypot(curX - ix, curY - iy));

    out.valid = true;
    out.type = DimensionType::Angle;
    out.measuredValue = std::clamp(std::acos(dot) * 180.0 / kPi, 0.5, 179.5);
    out.angleSupplementary = (s1 * s2 < 0);
    out.vertexX = ix; out.vertexY = iy;
    out.arcRadius = rArc; out.arcStartRad = rA.angle; out.arcSweepRad = sweep;
    out.anchor1X = ix + rArc * std::cos(rA.angle); out.anchor1Y = iy + rArc * std::sin(rA.angle);
    out.anchor2X = ix + rArc * std::cos(rA.angle + sweep); out.anchor2Y = iy + rArc * std::sin(rA.angle + sweep);
    out.textX = curX; out.textY = curY;
}

void classifyLineRoundPair(const SketchLine* ln, const ISketchEntity* cr, int crAnchor,
                           double curX, double curY, SmartDimPreview& out)
{
    double cx = 0.0, cy = 0.0, r = 0.0;
    if (!ln->startPoint() || !ln->endPoint() || !roundCenterRadius(cr, cx, cy, r)) return;
    double fx = 0.0, fy = 0.0;
    projectPointToLine(cx, cy, ln->startPoint()->x(), ln->startPoint()->y(),
                       ln->endPoint()->x(), ln->endPoint()->y(), fx, fy);
    const double rx = cx - fx, ry = cy - fy, rLen = std::hypot(rx, ry);
    double ux = 0.0, uy = 1.0;
    if (rLen > 1e-6) { ux = rx / rLen; uy = ry / rLen; }
    else {
        const double lx = ln->endPoint()->x() - ln->startPoint()->x();
        const double ly = ln->endPoint()->y() - ln->startPoint()->y();
        const double ll = std::hypot(lx, ly);
        if (ll > 1e-6) { ux = -ly / ll; uy = lx / ll; }
    }
    double ax = cx, ay = cy;
    if (crAnchor == 1) { ax = cx - ux * r; ay = cy - uy * r; }
    else if (crAnchor == 2) { ax = cx + ux * r; ay = cy + uy * r; }

    const double sCenter = SketchSmartDimensionOps::signedPointLineDistance(
        cx, cy, ln->startPoint()->x(), ln->startPoint()->y(), ln->endPoint()->x(), ln->endPoint()->y());
    const double sRim = SketchSmartDimensionOps::signedPointLineDistance(
        ax, ay, ln->startPoint()->x(), ln->startPoint()->y(), ln->endPoint()->x(), ln->endPoint()->y());
    if (std::abs(sRim) <= 1e-6) return;

    out.valid = true;
    out.type = DimensionType::Distance;
    out.constraintSign = (std::abs(sCenter) > 1e-6) ? ((sCenter < 0.0) ? -1.0 : 1.0)
                                                    : ((sRim < 0.0) ? -1.0 : 1.0);
    out.measuredValue = std::abs(sRim);
    fillLinearDimLines(out, fx, fy, ax, ay, curX, curY);
}

} // namespace

double SketchSmartDimensionOps::signedPointLineDistance(double px, double py, double x1, double y1, double x2, double y2)
{
    const double du = x1 - x2, dv = y1 - y2, m = std::hypot(du, dv);
    return (m < 1e-12) ? 0.0 : ((dv * (x1 - px) - du * (y1 - py)) / m);
}

QString SketchSmartDimensionOps::formatPreviewLabel(DimensionType type, double value, bool isDriven)
{
    DimensionInfo tmp;
    tmp.type = type; tmp.value = value; tmp.isDriven = isDriven;
    return tmp.displayText();
}

int SketchSmartDimensionOps::detectRimAnchorMode(const Sketch& sk, int roundEntityId,
                                                 double clickX, double clickY, int otherEntityId, bool shiftHeld)
{
    if (!shiftHeld) return 0;
    double cx = 0.0, cy = 0.0, r = 0.0;
    if (!roundCenterRadius(sk.entity(roundEntityId), cx, cy, r)) return 0;
    const ISketchEntity* other = (otherEntityId >= 0) ? sk.entity(otherEntityId) : nullptr;
    if (!other) return 1;

    double refX = cx, refY = cy;
    if (other->type() == SketchEntityType::Line) {
        const auto* ln = static_cast<const SketchLine*>(other);
        if (ln->startPoint() && ln->endPoint()) {
            projectPointToLine(cx, cy, ln->startPoint()->x(), ln->startPoint()->y(),
                               ln->endPoint()->x(), ln->endPoint()->y(), refX, refY);
        }
    } else {
        double dummyR = 0.0; bool dummyRound = false;
        if (!pointOrRoundCenter(other, refX, refY, dummyR, dummyRound)) return 1;
    }
    return ((refX - cx) * (clickX - cx) + (refY - cy) * (clickY - cy) >= 0.0) ? 1 : 2;
}

SmartDimPreview SketchSmartDimensionOps::classifyPreview(const Sketch& sk, int entity1Id, int entity2Id,
                                                         double cursorX, double cursorY,
                                                         SmartDimOrientation lockedOrientation,
                                                         int anchorMode1, int anchorMode2)
{
    SmartDimPreview out;
    out.entity1Id = entity1Id; out.entity2Id = entity2Id;
    out.anchorMode1 = anchorMode1; out.anchorMode2 = anchorMode2;
    out.textX = cursorX; out.textY = cursorY;

    const ISketchEntity* e1 = sk.entity(entity1Id);
    if (!e1) return out;

    if (entity2Id < 0 || entity2Id == entity1Id) {
        out.entity2Id = -1;
        if (isRoundEntity(e1)) {
            double cx = 0.0, cy = 0.0, r = 0.0;
            if (!roundCenterRadius(e1, cx, cy, r)) return out;
            const double d = std::hypot(cursorX - cx, cursorY - cy);
            const double ux = (d > 1e-6) ? ((cursorX - cx) / d) : 0.70710678;
            const double uy = (d > 1e-6) ? ((cursorY - cy) / d) : 0.70710678;
            out.valid = true;
            out.type = (e1->type() == SketchEntityType::Circle) ? DimensionType::Diameter : DimensionType::Radius;
            out.measuredValue = (out.type == DimensionType::Diameter) ? (2.0 * r) : r;
            out.anchor1X = (out.type == DimensionType::Diameter) ? (cx - ux * r) : cx;
            out.anchor1Y = (out.type == DimensionType::Diameter) ? (cy - uy * r) : cy;
            out.anchor2X = cx + ux * r; out.anchor2Y = cy + uy * r;
            out.dimLine1X = out.anchor1X; out.dimLine1Y = out.anchor1Y;
            out.dimLine2X = cursorX; out.dimLine2Y = cursorY;
            out.labelText = formatPreviewLabel(out.type, out.measuredValue);
            return out;
        }
        if (e1->type() == SketchEntityType::Line) {
            const auto* ln = static_cast<const SketchLine*>(e1);
            if (!ln->startPoint() || !ln->endPoint()) return out;
            const double x1 = ln->startPoint()->x(), y1 = ln->startPoint()->y();
            const double x2 = ln->endPoint()->x(),   y2 = ln->endPoint()->y();
            const SmartDimOrientation ori = pickLinearOrientation(x1, y1, x2, y2, cursorX, cursorY, lockedOrientation);
            out.valid = true;
            if (ori == SmartDimOrientation::Horizontal) {
                out.type = DimensionType::HorizontalDistance;
                out.measuredValue = std::abs(x2 - x1);
                out.constraintSign = (x2 - x1 < 0.0) ? -1.0 : 1.0;
            } else if (ori == SmartDimOrientation::Vertical) {
                out.type = DimensionType::VerticalDistance;
                out.measuredValue = std::abs(y2 - y1);
                out.constraintSign = (y2 - y1 < 0.0) ? -1.0 : 1.0;
            } else {
                out.type = DimensionType::Length;
                out.measuredValue = std::hypot(x2 - x1, y2 - y1);
            }
            if (out.measuredValue <= 1e-6) { out.valid = false; return out; }
            fillLinearDimLines(out, x1, y1, x2, y2, cursorX, cursorY);
            out.labelText = formatPreviewLabel(out.type, out.measuredValue);
            return out;
        }
        return out;
    }

    const ISketchEntity* e2 = sk.entity(entity2Id);
    if (!e2) return out;

    if (e1->type() == SketchEntityType::Line && e2->type() == SketchEntityType::Line) {
        classifyLinePair(static_cast<const SketchLine*>(e1), static_cast<const SketchLine*>(e2), cursorX, cursorY, out);
        if (out.valid) out.labelText = formatPreviewLabel(out.type, out.measuredValue);
        return out;
    }

    if ((e1->type() == SketchEntityType::Point && e2->type() == SketchEntityType::Line) ||
        (e2->type() == SketchEntityType::Point && e1->type() == SketchEntityType::Line)) {
        const auto* pt = static_cast<const SketchPoint*>(e1->type() == SketchEntityType::Point ? e1 : e2);
        const auto* ln = static_cast<const SketchLine*>(e1->type() == SketchEntityType::Line ? e1 : e2);
        if (!ln->startPoint() || !ln->endPoint()) return out;
        const double sd = signedPointLineDistance(
            pt->x(), pt->y(), ln->startPoint()->x(), ln->startPoint()->y(), ln->endPoint()->x(), ln->endPoint()->y());
        if (std::abs(sd) <= 1e-6) return out;
        out.constraintSign = (sd < 0.0) ? -1.0 : 1.0;
        const double sideCur = signedPointLineDistance(
            cursorX, cursorY, ln->startPoint()->x(), ln->startPoint()->y(), ln->endPoint()->x(), ln->endPoint()->y());
        const bool crossedCl = ln->isConstruction() && (sd * sideCur < 0.0);
        double fx = 0.0, fy = 0.0;
        projectPointToLine(pt->x(), pt->y(), ln->startPoint()->x(), ln->startPoint()->y(),
                           ln->endPoint()->x(), ln->endPoint()->y(), fx, fy);
        out.valid = true;
        out.isDiametralCrossed = crossedCl;
        out.type = crossedCl ? DimensionType::Diametral : DimensionType::Distance;
        out.measuredValue = crossedCl ? (2.0 * std::abs(sd)) : std::abs(sd);
        fillLinearDimLines(out, pt->x(), pt->y(), crossedCl ? (2.0 * fx - pt->x()) : fx,
                           crossedCl ? (2.0 * fy - pt->y()) : fy, cursorX, cursorY);
        out.labelText = formatPreviewLabel(out.type, out.measuredValue);
        return out;
    }

    if ((e1->type() == SketchEntityType::Line && isRoundEntity(e2)) ||
        (e2->type() == SketchEntityType::Line && isRoundEntity(e1))) {
        classifyLineRoundPair(
            static_cast<const SketchLine*>(e1->type() == SketchEntityType::Line ? e1 : e2),
            isRoundEntity(e1) ? e1 : e2, isRoundEntity(e1) ? anchorMode1 : anchorMode2,
            cursorX, cursorY, out);
        if (out.valid) out.labelText = formatPreviewLabel(out.type, out.measuredValue);
        return out;
    }

    double x1 = 0.0, y1 = 0.0, r1 = 0.0, x2 = 0.0, y2 = 0.0, r2 = 0.0;
    bool round1 = false, round2 = false;
    if (pointOrRoundCenter(e1, x1, y1, r1, round1) && pointOrRoundCenter(e2, x2, y2, r2, round2)) {
        const SmartDimOrientation ori = pickLinearOrientation(x1, y1, x2, y2, cursorX, cursorY, lockedOrientation);
        double ux = 1.0, uy = 0.0;
        if (ori == SmartDimOrientation::Horizontal) { ux = (x2 >= x1) ? 1.0 : -1.0; uy = 0.0; }
        else if (ori == SmartDimOrientation::Vertical) { ux = 0.0; uy = (y2 >= y1) ? 1.0 : -1.0; }
        else if (const double cd = std::hypot(x2 - x1, y2 - y1); cd > 1e-6) { ux = (x2 - x1) / cd; uy = (y2 - y1) / cd; }

        double ax1 = x1, ay1 = y1, ax2 = x2, ay2 = y2;
        if (round1 && (anchorMode1 == 1 || anchorMode1 == 2)) {
            const double s = (anchorMode1 == 1) ? 1.0 : -1.0;
            ax1 += s * ux * r1; ay1 += s * uy * r1;
        }
        if (round2 && (anchorMode2 == 1 || anchorMode2 == 2)) {
            const double s = (anchorMode2 == 1) ? -1.0 : 1.0;
            ax2 += s * ux * r2; ay2 += s * uy * r2;
        }
        out.valid = true;
        if (ori == SmartDimOrientation::Horizontal) {
            out.type = DimensionType::HorizontalDistance;
            out.measuredValue = std::abs(ax2 - ax1);
            out.constraintSign = (ax2 - ax1 < 0.0) ? -1.0 : 1.0;
        } else if (ori == SmartDimOrientation::Vertical) {
            out.type = DimensionType::VerticalDistance;
            out.measuredValue = std::abs(ay2 - ay1);
            out.constraintSign = (ay2 - ay1 < 0.0) ? -1.0 : 1.0;
        } else {
            out.type = DimensionType::Distance;
            out.measuredValue = std::hypot(ax2 - ax1, ay2 - ay1);
            out.constraintSign = 1.0;
        }
        if (out.measuredValue <= 1e-6) { out.valid = false; return out; }
        fillLinearDimLines(out, ax1, ay1, ax2, ay2, cursorX, cursorY);
        out.labelText = formatPreviewLabel(out.type, out.measuredValue);
    }
    return out;
}

int SketchSmartDimensionOps::commitPreviewDimension(Sketch& sk, const SmartDimPreview& preview,
                                                    double overrideValue, const QString& expression, bool asDriven)
{
    if (!preview.valid) return -1;
    const double val = (std::isfinite(overrideValue) && overrideValue > 1e-6) ? overrideValue : preview.measuredValue;
    if (!std::isfinite(val) || val <= 1e-6) return -1;

    DimensionInfo spec;
    spec.type = preview.type; spec.entity1Id = preview.entity1Id; spec.entity2Id = preview.entity2Id;
    spec.value = val; spec.displayX = preview.textX; spec.displayY = preview.textY;
    spec.offsetDistance = 0.0; spec.isDriven = asDriven;
    spec.constraintSign = preview.constraintSign; spec.angleSupplementary = preview.angleSupplementary;
    spec.anchorMode1 = preview.anchorMode1; spec.anchorMode2 = preview.anchorMode2;
    spec.expression = expression;
    return sk.addConfiguredDimension(spec);
}

bool SketchSmartDimensionOps::computeDimensionGeometry(const Sketch& sk, const DimensionInfo& dim, SmartDimPreview& outGeom)
{
    SmartDimOrientation ori = SmartDimOrientation::Auto;
    if (dim.type == DimensionType::HorizontalDistance) ori = SmartDimOrientation::Horizontal;
    else if (dim.type == DimensionType::VerticalDistance) ori = SmartDimOrientation::Vertical;
    else if (dim.type == DimensionType::Length) ori = SmartDimOrientation::Aligned;

    outGeom = classifyPreview(sk, dim.entity1Id, dim.entity2Id, dim.displayX, dim.displayY,
                              ori, dim.anchorMode1, dim.anchorMode2);
    if (!outGeom.valid) return false;
    outGeom.type = dim.type;
    outGeom.measuredValue = dim.value;
    outGeom.isDriven = dim.isDriven;
    outGeom.labelText = dim.displayText();
    return true;
}

} // namespace TubeCAD::Model
