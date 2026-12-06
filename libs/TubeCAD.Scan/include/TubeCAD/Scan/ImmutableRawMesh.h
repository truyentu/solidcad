// libs/TubeCAD.Scan/include/TubeCAD/Scan/ImmutableRawMesh.h
// Layer 1 pure C++17 immutable full-resolution STL scan mesh (ZERO VTK/Qt/OCCT).
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace TubeCAD::Scan {

struct BoundingBox3f {
    float min[3] = {0.0f, 0.0f, 0.0f};
    float max[3] = {0.0f, 0.0f, 0.0f};
    bool valid = false;

    float extentX() const noexcept { return valid ? (max[0] - min[0]) : 0.0f; }
    float extentY() const noexcept { return valid ? (max[1] - min[1]) : 0.0f; }
    float extentZ() const noexcept { return valid ? (max[2] - min[2]) : 0.0f; }
    float maxExtent() const noexcept {
        return std::max({extentX(), extentY(), extentZ()});
    }
};

/**
 * @brief Immutable, full-resolution triangle soup loaded from an STL scan.
 *
 * All downstream measurement, fitting, and sectioning algorithms MUST read
 * from this read-only object rather than any decimated display mesh (SC-G0-03).
 */
class ImmutableRawMesh {
public:
    /**
     * @brief Load a binary or ASCII STL file into an immutable raw mesh.
     *
     * Accurately distinguishes binary STLs whose 80-byte header begins with
     * "solid" using the exact `84 + 50 * triCount == fileSize` byte invariant.
     */
    static std::shared_ptr<const ImmutableRawMesh> loadFromFile(
        const std::string& path,
        std::string* errorOut = nullptr);

    /**
     * @brief Construct an immutable raw mesh directly from validated triangle buffers.
     * @param vertices Flat array of 9 * triangleCount floats (v0, v1, v2 per triangle).
     * @param faceNormals Flat array of 3 * triangleCount floats (nx, ny, nz per triangle).
     */
    static std::shared_ptr<const ImmutableRawMesh> fromTriangleSoup(
        std::vector<float> vertices,
        std::vector<float> faceNormals,
        bool wasBinary = true,
        uint64_t fileSizeBytes = 0,
        uint64_t skippedNonFinite = 0);

    /**
     * @brief Zero-copy move factory from prevalidated finite buffers (used by StlStreamIngestor).
     * Moves vertices & faceNormals directly without allocating a second copy in RAM.
     */
    static std::shared_ptr<const ImmutableRawMesh> fromPrevalidatedBuffers(
        std::vector<float>&& vertices,
        std::vector<float>&& faceNormals,
        const BoundingBox3f& bounds,
        uint64_t contentDigest64,
        bool wasBinary,
        uint64_t fileSizeBytes,
        uint64_t skippedNonFinite);

    /**
     * @brief Compute FNV-1a 64-bit digest over a raw vertex float buffer.
     */
    static uint64_t computeDigest64(const std::vector<float>& vertices) noexcept;
    static uint64_t computeDigest64(const float* vertices, size_t floatCount) noexcept;

    /**
     * @brief Zero-copy read-only memory-mapped view factory (OS Shared Memory / mmap).
     */
    static std::shared_ptr<const ImmutableRawMesh> fromMappedReadOnlyView(
        const float* mappedVertices,
        size_t vertexFloatCount,
        const float* mappedNormals,
        size_t normalFloatCount,
        const BoundingBox3f& bounds,
        uint64_t contentDigest64,
        bool wasBinary,
        uint64_t fileSizeBytes,
        uint64_t skippedNonFinite,
        std::shared_ptr<const void> mappingKeepAlive);

    uint64_t triangleCount() const noexcept { return vertexFloatCount() / 9ULL; }
    uint64_t vertexCount() const noexcept { return vertexFloatCount() / 3ULL; }
    bool empty() const noexcept { return vertexFloatCount() == 0ULL; }
    bool isSharedMemoryMapped() const noexcept { return m_mappedVertices != nullptr; }
    bool hasMaterializedVectorCopy() const noexcept { return m_materializedFallback.load(std::memory_order_acquire); }

    const float* vertexData() const noexcept { return m_mappedVertices ? m_mappedVertices : m_vertices.data(); }
    size_t vertexFloatCount() const noexcept { return m_mappedVertices ? m_mappedVertexFloatCount : m_vertices.size(); }
    const float* faceNormalData() const noexcept { return m_mappedNormals ? m_mappedNormals : m_faceNormals.data(); }
    size_t faceNormalFloatCount() const noexcept { return m_mappedNormals ? m_mappedNormalFloatCount : m_faceNormals.size(); }

    const std::vector<float>& vertices() const;
    const std::vector<float>& faceNormals() const;
    const BoundingBox3f& bounds() const noexcept { return m_bounds; }

    uint64_t contentDigest64() const noexcept { return m_contentDigest64; }
    bool wasBinary() const noexcept { return m_wasBinary; }
    uint64_t fileSizeBytes() const noexcept { return m_fileSizeBytes; }
    uint64_t skippedNonFiniteTriangles() const noexcept { return m_skippedNonFinite; }

private:
    ImmutableRawMesh(std::vector<float> vertices,
                     std::vector<float> faceNormals,
                     BoundingBox3f bounds,
                     uint64_t contentDigest64,
                     bool wasBinary,
                     uint64_t fileSizeBytes,
                     uint64_t skippedNonFinite) noexcept;

    ImmutableRawMesh(const float* mappedVertices,
                     size_t vertexFloatCount,
                     const float* mappedNormals,
                     size_t normalFloatCount,
                     BoundingBox3f bounds,
                     uint64_t contentDigest64,
                     bool wasBinary,
                     uint64_t fileSizeBytes,
                     uint64_t skippedNonFinite,
                     std::shared_ptr<const void> mappingKeepAlive) noexcept;

    mutable std::vector<float> m_vertices;
    mutable std::vector<float> m_faceNormals;
    mutable std::once_flag m_verticesOnce;
    mutable std::once_flag m_normalsOnce;
    mutable std::atomic<bool> m_materializedFallback{false};
    const float* m_mappedVertices = nullptr;
    size_t m_mappedVertexFloatCount = 0;
    const float* m_mappedNormals = nullptr;
    size_t m_mappedNormalFloatCount = 0;
    std::shared_ptr<const void> m_mappingKeepAlive;
    BoundingBox3f m_bounds;
    uint64_t m_contentDigest64 = 0;
    bool m_wasBinary = true;
    uint64_t m_fileSizeBytes = 0;
    uint64_t m_skippedNonFinite = 0;
};

} // namespace TubeCAD::Scan
