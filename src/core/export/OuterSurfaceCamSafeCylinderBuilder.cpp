#include "OuterSurfaceCamSafeCylinderBuilder.h"

#include <BRep_Tool.hxx>
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Surface.hxx>
#include <Precision.hxx>
#include <Standard_TypeDef.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {
constexpr double kTwoPi = 2.0 * M_PI;
constexpr double kEndTouchToleranceMm = 2.0;
constexpr double kUvPointTolerance = 1.0e-7;
constexpr double kMaxSideHoleSegmentMm = 2.5;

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

double circularMeanTheta(const std::vector<MaterialPoint>& points) {
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : points) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    return normalizeTheta(std::atan2(sinSum, cosSum));
}

void collectPathThetas(std::vector<double>& thetas, const OuterSurfaceLaserPathStats& path) {
    for (const MaterialPoint& point : path.developedPoints) {
        if (std::isfinite(point.thetaRad)) {
            thetas.push_back(normalizeTheta(point.thetaRad));
        }
    }
}

double largestGapSeamOffset(const std::vector<double>& rawThetas) {
    if (rawThetas.size() < 2) {
        return 0.0;
    }

    std::vector<double> thetas = rawThetas;
    std::sort(thetas.begin(), thetas.end());
    thetas.erase(std::unique(thetas.begin(), thetas.end(), [](double a, double b) {
        return std::abs(a - b) <= 1.0e-6;
    }), thetas.end());
    if (thetas.size() < 2) {
        return normalizeTheta(thetas.front() + M_PI);
    }

    double bestGap = -1.0;
    double bestStart = thetas.back();
    double bestEnd = thetas.front() + kTwoPi;
    for (size_t i = 0; i < thetas.size(); ++i) {
        const double a = thetas[i];
        const double b = (i + 1 < thetas.size()) ? thetas[i + 1] : thetas.front() + kTwoPi;
        const double gap = b - a;
        if (gap > bestGap) {
            bestGap = gap;
            bestStart = a;
            bestEnd = b;
        }
    }
    return normalizeTheta(0.5 * (bestStart + bestEnd));
}

std::optional<double> orderedOpenPathSeamOffset(const OuterSurfaceLaserPathStats& path) {
    if (path.developedPoints.size() < 2 || !std::isfinite(path.developedPoints.front().thetaRad)) {
        return std::nullopt;
    }

    double previous = path.developedPoints.front().thetaRad;
    double uMin = previous;
    double uMax = previous;
    for (size_t i = 1; i < path.developedPoints.size(); ++i) {
        if (!std::isfinite(path.developedPoints[i].thetaRad)) {
            continue;
        }
        const double unwrapped = unwrapNear(path.developedPoints[i].thetaRad, previous);
        previous = unwrapped;
        uMin = std::min(uMin, unwrapped);
        uMax = std::max(uMax, unwrapped);
    }
    if (uMax - uMin >= kTwoPi - 1.0e-5) {
        return std::nullopt;
    }

    // Put the periodic seam in the complement of the ordered open-chain span.
    return normalizeTheta(0.5 * (uMin + uMax + kTwoPi));
}

double chooseSeamOffset(const OuterSurfaceCamSafeCylinderInput& input) {
    if (input.startOpenSlots.size() + input.endOpenSlots.size() == 1 &&
        input.throughSlots.empty()) {
        const OuterSurfaceLaserPathStats& path = input.startOpenSlots.empty()
            ? input.endOpenSlots.front()
            : input.startOpenSlots.front();
        if (const std::optional<double> seam = orderedOpenPathSeamOffset(path)) {
            return *seam;
        }
    }

    std::vector<double> openSlotThetas;
    for (const OuterSurfaceLaserPathStats& path : input.startOpenSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.endOpenSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.throughSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    if (!openSlotThetas.empty()) {
        return largestGapSeamOffset(openSlotThetas);
    }

    std::vector<double> sideThetas;
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        collectPathThetas(sideThetas, path);
    }
    if (!sideThetas.empty()) {
        return largestGapSeamOffset(sideThetas);
    }

    return 0.0;
}

