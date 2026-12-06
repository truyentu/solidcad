#include "YbcCalculator.h"

#include <cmath>

namespace TubeCAD::Tube {
namespace {

constexpr double kRadToDeg = 180.0 / M_PI;

double planeRotationRad(const gp_Dir& previousNormal,
                        const gp_Dir& currentNormal,
                        const gp_Dir& connectingTangent) {
    const gp_Vec previous(previousNormal);
    const gp_Vec current(currentNormal);
    const gp_Vec tangent(connectingTangent);
    return std::atan2(
        previous.Crossed(current).Dot(tangent),
        previous.Dot(current));
}

void canonicalizeBend(gp_Dir& normal, double& sweepRad) {
    if (sweepRad < 0.0) {
        normal = normal.Reversed();
        sweepRad = -sweepRad;
    }
}

} // namespace

YbcResult YbcCalculator::calculate(
    const std::vector<ReferenceSegment>& orderedSegments,
    const TubeDatum& datum) const {
    YbcResult result;
    if (orderedSegments.empty()) {
        result.errorMessage = QStringLiteral(
            "Cannot compute YBC from an empty chain.");
        return result;
    }
    if (!datum.ybcExportable) {
        result.errorMessage = QStringLiteral(
            "Datum is not YBC-exportable (angularZeroSource=%1).")
            .arg(datum.angularZeroSource);
        return result;
    }

    double pendingStraightMm = 0.0;
    bool hasPreviousBend = false;
    gp_Dir previousNormal;
    gp_Dir connectingTangent = datum.feedDirection;
    std::vector<gp_Dir> incomingTangents;

    for (const ReferenceSegment& source : orderedSegments) {
        if (!std::isfinite(source.lengthMm) || source.lengthMm < 0.0) {
            result.errorMessage = QStringLiteral(
                "Chain contains a segment with an invalid length.");
            return result;
        }
        result.totalLengthMm += source.lengthMm;

        if (source.type == ReferenceSegmentType::Line) {
            pendingStraightMm += source.lengthMm;
            connectingTangent = source.endTangent;
            continue;
        }
        if (source.type != ReferenceSegmentType::Arc ||
            source.clrMm <= 0.0 ||
            !std::isfinite(source.signedSweepRad) ||
            std::abs(source.signedSweepRad) <= 1.0e-12) {
            result.errorMessage = QStringLiteral(
                "Chain contains an invalid bend segment.");
            return result;
        }

        gp_Dir normal = source.bendPlaneNormal;
        double sweep = source.signedSweepRad;
        canonicalizeBend(normal, sweep);
        const double arcLength = source.clrMm * sweep;

        BendGeometry bend;
        bend.index = static_cast<int>(result.bends.size());
        bend.feedBeforeMm = pendingStraightMm;
        bend.bendAngleRad = sweep;
        bend.clrMm = source.clrMm;
        bend.arcLengthMm = arcLength;
        bend.center = source.bendCenter;
        bend.planeNormal = normal;
        if (hasPreviousBend) {
            result.bends.back().planeRotationToNextRad = planeRotationRad(
                previousNormal, normal, connectingTangent);
        }
        result.bends.push_back(bend);
        incomingTangents.push_back(connectingTangent);
        pendingStraightMm = 0.0;
        previousNormal = normal;
        hasPreviousBend = true;
        connectingTangent = source.endTangent;
    }

    if (result.bends.empty()) {
        result.errorMessage = QStringLiteral(
            "Chain contains no bend suitable for YBC export.");
        return result;
    }

    for (std::size_t i = 0; i < result.bends.size(); ++i) {
        YbcRowExact row;
        row.yMm = result.bends[i].feedBeforeMm;
        row.bDeg = result.bends[i].bendAngleRad * kRadToDeg;
        row.cDeg = result.bends[i].planeRotationToNextRad * kRadToDeg;
        row.larcMm = result.bends[i].arcLengthMm;
        row.radiusMm = result.bends[i].clrMm;
        result.rows.push_back(row);
    }

    YbcRowExact tail;
    tail.yMm = pendingStraightMm;
    result.rows.push_back(tail);
    result.success = true;
    return result;
}

} // namespace TubeCAD::Tube
