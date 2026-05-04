#include "OuterSurfaceAnalyticCylinderPreviewBuilder.h"

#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Surface.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Precision.hxx>
#include <Standard_TypeDef.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {

constexpr double kTwoPi = 2.0 * M_PI;
constexpr int kBaseStripCount = 48;
constexpr size_t kMaxSideHoleStopsPerLoop = 24;

struct SideHoleUv {
    std::vector<gp_Pnt2d> points;
    double uCenter=0.0;
};

struct SurfaceSpan {
    double low0=0.0;
    double low1=0.0;
    double high0=0.0;
    double high1=0.0;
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

double circularMeanTheta(const std::vector<MaterialPoint>& points) {
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : points) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    return normalizeTheta(std::atan2(sinSum, cosSum));
}

double chooseSeamOffset(const OuterSurfaceAnalyticCylinderPreviewInput& input) {
    if (input.sideNotches.empty()) {
        return 0.0;
    }
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        const double center = circularMeanTheta(path.developedPoints);
        sinSum += std::sin(center + M_PI);
        cosSum += std::cos(center + M_PI);
    }
    return normalizeTheta(std::atan2(sinSum, cosSum));
}

gp_Pnt2d uvPoint(const MaterialPoint& point, double seamOffset) {
    return gp_Pnt2d(normalizeTheta(point.thetaRad - seamOffset), point.sMm);
}

double clampToSpan(double value, double low, double high) {
    return std::clamp(value, std::min(low, high), std::max(low, high));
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

TopoDS_Wire makeEndCopeOuterBoundary(const OuterSurfaceAnalyticCylinderPreviewInput& input,
                                     const Handle(Geom_CylindricalSurface)& surface,
                                     double seamOffset) {
    const std::vector<gp_Pnt2d> start = input.startCope
        ? sortedFullWrapUv(*input.startCope, seamOffset, 0.0)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, 0.0), gp_Pnt2d(kTwoPi, 0.0)};
    const std::vector<gp_Pnt2d> end = input.endCope
        ? sortedFullWrapUv(*input.endCope, seamOffset, input.developedLengthMm)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, input.developedLengthMm), gp_Pnt2d(kTwoPi, input.developedLengthMm)};

    std::vector<gp_Pnt2d> boundary = start;
    boundary.push_back(gp_Pnt2d(kTwoPi, end.back().Y()));
    for (auto it = end.rbegin(); it != end.rend(); ++it) {
        boundary.push_back(*it);
    }
    boundary.push_back(gp_Pnt2d(0.0, start.front().Y()));

    return makePcurveWire(boundary, surface);
}

double interpolateYAtU(const std::vector<gp_Pnt2d>& points, double u) {
    if (points.empty()) {
        return 0.0;
    }
    if (u <= points.front().X()) {
        return points.front().Y();
    }
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        const double u0 = points[i].X();
        const double u1 = points[i + 1].X();
        if (u >= u0 && u <= u1) {
            const double span = u1 - u0;
            const double f = std::abs(span) <= 1.0e-9 ? 0.0 : (u - u0) / span;
            return points[i].Y() + (points[i + 1].Y() - points[i].Y()) * f;
        }
    }
    return points.back().Y();
}

SideHoleUv makeSideHoleUv(const OuterSurfaceLaserPathStats& path,
                          double seamOffset,
                          QStringList& warnings) {
    SideHoleUv hole;
    if (path.developedPoints.size() < 4) {
        warnings << QStringLiteral("Analytic side notch needs at least four laser path points.");
        return hole;
    }

    std::vector<gp_Pnt2d> shifted;
    shifted.reserve(path.developedPoints.size());
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : path.developedPoints) {
        const gp_Pnt2d uv = uvPoint(point, seamOffset);
        shifted.push_back(uv);
        sinSum += std::sin(uv.X());
        cosSum += std::cos(uv.X());
    }

    hole.uCenter = normalizeTheta(std::atan2(sinSum, cosSum));
    hole.points.reserve(shifted.size());
    double uMin = std::numeric_limits<double>::max();
    double uMax = -std::numeric_limits<double>::max();
    for (const gp_Pnt2d& point : shifted) {
        const double unwrappedU = unwrapNear(point.X(), hole.uCenter);
        hole.points.push_back(gp_Pnt2d(unwrappedU, point.Y()));
        uMin = std::min(uMin, unwrappedU);
        uMax = std::max(uMax, unwrappedU);
    }

    if (uMax - uMin > M_PI) {
        warnings << QStringLiteral("side notch theta span crosses analytic seam");
        hole.points.clear();
    }
    return hole;
}

