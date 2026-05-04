#pragma once

#include "StraightExportTypes.h"

#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

class NotchBoundaryClassifier {
public:
    std::vector<ClassifiedNotchFeature> classify(const TubeMember& tube) const;
};

} // namespace TubeCAD::Export
