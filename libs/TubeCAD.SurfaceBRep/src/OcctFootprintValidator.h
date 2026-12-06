// libs/TubeCAD.SurfaceBRep/src/OcctFootprintValidator.h
// Private Layer 2 helper: 2D projected footprint extraction, curve completeness validation
// (ERR_SPLIT_CURVE_INCOMPLETE + 3D endpoint lifting), and 2D region classification.
#pragma once

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <Eigen/Core>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

struct ProjectedTri2D {
    Eigen::Vector2d a;
    Eigen::Vector2d b;
    Eigen::Vector2d c;
    Eigen::Vector3d a3;
    Eigen::Vector3d b3;
    Eigen::Vector3d c3;
    Eigen::Vector2d bbMin;
    Eigen::Vector2d bbMax;
    int faceIndex = -1;
};

struct ProjectedFootprint2D {
    bool valid = false;
    ProjectionPlaneFrame plane;
    Eigen::Vector3d projDir = Eigen::Vector3d::UnitZ();
    Eigen::Vector2d uvMin = Eigen::Vector2d::Zero();
    Eigen::Vector2d uvMax = Eigen::Vector2d::Zero();
    double wMin = 0.0;
    double wMax = 0.0;
    std::vector<TopoDS_Face> faces;
    std::vector<ProjectedTri2D> tris;

    int gridNx = 1;
    int gridNy = 1;
    double cellW = 1.0;
    double cellH = 1.0;
    std::vector<std::vector<int>> gridCells;

    bool pointInsideOrNearFootprint(const Eigen::Vector2d& p, double marginMm) const;
    bool pointTrappedInInteriorHole(const Eigen::Vector2d& p) const;
    bool segmentIntersectsFootprint(const Eigen::Vector2d& p0, const Eigen::Vector2d& p1) const;
    bool liftPointToSurface3D(const Eigen::Vector2d& p,
                              bool forwardOnly,
                              Eigen::Vector3d& outWorldPt) const;
};

struct CurveValidationOutput {
    bool validInput = true;
    bool complete = false;
    bool hasFootprintIntersection = false;
    bool hasBoundaryCrossing = false;
    std::vector<Eigen::Vector2d> dangling2D;
    std::vector<Eigen::Vector3d> dangling3D;
    std::vector<bool> startSnappedToOther;
    std::vector<bool> endSnappedToOther;
    std::vector<SketchCurve2D> cleanedCurves;
    std::string errorMessage;
};

bool projectWorldPointAlongDir(const ProjectionPlaneFrame& plane,
                               const Eigen::Vector3d& projDir,
                               const Eigen::Vector3d& worldPt,
                               Eigen::Vector2d& outUv,
                               double& outW);

ProjectedFootprint2D buildProjectedFootprint2D(const TopoDS_Shape& targetShape,
                                               const ProjectionPlaneFrame& plane,
                                               const Eigen::Vector3d& projDir,
                                               bool forwardOnly,
                                               double meshDeflectionMm = 0.4);

CurveValidationOutput validateSketchCurvesCompleteness(
    const ProjectedFootprint2D& footprint,
    const std::vector<SketchCurve2D>& rawCurves,
    bool forwardOnly,
    double snapTolMm,
    double boundaryMarginMm);

// Chain open curves that meet end-to-end (L-junctions / collinear splits) into single polylines,
// then recompute true interior T-junction snap flags.
void chainEndToEndSplitCurves(std::vector<SketchCurve2D>& curves,
                              double snapTolMm,
                              std::vector<bool>& outStartTSnapped,
                              std::vector<bool>& outEndTSnapped);

// Verify that every split curve crossing the footprint leaves surviving material on BOTH sides
// after removing +/-halfW around all split curves (catches vanished panels).
bool validateSplitCurvesKeepBothSides(const ProjectedFootprint2D& footprint,
                                      const std::vector<SketchCurve2D>& curves,
                                      double halfW,
                                      std::string& outError);

bool isPointInsideSingleCurve2D(const Eigen::Vector2d& p, const SketchCurve2D& curve);

bool isPointInsideClosedCurves2D(const Eigen::Vector2d& p,
                                 const std::vector<SketchCurve2D>& curves);

double signedSideOfOpenCurve2D(const Eigen::Vector2d& p, const SketchCurve2D& curve);

} // namespace TubeCAD::SurfaceBRep::Detail
