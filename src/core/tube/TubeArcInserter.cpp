/**
 * @file TubeArcInserter.cpp
 * @brief Implementation of auto-arc insertion algorithm
 *
 * Uses the Angle Bisector Method for fillet arc calculation.
 * Reference: SegmentManager::createTangentArcFromPoints() for algorithm inspiration
 */

#include "TubeArcInserter.h"
#include <cmath>
#include <algorithm>

// OpenCascade math
#include <gp_Vec.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

namespace {
    constexpr double PI = 3.14159265358979323846;
    constexpr double DEG_TO_RAD = PI / 180.0;
    constexpr double RAD_TO_DEG = 180.0 / PI;
    constexpr double EPSILON = 1e-9;
}

double TubeArcInserter::calculateAngleDegrees(
    const gp_Pnt& p0,
    const gp_Pnt& p1,
    const gp_Pnt& p2)
{
    // Vectors from junction point to adjacent points
    gp_Vec v1(p1, p0);  // From junction to first point
    gp_Vec v2(p1, p2);  // From junction to second point

    double mag1 = v1.Magnitude();
    double mag2 = v2.Magnitude();

    // Handle degenerate cases
    if (mag1 < EPSILON || mag2 < EPSILON) {
        return 180.0;  // Collinear/degenerate
    }

    // Calculate dot product and angle
    double dot = v1.Dot(v2);
    double cosAngle = dot / (mag1 * mag2);

    // Clamp to [-1, 1] to handle floating point errors
    cosAngle = std::clamp(cosAngle, -1.0, 1.0);

    // Return angle in degrees
    double angleRad = std::acos(cosAngle);
    return angleRad * RAD_TO_DEG;
}

double TubeArcInserter::calculateBendAngle(double interiorAngleDegrees)
{
    // Bend angle is the supplement of interior angle
    // For 90° corner: bend = 180 - 90 = 90°
    // For 135° corner: bend = 180 - 135 = 45°
    return 180.0 - interiorAngleDegrees;
}

gp_Dir TubeArcInserter::calculateBisector(
    const gp_Vec& v1,
    const gp_Vec& v2)
{
    // Normalize vectors
    gp_Vec n1 = v1.Normalized();
    gp_Vec n2 = v2.Normalized();

    // Bisector is the sum of normalized vectors
    gp_Vec bisector = n1 + n2;

    if (bisector.Magnitude() < EPSILON) {
        // Vectors are opposite - use perpendicular
        // This shouldn't happen for valid bend angles
        return gp_Dir(0, 0, 1);
    }

    return gp_Dir(bisector);
}

TubeArcInserter::ArcResult TubeArcInserter::calculateFilletArc(
    const gp_Pnt& p0,
    const gp_Pnt& p1,
    const gp_Pnt& p2,
    double radius,
    int numSamples)
{
    ArcResult result;
    result.radius = radius;
    result.valid = false;

    // Validate inputs
    if (radius <= 0) {
        result.errorMessage = "Invalid radius: must be positive";
        return result;
    }

    if (numSamples < 2) {
        numSamples = 2;
    }

    // Calculate vectors from junction
    gp_Vec v1(p1, p0);  // Direction towards p0
    gp_Vec v2(p1, p2);  // Direction towards p2

    double len1 = v1.Magnitude();
    double len2 = v2.Magnitude();

    if (len1 < EPSILON || len2 < EPSILON) {
        result.errorMessage = "Degenerate segments: points are too close";
        return result;
    }

    // Calculate interior angle
    double interiorAngle = calculateAngleDegrees(p0, p1, p2);
    result.bendAngle = calculateBendAngle(interiorAngle);

    // Check for near-straight lines (no bend needed)
    if (interiorAngle > 175.0) {
        result.errorMessage = "Angle too small: segments are nearly collinear";
        return result;
    }

    // Check for extreme bends
    if (interiorAngle < 10.0) {
        result.errorMessage = "Angle too large: bend exceeds 170 degrees";
        return result;
    }

    // === Angle Bisector Method ===
    // half-angle in radians
    double halfAngleRad = (interiorAngle / 2.0) * DEG_TO_RAD;

    // Tangent distance: d = R / tan(α/2)
    double tanHalf = std::tan(halfAngleRad);
    if (std::abs(tanHalf) < EPSILON) {
        result.errorMessage = "Invalid angle for arc calculation";
        return result;
    }
    double tangentDist = radius / tanHalf;
    result.tangentDistance = tangentDist;

    // Check if tangent distance exceeds segment lengths
    if (tangentDist > len1 * 0.95 || tangentDist > len2 * 0.95) {
        result.errorMessage = QString("Arc too large: tangent distance (%1mm) exceeds segment length")
            .arg(tangentDist, 0, 'f', 1);
        return result;
    }

    // Calculate tangent points
    gp_Vec dir1 = v1.Normalized();
    gp_Vec dir2 = v2.Normalized();

    // T1 = P1 + d * dir1 (point on line 1)
    result.tangent1 = gp_Pnt(
        p1.X() + tangentDist * dir1.X(),
        p1.Y() + tangentDist * dir1.Y(),
        p1.Z() + tangentDist * dir1.Z()
    );

    // T2 = P1 + d * dir2 (point on line 2)
    result.tangent2 = gp_Pnt(
        p1.X() + tangentDist * dir2.X(),
        p1.Y() + tangentDist * dir2.Y(),
        p1.Z() + tangentDist * dir2.Z()
    );

    // Calculate arc center
    // Center distance from junction: c = R / sin(α/2)
    double sinHalf = std::sin(halfAngleRad);
    if (std::abs(sinHalf) < EPSILON) {
        result.errorMessage = "Invalid angle for center calculation";
        return result;
    }
    double centerDist = radius / sinHalf;

    // Bisector direction (points inward towards arc center)
    gp_Dir bisector = calculateBisector(dir1, dir2);

    // Center = P1 + centerDist * bisector
    result.center = gp_Pnt(
        p1.X() + centerDist * bisector.X(),
        p1.Y() + centerDist * bisector.Y(),
        p1.Z() + centerDist * bisector.Z()
    );

    // Calculate arc plane normal (cross product of the two directions)
    gp_Vec cross = v1.Crossed(v2);
    if (cross.Magnitude() < EPSILON) {
        // Segments are collinear - shouldn't happen if angle check passed
        result.normal = gp_Dir(0, 0, 1);
    } else {
        result.normal = gp_Dir(cross);
    }

    // Calculate arc midpoint
    gp_Vec midVec(result.center, p1);
    midVec.Normalize();
    result.midpoint = gp_Pnt(
        result.center.X() + radius * midVec.X(),
        result.center.Y() + radius * midVec.Y(),
        result.center.Z() + radius * midVec.Z()
    );

    // Calculate arc length
    double arcAngleRad = PI - 2.0 * halfAngleRad;  // Arc spans (180 - angle) degrees
    result.arcLength = radius * arcAngleRad;

    // Sample arc points for visualization
    result.samplePoints = sampleArcPoints(
        result.center,
        result.tangent1,
        result.tangent2,
        result.normal,
        numSamples
    );

    result.valid = true;
    return result;
}

