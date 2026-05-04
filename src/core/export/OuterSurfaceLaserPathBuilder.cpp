#include "OuterSurfaceLaserPathBuilder.h"

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {
constexpr double kTwoPi = 2.0 * M_PI;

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

MaterialPoint catmullRom(const MaterialPoint& p0,
                         const MaterialPoint& p1,
                         const MaterialPoint& p2,
                         const MaterialPoint& p3,
                         double t,
                         double radius) {
    const double t2 = t * t;
    const double t3 = t2 * t;
    auto blend = [&](double a, double b, double c, double d) {
        return 0.5 * ((2.0 * b) + (-a + c) * t +
                      (2.0 * a - 5.0 * b + 4.0 * c - d) * t2 +
                      (-a + 3.0 * b - 3.0 * c + d) * t3);
    };
    return {blend(p0.sMm, p1.sMm, p2.sMm, p3.sMm),
            blend(p0.thetaRad, p1.thetaRad, p2.thetaRad, p3.thetaRad),
            radius};
}

gp_Pnt straightPointAt(const MaterialPoint& p, double radius) {
    return gp_Pnt(p.sMm, radius * std::cos(p.thetaRad), radius * std::sin(p.thetaRad));
}

double developedDistance(const MaterialPoint& a, const MaterialPoint& b, double radius) {
    const double ds = b.sMm - a.sMm;
    const double dtheta = b.thetaRad - a.thetaRad;
    return std::sqrt(ds * ds + (radius * dtheta) * (radius * dtheta));
}

double clampIfFinite(double value, double low, double high) {
    if (!std::isfinite(value)) {
        return low;
    }
    return std::max(low, std::min(high, value));
}

} // namespace

