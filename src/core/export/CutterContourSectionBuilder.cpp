#include "CutterContourSectionBuilder.h"

#include "TubeMaterialMapper.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_Curve.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <array>
#include <vector>

namespace TubeCAD::Export {
namespace {

constexpr double kPointToleranceMm = 1.0e-5;
constexpr double kRadiusToleranceMm = 0.75;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr int kRayRootSampleCount = 96;
constexpr int kRayRootBisectionCount = 36;

struct EdgeCandidate {
    TopoDS_Edge edge;
    gp_Pnt start;
    gp_Pnt end;
};

struct Point2d {
    double x=0.0;
    double y=0.0;
};

struct ContourPlane {
    gp_Pnt origin;
    gp_Dir u{1, 0, 0};
    gp_Dir v{0, 1, 0};
};

std::optional<double> radialDeltaAt(const DevelopedCenterline& centerline,
                                    const gp_Pnt& point,
                                    double outerRadiusMm);

bool validNumber(double value) {
    return std::isfinite(value);
}

bool pointsClose(const gp_Pnt& a, const gp_Pnt& b, double tolerance = kPointToleranceMm) {
    return a.Distance(b) <= tolerance;
}

double normalizeTheta(double theta) {
    while (theta < -kPi) {
        theta += kTwoPi;
    }
    while (theta > kPi) {
        theta -= kTwoPi;
    }
    return theta;
}

void updateLoopBounds(MaterialNotchLoop& loop) {
    if (loop.materialPoints.empty()) {
        return;
    }

    loop.sMinMm = std::numeric_limits<double>::max();
    loop.sMaxMm = -std::numeric_limits<double>::max();
    loop.thetaMinRad = std::numeric_limits<double>::max();
    loop.thetaMaxRad = -std::numeric_limits<double>::max();
    double radiusSum = 0.0;
    for (const MaterialPoint& point : loop.materialPoints) {
        loop.sMinMm = std::min(loop.sMinMm, point.sMm);
        loop.sMaxMm = std::max(loop.sMaxMm, point.sMm);
        loop.thetaMinRad = std::min(loop.thetaMinRad, point.thetaRad);
        loop.thetaMaxRad = std::max(loop.thetaMaxRad, point.thetaRad);
        radiusSum += point.radiusMm;
    }
    loop.thetaSpanRad = loop.thetaMaxRad - loop.thetaMinRad;
    loop.radiusAverageMm = radiusSum / static_cast<double>(loop.materialPoints.size());
}

bool materialPointsClose(const MaterialPoint& a, const MaterialPoint& b, double radiusMm) {
    const double ds = a.sMm - b.sMm;
    const double dt = (a.thetaRad - b.thetaRad) * radiusMm;
    return std::sqrt(ds * ds + dt * dt) <= 1.0e-4;
}

std::optional<EdgeCandidate> makeLineCandidate(const gp_Pnt& p1, const gp_Pnt& p2) {
    if (p1.Distance(p2) <= kPointToleranceMm) {
        return std::nullopt;
    }
    BRepBuilderAPI_MakeEdge maker(p1, p2);
    if (!maker.IsDone()) {
        return std::nullopt;
    }
    return EdgeCandidate{maker.Edge(), p1, p2};
}

std::optional<EdgeCandidate> makeArcCandidate(const TubeCutterSegment& segment) {
    if (segment.p1.Distance(segment.p3) <= kPointToleranceMm) {
        return std::nullopt;
    }
    GC_MakeArcOfCircle arc(segment.p1, segment.p2, segment.p3);
    if (!arc.IsDone()) {
        return std::nullopt;
    }
    BRepBuilderAPI_MakeEdge maker(arc.Value());
    if (!maker.IsDone()) {
        return std::nullopt;
    }
    return EdgeCandidate{maker.Edge(), segment.p1, segment.p3};
}

void appendCandidates(const TubeCutterSegment& segment, std::vector<EdgeCandidate>& candidates) {
    if (segment.type.compare(QStringLiteral("line"), Qt::CaseInsensitive) == 0) {
        if (auto candidate = makeLineCandidate(segment.p1, segment.p2)) {
            candidates.push_back(*candidate);
        }
        return;
    }

    if (segment.type.compare(QStringLiteral("arc"), Qt::CaseInsensitive) == 0) {
        if (auto candidate = makeArcCandidate(segment)) {
            candidates.push_back(*candidate);
        }
        return;
    }

    if (segment.type.compare(QStringLiteral("splinePolyline"), Qt::CaseInsensitive) == 0) {
        for (size_t i = 0; i + 1 < segment.points.size(); ++i) {
            if (auto candidate = makeLineCandidate(segment.points[i], segment.points[i + 1])) {
                candidates.push_back(*candidate);
            }
        }
    }
}

std::vector<EdgeCandidate> makeOrderedCandidates(std::vector<EdgeCandidate> candidates) {
    if (candidates.empty()) {
        return {};
    }

    std::vector<EdgeCandidate> ordered;
    std::vector<bool> used(candidates.size(), false);
    ordered.push_back(candidates.front());
    used.front() = true;
    gp_Pnt current = candidates.front().end;

    for (size_t added = 1; added < candidates.size(); ++added) {
        bool found = false;
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (used[i]) {
                continue;
            }
            if (pointsClose(current, candidates[i].start)) {
                ordered.push_back(candidates[i]);
                current = candidates[i].end;
                used[i] = true;
                found = true;
                break;
            }
            if (pointsClose(current, candidates[i].end)) {
                EdgeCandidate reversed{TopoDS::Edge(candidates[i].edge.Reversed()), candidates[i].end, candidates[i].start};
                ordered.push_back(reversed);
                current = reversed.end;
                used[i] = true;
                found = true;
                break;
            }
        }
        if (!found) {
            return {};
        }
    }