std::optional<std::pair<double, double>> vIntervalAtU(const SideHoleUv& hole, double u) {
    if (hole.points.size() < 3) {
        return std::nullopt;
    }

    const double unwrappedU = unwrapNear(u, hole.uCenter);
    std::vector<double> intersections;
    intersections.reserve(4);
    for (size_t i = 0, j = hole.points.size() - 1; i < hole.points.size(); j = i++) {
        const gp_Pnt2d& a = hole.points[j];
        const gp_Pnt2d& b = hole.points[i];
        const bool crosses = (a.X() <= unwrappedU && b.X() > unwrappedU) ||
                             (b.X() <= unwrappedU && a.X() > unwrappedU);
        if (!crosses || std::abs(b.X() - a.X()) <= kDistanceToleranceMm) {
            continue;
        }
        const double f = (unwrappedU - a.X()) / (b.X() - a.X());
        intersections.push_back(a.Y() + (b.Y() - a.Y()) * f);
    }
    if (intersections.size() < 2) {
        return std::nullopt;
    }
    std::sort(intersections.begin(), intersections.end());
    return std::make_pair(intersections.front(), intersections.back());
}

void addSideHoleUStops(std::vector<double>& stops, const SideHoleUv& hole) {
    std::vector<double> holeStops;
    holeStops.reserve(hole.points.size());
    for (const gp_Pnt2d& point : hole.points) {
        const double normalized = normalizeTheta(point.X());
        if (normalized > kDistanceToleranceMm && normalized < kTwoPi - kDistanceToleranceMm) {
            holeStops.push_back(normalized);
        }
    }
    std::sort(holeStops.begin(), holeStops.end());
    holeStops.erase(std::unique(holeStops.begin(), holeStops.end(), [](double a, double b) {
        return std::abs(a - b) <= 1.0e-5;
    }), holeStops.end());

    if (holeStops.size() <= kMaxSideHoleStopsPerLoop) {
        stops.insert(stops.end(), holeStops.begin(), holeStops.end());
        return;
    }
    for (size_t i = 0; i < kMaxSideHoleStopsPerLoop; ++i) {
        const size_t index = static_cast<size_t>(std::llround(
            static_cast<double>(i) * static_cast<double>(holeStops.size() - 1) /
            static_cast<double>(kMaxSideHoleStopsPerLoop - 1)));
        stops.push_back(holeStops[index]);
    }
}

std::vector<double> buildUStops(const std::vector<SideHoleUv>& sideHoles) {
    std::vector<double> stops;
    stops.reserve(static_cast<size_t>(kBaseStripCount + 2));
    stops.push_back(0.0);
    stops.push_back(kTwoPi);
    for (int i = 1; i < kBaseStripCount; ++i) {
        stops.push_back(kTwoPi * static_cast<double>(i) / static_cast<double>(kBaseStripCount));
    }
    for (const SideHoleUv& hole : sideHoles) {
        addSideHoleUStops(stops, hole);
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

bool addAnalyticSpanFace(BRep_Builder& builder,
                         TopoDS_Compound& compound,
                         const Handle(Geom_CylindricalSurface)& surface,
                         double u0,
                         double u1,
                         const SurfaceSpan& span,
                         QStringList& warnings,
                         int& faceCount) {
    if (std::min(span.high0, span.high1) - std::max(span.low0, span.low1) <= kDistanceToleranceMm) {
        return true;
    }

    const std::vector<gp_Pnt2d> boundary = {
        gp_Pnt2d(u0, span.low0),
        gp_Pnt2d(u1, span.low1),
        gp_Pnt2d(u1, span.high1),
        gp_Pnt2d(u0, span.high0),
        gp_Pnt2d(u0, span.low0)
    };
    const TopoDS_Wire wire = makePcurveWire(boundary, surface);
    if (wire.IsNull()) {
        warnings << QStringLiteral("Failed to build analytic strip boundary wire.");
        return false;
    }
    BRepBuilderAPI_MakeFace faceMaker(surface, wire, Standard_True);
    if (!faceMaker.IsDone()) {
        warnings << QStringLiteral("Failed to build analytic strip face.");
        return false;
    }
    TopoDS_Shape face = faceMaker.Shape();
    BRepLib::BuildCurves3d(face);
    BRepLib::SameParameter(face, 1.0e-5, Standard_True);
    if (!BRepCheck_Analyzer(face).IsValid()) {
        warnings << QStringLiteral("Analytic strip face failed BRep validation.");
        return false;
    }
    builder.Add(compound, face);
    ++faceCount;
    return true;
}

TopoDS_Shape makeStripPreview(const OuterSurfaceAnalyticCylinderPreviewInput& input,
                              const Handle(Geom_CylindricalSurface)& surface,
                              double seamOffset,
                              QStringList& warnings) {
    const std::vector<gp_Pnt2d> start = input.startCope
        ? sortedFullWrapUv(*input.startCope, seamOffset, 0.0)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, 0.0), gp_Pnt2d(kTwoPi, 0.0)};
    const std::vector<gp_Pnt2d> end = input.endCope
        ? sortedFullWrapUv(*input.endCope, seamOffset, input.developedLengthMm)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, input.developedLengthMm), gp_Pnt2d(kTwoPi, input.developedLengthMm)};

    std::vector<SideHoleUv> sideHoles;
    sideHoles.reserve(input.sideNotches.size());
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        SideHoleUv hole = makeSideHoleUv(path, seamOffset, warnings);
        if (hole.points.empty()) {
            return TopoDS_Shape();
        }
        sideHoles.push_back(std::move(hole));
    }

    const std::vector<double> uStops = buildUStops(sideHoles);
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    int faceCount = 0;
    for (size_t i = 0; i + 1 < uStops.size(); ++i) {
        const double u0 = uStops[i];
        const double u1 = uStops[i + 1];
        if (u1 - u0 <= 1.0e-7) {
            continue;
        }
        const double uc = 0.5 * (u0 + u1);
        const double start0 = interpolateYAtU(start, u0);
        const double start1 = interpolateYAtU(start, u1);
        const double end0 = interpolateYAtU(end, u0);
        const double end1 = interpolateYAtU(end, u1);
        if (std::min(end0, end1) - std::max(start0, start1) <= kDistanceToleranceMm) {
            continue;
        }

        std::vector<SurfaceSpan> spans{{start0, start1, end0, end1}};
        for (const SideHoleUv& hole : sideHoles) {
            const std::optional<std::pair<double, double>> activeInterval = vIntervalAtU(hole, uc);
            if (!activeInterval) {
                continue;
            }

            std::optional<std::pair<double, double>> interval0 = vIntervalAtU(hole, u0);
            std::optional<std::pair<double, double>> interval1 = vIntervalAtU(hole, u1);
            if (!interval0) {
                interval0 = activeInterval;
            }
            if (!interval1) {
                interval1 = activeInterval;
            }
            if (!interval0 || !interval1) {
                continue;
            }

            std::vector<SurfaceSpan> clippedSpans;
            clippedSpans.reserve(spans.size() + 1);
            for (const SurfaceSpan& span : spans) {
                const double holeLow0 = clampToSpan(interval0->first, span.low0, span.high0);
                const double holeLow1 = clampToSpan(interval1->first, span.low1, span.high1);
                const double holeHigh0 = clampToSpan(interval0->second, span.low0, span.high0);
                const double holeHigh1 = clampToSpan(interval1->second, span.low1, span.high1);

                const double spanMidLow = 0.5 * (span.low0 + span.low1);
                const double spanMidHigh = 0.5 * (span.high0 + span.high1);
                const double holeMidLow = 0.5 * (holeLow0 + holeLow1);
                const double holeMidHigh = 0.5 * (holeHigh0 + holeHigh1);
                if (holeMidHigh <= spanMidLow + kDistanceToleranceMm ||
                    holeMidLow >= spanMidHigh - kDistanceToleranceMm) {
                    clippedSpans.push_back(span);
                    continue;
                }

                clippedSpans.push_back({span.low0, span.low1, holeLow0, holeLow1});
                clippedSpans.push_back({holeHigh0, holeHigh1, span.high0, span.high1});
            }
            spans = std::move(clippedSpans);
        }

        for (const SurfaceSpan& span : spans) {
            if (!addAnalyticSpanFace(builder, compound, surface, u0, u1, span, warnings, faceCount)) {
                return TopoDS_Shape();
            }
        }
    }

    if (faceCount == 0) {
        warnings << QStringLiteral("Analytic strip preview did not create any faces.");
        return TopoDS_Shape();
    }
    return compound;
}

