#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct OuterSurfaceLaserPathInput {
    QString id;
    MaterialNotchLoop outerLoop;
    double outerRadiusMm=0;
    double developedLengthMm=0;
    int sampleCount=96;
    bool closed=true;
};

struct OuterSurfaceLaserPathResult {
    OuterSurfaceLaserPathStats path;
    QStringList warnings;
};

class OuterSurfaceLaserPathBuilder {
public:
    OuterSurfaceLaserPathResult build(const OuterSurfaceLaserPathInput& input) const;
};

} // namespace TubeCAD::Export
