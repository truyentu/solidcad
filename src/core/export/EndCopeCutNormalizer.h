#pragma once

#include "StraightExportTypes.h"

#include <optional>

namespace TubeCAD::Export {

enum class EndCopeSide {
    Start,
    End
};

class EndCopeCutNormalizer {
public:
    std::optional<EndCopeSide> classify(
        const MappedNotchLoop& loop,
        double developedLengthMm,
        double outerRadiusMm) const;

    NormalizedCut buildCuttingTool(
        const NotchLoop& loop,
        const std::vector<MaterialPoint>& materialLoop,
        double outerRadiusMm,
        double innerRadiusMm,
        double developedLengthMm,
        EndCopeSide side,
        CutNormalizationMode mode) const;

private:
    gp_Pnt straightPointAt(double s, double theta, double r) const;
};

} // namespace TubeCAD::Export
