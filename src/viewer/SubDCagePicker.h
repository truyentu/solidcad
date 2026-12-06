// src/viewer/SubDCagePicker.h
// Layer 3 Sub-D control cage picker: 4 context masks, 10px auto-weld, Loop/Ring & Soft Selection.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <Eigen/Core>
#include <QPoint>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace TubeCAD::AppShell {

enum class SubDPickContext : uint8_t {
    SubDEditIdle = 0,
    QuadDrawOrRoi = 1,
    FlattenPinMatch = 2,
    KeepOut = 3
};

enum class SubDFilterMode : uint8_t {
    Any = 0,    // [4] V / E / F
    Vertex = 1, // [5] Vertex only
    Edge = 2,   // [6] Edge only
    Face = 3    // [7] Face only
};

enum class SubDPickKind : uint8_t {
    None = 0,
    Vertex = 1,
    Edge = 2,
    Face = 3
};

struct SubDPickResult {
    SubDPickKind kind = SubDPickKind::None;
    int vertexIdx = -1;
    SubDCore::EdgePair edge{-1, -1};
    int faceIdx = -1;
    Eigen::Vector3d worldPoint = Eigen::Vector3d::Zero();
    double screenDistPx = 1e9;
    double rayDepth = 1e9;

    bool valid() const noexcept { return kind != SubDPickKind::None; }
};

class SubDCagePicker {
public:
    using ProjectFn = std::function<bool(const Eigen::Vector3d& worldPt, Eigen::Vector2d& outScreenPx)>;

    static uint32_t selectionMaskForContext(SubDPickContext ctx, SubDFilterMode filter) noexcept;

    static SubDPickResult pickElement(
        const SubDCore::SubDCage& cage,
        const Eigen::Vector3d& rayOrigin,
        const Eigen::Vector3d& rayDir,
        const ProjectFn& projectToScreen,
        const QPoint& mousePx,
        SubDFilterMode filter = SubDFilterMode::Any,
        double snapRadiusPx = 10.0);

    // Double-click Edge Loop (walks across valence-4 junctions)
    static std::vector<SubDCore::EdgePair> selectEdgeLoop(
        const SubDCore::SubDCage& cage,
        SubDCore::EdgePair seedEdge);

    // Quad Edge Ring (steps across opposite edges of adjacent quads)
    static std::vector<SubDCore::EdgePair> selectEdgeRing(
        const SubDCore::SubDCage& cage,
        SubDCore::EdgePair seedEdge);

    // Smoothstep cosine Soft Selection falloff (Alt+Wheel radius in mm)
    static std::unordered_map<int, double> computeSoftSelectionWeights(
        const SubDCore::SubDCage& cage,
        const std::vector<int>& seedVertices,
        double radiusMm);

    // Adjusts Soft Selection radius smoothly on Alt+Wheel
    static double adjustSoftRadiusMm(double currentRadiusMm, int wheelDeltaSteps) noexcept;
};

} // namespace TubeCAD::AppShell
