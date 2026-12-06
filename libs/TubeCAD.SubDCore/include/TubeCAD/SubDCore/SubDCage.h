// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCage.h
// Layer 1 pure C++17 + Eigen3 mutable Catmull-Clark control cage (ZERO OCCT/Qt/VTK).
#pragma once

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SubDCore {

struct CageTopologyStats {
    size_t vertexCount = 0;
    size_t faceCount = 0;
    size_t quadFaceCount = 0;
    size_t edgeCount = 0;
    size_t openEdgeCount = 0;
    size_t nonManifoldEdgeCount = 0;
    size_t creaseEdgeCount = 0;
    size_t hardCreaseEdgeCount = 0;
    size_t valence3Count = 0;
    size_t valence4Count = 0;
    size_t valence5PlusCount = 0;
    double quadRatio = 0.0;
    bool isClosedManifold = false;
    bool isOpenManifold = false;
};

struct CageEdgeIncidence {
    int v0 = -1;
    int v1 = -1;
    std::vector<int> incidentFaces;
};

/**
 * @brief Mutable face-vertex control cage for Catmull-Clark subdivision modeling.
 *
 * Units: millimeters (mm). Crease sharpness follows OpenSubdiv convention:
 * 0.0 = smooth, (0, 10) = semi-sharp, >= 10.0 = infinitely sharp (Hard Edge 100%).
 */
class SubDCage {
public:
    static constexpr double kHardCreaseSharpness = 10.0;

    // Composite faceBoundaryGroup layout: (skinLayer << 16) | (userRegionId & 0xFFFF)
    static constexpr int kSkinNone = 0;
    static constexpr int kSkinOuter = 1;
    static constexpr int kSkinInner = 2;
    static constexpr int kSkinRim = 3;

    static constexpr int kRegionDefault = 0;
    static constexpr int kRegionFlatPad = 100;
    static constexpr int kRegionFlange = 200;

    static constexpr int packFaceGroup(int skinLayer, int userRegionId) noexcept
    {
        return ((skinLayer & 0x7FFF) << 16) | (userRegionId & 0xFFFF);
    }

    static constexpr int unpackSkinLayer(int packedGroup) noexcept
    {
        return (packedGroup >> 16) & 0x7FFF;
    }

    static constexpr int unpackUserRegion(int packedGroup) noexcept
    {
        return packedGroup & 0xFFFF;
    }

    static uint64_t makeEdgeKey(int v0, int v1) noexcept
    {
        const uint32_t a = static_cast<uint32_t>(v0 < v1 ? v0 : v1);
        const uint32_t b = static_cast<uint32_t>(v0 < v1 ? v1 : v0);
        return (static_cast<uint64_t>(a) << 32ULL) | static_cast<uint64_t>(b);
    }

    static std::pair<int, int> unpackEdgeKey(uint64_t key) noexcept
    {
        return {
            static_cast<int>(static_cast<uint32_t>(key >> 32ULL)),
            static_cast<int>(static_cast<uint32_t>(key & 0xFFFFFFFFULL))
        };
    }

    int addVertex(const Eigen::Vector3d& p);
    int addFace(const std::vector<int>& vertexIndices, int boundaryGroupTag = 0);

    void setEdgeCrease(int v0, int v1, double sharpness);
    double edgeCrease(int v0, int v1) const noexcept;
    void clearEdgeCrease(int v0, int v1);

    void setFaceBoundaryGroup(int faceIdx, int groupTag);
    int faceBoundaryGroup(int faceIdx) const noexcept;

    void setEdgeBoundaryTag(int v0, int v1, int tag);
    int edgeBoundaryTag(int v0, int v1) const noexcept;

    void setVertexPinned(int vertIdx, bool pinned);
    bool isVertexPinned(int vertIdx) const noexcept;
    void setVertexFreePull(int vertIdx, bool freePull);
    bool isVertexFreePull(int vertIdx) const noexcept;
    void clearVertexZones();

    const std::unordered_set<int>& pinnedVertices() const noexcept { return m_pinnedVertices; }
    std::unordered_set<int>& pinnedVertices() noexcept { return m_pinnedVertices; }
    const std::unordered_set<int>& freePullVertices() const noexcept { return m_freePullVertices; }
    std::unordered_set<int>& freePullVertices() noexcept { return m_freePullVertices; }

    bool validate(CageTopologyStats& outStats, std::string* errorOut = nullptr) const;
    std::unordered_map<uint64_t, CageEdgeIncidence> buildEdgeMap() const;
    std::vector<int> computeVertexValences() const;
    std::vector<bool> computeBoundaryVertexMask() const;

    const std::vector<Eigen::Vector3d>& vertices() const noexcept { return m_vertices; }
    std::vector<Eigen::Vector3d>& vertices() noexcept { return m_vertices; }

    const std::vector<std::vector<int>>& faces() const noexcept { return m_faces; }
    std::vector<std::vector<int>>& faces() noexcept { return m_faces; }

    const std::unordered_map<uint64_t, double>& edgeCreases() const noexcept { return m_edgeCreases; }
    const std::vector<int>& faceBoundaryGroups() const noexcept { return m_faceBoundaryGroups; }
    const std::unordered_map<uint64_t, int>& edgeBoundaryTags() const noexcept { return m_edgeBoundaryTags; }

    size_t vertexCount() const noexcept { return m_vertices.size(); }
    size_t faceCount() const noexcept { return m_faces.size(); }
    bool empty() const noexcept { return m_vertices.empty() || m_faces.empty(); }

    void clear();

    // Primitive & benchmark factories (all dimensions in mm)
    static SubDCage makeBox(double sx, double sy, double sz, int nx = 2, int ny = 2, int nz = 2);
    static SubDCage makeCurvedBoxWithEVs(double sx = 80.0, double sy = 60.0, double sz = 40.0,
                                         double domeHeightMm = 10.0, bool creaseBottomRim = true);
    static SubDCage makePlaneGrid(double sx, double sy, int nx, int ny);
    static SubDCage makeCurvedOpenPatch(double sx, double sy, int nx, int ny, double bulgeMm);
    static SubDCage makeCylinder(double radius, double height, int radialSegs, int heightSegs, bool capped);

private:
    std::vector<Eigen::Vector3d> m_vertices;
    std::vector<std::vector<int>> m_faces;
    std::vector<int> m_faceBoundaryGroups;
    std::unordered_map<uint64_t, double> m_edgeCreases;
    std::unordered_map<uint64_t, int> m_edgeBoundaryTags;
    std::unordered_set<int> m_pinnedVertices;
    std::unordered_set<int> m_freePullVertices;
};

} // namespace TubeCAD::SubDCore
