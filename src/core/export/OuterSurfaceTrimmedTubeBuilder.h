#pragma once

#include "StraightExportTypes.h"

#include <optional>

namespace TubeCAD::Export {

struct OuterSurfaceTrimmedTubeInput {
    double developedLengthMm=0;
    double outerRadiusMm=0;
    int thetaSampleCount=160;
    std::optional<OuterSurfaceLaserPathStats> startCope;
    std::optional<OuterSurfaceLaserPathStats> endCope;
    std::vector<OuterSurfaceLaserPathStats> sideNotches;
    std::vector<OuterSurfaceLaserPathStats> startOpenSlots;
    std::vector<OuterSurfaceLaserPathStats> endOpenSlots;
    std::vector<OuterSurfaceLaserPathStats> throughSlots;
};

struct OuterSurfaceTrimmedTubeResult {
    TopoDS_Shape shape;
    int faceCount=0;
    QStringList warnings;
};

class OuterSurfaceTrimmedTubeBuilder {
public:
    OuterSurfaceTrimmedTubeResult build(const OuterSurfaceTrimmedTubeInput& input) const;
};

} // namespace TubeCAD::Export
