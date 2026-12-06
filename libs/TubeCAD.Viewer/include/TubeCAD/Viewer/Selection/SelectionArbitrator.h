// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h
#pragma once

#include <QString>

#include <cstdint>
#include <optional>
#include <vector>

namespace TubeCAD::Viewer {

enum class SelectionCategory : uint32_t {
    // Tier 1 (Priority 1, highest): 3D manipulation handles
    GizmoHandle      = 1u << 0,

    // Tier 2 (Priority 2): Point / vertex snaps
    Vertex           = 1u << 1,
    DatumPoint       = 1u << 2,
    HoleCenter       = 1u << 3,
    TubeEndpoint     = 1u << 4,

    // Tier 3 (Priority 3): Linear / curve entities
    DatumAxis        = 1u << 5,
    SketchCurve      = 1u << 6,
    BRepEdge         = 1u << 7,
    TubeCenterline   = 1u << 8,

    // Tier 4 (Priority 4): Planar / surface / body entities
    DatumPlane       = 1u << 9,
    SketchProfile    = 1u << 10,
    BRepFace         = 1u << 11,
    TubeBody         = 1u << 12,

    // Tier 5 (Priority 5, lowest): Reference scan mesh
    ScanMeshTriangle = 1u << 13,

    // Surface / Sub-D Control Cage elements (INS-SF-03/F04)
    SubDVertex       = 1u << 14, // Tier 2
    SubDEdge         = 1u << 15, // Tier 3
    SubDFace         = 1u << 16  // Tier 4
};

inline constexpr uint32_t kAllCategories = 0x1FFFFu;

constexpr uint32_t selectionMaskBit(SelectionCategory category) noexcept {
    return static_cast<uint32_t>(category);
}

constexpr uint32_t operator|(SelectionCategory lhs, SelectionCategory rhs) noexcept {
    return selectionMaskBit(lhs) | selectionMaskBit(rhs);
}

constexpr uint32_t operator|(uint32_t lhs, SelectionCategory rhs) noexcept {
    return lhs | selectionMaskBit(rhs);
}

constexpr uint32_t operator|(SelectionCategory lhs, uint32_t rhs) noexcept {
    return selectionMaskBit(lhs) | rhs;
}

struct PickCandidate {
    SelectionCategory category = SelectionCategory::ScanMeshTriangle;
    int entityId = -1;
    int subEntityIndex = -1;
    double screenDistPx = 0.0;
    double rayDepth = 0.0;
    double worldX = 0.0;
    double worldY = 0.0;
    double worldZ = 0.0;
    QString label;
};

class SelectionArbitrator {
public:
    SelectionArbitrator() = default;

    void setSelectionMask(uint32_t mask);
    uint32_t selectionMask() const { return m_selectionMask; }

    void setStlLocked(bool locked);
    bool isStlLocked() const { return m_stlLocked; }

    void setSnapRadiusPx(double px = 10.0);
    double snapRadiusPx() const { return m_snapRadiusPx; }

    uint32_t effectiveSelectionMask() const;
    bool isCategoryEligible(SelectionCategory cat) const;

    static int priorityTier(SelectionCategory cat);

    std::optional<PickCandidate> resolveBest(
        const std::vector<PickCandidate>& candidates) const;

    std::vector<PickCandidate> selectOtherCandidates(
        const std::vector<PickCandidate>& candidates) const;

    // INS-SW-05: Front-to-back ray-depth ordering for SOLIDWORKS Select Other popup
    std::vector<PickCandidate> selectOtherByRayDepth(
        const std::vector<PickCandidate>& candidates) const;

private:
    bool isCandidateEligible(const PickCandidate& candidate, uint32_t effectiveMask) const;

    uint32_t m_selectionMask = kAllCategories;
    bool m_stlLocked = false;
    double m_snapRadiusPx = 10.0;
};

} // namespace TubeCAD::Viewer
