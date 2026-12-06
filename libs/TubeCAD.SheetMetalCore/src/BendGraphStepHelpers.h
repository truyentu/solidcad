// libs/TubeCAD.SheetMetalCore/src/BendGraphStepHelpers.h
// Internal STEP I/O and planar/cylindrical face extraction helpers for BendGraphUnfolder.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>

#include <Bnd_Box.hxx>
#include <Eigen/Core>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <map>
#include <set>
#include <vector>

namespace TubeCAD::SheetMetalCore::detail {

struct StepPlanarFace {
    int faceIndex = 0; // 1-based TopTools_IndexedMapOfShape
    TopoDS_Face face;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d outwardNormal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    double areaMm2 = 0.0;
    double minDimMm = 0.0;
    double maxDimMm = 0.0;
    double effWidthMm = 0.0;
    double uSpanMm = 0.0;
    double vSpanMm = 0.0;
    Eigen::Vector3d uAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d vAxis = Eigen::Vector3d::UnitY();
};

struct StepWallPair {
    int wallId = 0;
    int faceAIdx = 0;
    int faceBIdx = 0;
    int outerFaceIdx = 0;
    double thicknessMm = 0.0;
    double areaMm2 = 0.0;
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d uAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d vAxis = Eigen::Vector3d::UnitY();
    double uMin = 0.0, uMax = 0.0, vMin = 0.0, vMax = 0.0;
    Bnd_Box box3D;
    Poly2D outerPoly2D;
};

struct StepCylFace {
    int faceIndex = 0;
    Eigen::Vector3d axisOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d axisStart3D = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisEnd3D = Eigen::Vector3d::Zero();
    Eigen::Vector3d centroid3D = Eigen::Vector3d::Zero();
    double radiusMm = 0.0;
    double axialLengthMm = 0.0;
    double angleDeg = 0.0;
    Bnd_Box box3D;
};

struct StepBendBridge {
    int wallA = -1;
    int wallB = -1;
    double insideRadiusMm = 0.0;
    double bendAngleDeg = 90.0;
    double bendLineLengthMm = 0.0;
    Eigen::Vector3d axisOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d axisStart3D = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisEnd3D = Eigen::Vector3d::Zero();
    Eigen::Vector3d cylMidPt3D = Eigen::Vector3d::Zero();
    bool isBendUp = true;
};

void extractFacePolys2D(const TopoDS_Face& face,
                        const Geometry::Plane& plane,
                        int hostFlangeId,
                        Poly2D& outOuterCCW,
                        std::vector<CutOpening2D>& outInnerCuts);

TopoDS_Shape readStepFileMm(const QString& path, QString* errorOut);
bool writeStepFileMm(const TopoDS_Shape& shape, const QString& path, QString* errorOut);

void extractStepPlanarAndCylFaces(const TopoDS_Shape& shape,
                                  const std::set<int>& excludedFaces,
                                  std::vector<StepPlanarFace>& outPlanar,
                                  std::vector<StepCylFace>& outCyls);

void buildFaceAdjacencyMap(const TopoDS_Shape& shape,
                           std::vector<std::set<int>>& outAdjByFace1Based);

std::vector<StepBendBridge> detectCoaxialBendBridges(
    const std::vector<StepCylFace>& cyls,
    const std::vector<StepWallPair>& walls,
    const std::vector<std::set<int>>& faceAdj,
    const std::map<int, int>& faceToWall,
    double detectedT);

} // namespace TubeCAD::SheetMetalCore::detail
