// src/app/StageB4ScanBridgeController.cpp
// Stage B-4 (B4-04): Scan 1-Click Bridges + Cyan Inlier Highlight + 3-2-1 Step Chips.
#include "StageB4ScanBridgeController.h"

#include "FusionShellController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SketchSessionController.h"
#include "TubeFrameController.h"
#include "viewer/ScanInlierHighlightOverlay.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanDatumTools.h>
#include <scan/ScanPrepTools.h>
#include <tube/CutWeldTubeTool.h>

#include <unordered_set>
#endif

namespace TubeCAD::AppShell {

StageB4ScanBridgeController::StageB4ScanBridgeController(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.vtkWidget) {
        m_inlierOverlay = std::make_unique<ScanInlierHighlightOverlay>(m_deps.vtkWidget, this);
    }

    std::shared_ptr<TubeCAD::App::ScanSessionState> state;
    if (m_deps.scanDatumController) state = m_deps.scanDatumController->scanSessionState();
    else if (m_deps.scanPrepController) state = m_deps.scanPrepController->sessionState();

    QPointer<StageB4ScanBridgeController> self(this);
    if (state) {
        state->onInlierHighlightChanged = [self]() { if (self) self->syncInlierOverlay(); };
        auto prevDisplay = state->onDisplayChanged;
        state->onDisplayChanged = [self, prevDisplay]() {
            if (prevDisplay) prevDisplay();
            if (self) self->syncInlierOverlay();
        };
    }

    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;

    if (m_deps.scanDatumController && m_deps.scanDatumController->coordinator() && card) {
        auto* dCoord = m_deps.scanDatumController->coordinator();
        connect(dCoord, &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [card](const QString& cmdId) {
            if (cmdId == QLatin1String("datum.fit_plane")) {
                card->setSecondaryAction(
                    QStringLiteral("\u2713 & Sketch Slice"),
                    QStringLiteral("Commit Fitted Plane, enable Live Slice + Auto-Clip, and enter 2D Sketch"),
                    true);
            } else if (cmdId == QLatin1String("datum.fit_cylinder")) {
                card->setSecondaryAction(
                    QStringLiteral("\u2713 & Build Tube"),
                    QStringLiteral("Commit Cylinder Axis and open Cut-Weld Tube prefilled with OD and Axis"),
                    true);
            }
        });
    }

    if (m_deps.scanPrepController && m_deps.scanPrepController->coordinator()) {
        auto* pCoord = m_deps.scanPrepController->coordinator();
        connect(pCoord, &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [this](const QString& cmdId) {
            if (cmdId == QLatin1String("scan.align_321")) syncAlignStepChips();
        });
        connect(pCoord, &TubeCAD::App::InteractionCoordinator::validationChanged,
                this, [this](const TubeCAD::App::ValidationSummary&) {
            if (m_deps.scanPrepController &&
                m_deps.scanPrepController->activeCommandId() == QLatin1String("scan.align_321")) {
                syncAlignStepChips();
            }
        });
    }

    if (card) {
        connect(card, &TubeCAD::UI::FloatingCommandCard::secondaryActionClicked,
                this, [this](const QString& cmdId) {
            if (cmdId == QLatin1String("datum.fit_plane")) {
                handleFitPlaneSketchSlice();
            } else if (cmdId == QLatin1String("datum.fit_cylinder")) {
                handleFitCylinderBuildTube();
            }
        });
    }
#endif
}

StageB4ScanBridgeController::~StageB4ScanBridgeController()
{
    m_inlierOverlay.reset();
}

void StageB4ScanBridgeController::syncInlierOverlay()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_inlierOverlay) return;
    std::shared_ptr<TubeCAD::App::ScanSessionState> state;
    if (m_deps.scanDatumController) state = m_deps.scanDatumController->scanSessionState();
    else if (m_deps.scanPrepController) state = m_deps.scanPrepController->sessionState();
    if (!state || !state->hasRawMesh() || state->inlierTriangleIndices.empty()) {
        m_inlierOverlay->clear();
        return;
    }
    m_inlierOverlay->setInlierTriangles(
        state->rawMesh.get(), state->transform, state->inlierTriangleIndices);
