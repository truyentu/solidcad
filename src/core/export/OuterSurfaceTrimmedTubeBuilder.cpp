#include "OuterSurfaceTrimmedTubeBuilder.h"

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {

constexpr double kTwoPi = 2.0 * M_PI;

struct ParamPoint {
    double s=0.0;
    double theta=0.0;
};

struct SideHole {
    std::vector<ParamPoint> points;
    double thetaCenter=0.0;
};

double normalizeTheta(double theta) {
    while (theta < 0.0) {
        theta += kTwoPi;
    }
    while (theta >= kTwoPi) {
        theta -= kTwoPi;
    }
    return theta;
}

double unwrapNear(double theta, double reference) {
    double out = theta;
    while (out - reference > M_PI) {
        out -= kTwoPi;
    }
    while (out - reference < -M_PI) {
        out += kTwoPi;
    }
    return out;
}

gp_Pnt pointAt(double s, double theta, double radius) {
    return gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta));
}

std::vector<MaterialPoint> sortedLoop0To2Pi(const std::vector<MaterialPoint>& points) {
    std::vector<MaterialPoint> sorted = points;
    for (MaterialPoint& point : sorted) {
        point.thetaRad = normalizeTheta(point.thetaRad);
    }
    std::sort(sorted.begin(), sorted.end(), [](const MaterialPoint& a, const MaterialPoint& b) {
        return a.thetaRad < b.thetaRad;
    });
    return sorted;
}

double interpolateSAtTheta(const std::vector<MaterialPoint>& sorted, double theta, double fallbackS) {
    if (sorted.empty()) {
        return fallbackS;
    }
    if (sorted.size() == 1) {
        return sorted.front().sMm;
    }

    const double t0 = normalizeTheta(theta);
    for (size_t i = 0; i + 1 < sorted.size(); ++i) {
        const double a = sorted[i].thetaRad;
        const double b = sorted[i + 1].thetaRad;
        if (t0 >= a && t0 <= b) {
            const double f = (b - a) <= kDistanceToleranceMm ? 0.0 : (t0 - a) / (b - a);
            return sorted[i].sMm + (sorted[i + 1].sMm - sorted[i].sMm) * f;
        }
    }

    const MaterialPoint& last = sorted.back();
    const MaterialPoint& first = sorted.front();
    const double wrappedEnd = first.thetaRad + kTwoPi;
    const double wrappedTheta = t0 < last.thetaRad ? t0 + kTwoPi : t0;
    const double f = (wrappedEnd - last.thetaRad) <= kDistanceToleranceMm
        ? 0.0
        : (wrappedTheta - last.thetaRad) / (wrappedEnd - last.thetaRad);
    return last.sMm + (first.sMm - last.sMm) * f;
}

TopoDS_Face makeTriangleFace(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c) {
    BRepBuilderAPI_MakePolygon polygon;
    polygon.Add(a);
    polygon.Add(b);
    polygon.Add(c);
    polygon.Close();
    if (!polygon.IsDone()) {
        return TopoDS_Face();
    }
    BRepBuilderAPI_MakeFace faceMaker(polygon.Wire());
    return faceMaker.IsDone() ? faceMaker.Face() : TopoDS_Face();
}

bool addTriangle(BRepBuilderAPI_Sewing& sewing,
                 const gp_Pnt& a,
                 const gp_Pnt& b,
                 const gp_Pnt& c,
                 int& faceCount) {
    const TopoDS_Face face = makeTriangleFace(a, b, c);
    if (face.IsNull()) {
        return false;
    }
    sewing.Add(face);
    ++faceCount;
    return true;
}

bool addQuad(BRepBuilderAPI_Sewing& sewing,
             const gp_Pnt& a,
             const gp_Pnt& b,
             const gp_Pnt& c,
             const gp_Pnt& d,
             int& faceCount) {
    return addTriangle(sewing, a, b, c, faceCount) &&
           addTriangle(sewing, a, c, d, faceCount);
}

SideHole makeSideHole(const OuterSurfaceLaserPathStats& path) {
    SideHole hole;
    if (path.developedPoints.empty()) {
        return hole;
    }

    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : path.developedPoints) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    hole.thetaCenter = std::atan2(sinSum, cosSum);
    hole.points.reserve(path.developedPoints.size());
    for (const MaterialPoint& point : path.developedPoints) {
        hole.points.push_back({point.sMm, unwrapNear(point.thetaRad, hole.thetaCenter)});
    }
    return hole;
}