double chooseAllPathSeamOffset(const OuterSurfaceCamSafeCylinderInput& input) {
    std::vector<double> thetas;
    for (const OuterSurfaceLaserPathStats& path : input.startOpenSlots) {
        collectPathThetas(thetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.endOpenSlots) {
        collectPathThetas(thetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.throughSlots) {
        collectPathThetas(thetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        collectPathThetas(thetas, path);
    }
    return thetas.empty() ? 0.0 : largestGapSeamOffset(thetas);
}

double developedDistance(const MaterialPoint& a, const MaterialPoint& b, double radiusMm) {
    double dTheta = b.thetaRad - a.thetaRad;
    while (dTheta > M_PI) {
        dTheta -= kTwoPi;
    }
    while (dTheta < -M_PI) {
        dTheta += kTwoPi;
    }
    const double ds = b.sMm - a.sMm;
    return std::sqrt(ds * ds + radiusMm * radiusMm * dTheta * dTheta);
}

bool equivalentOpenSlots(const OuterSurfaceLaserPathStats& a,
                         const OuterSurfaceLaserPathStats& b,
                         double radiusMm) {
    if (a.developedPoints.size() < 2 || b.developedPoints.size() < 2) {
        return false;
    }

    const size_t sampleCount = std::min<size_t>(16, std::min(a.developedPoints.size(), b.developedPoints.size()));
    double directSum = 0.0;
    double reverseSum = 0.0;
    for (size_t i = 0; i < sampleCount; ++i) {
        const size_t ai = i * (a.developedPoints.size() - 1) / (sampleCount - 1);
        const size_t bi = i * (b.developedPoints.size() - 1) / (sampleCount - 1);
        const size_t bri = (sampleCount - 1 - i) * (b.developedPoints.size() - 1) / (sampleCount - 1);
        directSum += developedDistance(a.developedPoints[ai], b.developedPoints[bi], radiusMm);
        reverseSum += developedDistance(a.developedPoints[ai], b.developedPoints[bri], radiusMm);
    }

    const double averageDistance = std::min(directSum, reverseSum) / static_cast<double>(sampleCount);
    return averageDistance <= 1.0;
}

double nearestDevelopedDistance(const MaterialPoint& point,
                                const std::vector<MaterialPoint>& candidates,
                                double radiusMm) {
    double best = std::numeric_limits<double>::max();
    for (const MaterialPoint& candidate : candidates) {
        best = std::min(best, developedDistance(point, candidate, radiusMm));
    }
    return best;
}

bool equivalentSideNotches(const OuterSurfaceLaserPathStats& a,
                           const OuterSurfaceLaserPathStats& b,
                           double radiusMm) {
    if (a.developedPoints.size() < 4 || b.developedPoints.size() < 4) {
        return false;
    }

    auto sRange = [](const std::vector<MaterialPoint>& points) {
        std::pair<double, double> range{
            std::numeric_limits<double>::max(),
            -std::numeric_limits<double>::max()
        };
        for (const MaterialPoint& point : points) {
            if (!std::isfinite(point.sMm)) {
                continue;
            }
            range.first = std::min(range.first, point.sMm);
            range.second = std::max(range.second, point.sMm);
        }
        return range;
    };

    const auto aRange = sRange(a.developedPoints);
    const auto bRange = sRange(b.developedPoints);
    if (aRange.first > aRange.second || bRange.first > bRange.second ||
        std::abs(aRange.first - bRange.first) > 1.0 ||
        std::abs(aRange.second - bRange.second) > 1.0) {
        return false;
    }

    auto averageNearestDistance = [&](const std::vector<MaterialPoint>& source,
                                      const std::vector<MaterialPoint>& target) {
        const size_t sampleCount = std::min<size_t>(32, source.size());
        double sum = 0.0;
        for (size_t i = 0; i < sampleCount; ++i) {
            const size_t index = i * (source.size() - 1) / (sampleCount - 1);
            sum += nearestDevelopedDistance(source[index], target, radiusMm);
        }
        return sum / static_cast<double>(sampleCount);
    };

    // Closed loop start vertices can differ, so compare by nearest developed
    // distance instead of direct point order.
    const double forward = averageNearestDistance(a.developedPoints, b.developedPoints);
    const double reverse = averageNearestDistance(b.developedPoints, a.developedPoints);
    return std::max(forward, reverse) <= 0.5;
}

bool pointInsideOpenSlotUv(const MaterialPoint& point,
                           const OuterSurfaceLaserPathStats& openSlot,
                           double radiusMm,
                           double toleranceMm=1.0) {
    if (openSlot.developedPoints.size() < 3) {
        return false;
    }

    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& slotPoint : openSlot.developedPoints) {
        sinSum += std::sin(slotPoint.thetaRad);
        cosSum += std::cos(slotPoint.thetaRad);
    }
    const double thetaCenter = std::atan2(sinSum, cosSum);

    std::vector<std::pair<double, double>> polygon;
    polygon.reserve(openSlot.developedPoints.size() + 2);
    auto unwrapSlotTheta = [&](double theta) {
        while (theta - thetaCenter > M_PI) {
            theta -= kTwoPi;
        }
        while (theta - thetaCenter < -M_PI) {
            theta += kTwoPi;
        }
        return theta;
    };
    for (const MaterialPoint& slotPoint : openSlot.developedPoints) {
        polygon.emplace_back(slotPoint.sMm, unwrapSlotTheta(slotPoint.thetaRad) * radiusMm);
    }

    double theta = point.thetaRad;
    while (theta - thetaCenter > M_PI) {
        theta -= kTwoPi;
    }
    while (theta - thetaCenter < -M_PI) {
        theta += kTwoPi;
    }
    const double x = point.sMm;
    const double y = theta * radiusMm;

    bool inside = false;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const auto& a = polygon[i];
        const auto& b = polygon[j];
        const bool crosses = ((a.second > y) != (b.second > y)) &&
            (x < (b.first - a.first) * (y - a.second) / ((b.second - a.second) + 1.0e-30) + a.first);
        if (crosses) {
            inside = !inside;
        }
    }
    if (inside) {
        return true;
    }

    for (size_t i = 0; i < polygon.size(); ++i) {
        const auto& a = polygon[i];
        const auto& b = polygon[(i + 1) % polygon.size()];
        const double vx = b.first - a.first;
        const double vy = b.second - a.second;
        const double wx = x - a.first;
        const double wy = y - a.second;
        const double denom = vx * vx + vy * vy;
        const double t = denom <= 1.0e-12 ? 0.0 : std::max(0.0, std::min(1.0, (wx * vx + wy * vy) / denom));
        const double dx = x - (a.first + t * vx);
        const double dy = y - (a.second + t * vy);
        if (std::sqrt(dx * dx + dy * dy) <= toleranceMm) {
            return true;
        }
    }
    return false;
}

bool sideHoleIntersectsOpenSlots(const OuterSurfaceLaserPathStats& sideHole,
                                 const std::vector<OuterSurfaceLaserPathStats>& openSlots,
                                 double radiusMm) {
    if (sideHole.developedPoints.empty() || openSlots.empty()) {
        return false;
    }
    for (const OuterSurfaceLaserPathStats& openSlot : openSlots) {
        int insideCount = 0;
        for (const MaterialPoint& point : sideHole.developedPoints) {
            if (pointInsideOpenSlotUv(point, openSlot, radiusMm)) {
                ++insideCount;
            }
        }
        if (insideCount > 0) {
            return true;
        }
    }
    return false;
}

void deduplicateOpenSlots(std::vector<OuterSurfaceLaserPathStats>& openSlotList, double radiusMm) {
    std::vector<OuterSurfaceLaserPathStats> unique;
    for (const OuterSurfaceLaserPathStats& slot : openSlotList) {
        bool duplicate = false;
        for (const OuterSurfaceLaserPathStats& existing : unique) {
            if (equivalentOpenSlots(existing, slot, radiusMm)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            unique.push_back(slot);
        }
    }
    openSlotList = std::move(unique);
}

void deduplicateSideNotches(std::vector<OuterSurfaceLaserPathStats>& sideNotches, double radiusMm) {
    std::vector<OuterSurfaceLaserPathStats> unique;
    for (const OuterSurfaceLaserPathStats& sideNotch : sideNotches) {
        bool duplicate = false;
        for (const OuterSurfaceLaserPathStats& existing : unique) {
            if (equivalentSideNotches(existing, sideNotch, radiusMm)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            unique.push_back(sideNotch);
        }
    }
    sideNotches = std::move(unique);
}

bool hasTwoEndTouchClusters(const OuterSurfaceLaserPathStats& slot,
                            double endS,
                            double radiusMm) {
    std::vector<double> touches;
    touches.reserve(slot.developedPoints.size());
    for (const MaterialPoint& point : slot.developedPoints) {
        if (std::abs(point.sMm - endS) <= kEndTouchToleranceMm) {
            touches.push_back(normalizeTheta(point.thetaRad) * radiusMm);
        }
    }
    if (touches.size() < 2) {
        return false;
    }

    std::sort(touches.begin(), touches.end());
    int clusters = 1;
    for (size_t i = 1; i < touches.size(); ++i) {
        if (touches[i] - touches[i - 1] > 2.0) {
            ++clusters;
        }
    }
    const double circumference = kTwoPi * radiusMm;
    if (touches.front() + circumference - touches.back() <= 2.0 && clusters > 1) {
        --clusters;
    }
    return clusters >= 2;
}

OuterSurfaceCamSafeCylinderInput normalizedInput(const OuterSurfaceCamSafeCylinderInput& input) {
    OuterSurfaceCamSafeCylinderInput out = input;
    deduplicateOpenSlots(out.startOpenSlots, input.outerRadiusMm);
    deduplicateOpenSlots(out.endOpenSlots, input.outerRadiusMm);
    std::vector<OuterSurfaceLaserPathStats> sideNotches = out.sideNotches;
    std::vector<OuterSurfaceLaserPathStats> startOpenSlots;
    startOpenSlots.reserve(out.startOpenSlots.size());
    for (const OuterSurfaceLaserPathStats& slot : out.startOpenSlots) {
        if (!out.startCope || hasTwoEndTouchClusters(slot, 0.0, input.outerRadiusMm)) {
            startOpenSlots.push_back(slot);
        } else {
            sideNotches.push_back(slot);
        }
    }
    std::vector<OuterSurfaceLaserPathStats> endOpenSlots;
    endOpenSlots.reserve(out.endOpenSlots.size());
    for (const OuterSurfaceLaserPathStats& slot : out.endOpenSlots) {
        if (!out.endCope || hasTwoEndTouchClusters(slot, input.developedLengthMm, input.outerRadiusMm)) {
            endOpenSlots.push_back(slot);
        } else {
            sideNotches.push_back(slot);
        }
    }
    out.startOpenSlots = std::move(startOpenSlots);
    out.endOpenSlots = std::move(endOpenSlots);
    out.sideNotches = std::move(sideNotches);
    deduplicateSideNotches(out.sideNotches, input.outerRadiusMm);
    return out;
}

bool isCopeSingleValuedInTheta(const OuterSurfaceLaserPathStats& path,
                               double toleranceRad) {
    if (path.developedPoints.size() < 3) {
        return true;
    }

    double previous = path.developedPoints.front().thetaRad;
    int sign = 0;
    for (size_t i = 1; i < path.developedPoints.size(); ++i) {
        const double current = unwrapNear(path.developedPoints[i].thetaRad, previous);
        const double delta = current - previous;
        if (std::abs(delta) > toleranceRad) {
            const int currentSign = delta > 0.0 ? 1 : -1;
            if (sign != 0 && currentSign != sign) {
                return false;
            }
            sign = currentSign;
        }
        previous = current;
    }
    return true;
}

bool validateCopePaths(const OuterSurfaceCamSafeCylinderInput& input,
                       QStringList& warnings) {
    const double thetaTolerance = input.tolerances.clockingDeg * M_PI / 180.0;
    for (const auto& cope : {input.startCope, input.endCope}) {
        if (!cope.has_value() || isCopeSingleValuedInTheta(*cope, thetaTolerance)) {
            continue;
        }
        warnings << QStringLiteral(
            "Cope path %1 is not single-valued in theta; the CAM-safe builder "
            "sorts cope points by theta and would reshape this boundary. "
            "Classify as unsupported instead.")
            .arg(cope->id.isEmpty() ? QStringLiteral("(unnamed)") : cope->id);
        return false;
    }
    return true;
}

gp_Pnt2d uvPoint(const MaterialPoint& point, double seamOffset) {
    return gp_Pnt2d(normalizeTheta(point.thetaRad - seamOffset), point.sMm);
}

std::vector<gp_Pnt2d> seamSafeUvPath(const OuterSurfaceLaserPathStats& slot,
                                     double seamOffset,
                                     double developedLengthMm,
                                     double snapToleranceMm,
                                     QStringList& warnings,
                                     const QString& context) {
    std::vector<gp_Pnt2d> path;
    path.reserve(slot.developedPoints.size());
    double previousU = 0.0;
    bool hasPrevious = false;
    for (const MaterialPoint& point : slot.developedPoints) {
        gp_Pnt2d uv = uvPoint(point, seamOffset);
        if (hasPrevious) {
            double u = uv.X();
            while (u - previousU > M_PI) {
                u -= kTwoPi;
            }
            while (u - previousU < -M_PI) {
                u += kTwoPi;
            }
            uv.SetX(u);
        }
        if (uv.Y() < -snapToleranceMm ||
            uv.Y() > developedLengthMm + snapToleranceMm) {
            warnings << QStringLiteral(
                "%1 has an OD path point at s=%2 mm outside [0, %3] beyond the %4 mm "
                "snap tolerance; point left unresolved instead of clamped.")
                .arg(context)
                .arg(uv.Y(), 0, 'f', 4)
                .arg(developedLengthMm, 0, 'f', 4)
                .arg(snapToleranceMm, 0, 'f', 4);
            return {};
        }
        uv.SetY(std::max(0.0, std::min(developedLengthMm, uv.Y())));
        path.push_back(uv);
        previousU = uv.X();
        hasPrevious = true;
    }

    if (path.size() < 2) {
        warnings << QStringLiteral("%1 needs at least two OD path points.").arg(context);
        return {};
    }

    double uMin = std::numeric_limits<double>::max();
    double uMax = -std::numeric_limits<double>::max();
    for (const gp_Pnt2d& point : path) {
        uMin = std::min(uMin, point.X());
        uMax = std::max(uMax, point.X());
    }
    if (uMax - uMin > kTwoPi - 1.0e-5) {
        warnings << QStringLiteral("%1 spans the full cylinder; classify it as a through slot or full-wrap cope.").arg(context);
        return {};
    }

    const double shift = -std::floor(uMin / kTwoPi) * kTwoPi;
    for (gp_Pnt2d& point : path) {
        point.SetX(point.X() + shift);
    }

    uMin = std::numeric_limits<double>::max();
    uMax = -std::numeric_limits<double>::max();
    for (const gp_Pnt2d& point : path) {
        uMin = std::min(uMin, point.X());
        uMax = std::max(uMax, point.X());
    }
    if (uMin < -1.0e-6 || uMax > kTwoPi + 1.0e-6) {
        warnings << QStringLiteral("%1 could not be placed inside the CAM-safe UV domain.").arg(context);
        return {};
    }

    for (gp_Pnt2d& point : path) {
        point.SetX(std::max(0.0, std::min(kTwoPi, point.X())));
    }
    return path;
}

TopoDS_Wire makePcurveWire(const std::vector<gp_Pnt2d>& points,
                           const Handle(Geom_CylindricalSurface)& surface) {
    if (points.size() < 2) {
        return TopoDS_Wire();
    }
    Handle(Geom_Surface) baseSurface = surface;
    BRepBuilderAPI_MakeWire wireMaker;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        if (points[i].Distance(points[i + 1]) <= 1.0e-7) {
            continue;
        }
        GCE2d_MakeSegment segmentMaker(points[i], points[i + 1]);
        const Handle(Geom2d_TrimmedCurve)& segment = segmentMaker.Value();
        Handle(Geom2d_Curve) curve = segment;
        BRepBuilderAPI_MakeEdge edgeMaker(curve, baseSurface);
        if (!edgeMaker.IsDone()) {
            return TopoDS_Wire();
        }
        wireMaker.Add(edgeMaker.Edge());
    }
    return wireMaker.IsDone() ? wireMaker.Wire() : TopoDS_Wire();
}

bool finiteUvPoint(const gp_Pnt2d& point) {
    return std::isfinite(point.X()) && std::isfinite(point.Y());
}

QString pathLabel(const OuterSurfaceLaserPathStats& path, int fallbackIndex) {
    return path.id.isEmpty()
        ? QStringLiteral("side_notch_%1").arg(fallbackIndex)
        : path.id;
}

std::vector<gp_Pnt2d> sanitizeClosedUvPath(const std::vector<gp_Pnt2d>& input) {
    std::vector<gp_Pnt2d> out;
    out.reserve(input.size() + 1);
    for (const gp_Pnt2d& point : input) {
        if (!finiteUvPoint(point)) {
            continue;
        }
        if (!out.empty() && out.back().Distance(point) <= kUvPointTolerance) {
            continue;
        }
        out.push_back(point);
    }
    if (out.size() >= 2 && out.front().Distance(out.back()) <= kUvPointTolerance) {
        out.pop_back();
    }
    if (out.size() >= 3) {
        out.push_back(out.front());
    }
    return out;
}

double developedUvDistance(const gp_Pnt2d& a, const gp_Pnt2d& b, double radiusMm) {
    const double ds = b.Y() - a.Y();
    const double arc = radiusMm * (b.X() - a.X());
    return std::sqrt(ds * ds + arc * arc);
}

std::vector<gp_Pnt2d> densifyClosedUvPath(const std::vector<gp_Pnt2d>& input,
                                          double radiusMm,
                                          double maxSegmentMm) {
    if (input.size() < 2) {
        return input;
    }

    std::vector<gp_Pnt2d> out;
    out.reserve(input.size() * 2);
    for (size_t i = 0; i + 1 < input.size(); ++i) {
        const gp_Pnt2d& a = input[i];
        const gp_Pnt2d& b = input[i + 1];
        if (out.empty() || out.back().Distance(a) > kUvPointTolerance) {
            out.push_back(a);
        }
        const double distance = developedUvDistance(a, b, radiusMm);
        const int subdivisions = std::max(1, static_cast<int>(std::ceil(distance / maxSegmentMm)));
        for (int step = 1; step < subdivisions; ++step) {
            const double t = static_cast<double>(step) / static_cast<double>(subdivisions);
            out.emplace_back(a.X() + (b.X() - a.X()) * t,
                             a.Y() + (b.Y() - a.Y()) * t);
        }
    }
    out.push_back(input.back());
    return out;
}

double signedUvArea(const std::vector<gp_Pnt2d>& points) {
    if (points.size() < 4) {
        return 0.0;
    }

    double area = 0.0;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        area += points[i].X() * points[i + 1].Y() - points[i + 1].X() * points[i].Y();
    }
    return 0.5 * area;
}

void ensureClockwiseClosedUvPath(std::vector<gp_Pnt2d>& points) {
    if (signedUvArea(points) <= 0.0 || points.size() < 4) {
        return;
    }
    points.pop_back();
    std::reverse(points.begin(), points.end());
    points.push_back(points.front());
}

struct PathRange {
    double sMin=std::numeric_limits<double>::max();
    double sMax=-std::numeric_limits<double>::max();
    bool valid=false;
};

PathRange materialPathRange(const OuterSurfaceLaserPathStats& path) {
    PathRange range;
    for (const MaterialPoint& point : path.developedPoints) {
        if (!std::isfinite(point.sMm)) {
            continue;
        }
        range.sMin = std::min(range.sMin, point.sMm);
        range.sMax = std::max(range.sMax, point.sMm);
        range.valid = true;
    }
    return range;
}

struct SideHoleUvRange {
    double uMin=std::numeric_limits<double>::max();
    double uMax=-std::numeric_limits<double>::max();
    double sMin=std::numeric_limits<double>::max();
    double sMax=-std::numeric_limits<double>::max();
    bool valid=false;
    bool crossesDomainSeam=false;
};

SideHoleUvRange sideHoleUvRange(const OuterSurfaceLaserPathStats& path, double seamOffset) {
    SideHoleUvRange range;
    if (path.developedPoints.size() < 4) {
        return range;
    }

    std::vector<gp_Pnt2d> uv;
    uv.reserve(path.developedPoints.size());
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : path.developedPoints) {
        if (!std::isfinite(point.thetaRad) || !std::isfinite(point.sMm)) {
            continue;
        }
        const gp_Pnt2d shifted = uvPoint(point, seamOffset);
        sinSum += std::sin(shifted.X());
        cosSum += std::cos(shifted.X());
        uv.push_back(shifted);
        range.sMin = std::min(range.sMin, point.sMm);
        range.sMax = std::max(range.sMax, point.sMm);
    }
    if (uv.size() < 4) {
        return range;
    }

    const double center = normalizeTheta(std::atan2(sinSum, cosSum));
    for (gp_Pnt2d& point : uv) {
        const double unwrapped = unwrapNear(point.X(), center);
        range.uMin = std::min(range.uMin, unwrapped);
        range.uMax = std::max(range.uMax, unwrapped);
    }
    range.valid = true;
    range.crossesDomainSeam = range.uMin < -1.0e-6 || range.uMax > kTwoPi + 1.0e-6;
    return range;
}

