// libs/TubeCAD.Workspace/src/WebScenePolygonTriangulator.h
// Internal Layer-2 2D polygon-with-holes bridge merger + ear-clipping triangulator header (ZERO VTK/QtGui).
#pragma once

#include <Eigen/Core>

#include <cstdint>
#include <vector>

namespace TubeCAD::Workspace::detail {

bool triangulatePolygonWithHoles2DImpl(
    const std::vector<Eigen::Vector2d>& outerPolygon2D,
    const std::vector<std::vector<Eigen::Vector2d>>& innerPolygons2D,
    std::vector<Eigen::Vector2d>& outVertices2D,
    std::vector<std::uint32_t>& outTriIndices);

} // namespace TubeCAD::Workspace::detail