OuterSurfaceLaserPathResult OuterSurfaceLaserPathBuilder::build(const OuterSurfaceLaserPathInput& input) const {
    OuterSurfaceLaserPathResult result;
    result.path.id = input.id;
    result.path.usesOuterSurfaceOnly = true;
    result.path.isClosed = input.closed;
    result.path.ignoredInnerLoop = true;
    result.path.sourcePointCount = static_cast<int>(input.outerLoop.materialPoints.size());
    if (input.outerLoop.materialPoints.size() < 3) {
        result.warnings << QStringLiteral("Outer-surface laser path needs at least three outer material points.");
        return result;
    }
    if (!std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Outer-surface laser path has invalid outer radius.");
        return result;
    }

    std::vector<MaterialPoint> points = input.outerLoop.materialPoints;
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& p : points) {
        sinSum += std::sin(p.thetaRad);
        cosSum += std::cos(p.thetaRad);
    }
    const double thetaRef = std::atan2(sinSum, cosSum);
    double previousTheta = thetaRef;
    for (MaterialPoint& p : points) {
        p.thetaRad = unwrapNear(p.thetaRad, previousTheta);
        p.radiusMm = input.outerRadiusMm;
        previousTheta = p.thetaRad;
    }

    const int n = static_cast<int>(points.size());
    const int segmentCount = input.closed ? n : n - 1;
    const int sampleCount = std::max(input.sampleCount, input.closed ? n : n * 2);
    const bool linearClosedPolygonSampling = input.closed && n <= 20;
    result.path.developedPoints.reserve(static_cast<size_t>(sampleCount));
    result.path.straightPoints.reserve(static_cast<size_t>(sampleCount));
    auto clampIndex = [n](int index) {
        return std::max(0, std::min(n - 1, index));
    };
    for (int i = 0; i < sampleCount; ++i) {
        const double denom = input.closed
            ? static_cast<double>(sampleCount)
            : static_cast<double>(sampleCount - 1);
        const double u = input.closed
            ? static_cast<double>(i) * static_cast<double>(n) / static_cast<double>(sampleCount)
            : static_cast<double>(i) * static_cast<double>(segmentCount) / denom;
        const double baseIndex = std::floor(u);
        const int i1 = input.closed
            ? static_cast<int>(baseIndex) % n
            : std::min(static_cast<int>(baseIndex), n - 2);
        const double t = (!input.closed && u >= static_cast<double>(segmentCount))
            ? 1.0
            : u - baseIndex;
        const int i0 = input.closed ? (i1 - 1 + n) % n : clampIndex(i1 - 1);
        const int i2 = input.closed ? (i1 + 1) % n : clampIndex(i1 + 1);
        const int i3 = input.closed ? (i1 + 2) % n : clampIndex(i1 + 2);
        MaterialPoint p0 = points[i0];
        MaterialPoint p1 = points[i1];
        MaterialPoint p2 = points[i2];
        MaterialPoint p3 = points[i3];
        p0.thetaRad = unwrapNear(p0.thetaRad, p1.thetaRad);
        p2.thetaRad = unwrapNear(p2.thetaRad, p1.thetaRad);
        p3.thetaRad = unwrapNear(p3.thetaRad, p2.thetaRad);
        MaterialPoint sampled = linearClosedPolygonSampling
            ? MaterialPoint{
                p1.sMm + (p2.sMm - p1.sMm) * t,
                p1.thetaRad + (p2.thetaRad - p1.thetaRad) * t,
                input.outerRadiusMm}
            : catmullRom(p0, p1, p2, p3, t, input.outerRadiusMm);
        if (!input.closed) {
            const double sLow = std::min(p1.sMm, p2.sMm);
            const double sHigh = std::max(p1.sMm, p2.sMm);
            const double thetaLow = std::min(p1.thetaRad, p2.thetaRad);
            const double thetaHigh = std::max(p1.thetaRad, p2.thetaRad);
            sampled.sMm = clampIfFinite(sampled.sMm, sLow, sHigh);
            sampled.thetaRad = clampIfFinite(sampled.thetaRad, thetaLow, thetaHigh);
            if (std::isfinite(input.developedLengthMm) && input.developedLengthMm > 0.0) {
                sampled.sMm = clampIfFinite(sampled.sMm, 0.0, input.developedLengthMm);
            }
        }
        result.path.developedPoints.push_back(sampled);
        result.path.straightPoints.push_back(straightPointAt(sampled, input.outerRadiusMm));
    }

    if (!result.path.developedPoints.empty()) {
        result.path.sMinMm = std::numeric_limits<double>::max();
        result.path.sMaxMm = -std::numeric_limits<double>::max();
        result.path.thetaMinRad = std::numeric_limits<double>::max();
        result.path.thetaMaxRad = -std::numeric_limits<double>::max();
        for (const MaterialPoint& p : result.path.developedPoints) {
            result.path.sMinMm = std::min(result.path.sMinMm, p.sMm);
            result.path.sMaxMm = std::max(result.path.sMaxMm, p.sMm);
            result.path.thetaMinRad = std::min(result.path.thetaMinRad, p.thetaRad);
            result.path.thetaMaxRad = std::max(result.path.thetaMaxRad, p.thetaRad);
        }
    }

    double maxSegment = 0.0;
    for (size_t i = 0; i < result.path.developedPoints.size(); ++i) {
        const size_t j = (i + 1) % result.path.developedPoints.size();
        if (!input.closed && j == 0) {
            break;
        }
        MaterialPoint b = result.path.developedPoints[j];
        b.thetaRad = unwrapNear(b.thetaRad, result.path.developedPoints[i].thetaRad);
        maxSegment = std::max(maxSegment, developedDistance(result.path.developedPoints[i], b, input.outerRadiusMm));
    }
    result.path.sampledPointCount = static_cast<int>(result.path.developedPoints.size());
    result.path.maxSegmentLengthMm = maxSegment;
    result.path.developedLengthMm = input.developedLengthMm;
    return result;
}

} // namespace TubeCAD::Export
