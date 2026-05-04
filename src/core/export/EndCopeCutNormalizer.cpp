#include "EndCopeCutNormalizer.h"

#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {

namespace {

constexpr double kFullWrapThetaSpanRad = 4.5;
constexpr double kCutExtensionMm = 50.0;

bool validRadii(double ro, double ri) {
    return std::isfinite(ro) && std::isfinite(ri) && ro > 0.0 && ri >= 0.0 && ro > ri;
}

bool validMaterialPoints(const std::vector<MaterialPoint>& points) {
    return std::all_of(points.begin(), points.end(), [](const MaterialPoint& point) {
        return std::isfinite(point.sMm) &&
               std::isfinite(point.thetaRad) &&
               std::isfinite(point.radiusMm);
    });
}

struct LoopBounds {
    double sMin = std::numeric_limits<double>::max();
    double sMax = -std::numeric_limits<double>::max();
    double thetaMin = std::numeric_limits<double>::max();
    double thetaMax = -std::numeric_limits<double>::max();
};

LoopBounds boundsOf(const std::vector<MaterialPoint>& points) {
    LoopBounds bounds;
    for (const MaterialPoint& point : points) {
        bounds.sMin = std::min(bounds.sMin, point.sMm);
        bounds.sMax = std::max(bounds.sMax, point.sMm);
        bounds.thetaMin = std::min(bounds.thetaMin, point.thetaRad);
        bounds.thetaMax = std::max(bounds.thetaMax, point.thetaRad);
    }
    return bounds;
}

std::vector<MaterialPoint> sortedByTheta(std::vector<MaterialPoint> points) {
    std::sort(points.begin(), points.end(), [](const MaterialPoint& a, const MaterialPoint& b) {
        return a.thetaRad < b.thetaRad;
    });
    return points;
}

gp_Pnt straightPointAtLocal(double s, double theta, double r) {
    return gp_Pnt(s, r * std::cos(theta), r * std::sin(theta));
}

TopoDS_Wire makeSectionWire(const std::vector<MaterialPoint>& points,
                            double sectionRadius,
                            std::optional<double> fixedS) {
    BRepBuilderAPI_MakePolygon polygon;
    for (const MaterialPoint& point : points) {
        polygon.Add(straightPointAtLocal(
            fixedS.value_or(point.sMm),
            point.thetaRad,
            sectionRadius));
    }
    polygon.Close();
    if (!polygon.IsDone()) {
        return TopoDS_Wire();
    }
    return polygon.Wire();
}

} // namespace

std::optional<EndCopeSide> EndCopeCutNormalizer::classify(
    const MappedNotchLoop& loop,
    double developedLengthMm,
    double outerRadiusMm) const {
    if (loop.materialPoints.size() < 3 ||
        !std::isfinite(developedLengthMm) ||
        developedLengthMm <= 0.0 ||
        !std::isfinite(outerRadiusMm) ||
        outerRadiusMm <= 0.0) {
        return std::nullopt;
    }

    const LoopBounds bounds = boundsOf(loop.materialPoints);
    const double thetaSpan = bounds.thetaMax - bounds.thetaMin;
    const double endProximityMm = outerRadiusMm * 2.0;
    if (thetaSpan < kFullWrapThetaSpanRad) {
        return std::nullopt;
    }

    if (bounds.sMin <= endProximityMm) {
        return EndCopeSide::Start;
    }

    if (developedLengthMm - bounds.sMax <= endProximityMm) {
        return EndCopeSide::End;
    }

    return std::nullopt;
}

gp_Pnt EndCopeCutNormalizer::straightPointAt(double s, double theta, double r) const {
    return gp_Pnt(s, r * std::cos(theta), r * std::sin(theta));
}

NormalizedCut EndCopeCutNormalizer::buildCuttingTool(
    const NotchLoop& loop,
    const std::vector<MaterialPoint>& materialLoop,
    double outerRadiusMm,
    double innerRadiusMm,
    double developedLengthMm,
    EndCopeSide side,
    CutNormalizationMode mode) const {
    NormalizedCut out;
    out.id = loop.id;
    out.mode = mode;

    if (mode != CutNormalizationMode::NormalToTubeSurface) {
        out.warnings << QStringLiteral("PreserveOriginalFaceAngle is not implemented for end coping; using normalToTubeSurface.");
        out.mode = CutNormalizationMode::NormalToTubeSurface;
    }

    if (materialLoop.size() < 3) {
        out.warnings << QStringLiteral("End cope loop has insufficient points.");
    }
    if (!validRadii(outerRadiusMm, innerRadiusMm)) {
        out.warnings << QStringLiteral("Invalid tube radii for end cope normalization.");
    }
    if (!std::isfinite(developedLengthMm) || developedLengthMm <= 0.0) {
        out.warnings << QStringLiteral("Invalid developed length for end cope normalization.");
    }
    if (!validMaterialPoints(materialLoop)) {
        out.warnings << QStringLiteral("End cope loop has invalid material points.");
    }
    if (!out.warnings.isEmpty()) {
        return out;
    }

    const double cutterRadius = outerRadiusMm + 2.0;
    const double extension = std::max(kCutExtensionMm, outerRadiusMm * 2.0);
    const double endS = side == EndCopeSide::Start
        ? developedLengthMm + extension
        : -extension;

    const std::vector<MaterialPoint> ordered = sortedByTheta(materialLoop);
    const TopoDS_Wire boundaryWire = makeSectionWire(ordered, cutterRadius, std::nullopt);
    const TopoDS_Wire endWire = makeSectionWire(ordered, cutterRadius, endS);
    if (boundaryWire.IsNull() || endWire.IsNull()) {
        out.warnings << QStringLiteral("Failed to build end cope section wires.");
        return out;
    }

    BRepOffsetAPI_ThruSections loft(true, false, kDistanceToleranceMm);
    loft.AddWire(boundaryWire);
    loft.AddWire(endWire);
    loft.CheckCompatibility(false);
    loft.Build();

    if (!loft.IsDone() || loft.Shape().IsNull()) {
        out.warnings << QStringLiteral("Failed to loft end cope cutting tool.");
        return out;
    }

    out.cuttingTool = loft.Shape();
    return out;
}

} // namespace TubeCAD::Export