TopoDS_Shape makeTrimmedFaceWithSideHoles(
    const Handle(Geom_CylindricalSurface)& surface,
    const TopoDS_Wire& outerWire,
    const std::vector<std::pair<QString, TopoDS_Wire>>& sideHoleWires,
    const std::vector<int>& omittedIndices = {}) {
    BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
    for (int i = 0; i < static_cast<int>(sideHoleWires.size()); ++i) {
        if (std::find(omittedIndices.begin(), omittedIndices.end(), i) != omittedIndices.end()) {
            continue;
        }
        faceMaker.Add(sideHoleWires[static_cast<size_t>(i)].second);
    }
    if (!faceMaker.IsDone()) {
        return TopoDS_Shape();
    }
    TopoDS_Shape shape = faceMaker.Shape();
    BRepLib::BuildCurves3d(shape);
    BRepLib::SameParameter(shape, 1.0e-5, Standard_True);
    return shape;
}

bool validShape(const TopoDS_Shape& shape) {
    return !shape.IsNull() && BRepCheck_Analyzer(shape).IsValid();
}

std::vector<gp_Pnt2d> sortedFullWrapUv(const OuterSurfaceLaserPathStats& path,
                                       double seamOffset,
                                       double fallbackS) {
    std::vector<gp_Pnt2d> points;
    points.reserve(path.developedPoints.size() + 2);
    for (const MaterialPoint& point : path.developedPoints) {
        points.push_back(uvPoint(point, seamOffset));
    }
    std::sort(points.begin(), points.end(), [](const gp_Pnt2d& a, const gp_Pnt2d& b) {
        return a.X() < b.X();
    });
    if (points.empty()) {
        points.push_back(gp_Pnt2d(0.0, fallbackS));
        points.push_back(gp_Pnt2d(kTwoPi, fallbackS));
    } else {
        points.insert(points.begin(), gp_Pnt2d(0.0, points.front().Y()));
        points.push_back(gp_Pnt2d(kTwoPi, points.back().Y()));
    }
    return points;
}