    return ordered;
}

std::optional<ContourPlane> makeContourPlane(const std::vector<EdgeCandidate>& ordered,
                                             const gp_Dir& cutDirection) {
    if (ordered.empty()) {
        return std::nullopt;
    }

    const gp_Pnt origin = ordered.front().start;
    gp_Vec normal(cutDirection);
    for (const EdgeCandidate& candidate : ordered) {
        gp_Vec uVec(candidate.start, candidate.end);
        gp_Vec normalComponent = normal;
        normalComponent.Multiply(uVec.Dot(normal));
        uVec.Subtract(normalComponent);
        if (uVec.Magnitude() > 1.0e-8) {
            gp_Vec vVec = normal.Crossed(uVec);
            if (vVec.Magnitude() <= 1.0e-8) {
                continue;
            }
            return ContourPlane{origin, gp_Dir(uVec), gp_Dir(vVec)};
        }
    }
    return std::nullopt;
}

Point2d projectToPlane2d(const gp_Pnt& point, const ContourPlane& plane) {
    const gp_Vec delta(plane.origin, point);
    return {delta.Dot(gp_Vec(plane.u)), delta.Dot(gp_Vec(plane.v))};
}

gp_Pnt pointFromPlane2d(const Point2d& point, const ContourPlane& plane) {
    gp_Vec offset(plane.u);
    offset.Multiply(point.x);
    gp_Vec vOffset(plane.v);
    vOffset.Multiply(point.y);
    offset.Add(vOffset);
    return plane.origin.Translated(offset);
}

std::vector<Point2d> contourVertices2d(const std::vector<EdgeCandidate>& ordered,
                                       const ContourPlane& plane) {
    std::vector<Point2d> vertices;
    vertices.reserve(ordered.size());
    for (const EdgeCandidate& candidate : ordered) {
        vertices.push_back(projectToPlane2d(candidate.start, plane));
    }
    return vertices;
}

std::vector<std::pair<double, double>> polygonYIntervalsAtX(const std::vector<Point2d>& polygon,
                                                            double x) {
    std::vector<double> crossings;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const Point2d& a = polygon[j];
        const Point2d& b = polygon[i];
        if (std::abs(a.x - b.x) <= 1.0e-12) {
            continue;
        }
        const bool crosses = (a.x <= x && x < b.x) || (b.x <= x && x < a.x);
        if (!crosses) {
            continue;
        }
        const double t = (x - a.x) / (b.x - a.x);
        crossings.push_back(a.y + (b.y - a.y) * t);
    }
    std::sort(crossings.begin(), crossings.end());

    std::vector<std::pair<double, double>> intervals;
    for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
        if (crossings[i + 1] - crossings[i] > 1.0e-7) {
            intervals.emplace_back(crossings[i], crossings[i + 1]);
        }
    }
    return intervals;
}

bool pointInPolygon2d(const std::vector<Point2d>& polygon, const Point2d& point) {
    bool inside = false;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[j];
        const bool crosses = ((a.y > point.y) != (b.y > point.y)) &&
            (point.x < (b.x - a.x) * (point.y - a.y) / ((b.y - a.y) + 1.0e-30) + a.x);
        if (crosses) {
            inside = !inside;
        }
    }
    return inside;
}

gp_Pnt materialToBentOdPoint(const DevelopedCenterline& centerline,
                             const MaterialPoint& point,
                             double radiusMm) {
    const std::optional<TubeFrame> frame = centerline.frameAt(point.sMm);
    if (!frame) {
        return gp_Pnt(point.sMm,
                      radiusMm * std::cos(point.thetaRad),
                      radiusMm * std::sin(point.thetaRad));
    }
    gp_Vec offset(frame->normal);
    offset.Multiply(radiusMm * std::cos(point.thetaRad));
    gp_Vec binormalOffset(frame->binormal);
    binormalOffset.Multiply(radiusMm * std::sin(point.thetaRad));
    offset.Add(binormalOffset);
    return frame->origin.Translated(offset);
}

