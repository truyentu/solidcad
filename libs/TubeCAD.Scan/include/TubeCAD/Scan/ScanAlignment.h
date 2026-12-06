// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanAlignment.h
// Layer 1 pure C++17 + Eigen3 3-2-1 alignment & Symmetric ICP plane fitting (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Core>

#include <cstdint>
#include <string>

namespace TubeCAD::Scan {

struct Align321Result {
    bool ok = false;
    Eigen::Vector3d axisX = Eigen::Vector3d::UnitX();
    Eigen::Vector3d axisY = Eigen::Vector3d::UnitY();
    Eigen::Vector3d axisZ = Eigen::Vector3d::UnitZ();
    Eigen::Matrix4d alignmentMatrix = Eigen::Matrix4d::Identity();
    std::string errorCode;
    std::string errorMessage;
};

struct SymmetryPlaneResult {
    bool ok = false;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitY();
    double rmsSymmetryErrorMm = 0.0;
    uint32_t usedPairs = 0;
    int iterationsPerformed = 0;
    std::string errorMessage;
};

/**
 * @brief Computes a right-handed rigid 3-2-1 vehicle alignment transform.
 *
 * Maps originPoint -> (0,0,0), primaryPlaneNormal -> +Z (or -Z if flipPrimary),
 * and projects secondaryAxisDir (or negated if flipSecondary) onto +X.
 * Rejects nearly parallel primary/secondary axes (|dot| >= 0.985) with ERR_PARALLEL_AXES.
 */
Align321Result computeAlign321(const Eigen::Vector3d& primaryPlaneNormal,
                               const Eigen::Vector3d& secondaryAxisDir,
                               const Eigen::Vector3d& originPoint,
                               bool flipPrimary = false,
                               bool flipSecondary = false);

/**
 * @brief Computes a symmetry plane from left/right seed points with optional Symmetric ICP.
 *
 * When raw and bvh are provided and icpIterations > 0, iteratively reflects sampled
 * surface points across the candidate plane, matches closest surface points via BVH,
 * rejects outliers, and solves the closed-form reflection plane update.
 */
SymmetryPlaneResult computeSymmetryPlane(const Eigen::Vector3d& leftPoint,
                                         const Eigen::Vector3d& rightPoint,
                                         const ImmutableRawMesh* raw = nullptr,
                                         const ScanBvh* bvh = nullptr,
                                         const BoundingBox3f* cropBox = nullptr,
                                         int icpIterations = 5);

} // namespace TubeCAD::Scan
