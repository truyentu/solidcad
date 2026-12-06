// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchDrawAndSplitOps.h
// Pure Layer 2 2D draw & split math: Tangent Arc, 3-Point Arc, Corner Rect H/V, Midpoint Line, Split Entities.
#pragma once

#include <TubeCAD/Model/Sketch/SketchFabOps.h>

#include <Eigen/Core>
#include <vector>

namespace TubeCAD::Model {

class Sketch;
class SketchPoint;

struct ArcGeom2D {
    bool valid = false;
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double startAngle = 0.0; // radians
    double endAngle = 0.0;   // radians
    bool ccw = true;
};

class SketchDrawAndSplitOps {
public:
    // Exact circle passing through startPt & endPt with tangentDir at startPt
    static ArcGeom2D computeTangentArcGeometry(
        const Eigen::Vector2d& startPt,
        const Eigen::Vector2d& tangentDir,
        const Eigen::Vector2d& endPt);

    // Exact circumcircle through p1 (start), p2 (end), p3 (point on arc); rejects collinear triples
    static ArcGeom2D computeThreePointArc(
        const Eigen::Vector2d& p1,
        const Eigen::Vector2d& p2,
        const Eigen::Vector2d& p3);

    // Create a CCW-normalized SketchArc honoring desired sweep direction (CCW or CW) with |S-C| == |E-C| <= 1e-6.
    // Returns the geometric end point (endPt) so chained drawing continues cleanly from the right tip.
    static SketchPoint* createOrientedArc(
        Sketch& sketch,
        const Eigen::Vector2d& center,
        SketchPoint* startPt,
        SketchPoint* endPt,
        bool wantCCW,
        int* outArcId = nullptr);

    // Corner Rectangle with 4 edges + 4 Horizontal/Vertical constraints
    static SketchOpResult addCornerRectConstrained(
        Sketch& sketch,
        double x1, double y1,
        double x2, double y2);

    // Midpoint Line symmetric about midPt with SLVS_C_AT_MIDPOINT constraint
    static SketchOpResult addMidpointLine(
        Sketch& sketch,
        const Eigen::Vector2d& midPt,
        const Eigen::Vector2d& endPt,
        bool construction = false);

    // Tangent Arc continuing from an existing Line or Arc endpoint (attaches Tangent constraint)
    static SketchOpResult addTangentArcFromEndpoint(
        Sketch& sketch,
        int existingCurveId,
        int endpointId,
        const Eigen::Vector2d& targetPt2D,
        int* outNewEndPointId = nullptr);

    // Split Line -> 2 Lines, Arc -> 2 Arcs, or Circle -> 2 closed semicircles at projected point
    static SketchOpResult splitEntityAtPoint(
        Sketch& sketch,
        int entityId,
        const Eigen::Vector2d& pickPt2D);

    // Extract outward unit tangent at an endpoint of a Line or Arc
    static bool endpointOutwardTangent(
        const Sketch& sketch,
        int curveId,
        int endpointId,
        Eigen::Vector2d& outTangent);
};

} // namespace TubeCAD::Model
