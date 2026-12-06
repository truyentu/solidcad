#pragma once

#include "OuterSurfaceTrimmedTubeBuilder.h"
#include <core/tube/ToleranceProfile.h>

#include <vector>

namespace TubeCAD::Export {

struct OuterSurfaceCamSafeHoleDiagnostic {
    QString id;
    int pointCount = 0;
    bool seamCrossing = false;
    bool accepted = false;
    QString reason;
};

struct OuterSurfaceCamSafeCylinderInput {
    double developedLengthMm=0.0;
    double outerRadiusMm=0.0;
    TubeCAD::Tube::ToleranceProfile tolerances =
        TubeCAD::Tube::ToleranceProfile::defaults();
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
    std::vector<OuterSurfaceCamSafeHoleDiagnostic> sideHoleDiagnostics;
};

class OuterSurfaceCamSafeCylinderBuilder {
public:
    OuterSurfaceCamSafeCylinderResult build(const OuterSurfaceCamSafeCylinderInput& input) const;
};

} // namespace TubeCAD::Export