std::vector<gp_Pnt2d> flatBoundary(double s) {
    return {gp_Pnt2d(0.0, s), gp_Pnt2d(kTwoPi, s)};
}

std::vector<gp_Pnt2d> startBoundaryUv(const OuterSurfaceCamSafeCylinderInput& input,
                                      double seamOffset) {
    return input.startCope
        ? sortedFullWrapUv(*input.startCope, seamOffset, 0.0)
        : flatBoundary(0.0);
}

std::vector<gp_Pnt2d> endBoundaryUv(const OuterSurfaceCamSafeCylinderInput& input,
                                    double seamOffset) {
    return input.endCope
        ? sortedFullWrapUv(*input.endCope, seamOffset, input.developedLengthMm)
        : flatBoundary(input.developedLengthMm);
}

double yAtU(const std::vector<gp_Pnt2d>& boundary, double u) {
    if (boundary.empty()) {
        return 0.0;
    }
    if (u <= boundary.front().X()) {
        return boundary.front().Y();
    }
    for (size_t i = 0; i + 1 < boundary.size(); ++i) {
        const double u0 = boundary[i].X();
        const double u1 = boundary[i + 1].X();
        if (u >= u0 && u <= u1) {
            const double span = u1 - u0;
            const double f = std::abs(span) <= 1.0e-9 ? 0.0 : (u - u0) / span;
            return boundary[i].Y() + (boundary[i + 1].Y() - boundary[i].Y()) * f;
        }
    }
    return boundary.back().Y();
}

void appendBoundaryForward(std::vector<gp_Pnt2d>& out,
                           const std::vector<gp_Pnt2d>& boundary,
                           double u0,
                           double u1) {
    if (u1 < u0) {
        return;
    }
    out.push_back(gp_Pnt2d(u0, yAtU(boundary, u0)));
    for (const gp_Pnt2d& point : boundary) {
        if (point.X() > u0 + 1.0e-7 && point.X() < u1 - 1.0e-7) {
            out.push_back(point);
        }
    }
    out.push_back(gp_Pnt2d(u1, yAtU(boundary, u1)));
}

void appendBoundaryReverse(std::vector<gp_Pnt2d>& out,
                           const std::vector<gp_Pnt2d>& boundary,
                           double u1,
                           double u0) {
    std::vector<gp_Pnt2d> segment;
    appendBoundaryForward(segment, boundary, u0, u1);
    for (auto it = segment.rbegin(); it != segment.rend(); ++it) {
        out.push_back(*it);
    }
}

TopoDS_Wire makeBandOuterBoundaryWire(const OuterSurfaceCamSafeCylinderInput& input,
                                      double sLow,
                                      double sHigh,
                                      const Handle(Geom_CylindricalSurface)& surface,
                                      double seamOffset,
                                      QStringList& warnings) {
    if (!input.throughSlots.empty()) {
        warnings << QStringLiteral("Through slots are not supported by the CAM-safe builder yet.");
        return TopoDS_Wire();
    }
    const bool useStartEnd = sLow <= kEndTouchToleranceMm;
    const bool useHighEnd = input.developedLengthMm - sHigh <= kEndTouchToleranceMm;
    const bool hasActiveStartOpenSlot = useStartEnd && !input.startOpenSlots.empty();
    const bool hasActiveEndOpenSlot = useHighEnd && !input.endOpenSlots.empty();
    const bool hasActiveStartCope = useStartEnd && input.startCope.has_value();
    const bool hasActiveEndCope = useHighEnd && input.endCope.has_value();

    if ((hasActiveStartOpenSlot && input.startOpenSlots.size() > 1) ||
        (hasActiveEndOpenSlot && input.endOpenSlots.size() > 1)) {
        warnings << QStringLiteral("CAM-safe builder currently supports one open slot per tube end.");
        return TopoDS_Wire();
    }
    auto openSlotUvPath = [&](const OuterSurfaceLaserPathStats& slot,
                              double endS,
                              const QString& context) -> std::vector<gp_Pnt2d> {
        std::vector<gp_Pnt2d> path = seamSafeUvPath(
            slot,
            seamOffset,
            input.developedLengthMm,
            input.tolerances.endpointJoinMm,
            warnings,
            context);
        if (path.empty()) {
            return {};
        }
        for (gp_Pnt2d& point : path) {
            point.SetY(std::max(sLow, std::min(sHigh, point.Y())));
        }
        path.front().SetY(endS);
        path.back().SetY(endS);
        return path;
    };

    if (hasActiveStartOpenSlot) {
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.startOpenSlots.front(),
            sLow,
            QStringLiteral("Start-open slot"));
        if (slot.empty()) {
            return TopoDS_Wire();
        }
        if (slot.front().X() > slot.back().X()) {
            std::reverse(slot.begin(), slot.end());
        }
        const std::vector<gp_Pnt2d> start = hasActiveStartCope
            ? startBoundaryUv(input, seamOffset)
            : flatBoundary(sLow);
        const std::vector<gp_Pnt2d> end = hasActiveEndCope
            ? endBoundaryUv(input, seamOffset)
            : flatBoundary(sHigh);
        if (hasActiveStartCope) {
            slot.front().SetY(yAtU(start, slot.front().X()));
            slot.back().SetY(yAtU(start, slot.back().X()));
        }
        const double slotLowU = std::min(slot.front().X(), slot.back().X());
        const double slotHighU = std::max(slot.front().X(), slot.back().X());

        std::vector<gp_Pnt2d> boundary;
        appendBoundaryForward(boundary, start, 0.0, slotLowU);
        boundary.insert(boundary.end(), slot.begin(), slot.end());
        appendBoundaryForward(boundary, start, slotHighU, kTwoPi);
        boundary.push_back(gp_Pnt2d(kTwoPi, yAtU(end, kTwoPi)));
        appendBoundaryReverse(boundary, end, kTwoPi, 0.0);
        boundary.push_back(gp_Pnt2d(0.0, yAtU(start, 0.0)));
        return makePcurveWire(boundary, surface);
    }

    if (hasActiveEndOpenSlot) {
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.endOpenSlots.front(),
            sHigh,
            QStringLiteral("End-open slot"));
        if (slot.empty()) {
            return TopoDS_Wire();
        }
        if (slot.front().X() < slot.back().X()) {
            std::reverse(slot.begin(), slot.end());
        }
        const std::vector<gp_Pnt2d> start = hasActiveStartCope
            ? startBoundaryUv(input, seamOffset)
            : flatBoundary(sLow);
        const std::vector<gp_Pnt2d> end = hasActiveEndCope
            ? endBoundaryUv(input, seamOffset)
            : flatBoundary(sHigh);
        if (hasActiveEndCope) {
            slot.front().SetY(yAtU(end, slot.front().X()));
            slot.back().SetY(yAtU(end, slot.back().X()));
        }
        const double slotHighU = std::max(slot.front().X(), slot.back().X());
        const double slotLowU = std::min(slot.front().X(), slot.back().X());

        std::vector<gp_Pnt2d> boundary;
        appendBoundaryForward(boundary, start, 0.0, kTwoPi);
        boundary.push_back(gp_Pnt2d(kTwoPi, yAtU(end, kTwoPi)));
        appendBoundaryReverse(boundary, end, kTwoPi, slotHighU);
        boundary.insert(boundary.end(), slot.begin(), slot.end());
        appendBoundaryReverse(boundary, end, slotLowU, 0.0);
        boundary.push_back(gp_Pnt2d(0.0, yAtU(start, 0.0)));
        return makePcurveWire(boundary, surface);
    }

    const std::vector<gp_Pnt2d> start = hasActiveStartCope
        ? startBoundaryUv(input, seamOffset)
        : flatBoundary(sLow);
    const std::vector<gp_Pnt2d> end = hasActiveEndCope
        ? endBoundaryUv(input, seamOffset)
        : flatBoundary(sHigh);

    std::vector<gp_Pnt2d> boundary = start;
    boundary.push_back(gp_Pnt2d(kTwoPi, end.back().Y()));
    for (auto it = end.rbegin(); it != end.rend(); ++it) {
        boundary.push_back(*it);
    }
    boundary.push_back(gp_Pnt2d(0.0, start.front().Y()));
    return makePcurveWire(boundary, surface);
}