bool odMaterialPointInsideCutVolume(const MaterialPoint& materialPoint,
                                    const DevelopedCenterline& centerline,
                                    const ContourPlane& plane,
                                    const std::vector<Point2d>& polygon,
                                    const gp_Dir& direction,
                                    double depthMm,
                                    double radiusMm) {
    const gp_Pnt odPoint = materialToBentOdPoint(centerline, materialPoint, radiusMm);
    const gp_Vec originToPoint(plane.origin, odPoint);
    const double t = originToPoint.Dot(gp_Vec(direction));
    if (t < -1.0e-6 || t > depthMm + 1.0e-6) {
        return false;
    }
    gp_Vec back(direction);
    back.Multiply(t);
    const gp_Pnt basePoint = odPoint.Translated(back.Reversed());
    return pointInPolygon2d(polygon, projectToPlane2d(basePoint, plane));
}

std::optional<gp_Pnt> capPointAt(const DevelopedCenterline& centerline,
                                 const ContourPlane& plane,
                                 const gp_Dir& direction,
                                 double depthMm,
                                 double x,
                                 double y,
                                 double outerRadiusMm) {
    gp_Pnt point = pointFromPlane2d({x, y}, plane);
    point.Translate(gp_Vec(direction).Multiplied(depthMm));
    const std::optional<double> delta = radialDeltaAt(centerline, point, outerRadiusMm);
    if (!delta || std::abs(*delta) > 1.0e-4) {
        return std::nullopt;
    }
    return point;
}

std::optional<gp_Pnt> solveCapRoot(const DevelopedCenterline& centerline,
                                   const ContourPlane& plane,
                                   const gp_Dir& direction,
                                   double depthMm,
                                   double x,
                                   double y0,
                                   double y1,
                                   double f0,
                                   double f1,
                                   double outerRadiusMm) {
    double lo = y0;
    double hi = y1;
    double flo = f0;
    double fhi = f1;
    for (int iter = 0; iter < 36; ++iter) {
        const double mid = 0.5 * (lo + hi);
        gp_Pnt midPoint = pointFromPlane2d({x, mid}, plane);
        midPoint.Translate(gp_Vec(direction).Multiplied(depthMm));
        const std::optional<double> fm = radialDeltaAt(centerline, midPoint, outerRadiusMm);
        if (!fm) {
            break;
        }
        if (std::abs(*fm) <= 1.0e-8) {
            return midPoint;
        }
        if ((flo < 0.0 && *fm > 0.0) || (flo > 0.0 && *fm < 0.0)) {
            hi = mid;
            fhi = *fm;
        } else {
            lo = mid;
            flo = *fm;
        }
    }
    (void)fhi;
    gp_Pnt root = pointFromPlane2d({x, 0.5 * (lo + hi)}, plane);
    root.Translate(gp_Vec(direction).Multiplied(depthMm));
    return root;
}

std::vector<gp_Pnt> sampleEdge(const TopoDS_Edge& edge, int sampleCount) {
    std::vector<gp_Pnt> points;
    Standard_Real first = 0.0;
    Standard_Real last = 0.0;
    Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, first, last);
    if (curve.IsNull() || !validNumber(first) || !validNumber(last) || std::abs(last - first) <= 1.0e-12) {
        return points;
    }
    const int count = std::max(2, sampleCount);
    points.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(count - 1);
        const double t = edge.Orientation() == TopAbs_REVERSED
            ? last + (first - last) * u
            : first + (last - first) * u;
        gp_Pnt p;
        curve->D0(t, p);
        points.push_back(p);
    }
    return points;
}

std::optional<double> radialDeltaAt(const DevelopedCenterline& centerline,
                                    const gp_Pnt& point,
                                    double outerRadiusMm) {
    const std::optional<double> s = centerline.projectPointToS(point);
    if (!s) {
        return std::nullopt;
    }
    const std::optional<TubeFrame> frame = centerline.frameAt(*s);
    if (!frame) {
        return std::nullopt;
    }

    const gp_Vec v(frame->origin, point);
    const double n = v.Dot(gp_Vec(frame->normal));
    const double b = v.Dot(gp_Vec(frame->binormal));
    return std::sqrt(n * n + b * b) - outerRadiusMm;
}

gp_Pnt pointOnRay(const gp_Pnt& point, const gp_Dir& direction, double distanceMm) {
    gp_Vec travel(direction);
    travel.Multiply(distanceMm);
    return point.Translated(travel);
}

