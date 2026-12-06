// libs/TubeCAD.SurfaceBRep/src/OcctCutStripBuilder.h
// Private Layer 2 helper: 2D cut-strip construction with T-junction fusion,
// closed-loop prism / open-sheet extrusion, and redundant edge knot cleanup.
#pragma once

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include "OcctFootprintValidator.h"

#include <TopTools_MapOfShape.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Core>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

bool buildWireXYFromPolyline(const std::vector<Eigen::Vector2d>& pts,
                             bool closed,
                             TopoDS_Wire& outWire);

bool resolveProjectionDirection(const ProjectionPlaneFrame& plane,
                                ProjectionDirectionMode mode,
                                const Eigen::Vector3d& customDir,
                                Eigen::Vector3d& outProjDir,
                                std::string& outError);

gp_Trsf makeLocalToWorldTrsf(const ProjectionPlaneFrame& plane);

bool buildClosedLoopsPrism(const std::vector<SketchCurve2D>& curves,
                           const ProjectionPlaneFrame& plane,
                           const Eigen::Vector3d& projDir,
                           double wStart,
                           double wEnd,
                           TopoDS_Shape& outPrism,
                           std::string& outError);

bool buildOpenCurvesCuttingSheet(const std::vector<SketchCurve2D>& curves,
                                 const ProjectedFootprint2D& footprint,
                                 double wStart,
                                 double wEnd,
                                 TopoDS_Shape& outSheet,
                                 std::string& outError);

bool buildFusedGapStripPrisms(const std::vector<SketchCurve2D>& curves,
                              const std::vector<bool>& startSnapped,
                              const std::vector<bool>& endSnapped,
                              const ProjectionPlaneFrame& plane,
                              const Eigen::Vector3d& projDir,
                              double wStart,
                              double wEnd,
                              double panelGapMm,
                              CornerJoinStyle joinStyle,
                              TopoDS_Shape& outFusedPrism,
                              std::vector<TopoDS_Shape>& outFallbackIndividualPrisms,
                              std::string& outError);

// Simplify mathematically redundant knots on 3D cubic BSpline edges (0 6-pole STEP flaws).
// If skipEdges is non-null, unmodified edges shared with targetShape are never mutated.
void simplifyRedundantEdgeKnots(const TopoDS_Shape& shape,
                                double tol = 1e-7,
                                const TopTools_MapOfShape* skipEdges = nullptr);

} // namespace TubeCAD::SurfaceBRep::Detail
