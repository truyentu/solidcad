#pragma once

/**
 * @file SnapPicker.h
 * @brief Snap picker using local RANSAC cylinder fitting (Eigen-only)
 *
 * Refactored from PCL-based implementation to use Eigen-only RANSAC
 * to avoid boost dependency conflicts on Windows.
 */

// Eigen
#include <Eigen/Core>
#include <Eigen/Geometry>

// Qt
#include <QObject>

// STL
#include <optional>
#include <vector>
#include <random>

// Forward declarations
class IPointCloudRegionProvider;
struct PointWithNormal;

/**
 * @brief Result of a snap operation
 */
struct SnapResult {
    bool success = false;
    Eigen::Vector3d surfacePoint;    // Original click position on surface
    Eigen::Vector3d centerlinePoint; // Snapped position on centerline
    Eigen::Vector3d axisDirection;   // Local tube axis direction
    double radius = 0.0;             // Detected tube radius
    double confidence = 0.0;         // RANSAC confidence (0-1)
};

/**
 * @brief Configuration for RANSAC fitting
 */
struct RansacConfig {
    float searchRadius = 50.0f;        // mm - radius to extract local points
    float distanceThreshold = 2.0f;    // mm - RANSAC inlier threshold
    float normalDistanceWeight = 0.1f; // Weight for normal alignment
    int maxIterations = 500;           // RANSAC iterations
    float minRadius = 5.0f;            // mm - minimum tube radius
    float maxRadius = 100.0f;          // mm - maximum tube radius
    int minInliers = 50;               // Minimum inliers required
};

/**
 * @brief Snap picker using local RANSAC cylinder fitting
 *
 * When user clicks on tube surface:
 * 1. Extract local point cloud around click position
 * 2. Fit cylinder using RANSAC
 * 3. Project click point onto cylinder axis
 * 4. Return centerline point
 */
class SnapPicker : public QObject {
    Q_OBJECT

public:
    explicit SnapPicker(QObject* parent = nullptr);
    ~SnapPicker() override;

    /**
     * @brief Set the region provider (e.g. PclBridge) for data access
     */
    void setPclBridge(IPointCloudRegionProvider* bridge);

    /**
     * @brief Set RANSAC configuration
     */
    void setConfig(const RansacConfig& config);

    /**
     * @brief Get current configuration
     */
    RansacConfig config() const { return m_config; }

    /**
     * @brief Snap a surface point to centerline
     * @param surfacePoint Point on the tube surface (from VTK picking)
     * @return SnapResult with centerline point and axis info
     */
    SnapResult snapToCenterline(const Eigen::Vector3d& surfacePoint);

    /**
     * @brief Check if picker is ready
     */
    bool isReady() const;

signals:
    void snapStarted();
    void snapComplete(const SnapResult& result);
    void snapFailed(const QString& error);

private:
    /**
     * @brief Fit cylinder to local point cloud using RANSAC
     * @param points Local points with normals
     * @param pickPoint Original pick point
     * @return SnapResult if successful
     */
    std::optional<SnapResult> fitLocalCylinder(const std::vector<PointWithNormal>& points,
                                                const Eigen::Vector3d& pickPoint);

    /**
     * @brief Estimate cylinder from two points using their normals
     * @param p1 First point
     * @param n1 First normal
     * @param p2 Second point
     * @param n2 Second normal
     * @param outAxisPoint Point on cylinder axis
     * @param outAxisDir Axis direction
     * @param outRadius Cylinder radius
     * @return true if valid cylinder found
     */
    bool estimateCylinderFromTwoPoints(const Eigen::Vector3f& p1, const Eigen::Vector3f& n1,
                                        const Eigen::Vector3f& p2, const Eigen::Vector3f& n2,
                                        Eigen::Vector3d& outAxisPoint,
                                        Eigen::Vector3d& outAxisDir,
                                        double& outRadius);

    /**
     * @brief Count inliers for a cylinder model
     */
    int countInliers(const std::vector<PointWithNormal>& points,
                     const Eigen::Vector3d& axisPoint,
                     const Eigen::Vector3d& axisDir,
                     double radius,
                     double threshold);

    /**
     * @brief Project point onto cylinder axis
     */
    Eigen::Vector3d projectOntoAxis(const Eigen::Vector3d& point,
                                     const Eigen::Vector3d& axisPoint,
                                     const Eigen::Vector3d& axisDir);

    /**
     * @brief Calculate distance from point to cylinder axis
     */
    double distanceToAxis(const Eigen::Vector3d& point,
                          const Eigen::Vector3d& axisPoint,
                          const Eigen::Vector3d& axisDir);

    IPointCloudRegionProvider* m_bridge = nullptr;
    RansacConfig m_config;
    std::mt19937 m_rng;
};
