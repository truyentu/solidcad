// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDWave2Primitives.h
// Layer 1 pure C++17 + Eigen3 Wave 2 extended Sub-D primitives (SF-02):
// Torus, Cone/Frustum (100% quad pureQuadCap) & Draw on arbitrary 3D Plane.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct TorusPrimitiveOptions {
    double majorRadiusMm = 40.0;
    double minorRadiusMm = 12.0;
    int majorSegs = 16;
    int minorSegs = 10;
    Eigen::Vector3d center = Eigen::Vector3d::Zero();
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ();
    bool compensateLimitRadius = true;
    int boundaryGroupTag = 0;
};

struct ConePrimitiveOptions {
    double bottomRadiusMm = 25.0;
    double topRadiusMm = 0.0;
    double heightMm = 50.0;
    int radialSegs = 12; // Must be >= 6 and even when pureQuadCap == true
    int heightSegs = 4;  // Must be >= 2
    bool capped = true;
    bool pureQuadCap = true;
    bool creaseCapRims = true;
    bool compensateLimitRadius = true;
    Eigen::Vector3d baseCenter = Eigen::Vector3d::Zero();
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ();
};

enum class DrawOnPlaneMode : uint8_t {
    QuadPatch4Corner = 0,
    PolygonGridFill = 1
};

struct DrawOnPlaneOptions {
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeU = Eigen::Vector3d::UnitX();
    Eigen::Vector3d planeV = Eigen::Vector3d::UnitY();
    std::vector<Eigen::Vector2d> polygon2D;
    int nx = 4;
    int ny = 4;
    DrawOnPlaneMode mode = DrawOnPlaneMode::PolygonGridFill;
    int boundaryGroupTag = 0;
};

struct Wave2PrimitiveResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    std::string diagnosticCode; // ERR_INVALID_TORUS_PARAMS / ERR_INVALID_CONE_PARAMS / ERR_INVALID_DRAW_ON_PLANE
    std::string errorMessage;
};

class SubDWave2Primitives {
public:
    static Wave2PrimitiveResult makeTorus(const TorusPrimitiveOptions& opts = {});
    static Wave2PrimitiveResult makeCone(const ConePrimitiveOptions& opts = {});
    static Wave2PrimitiveResult makeDrawOnPlane(const DrawOnPlaneOptions& opts);
};

} // namespace TubeCAD::SubDCore
