// libs/TubeCAD.App/tools/solid/HoleWizardPositionOps.h
// Layer 3 helper for HoleWizardTool schema (2-Tab Type | Positions & Wrench), 2-Edge Offset,
// Face-Host binding & DIN 3124 virtual wrench clearance calculation.
#pragma once

#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <scan/ScanToolState.h>

#include <QString>

#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

struct WrenchPreviewState;

struct HoleWizardUiState {
    int boltSizeIdx = 3;
    Model::HoleType holeType = Model::HoleType::Counterbore;
    Model::HoleClearanceFit clearanceFit = Model::HoleClearanceFit::Normal;
    int uiPositionModeIdx = 0; // 0: Face Click (UV), 1: 2-Edge Offset, 2: 2D Position Sketch
    double depthMm = 25.0;
    bool throughAll = true;
    bool multiPointMode = true;
    double edgeDist1Mm = 15.0;
    double edgeDist2Mm = 15.0;
    bool flipEdge1 = false;
    bool flipEdge2 = false;
    double socketLengthMm = 60.0;
    bool hasHostFace = false;
    bool hasEdge1 = false;
    bool hasEdge2 = false;
    bool hasPositionSketch = false;
    DiagnosticSeverity liveSeverity = DiagnosticSeverity::Info;
    QString liveText;
};

PropertySchema buildHoleWizardTwoTabSchema(const HoleWizardUiState& state);

bool parseHoleNormalLabel(const QString& label, Eigen::Vector3d& outNormal);
Eigen::Vector3d holeCardinalAxisForIndex(int idx);
void seedDefaultHoleCenter(
    Model::PartDocument* document,
    const std::shared_ptr<ScanSessionState>& scanState,
    int selectedTargetFeatureId,
    Eigen::Vector3d& outCenter,
    Eigen::Vector3d& outNormal);

void computeHoleWizardWrenchPreview(
    Model::PartDocument* document,
    const std::shared_ptr<ScanSessionState>& scanState,
    int selectedTargetFeatureId,
    const QString& boltSize,
    Model::HoleType holeType,
    Model::HoleClearanceFit clearanceFit,
    const Eigen::Vector3d& center,
    const Eigen::Vector3d& outwardNormal,
    double socketLengthMm,
    bool inputsValid,
    WrenchPreviewState& outPreview);

void configureHoleWizardFeature(
    Model::HoleWizardFeature& hole,
    Model::IFeature* targetBody,
    Model::PartDocument* doc,
    const QString& boltSize,
    Model::HoleType holeType,
    Model::HoleClearanceFit clearanceFit,
    Model::HolePositionMode posMode,
    const Model::HoleHostSupport& hostSupport,
    const std::vector<Eigen::Vector2d>& localUVs,
    const std::optional<Model::HoleEdgeOffsetConstraint>& edgeOffset,
    int positionSketchId,
    const Eigen::Vector3d& centerWorld,
    const std::vector<Eigen::Vector3d>& extraCentersWorld,
    const Eigen::Vector3d& outwardNormal,
    double depthMm,
    bool throughAll,
    double socketLengthMm);

} // namespace TubeCAD::App
