#pragma once

#include <core/tube/TubeReferenceTypes.h>

namespace TubeCAD::Tube {

struct BendMarker {
    QString label;
    double sStartMm = 0.0;
    double sEndMm = 0.0;
    gp_Pnt startPoint;
    gp_Pnt endPoint;
    gp_Dir planeNormal{0, 0, 1};
    // Tube tangents at bend start/end; orient the sStart/sEnd rings.
    gp_Dir startTangent{1, 0, 0};
    gp_Dir endTangent{1, 0, 0};
    double clrMm = 0.0;
    double bendAngleDeg = 0.0;
};

std::vector<BendMarker> buildBendMarkers(
    const std::vector<ReferenceSegment>& orderedSegments);

// Centerline A->B as a polyline for viewer overlays. Arcs are subdivided so
// the sagitta of each step stays within chordErrorMm. Visualization only.
std::vector<gp_Pnt> sampleCenterlinePolyline(
    const std::vector<ReferenceSegment>& orderedSegments,
    double chordErrorMm);

// theta = 0 line on the OD: angularZero * outerRadius transported along the
// chain without twist on lines, rotated with the bend on arcs (Spec 03 §3).
std::vector<gp_Pnt> sampleThetaZeroLine(
    const std::vector<ReferenceSegment>& orderedSegments,
    const gp_Dir& angularZero,
    double outerRadiusMm,
    double chordErrorMm);

} // namespace TubeCAD::Tube