std::optional<std::pair<double, double>> sIntervalAtTheta(const SideHole& hole, double theta) {
    if (hole.points.size() < 3) {
        return std::nullopt;
    }

    const double unwrappedTheta = unwrapNear(theta, hole.thetaCenter);
    std::vector<double> intersections;
    intersections.reserve(4);
    for (size_t i = 0, j = hole.points.size() - 1; i < hole.points.size(); j = i++) {
        const ParamPoint& a = hole.points[j];
        const ParamPoint& b = hole.points[i];
        const bool crosses = (a.theta <= unwrappedTheta && b.theta > unwrappedTheta) ||
                             (b.theta <= unwrappedTheta && a.theta > unwrappedTheta);
        if (!crosses || std::abs(b.theta - a.theta) <= kDistanceToleranceMm) {
            continue;
        }
        const double f = (unwrappedTheta - a.theta) / (b.theta - a.theta);
        intersections.push_back(a.s + (b.s - a.s) * f);
    }
    if (intersections.size() < 2) {
        return std::nullopt;
    }
    std::sort(intersections.begin(), intersections.end());
    return std::make_pair(intersections.front(), intersections.back());
}

void addThetaStop(std::vector<double>& stops, double theta) {
    const double t = normalizeTheta(theta);
    if (t > kDistanceToleranceMm && t < kTwoPi - kDistanceToleranceMm) {
        stops.push_back(t);
    }
}

void addLaserPathThetaStops(std::vector<double>& stops, const OuterSurfaceLaserPathStats& path) {
    for (const MaterialPoint& point : path.developedPoints) {
        addThetaStop(stops, point.thetaRad);
    }
}

