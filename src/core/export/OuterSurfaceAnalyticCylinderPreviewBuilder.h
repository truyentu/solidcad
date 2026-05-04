#pragma once

#include "OuterSurfaceTrimmedTubeBuilder.h"

namespace TubeCAD::Export {

struct OuterSurfaceAnalyticCylinderPreviewInput {
    double developedLengthMm=0;
    double outerRadiusMm=0;
    std::optional<OuterSurfaceLaserPathStats> startCope;
    std::optional<OuterSurfaceLaserPathStats> endCope;
    std::vector<OuterSurfaceLaserPathStats> sideNotches;
};

struct OuterSurfaceAnalyticCylinderPreviewResult {
    TopoDS_Shape shape;
    bool usedAnalyticCylinder=false;
    bool usedFallback=false;
    QStringList warnings;
};

class OuterSurfaceAnalyticCylinderPreviewBuilder {
public:
    OuterSurfaceAnalyticCylinderPreviewResult build(const OuterSurfaceAnalyticCylinderPreviewInput& input) const;
};

} // namespace TubeCAD::Export