TopoDS_Wire makeOuterBoundaryWire(const OuterSurfaceCamSafeCylinderInput& input,
                                  const Handle(Geom_CylindricalSurface)& surface,
                                  double seamOffset,
                                  QStringList& warnings) {
    return makeBandOuterBoundaryWire(
        input,
        0.0,
        input.developedLengthMm,
        surface,
        seamOffset,
        warnings);
}

TopoDS_Wire makeSideHoleWire(const OuterSurfaceLaserPathStats& path,
                             const QString& label,
                             const Handle(Geom_CylindricalSurface)& surface,
                             double seamOffset,
                             QStringList& warnings) {
    if (path.developedPoints.size() < 4) {
        warnings << QStringLiteral("CAM-safe side notch %1 needs at least four laser path points.").arg(label);
        return TopoDS_Wire();
    }

    std::vector<gp_Pnt2d> uv;
    uv.reserve(path.developedPoints.size() + 1);
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : path.developedPoints) {
        const gp_Pnt2d shifted = uvPoint(point, seamOffset);
        sinSum += std::sin(shifted.X());
        cosSum += std::cos(shifted.X());
        uv.push_back(shifted);
    }

    const double center = normalizeTheta(std::atan2(sinSum, cosSum));
    double uMin = std::numeric_limits<double>::max();
    double uMax = -std::numeric_limits<double>::max();
    for (gp_Pnt2d& point : uv) {
        const double unwrapped = unwrapNear(point.X(), center);
        point.SetX(unwrapped);
        uMin = std::min(uMin, unwrapped);
        uMax = std::max(uMax, unwrapped);
    }
    if (uMax - uMin > kTwoPi - 1.0e-4) {
        warnings << QStringLiteral("CAM-safe side notch %1 crosses cylinder seam.").arg(label);
        return TopoDS_Wire();
    }

    const double radius = surface->Radius();
    uv = densifyClosedUvPath(sanitizeClosedUvPath(uv), radius, kMaxSideHoleSegmentMm);
    if (uv.size() < 4) {
        warnings << QStringLiteral("CAM-safe side notch %1 has invalid closed UV loop after repair.").arg(label);
        return TopoDS_Wire();
    }
    ensureClockwiseClosedUvPath(uv);

    TopoDS_Wire wire = makePcurveWire(uv, surface);
    if (wire.IsNull()) {
        warnings << QStringLiteral("CAM-safe side notch %1 produced invalid UV wire after repair.").arg(label);
        return TopoDS_Wire();
    }
    return wire;
}

bool chainCrossesSeam(const std::vector<gp_Pnt2d>& chain) {
    for (size_t i = 1; i < chain.size(); ++i) {
        if (std::abs(chain[i].X() - chain[i - 1].X()) > M_PI) {
            return true;
        }
    }
    return false;
}

double averageU(const std::vector<gp_Pnt2d>& chain) {
    double sum = 0.0;
    for (const gp_Pnt2d& p : chain) {
        sum += p.X();
    }
    return chain.empty() ? 0.0 : sum / static_cast<double>(chain.size());
}

TopoDS_Shape makeFaceFromBoundary(const std::vector<gp_Pnt2d>& boundary,
                                  const Handle(Geom_CylindricalSurface)& surface,
                                  QStringList& warnings,
                                  const QString& context) {
    const TopoDS_Wire wire = makePcurveWire(boundary, surface);
    if (wire.IsNull()) {
        warnings << QStringLiteral("Failed to build CAM-safe %1 wire.").arg(context);
        return TopoDS_Shape();
    }

    BRepBuilderAPI_MakeFace faceMaker(surface, wire, Standard_True);
    if (!faceMaker.IsDone()) {
        warnings << QStringLiteral("Failed to build CAM-safe %1 face.").arg(context);
        return TopoDS_Shape();
    }
    return faceMaker.Shape();
}

TopoDS_Shape makeThroughSlotCompound(const OuterSurfaceCamSafeCylinderInput& input,
                                     const Handle(Geom_CylindricalSurface)& surface,
                                     double seamOffset,
                                     QStringList& warnings) {
    if (input.throughSlots.size() != 1) {
        warnings << QStringLiteral("CAM-safe builder currently supports exactly one through slot.");
        return TopoDS_Shape();
    }
    if (input.startCope || input.endCope || !input.sideNotches.empty() ||
        !input.startOpenSlots.empty() || !input.endOpenSlots.empty()) {
        warnings << QStringLiteral("CAM-safe through-slot builder does not yet combine through slots with other cuts.");
        return TopoDS_Shape();
    }

    std::vector<gp_Pnt2d> slot;
    for (const MaterialPoint& point : input.throughSlots.front().developedPoints) {
        gp_Pnt2d uv = uvPoint(point, seamOffset);
        if (uv.Y() < -input.tolerances.endpointJoinMm ||
            uv.Y() > input.developedLengthMm + input.tolerances.endpointJoinMm) {
            warnings << QStringLiteral(
                "Through slot has an OD path point at s=%1 mm outside [0, %2] "
                "beyond the %3 mm snap tolerance; point left unresolved instead of clamped.")
                .arg(uv.Y(), 0, 'f', 4)
                .arg(input.developedLengthMm, 0, 'f', 4)
                .arg(input.tolerances.endpointJoinMm, 0, 'f', 4);
            return TopoDS_Shape();
        }
        uv.SetY(std::max(0.0, std::min(input.developedLengthMm, uv.Y())));
        slot.push_back(uv);
    }
    if (slot.size() < 4) {
        warnings << QStringLiteral("Through slot needs at least four OD path points.");
        return TopoDS_Shape();
    }

    const auto touchesStart = [](const gp_Pnt2d& p) {
        return p.Y() <= kEndTouchToleranceMm;
    };
    const auto touchesEnd = [&](const gp_Pnt2d& p) {
        return input.developedLengthMm - p.Y() <= kEndTouchToleranceMm;
    };

    int splitIndex = -1;
    for (int i = 0; i + 1 < static_cast<int>(slot.size()); ++i) {
        if (touchesEnd(slot[static_cast<size_t>(i)]) && touchesEnd(slot[static_cast<size_t>(i + 1)])) {
            splitIndex = i;
            break;
        }
    }
    if (splitIndex < 0) {
        double bestS = -std::numeric_limits<double>::max();
        for (int i = 0; i < static_cast<int>(slot.size()); ++i) {
            if (slot[static_cast<size_t>(i)].Y() > bestS) {
                bestS = slot[static_cast<size_t>(i)].Y();
                splitIndex = i;
            }
        }
    }

    if (splitIndex < 1 || splitIndex + 1 >= static_cast<int>(slot.size())) {
        warnings << QStringLiteral("Through slot must have OD path endpoints on both tube ends.");
        return TopoDS_Shape();
    }

    std::vector<gp_Pnt2d> chainA(slot.begin(), slot.begin() + splitIndex + 1);
    std::vector<gp_Pnt2d> chainB(slot.begin() + splitIndex + 1, slot.end());
    std::reverse(chainB.begin(), chainB.end());
    chainA.front().SetY(0.0);
    chainA.back().SetY(input.developedLengthMm);
    chainB.front().SetY(0.0);
    chainB.back().SetY(input.developedLengthMm);

    if (!touchesStart(chainA.front()) || !touchesEnd(chainA.back()) ||
        !touchesStart(chainB.front()) || !touchesEnd(chainB.back())) {
        warnings << QStringLiteral("Through slot must have OD path endpoints on both tube ends.");
        return TopoDS_Shape();
    }
    if (chainCrossesSeam(chainA) || chainCrossesSeam(chainB)) {
        warnings << QStringLiteral("Through slot crosses CAM-safe seam; multi-seam split is not implemented yet.");
        return TopoDS_Shape();
    }

    std::vector<gp_Pnt2d> lowChain = averageU(chainA) <= averageU(chainB) ? chainA : chainB;
    std::vector<gp_Pnt2d> highChain = averageU(chainA) <= averageU(chainB) ? chainB : chainA;

    std::vector<gp_Pnt2d> lowBoundary{
        gp_Pnt2d(0.0, 0.0),
        gp_Pnt2d(lowChain.front().X(), 0.0)
    };
    lowBoundary.insert(lowBoundary.end(), lowChain.begin(), lowChain.end());
    lowBoundary.push_back(gp_Pnt2d(0.0, input.developedLengthMm));
    lowBoundary.push_back(gp_Pnt2d(0.0, 0.0));

    std::vector<gp_Pnt2d> highBoundary = highChain;
    highBoundary.push_back(gp_Pnt2d(kTwoPi, input.developedLengthMm));
    highBoundary.push_back(gp_Pnt2d(kTwoPi, 0.0));
    highBoundary.push_back(gp_Pnt2d(highChain.front().X(), 0.0));

    const TopoDS_Shape lowFace = makeFaceFromBoundary(lowBoundary, surface, warnings, QStringLiteral("through-slot low-island"));
    const TopoDS_Shape highFace = makeFaceFromBoundary(highBoundary, surface, warnings, QStringLiteral("through-slot high-island"));
    if (lowFace.IsNull() || highFace.IsNull()) {
        return TopoDS_Shape();
    }

    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    builder.Add(compound, lowFace);
    builder.Add(compound, highFace);
    return compound;
}

