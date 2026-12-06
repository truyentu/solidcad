// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/ClosedProfileFinder.h
#pragma once

#include <Eigen/Core>
#include <vector>

namespace TubeCAD::Model {

class Sketch;
class SketchPoint;

enum class ProfileEdgeKind {
    Line,
    Arc,
    FullCircle
};

struct ProfileEdge2D {
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    int sourceEntityId = -1;
    Eigen::Vector2d start{0.0, 0.0};
    Eigen::Vector2d end{0.0, 0.0};
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double startAngle = 0.0; // radians
    double endAngle = 0.0;   // radians; CCW if ccw == true, CW if ccw == false
    bool ccw = true;
};

struct SketchProfile {
    int profileId = 0;
    std::vector<ProfileEdge2D> outerEdges;                   // guaranteed CCW, outerArea > 0
    std::vector<std::vector<ProfileEdge2D>> innerHoleLoops;  // each guaranteed CW, holeArea < 0
    double outerAreaMm2 = 0.0;
    double netAreaMm2 = 0.0;
    Eigen::Vector2d centroid2D{0.0, 0.0};
    std::vector<Eigen::Vector2d> outerPolygon2D;
    std::vector<std::vector<Eigen::Vector2d>> innerPolygons2D;
};

/**
 * @brief Planar half-edge arrangement solver for closed multi-hole 2D sketch profiles.
 *
 * Implements Spec 10 §2.2:
 *  1. Filters out construction entities.
 *  2. Subdivides Line/Arc/Circle curves at exact 2D intersections (mergeTolMm).
 *  3. Iteratively prunes dangling vertices (degree <= 1).
 *  4. Extracts minimal bounded CCW faces via sorted half-edge arrangement.
 *  5. Builds outer-vs-hole containment hierarchy via winding number tests.
 */
class ClosedProfileFinder {
public:
    static std::vector<SketchProfile> findProfiles(const Sketch& sketch, double mergeTolMm = 1e-4);

    static bool hasSelfIntersections(const Sketch& sketch, double tolMm = 1e-4);

    static std::vector<SketchPoint*> findOpenEndpoints(const Sketch& sketch, double mergeTolMm = 1e-4);
};

} // namespace TubeCAD::Model
