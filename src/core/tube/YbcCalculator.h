#pragma once

#include "TubeReferenceTypes.h"

#include <QStringList>
#include <vector>

namespace TubeCAD::Tube {

struct BendGeometry {
    int index = 0;
    double feedBeforeMm = 0.0;
    double bendAngleRad = 0.0;
    double planeRotationToNextRad = 0.0;
    double clrMm = 0.0;
    double arcLengthMm = 0.0;
    gp_Pnt center;
    gp_Dir planeNormal;
};

struct YbcRowExact {
    double yMm = 0.0;
    double bDeg = 0.0;
    double cDeg = 0.0;
    double larcMm = 0.0;
    double radiusMm = 0.0;
};

struct YbcResult {
    std::vector<BendGeometry> bends;
    std::vector<YbcRowExact> rows;
    double totalLengthMm = 0.0;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class YbcCalculator {
public:
    YbcResult calculate(const std::vector<ReferenceSegment>& orderedSegments,
                        const TubeDatum& datum) const;
};

} // namespace TubeCAD::Tube