Handle(Geom_CylindricalSurface) makeCylinderSurface(double radiusMm, double seamOffset) {
    const double c = std::cos(seamOffset);
    const double s = std::sin(seamOffset);
    gp_Ax3 axis(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0), gp_Dir(0.0, c, s));
    return new Geom_CylindricalSurface(axis, radiusMm);
}

bool rangesOverlap(const PathRange& a, double sLow, double sHigh, double toleranceMm) {
    return a.valid && a.sMax >= sLow - toleranceMm && a.sMin <= sHigh + toleranceMm;
}

TopoDS_Shape makeBandFaceWithSideHoles(const OuterSurfaceCamSafeCylinderInput& input,
                                       double sLow,
                                       double sHigh,
                                       const std::vector<OuterSurfaceLaserPathStats>& sideNotches,
                                       double seamOffset,
                                       QStringList& warnings,
                                       const QString& context) {
    if (sHigh - sLow <= 1.0e-6) {
        return TopoDS_Shape();
    }

    const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, seamOffset);
    const TopoDS_Wire outerWire = makeBandOuterBoundaryWire(input, sLow, sHigh, surface, seamOffset, warnings);
    if (outerWire.IsNull()) {
        warnings << QStringLiteral("Failed to build CAM-safe %1 outer boundary wire.").arg(context);
        return TopoDS_Shape();
    }

    std::vector<std::pair<QString, TopoDS_Wire>> sideHoleWires;
    sideHoleWires.reserve(sideNotches.size());
    for (int i = 0; i < static_cast<int>(sideNotches.size()); ++i) {
        const OuterSurfaceLaserPathStats& sideNotch = sideNotches[static_cast<size_t>(i)];
        const QString label = pathLabel(sideNotch, i + 1);
        const TopoDS_Wire holeWire = makeSideHoleWire(sideNotch, label, surface, seamOffset, warnings);
        if (holeWire.IsNull()) {
            return TopoDS_Shape();
        }
        sideHoleWires.emplace_back(label, holeWire);
    }

    TopoDS_Shape face = makeTrimmedFaceWithSideHoles(surface, outerWire, sideHoleWires);
    if (!validShape(face)) {
        warnings << QStringLiteral("CAM-safe %1 face is invalid.").arg(context);
        return TopoDS_Shape();
    }
    return face;
}

TopoDS_Shape makeSideHoleBandCompound(
    const OuterSurfaceCamSafeCylinderInput& input,
    double baseSeamOffset,
    const std::vector<SideHoleUvRange>& sideInfos,
    QStringList& warnings,
    bool requireSeamCrossing) {
    double bandLow = std::numeric_limits<double>::infinity();
    double bandHigh = -std::numeric_limits<double>::infinity();
    bool found = false;
    for (const SideHoleUvRange& info : sideInfos) {
        if (!info.valid || (requireSeamCrossing && !info.crossesDomainSeam)) {
            continue;
        }
        bandLow = std::min(bandLow, info.sMin);
        bandHigh = std::max(bandHigh, info.sMax);
        found = true;
    }
    if (!found) {
        return TopoDS_Shape();
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (const SideHoleUvRange& info : sideInfos) {
            if (!info.valid) {
                continue;
            }
            if (info.sMax >= bandLow - kEndTouchToleranceMm &&
                info.sMin <= bandHigh + kEndTouchToleranceMm) {
                const double nextLow = std::min(bandLow, info.sMin);
                const double nextHigh = std::max(bandHigh, info.sMax);
                changed = changed || nextLow != bandLow || nextHigh != bandHigh;
                bandLow = nextLow;
                bandHigh = nextHigh;
            }
        }
    }

    for (const OuterSurfaceLaserPathStats& slot : input.startOpenSlots) {
        const PathRange range = materialPathRange(slot);
        if (range.valid && rangesOverlap(range, bandLow, bandHigh, kEndTouchToleranceMm)) {
            bandLow = 0.0;
        }
    }
    for (const OuterSurfaceLaserPathStats& slot : input.endOpenSlots) {
        const PathRange range = materialPathRange(slot);
        if (range.valid && rangesOverlap(range, bandLow, bandHigh, kEndTouchToleranceMm)) {
            bandHigh = input.developedLengthMm;
        }
    }

    bandLow = std::max(0.0, bandLow - 1.0);
    bandHigh = std::min(input.developedLengthMm, bandHigh + 1.0);
    if (bandHigh - bandLow <= 1.0e-6) {
        return TopoDS_Shape();
    }

    std::vector<OuterSurfaceLaserPathStats> lowSideNotches;
    std::vector<OuterSurfaceLaserPathStats> bandSideNotches;
    std::vector<OuterSurfaceLaserPathStats> highSideNotches;
    for (int i = 0; i < static_cast<int>(input.sideNotches.size()); ++i) {
        const OuterSurfaceLaserPathStats& path = input.sideNotches[static_cast<size_t>(i)];
        const PathRange range = materialPathRange(path);
        if (!range.valid) {
            continue;
        }
        if (rangesOverlap(range, bandLow, bandHigh, kEndTouchToleranceMm)) {
            bandSideNotches.push_back(path);
        } else if (range.sMax < bandLow) {
            lowSideNotches.push_back(path);
        } else if (range.sMin > bandHigh) {
            highSideNotches.push_back(path);
        }
    }
    if (bandSideNotches.empty()) {
        return TopoDS_Shape();
    }

    OuterSurfaceCamSafeCylinderInput sideBandInput;
    sideBandInput.developedLengthMm = input.developedLengthMm;
    sideBandInput.outerRadiusMm = input.outerRadiusMm;
    sideBandInput.sideNotches = bandSideNotches;
    for (const OuterSurfaceLaserPathStats& slot : input.startOpenSlots) {
        const PathRange range = materialPathRange(slot);
        if (range.valid && rangesOverlap(range, bandLow, bandHigh, kEndTouchToleranceMm)) {
            sideBandInput.startOpenSlots.push_back(slot);
        }
    }
    for (const OuterSurfaceLaserPathStats& slot : input.endOpenSlots) {
        const PathRange range = materialPathRange(slot);
        if (range.valid && rangesOverlap(range, bandLow, bandHigh, kEndTouchToleranceMm)) {
            sideBandInput.endOpenSlots.push_back(slot);
        }
    }
    const double sideBandSeamOffset = chooseAllPathSeamOffset(sideBandInput);

    BRep_Builder compoundBuilder;
    TopoDS_Compound compound;
    compoundBuilder.MakeCompound(compound);

    if (bandLow > kEndTouchToleranceMm) {
        const TopoDS_Shape lowFace = makeBandFaceWithSideHoles(
            input,
            0.0,
            bandLow,
            lowSideNotches,
            baseSeamOffset,
            warnings,
            QStringLiteral("pre-side-hole band"));
        if (lowFace.IsNull()) {
            return TopoDS_Shape();
        }
        compoundBuilder.Add(compound, lowFace);
    }

    const TopoDS_Shape middleFace = makeBandFaceWithSideHoles(
        input,
        bandLow,
        bandHigh,
        bandSideNotches,
        sideBandSeamOffset,
        warnings,
        QStringLiteral("seam-crossing side-hole band"));
    if (middleFace.IsNull()) {
        return TopoDS_Shape();
    }
    compoundBuilder.Add(compound, middleFace);

    if (input.developedLengthMm - bandHigh > kEndTouchToleranceMm) {
        const TopoDS_Shape highFace = makeBandFaceWithSideHoles(
            input,
            bandHigh,
            input.developedLengthMm,
            highSideNotches,
            baseSeamOffset,
            warnings,
            QStringLiteral("post-side-hole band"));
        if (highFace.IsNull()) {
            return TopoDS_Shape();
        }
        compoundBuilder.Add(compound, highFace);
    }
    return validShape(compound) ? TopoDS_Shape(compound) : TopoDS_Shape();
}

