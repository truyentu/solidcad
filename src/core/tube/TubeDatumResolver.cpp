#include "TubeDatumResolver.h"

#include <algorithm>
#include <cmath>

namespace TubeCAD::Tube {

DatumResult TubeDatumResolver::resolve(
    const std::vector<ReferenceSegment>& orderedSegments,
    double outerRadiusMm,
    const DatumOptions& options) const {
    DatumResult result;
    if (orderedSegments.empty()) {
        result.errorMessage = QStringLiteral(
            "Cannot resolve datum from an empty segment chain.");
        return result;
    }
    if (!std::isfinite(outerRadiusMm) || outerRadiusMm <= 0.0) {
        result.errorMessage = QStringLiteral(
            "Cannot resolve datum without a positive OD radius.");
        return result;
    }
    if (!std::isfinite(options.maxEndMiterAngleDeg) ||
        options.maxEndMiterAngleDeg < 0.0 ||
        options.maxEndMiterAngleDeg >= 90.0) {
        result.errorMessage = QStringLiteral(
            "Maximum end miter angle must be finite and in [0, 90) degrees.");
        return result;
    }

    result.datum.datumEndIndex = options.preferredDatumEndIndex < 0
        ? 0
        : options.preferredDatumEndIndex;
    if (result.datum.datumEndIndex != 0 && result.datum.datumEndIndex != 1) {
        result.errorMessage = QStringLiteral(
            "Preferred datum end index must be 0, 1, or -1.");
        return result;
    }
    result.orderedSegments = orderedSegments;
    if (result.datum.datumEndIndex == 1) {
        std::reverse(result.orderedSegments.begin(), result.orderedSegments.end());
        double accumulated = 0.0;
        for (auto& segment : result.orderedSegments) {
            std::swap(segment.startPoint, segment.endPoint);
            std::swap(segment.startTangent, segment.endTangent);
            segment.startTangent.Reverse();
            segment.endTangent.Reverse();
            if (segment.type == ReferenceSegmentType::Arc) {
                segment.signedSweepRad = -segment.signedSweepRad;
            }
            segment.sStartMm = accumulated;
            accumulated += segment.lengthMm;
            segment.sEndMm = accumulated;
        }
    }

    const ReferenceSegment& first = result.orderedSegments.front();
    result.datum.origin = first.startPoint;
    result.datum.feedDirection = first.startTangent;
    const double miterRad = options.maxEndMiterAngleDeg * M_PI / 180.0;
    const double overhang = outerRadiusMm * std::tan(miterRad);
    result.datum.allowedOverhangStartMm = overhang;
    result.datum.allowedOverhangEndMm = overhang;

    const ReferenceSegment* firstBend = nullptr;
    for (const ReferenceSegment& segment : result.orderedSegments) {
        if (segment.type == ReferenceSegmentType::Arc && segment.clrMm > 0.0) {
            firstBend = &segment;
            break;
        }
    }

    const gp_Vec feed(result.datum.feedDirection);
    if (firstBend == nullptr) {
        gp_Vec reference(0, 1, 0);
        if (std::abs(feed.Dot(reference)) > 0.99) {
            reference = gp_Vec(0, 0, 1);
        }
        gp_Vec zero = reference - feed * reference.Dot(feed);
        zero.Normalize();
        result.datum.angularZero = gp_Dir(zero);
        result.datum.angularPositive = gp_Dir(feed.Crossed(zero));
        result.datum.angularZeroSource = QStringLiteral("arbitrary");
        result.datum.ybcExportable = false;
        result.warnings << QStringLiteral(
            "No bend found in the chain; angular datum is arbitrary and YBC export is disabled.");
        result.success = true;
        return result;
    }

    gp_Vec extrados(firstBend->bendCenter, firstBend->startPoint);
    if (extrados.SquareMagnitude() <= 1.0e-18) {
        result.errorMessage = QStringLiteral(
            "First bend has a degenerate radius vector.");
        return result;
    }
    extrados.Normalize();
    const double residual = extrados.Dot(feed);
    if (std::abs(residual) > 1.0e-6) {
        result.warnings << QStringLiteral(
            "First bend extrados was orthogonalized against the feed tangent.");
        extrados -= feed * residual;
        if (extrados.SquareMagnitude() <= 1.0e-18) {
            result.errorMessage = QStringLiteral(
                "First bend extrados is parallel to the feed tangent.");
            return result;
        }
        extrados.Normalize();
    }

    result.datum.angularZero = gp_Dir(extrados);
    result.datum.angularPositive = gp_Dir(feed.Crossed(extrados));
    result.datum.angularZeroSource = QStringLiteral("firstBendExtrados");
    result.datum.ybcExportable = true;
    result.success = true;
    return result;
}

} // namespace TubeCAD::Tube
