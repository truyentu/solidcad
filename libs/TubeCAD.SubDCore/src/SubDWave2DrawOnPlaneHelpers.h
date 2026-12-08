// libs/TubeCAD.SubDCore/src/SubDWave2DrawOnPlaneHelpers.h
// Private Layer 1 2D polygon validation, ear-clipping & quad-fill helpers for SubDWave2Primitives.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <Eigen/Core>

#include <array>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept;
bool isPolygonSelfIntersecting2D(const std::vector<Eigen::Vector2d>& poly) noexcept;
double polygonSignedArea2D(const std::vector<Eigen::Vector2d>& poly) noexcept;

bool earClipTriangulateCCW(const std::vector<Eigen::Vector2d>& poly,
                           std::vector<std::array<int, 3>>& outTris);

void midpointQuadSplit2D(std::vector<Eigen::Vector2d>& pts,
                         std::vector<std::vector<int>>& faces);

bool tryBuildGridFill2D(const std::vector<Eigen::Vector2d>& poly,
                        int nx,
                        int ny,
                        std::vector<Eigen::Vector2d>& outPts,
                        std::vector<std::vector<int>>& outQuads);

} // namespace TubeCAD::SubDCore::Detail
