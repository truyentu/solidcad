// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchProjectionAndFit.h
#pragma once

#include <TubeCAD/Model/Sketch/SketchFabOps.h>

#include <Eigen/Core>
#include <QString>
#include <optional>
#include <vector>

class TopoDS_Shape;

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Parameters for Smart Fit-Segment polyline-to-CAD conversion (Spec 10 §1.5).
 */
struct SmartFitOptions {
    double rdpEpsilonMm = 0.05;
    double cornerAngleDeg = 20.0;
    double arcAdvantageRatio = 0.6;
    double minArcAngleDeg = 15.0;
    double minRadiusMm = 1.0;
    double maxRadiusMm = 2000.0;
    bool construction = false;
};

/**
 * @brief Quantitative output from Smart Fit-Segment conversion.
 */
struct SmartFitResult {
    bool success = false;
    int lineCount = 0;
    int arcCount = 0;
    int circleCount = 0;
    double maxRmsMm = 0.0;
    std::vector<int> createdEntityIds;
    QString errorCode;
};

/**
 * @brief Layer 2 Smart Fit STL polyline converter & 3D-to-Sketch projector (M2-03).
 *
 * Covers functions (23) and (24) in Spec 10 §1.5 / §2.1:
 *  - smartFitPolylineToSketch: RDP simplification + corner/tangent split +
 *    PCA Line vs Taubin Algebraic Circle fit with shared chained endpoints.
 *  - project3DShapeToSketch: projects OCCT TopoDS_Shape edges onto sketch.plane().
 *  - project3DPointsOrAxisToSketch: projects 3D datum point & optional axis onto sketch.plane().
 */
class SketchProjectionAndFit {
public:
    static SmartFitResult smartFitPolylineToSketch(Sketch& sketch,
                                                   const std::vector<Eigen::Vector2d>& polyline2D,
                                                   bool closed = false,
                                                   const SmartFitOptions& opts = {});

    static SketchOpResult project3DShapeToSketch(Sketch& sketch,
                                                 const TopoDS_Shape& shape,
                                                 bool asConstruction = true);

    static SketchOpResult project3DPointsOrAxisToSketch(
        Sketch& sketch,
        const Eigen::Vector3d& point3D,
        const std::optional<Eigen::Vector3d>& axisDir3D = std::nullopt,
        double axisHalfLengthMm = 50.0,
        bool asConstruction = true);
};

} // namespace TubeCAD::Model
