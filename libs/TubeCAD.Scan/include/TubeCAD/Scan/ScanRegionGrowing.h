// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanRegionGrowing.h
// Layer 1 pure C++17 + Eigen3 triangle adjacency, anti-bleed Paint Brush & Magic Wand (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace TubeCAD::Scan {

/**
 * @brief Welded triangle-to-triangle edge adjacency table over an ImmutableRawMesh.
 *
 * Edge e in {0, 1, 2} connects corner e to corner (e + 1) % 3.
 * A neighbor index of -1 indicates a boundary edge (or unpaired non-manifold edge).
 */
class TriangleAdjacency {
public:
    static TriangleAdjacency build(const ImmutableRawMesh& mesh);

    std::array<int32_t, 3> neighbors(uint32_t triIdx) const noexcept
    {
        if (static_cast<size_t>(triIdx) >= m_triangleCount) {
            return {-1, -1, -1};
        }
        const size_t base = static_cast<size_t>(triIdx) * 3ULL;
        return {m_neighbors[base], m_neighbors[base + 1ULL], m_neighbors[base + 2ULL]};
    }

    bool isBoundaryEdge(uint32_t triIdx, int edgeIdx) const noexcept
    {
        if (static_cast<size_t>(triIdx) >= m_triangleCount || edgeIdx < 0 || edgeIdx > 2) {
            return true;
        }
        return m_neighbors[static_cast<size_t>(triIdx) * 3ULL + static_cast<size_t>(edgeIdx)] < 0;
    }

    bool empty() const noexcept { return m_triangleCount == 0ULL; }
    size_t triangleCount() const noexcept { return m_triangleCount; }

private:
    std::vector<int32_t> m_neighbors;
    size_t m_triangleCount = 0ULL;
};

/**
 * @brief Camera-facing and front-surface occlusion anti-bleed parameters (Spec 10 §1.2).
 */
struct AntiBleedCamera {
    Eigen::Vector3d cameraOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d viewToCameraDir = Eigen::Vector3d::UnitZ();
    double maxFacingAngleDeg = 75.0;
    bool checkFrontSurfaceOcclusion = true;
    double occlusionToleranceMm = 0.5;
};

struct PaintBrushOptions {
    const ScanBvh::QueryFilter* filter = nullptr;
    const AntiBleedCamera* camera = nullptr;
    size_t maxTriangles = 200000ULL;
};

struct MagicWandOptions {
    double globalAngleDeg = 15.0;
    double stepAngleDeg = 8.0;
    double planarityTolMm = 1.5;
    const ScanBvh::QueryFilter* filter = nullptr;
    const AntiBleedCamera* camera = nullptr;
    size_t maxTriangles = 200000ULL;
};

/**
 * @brief Selects front-facing, unoccluded triangles within a spherical brush radius.
 */
std::vector<uint32_t> paintBrushSelect(const ImmutableRawMesh& mesh,
                                       const ScanBvh& bvh,
                                       const Eigen::Vector3d& center,
                                       double radius,
                                       const PaintBrushOptions& opts = {});

/**
 * @brief Region-growing BFS over TriangleAdjacency enforcing crop, anti-bleed,
 *        global/step normal angles, and running-plane planarity tolerance.
 */
std::vector<uint32_t> magicWandSelect(const ImmutableRawMesh& mesh,
                                      const ScanBvh& bvh,
                                      const TriangleAdjacency& adj,
                                      uint32_t seedTri,
                                      const MagicWandOptions& opts = {});

/**
 * @brief Extracts deduplicated full-resolution vertices (and optional averaged unit normals)
 *        directly from ImmutableRawMesh for the specified triangle indices.
 */
void collectUniqueVerticesFromTriangles(const ImmutableRawMesh& mesh,
                                        const std::vector<uint32_t>& triIndices,
                                        std::vector<Eigen::Vector3d>& outPoints,
                                        std::vector<Eigen::Vector3d>* outNormals = nullptr);

} // namespace TubeCAD::Scan