#endif
}

void StageB4ScanBridgeController::syncAlignStepChips()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;
    auto* pCoord = m_deps.scanPrepController ? m_deps.scanPrepController->coordinator() : nullptr;
    if (!card || !pCoord) return;
    if (const auto* align = dynamic_cast<const TubeCAD::App::Align321Tool*>(pCoord->activeTool())) {
        card->setSelectionChips(0, align->stepChipLabels());
    }
#endif
}

void StageB4ScanBridgeController::handleFitPlaneSketchSlice()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.scanDatumController || !m_deps.scanDatumController->coordinator()) return;
    auto* fp = dynamic_cast<TubeCAD::App::FitPlaneTool*>(m_deps.scanDatumController->coordinator()->activeTool());
    auto state = m_deps.scanDatumController->scanSessionState();
    if (!fp || !fp->hasFit() || !state || !m_deps.partDocument) return;

    const Eigen::Vector3d originWorld = fp->fittedOriginWorld();
    const Eigen::Vector3d normalWorld = fp->fittedNormalWorld();

    std::unordered_set<int> existingPlaneIds;
    for (const auto& rp : m_deps.partDocument->referencePlanes()) {
        existingPlaneIds.insert(rp.id);
    }

    if (!m_deps.scanDatumController->commitActiveTool()) return;

    // Auto-enable Live Slice + Auto-Clip aligned to the newly fitted plane!
    if (state->hasRawMesh() && state->bvh && !state->bvh->empty()) {
        TubeCAD::App::sliceScanSessionWithPlane(*state, originWorld, normalWorld, true);
    }

    int newPlaneId = -1;
    for (const auto& rp : m_deps.partDocument->referencePlanes()) {
        if (existingPlaneIds.find(rp.id) == existingPlaneIds.end() && rp.id > newPlaneId) {
            newPlaneId = rp.id;
        }
    }

    if (newPlaneId > 0 && m_deps.sketchSessionController) {
        m_deps.sketchSessionController->onPlaneDoubleClicked(newPlaneId);
        emitStatus(QStringLiteral("Fitted Plane committed \u2014 Live Slice + Auto-Clip active & Sketch opened"));
    } else {
        emitStatus(QStringLiteral("Fitted Plane committed with Live Slice + Auto-Clip"));
    }
#endif
}

void StageB4ScanBridgeController::handleFitCylinderBuildTube()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.scanDatumController || !m_deps.scanDatumController->coordinator() || !m_deps.tubeFrameController) return;
    auto* fc = dynamic_cast<TubeCAD::App::FitCylinderTool*>(m_deps.scanDatumController->coordinator()->activeTool());
    if (!fc || !fc->hasFit()) return;

    // Capture fitted axis span & diameter BEFORE commit clears active tool!
    const Eigen::Vector3d startWorld = fc->fittedAxisStartWorld();
    const Eigen::Vector3d endWorld = fc->fittedAxisEndWorld();
    const double diaMm = fc->fittedDiameterMm();

    if (!m_deps.scanDatumController->commitActiveTool()) return;

    if (m_deps.tubeFrameController->activateTool(QStringLiteral("tube.cut_weld"))) {
        if (auto* tCoord = m_deps.tubeFrameController->coordinator()) {
            if (auto* cw = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(tCoord->activeTool())) {
                cw->prefillFromCylinder(startWorld, endWorld, diaMm, 2.5);
                m_deps.tubeFrameController->rebindActiveToolCard();
                m_deps.tubeFrameController->syncGhostPreview();
                emitStatus(QStringLiteral("Prefilled Cut-Weld Tube from fitted cylinder (\u00D8%1 mm, L=%2 mm)")
                    .arg(diaMm, 0, 'f', 1).arg((endWorld - startWorld).norm(), 0, 'f', 0));
            }
        }
    }
#endif
}

void StageB4ScanBridgeController::emitStatus(const QString& msg) const
{
    if (m_deps.statusCallback && !msg.isEmpty()) m_deps.statusCallback(msg);
}

} // namespace TubeCAD::AppShell
