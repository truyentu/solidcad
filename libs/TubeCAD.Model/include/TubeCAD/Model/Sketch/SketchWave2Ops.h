// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchWave2Ops.h
// Layer 2 pure headless Wave-2 2D Sketch operations (INS-SW-06 — ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <TubeCAD/Model/Sketch/SketchFabOps.h>

#include <Eigen/Core>
#include <QString>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

class SketchWave2Ops {
public:
    /**
     * @brief 2D Sketch Fillet with optional Virtual Sharp preservation & Equal-radius linking (INS-SW-06 F01).
     */
    static SketchOpResult filletCornerKeepSharp2D(
        Sketch& sketch,
        int line1Id,
        int line2Id,
        double radiusMm,
        bool keepVirtualSharp = true,
        int equalRefArcId = -1,
        int* outCreatedArcId = nullptr);

    /**
     * @brief 2D Sketch Chamfer supporting Equal/Asymmetric Distance-Distance and Angle-Distance (INS-SW-06 F02).
     */
    static SketchOpResult chamferCorner2D(
        Sketch& sketch,
        int line1Id,
        int line2Id,
        double dist1Mm,
        double dist2Mm,
        bool useAngleDistance = false,
        double angleDeg = 45.0,
        bool keepVirtualSharp = true);

    /**
     * @brief Mirrors 2D sketch entities across a centerline/line entity ID with Equal coupling (INS-SW-06 F03).
     */
    static SketchOpResult mirrorEntitiesAboutLine2D(
        Sketch& sketch,
        const std::vector<int>& entityIds,
        int axisLineId,
        bool copy = true);

    /**
     * @brief 2-direction Linear Sketch Pattern with Skipped Instances (INS-SW-06 F04).
     * Flat index = j * count1 + i (0 is the seed instance).
     */
    static SketchOpResult linearPattern2Axis2D(
        Sketch& sketch,
        const std::vector<int>& entityIds,
        const Eigen::Vector2d& dir1Step,
        int count1,
        const Eigen::Vector2d& dir2Step = Eigen::Vector2d::Zero(),
        int count2 = 1,
        const std::vector<int>& skippedFlatIndices = {});

    /**
     * @brief Circular Sketch Pattern with Equal Spacing or Step Angle and Skipped Instances (INS-SW-06 F04).
     */
    static SketchOpResult circularPatternWithSkip2D(
        Sketch& sketch,
        const std::vector<int>& entityIds,
        const Eigen::Vector2d& center,
        int count,
        double totalOrStepAngleDeg = 360.0,
        bool equalSpacing = true,
        const std::vector<int>& skippedIndices = {});

    /**
     * @brief Regular Polygon (3..40 sides) with Inscribed (Across-Flats) vs Circumscribed circle
     *        plus dashed construction guide circle (INS-SW-06 F05).
     */
    static SketchOpResult addPolygonWithCircleMode(
        Sketch& sketch,
        double cx,
        double cy,
        double circleDiameterMm,
        int sides,
        bool inscribedAcrossFlats = true,
        double rotationDeg = 0.0);

    /**
     * @brief 3-Point Skewed Rectangle from edge p1->p2 and width projection point p3 (INS-SW-06 F05).
     */
    static SketchOpResult addThreePointRectangle(
        Sketch& sketch,
        const Eigen::Vector2d& p1,
        const Eigen::Vector2d& p2,
        const Eigen::Vector2d& p3,
        bool addConstructionDiagonals = false);
};

} // namespace TubeCAD::Model
