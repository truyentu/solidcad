// libs/TubeCAD.TubeCore/src/TubeNotchRadialMath.h
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <Eigen/Core>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <QString>
#include <vector>

namespace TubeCAD::TubeCore::detail {

struct CenterlinePrimitive {
    int index = 0;
    bool isArc = false;
    Eigen::Vector3d pStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d pEnd = Eigen::Vector3d::Zero();
    Eigen::Vector3d dir = Eigen::Vector3d::UnitX();
    double lengthMm = 0.0;

    // Arc fields (valid when isArc == true)
    Eigen::Vector3d arcCenter = Eigen::Vector3d::Zero();
    Eigen::Vector3d arcNormal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d startRadial = Eigen::Vector3d::UnitX();
    double radiusMm = 0.0;
    double sweepRad = 0.0;
};

struct BranchCopeFrame {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d endPt = Eigen::Vector3d::Zero();
    Eigen::Vector3d aHat = Eigen::Vector3d::UnitX();
    Eigen::Vector3d uHat = Eigen::Vector3d::UnitY();
    Eigen::Vector3d vHat = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
    double segLengthMm = 0.0;
    double sJunction = 0.0;
    double intersectionAngleRad = 1.5707963267948966;
    double rInner = 0.0;
    double rOuter = 0.0;
};

struct RadialCutterBuildResult {
    bool ok = false;
    QString error;
    TopoDS_Shape cutFace;
    std::vector<double> safeAxialSamples;
    double minSafeS = 0.0;
    double maxSafeS = 0.0;
    double maxSplineErrorMm = 0.0;
};

struct NotchVerificationMetrics {
    double maxInnerPenetrationMm = 0.0;
    double maxFitErrorMm = 0.0;
};

std::vector<CenterlinePrimitive> extractCenterlinePrimitives(const TubeFrameMember& member);

double distancePointToHeaderCenterline(
    const Eigen::Vector3d& pt,
    const TubeFrameMember& header,
    double headerExtensionMm) noexcept;

bool memberHasFreeEndNear(
    const TubeFrameMember& member,
    const Eigen::Vector3d& junctionPoint,
    double radiusMultiplier);

std::vector<CenterlineJunctionInfo> findAllCenterlineJunctions(
    const TubeFrameMember& memberA,
    const TubeFrameMember& memberB,
    double maxDistanceMm);

BranchCopeFrame buildBranchCopeFrame(
    const TubeFrameMember& branch,
    const CenterlineJunctionInfo& junction,
    const NotchRequest& request);

RadialCutterBuildResult buildRadialLaserCutFace(
    const BranchCopeFrame& frame,
    const TubeFrameMember& header,
    const TopoDS_Shape& extendedHeaderCutter,
    double cutterRadiusMm,
    double headerExtensionMm);

NotchVerificationMetrics measureNotchAccuracy(
    const TopoDS_Shape& notchedBranch,
    const BranchCopeFrame& frame,
    const TubeFrameMember& header,
    const TopoDS_Shape& extendedHeaderCutter,
    double cutterRadiusMm,
    double headerExtensionMm,
    LaserWallMode wallMode,
    const std::vector<double>& exactSafeS);

} // namespace TubeCAD::TubeCore::detail
