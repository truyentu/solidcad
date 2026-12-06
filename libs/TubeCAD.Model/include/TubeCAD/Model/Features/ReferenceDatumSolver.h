// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ReferenceDatumSolver.h
// Layer 2 pure CAD geometry solver for Reference Plane (3-Ref + Tangent Cylinder),
// Reference Axis (5 modes), and Reference Point (6 modes). ZERO VTK / QtWidgets / QtGui.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QString>

#include <vector>

namespace TubeCAD::Model {

class PartDocument;

enum class DatumRefKind {
    None = 0,
    PlanarFace = 1,
    CylindricalFace = 2,
    ConicalFace = 3,
    LinearEdge = 4,
    CurveEdge = 5,
    Point = 6,
    ReferencePlane = 7,
    DatumAxis = 8
};

struct DatumRefInput {
    DatumRefKind kind = DatumRefKind::None;
    int sourceFeatureId = -1;
    int referencePlaneId = 0;
    TopoRef topoRef{};
    Geometry::Plane plane = Geometry::Plane::XY();
    Eigen::Vector3d point1 = Eigen::Vector3d::Zero();
    Eigen::Vector3d point2 = Eigen::Vector3d::UnitX();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    QString label;

    bool isValid() const noexcept { return kind != DatumRefKind::None; }
};

enum class RefPlaneMode {
    Auto = 0,
    Offset = 1,
    AtAngle = 2,
    Midplane = 3,
    Through3Points = 4,
    NormalToCurveAtPoint = 5,
    ThroughLineAndPoint = 6,
    ParallelAtPoint = 7,
    TangentToCylinder = 8
};

enum class RefAxisMode {
    TwoPoints = 0,
    CylindricalOrConicalFace = 1,
    TwoPlanes = 2,
    LinearEdge = 3,
    PointAndFace = 4
};

enum class RefPointMode {
    CoordinatesXYZ = 0,
    Midpoint = 1,
    ArcOrCircleCenter = 2,
    CenterOfFace = 3,
    Intersection = 4,
    AlongCurvePercent = 5
};

struct DatumPlaneSolveResult {
    bool ok = false;
    bool danglingTopoRef = false;
    Geometry::Plane plane = Geometry::Plane::XY();
    QString ruleSummary;
    QString errorMessage;
};

struct DatumAxisSolveResult {
    bool ok = false;
    bool danglingTopoRef = false;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d unitDir = Eigen::Vector3d::UnitZ();
    double spanLengthMm = 100.0;
    QString errorMessage;
};

struct DatumPointSolveResult {
    bool ok = false;
    bool danglingTopoRef = false;
    Eigen::Vector3d pointWorld = Eigen::Vector3d::Zero();
    QString errorMessage;
};

class ReferenceDatumSolver {
public:
    static bool resolveRefLive(
        const DatumRefInput& input,
        const PartDocument* doc,
        DatumRefInput& outLive,
        bool& outDangling,
        QString& outError);

    static DatumPlaneSolveResult solvePlane(
        RefPlaneMode mode,
        const std::vector<DatumRefInput>& refs,
        double offsetMm,
        double angleDeg,
        bool flipNormal,
        bool tangentPerpendicular,
        const PartDocument* doc = nullptr);

    static DatumAxisSolveResult solveAxis(
        RefAxisMode mode,
        const std::vector<DatumRefInput>& refs,
        const PartDocument* doc = nullptr);

    static DatumPointSolveResult solvePoint(
        RefPointMode mode,
        const std::vector<DatumRefInput>& refs,
        const Eigen::Vector3d& manualXYZ,
        double alongPercent01,
        const PartDocument* doc = nullptr);
};

} // namespace TubeCAD::Model
