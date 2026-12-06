#include "TubeConversionOverlay.h"

#include <gp_Ax1.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Tube {

std::vector<BendMarker> buildBendMarkers(
    const std::vector<ReferenceSegment>& orderedSegments) {
    std::vector<BendMarker> markers;
    int index = 0;
    for (const ReferenceSegment& segment : orderedSegments) {
        if (segment.type != ReferenceSegmentType::Arc) {
            continue;
        }
        BendMarker marker;
        marker.label = QStringLiteral("bend_%1").arg(++index);
        marker.sStartMm = segment.sStartMm;
        marker.sEndMm = segment.sEndMm;
        marker.startPoint = segment.startPoint;
        marker.endPoint = segment.endPoint;
        marker.planeNormal = segment.bendPlaneNormal;
        marker.startTangent = segment.startTangent;
        marker.endTangent = segment.endTangent;
        marker.clrMm = segment.clrMm;
        marker.bendAngleDeg = std::abs(segment.signedSweepRad) * 180.0 / M_PI;
        markers.push_back(marker);
    }
    return markers;
}

std::vector<gp_Pnt> sampleCenterlinePolyline(
    const std::vector<ReferenceSegment>& orderedSegments,
    double chordErrorMm) {
    std::vector<gp_Pnt> points;
    if (orderedSegments.empty()) {
        return points;
    }
    points.push_back(orderedSegments.front().startPoint);
    for (const ReferenceSegment& segment : orderedSegments) {
        if (segment.type != ReferenceSegmentType::Arc || segment.clrMm <= 0.0) {
            points.push_back(segment.endPoint);
            continue;
        }
        // Sagitta r(1 - cos(step/2)) <= chordError  ->  step <= 2 acos(1 - e/r).
        const double ratio = std::min(1.0, std::max(0.0, chordErrorMm / segment.clrMm));
        const double maxStep = std::max(1.0e-3, 2.0 * std::acos(1.0 - ratio));
        const double sweep = std::abs(segment.signedSweepRad);
        const int steps = std::max(1, static_cast<int>(std::ceil(sweep / maxStep)));
        const gp_Ax1 axis(segment.bendCenter, segment.bendPlaneNormal);
        for (int i = 1; i < steps; ++i) {
            const double angle = segment.signedSweepRad * i / steps;
            points.push_back(segment.startPoint.Rotated(axis, angle));
        }
        points.push_back(segment.endPoint);
    }
    return points;
}

std::vector<gp_Pnt> sampleThetaZeroLine(
    const std::vector<ReferenceSegment>& orderedSegments,
    const gp_Dir& angularZero,
    double outerRadiusMm,
    double chordErrorMm) {
    std::vector<gp_Pnt> points;
    if (orderedSegments.empty()) {
        return points;
    }
    gp_Vec offset = gp_Vec(angularZero) * outerRadiusMm;
    points.push_back(orderedSegments.front().startPoint.Translated(offset));
    for (const ReferenceSegment& segment : orderedSegments) {
        if (segment.type != ReferenceSegmentType::Arc || segment.clrMm <= 0.0) {
            points.push_back(segment.endPoint.Translated(offset));
            continue;
        }
        // Outermost radius bounds the sagitta for both centerline and OD line.
        const double radius = segment.clrMm + outerRadiusMm;
        const double ratio = std::min(1.0, std::max(0.0, chordErrorMm / radius));
        const double maxStep = std::max(1.0e-3, 2.0 * std::acos(1.0 - ratio));
        const double sweep = std::abs(segment.signedSweepRad);
        const int steps = std::max(1, static_cast<int>(std::ceil(sweep / maxStep)));
        const gp_Ax1 axis(segment.bendCenter, segment.bendPlaneNormal);
        const gp_Ax1 direction(gp_Pnt(0, 0, 0), segment.bendPlaneNormal);
        for (int i = 1; i < steps; ++i) {
            const double angle = segment.signedSweepRad * i / steps;
            points.push_back(segment.startPoint.Rotated(axis, angle)
                                 .Translated(offset.Rotated(direction, angle)));
        }
        offset.Rotate(direction, segment.signedSweepRad);
        points.push_back(segment.endPoint.Translated(offset));
    }
    return points;
}

} // namespace TubeCAD::Tube
