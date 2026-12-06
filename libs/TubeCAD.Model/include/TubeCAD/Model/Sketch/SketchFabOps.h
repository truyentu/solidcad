// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchFabOps.h
#pragma once

#include <Eigen/Core>
#include <QString>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Result returned by 2D sketch fabrication and pattern operations.
 *
 * createdEntityIds / removedEntityIds record primary geometric entities
 * (lines, arcs, circles, and standalone points) created or removed by the op.
 */
struct SketchOpResult {
    bool success = false;
    QString errorCode;
    std::vector<int> createdEntityIds;
    std::vector<int> removedEntityIds;
};

/**
 * @brief Layer 2 pure 2D fabrication & patterning operations on Sketch (M2-02).
 *
 * Covers functions (19), (22), (25), (26), (27a), (27b), (28) in Spec 10 §2.3.
 * All operations operate strictly in sketch local 2D (u, v) coordinates and
 * keep Sketch and SolveSpace entity state synchronized.
 */
class SketchFabOps {
public:
    static SketchOpResult addCenterRectangle(Sketch& sketch,
                                             double cx, double cy,
                                             double width, double height,
                                             bool construction = false);

    static SketchOpResult addSlot(Sketch& sketch,
                                  double x1, double y1,
                                  double x2, double y2,
                                  double width,
                                  bool construction = false);

    static SketchOpResult addRegularPolygon(Sketch& sketch,
                                            double cx, double cy,
                                            double radius, int sides,
                                            double rotationDeg = 0.0,
                                            bool construction = false);

    static SketchOpResult trimLineAtPoint(Sketch& sketch,
                                          int lineId,
                                          double pickX, double pickY);

    static SketchOpResult extendLineToNearestBoundary(Sketch& sketch,
                                                      int lineId,
                                                      bool fromEnd);

    static SketchOpResult offsetClosedProfile2D(Sketch& sketch,
                                                int profileIndex,
                                                double offsetMm);

    static SketchOpResult filletCorner2D(Sketch& sketch,
                                         int line1Id, int line2Id,
                                         double radiusMm);

    static SketchOpResult addCornerReliefMouseHole(Sketch& sketch,
                                                   int line1Id, int line2Id,
                                                   double radiusMm,
                                                   double offsetAlongBisectorMm = 0.0);

    static SketchOpResult mirrorEntities2D(Sketch& sketch,
                                           const std::vector<int>& entityIds,
                                           const Eigen::Vector2d& axisP1,
                                           const Eigen::Vector2d& axisP2,
                                           bool copy = true);

    static SketchOpResult linearPattern2D(Sketch& sketch,
                                          const std::vector<int>& entityIds,
                                          const Eigen::Vector2d& step,
                                          int count);

    static SketchOpResult circularPattern2D(Sketch& sketch,
                                            const std::vector<int>& entityIds,
                                            const Eigen::Vector2d& center,
                                            int count,
                                            double totalAngleDeg = 360.0);
};

} // namespace TubeCAD::Model
