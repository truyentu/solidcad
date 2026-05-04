#pragma once

#include "DevelopedCenterline.h"
#include "StraightExportTypes.h"

#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

struct CutterContourSectionInput {
    QString sourceFeature;
    TubeCutExtrudeIntent intent;
    DevelopedCenterline centerline;
    double outerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int sampleCount = 384;
};

struct CutterContourSectionResult {
    bool success = false;
    MaterialNotchLoop outerLoop;
    QStringList warnings;
    int sectionEdgeCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
};

class CutterContourSectionBuilder {
public:
    CutterContourSectionResult build(const CutterContourSectionInput& input) const;
};

} // namespace TubeCAD::Export
