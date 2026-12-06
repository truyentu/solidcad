/**
 * @file CenterlinePoint.h
 * @brief Data structures for tube centerline points
 *
 * Defines the point types and states used in the tube drawing workflow:
 * - ANCHOR: Fixed to STL mesh surface
 * - FIXED: Confirmed position, can be unlocked
 * - FLEXIBLE: Active dragging point
 */

#pragma once

#include <gp_Pnt.hxx>
#include <cstdint>
#include <vector>

using MeshCellId = int64_t;

/**
 * @enum PointState
 * @brief State of a centerline point
 */
enum class PointState {
    ANCHOR,     ///< Anchored to mesh, cannot move (first point only)
    FIXED,      ///< Position confirmed, can unlock to edit
    FLEXIBLE,   ///< Active point being dragged
    TANGENT     ///< Tangent point on a line segment, constrained to move along line
};

/**
 * @struct TubeCenterlinePoint
 * @brief A single point on the tube centerline for interactive drawing
 *
 * Note: Named TubeCenterlinePoint to avoid conflict with CenterlinePoint
 * in CenterlineExtractor.h which is used for automatic extraction.
 */
struct TubeCenterlinePoint {
    int id = -1;                          ///< Unique ID within tube
    gp_Pnt position;                      ///< 3D position
    PointState state = PointState::FLEXIBLE;  ///< Current state

    // === Mesh Anchor Data (only for ANCHOR points) ===
    MeshCellId meshCellId = -1;           ///< Triangle ID on STL mesh
    double barycentricCoords[3] = {0, 0, 0}; ///< Position on triangle (u, v, w)

    // === Bend Data ===
    bool hasBend = false;                 ///< True if this is a bend point
    double bendRadius = 0.0;              ///< Bend radius (CLR) in mm

    // === Tangent Point Constraint Data (only for TANGENT points) ===
    int constrainedToSegment = -1;        ///< Index of segment this point is constrained to
    double parameterOnLine = 0.5;         ///< Parameter [0,1] along the segment

    // === Constructors ===
    TubeCenterlinePoint() : position(0, 0, 0) {}

    TubeCenterlinePoint(const gp_Pnt& pos, PointState st = PointState::FLEXIBLE)
        : position(pos), state(st) {}

    TubeCenterlinePoint(double x, double y, double z, PointState st = PointState::FLEXIBLE)
        : position(x, y, z), state(st) {}

    // === Convenience Methods ===
    bool isAnchor() const { return state == PointState::ANCHOR; }
    bool isFixed() const { return state == PointState::FIXED; }
    bool isFlexible() const { return state == PointState::FLEXIBLE; }
    bool isTangent() const { return state == PointState::TANGENT; }
    bool isMovable() const { return state == PointState::FLEXIBLE || state == PointState::TANGENT; }

    /**
     * @brief Set barycentric coordinates for mesh anchoring
     */
    void setMeshAnchor(MeshCellId cellId, double u, double v, double w) {
        meshCellId = cellId;
        barycentricCoords[0] = u;
        barycentricCoords[1] = v;
        barycentricCoords[2] = w;
    }
};

/**
 * @enum DrawingSegmentType
 * @brief Type of segment between centerline points (for interactive drawing)
 *
 * Note: Renamed from CenterlineSegmentType to avoid conflict with
 * CenterlineSegmentType in TubeBuilder.h which is used for OCCT solid building.
 */
enum class DrawingSegmentType {
    LINE,       ///< Straight line segment
    ARC         ///< Tangent arc (bend)
};

/**
 * @struct DrawingSegment
 * @brief A segment connecting two centerline points (for interactive drawing)
 *
 * Note: Renamed from CenterlineSegment to avoid conflict with
 * CenterlineSegment in TubeBuilder.h which is used for OCCT solid building.
 */
struct DrawingSegment {
    DrawingSegmentType type = DrawingSegmentType::LINE;
    int startPointIdx = -1;               ///< Index of start point
    int endPointIdx = -1;                 ///< Index of end point
    bool confirmed = false;               ///< True when both points are FIXED/ANCHOR

    // === Arc Data (only for ARC segments) ===
    double arcRadius = 0.0;               ///< Arc radius (CLR)
    gp_Pnt arcCenter;                     ///< Arc center point
    double arcAngle = 0.0;                ///< Arc angle in degrees (bend angle)
    gp_Pnt arcNormal;                     ///< Normal of arc plane (stored as point for simplicity)
    double arcLength = 0.0;               ///< Arc length in mm
    double tangentDistance = 0.0;         ///< Distance from junction to tangent point
    std::vector<gp_Pnt> arcSamples;       ///< Sampled points for VTK rendering

    // Default constructor
    DrawingSegment()
        : type(DrawingSegmentType::LINE)
        , startPointIdx(-1)
        , endPointIdx(-1)
        , confirmed(false)
        , arcRadius(0.0)
        , arcCenter(0.0, 0.0, 0.0)
        , arcAngle(0.0)
        , arcNormal(0.0, 0.0, 1.0)
        , arcLength(0.0)
        , tangentDistance(0.0)
        , arcSamples()
    {}

    // Parameterized constructor
    DrawingSegment(int start, int end, DrawingSegmentType t = DrawingSegmentType::LINE)
        : type(t)
        , startPointIdx(start)
        , endPointIdx(end)
        , confirmed(false)
        , arcRadius(0.0)
        , arcCenter(0.0, 0.0, 0.0)
        , arcAngle(0.0)
        , arcNormal(0.0, 0.0, 1.0)
        , arcLength(0.0)
        , tangentDistance(0.0)
        , arcSamples()
    {}

    // Rule of Five: Explicit copy/move to ensure proper memory management
    DrawingSegment(const DrawingSegment&) = default;
    DrawingSegment(DrawingSegment&&) noexcept = default;
    DrawingSegment& operator=(const DrawingSegment&) = default;
    DrawingSegment& operator=(DrawingSegment&&) noexcept = default;
    ~DrawingSegment() = default;
};

/**
 * @enum TubeSectionType
 * @brief Type of tube section between two tangent points
 */
enum class TubeSectionType {
    STRAIGHT,   ///< Straight tube section
    ARC         ///< Arc/bend tube section with specified radius
};

/**
 * @struct TubeSection
 * @brief A tube section between two TANGENT points
 *
 * Created by user selecting two TANGENT points and clicking Straight/Arc button.
 * Used for tube geometry generation.
 */
struct TubeSection {
    int id = -1;                          ///< Unique section ID
    TubeSectionType type = TubeSectionType::STRAIGHT;

    // Point references (indices into centerline points array)
    int startPointIdx = -1;               ///< First TANGENT point
    int endPointIdx = -1;                 ///< Second TANGENT point

    // Arc parameters (only for ARC type)
    double arcRadius = 0.0;               ///< User-specified arc radius (CLR)
    gp_Pnt arcCenter;                     ///< Calculated arc center
    double arcAngle = 0.0;                ///< Calculated arc angle in radians

    // State
    bool isBuilt = false;                 ///< True if geometry has been built

    TubeSection() : arcCenter(0, 0, 0) {}

    TubeSection(int start, int end, TubeSectionType t = TubeSectionType::STRAIGHT)
        : type(t), startPointIdx(start), endPointIdx(end), arcCenter(0, 0, 0) {}

    bool isStraight() const { return type == TubeSectionType::STRAIGHT; }
    bool isArc() const { return type == TubeSectionType::ARC; }
};
