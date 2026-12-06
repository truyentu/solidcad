#pragma once

#include "StraightExportTypes.h"

#include <core/tube/ToleranceProfile.h>

namespace TubeCAD::Export {

struct OuterSurfaceCutInput {
    QString sourceFeature;
    MaterialNotchLoop sourceLoop;
    double developedLengthMm=0.0;
    double outerRadiusMm=0.0;
    double innerRadiusMm=0.0;
    /// Ngưỡng có tên theo Spec 04 §3.1(d), giữ mặc định tương thích.
    TubeCAD::Tube::ToleranceProfile tolerances =
        TubeCAD::Tube::ToleranceProfile::defaults();
};

struct OuterSurfaceCutResult {
    MaterialNotchLoop outerChain;
    OuterSurfaceCutStats stats;
};

class OuterSurfaceCutClassifier {
public:
    OuterSurfaceCutResult classify(const OuterSurfaceCutInput& input) const;
};

} // namespace TubeCAD::Export