std::optional<double> solveRayRoot(const DevelopedCenterline& centerline,
                                   const gp_Pnt& point,
                                   const gp_Dir& direction,
                                   double fromMm,
                                   double toMm,
                                   double outerRadiusMm) {
    std::optional<double> f0 = radialDeltaAt(centerline, pointOnRay(point, direction, fromMm), outerRadiusMm);
    if (!f0) {
        return std::nullopt;
    }
    if (std::abs(*f0) <= 1.0e-6) {
        return fromMm;
    }

    for (int i = 1; i <= kRayRootSampleCount; ++i) {
        const double u = static_cast<double>(i) / static_cast<double>(kRayRootSampleCount);
        const double t1 = fromMm + (toMm - fromMm) * u;
        std::optional<double> f1 = radialDeltaAt(centerline, pointOnRay(point, direction, t1), outerRadiusMm);
        if (!f1) {
            continue;
        }
        if (std::abs(*f1) <= 1.0e-6) {
            return t1;
        }
        if ((*f0 < 0.0 && *f1 > 0.0) || (*f0 > 0.0 && *f1 < 0.0)) {
            double lo = fromMm + (toMm - fromMm) * static_cast<double>(i - 1) /
                static_cast<double>(kRayRootSampleCount);
            double hi = t1;
            double flo = *f0;
            double fhi = *f1;
            for (int iter = 0; iter < kRayRootBisectionCount; ++iter) {
                const double mid = 0.5 * (lo + hi);
                const std::optional<double> fm = radialDeltaAt(centerline, pointOnRay(point, direction, mid), outerRadiusMm);
                if (!fm) {
                    break;
                }
                if (std::abs(*fm) <= 1.0e-8) {
                    return mid;
                }
                if ((flo < 0.0 && *fm > 0.0) || (flo > 0.0 && *fm < 0.0)) {
                    hi = mid;
                    fhi = *fm;
                } else {
                    lo = mid;
                    flo = *fm;
                }
            }
            (void)fhi;
            return 0.5 * (lo + hi);
        }
        f0 = f1;
    }

    return std::nullopt;
}

std::optional<gp_Pnt> projectAlongCutDirectionToTubeOd(const gp_Pnt& point,
                                                        const gp_Dir& direction,
                                                        double depthMm,
                                                        double radiusMm,
                                                        const DevelopedCenterline& centerline) {
    const double maxDepth = depthMm > 0.0
        ? depthMm + kRadiusToleranceMm
        : radiusMm * 6.0;

    // Prefer the SolidWorks cut direction, but allow the opposite direction as a
    // guard for through-all/reversed cuts where the API only exposes sketch normal.
    if (const std::optional<double> positiveRoot =
            solveRayRoot(centerline, point, direction, 0.0, maxDepth, radiusMm)) {
        return pointOnRay(point, direction, *positiveRoot);
    }
    if (const std::optional<double> negativeRoot =
            solveRayRoot(centerline, point, direction, 0.0, -maxDepth, radiusMm)) {
        return pointOnRay(point, direction, *negativeRoot);
    }
    return std::nullopt;
}

std::optional<gp_Pnt> projectAlongCutDirectionToStraightCylinder(const gp_Pnt& point,
                                                                 const gp_Dir& direction,
                                                                 double depthMm,
                                                                 double radiusMm) {
    const double dy = direction.Y();
    const double dz = direction.Z();
    const double a = dy * dy + dz * dz;
    if (a <= 1.0e-12) {
        return std::nullopt;
    }

    const double b = 2.0 * (point.Y() * dy + point.Z() * dz);
    const double c = point.Y() * point.Y() + point.Z() * point.Z() - radiusMm * radiusMm;
    const double discriminant = b * b - 4.0 * a * c;
    if (discriminant < -1.0e-9) {
        return std::nullopt;
    }

    const double root = std::sqrt(std::max(0.0, discriminant));
    const double t0 = (-b - root) / (2.0 * a);
    const double t1 = (-b + root) / (2.0 * a);
    const double maxDepth = depthMm > 0.0 ? depthMm + kRadiusToleranceMm : std::numeric_limits<double>::max();
    std::optional<double> best;
    for (double t : {t0, t1}) {
        if (t < -kRadiusToleranceMm || t > maxDepth) {
            continue;
        }
        const double clamped = std::max(0.0, t);
        if (!best || clamped < *best) {
            best = clamped;
        }
    }
    if (!best) {
        return std::nullopt;
    }

    return pointOnRay(point, direction, *best);
}

bool appendMaterialPoint(MaterialNotchLoop& loop,
                         const MaterialPoint& point,
                         const TubeMaterialMapper& mapper,
                         double radiusMm,
                         double developedLengthMm) {
    if (std::abs(point.radiusMm - radiusMm) > kRadiusToleranceMm ||
        point.sMm < -kRadiusToleranceMm ||
        point.sMm > developedLengthMm + kRadiusToleranceMm) {
        return false;
    }

    MaterialPoint mp = point;
    mp.sMm = std::max(0.0, std::min(developedLengthMm, mp.sMm));
    mp.thetaRad = normalizeTheta(mp.thetaRad);

    if (!loop.materialPoints.empty()) {
        const MaterialPoint& prev = loop.materialPoints.back();
        const double ds = prev.sMm - mp.sMm;
        const double dt = (prev.thetaRad - mp.thetaRad) * radiusMm;
        if (std::sqrt(ds * ds + dt * dt) <= 1.0e-4) {
            return true;
        }
    }

    loop.materialPoints.push_back(mp);
    loop.straightPreviewPoints.push_back(mapper.materialToStraightPoint(mp));
    return true;
}

