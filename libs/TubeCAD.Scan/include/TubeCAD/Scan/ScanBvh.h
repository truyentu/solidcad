// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanBvh.h
// Layer 1 pure C++17 + Eigen3 binned SAH BVH for immutable STL scans (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <Eigen/Core>

#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace TubeCAD::Scan {

struct BvhNode {
    float boundsMin[3] = {0.0f, 0.0f, 0.0f};
    float boundsMax[3] = {0.0f, 0.0f, 0.0f};
    uint32_t leftFirst = 0; // Leaf: offset into triIndices; Internal: left child (right = leftFirst + 1)
    uint32_t triCount = 0;  // > 0 indicates leaf node

    bool isLeaf() const noexcept { return triCount > 0U; }
};

static_assert(sizeof(BvhNode) == 32, "BvhNode must remain compact (32 bytes)");

struct QueryFilter {
    const BoundingBox3f* cropBox = nullptr;
    const std::vector<uint8_t>* hiddenFlags = nullptr;
    bool frontFacingOnly = false;
    Eigen::Vector3d viewToCameraDir = Eigen::Vector3d::Zero();
    double minFacingCos = 0.258819; // cos(75 deg) anti-bleed default
};

struct RayHit {
    uint32_t triangleIndex = 0;
    double t = 0.0;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::Zero();
    double u = 0.0;
    double v = 0.0;
};

struct ClosestPointHit {
    uint32_t triangleIndex = 0;
    double distance = 0.0;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::Zero();
};

struct ScanBvhBuildOptions {
    bool forceSingleThread = false;
    unsigned requestedThreads = 0U; // 0 = auto hardware_concurrency
};

/**
 * @brief Cache-friendly 12-Bin SAH BVH built read-only over ImmutableRawMesh.
 *
 * All query methods are const and thread-safe. Never mutates ImmutableRawMesh.
 */
class ScanBvh {
public:
    using QueryFilter = ::TubeCAD::Scan::QueryFilter;

    static std::shared_ptr<const ScanBvh> build(std::shared_ptr<const ImmutableRawMesh> mesh);
    static std::shared_ptr<const ScanBvh> build(std::shared_ptr<const ImmutableRawMesh> mesh,
                                                const ScanBvhBuildOptions& opts);

    static std::shared_ptr<const ScanBvh> fromMappedReadOnlyView(
        std::shared_ptr<const ImmutableRawMesh> mesh,
        const BvhNode* mappedNodes,
        size_t nodeCount,
        const uint32_t* mappedTriIndices,
        size_t triIndexCount,
        double buildTimeMs,
        std::shared_ptr<const void> mappingKeepAlive);

    bool empty() const noexcept { return nodeCount() == 0ULL || !m_mesh; }
    bool isSharedMemoryMapped() const noexcept { return m_mappedNodes != nullptr; }
    size_t nodeCount() const noexcept { return m_mappedNodes ? m_mappedNodeCount : m_nodes.size(); }
    size_t triangleCount() const noexcept { return m_mappedTriIndices ? m_mappedTriCount : m_triIndices.size(); }
    const BvhNode* nodesData() const noexcept { return m_mappedNodes ? m_mappedNodes : m_nodes.data(); }
    const uint32_t* triIndicesData() const noexcept { return m_mappedTriIndices ? m_mappedTriIndices : m_triIndices.data(); }
    double buildTimeMs() const noexcept { return m_buildTimeMs; }
    unsigned buildThreadCount() const noexcept { return m_buildThreadCount; }
    std::shared_ptr<const ImmutableRawMesh> mesh() const noexcept { return m_mesh; }

    bool raycast(const Eigen::Vector3d& origin,
                 const Eigen::Vector3d& dir,
                 RayHit& outHit,
                 const QueryFilter* filter = nullptr) const;

    void queryBox(const BoundingBox3f& box,
                  std::vector<uint32_t>& outTriangles,
                  const QueryFilter* filter = nullptr) const;

    void queryRadius(const Eigen::Vector3d& center,
                     double radius,
                     std::vector<uint32_t>& outTriangles,
                     const QueryFilter* filter = nullptr) const;

    void queryPlane(const Eigen::Vector3d& planeOrigin,
                    const Eigen::Vector3d& planeNormal,
                    std::vector<uint32_t>& outTriangles,
                    const QueryFilter* filter = nullptr) const;

    bool closestPoint(const Eigen::Vector3d& query,
                      ClosestPointHit& outHit,
                      double maxSearchDist = std::numeric_limits<double>::infinity(),
                      const QueryFilter* filter = nullptr) const;

private:
    ScanBvh(std::shared_ptr<const ImmutableRawMesh> mesh,
            std::vector<BvhNode> nodes,
            std::vector<uint32_t> triIndices,
            double buildTimeMs,
            unsigned buildThreadCount = 1U) noexcept;

    ScanBvh(std::shared_ptr<const ImmutableRawMesh> mesh,
            const BvhNode* mappedNodes,
            size_t nodeCount,
            const uint32_t* mappedTriIndices,
            size_t triIndexCount,
            double buildTimeMs,
            std::shared_ptr<const void> mappingKeepAlive) noexcept;

    std::shared_ptr<const ImmutableRawMesh> m_mesh;
    std::vector<BvhNode> m_nodes;
    std::vector<uint32_t> m_triIndices;
    const BvhNode* m_mappedNodes = nullptr;
    size_t m_mappedNodeCount = 0;
    const uint32_t* m_mappedTriIndices = nullptr;
    size_t m_mappedTriCount = 0;
    std::shared_ptr<const void> m_mappingKeepAlive;
    double m_buildTimeMs = 0.0;
    unsigned m_buildThreadCount = 1U;
};

} // namespace TubeCAD::Scan
