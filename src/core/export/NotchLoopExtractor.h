#pragma once

#include "StraightExportTypes.h"

#include <core/occt/RollCageProject.h>

#include <vector>

namespace TubeCAD::Export {

class NotchLoopExtractor {
public:
    std::vector<NotchLoop> extract(
        const RollCageProject& project,
        const TubeMember& tube,
        double sampleToleranceMm) const;

    std::vector<NotchLoop> extractFromTube(
        const TubeMember& tube,
        double sampleToleranceMm) const;

private:
    std::vector<NotchLoop> extractExplicitBoundaryLoops(const TubeMember& tube) const;

    std::vector<NotchLoop> extractFallbackBoundaryLoops(
        const TubeMember& tube,
        double sampleToleranceMm) const;
};

} // namespace TubeCAD::Export