void sortClosedLoopByDevelopedHull(MaterialNotchLoop& loop,
                                   const TubeMaterialMapper& mapper,
                                   double radiusMm) {
    if (loop.materialPoints.size() < 3) {
        return;
    }

    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : loop.materialPoints) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    const double thetaCenter = std::atan2(sinSum, cosSum);

    struct HullPoint {
        double x=0.0;
        double y=0.0;
        MaterialPoint material;
    };
    std::vector<HullPoint> points;
    points.reserve(loop.materialPoints.size());
    for (const MaterialPoint& point : loop.materialPoints) {
        double theta = point.thetaRad;
        while (theta - thetaCenter > kPi) {
            theta -= kTwoPi;
        }
        while (theta - thetaCenter < -kPi) {
            theta += kTwoPi;
        }
        MaterialPoint unwrapped = point;
        unwrapped.thetaRad = theta;
        points.push_back({point.sMm, theta * radiusMm, unwrapped});
    }
    std::sort(points.begin(), points.end(), [](const HullPoint& a, const HullPoint& b) {
        if (std::abs(a.x - b.x) > 1.0e-7) {
            return a.x < b.x;
        }
        return a.y < b.y;
    });
    points.erase(std::unique(points.begin(), points.end(), [](const HullPoint& a, const HullPoint& b) {
        return std::hypot(a.x - b.x, a.y - b.y) <= 1.0e-5;
    }), points.end());
    if (points.size() < 3) {
        return;
    }

    const auto cross = [](const HullPoint& o, const HullPoint& a, const HullPoint& b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };

    std::vector<HullPoint> hull;
    hull.reserve(points.size() * 2);
    for (const HullPoint& point : points) {
        while (hull.size() >= 2 &&
               cross(hull[hull.size() - 2], hull.back(), point) <= 1.0e-8) {
            hull.pop_back();
        }
        hull.push_back(point);
    }
    const size_t lowerSize = hull.size();
    for (auto it = points.rbegin(); it != points.rend(); ++it) {
        while (hull.size() > lowerSize &&
               cross(hull[hull.size() - 2], hull.back(), *it) <= 1.0e-8) {
            hull.pop_back();
        }
        hull.push_back(*it);
    }
    if (!hull.empty()) {
        hull.pop_back();
    }

    loop.materialPoints.clear();
    loop.straightPreviewPoints.clear();
    loop.materialPoints.reserve(hull.size());
    loop.straightPreviewPoints.reserve(hull.size());
    for (const HullPoint& point : hull) {
        loop.materialPoints.push_back(point.material);
        loop.straightPreviewPoints.push_back(mapper.materialToStraightPoint(point.material));
    }
}

int appendCutVolumeCapFootprint(MaterialNotchLoop& loop,
                                const CutterContourSectionInput& input,
                                const TubeCutterContour& contour,
                                const std::vector<EdgeCandidate>& ordered,
                                const TubeMaterialMapper& mapper) {
    if (!contour.closed || input.intent.depthMm <= 1.0e-6 || ordered.size() < 3) {
        return 0;
    }
    const std::optional<ContourPlane> plane = makeContourPlane(ordered, input.intent.direction);
    if (!plane) {
        return 0;
    }

    const std::vector<Point2d> polygon = contourVertices2d(ordered, *plane);
    if (polygon.size() < 3) {
        return 0;
    }

    double xMin = std::numeric_limits<double>::max();
    double xMax = -std::numeric_limits<double>::max();
    double yMin = std::numeric_limits<double>::max();
    double yMax = -std::numeric_limits<double>::max();
    for (const Point2d& point : polygon) {
        xMin = std::min(xMin, point.x);
        xMax = std::max(xMax, point.x);
        yMin = std::min(yMin, point.y);
        yMax = std::max(yMax, point.y);
    }
    if (xMax - xMin <= 1.0e-6 || yMax - yMin <= 1.0e-6) {
        return 0;
    }

    int added = 0;
    const int scanCount = std::max(48, input.sampleCount / 4);
    const int intervalSamples = 48;
    for (int ix = 0; ix <= scanCount; ++ix) {
        const double x = xMin + (xMax - xMin) * static_cast<double>(ix) / static_cast<double>(scanCount);
        for (const auto& interval : polygonYIntervalsAtX(polygon, x)) {
            std::optional<double> prevY;
            std::optional<double> prevF;
            for (int iy = 0; iy <= intervalSamples; ++iy) {
                const double y = interval.first + (interval.second - interval.first) *
                    static_cast<double>(iy) / static_cast<double>(intervalSamples);
                gp_Pnt capPoint = pointFromPlane2d({x, y}, *plane);
                capPoint.Translate(gp_Vec(input.intent.direction).Multiplied(input.intent.depthMm));
                const std::optional<double> f = radialDeltaAt(input.centerline, capPoint, input.outerRadiusMm);
                if (!f) {
                    continue;
                }
                if (std::abs(*f) <= 1.0e-5) {
                    const std::optional<MaterialPoint> materialPoint = mapper.bentPointToMaterial(capPoint);
                    if (materialPoint && appendMaterialPoint(loop, *materialPoint, mapper, input.outerRadiusMm, input.developedLengthMm)) {
                        ++added;
                    }
                }
                if (prevY && prevF &&
                    ((*prevF < 0.0 && *f > 0.0) || (*prevF > 0.0 && *f < 0.0))) {
                    const std::optional<gp_Pnt> root = solveCapRoot(
                        input.centerline,
                        *plane,
                        input.intent.direction,
                        input.intent.depthMm,
                        x,
                        *prevY,
                        y,
                        *prevF,
                        *f,
                        input.outerRadiusMm);
                    const std::optional<MaterialPoint> materialPoint = root
                        ? mapper.bentPointToMaterial(*root)
                        : std::nullopt;
                    if (materialPoint && appendMaterialPoint(loop, *materialPoint, mapper, input.outerRadiusMm, input.developedLengthMm)) {
                        ++added;
                    }
                }
                prevY = y;
                prevF = *f;
            }
        }
    }
    return added;
}

