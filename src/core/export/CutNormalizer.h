#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

class CutNormalizer {
public:
    NormalizedCut buildCuttingTool(
        const NotchLoop& loop,
        const std::vector<MaterialPoint>& materialLoop,
        double outerRadiusMm,
        double innerRadiusMm,
        CutNormalizationMode mode) const;

private:
    gp_Pnt straightPointAt(double s, double theta, double r) const;
};

} // namespace TubeCAD::Export
