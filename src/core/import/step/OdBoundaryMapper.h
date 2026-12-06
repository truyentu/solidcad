#pragma once

#include "OdBoundaryExtractor.h"
#include <core/export/StraightExportTypes.h>

namespace TubeCAD::Import {

struct MappedBoundaryFeature {
    QString id;
    std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
    std::vector<gp_Pnt> sourcePoints;
    int sourcePointCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
    double sMinMm = 0.0;
    double sMaxMm = 0.0;
    double thetaMinRad = 0.0;
    double thetaMaxRad = 0.0;
    QString status;
    QStringList warnings;
};

struct OdMappingResult {
    std::vector<MappedBoundaryFeature> features;
    double sOdMinMm = 0.0;
    double sOdMaxMm = 0.0;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class OdBoundaryMapper {
public:
    OdMappingResult map(
        const OdBoundaryResult& boundaries,
        const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
        const TubeCAD::Tube::TubeDatum& datum,
        double outerRadiusMm,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