int appendCutVolumeDomainFootprint(MaterialNotchLoop& loop,
                                   const CutterContourSectionInput& input,
                                   const TubeCutterContour& contour,
                                   const std::vector<EdgeCandidate>& ordered,
                                   const TubeMaterialMapper& mapper) {
    if (!contour.closed || input.intent.depthMm <= 1.0e-6 || ordered.size() < 3) {
        return 0;
    }
    const std::optional<ContourPlane> plane = makeContourPlane(ordered, input.intent.direction);
    if (!plane) {
        return 0;
    }
    const std::vector<Point2d> polygon = contourVertices2d(ordered, *plane);
    if (polygon.size() < 3) {
        return 0;
    }

    double sMin = std::numeric_limits<double>::max();
    double sMax = -std::numeric_limits<double>::max();
    double thetaSin = 0.0;
    double thetaCos = 0.0;
    for (const EdgeCandidate& candidate : ordered) {
        for (const gp_Pnt& endpoint : {candidate.start, candidate.end}) {
            for (double t : {0.0, input.intent.depthMm}) {
                gp_Pnt p = endpoint;
                p.Translate(gp_Vec(input.intent.direction).Multiplied(t));
                const std::optional<double> s = input.centerline.projectPointToS(p);
                if (s) {
                    sMin = std::min(sMin, *s);
                    sMax = std::max(sMax, *s);
                    const std::optional<TubeFrame> frame = input.centerline.frameAt(*s);
                    if (frame) {
                        const gp_Vec v(frame->origin, p);
                        const double n = v.Dot(gp_Vec(frame->normal));
                        const double b = v.Dot(gp_Vec(frame->binormal));
                        const double theta = std::atan2(b, n);
                        thetaSin += std::sin(theta);
                        thetaCos += std::cos(theta);
                    }
                }
            }
        }
    }
    if (!std::isfinite(sMin) || !std::isfinite(sMax)) {
        return 0;
    }
    const double thetaCenter = std::atan2(thetaSin, thetaCos);
    const double sMargin = input.outerRadiusMm * 1.25;
    sMin = std::max(0.0, sMin - sMargin);
    sMax = std::min(input.developedLengthMm, sMax + sMargin);
    const double thetaMargin = 1.4;
    const double thetaMin = thetaCenter - thetaMargin;
    const double thetaMax = thetaCenter + thetaMargin;

    const int sSteps = std::max(72, input.sampleCount / 3);
    const int thetaSteps = 96;
    std::vector<bool> inside(static_cast<size_t>((sSteps + 1) * (thetaSteps + 1)), false);
    auto idx = [&](int is, int it) {
        return static_cast<size_t>(is * (thetaSteps + 1) + it);
    };
    auto makePoint = [&](int is, int it) {
        MaterialPoint p;
        p.sMm = sMin + (sMax - sMin) * static_cast<double>(is) / static_cast<double>(sSteps);
        p.thetaRad = normalizeTheta(thetaMin + (thetaMax - thetaMin) * static_cast<double>(it) / static_cast<double>(thetaSteps));
        p.radiusMm = input.outerRadiusMm;
        return p;
    };
    for (int is = 0; is <= sSteps; ++is) {
        for (int it = 0; it <= thetaSteps; ++it) {
            inside[idx(is, it)] = odMaterialPointInsideCutVolume(
                makePoint(is, it),
                input.centerline,
                *plane,
                polygon,
                input.intent.direction,
                input.intent.depthMm,
                input.outerRadiusMm);
        }
    }

    int added = 0;
    auto addMidpoint = [&](const MaterialPoint& a, const MaterialPoint& b) {
        MaterialPoint p;
        p.sMm = 0.5 * (a.sMm + b.sMm);
        double thetaB = b.thetaRad;
        while (thetaB - a.thetaRad > kPi) {
            thetaB -= kTwoPi;
        }
        while (thetaB - a.thetaRad < -kPi) {
            thetaB += kTwoPi;
        }
        p.thetaRad = normalizeTheta(0.5 * (a.thetaRad + thetaB));
        p.radiusMm = input.outerRadiusMm;
        if (appendMaterialPoint(loop, p, mapper, input.outerRadiusMm, input.developedLengthMm)) {
            ++added;
        }
    };

    for (int is = 0; is < sSteps; ++is) {
        for (int it = 0; it < thetaSteps; ++it) {
            const bool c00 = inside[idx(is, it)];
            const bool c10 = inside[idx(is + 1, it)];
            const bool c11 = inside[idx(is + 1, it + 1)];
            const bool c01 = inside[idx(is, it + 1)];
            if (c00 == c10 && c10 == c11 && c11 == c01) {
                continue;
            }
            const MaterialPoint p00 = makePoint(is, it);
            const MaterialPoint p10 = makePoint(is + 1, it);
            const MaterialPoint p11 = makePoint(is + 1, it + 1);
            const MaterialPoint p01 = makePoint(is, it + 1);
            if (c00 != c10) {
                addMidpoint(p00, p10);
            }
            if (c10 != c11) {
                addMidpoint(p10, p11);
            }
            if (c11 != c01) {
                addMidpoint(p11, p01);
            }
            if (c01 != c00) {
                addMidpoint(p01, p00);
            }
        }
    }
    return added;
}