std::vector<gp_Pnt> TubeArcInserter::sampleArcPoints(
    const gp_Pnt& center,
    const gp_Pnt& startPoint,
    const gp_Pnt& endPoint,
    const gp_Dir& normal,
    int numSamples)
{
    std::vector<gp_Pnt> samples;
    samples.reserve(numSamples);

    if (numSamples < 2) {
        samples.push_back(startPoint);
        samples.push_back(endPoint);
        return samples;
    }

    // Vector from center to start
    gp_Vec startVec(center, startPoint);
    gp_Vec endVec(center, endPoint);
    double radius = startVec.Magnitude();

    if (radius < EPSILON) {
        samples.push_back(startPoint);
        samples.push_back(endPoint);
        return samples;
    }

    // Calculate total angle to sweep
    startVec.Normalize();
    endVec.Normalize();

    double cosAngle = startVec.Dot(endVec);
    cosAngle = std::clamp(cosAngle, -1.0, 1.0);
    double totalAngle = std::acos(cosAngle);

    // Determine sweep direction using cross product
    // For a fillet arc, we always want the SHORT arc (< PI)
    // The cross product tells us which direction to rotate
    gp_Vec crossCheck = startVec.Crossed(endVec);
    bool clockwise = crossCheck.Dot(gp_Vec(normal)) < 0;

    // If clockwise, we need to rotate in negative direction
    // This is achieved by negating the angle
    if (clockwise) {
        totalAngle = -totalAngle;
    }

    // Create rotation axis at center
    gp_Ax1 rotAxis(center, normal);

    // Sample points by rotating start vector
    for (int i = 0; i < numSamples; ++i) {
        double t = static_cast<double>(i) / (numSamples - 1);
        double angle = t * totalAngle;

        // Rotate start point around axis
        gp_Trsf rotation;
        rotation.SetRotation(rotAxis, angle);

        gp_Pnt rotatedPoint = startPoint.Transformed(rotation);
        samples.push_back(rotatedPoint);
    }

    return samples;
}

bool TubeArcInserter::validateArcFit(
    const ArcResult& arc,
    double segLen1,
    double segLen2,
    double minTangentLength)
{
    if (!arc.valid) {
        return false;
    }

    // Check if there's enough remaining segment after tangent point
    double remaining1 = segLen1 - arc.tangentDistance;
    double remaining2 = segLen2 - arc.tangentDistance;

    return (remaining1 >= minTangentLength) && (remaining2 >= minTangentLength);
}

bool TubeArcInserter::validateBendRadius(
    double radius,
    double tubeOD,
    double minCLRMultiplier)
{
    if (radius <= 0 || tubeOD <= 0) {
        return false;
    }

    double minRadius = tubeOD * minCLRMultiplier;
    return radius >= minRadius;
}

double TubeArcInserter::minimumBendRadius(
    double tubeOD,
    double minCLRMultiplier)
{
    return tubeOD * minCLRMultiplier;
}
