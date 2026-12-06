// libs/TubeCAD.SurfaceBRep/src/PanelUidMatcher.h
// Private Layer 2 helper: panel geometric signatures, exact Hungarian panelUid matching,
// and honest 3D seam-wall gap verification across split panels.
#pragma once

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <TopoDS_Shape.hxx>

#include <Eigen/Core>

#include <cstdint>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

struct ShapeGeometryStats {
    double surfaceAreaMm2 = 0.0;
    double volumeMm3 = 0.0;
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    Eigen::Vector3d bboxMin = Eigen::Vector3d::Zero();
    Eigen::Vector3d bboxMax = Eigen::Vector3d::Zero();
    bool hasBbox = false;
};

struct GapMeasurementSummary {
    double minMm = 0.0;
    double meanMm = 0.0;
    double maxMm = 0.0;
    int sampleCount = 0;
    int pairCount = 0;
};

ShapeGeometryStats computeShapeGeometryStats(const TopoDS_Shape& shape, bool isSolid);

// Compute 2D projected bounding extent (min of uSpan, vSpan) of a shape in plane coordinates.
double computeMinProjectedExtentMm(const TopoDS_Shape& shape,
                                   const ProjectionPlaneFrame& plane,
                                   const Eigen::Vector3d& projDir);

PanelSignature buildPanelSignature(const ShapeGeometryStats& panelStats,
                                   const Eigen::Vector3d& masterBboxMin,
                                   const Eigen::Vector3d& masterBboxMax,
                                   double totalPanelsAreaMm2);

// Exact Kuhn-Munkres / Hungarian minimum-cost assignment for rectangular M x N matrix.
// Returns vector of length M: assignment[row] = matched column index in [0, N) or -1.
std::vector<int> solveHungarianMinCost(const std::vector<std::vector<double>>& costMatrix);

// Match new panels against previousPanels, preserving UIDs across Master Shell rebuilds.
std::vector<uint64_t> matchPanelUidsHungarian(
    const std::vector<PanelSignature>& previousPanels,
    const std::vector<PanelSignature>& newPanels,
    uint64_t nextUidSeed);

// Measure actual 3D gap distance between opposing seam walls (Solid) or seam edges (Shell).
GapMeasurementSummary measureOppositeSeamGaps(
    const std::vector<SplitPanelPiece>& panels,
    const ProjectionPlaneFrame& plane,
    const Eigen::Vector3d& projDir,
    double expectedGapMm);

} // namespace TubeCAD::SurfaceBRep::Detail