bool appendStraightCylinderPoint(MaterialNotchLoop& loop,
                                 const gp_Pnt& point,
                                 double radiusMm,
                                 double developedLengthMm) {
    const double radius = std::sqrt(point.Y() * point.Y() + point.Z() * point.Z());
    if (std::abs(radius - radiusMm) > kRadiusToleranceMm ||
        point.X() < -kRadiusToleranceMm ||
        point.X() > developedLengthMm + kRadiusToleranceMm) {
        return false;
    }

    MaterialPoint mp;
    mp.sMm = std::max(0.0, std::min(developedLengthMm, point.X()));
    mp.thetaRad = normalizeTheta(std::atan2(point.Z(), point.Y()));
    mp.radiusMm = radius;

    if (!loop.materialPoints.empty()) {
        const MaterialPoint& prev = loop.materialPoints.back();
        const double ds = prev.sMm - mp.sMm;
        const double dt = (prev.thetaRad - mp.thetaRad) * radiusMm;
        if (std::sqrt(ds * ds + dt * dt) <= 1.0e-4) {
            return true;
        }
    }

    loop.materialPoints.push_back(mp);
    loop.straightPreviewPoints.push_back(
        gp_Pnt(mp.sMm, radiusMm * std::cos(mp.thetaRad), radiusMm * std::sin(mp.thetaRad)));
    return true;
}

CutterContourSectionResult buildStraightCylinderFallback(const CutterContourSectionInput& input) {
    CutterContourSectionResult fallback;
    fallback.outerLoop.id = input.sourceFeature + QStringLiteral("_cutExtrude_od_section");
    fallback.outerLoop.sourceFeature = input.sourceFeature;
    fallback.outerLoop.role = NotchLoopRole::Outer;

    const int samplesPerEdge = std::max(8, input.sampleCount / 16);
    for (const TubeCutterContour& contour : input.intent.contours) {
        std::vector<EdgeCandidate> candidates;
        for (const TubeCutterSegment& segment : contour.segments) {
            appendCandidates(segment, candidates);
        }
        std::vector<EdgeCandidate> ordered = makeOrderedCandidates(std::move(candidates));
        if (ordered.empty()) {
            continue;
        }

        const double effectiveDepth = input.intent.endCondition.trimmed() == QStringLiteral("0")
            ? input.intent.depthMm
            : std::max(input.intent.depthMm, input.outerRadiusMm * 4.0);
        for (const EdgeCandidate& candidate : ordered) {
            ++fallback.sectionEdgeCount;
            for (const gp_Pnt& contourPoint : sampleEdge(candidate.edge, samplesPerEdge)) {
                const std::optional<gp_Pnt> odPoint = projectAlongCutDirectionToStraightCylinder(
                    contourPoint,
                    input.intent.direction,
                    effectiveDepth,
                    input.outerRadiusMm);
                if (!odPoint ||
                    !appendStraightCylinderPoint(fallback.outerLoop, *odPoint, input.outerRadiusMm, input.developedLengthMm)) {
                    ++fallback.mappingFailureCount;
                }
            }
        }
    }

    fallback.mappedPointCount = static_cast<int>(fallback.outerLoop.materialPoints.size());
    fallback.outerLoop.mappingFailureCount = fallback.mappingFailureCount;
    if (fallback.outerLoop.materialPoints.size() > 1 &&
        materialPointsClose(fallback.outerLoop.materialPoints.front(), fallback.outerLoop.materialPoints.back(), input.outerRadiusMm)) {
        fallback.outerLoop.materialPoints.pop_back();
        if (!fallback.outerLoop.straightPreviewPoints.empty()) {
            fallback.outerLoop.straightPreviewPoints.pop_back();
        }
        fallback.mappedPointCount = static_cast<int>(fallback.outerLoop.materialPoints.size());
    }
    if (fallback.outerLoop.materialPoints.size() < 3) {
        fallback.warnings << QStringLiteral("Straight-cylinder fallback mapped fewer than three OD points for %1.")
            .arg(input.sourceFeature);
        return fallback;
    }

    std::reverse(fallback.outerLoop.materialPoints.begin(), fallback.outerLoop.materialPoints.end());
    std::reverse(fallback.outerLoop.straightPreviewPoints.begin(), fallback.outerLoop.straightPreviewPoints.end());
    updateLoopBounds(fallback.outerLoop);
    fallback.warnings << QStringLiteral(
        "Bent cut-contour projection failed for %1; used straight-cylinder cutter projection fallback.")
        .arg(input.sourceFeature);
    fallback.success = true;
    return fallback;
}

} // namespace