std::vector<double> buildThetaStops(const OuterSurfaceTrimmedTubeInput& input) {
    const int thetaCount = std::max(48, input.thetaSampleCount);
    std::vector<double> stops;
    stops.reserve(static_cast<size_t>(thetaCount + 2 +
        (input.startCope ? input.startCope->developedPoints.size() : 0) +
        (input.endCope ? input.endCope->developedPoints.size() : 0)));
    stops.push_back(0.0);
    stops.push_back(kTwoPi);
    for (int i = 1; i < thetaCount; ++i) {
        stops.push_back(kTwoPi * static_cast<double>(i) / static_cast<double>(thetaCount));
    }
    if (input.startCope) {
        addLaserPathThetaStops(stops, *input.startCope);
    }
    if (input.endCope) {
        addLaserPathThetaStops(stops, *input.endCope);
    }
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        addLaserPathThetaStops(stops, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.startOpenSlots) {
        addLaserPathThetaStops(stops, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.endOpenSlots) {
        addLaserPathThetaStops(stops, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.throughSlots) {
        addLaserPathThetaStops(stops, path);
    }

    std::sort(stops.begin(), stops.end());
    std::vector<double> uniqueStops;
    uniqueStops.reserve(stops.size());
    for (const double stop : stops) {
        if (uniqueStops.empty() || std::abs(stop - uniqueStops.back()) > 1.0e-5) {
            uniqueStops.push_back(stop);
        }
    }
    if (uniqueStops.front() > 0.0) {
        uniqueStops.insert(uniqueStops.begin(), 0.0);
    }
    if (std::abs(uniqueStops.back() - kTwoPi) > 1.0e-5) {
        uniqueStops.push_back(kTwoPi);
    } else {
        uniqueStops.back() = kTwoPi;
    }
    return uniqueStops;
}

double clampToSpan(double value, double startS, double endS) {
    return std::clamp(value, std::min(startS, endS), std::max(startS, endS));
}

} // namespace

OuterSurfaceTrimmedTubeResult OuterSurfaceTrimmedTubeBuilder::build(const OuterSurfaceTrimmedTubeInput& input) const {
    OuterSurfaceTrimmedTubeResult result;
    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0 ||
        !std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Invalid dimensions for outer-surface trimmed tube.");
        return result;
    }

    const std::vector<MaterialPoint> startCope = input.startCope
        ? sortedLoop0To2Pi(input.startCope->developedPoints)
        : std::vector<MaterialPoint>{};
    const std::vector<MaterialPoint> endCope = input.endCope
        ? sortedLoop0To2Pi(input.endCope->developedPoints)
        : std::vector<MaterialPoint>{};

    std::vector<SideHole> sideHoles;
    sideHoles.reserve(input.sideNotches.size() +
        input.startOpenSlots.size() +
        input.endOpenSlots.size() +
        input.throughSlots.size());
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        sideHoles.push_back(makeSideHole(path));
    }
    for (const OuterSurfaceLaserPathStats& path : input.startOpenSlots) {
        sideHoles.push_back(makeSideHole(path));
    }
    for (const OuterSurfaceLaserPathStats& path : input.endOpenSlots) {
        sideHoles.push_back(makeSideHole(path));
    }
    for (const OuterSurfaceLaserPathStats& path : input.throughSlots) {
        sideHoles.push_back(makeSideHole(path));
    }

    const std::vector<double> thetaStops = buildThetaStops(input);
    BRepBuilderAPI_Sewing sewing(kDistanceToleranceMm);
    bool failed = false;
    int faceCount = 0;

    auto startS = [&](double theta) {
        return interpolateSAtTheta(startCope, theta, 0.0);
    };
    auto endS = [&](double theta) {
        return interpolateSAtTheta(endCope, theta, input.developedLengthMm);
    };
    auto addSurfaceSpan = [&](double ta, double tb, double sa0, double sb0, double sa1, double sb1) {
        if (sa1 - sa0 <= kDistanceToleranceMm && sb1 - sb0 <= kDistanceToleranceMm) {
            return;
        }
        failed = failed || !addQuad(
            sewing,
            pointAt(sa0, ta, input.outerRadiusMm),
            pointAt(sb0, tb, input.outerRadiusMm),
            pointAt(sb1, tb, input.outerRadiusMm),
            pointAt(sa1, ta, input.outerRadiusMm),
            faceCount);
    };

    for (size_t i = 0; i + 1 < thetaStops.size(); ++i) {
        const double ta = thetaStops[i];
        const double tb = thetaStops[i + 1];
        if (tb - ta <= 1.0e-7) {
            continue;
        }
        const double tc = 0.5 * (ta + tb);

        const double startA = startS(ta);
        const double startB = startS(tb);
        const double endA = endS(ta);
        const double endB = endS(tb);

        const SideHole* activeHole = nullptr;
        std::optional<std::pair<double, double>> activeInterval;
        for (const SideHole& hole : sideHoles) {
            activeInterval = sIntervalAtTheta(hole, tc);
            if (activeInterval) {
                activeHole = &hole;
                break;
            }
        }

        if (!activeHole) {
            addSurfaceSpan(ta, tb, startA, startB, endA, endB);
            continue;
        }

        std::optional<std::pair<double, double>> intervalA = sIntervalAtTheta(*activeHole, ta);
        std::optional<std::pair<double, double>> intervalB = sIntervalAtTheta(*activeHole, tb);
        if (!intervalA) {
            intervalA = activeInterval;
        }
        if (!intervalB) {
            intervalB = activeInterval;
        }
        if (!intervalA || !intervalB) {
            addSurfaceSpan(ta, tb, startA, startB, endA, endB);
            continue;
        }

        const double h0A = clampToSpan(intervalA->first, startA, endA);
        const double h0B = clampToSpan(intervalB->first, startB, endB);
        const double h1A = clampToSpan(intervalA->second, startA, endA);
        const double h1B = clampToSpan(intervalB->second, startB, endB);
        addSurfaceSpan(ta, tb, startA, startB, h0A, h0B);
        addSurfaceSpan(ta, tb, h1A, h1B, endA, endB);
    }

    result.faceCount = faceCount;
    if (failed || faceCount == 0) {
        result.warnings << QStringLiteral("Failed to build outer-surface trimmed tube faces.");
        return result;
    }

    sewing.Perform();
    result.shape = sewing.SewedShape();
    if (result.shape.IsNull()) {
        result.warnings << QStringLiteral("Failed to sew outer-surface trimmed tube.");
    }
    return result;
}

} // namespace TubeCAD::Export
