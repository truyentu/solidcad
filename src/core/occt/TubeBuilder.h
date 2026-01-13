/**
 * @file TubeBuilder.h
 * @brief OCCT-based tube/pipe builder from PI points
 */

#pragma once

#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pnt.hxx>
#include <vector>
#include <string>
#include <memory>

/**
 * @struct BendNode
 * @brief Represents a point on the tube centerline
 */
struct BendNode {
    gp_Pnt position;      // PI - Point of Intersection
    double bendRadius;    // CLR - Center Line Radius (0 for endpoints)

    BendNode() : position(0, 0, 0), bendRadius(0) {}
    BendNode(const gp_Pnt& pos, double radius = 0)
        : position(pos), bendRadius(radius) {}
    BendNode(double x, double y, double z, double radius = 0)
        : position(x, y, z), bendRadius(radius) {}
};

/**
 * @struct LRARecord
 * @brief Length-Rotation-Angle record for CNC bending
 */
struct LRARecord {
    int bendIndex;        // Bend sequence number (1-based)
    double length;        // Feed length to next bend (mm)
    double rotation;      // Plane rotation angle (degrees)
    double angle;         // Bend angle (degrees)
    double clr;           // Center Line Radius (mm)
};

/**
 * @enum CenterlineSegmentType
 * @brief Type of centerline segment
 */
enum class CenterlineSegmentType {
    Line,
    Arc
};

/**
 * @struct CenterlineSegment
 * @brief A segment of the centerline (Line or Arc)
 * Used for building centerline from SegmentManager
 */
struct CenterlineSegment {
    CenterlineSegmentType type;

    // For Line: start and end points
    // For Arc: start, mid, end points
    gp_Pnt p1, p2, p3;  // p3 only used for Arc

    // For Arc: additional parameters
    gp_Pnt center;
    double radius;
    gp_Dir normal;  // Arc plane normal

    CenterlineSegment() : type(CenterlineSegmentType::Line), radius(0) {}
};

/**
 * @class TubeBuilder
 * @brief Builds solid pipe geometry from PI points using OpenCASCADE
 *
 * Workflow:
 * 1. Set tube parameters (diameter, wall thickness, default bend radius)
 * 2. Add bend nodes (PI points)
 * 3. Build centerline (Line-Arc-Line algorithm with G1 continuity)
 * 4. Build solid pipe (BRepOffsetAPI_MakePipe)
 * 5. Export to STEP or calculate LRA
 */
class TubeBuilder {
public:
    TubeBuilder();
    ~TubeBuilder();

    // === Configuration ===
    void setOuterDiameter(double diameter);
    void setWallThickness(double thickness);
    void setDefaultBendRadius(double radius);

    double outerDiameter() const;
    double wallThickness() const;
    double defaultBendRadius() const;

    // === Node Management ===
    void addNode(const BendNode& node);
    void addNode(double x, double y, double z, double bendRadius = 0);
    void insertNode(size_t index, const BendNode& node);
    void updateNode(size_t index, const BendNode& node);
    void removeNode(size_t index);
    void clearNodes();

    size_t nodeCount() const;
    const BendNode& node(size_t index) const;
    const std::vector<BendNode>& nodes() const;

    // === Build Operations ===
    bool buildCenterline();
    bool buildCenterlineFromSegments(const std::vector<CenterlineSegment>& segments);
    bool buildSolidPipe();

    /**
     * @brief Build solid pipe from segments using TOROIDAL_SURFACE for bends
     *
     * This method creates pipe geometry compatible with tube bending CNC software
     * by using BRepPrimAPI_MakeTorus for bend sections (creates TOROIDAL_SURFACE)
     * and BRepPrimAPI_MakeCylinder for straight sections (creates CYLINDRICAL_SURFACE).
     *
     * Output matches SolidWorks STEP AP203 format.
     *
     * @param segments Vector of CenterlineSegment (from SegmentManager)
     * @return true if build succeeded
     */
    bool buildSolidPipeFromSegments(const std::vector<CenterlineSegment>& segments);

    bool validate() const;

    // === Results ===
    TopoDS_Wire centerline() const;
    TopoDS_Shape solidPipe() const;
    std::vector<LRARecord> calculateLRA() const;

    // === Export ===
    bool exportSTEP(const std::string& filename) const;
    bool exportLRA(const std::string& filename) const;

    // === Error Handling ===
    std::string lastError() const;
    bool hasError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
