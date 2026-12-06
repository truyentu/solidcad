// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanPrimitiveFitter.h
// Layer 1 pure C++17 + Eigen3 robust primitive fitting for STL scans (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanRegionGrowing.h>

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::Scan {

struct PlaneFitOptions {
    int maxIterations = 5;
    double minSigmaMm = 0.02;
    double huberK = 1.5;
    double hardCutK = 3.5;
    Eigen::Vector3d preferredNormalHint = Eigen::Vector3d::Zero();
};

struct PlaneFitResult {
    bool valid = false;
    std::string errorCode;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d uAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d vAxis = Eigen::Vector3d::UnitY();
    double rmsErrorMm = 0.0;
    double maxErrorMm = 0.0;
    double inlierRatio = 0.0;
    size_t inlierCount = 0ULL;
};

struct SphereFitOptions {
    int maxIterations = 5;
    double minSigmaMm = 0.02;
    double huberK = 1.5;
    double hardCutK = 3.5;
    double minRadiusMm = 0.1;
    double maxRadiusMm = 10000.0;
};

struct SphereFitResult {
    bool valid = false;
    std::string errorCode;
    Eigen::Vector3d center = Eigen::Vector3d::Zero();
    double radiusMm = 0.0;
    double rmsErrorMm = 0.0;
    double maxErrorMm = 0.0;
    double inlierRatio = 0.0;
    size_t inlierCount = 0ULL;
};

struct LineFitResult {
    bool valid = false;
    std::string errorCode;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d direction = Eigen::Vector3d::UnitX();
    double rmsErrorMm = 0.0;
    double lengthMm = 0.0;
};

struct HoleFitResult {
    bool valid = false;
    std::string errorCode;
    Eigen::Vector3d center = Eigen::Vector3d::Zero();
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    double rmsErrorMm = 0.0;
    size_t boundaryVertexCount = 0ULL;
};

struct CylinderFitOptions {
    uint32_t seed = 42U;
    int maxRansacIterations = 250;
    double distanceThresholdMm = 1.5;
    double maxNormalAxisDot = 0.35;
    double lockedRadiusMm = 0.0;
    double minRadiusMm = 0.5;
    double maxRadiusMm = 5000.0;
    int maxLmIterations = 15;
};

struct CylinderFitResult {
    bool valid = false;
    std::string errorCode;
    std::string warningCode;
    Eigen::Vector3d axisOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDirection = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    double lengthMm = 0.0;
    double rmsErrorMm = 0.0;
    double arcCoverageDeg = 0.0;
    double inlierRatio = 0.0;
    size_t inlierCount = 0ULL;
};

struct StudBoltOptions {
    double searchRadiusMm = 25.0;
    double minShaftRadiusMm = 1.5;
    double maxShaftRadiusMm = 20.0;
    double shaftDistanceTolMm = 0.8;
    double fallbackShaftDistanceTolMm = 1.5;
    double shaftRefineMarginMm = 2.0;
    double baseRadialClearanceMm = 0.5;
    double baseMinSigmaMm = 0.02;
    const ScanBvh::QueryFilter* filter = nullptr;
};

struct StudBoltResult {
    bool valid = false;
    std::string errorCode;
    Eigen::Vector3d basePoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDirection = Eigen::Vector3d::UnitZ();
    double shaftRadiusMm = 0.0;
    std::string suggestedThread;
    double shaftRmsMm = 0.0;
    double baseRmsMm = 0.0;
    size_t shaftInliers = 0ULL;
    size_t baseInliers = 0ULL;
};

/**
 * @brief Best-fit plane using SVD initialization + 5-iteration Huber IRLS (Spec 10 §1.3).
 */
PlaneFitResult fitPlaneIrls(const std::vector<Eigen::Vector3d>& points,
                            const PlaneFitOptions& opts = {});

/**
 * @brief Calibration sphere fit via centered ColPivHouseholderQR init + Huber IRLS Gauss-Newton (Spec 10 §1.4).
 */
SphereFitResult fitSphereIrls(const std::vector<Eigen::Vector3d>& points,
                              const SphereFitOptions& opts = {});

/**
 * @brief 3D PCA line fit along the dominant principal axis.
 */
LineFitResult fitLine3D(const std::vector<Eigen::Vector3d>& points);

/**
 * @brief Extracts circular hole center, axis, and radius from welded boundary edge loops near clickPoint.
 */
HoleFitResult extractHoleCenter(const ImmutableRawMesh& mesh,
                                const ScanBvh& bvh,
                                const TriangleAdjacency& adj,
                                const Eigen::Vector3d& clickPoint,
                                double searchRadiusMm,
                                const ScanBvh::QueryFilter* filter = nullptr);

/**
 * @brief Fits a 3D cylinder using deterministic 2-point normal RANSAC + 5-DOF (or 4-DOF locked-radius) LM (Spec 10 §1.4).
 */
CylinderFitResult fitCylinderRansacLm(const std::vector<Eigen::Vector3d>& points,
                                      const std::vector<Eigen::Vector3d>& normals,
                                      const CylinderFitOptions& opts = {});

/**
 * @brief One-click stud/bolt extractor intersecting fitted shaft axis with local base flange plane (Spec 10 §1.4).
 */
StudBoltResult extractStudBolt(const ImmutableRawMesh& mesh,
                               const ScanBvh& bvh,
                               const Eigen::Vector3d& clickPoint,
                               const StudBoltOptions& opts = {});

} // namespace TubeCAD::Scan
