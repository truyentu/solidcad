#pragma once

#include <QJsonObject>

namespace TubeCAD::Tube {

/// Mọi ngưỡng có tên dùng cho STEP bent-to-straight. Spec 04 §7 và §3.1(d).
/// Không thêm hằng số tolerance rải rác trong thuật toán.
struct ToleranceProfile {
    // Spec 04 §7 — profile nominal
    double endpointJoinMm = 0.01;
    double tangentContinuityDeg = 0.01;
    double samplingChordMm = 0.01;
    double boundaryDeviationMm = 0.05;
    double clockingDeg = 0.05;

    // Spec 04 §3.1(d) — gỡ từ OuterSurfaceCutTopology.cpp
    double outerRadiusBandMm = 0.75;              // was kOuterRadiusToleranceMm
    double endTouchMm = 2.0;                      // was kEndTouchToleranceMm
    double fullWrapThetaSpanRad = 4.5;            // was literal 4.5
    double fullWrapAxialSpanRadiusFactor = 3.0;   // was literal 3.0

    // Spec 04 §3.1(c) — cổng mới
    double maxDroppedPointRatio = 0.02;

    QJsonObject toJson() const;
    static ToleranceProfile defaults();
};

} // namespace TubeCAD::Tube
