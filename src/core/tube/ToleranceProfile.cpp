#include "ToleranceProfile.h"

namespace TubeCAD::Tube {

ToleranceProfile ToleranceProfile::defaults() {
    return ToleranceProfile{};
}

QJsonObject ToleranceProfile::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("endpointJoinMm"), endpointJoinMm);
    o.insert(QStringLiteral("tangentContinuityDeg"), tangentContinuityDeg);
    o.insert(QStringLiteral("samplingChordMm"), samplingChordMm);
    o.insert(QStringLiteral("boundaryDeviationMm"), boundaryDeviationMm);
    o.insert(QStringLiteral("clockingDeg"), clockingDeg);
    o.insert(QStringLiteral("outerRadiusBandMm"), outerRadiusBandMm);
    o.insert(QStringLiteral("endTouchMm"), endTouchMm);
    o.insert(QStringLiteral("fullWrapThetaSpanRad"), fullWrapThetaSpanRad);
    o.insert(QStringLiteral("fullWrapAxialSpanRadiusFactor"), fullWrapAxialSpanRadiusFactor);
    o.insert(QStringLiteral("maxDroppedPointRatio"), maxDroppedPointRatio);
    return o;
}

} // namespace TubeCAD::Tube
