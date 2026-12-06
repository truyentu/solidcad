#include "OuterSurfaceCutTopology.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Export {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double normalizeTheta(double theta) {
    while (theta < -kPi) {
        theta += kTwoPi;
    }
    while (theta > kPi) {
        theta -= kTwoPi;
    }
    return theta;
}

double developedDistance(const MaterialPoint& a, const MaterialPoint& b, double radiusMm) {
    double dtheta = b.thetaRad - a.thetaRad;
    while (dtheta > kPi) {
        dtheta -= kTwoPi;
    }
    while (dtheta < -kPi) {
        dtheta += kTwoPi;
    }
    const double ds = b.sMm - a.sMm;
    const double arc = radiusMm * dtheta;
    return std::sqrt(ds * ds + arc * arc);
}

void updateBounds(OuterSurfaceCutResult& result, double outerRadiusMm) {
    if (result.outerChain.materialPoints.empty()) {
        return;
    }

    result.stats.sMinMm = std::numeric_limits<double>::max();
    result.stats.sMaxMm = -std::numeric_limits<double>::max();
    result.stats.thetaMinRad = std::numeric_limits<double>::max();
    result.stats.thetaMaxRad = -std::numeric_limits<double>::max();
    result.stats.maxSourceSegmentLengthMm = 0.0;

    for (size_t i = 0; i < result.outerChain.materialPoints.size(); ++i) {
        const MaterialPoint& p = result.outerChain.materialPoints[i];
        result.stats.sMinMm = std::min(result.stats.sMinMm, p.sMm);
        result.stats.sMaxMm = std::max(result.stats.sMaxMm, p.sMm);
        result.stats.thetaMinRad = std::min(result.stats.thetaMinRad, p.thetaRad);
        result.stats.thetaMaxRad = std::max(result.stats.thetaMaxRad, p.thetaRad);
        if (i > 0) {
            result.stats.maxSourceSegmentLengthMm = std::max(
                result.stats.maxSourceSegmentLengthMm,
                developedDistance(result.outerChain.materialPoints[i - 1], p, outerRadiusMm));
        }
    }
    result.stats.thetaSpanRad = result.stats.thetaMaxRad - result.stats.thetaMinRad;
}

} // namespace

OuterSurfaceCutResult OuterSurfaceCutClassifier::classify(const OuterSurfaceCutInput& input) const {
    OuterSurfaceCutResult result;
    result.outerChain.id = input.sourceLoop.id;
    result.outerChain.sourceFeature = input.sourceFeature;
    result.outerChain.role = NotchLoopRole::Outer;
    result.stats.sourcePointCount = static_cast<int>(input.sourceLoop.materialPoints.size());
    result.stats.usesOuterSurfaceOnly = true;

    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0 ||
        !std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.stats.warnings << QStringLiteral("OD-only cut classifier received invalid tube dimensions.");
        return result;
    }

    for (MaterialPoint p : input.sourceLoop.materialPoints) {
        if (std::abs(p.radiusMm - input.outerRadiusMm) <= input.tolerances.outerRadiusBandMm) {
            p.radiusMm = input.outerRadiusMm;
            p.thetaRad = normalizeTheta(p.thetaRad);
            result.outerChain.materialPoints.push_back(p);
            result.outerChain.straightPreviewPoints.push_back(
                gp_Pnt(p.sMm, input.outerRadiusMm * std::cos(p.thetaRad), input.outerRadiusMm * std::sin(p.thetaRad)));
        }
    }

    result.stats.outerCandidatePointCount = static_cast<int>(result.outerChain.materialPoints.size());
    result.stats.droppedPointCount = result.stats.sourcePointCount - result.stats.outerCandidatePointCount;
    result.stats.chainCount = result.outerChain.materialPoints.empty() ? 0 : 1;
    result.stats.droppedPointRatio = result.stats.sourcePointCount > 0
        ? static_cast<double>(result.stats.droppedPointCount) /
          static_cast<double>(result.stats.sourcePointCount)
        : 0.0;
    if (result.stats.droppedPointRatio > input.tolerances.maxDroppedPointRatio) {
        result.stats.classificationRejected = true;
        result.stats.kind = OuterSurfaceCutKind::Unknown;
        result.stats.isClosed = false;
        result.stats.warnings << QStringLiteral(
            "OD-only cut classifier dropped %1 of %2 points (ratio %3 > %4); "
            "classification rejected instead of proceeding on survivors.")
            .arg(result.stats.droppedPointCount)
            .arg(result.stats.sourcePointCount)
            .arg(result.stats.droppedPointRatio, 0, 'f', 4)
            .arg(input.tolerances.maxDroppedPointRatio, 0, 'f', 4);
        return result;
    }


    result.outerChain.mappingFailureCount = result.stats.droppedPointCount;
    result.outerChain.radiusAverageMm = input.outerRadiusMm;
    updateBounds(result, input.outerRadiusMm);
    result.outerChain.sMinMm = result.stats.sMinMm;
    result.outerChain.sMaxMm = result.stats.sMaxMm;
    result.outerChain.thetaMinRad = result.stats.thetaMinRad;
    result.outerChain.thetaMaxRad = result.stats.thetaMaxRad;
    result.outerChain.thetaSpanRad = result.stats.thetaSpanRad;

    result.stats.touchesStart = result.stats.outerCandidatePointCount > 0 &&
        result.stats.sMinMm <= input.tolerances.endTouchMm;
    result.stats.touchesEnd = result.stats.outerCandidatePointCount > 0 &&
        input.developedLengthMm - result.stats.sMaxMm <= input.tolerances.endTouchMm;
    result.stats.isClosed = !result.stats.touchesStart && !result.stats.touchesEnd;

    const double axialSpanMm = result.stats.sMaxMm - result.stats.sMinMm;
    const bool fullWrapCandidate =
        result.stats.thetaSpanRad >= input.tolerances.fullWrapThetaSpanRad &&
        axialSpanMm <= input.outerRadiusMm * input.tolerances.fullWrapAxialSpanRadiusFactor;

    if (result.stats.touchesStart && !result.stats.touchesEnd && fullWrapCandidate) {
        result.stats.kind = OuterSurfaceCutKind::FullWrapStartCope;
        result.stats.isClosed = true;
    } else if (result.stats.touchesEnd && !result.stats.touchesStart && fullWrapCandidate) {
        result.stats.kind = OuterSurfaceCutKind::FullWrapEndCope;
        result.stats.isClosed = true;
    } else if (result.stats.touchesStart && result.stats.touchesEnd) {
        result.stats.kind = OuterSurfaceCutKind::ThroughSlot;
    } else if (result.stats.touchesStart) {
        result.stats.kind = OuterSurfaceCutKind::StartOpenSlot;
    } else if (result.stats.touchesEnd) {
        result.stats.kind = OuterSurfaceCutKind::EndOpenSlot;
    } else {
        result.stats.kind = OuterSurfaceCutKind::ClosedSideHole;
        result.stats.isClosed = true;
    }

    if (result.stats.outerCandidatePointCount < 3) {
        result.stats.kind = OuterSurfaceCutKind::Unknown;
        result.stats.isClosed = false;
        result.stats.warnings << QStringLiteral("OD-only cut classifier found fewer than three outer-surface points.");
    }
    return result;
}

} // namespace TubeCAD::Export
