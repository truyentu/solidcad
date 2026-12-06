// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanPrepOps.h
// Layer 1 pure C++17 + Eigen3 scan prep & 3D measurement algorithms (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/GridLodBuilder.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::Scan {

struct CaliperResult {
    bool ok = false;
    double rawDistanceMm = 0.0;
    double scaleFactor = 1.0;
    ScanTransform updatedTransform;
    std::string errorMessage;
};

struct CleanIslandsResult {
    bool ok = false;
    uint64_t componentCount = 0;
    uint64_t largestComponentTriangles = 0;
    uint64_t hiddenIslandCount = 0;
    uint64_t hiddenTriangleCount = 0;
    std::vector<uint8_t> hiddenTriangleFlags;
    double buildTimeMs = 0.0;
    std::string errorMessage;
};

struct MeasureDistanceResult {
    bool ok = false;
    double dx = 0.0;
    double dy = 0.0;
    double dz = 0.0;
    double distance = 0.0;
    std::string errorMessage;
};

struct MeasureAngleResult {
    bool ok = false;
    double angleRad = 0.0;
    double angleDeg = 0.0;
    std::string errorMessage;
};

struct MeasureArcResult {
    bool ok = false;
    Eigen::Vector3d center = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::Zero();
    double radius = 0.0;
    double diameter = 0.0;
    std::string errorMessage;
};

CaliperResult computeCaliperScale(const Eigen::Vector3d& pA,
                                  const Eigen::Vector3d& pB,
                                  double realDistanceMm,
                                  const ScanTransform& currentTransform);

DisplayLodMesh buildFilteredLod(const ImmutableRawMesh& raw,
                                const ScanBvh* bvh,
                                const BoundingBox3f* cropBox,
                                const std::vector<uint8_t>* hiddenFlags,
                                uint32_t targetMaxTriangles = 400000);

CleanIslandsResult detectIslands(const ImmutableRawMesh& raw,
                                 double minIslandRatio = 0.005,
                                 uint64_t minIslandTriangles = 500);

MeasureDistanceResult measureDistance(const Eigen::Vector3d& pA,
                                      const Eigen::Vector3d& pB);

MeasureAngleResult measureAngle(const Eigen::Vector3d& pA,
                                const Eigen::Vector3d& vertex,
                                const Eigen::Vector3d& pB);

MeasureArcResult measureThreePointCircle(const Eigen::Vector3d& pA,
                                         const Eigen::Vector3d& pB,
                                         const Eigen::Vector3d& pC);

} // namespace TubeCAD::Scan
