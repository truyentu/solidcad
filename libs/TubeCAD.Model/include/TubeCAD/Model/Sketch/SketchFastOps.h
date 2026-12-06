// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchFastOps.h
#pragma once

#include <TubeCAD/Model/Sketch/SketchFabOps.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class InferredRelationKind {
    None = 0,
    Coincident,
    Midpoint,
    Horizontal,
    Vertical,
    Perpendicular,
    Parallel,
    Tangent,
    Concentric
};

struct InferredRelation {
    InferredRelationKind kind = InferredRelationKind::None;
    QString badgeLabel;
    Eigen::Vector2d snappedPoint2D = Eigen::Vector2d::Zero();
    Eigen::Vector2d wakeStart2D = Eigen::Vector2d::Zero();
    Eigen::Vector2d wakeEnd2D = Eigen::Vector2d::Zero();
    bool hasWakeLine = false;
    int targetEntityId = -1;
};

class SketchFastOps {
public:
    // INS-SW-02 F02: Auto-Inference relations while sketching (suppressed when shiftPressed == true)
    static InferredRelation inferWhileDrawingLine(
        const Sketch& sketch,
        const Eigen::Vector2d& startPt,
        const Eigen::Vector2d& rawCursorPt,
        double snapToleranceMm = 2.5,
        bool shiftPressed = false,
        const std::vector<Eigen::Vector2d>& externalConcentricCenters2D = {});

    // Commits inferred constraint to SolveSpace; safely reverts constraint if over-defined
    static bool commitInferredLineRelation(
        Sketch& sketch,
        int newLineId,
        const InferredRelation& relation);

    // INS-SW-02 F03: Dynamic On-Screen Numeric Input creation + Driving Dimension lock
    static SketchOpResult addLineWithNumericInput(
        Sketch& sketch,
        const Eigen::Vector2d& startPt,
        double lengthMm,
        double angleDeg,
        bool lockDrivingDimension,
        bool construction = false);

    static SketchOpResult addCircleWithNumericInput(
        Sketch& sketch,
        const Eigen::Vector2d& centerPt,
        double diameterMm,
        bool lockDrivingDimension,
        bool construction = false);

    // INS-SW-02 F01 & F05: Center Rectangle with construction diagonals + optional W x H driving dims
    static SketchOpResult addCenterRectWithDiagonals(
        Sketch& sketch,
        const Eigen::Vector2d& centerPt,
        double widthMm,
        double heightMm,
        bool lockDrivingDimensions = false);

    // INS-SW-02 F06 & F07: Power Trim multi-segment scrub stroke + Keep Trimmed as Construction
    static SketchOpResult powerTrimStroke(
        Sketch& sketch,
        const std::vector<Eigen::Vector2d>& strokePolyline2D,
        bool keepTrimmedAsConstruction = false);

    // INS-SW-02 F08..F10: Convert specific 3D Edge(s) & Intersect 3D Solid / Roll Cage Tube with Sketch Plane
    static SketchOpResult convert3DEdgesToSketch(
        Sketch& sketch,
        const std::vector<TopoDS_Edge>& edges,
        bool asConstruction = false);

    static SketchOpResult intersect3DShapeWithSketchPlane(
        Sketch& sketch,
        const TopoDS_Shape& shape3D,
        bool asConstruction = false);
};

} // namespace TubeCAD::Model
