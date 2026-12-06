// libs/TubeCAD.Scan/include/TubeCAD/Scan/GridLodBuilder.h
// Layer 1 pure C++17 spatial-grid vertex clustering LOD builder (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <cstdint>
#include <vector>

namespace TubeCAD::Scan {

struct DisplayLodMesh {
    std::vector<float> vertices;      // 3 * vertexCount floats (x, y, z)
    std::vector<uint32_t> indices;    // 3 * lodTriangleCount vertex indices
    BoundingBox3f bounds;
    uint64_t sourceTriangleCount = 0;
    uint64_t lodTriangleCount = 0;
    float cellSizeMm = 0.0f;
    double buildTimeMs = 0.0;
    bool wasDecimated = false;

    uint64_t vertexCount() const noexcept { return vertices.size() / 3ULL; }
    bool empty() const noexcept { return indices.empty(); }
};

/**
 * @brief Fast O(N) spatial-grid vertex clustering LOD builder for large STL scans.
 *
 * Reads ImmutableRawMesh strictly as const and produces an independent
 * DisplayLodMesh suitable for 60 FPS viewport rendering without mutating raw scan data.
 */
class GridLodBuilder {
public:
    static DisplayLodMesh build(const ImmutableRawMesh& raw,
                                uint32_t targetMaxTriangles = 400000);
};

} // namespace TubeCAD::Scan