Handle(Geom_CylindricalSurface) makeCylinderSurface(double radiusMm, double seamOffset) {
    // Straight tube axis is X. OCCT cylinder V parameter follows Ax3 main direction.
    const double c = std::cos(seamOffset);
    const double s = std::sin(seamOffset);
    gp_Ax3 axis(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0), gp_Dir(0.0, c, s));
    return new Geom_CylindricalSurface(axis, radiusMm);
}

} // namespace

OuterSurfaceAnalyticCylinderPreviewResult OuterSurfaceAnalyticCylinderPreviewBuilder::build(
    const OuterSurfaceAnalyticCylinderPreviewInput& input) const {
    OuterSurfaceAnalyticCylinderPreviewResult result;
    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0 ||
        !std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Invalid dimensions for analytic cylinder preview.");
        return result;
    }

    const double seamOffset = chooseSeamOffset(input);
    const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, seamOffset);
    TopoDS_Shape candidate;
    if (input.startCope || input.endCope || !input.sideNotches.empty()) {
        candidate = makeStripPreview(input, surface, seamOffset, result.warnings);
        if (candidate.IsNull()) {
            return result;
        }
    } else {
        BRepBuilderAPI_MakeFace faceMaker(
            surface,
            0.0,
            kTwoPi,
            0.0,
            input.developedLengthMm,
            Precision::Confusion());
        if (!faceMaker.IsDone()) {
            result.warnings << QStringLiteral("Failed to build analytic cylinder face.");
            return result;
        }
        candidate = faceMaker.Shape();
    }

    result.shape = candidate;
    BRepLib::SameParameter(result.shape, 1.0e-5, Standard_True);
    if (!BRepCheck_Analyzer(result.shape).IsValid()) {
        result.warnings << QStringLiteral("Analytic cylinder face failed BRep validation.");
        result.shape.Nullify();
        return result;
    }

    result.usedAnalyticCylinder = true;
    return result;
}

} // namespace TubeCAD::Export
