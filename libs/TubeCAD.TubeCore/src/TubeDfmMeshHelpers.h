// libs/TubeCAD.TubeCore/src/TubeDfmMeshHelpers.h
// Internal B-Rep tessellation sampling & TIG frustum collision helpers for TubeDfmClearance.
#pragma once

#include <TubeCAD/TubeCore/TubeDfmClearance.h>

#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::TubeCore::detail {

struct DfmWorldTri {
    Eigen::Vector3d v0, v1, v2;
    Eigen::Vector3d normal;
};

struct DfmShapeMesh {
    std::vector<DfmWorldTri> tris;
    std::vector<DfmWorldTri> closedSolidTris;
    Eigen::Vector3d bboxMin = Eigen::Vector3d::Zero();
    Eigen::Vector3d bboxMax = Eigen::Vector3d::Zero();
    Eigen::Vector3d closedBboxMin = Eigen::Vector3d::Zero();
    Eigen::Vector3d closedBboxMax = Eigen::Vector3d::Zero();
    double bboxDiag = 0.0;
    bool hasClosedSolid = false;

    double maxSpanMm() const noexcept { return bboxDiag + 1.0; }
};

bool rayIntersectsTri(const Eigen::Vector3d& o, const Eigen::Vector3d& d,
                      const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                      const Eigen::Vector3d& c, double& outT) noexcept;

Eigen::Vector3d closestPointOnTri(const Eigen::Vector3d& p,
                                  const Eigen::Vector3d& a,
                                  const Eigen::Vector3d& b,
                                  const Eigen::Vector3d& c) noexcept;

void clipPolyHalfSpace(std::vector<Eigen::Vector3d>& poly,
                       const Eigen::Vector3d& origin,
                       const Eigen::Vector3d& axis,
                       double threshold,
                       bool keepGreater);

bool edgeViolatesFrustum(const Eigen::Vector3d& eA, const Eigen::Vector3d& eB,
                         const Eigen::Vector3d& p0, const Eigen::Vector3d& axisDir,
                         double lengthMm, double r0, double r1) noexcept;

struct DfmWallSpans {
    double firstExit = 0.0;
    double secondExit = 0.0;
};

struct DfmRawSample {
    Eigen::Vector3d pos;
    Eigen::Vector3d normal;
    int shapeIndex = 0;
};

Scan::QueryFilter buildDfmScanFilter(const StlClearanceContext& ctx);

bool extractDfmShapeMesh(const TopoDS_Shape& shape,
                         double deflectionMm,
                         DfmShapeMesh& outMesh);

void sampleDfmShapeTriangles(const std::vector<DfmWorldTri>& tris,
                             int shapeIdx,
                             double stepMm,
                             std::vector<DfmRawSample>& outSamples);

void collectDfmShapeEdgeHits(const DfmShapeMesh& shapeMesh,
                             const StlClearanceContext& stlCtx,
                             const Scan::QueryFilter& filter,
                             std::vector<Eigen::Vector3d>& outEdgeHitsWorld);

DfmWallSpans computeDfmWallSpansMm(const DfmShapeMesh& shapeMesh,
                                   const Eigen::Vector3d& p,
                                   const Eigen::Vector3d& inwardDir);

bool tigFrustumHitsStl(const Eigen::Vector3d& weldPt,
                       const Eigen::Vector3d& dir,
                       const TigTorchSpec& spec,
                       const StlClearanceContext& stlCtx,
                       const Scan::QueryFilter& filter);

bool tigFrustumHitsMeshObstacle(const Eigen::Vector3d& weldPt,
                                const Eigen::Vector3d& dir,
                                const TigTorchSpec& spec,
                                const DfmShapeMesh& obsMesh);

bool tigFrustumHitsObstacles(const Eigen::Vector3d& weldPt,
                             const Eigen::Vector3d& dir,
                             const TigTorchSpec& spec,
                             const std::vector<TopoDS_Shape>& obstacles);

} // namespace TubeCAD::TubeCore::detail
