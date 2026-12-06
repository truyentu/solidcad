// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeNotchEngine.h
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::TubeCore {

enum class NotchType {
    Cope,
    Miter
};

enum class LaserWallMode {
    InnerDiameter,
    OuterDiameter
};

struct NotchRequest {
    int branchId = 0;
    int headerId = 0;
    NotchType type = NotchType::Cope;
    LaserWallMode wallMode = LaserWallMode::InnerDiameter;
    double weldGapMm = 0.0;
    bool flipKeepSide = false;
    bool hasPickPoint = false;
    Eigen::Vector3d pickPoint = Eigen::Vector3d::Zero();
    bool hasJunctionHint = false;
    Eigen::Vector3d junctionHint = Eigen::Vector3d::Zero();
};

struct NotchResult {
    bool success = false;
    QString errorCode;
    QString diagnosticMessage;
    TopoDS_Shape notchedShape;
    Model::FeatureShapeHistory shapeHistory;
    double minInnerWallPenetrationMm = 0.0;
    double maxFitErrorMm = 0.0;
    double intersectionAngleDeg = 0.0;
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
};

struct CenterlineJunctionInfo {
    double distanceMm = 0.0;
    double intersectionAngleDeg = 0.0;
    Eigen::Vector3d pointOnA = Eigen::Vector3d::Zero();
    Eigen::Vector3d pointOnB = Eigen::Vector3d::Zero();
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
    int segIndexA = -1;
    bool segAIsArc = false;
    int segIndexB = -1;
    bool segBIsArc = false;
    Eigen::Vector3d tangentA = Eigen::Vector3d::UnitX();
    Eigen::Vector3d tangentB = Eigen::Vector3d::UnitY();
};

class TubeNotchEngine {
public:
    static std::vector<CenterlineJunctionInfo> findJunctions(
        const TubeFrameMember& memberA,
        const TubeFrameMember& memberB,
        double maxDistanceMm);

    static NotchResult applyNotch(
        const TubeFrameAssembly& assembly,
        const NotchRequest& request);

    static NotchResult applyNotchToShape(
        const TubeFrameMember& branch,
        const TopoDS_Shape& branchCurrentShape,
        const TubeFrameMember& header,
        const NotchRequest& request,
        const Model::FeatureShapeHistory* branchHistory = nullptr);
};

} // namespace TubeCAD::TubeCore
