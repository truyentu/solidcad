// libs/TubeCAD.SurfaceBRep/src/OcctTrimSplitCommon.h
// Shared private Layer 2 topology helpers for trimByProjectedSketch & splitPanelsWithGap.
#pragma once

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <BRepBuilderAPI_MakeShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS_Shape.hxx>

#include <Eigen/Core>

#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

bool hasSolidSubshape(const TopoDS_Shape& shape);

bool validateOrFixShape(TopoDS_Shape& shape,
                        bool isSolid,
                        double fuzzyTol,
                        TopTools_MapOfShape* trackedFaces = nullptr,
                        TopTools_MapOfShape* trackedEdges = nullptr);

Eigen::Vector3d pickInteriorPointOnShape(const TopoDS_Shape& shape, const Eigen::Vector3d& fallbackPt);

TopTools_MapOfShape collectSurvivingTargetFaces(const TopoDS_Shape& prevShape,
                                                const TopTools_MapOfShape* prevTrackedFaces,
                                                BRepBuilderAPI_MakeShape& algo);

std::vector<TopoDS_Shape> extractConnectedShellComponents(const TopoDS_Shape& shape,
                                                          const TopTools_MapOfShape& blockedEdges,
                                                          double sewTol);

std::vector<TopoDS_Shape> extractPiecesFromShape(const TopoDS_Shape& shape,
                                                 bool isSolid,
                                                 const TopTools_MapOfShape& blockedEdges,
                                                 double fuzzyTol);

std::vector<TopoDS_Shape> collectCutBoundaryEdges(const TopoDS_Shape& resultShape,
                                                  bool isSolid,
                                                  const TopTools_MapOfShape& targetOrigOrModFaces,
                                                  const TopTools_MapOfShape& sectionEdges);

int findClosestPieceIndex(const std::vector<TopoDS_Shape>& pieces,
                          const Eigen::Vector3d& worldPt);

TopoDS_Shape combineShapes(const std::vector<TopoDS_Shape>& pieces);

} // namespace TubeCAD::SurfaceBRep::Detail
