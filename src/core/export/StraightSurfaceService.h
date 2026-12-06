#pragma once

#include "OuterSurfaceCamSafeCylinderBuilder.h"
#include <core/import/step/OdBoundaryMapper.h>

namespace TubeCAD::Export {

struct StraightSurfaceOutput {
    TopoDS_Shape shape;
    bool analytic = false;
    bool valid = false;
    bool complete = false;
    bool laserExportEligible = false;
    bool legacyBuilderCamSafe = false;
    double radiusMm = 0.0;
    double laserEnvelopeLengthMm = 0.0;
    double laserOriginShiftMm = 0.0;
    int sourceFeatureCount = 0;
    int mappedFeatureCount = 0;
    int partialFeatureCount = 0;
    int unsupportedFeatureCount = 0;
    int ambiguousFeatureCount = 0;
    int unresolvedBoundaryIntervalCount = 0;
    QStringList warnings;
};

class StraightSurfaceService {
public:
    StraightSurfaceOutput build(
        const TubeCAD::Import::OdMappingResult& mapping,
        const TubeCAD::Tube::TubeDatum& datum,
        double outerRadiusMm,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Export