struct SideHoleBandGroup {
    double low=0.0;
    double high=0.0;
    std::vector<int> indices;
};

std::vector<SideHoleBandGroup> makeSideHoleBandGroups(const OuterSurfaceCamSafeCylinderInput& input,
                                                      const std::vector<SideHoleUvRange>& sideInfos) {
    std::vector<SideHoleBandGroup> groups;
    for (int i = 0; i < static_cast<int>(sideInfos.size()); ++i) {
        const SideHoleUvRange& info = sideInfos[static_cast<size_t>(i)];
        if (!info.valid) {
            continue;
        }
        SideHoleBandGroup group;
        group.low = std::max(0.0, info.sMin - 1.0);
        group.high = std::min(input.developedLengthMm, info.sMax + 1.0);
        group.indices.push_back(i);
        groups.push_back(std::move(group));
    }
    std::sort(groups.begin(), groups.end(), [](const SideHoleBandGroup& a, const SideHoleBandGroup& b) {
        return a.low < b.low;
    });

    std::vector<SideHoleBandGroup> merged;
    for (const SideHoleBandGroup& group : groups) {
        if (merged.empty() || group.low > merged.back().high + kEndTouchToleranceMm) {
            merged.push_back(group);
            continue;
        }
        merged.back().high = std::max(merged.back().high, group.high);
        merged.back().indices.insert(merged.back().indices.end(), group.indices.begin(), group.indices.end());
    }

    for (SideHoleBandGroup& group : merged) {
        for (const OuterSurfaceLaserPathStats& slot : input.startOpenSlots) {
            const PathRange range = materialPathRange(slot);
            if (range.valid && rangesOverlap(range, group.low, group.high, kEndTouchToleranceMm)) {
                group.low = 0.0;
            }
        }
        for (const OuterSurfaceLaserPathStats& slot : input.endOpenSlots) {
            const PathRange range = materialPathRange(slot);
            if (range.valid && rangesOverlap(range, group.low, group.high, kEndTouchToleranceMm)) {
                group.high = input.developedLengthMm;
            }
        }
    }

    std::sort(merged.begin(), merged.end(), [](const SideHoleBandGroup& a, const SideHoleBandGroup& b) {
        return a.low < b.low;
    });
    std::vector<SideHoleBandGroup> remapped;
    for (const SideHoleBandGroup& group : merged) {
        if (remapped.empty() || group.low > remapped.back().high + kEndTouchToleranceMm) {
            remapped.push_back(group);
            continue;
        }
        remapped.back().high = std::max(remapped.back().high, group.high);
        remapped.back().indices.insert(remapped.back().indices.end(), group.indices.begin(), group.indices.end());
    }
    return remapped;
}

TopoDS_Shape makeSplitSideHoleBandCompound(const OuterSurfaceCamSafeCylinderInput& input,
                                           double baseSeamOffset,
                                           const std::vector<SideHoleUvRange>& sideInfos,
                                           QStringList& warnings,
                                           std::vector<int>& acceptedSideHoleIndices) {
    const std::vector<SideHoleBandGroup> groups = makeSideHoleBandGroups(input, sideInfos);
    if (groups.empty()) {
        return TopoDS_Shape();
    }

    BRep_Builder compoundBuilder;
    TopoDS_Compound compound;
    compoundBuilder.MakeCompound(compound);
    double cursor = 0.0;
    bool addedFace = false;

    auto addBand = [&](double low,
                       double high,
                       const std::vector<OuterSurfaceLaserPathStats>& sideNotches,
                       double seamOffset,
                       const QString& context) -> bool {
        if (high - low <= 1.0e-6) {
            return true;
        }
        const TopoDS_Shape face = makeBandFaceWithSideHoles(
            input,
            low,
            high,
            sideNotches,
            seamOffset,
            warnings,
            context);
        if (face.IsNull()) {
            return false;
        }
        compoundBuilder.Add(compound, face);
        addedFace = true;
        return true;
    };

    for (const SideHoleBandGroup& rawGroup : groups) {
        SideHoleBandGroup group = rawGroup;
        group.low = std::max(cursor, group.low);
        if (group.high - group.low <= 1.0e-6) {
            continue;
        }
        if (!addBand(cursor, group.low, {}, baseSeamOffset, QStringLiteral("split side-hole gap"))) {
            return TopoDS_Shape();
        }

        std::vector<OuterSurfaceLaserPathStats> bandSideNotches;
        bandSideNotches.reserve(group.indices.size());
        for (int index : group.indices) {
            if (index >= 0 && index < static_cast<int>(input.sideNotches.size())) {
                bandSideNotches.push_back(input.sideNotches[static_cast<size_t>(index)]);
            }
        }
        if (bandSideNotches.empty()) {
            cursor = group.high;
            continue;
        }

        OuterSurfaceCamSafeCylinderInput seamInput;
        seamInput.developedLengthMm = input.developedLengthMm;
        seamInput.outerRadiusMm = input.outerRadiusMm;
        seamInput.sideNotches = bandSideNotches;
        for (const OuterSurfaceLaserPathStats& slot : input.startOpenSlots) {
            const PathRange range = materialPathRange(slot);
            if (range.valid && rangesOverlap(range, group.low, group.high, kEndTouchToleranceMm)) {
                seamInput.startOpenSlots.push_back(slot);
            }
        }
        for (const OuterSurfaceLaserPathStats& slot : input.endOpenSlots) {
            const PathRange range = materialPathRange(slot);
            if (range.valid && rangesOverlap(range, group.low, group.high, kEndTouchToleranceMm)) {
                seamInput.endOpenSlots.push_back(slot);
            }
        }

        const double bandSeamOffset = chooseAllPathSeamOffset(seamInput);
        if (!addBand(group.low,
                     group.high,
                     bandSideNotches,
                     bandSeamOffset,
                     QStringLiteral("split side-hole band"))) {
            return TopoDS_Shape();
        }
        acceptedSideHoleIndices.insert(acceptedSideHoleIndices.end(), group.indices.begin(), group.indices.end());
        cursor = group.high;
    }

    if (!addBand(cursor, input.developedLengthMm, {}, baseSeamOffset, QStringLiteral("split side-hole tail"))) {
        return TopoDS_Shape();
    }

    return addedFace && validShape(compound) ? TopoDS_Shape(compound) : TopoDS_Shape();
}

int countShapeFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        ++count;
    }
    return count;
}

int countCylindricalFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        if (!surface.IsNull() && surface->DynamicType() == STANDARD_TYPE(Geom_CylindricalSurface)) {
            ++count;
        }
    }
    return count;
}

} // namespace

