// libs/TubeCAD.Workspace/src/CpuOrthoRoiHelpers.h
// Internal ROI Crop/Zoom bounds & Set-of-Mark pill placement helpers for CpuOrthoIdShader (Layer 2, 0 QtGui/VTK).
#pragma once

#include <TubeCAD/Workspace/CpuOrthoIdShader.h>

#include <Eigen/Core>

#include <cstdint>
#include <map>
#include <vector>

namespace TubeCAD::Workspace::detail {

struct OrthoRasterTri {
    Eigen::Vector3d v0 = Eigen::Vector3d::Zero();
    Eigen::Vector3d v1 = Eigen::Vector3d::Zero();
    Eigen::Vector3d v2 = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();
    int globalFaceIdx = -1;
    int entityIdx = -1;
    bool isTube = false;
};

struct OrthoRasterEdge {
    QString handle;
    int entityIdx = -1;
    int adjFace0 = -1;
    int adjFace1 = -1;
    std::vector<Eigen::Vector3d> polyline;
};

struct OrthoFaceMeta {
    QString handle;
    int entityIdx = -1;
    double areaMm2 = 0.0;
    Eigen::Vector3d centroidMm = Eigen::Vector3d::Zero();
};

struct OrthoEntityMeta {
    QString handle;
    bool isTube = false;
};

double chooseEffectiveDeflectionMm(const OrthoRenderOptions& opts,
                                   const BRepTopologyReport& topo);

bool resolveRoiWorldBounds(const OrthoRenderOptions& opts,
                           const std::vector<OrthoRasterTri>& tris,
                           const std::vector<OrthoRasterEdge>& edges,
                           const std::vector<OrthoFaceMeta>& facesMeta,
                           const std::vector<OrthoEntityMeta>& entitiesMeta,
                           Eigen::Vector3d& outMinMm,
                           Eigen::Vector3d& outMaxMm);

void collectAndPlaceTileSomLabels(
    const QString& viewId,
    int tileX0,
    int tileY0,
    int halfSize,
    int imgSize,
    const OrthoRenderOptions& opts,
    bool roiActive,
    const Eigen::Vector3d& roiMinMm,
    const Eigen::Vector3d& roiMaxMm,
    const std::vector<int>& faceIdBuf,
    const std::vector<int>& entIdBuf,
    const std::vector<OrthoFaceMeta>& facesMeta,
    const std::vector<OrthoEntityMeta>& entitiesMeta,
    const std::map<QString, Eigen::Vector2i>& visibleEdgeAnchor,
    const std::map<QString, Eigen::Vector3d>& edgeMidpointWorld,
    std::vector<std::uint8_t>& rgb,
    CpuOrthoRenderReport& rep);

} // namespace TubeCAD::Workspace::detail
