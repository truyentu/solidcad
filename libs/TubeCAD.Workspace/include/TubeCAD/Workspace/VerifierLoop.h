// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/VerifierLoop.h
// Layer 2 Deterministic Geometry/Topology & 5-Oracle Shop-Floor DFM Verifier Loop (R_total in [-10, +10], AD-03, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Workspace {

struct VerifyDiagnostic {
    QString severity;    // "ERROR" | "WARN" | "INFO"
    QString code;        // e.g. "ERR_BREP_INVALID", "DFM_WRENCH_COLLISION", "ERR_MIN_CLAMP_VIOLATION"
    QString sourceId;    // e.g. "Feature_12", "Tube_1", "Sketch_3"
    QString message;
    QJsonObject details;

    QJsonObject toJson() const;
};

struct VerifyOptions {
    bool checkStlClearance = true;
    double minRequiredStlClearanceMm = -0.05;
    double stlSampleStepMm = 6.0;
    double adaptiveStlThresholdMm = 12.0;
    double adaptiveStlFineStepMm = 2.0;
    bool checkAllCylindricalBoltHoles = true;
    bool expectFlatPlate = false;
    int maxAllowedTigBlockedPoints = 4;
    int maxAllowedClassATigBlockedPoints = 0;
    QStringList classATigRoleKeywords;
    double expectedTargetVolumeMm3 = 0.0;
    QJsonObject contractJson;
    QString visualOutputDir;
    bool includeOrthoPngBase64 = false;
    bool includeHlrSvg = false;
    int orthoImageSizePx = 1024;
    bool visualSensorsOnlyOnPha1Pass = true;
    bool hasRoiBox = false;
    Eigen::Vector3d roiMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d roiMaxMm = Eigen::Vector3d::Zero();
    QStringList focusHandles;
};

struct SandboxVerifyReport {
    bool pha1Passed = false;
    bool geometryValid = false;
    bool dfmAllClear = false;
    bool hasContractReport = false;
    bool contractPassed = true;
    QJsonObject contractReportJson;

    double rewardTotal = -10.0;      // Normalized reward R_total in [-10.0, +10.0] (-10.0 for invalid geometry)
    double sGeom = 0.0;              // [0, 1]
    double sDfm = 0.0;               // [0, 1]
    double sParametric = 0.0;        // [0, 1]

    // Topological & Parametric Health (CAD-MLLM + SolveSpace + TopoRef v2)
    double danglingEdgeLengthMm = 0.0;
    double selfIntersectionRatioPct = 0.0;
    int solveSpaceConflictCount = 0;
    std::vector<int> solveSpaceConflictIds;
    int danglingTopoRefCount = 0;

    // 5 Shop-Floor DFM Oracles
    int bentTubeViolationCount = 0;
    int unnotchedIntersectionCount = 0;
    double maxLaserInnerPenetrationMm = 0.0;
    double minStlClearanceMm = 1e9;
    int stlCollisionCount = 0;
    int wrenchCollisionCount = 0;
    int tigBlockedJunctionCount = 0;
    bool flatPlateValid = true;
    double flatPlateThicknessMm = 0.0;

    double totalVolumeMm3 = 0.0;
    bool hasCadBBox = false;
    Eigen::Vector3d cadBBoxMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d cadBBoxMaxMm = Eigen::Vector3d::Zero();
    QString orthoPngPath;
    QString hlrSvgPath;
    QString orthoPngBase64;
    int orthoWidthPx = 0;
    int orthoHeightPx = 0;
    QString hlrSvgContent;
    int hlrVisibleSegmentCount = 0;
    int hlrHiddenSegmentCount = 0;
    QStringList placedSomHandles;
    std::vector<VerifyDiagnostic> diagnostics;

    QJsonObject toJson() const;
};

class VerifierLoop {
public:
    static SandboxVerifyReport evaluateWorkspace(
        const CadWorkspaceDocument& ws,
        const VerifyOptions& opts = {});

    // Evaluates arbitrary standalone B-Rep shape health (e.g. open shell / self-intersecting test shape)
    static SandboxVerifyReport evaluateRawShape(
        const TopoDS_Shape& shape,
        const VerifyOptions& opts = {});

    // Non-mutating candidate verification on a forked workspace copy (resolves "B1.F*"/"B1.E*" handles automatically)
    static SandboxVerifyReport verifyCandidateTransaction(
        const CadWorkspaceDocument& baselineWs,
        const Model::CadTransaction& candidateTx,
        const VerifyOptions& opts = {});
};

} // namespace TubeCAD::Workspace
