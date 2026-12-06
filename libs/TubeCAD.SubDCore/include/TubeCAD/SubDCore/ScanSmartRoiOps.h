// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ScanSmartRoiOps.h
// Layer 1 zero-copy Smart Scan ROI (Box, Lasso frustum, Plane Cut, CurvedSurfaceFlood planarityTol=inf)
// with explicit pinhole fill vs Keep Selected Holes (INFO_HOLES_PRESERVED / ERR_ROI_EMPTY_OR_DEGENERATE).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>

#include <Eigen/Core>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class SmartRoiMode : uint8_t {
    Box = 0,
    Lasso = 1,
    PlaneCut = 2,
    CurvedSurfaceFlood = 3
};

struct LassoFrustum {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d right = Eigen::Vector3d::UnitX();
    Eigen::Vector3d up = Eigen::Vector3d::UnitY();
    Eigen::Vector3d forward = -Eigen::Vector3d::UnitZ(); // points from camera toward scene
    bool orthographic = true;
    std::vector<Eigen::Vector2d> polygon2D;              // 2D closed polygon in (right, up) plane
    Scan::BoundingBox3f broadphaseBox;                   // optional broadphase filter for 7M+ scans
    bool antiBleedFrontOnly = true;
    double maxFacingAngleDeg = 85.0;
};

struct PlaneCutSpec {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();   // keeps (centroid - origin).dot(normal) >= 0
    Scan::BoundingBox3f broadphaseBox;
};

struct CurvedFloodOptions {
    Eigen::Vector3d seedPoint = Eigen::Vector3d::Zero();
    uint32_t seedTriangleIndex = std::numeric_limits<uint32_t>::max(); // UINT32_MAX = find via BVH closestPoint
    double maxDihedralDeg = 18.0;                        // adjacent triangle step angle (planarityTol = +inf!)
    double maxRadiusMm = std::numeric_limits<double>::infinity();
    Scan::BoundingBox3f searchBox;                       // optional broadphase box for multi-million-tri scans
    size_t maxTriangles = 300000ULL;
};

struct DetectedHoleLoop {
    int loopId = 0;
    std::vector<int> orderedVerts;
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    double perimeterMm = 0.0;
    double equivDiameterMm = 0.0;
    bool isPinhole = false;
    bool preserved = false;
};

struct SmartRoiOptions {
    SmartRoiMode mode = SmartRoiMode::Box;
    Scan::BoundingBox3f box;
    LassoFrustum lasso;
    PlaneCutSpec planeCut;
    CurvedFloodOptions curvedFlood;
    RoiCleanOptions cleanOpts;
    std::vector<int> keepHoleLoopIds;                    // explicit loop IDs to keep open (never filled)
    std::vector<Eigen::Vector3d> keepHoleNearPoints;     // optional 3D seed points selecting holes to keep
    double keepHoleMatchRadiusMm = 8.0;
    bool preserveNonPinholeHoles = true;
};

struct SmartRoiResult {
    bool ok = false;
    CleanTriMesh mesh;
    RoiCleanResult cleanStats;
    std::vector<DetectedHoleLoop> detectedHoles;
    size_t selectedRawTriangleCount = 0;
    size_t pinholesFilledCount = 0;
    size_t preservedHoleLoopCount = 0;
    bool infoHolesPreserved = false;
    bool infoScanLodActive = false;
    std::string diagnosticCode; // "ERR_ROI_EMPTY_OR_DEGENERATE", "INFO_HOLES_PRESERVED", or ""
    std::string errorMessage;
    double totalTimeMs = 0.0;
};

class ScanSmartRoiOps {
public:
    // Zero-copy raw triangle selection on ImmutableRawMesh + ScanBvh (0 mutation of raw checksum).
    static std::vector<uint32_t> selectRawTriangles(const Scan::ImmutableRawMesh& raw,
                                                    const Scan::ScanBvh& bvh,
                                                    const SmartRoiOptions& opts);

    // Inspects interior holes in the selected ROI without filling them, assigning stable loopIds.
    static SmartRoiResult analyzeHoles(const Scan::ImmutableRawMesh& raw,
                                       const Scan::ScanBvh& bvh,
                                       const SmartRoiOptions& opts);

    // Full Smart Scan ROI extract + clean + selective pinhole fill vs Keep Selected Holes.
    static SmartRoiResult extractAndClean(const Scan::ImmutableRawMesh& raw,
                                          const Scan::ScanBvh& bvh,
                                          const SmartRoiOptions& opts);
};

} // namespace TubeCAD::SubDCore
