// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/ContractComplianceVerifier.h
// Layer 2 Fail-Closed Vehicle Contract Compliance Verifier (Phase P0-2, ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <Eigen/Core>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <vector>

namespace TubeCAD::Workspace {

struct HardpointAttribution {
    QString name;
    bool required = true;
    bool found = false;
    QString matchedEntity;
    Eigen::Vector3d expectedOriginMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d actualOriginMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d expectedAxis = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d actualAxis = Eigen::Vector3d::UnitZ();
    double positionErrorMm = 0.0;
    double positionToleranceMm = 0.50;
    double marginMm = 0.0;
    double axisErrorDeg = 0.0;
    double axisToleranceDeg = 0.25;
    double marginDeg = 0.0;
    bool hasBoreCheck = false;
    double expectedBoreDiaMm = 0.0;
    double actualBoreDiaMm = 0.0;
    double coaxialErrorMm = 0.0;
    double coaxialToleranceMm = 0.0;
    double coaxialMarginMm = 0.0;
    bool passed = false;

    QJsonObject toJson() const;
};

struct ContractComplianceReport {
    bool evaluated = false;
    bool contractPassed = false; // Fail-Closed default: unmeasured = FAIL
    QString contractId;
    bool hardwareRelease = false;
    int distinctTubeCount = 0;
    int distinctSolidCount = 0;
    Eigen::Vector3d overallExtentMm = Eigen::Vector3d::Zero();
    double estimatedWheelbaseMm = 0.0;
    std::vector<HardpointAttribution> hardpoints;
    std::vector<VerifyDiagnostic> diagnostics;

    QJsonObject toJson() const;
};

class ContractComplianceVerifier {
public:
    static ContractComplianceReport evaluate(
        const CadWorkspaceDocument& ws,
        const QJsonObject& contractJson);

    static bool loadContractFile(
        const QString& filePath,
        QJsonObject& outContract,
        QString* errorOut = nullptr);

    static QStringList extractClassATigKeywords(const QJsonObject& contractJson);

    static VerifyOptions parseVerifyOptionsJson(const QJsonObject& vo);
};

} // namespace TubeCAD::Workspace
