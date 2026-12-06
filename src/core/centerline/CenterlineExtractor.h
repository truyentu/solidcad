/**
 * @file CenterlineExtractor.h
 * @brief VTK-free data structures and pure-Eigen math for automatic centerline extraction
 */

#pragma once

#include <Eigen/Core>
#include <QString>

#include <vector>

/**
 * @struct CenterlinePoint
 * @brief Single point on the extracted centerline
 */
struct CenterlinePoint {
    Eigen::Vector3d position;     // Center position
    Eigen::Vector3d tangent;      // Tangent direction at this point
    double radius;                // Tube radius at this point
    double curvature;             // Local curvature (1/bend_radius)
    bool isBendPoint;             // True if this is a detected bend

    CenterlinePoint()
        : position(Eigen::Vector3d::Zero())
        , tangent(Eigen::Vector3d::UnitZ())
        , radius(0)
        , curvature(0)
        , isBendPoint(false) {}
};

/**
 * @struct ExtractorConfig
 * @brief Configuration for centerline extraction
 */
struct ExtractorConfig {
    // Slicing parameters
    int initialSlices = 100;          // Initial number of slices
    int maxSlices = 500;              // Maximum slices after refinement
    double minSliceSpacing = 1.0;     // Minimum spacing between slices (mm)

    // Circle fitting
    int minPointsPerSlice = 10;       // Minimum contour points for fitting
    double maxFitError = 2.0;         // Maximum circle fit error (mm)

    // Adaptive refinement
    double curvatureThreshold = 0.02; // Curvature threshold for refinement
    int refinementIterations = 2;     // Number of adaptive passes

    // Bend detection
    double bendCurvatureMin = 0.01;   // Min curvature to be considered a bend
    double bendMergeDistance = 10.0;  // Merge bends closer than this (mm)

    // Smoothing
    bool smoothCenterline = true;
    int smoothingWindow = 5;          // Moving average window size
};

/**
 * @struct ExtractionResult
 * @brief Result of centerline extraction
 */
struct ExtractionResult {
    bool success = false;
    std::vector<CenterlinePoint> centerline;
    std::vector<int> bendIndices;         // Indices of bend points
    double averageRadius = 0;
    double totalLength = 0;
    QString errorMessage;

    // Statistics
    int totalSlices = 0;
    int validSlices = 0;
    double fitQuality = 0;  // Average fit quality (0-1)
};

/**
 * @struct CircleFitResult
 * @brief Result of 2D algebraic circle fitting on a cross-section slice
 */
struct CircleFitResult {
    bool valid = false;
    Eigen::Vector2d center = Eigen::Vector2d::Zero();
    double radius = 0.0;
    double error = 0.0;  // RMS error
};

/**
 * @struct PcaAxisResult
 * @brief Principal axis frame and extent computed via pure-Eigen PCA
 */
struct PcaAxisResult {
    bool valid = false;
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d perpAxis1 = Eigen::Vector3d::UnitX();
    Eigen::Vector3d perpAxis2 = Eigen::Vector3d::UnitY();
    double axisMin = 0.0;
    double axisMax = 0.0;
};

namespace CenterlineMath {

PcaAxisResult computePCA(const std::vector<Eigen::Vector3d>& points);

CircleFitResult fitCircle2D(const std::vector<Eigen::Vector2d>& points);

Eigen::Vector2d projectToPlane(const Eigen::Vector3d& point,
                               const Eigen::Vector3d& planeOrigin,
                               const Eigen::Vector3d& perpAxis1,
                               const Eigen::Vector3d& perpAxis2);

Eigen::Vector3d unprojectFromPlane(const Eigen::Vector2d& point2D,
                                   const Eigen::Vector3d& planeOrigin,
                                   const Eigen::Vector3d& perpAxis1,
                                   const Eigen::Vector3d& perpAxis2);

void computeTangents(std::vector<CenterlinePoint>& points);

void computeCurvatures(std::vector<CenterlinePoint>& points);

void smoothCenterline(std::vector<CenterlinePoint>& points, int smoothingWindow);

void detectBends(std::vector<CenterlinePoint>& points,
                 std::vector<int>& bendIndices,
                 double bendCurvatureMin,
                 double bendMergeDistance);

} // namespace CenterlineMath
