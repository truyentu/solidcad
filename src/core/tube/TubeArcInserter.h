/**
 * @file TubeArcInserter.h
 * @brief Auto-arc insertion algorithm for tube centerlines
 *
 * Implements the Angle Bisector Method for calculating fillet arcs
 * at junction points where tube segments meet at an angle.
 *
 * Algorithm:
 * - Detects angle between consecutive line segments
 * - Calculates arc that is tangent to both lines
 * - Returns tangent points (T1, T2) and arc parameters
 *
 * Reference: AutoArcTubeWorkflow.md
 */

#pragma once

#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <gp_Dir.hxx>
#include <gp_Ax2.hxx>
#include <QString>
#include <vector>

/**
 * @class TubeArcInserter
 * @brief Static utility class for arc calculations
 */
class TubeArcInserter
{
public:
    /**
     * @struct ArcResult
     * @brief Result of arc calculation
     */
    struct ArcResult {
        gp_Pnt tangent1;           ///< T1 - start of arc (on line 1)
        gp_Pnt tangent2;           ///< T2 - end of arc (on line 2)
        gp_Pnt center;             ///< Arc center point
        gp_Pnt midpoint;           ///< Arc midpoint (for visualization)
        gp_Dir normal;             ///< Normal to arc plane
        double radius;             ///< CLR (Centerline Radius)
        double bendAngle;          ///< Bend angle in degrees (180 - alpha)
        double arcLength;          ///< Arc length in mm
        double tangentDistance;    ///< Distance from junction to tangent point
        std::vector<gp_Pnt> samplePoints;  ///< Sampled points for VTK rendering
        bool valid = false;        ///< Whether calculation succeeded
        QString errorMessage;      ///< Error description if invalid
    };

    // === Core Calculations ===

    /**
     * @brief Calculate angle between three points in degrees
     * @param p0 First point (end of first segment)
     * @param p1 Junction point (vertex)
     * @param p2 Second point (start of second segment)
     * @return Angle at p1 in degrees [0, 180]
     *
     * Returns the interior angle, i.e., the angle you'd measure
     * with a protractor at the junction point.
     */
    static double calculateAngleDegrees(
        const gp_Pnt& p0,
        const gp_Pnt& p1,
        const gp_Pnt& p2);

    /**
     * @brief Calculate fillet arc using Angle Bisector Method
     * @param p0 First point (end of first segment)
     * @param p1 Junction point (vertex to be replaced by arc)
     * @param p2 Second point (start of second segment)
     * @param radius Desired bend radius (CLR)
     * @param numSamples Number of sample points for visualization (default: 16)
     * @return ArcResult with tangent points, center, and samples
     *
     * Algorithm:
     * 1. Calculate half-angle: α/2 where α is the interior angle
     * 2. Tangent distance: d = R / tan(α/2)
     * 3. T1 = P1 + d * normalize(P0 - P1)
     * 4. T2 = P1 + d * normalize(P2 - P1)
     * 5. Center = P1 + (R / sin(α/2)) * bisector_direction
     * 6. Sample arc from T1 to T2 around center
     */
    static ArcResult calculateFilletArc(
        const gp_Pnt& p0,
        const gp_Pnt& p1,
        const gp_Pnt& p2,
        double radius,
        int numSamples = 16);

    /**
     * @brief Validate if arc fits between adjacent segments
     * @param arc The calculated arc result
     * @param segLen1 Length of first segment (p0 to original junction)
     * @param segLen2 Length of second segment (original junction to p2)
     * @param minTangentLength Minimum required tangent length (default: 2*tube OD)
     * @return true if arc fits, false if segments are too short
     *
     * An arc "fits" if:
     * - segLen1 >= tangentDistance + minTangentLength
     * - segLen2 >= tangentDistance + minTangentLength
     */
    static bool validateArcFit(
        const ArcResult& arc,
        double segLen1,
        double segLen2,
        double minTangentLength = 0.0);

    // === Manufacturing Validation ===

    /**
     * @brief Check if bend radius is manufacturable
     * @param radius Bend radius (CLR)
     * @param tubeOD Tube outer diameter
     * @param minCLRMultiplier Minimum CLR as multiple of OD (default: 2.0)
     * @return true if radius >= tubeOD * minCLRMultiplier
     */
    static bool validateBendRadius(
        double radius,
        double tubeOD,
        double minCLRMultiplier = 2.0);

    /**
     * @brief Calculate minimum bend radius for a tube
     * @param tubeOD Tube outer diameter
     * @param minCLRMultiplier CLR multiplier (2.0 = tight, 3.0 = standard)
     * @return Minimum CLR in mm
     */
    static double minimumBendRadius(
        double tubeOD,
        double minCLRMultiplier = 2.0);

    // === Utility Functions ===

    /**
     * @brief Sample points along an arc
     * @param center Arc center
     * @param startPoint Arc start (T1)
     * @param endPoint Arc end (T2)
     * @param normal Arc plane normal
     * @param numSamples Number of samples (including start and end)
     * @return Vector of sampled points
     */
    static std::vector<gp_Pnt> sampleArcPoints(
        const gp_Pnt& center,
        const gp_Pnt& startPoint,
        const gp_Pnt& endPoint,
        const gp_Dir& normal,
        int numSamples);

    /**
     * @brief Calculate the bend angle (supplement of interior angle)
     * @param interiorAngleDegrees The interior angle at junction
     * @return Bend angle in degrees (how much the tube bends)
     *
     * For a 90° corner (interior angle = 90°), bend angle = 90°
     * For a 135° corner (interior angle = 135°), bend angle = 45°
     */
    static double calculateBendAngle(double interiorAngleDegrees);

private:
    // Prevent instantiation
    TubeArcInserter() = delete;

    // Internal helper: calculate bisector direction
    static gp_Dir calculateBisector(
        const gp_Vec& v1,
        const gp_Vec& v2);
};