OuterSurfaceCamSafeCylinderResult OuterSurfaceCamSafeCylinderBuilder::build(
    const OuterSurfaceCamSafeCylinderInput& rawInput) const {
    OuterSurfaceCamSafeCylinderResult result;
    if (!std::isfinite(rawInput.developedLengthMm) || rawInput.developedLengthMm <= 0.0 ||
        !std::isfinite(rawInput.outerRadiusMm) || rawInput.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Invalid dimensions for CAM-safe cylinder.");
        return result;
    }

    const OuterSurfaceCamSafeCylinderInput input = normalizedInput(rawInput);
    if (!validateCopePaths(input, result.warnings)) {
        return result;
    }
    const double seamOffset = chooseSeamOffset(input);
    const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, seamOffset);
    TopoDS_Shape candidate;
    if (!input.throughSlots.empty()) {
        candidate = makeThroughSlotCompound(input, surface, seamOffset, result.warnings);
        if (candidate.IsNull()) {
            return result;
        }
    } else if (input.startCope || input.endCope || !input.sideNotches.empty() ||
        !input.startOpenSlots.empty() || !input.endOpenSlots.empty() || !input.throughSlots.empty()) {
        const TopoDS_Wire outerWire = makeOuterBoundaryWire(input, surface, seamOffset, result.warnings);
        if (outerWire.IsNull()) {
            result.warnings << QStringLiteral("Failed to build CAM-safe outer boundary wire.");
            return result;
        }
        std::vector<SideHoleUvRange> sideHoleInfos;
        sideHoleInfos.reserve(input.sideNotches.size());
        std::vector<std::pair<QString, TopoDS_Wire>> sideHoleWires;
        std::vector<int> sideHoleWireInputIndices;
        std::vector<OuterSurfaceCamSafeHoleDiagnostic> sideHoleDiagnostics;
        sideHoleWires.reserve(input.sideNotches.size());
        sideHoleWireInputIndices.reserve(input.sideNotches.size());
        sideHoleDiagnostics.reserve(input.sideNotches.size());
        bool sideHoleWireFailed = false;
        for (int i = 0; i < static_cast<int>(input.sideNotches.size()); ++i) {
            const OuterSurfaceLaserPathStats& sideNotch = input.sideNotches[static_cast<size_t>(i)];
            const QString label = pathLabel(sideNotch, i + 1);
            const SideHoleUvRange uvRange = sideHoleUvRange(sideNotch, seamOffset);
            sideHoleInfos.push_back(uvRange);
            OuterSurfaceCamSafeHoleDiagnostic diagnostic;
            diagnostic.id = label;
            diagnostic.pointCount = static_cast<int>(sideNotch.developedPoints.size());
            diagnostic.seamCrossing = uvRange.crossesDomainSeam;
            const TopoDS_Wire holeWire = makeSideHoleWire(sideNotch, label, surface, seamOffset, result.warnings);
            if (holeWire.IsNull()) {
                sideHoleWireFailed = true;
                diagnostic.accepted = false;
                diagnostic.reason = QStringLiteral("wire-build-failed");
                sideHoleDiagnostics.push_back(diagnostic);
                continue;
            }
            diagnostic.reason = QStringLiteral("wire-built");
            sideHoleDiagnostics.push_back(diagnostic);
            sideHoleWires.emplace_back(label, holeWire);
            sideHoleWireInputIndices.push_back(i);
        }

        if (sideHoleWireFailed) {
            candidate = makeSideHoleBandCompound(input, seamOffset, sideHoleInfos, result.warnings, true);
            if (candidate.IsNull()) {
                candidate = makeSideHoleBandCompound(input, seamOffset, sideHoleInfos, result.warnings, false);
            }
            if (candidate.IsNull()) {
                if (!sideHoleWires.empty()) {
                    candidate.Nullify();
                } else {
                    candidate = makeTrimmedFaceWithSideHoles(surface, outerWire, {});
                }
                if (sideHoleWires.empty() && !validShape(candidate)) {
                    return result;
                }
            } else {
                for (int i = 0; i < static_cast<int>(sideHoleDiagnostics.size()); ++i) {
                    if (sideHoleInfos[static_cast<size_t>(i)].valid) {
                        sideHoleDiagnostics[static_cast<size_t>(i)].accepted = true;
                        sideHoleDiagnostics[static_cast<size_t>(i)].reason = QStringLiteral("accepted-via-band-compound");
                    }
                }
            }
        } else {
            candidate = makeTrimmedFaceWithSideHoles(surface, outerWire, sideHoleWires);
            if (candidate.IsNull()) {
                result.warnings << QStringLiteral("Failed to build CAM-safe trimmed cylinder face.");
                return result;
            }
            if (validShape(candidate)) {
                for (OuterSurfaceCamSafeHoleDiagnostic& diagnostic : sideHoleDiagnostics) {
                    diagnostic.accepted = true;
                    diagnostic.reason = QStringLiteral("accepted");
                }
            }
        }

        if (!validShape(candidate) && !sideHoleWires.empty()) {
            const TopoDS_Shape bandCandidate =
                makeSideHoleBandCompound(input, seamOffset, sideHoleInfos, result.warnings, true);
            if (validShape(bandCandidate)) {
                candidate = bandCandidate;
                for (int i = 0; i < static_cast<int>(sideHoleDiagnostics.size()); ++i) {
                    if (sideHoleInfos[static_cast<size_t>(i)].valid) {
                        sideHoleDiagnostics[static_cast<size_t>(i)].accepted = true;
                        sideHoleDiagnostics[static_cast<size_t>(i)].reason = QStringLiteral("accepted-via-band-compound");
                    }
                }
            }
        }

        if (!validShape(candidate) && !sideHoleWires.empty() &&
            (input.startCope || input.endCope || !input.startOpenSlots.empty() || !input.endOpenSlots.empty())) {
            const TopoDS_Shape bandCandidate =
                makeSideHoleBandCompound(input, seamOffset, sideHoleInfos, result.warnings, false);
            if (validShape(bandCandidate)) {
                candidate = bandCandidate;
                for (int i = 0; i < static_cast<int>(sideHoleDiagnostics.size()); ++i) {
                    if (sideHoleInfos[static_cast<size_t>(i)].valid) {
                        sideHoleDiagnostics[static_cast<size_t>(i)].accepted = true;
                        sideHoleDiagnostics[static_cast<size_t>(i)].reason = QStringLiteral("accepted-via-band-compound");
                    }
                }
            }
        }

        if (!validShape(candidate) && !sideHoleInfos.empty()) {
            std::vector<int> acceptedSplitBandIndices;
            const TopoDS_Shape splitBandCandidate = makeSplitSideHoleBandCompound(
                input,
                seamOffset,
                sideHoleInfos,
                result.warnings,
                acceptedSplitBandIndices);
            if (validShape(splitBandCandidate)) {
                candidate = splitBandCandidate;
                for (int index : acceptedSplitBandIndices) {
                    if (index >= 0 && index < static_cast<int>(sideHoleDiagnostics.size())) {
                        sideHoleDiagnostics[static_cast<size_t>(index)].accepted = true;
                        sideHoleDiagnostics[static_cast<size_t>(index)].reason =
                            QStringLiteral("accepted-via-split-band-compound");
                    }
                }
            }
        }

        if (!validShape(candidate) && !sideHoleWires.empty()) {
            std::vector<std::pair<QString, TopoDS_Wire>> acceptedHoles;
            bool repaired = false;
            for (int i = 0; i < static_cast<int>(sideHoleWires.size()); ++i) {
                std::vector<std::pair<QString, TopoDS_Wire>> trialHoles = acceptedHoles;
                trialHoles.push_back(sideHoleWires[static_cast<size_t>(i)]);
                const TopoDS_Shape trial = makeTrimmedFaceWithSideHoles(surface, outerWire, trialHoles);
                const int diagnosticIndex = sideHoleWireInputIndices[static_cast<size_t>(i)];
                if (validShape(trial)) {
                    acceptedHoles = std::move(trialHoles);
                    candidate = trial;
                    sideHoleDiagnostics[static_cast<size_t>(diagnosticIndex)].accepted = true;
                    sideHoleDiagnostics[static_cast<size_t>(diagnosticIndex)].reason = QStringLiteral("accepted");
                } else {
                    sideHoleDiagnostics[static_cast<size_t>(diagnosticIndex)].accepted = false;
                    sideHoleDiagnostics[static_cast<size_t>(diagnosticIndex)].reason = QStringLiteral("invalid-trimmed-face");
                    result.warnings << QStringLiteral(
                        "CAM-safe side notch %1 invalid as side-hole; omitted only this hole.")
                        .arg(sideHoleWires[static_cast<size_t>(i)].first);
                    repaired = true;
                }
            }

            if (!acceptedHoles.empty()) {
                const TopoDS_Shape acceptedCandidate =
                    makeTrimmedFaceWithSideHoles(surface, outerWire, acceptedHoles);
                if (validShape(acceptedCandidate)) {
                    candidate = acceptedCandidate;
                }
            } else if (repaired) {
                const TopoDS_Shape baseCandidate =
                    makeTrimmedFaceWithSideHoles(surface, outerWire, {});
                if (validShape(baseCandidate)) {
                    candidate = baseCandidate;
                }
            }
        }

        for (OuterSurfaceCamSafeHoleDiagnostic& diagnostic : sideHoleDiagnostics) {
            if (!diagnostic.accepted &&
                diagnostic.reason == QStringLiteral("wire-build-failed")) {
                result.warnings << QStringLiteral(
                    "CAM-safe side notch %1 invalid as side-hole; omitted only this hole.")
                    .arg(diagnostic.id);
            }
        }
        result.sideHoleDiagnostics = sideHoleDiagnostics;
    } else {
        BRepBuilderAPI_MakeFace faceMaker(
            surface,
            0.0,
            kTwoPi,
            0.0,
            input.developedLengthMm,
            Precision::Confusion());
        if (!faceMaker.IsDone()) {
            result.warnings << QStringLiteral("Failed to build CAM-safe full cylinder face.");
            return result;
        }
        candidate = faceMaker.Shape();
    }

    result.shape = candidate;
    if (!BRepCheck_Analyzer(result.shape).IsValid()) {
        BRepLib::BuildCurves3d(result.shape);
        BRepLib::SameParameter(result.shape, 1.0e-5, Standard_True);
        if (!BRepCheck_Analyzer(result.shape).IsValid()) {
            result.warnings << QStringLiteral("CAM-safe full cylinder failed BRep validation.");
            result.shape.Nullify();
            return result;
        }
    }

    result.faceCount = countShapeFaces(result.shape);
    result.cylindricalSurfaceCount = countCylindricalFaces(result.shape);
    result.camSafe = result.faceCount >= 1 && result.cylindricalSurfaceCount == result.faceCount;
    if (!result.camSafe) {
        result.warnings << QStringLiteral("CAM-safe full cylinder has unexpected face/surface count.");
    }
    return result;
}

} // namespace TubeCAD::Export
