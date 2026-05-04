#pragma once

#include "EndCopeCutNormalizer.h"
#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct ParametricEndCopeInput {
    QString id;
    EndCopeSide side=EndCopeSide::Start;
    MaterialNotchLoop outerLoop;
    MaterialNotchLoop innerLoop;
    struct SideHole {
        QString id;
        MaterialNotchLoop outerLoop;
        MaterialNotchLoop innerLoop;
    };
    std::vector<SideHole> sideHoles;
    double developedLengthMm=0;
    double outerRadiusMm=0;
    double innerRadiusMm=0;
    int thetaSampleCount=96;
    int axialSampleCount=160;
};

struct ParametricEndCopeResult {
    TopoDS_Shape shape;
    ParametricEndCopeStats stats;
    QStringList warnings;
};

class ParametricEndCopeBuilder {
public:
    ParametricEndCopeResult build(const ParametricEndCopeInput& input) const;
};

} // namespace TubeCAD::Export
