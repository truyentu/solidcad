// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ScanRoiMeshCleaner.h
// Layer 1 pure C++17 + Eigen3 scan ROI crop, weld, component isolation, pinch-split & pinhole repair.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct CleanTriMesh {
    std::vector<Eigen::Vector3d> vertices;
    std::vector<std::array<int, 3>> triangles;
    std::vector<Eigen::Vector3d> interiorHoleRimPoints;

    bool empty() const noexcept { return vertices.empty() || triangles.empty(); }
    std::shared_ptr<const Scan::ImmutableRawMesh> toImmutableRawMesh() const;
};

struct RoiCleanOptions {
    double weldTolMm = 1e-4;
    bool isolateLargestComponent = true;
    bool useSeedPoint = false;
    Eigen::Vector3d seedPoint = Eigen::Vector3d::Zero();
    bool splitPinchVertices = true;
    bool dropNonManifoldTriangles = true;
    bool fillPinholes = true;
    int maxPinholeBoundaryEdges = 30;
    int smoothBoundaryIterations = 2;
    double smoothBoundaryLambda = 0.35;
    double sharpCreaseAngleDeg = 35.0;
};

struct RoiCleanResult {
    bool ok = false;
    CleanTriMesh mesh;
    size_t rawTriangleCount = 0;
    size_t componentCount = 0;
    size_t keptComponentTriangles = 0;
    size_t degenerateTrianglesDropped = 0;
    size_t nonManifoldEdgesAfter = 0;
    size_t pinchVerticesAfter = 0;
    size_t pinchVerticesSplit = 0;
    size_t pinholesFilled = 0;
    size_t pinholeFillTrianglesAdded = 0;
    size_t boundaryEdgeCount = 0;
    size_t boundaryLoopCount = 0;
    size_t sharpFeatureEdgeCount = 0;
    double cleanTimeMs = 0.0;
    std::string errorMessage;
};

class ScanRoiMeshCleaner {
public:
    static RoiCleanResult cropAndClean(const Scan::ImmutableRawMesh& raw,
                                       const Scan::ScanBvh& bvh,
                                       const Scan::BoundingBox3f& roiBox,
                                       const RoiCleanOptions& opts = {});

    static RoiCleanResult cleanTriangleSoup(const std::vector<float>& triVerts9,
                                            const RoiCleanOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
