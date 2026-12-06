// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/AutoNotchSolver.h
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <QString>
#include <Eigen/Core>

#include <map>
#include <utility>
#include <vector>

namespace TubeCAD::TubeCore {

struct AutoNotchOptions {
    LaserWallMode wallMode = LaserWallMode::InnerDiameter;
    double weldGapMm = 0.0;
    double proximityToleranceMm = 2.0;
    std::map<std::pair<int, int>, bool> flipOverrides;
};

struct AutoNotchJunctionRecord {
    int branchId = 0;
    int headerId = 0;
    NotchType resolvedType = NotchType::Cope;
    QString priorityReason;
    bool success = false;
    bool warning = false;
    QString errorCode;
    QString message;
    double angleDeg = 0.0;
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
};

struct AutoNotchReport {
    int totalJunctions = 0;
    int succeeded = 0;
    int warnings = 0;
    int failed = 0;
    std::vector<AutoNotchJunctionRecord> junctions;
};

class AutoNotchSolver {
public:
    static AutoNotchReport solve(
        TubeFrameAssembly& assembly,
        const AutoNotchOptions& options = AutoNotchOptions{});
};

} // namespace TubeCAD::TubeCore