CutterContourSectionResult CutterContourSectionBuilder::build(const CutterContourSectionInput& input) const {
    CutterContourSectionResult result;
    result.outerLoop.id = input.sourceFeature + QStringLiteral("_cutExtrude_od_section");
    result.outerLoop.sourceFeature = input.sourceFeature;
    result.outerLoop.role = NotchLoopRole::Outer;

    if (!validNumber(input.outerRadiusMm) || input.outerRadiusMm <= 0.0 ||
        !validNumber(input.developedLengthMm) || input.developedLengthMm <= 0.0) {
        result.warnings << QStringLiteral("Cutter contour section received invalid tube dimensions.");
        return result;
    }

    if (input.intent.contours.empty()) {
        result.warnings << QStringLiteral("Cutter contour section has no contours for %1.").arg(input.sourceFeature);
        return result;
    }

    const int samplesPerEdge = std::max(8, input.sampleCount / 16);
    const TubeMaterialMapper mapper(input.centerline);
    bool usedCutVolumeFootprint = false;
    for (const TubeCutterContour& contour : input.intent.contours) {
        std::vector<EdgeCandidate> candidates;
        for (const TubeCutterSegment& segment : contour.segments) {
            appendCandidates(segment, candidates);
        }
        std::vector<EdgeCandidate> ordered = makeOrderedCandidates(std::move(candidates));
        if (ordered.empty()) {
            result.warnings << QStringLiteral("Cutter contour wire build failed for %1.").arg(input.sourceFeature);
            continue;
        }
        const double effectiveDepth = input.intent.endCondition.trimmed() == QStringLiteral("0")
            ? input.intent.depthMm
            : std::max(input.intent.depthMm, input.outerRadiusMm * 4.0);
        for (const EdgeCandidate& candidate : ordered) {
            ++result.sectionEdgeCount;
            for (const gp_Pnt& contourPoint : sampleEdge(candidate.edge, samplesPerEdge)) {
                const std::optional<gp_Pnt> odPoint = projectAlongCutDirectionToTubeOd(
                    contourPoint,
                    input.intent.direction,
                    effectiveDepth,
                    input.outerRadiusMm,
                    input.centerline);
                const std::optional<MaterialPoint> materialPoint = odPoint
                    ? mapper.bentPointToMaterial(*odPoint)
                    : std::nullopt;
                if (!materialPoint ||
                    !appendMaterialPoint(result.outerLoop, *materialPoint, mapper, input.outerRadiusMm, input.developedLengthMm)) {
                    ++result.mappingFailureCount;
                }
            }
        }
        const int capPointCount = appendCutVolumeDomainFootprint(
            result.outerLoop,
            input,
            contour,
            ordered,
            mapper);
        usedCutVolumeFootprint = usedCutVolumeFootprint || capPointCount > 0;
    }

    result.mappedPointCount = static_cast<int>(result.outerLoop.materialPoints.size());
    result.outerLoop.mappingFailureCount = result.mappingFailureCount;
    if (result.outerLoop.materialPoints.size() > 1 &&
        materialPointsClose(result.outerLoop.materialPoints.front(), result.outerLoop.materialPoints.back(), input.outerRadiusMm)) {
        result.outerLoop.materialPoints.pop_back();
        if (!result.outerLoop.straightPreviewPoints.empty()) {
            result.outerLoop.straightPreviewPoints.pop_back();
        }
        result.mappedPointCount = static_cast<int>(result.outerLoop.materialPoints.size());
    }
    if (result.outerLoop.materialPoints.size() < 3) {
        CutterContourSectionResult fallback = buildStraightCylinderFallback(input);
        if (fallback.success) {
            fallback.warnings = result.warnings + fallback.warnings;
            return fallback;
        }
        result.warnings += fallback.warnings;
        result.warnings << QStringLiteral("Cutter contour section mapped fewer than three OD points for %1.").arg(input.sourceFeature);
        return result;
    }

    if (usedCutVolumeFootprint) {
        sortClosedLoopByDevelopedHull(result.outerLoop, mapper, input.outerRadiusMm);
    } else {
        std::reverse(result.outerLoop.materialPoints.begin(), result.outerLoop.materialPoints.end());
        std::reverse(result.outerLoop.straightPreviewPoints.begin(), result.outerLoop.straightPreviewPoints.end());
    }
    updateLoopBounds(result.outerLoop);
    result.success = true;
    return result;
}

} // namespace TubeCAD::Export
