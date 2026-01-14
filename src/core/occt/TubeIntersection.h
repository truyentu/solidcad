/**
 * @file TubeIntersection.h
 * @brief Handles tube-tube intersection detection and Boolean operations
 *
 * Features:
 * - Detect intersection between two tubes
 * - Extract intersection curve (coping profile)
 * - Perform Boolean cut with fuzzy tolerance
 * - Validate intersection results
 */

#pragma once

#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

#include <vector>
#include <optional>

// Forward declarations
struct TubeMember;

/**
 * @struct IntersectionResult
 * @brief Result of tube intersection analysis
 */
struct IntersectionResult {
    bool hasIntersection = false;

    // The intersection curve (coping profile)
    TopoDS_Wire intersectionCurve;

    // Collection of edges that form the intersection
    std::vector<TopoDS_Edge> intersectionEdges;

    // Intersection points
    std::vector<gp_Pnt> intersectionPoints;

    // Center of intersection (average of all points)
    gp_Pnt intersectionCenter;

    // Estimated intersection angle (degrees)
    double intersectionAngle = 0;

    // Which tube is header (larger OD)
    int headerTubeId = -1;
    int branchTubeId = -1;

    // Boolean operation result
    TopoDS_Shape trimmedBranchShape;
    bool trimSuccess = false;

    // Error message if any
    std::string errorMessage;
};

/**
 * @struct CopingProfile
 * @brief Coping (notch) profile for tube cutting
 */
struct CopingProfile {
    // The coping curve projected onto branch tube surface
    TopoDS_Wire copingCurve;

    // Unfolded 2D profile for flat-sheet coping templates
    std::vector<gp_Pnt> unfoldedPoints;

    // Profile parameters
    double branchOD = 0;
    double headerOD = 0;
    double intersectionAngle = 0;  // degrees
    double setback = 0;            // Distance from header centerline to cope start

    bool isValid = false;
};

/**
 * @class TubeIntersection
 * @brief Handles tube-tube intersection operations
 */
class TubeIntersection
{
public:
    TubeIntersection();
    ~TubeIntersection();

    // === Configuration ===

    /**
     * @brief Set fuzzy tolerance for Boolean operations
     * If not set, will be calculated as 0.001 * min(radius)
     */
    void setFuzzyTolerance(double tolerance);
    double fuzzyTolerance() const { return m_fuzzyTolerance; }

    /**
     * @brief Enable/disable automatic tolerance calculation
     */
    void setAutoTolerance(bool enabled) { m_autoTolerance = enabled; }
    bool isAutoTolerance() const { return m_autoTolerance; }

    /**
     * @brief Set precision for shape fixing
     */
    void setFixPrecision(double precision) { m_fixPrecision = precision; }
    double fixPrecision() const { return m_fixPrecision; }

    // === Intersection Detection ===

    /**
     * @brief Check if two tubes intersect
     * @param tube1 First tube
     * @param tube2 Second tube
     * @return true if tubes intersect
     */
    bool doTubesIntersect(const TubeMember& tube1, const TubeMember& tube2);

    /**
     * @brief Analyze intersection between two tubes
     * @param tube1 First tube
     * @param tube2 Second tube
     * @return IntersectionResult with full analysis
     */
    IntersectionResult analyzeIntersection(const TubeMember& tube1,
                                           const TubeMember& tube2);

    // === Boolean Operations ===

    /**
     * @brief Trim branch tube with header tube
     * @param branch Tube to be trimmed (smaller OD typically)
     * @param header Tube to trim against (larger OD typically)
     * @return Trimmed shape, or null if failed
     */
    std::optional<TopoDS_Shape> trimBranchWithHeader(const TubeMember& branch,
                                                      const TubeMember& header);

    /**
     * @brief Trim using pre-built shapes
     */
    std::optional<TopoDS_Shape> trimShapes(const TopoDS_Shape& branchShape,
                                            const TopoDS_Shape& headerShape,
                                            double branchRadius = 0,
                                            double headerRadius = 0);

    // === Coping Profile ===

    /**
     * @brief Generate coping profile for branch tube
     * @param intersection Previously computed intersection result
     * @return CopingProfile for tube cutting
     */
    CopingProfile generateCopingProfile(const IntersectionResult& intersection);

    /**
     * @brief Generate coping profile from two tubes
     */
    CopingProfile generateCopingProfile(const TubeMember& branch,
                                        const TubeMember& header);

    // === Validation ===

    /**
     * @brief Validate a shape
     * @return true if valid, false otherwise
     */
    bool validateShape(const TopoDS_Shape& shape) const;

    /**
     * @brief Try to fix an invalid shape
     * @return Fixed shape, or original if cannot fix
     */
    TopoDS_Shape fixShape(const TopoDS_Shape& shape) const;

    // === Utilities ===

    /**
     * @brief Get last error message
     */
    const std::string& lastError() const { return m_lastError; }

    /**
     * @brief Calculate intersection angle between two tubes
     * @param tube1 First tube
     * @param tube2 Second tube
     * @param atPoint Point where to calculate angle
     * @return Angle in degrees
     */
    double calculateIntersectionAngle(const TubeMember& tube1,
                                      const TubeMember& tube2,
                                      const gp_Pnt& atPoint) const;

private:
    /**
     * @brief Quick bounding box intersection check
     */
    bool boundingBoxesIntersect(const TopoDS_Shape& shape1,
                                 const TopoDS_Shape& shape2) const;

    /**
     * @brief Extract intersection curve from Boolean result
     */
    TopoDS_Wire extractIntersectionCurve(const TopoDS_Shape& branchShape,
                                          const TopoDS_Shape& headerShape) const;

    /**
     * @brief Get tube axis direction at a point
     */
    gp_Dir getTubeAxisAtPoint(const TubeMember& tube, const gp_Pnt& point) const;

    /**
     * @brief Calculate fuzzy tolerance from tube dimensions
     */
    double calculateFuzzyTolerance(double radius1, double radius2) const;

    // Configuration
    double m_fuzzyTolerance = 0.01;
    bool m_autoTolerance = true;
    double m_fixPrecision = 0.001;

    // State
    mutable std::string m_lastError;
};
