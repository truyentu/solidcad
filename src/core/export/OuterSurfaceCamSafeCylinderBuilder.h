#pragma once

#include "OuterSurfaceTrimmedTubeBuilder.h"

namespace TubeCAD::Export {

struct OuterSurfaceCamSafeCylinderInput {
    double developedLengthMm=0.0;
    double outerRadiusMm=0.0;
    std::optional<OuterSurfaceLaserPathStats> startCope;
    std::optional<OuterSurfaceLaserPathStats> endCope;
    std::vector<OuterSurfaceLaserPathStats> sideNotches;
    std::vector<OuterSurfaceLaserPathStats> startOpenSlots;
    std::vector<OuterSurfaceLaserPathStats> endOpenSlots;
    std::vector<OuterSurfaceLaserPathStats> throughSlots;
};

struct OuterSurfaceCamSafeCylinderResult {
    TopoDS_Shape shape;
    bool camSafe=false;
    int faceCount=0;
    int cylindricalSurfaceCount=0;
    QStringList warnings;
};

class OuterSurfaceCamSafeCylinderBuilder {
public:
    OuterSurfaceCamSafeCylinderResult build(const OuterSurfaceCamSafeCylinderInput& input) const;
};

} // namespace TubeCAD::Export
