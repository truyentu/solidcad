// libs/TubeCAD.Model/src/Persistence/FlatPlateDxfBounds.h
#pragma once

#include <utility>
#include <vector>

namespace TubeCAD::Model::Detail {

void computeMinAreaBlankRect2D(
    const std::vector<std::pair<double, double>>& outerPoints,
    double& outWidthMm,
    double& outLengthMm);

} // namespace TubeCAD::Model::Detail
