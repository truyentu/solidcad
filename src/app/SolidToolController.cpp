/**
 * @file SolidToolController.cpp
 * @brief Wires CommandRegistry + InteractionCoordinator + FloatingCommandCard + WrenchClearanceOverlay to PartDocument
 */

#include "SolidToolController.h"

#include "FusionShellController.h"
#include "SolidRaycastHelper.h"
#include "StageB3SolidToolsRegistration.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/WrenchClearanceOverlay.h"

#include <QMetaType>
#include <QTreeWidgetItem>
#include <QUndoStack>

#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/HoleWizardTool.h>
#include <solid/RevolveTool.h>
#include <solid/RibTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>
#include <solid/SolidToolHelpers.h>
#include <solid/SweepLoftTools.h>
#endif

SolidToolController::SolidToolController(
    TubeCAD::Model::PartDocument* partDocument, FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget, FeatureTreeWidget* featureTreeWidget,
    QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_partDocument(partDocument), m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget), m_featureTreeWidget(featureTreeWidget), m_undoStack(undoStack)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        m_wrenchOverlay = std::make_unique<WrenchClearanceOverlay>(m_vtkWidget->getRenderer(), this);
        m_featurePreviewOverlay = std::make_unique<SolidFeaturePreviewOverlay>(m_vtkWidget->getRenderer(), this);
    }
    registerSolidTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(m_registry, m_undoStack.data(), this);
    wireCoordinatorAndCard();
#endif
}

SolidToolController::~SolidToolController()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    restoreTemporaryPicking();
    m_featurePreviewOverlay.reset();
    m_wrenchOverlay.reset();
    if (m_fusionShell) {
        m_fusionShell->disconnect(this);
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool ownsCard = card->commandId().isEmpty() || m_registry.hasCommand(card->commandId());
            card->disconnect(this);
            if (ownsCard) m_fusionShell->hideFloatingCommandCard();
        }
    }
    if (m_coordinator) { m_coordinator->disconnect(this); m_coordinator.reset(); }
    m_scanState.reset();
#endif
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
void SolidToolController::setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState)
{
    m_scanState = std::move(scanState);
    if (hasActiveTool()) { syncLiveMetricBanner(); syncWrenchPreview(); }
}
#endif

bool SolidToolController::activateTool(const QString& commandId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_coordinator) return false;
    if (m_beforeActivateHook) m_beforeActivateHook();
    m_lastDiagnosticMessage.clear();
    return m_coordinator->activateTool(commandId);
#else
    Q_UNUSED(commandId); return false;
#endif
}

bool SolidToolController::activateToolForSketch(const QString& commandId, int sketchId)
{
    if (!activateTool(commandId)) return false;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (sketchId >= 0 && m_coordinator && m_coordinator->activeTool()) {
        m_coordinator->handlePropertyChanged(QStringLiteral("sketchId"), sketchId);
        if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
            if (const auto desc = m_coordinator->activeDescriptor(); desc.has_value()) {
                card->bindSchema(*desc, m_coordinator->activeTool()->propertySchema());
                card->setValidationSummary(m_coordinator->activeTool()->validate());
            }
        }
        syncLiveMetricBanner(); syncWrenchPreview();
    }
#else
    Q_UNUSED(sketchId);
#endif
    return true;
}

bool SolidToolController::hasActiveTool() const
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    return m_coordinator && m_coordinator->activeTool() != nullptr;
#else
    return false;
#endif
}

QString SolidToolController::activeCommandId() const
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    return m_coordinator ? m_coordinator->activeCommandId() : QString();
#else
    return QString();
#endif
}

void SolidToolController::cancelActiveTool()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_cancellingTool || !hasActiveTool()) return;
    m_cancellingTool = true;
    const QString cancelledCmd = activeCommandId();
    m_coordinator->handleEscape();
    restoreTemporaryPicking();
    if (m_inPlacePreviewActive) { m_inPlacePreviewActive = false; applyVisibleBodiesToViewport(false); }
    if (m_wrenchOverlay) m_wrenchOverlay->clear();
    if (m_featurePreviewOverlay) m_featurePreviewOverlay->clear();
    if (m_fusionShell) {
        auto* card = m_fusionShell->floatingCommandCard();
        if (!card || card->commandId().isEmpty() || card->commandId() == cancelledCmd) {
            m_fusionShell->hideFloatingCommandCard();
        }
    }
    m_cancellingTool = false;
    emit activeToolLifecycleChanged(QString());
    emit statusMessage(tr("Solid command cancelled"));
#endif
}

bool SolidToolController::commitActiveTool()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_coordinator || !m_coordinator->activeTool()) return false;

    const auto desc = m_coordinator->activeDescriptor();
    const QString label = desc.has_value() ? desc->label : QStringLiteral("Solid feature");
    const int bodiesBefore = m_partDocument ? m_partDocument->bodyRegistry().activeCount() : 0;
    bool featureAddedDuringCommit = false;
    QMetaObject::Connection addedConn;
    if (m_partDocument) {
        addedConn = connect(m_partDocument.data(), &TubeCAD::Model::PartDocument::featureAdded,
                            this, [&featureAddedDuringCommit](int) { featureAddedDuringCommit = true; });
    }

    m_lastDiagnosticMessage.clear();
    const QPointer<SolidToolController> self(this);
    m_deferRecomputeRefresh = true;
    m_refreshDeferred = false;
    const bool committed = m_coordinator->requestCommit();
    QObject::disconnect(addedConn);
    if (!self) return committed;
    m_deferRecomputeRefresh = false;

    if (!committed) {
        if (m_refreshDeferred) { m_refreshDeferred = false; refreshDocumentViews(false); }
        if (!m_lastDiagnosticMessage.isEmpty()) emit statusMessage(tr("%1: %2").arg(label, m_lastDiagnosticMessage));
        return false;
    }

    restoreTemporaryPicking();
    if (m_wrenchOverlay) m_wrenchOverlay->clear();
    if (m_featurePreviewOverlay) m_featurePreviewOverlay->clear();

    if (!featureAddedDuringCommit) {
        if (m_refreshDeferred) { m_refreshDeferred = false; refreshDocumentViews(false); }
        const QString reason = m_lastDiagnosticMessage.isEmpty() ? tr("geometry operation failed") : m_lastDiagnosticMessage;
        emit statusMessage(tr("%1 failed: %2").arg(label, reason));
        if (m_fusionShell) m_fusionShell->hideFloatingCommandCard();
        return false;
    }

    m_refreshDeferred = false;
    if (m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    refreshDocumentViews(bodiesBefore == 0);

    const int activeBodies = m_partDocument ? m_partDocument->bodyRegistry().activeCount() : 0;
    emit statusMessage(tr("%1 created (%2 active solid %3)")
        .arg(label).arg(activeBodies).arg(activeBodies == 1 ? tr("body") : tr("bodies")));
    return true;
#else
    return false;
#endif
}

void SolidToolController::onScanBvhReady()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_scanState && m_scanState->hasRawMesh() && m_scanState->bvh &&
        !m_scanState->bvh->empty() && m_scanState->transform.isValid() && m_partDocument) {
        TubeCAD::Model::StlExtrudeTarget target{m_scanState->rawMesh, m_scanState->bvh, m_scanState->transform, {}, nullptr};
        if (m_scanState->cropActive && m_scanState->cropBox.valid) target.cropBox = m_scanState->cropBox;
        if (!m_scanState->hiddenTriangleFlags.empty()) target.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(m_scanState->hiddenTriangleFlags);
        if (const int rebound = m_partDocument->rebindUpToStlTargets(target); rebound > 0) emit statusMessage(tr("Rebound %1 Up-to-STL feature(s) to scan BVH").arg(rebound));
    }
    if (m_coordinator && m_coordinator->activeTool()) {
        if (auto* holeTool = dynamic_cast<TubeCAD::App::HoleWizardTool*>(m_coordinator->activeTool())) holeTool->refreshWrenchClearance();
        m_coordinator->refreshActiveToolState(); syncLiveMetricBanner(); syncWrenchPreview();
    }
#endif
}

void SolidToolController::registerSolidTools()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const QPointer<TubeCAD::Model::PartDocument> docPtr = m_partDocument;
    const QPointer<SolidToolController> self(this);
    auto scanProvider = [self]() -> std::shared_ptr<TubeCAD::App::ScanSessionState> {
        return self ? self->m_scanState : nullptr;
    };

    m_registry.registerTool([docPtr, scanProvider]() { return std::make_unique<TubeCAD::App::ExtrudeCutTool>(docPtr.data(), false, scanProvider()); });
    m_registry.registerTool([docPtr, scanProvider]() { return std::make_unique<TubeCAD::App::ExtrudeCutTool>(docPtr.data(), true, scanProvider()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::RevolveTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::RibTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::SweepTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::LoftTool>(docPtr.data()); });
    m_registry.registerTool([docPtr, scanProvider]() { return std::make_unique<TubeCAD::App::HoleWizardTool>(docPtr.data(), scanProvider()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::OffsetFaceTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::ShellTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::SplitBodyTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::Pattern3DTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::TransformBodyTool>(docPtr.data()); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::FilletChamferTool>(docPtr.data(), false); });
    m_registry.registerTool([docPtr]() { return std::make_unique<TubeCAD::App::FilletChamferTool>(docPtr.data(), true); });
    TubeCAD::AppShell::registerStageB3SolidTools(m_registry, docPtr.data());
#endif
}

void SolidToolController::wireCoordinatorAndCard()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_coordinator) {
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, this, &SolidToolController::onActiveToolChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged, this, &SolidToolController::onValidationChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::viewportRefreshRequested, this, &SolidToolController::syncWrenchPreview);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged, this, [this](const QString& prompt) {
            if (!prompt.isEmpty()) emit statusMessage(prompt);
        });
    }
    if (m_vtkWidget) {
        connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked, this, &SolidToolController::onViewportRayPicked);
        connect(m_vtkWidget.data(), &VTKViewerWidget::pointPicked, this, &SolidToolController::onPointPicked);
    }
    if (m_fusionShell) {
        connect(m_fusionShell.data(), &FusionShellController::solidBodyVisibilityChanged, this, &SolidToolController::onSolidBodyVisibilityChanged);
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this, &SolidToolController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, [this]() { if (hasActiveTool()) commitActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, [this]() { if (hasActiveTool()) cancelActiveTool(); });
        }
    }
    if (m_partDocument) {
        connect(m_partDocument.data(), &TubeCAD::Model::PartDocument::recomputeFinished, this, [this]() {
            if (m_deferRecomputeRefresh) { m_refreshDeferred = true; return; }
            refreshDocumentViews(false);
        });
    }
#endif
}

void SolidToolController::restoreTemporaryPicking()
{
    if (m_tempPickingActive && m_vtkWidget) {
        m_vtkWidget->setRawRayPickMode(false);
        m_vtkWidget->setPickingEnabled(m_pickingBeforeTool);
    }
    m_tempPickingActive = false;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
TubeCAD::App::PropertyValue SolidToolController::variantToPropertyValue(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: return value.toInt();
    case QMetaType::Double: case QMetaType::Float: return value.toDouble();
    default: return value.toString();
    }
}

void SolidToolController::onActiveToolChanged(const QString& commandId)
{
    if (!m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card) return;

    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        restoreTemporaryPicking();
        if (m_inPlacePreviewActive) { m_inPlacePreviewActive = false; applyVisibleBodiesToViewport(false); }
        if (m_wrenchOverlay) m_wrenchOverlay->clear();
        if (m_featurePreviewOverlay) m_featurePreviewOverlay->clear();
        if (card->commandId().isEmpty() || m_registry.hasCommand(card->commandId())) m_fusionShell->hideFloatingCommandCard();
        emit activeToolLifecycleChanged(QString());
        return;
    }

    const auto desc = m_coordinator->activeDescriptor();
    auto* tool = m_coordinator->activeTool();
    if (!desc.has_value() || !tool) { m_fusionShell->hideFloatingCommandCard(); return; }

    card->bindSchema(*desc, tool->propertySchema());
    card->setValidationSummary(tool->validate());
    syncLiveMetricBanner();
    m_fusionShell->showFloatingCommandCard();
    syncWrenchPreview();
    emit activeToolLifecycleChanged(commandId);

    if (m_vtkWidget && commandId == QLatin1String("part.hole_wizard")) {
        if (!m_tempPickingActive) {
            m_pickingBeforeTool = m_vtkWidget->isPickingEnabled();
            m_tempPickingActive = true;
            m_vtkWidget->setPickingEnabled(true);
        }
        m_vtkWidget->setRawRayPickMode(true);
    } else {
        restoreTemporaryPicking();
    }
}

void SolidToolController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
{
    if (!hasActiveTool()) return;
    m_lastDiagnosticMessage.clear();
    for (const auto& diag : summary.diagnostics) {
        if (diag.severity == TubeCAD::App::DiagnosticSeverity::Error || m_lastDiagnosticMessage.isEmpty()) {
            m_lastDiagnosticMessage = diag.message;
        }
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            card->setValidationSummary(summary);
            syncLiveMetricBanner();
            syncWrenchPreview();
            if (card->isVisible()) m_fusionShell->showFloatingCommandCard();
        }
    }
}

void SolidToolController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!m_coordinator || !m_coordinator->activeTool()) return;
    if (key == QLatin1String("editPositionsSketch") && value.toBool()) {
        if (auto* hw = dynamic_cast<TubeCAD::App::HoleWizardTool*>(m_coordinator->activeTool())) {
            emit holePositionSketchRequested(hw->targetFeatureId(), hw->hostFaceLabel());
            if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
                card->syncPropertyValue(QStringLiteral("editPositionsSketch"), false);
            }
            return;
        }
    }
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    if (key == QLatin1String("mode") || key == QLatin1String("chamferType") ||
        key == QLatin1String("operation") || key == QLatin1String("profileMode") ||
        key == QLatin1String("patternType") || key == QLatin1String("scope") ||
        key == QLatin1String("equalSpacing") || key == QLatin1String("filletMode")) {
        if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
            if (const auto desc = m_coordinator->activeDescriptor(); desc.has_value()) {
                card->bindSchema(*desc, m_coordinator->activeTool()->propertySchema());
                card->setValidationSummary(m_coordinator->activeTool()->validate());
            }
        }
        syncCardProperties();
    }
    syncLiveMetricBanner();
    syncWrenchPreview();
}

void SolidToolController::onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!hasActiveTool() || activeCommandId() != QLatin1String("part.hole_wizard")) return;

    const Eigen::Vector3d rayO(ox, oy, oz), rayD(dx, dy, dz);
    if (!rayO.allFinite() || !rayD.allFinite() || rayD.norm() <= 1e-9) return;
    const Eigen::Vector3d unitD = rayD.normalized();

    bool found = false;
    double bestT = std::numeric_limits<double>::infinity();
    TubeCAD::App::PickHit bestHit;
    TubeCAD::AppShell::BRepFaceRayHit bestSolidFace;
    auto* holeTool = dynamic_cast<TubeCAD::App::HoleWizardTool*>(m_coordinator->activeTool());
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    const int activeSlot = card ? card->activePickSlot() : 0;

    if (m_partDocument && (!m_vtkWidget || m_vtkWidget->isFeatureShapeVisible())) {
        // 2-Edge Offset mode: when pick slot 1 (edge1) or 2 (edge2) is active, pick linear B-Rep edge directly.
        if (holeTool && holeTool->uiPositionModeIndex() == 1 && (activeSlot == 1 || activeSlot == 2)) {
            TubeCAD::AppShell::BRepEdgeOrVertexRayHit bestEdge;
            for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
                if (body.shape.IsNull() || m_hiddenBodyIds.count(body.bodyId)) continue;
                const auto* srcFeat = m_partDocument->feature(body.sourceFeatureId);
                TubeCAD::AppShell::BRepEdgeOrVertexRayHit eHit;
                if (TubeCAD::AppShell::raycastSolidEdgeOrVertex(
                        body.shape, rayO, unitD, 6.0, 1e9, body.bodyId, body.sourceFeatureId, 0,
                        srcFeat ? srcFeat->shapeHistory() : nullptr, false, true, false, eHit) &&
                    eHit.perpDistMm < bestEdge.perpDistMm) {
                    bestEdge = eHit;
                }
            }
            if (bestEdge.hit && !bestEdge.edge.IsNull()) {
                const QString eLbl = QStringLiteral("Edge #%1").arg(activeSlot);
                holeTool->bindPickedReferenceEdge(activeSlot - 1, bestEdge.featureOrMemberId, bestEdge.bodyId, bestEdge.edge, eLbl);
                if (card) {
                    card->setPickSlotCount(activeSlot, 1);
                    card->setSelectionChips(activeSlot, {eLbl});
                    if (activeSlot == 1) card->setActivePickSlot(2);
                    card->setValidationSummary(holeTool->validate());
                }
                syncCardProperties(); syncLiveMetricBanner(); syncWrenchPreview();
                return;
            }
        }

        for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull() || m_hiddenBodyIds.count(body.bodyId)) continue;
            const auto* srcFeat = m_partDocument->feature(body.sourceFeatureId);
            TubeCAD::AppShell::BRepFaceRayHit fHit;
            if (TubeCAD::AppShell::raycastSolidBodyDetailed(
                    body.shape, rayO, unitD, body.bodyId, body.sourceFeatureId, 0,
                    srcFeat ? srcFeat->shapeHistory() : nullptr, fHit) && fHit.rayT < bestT) {
                bestT = fHit.rayT;
                bestSolidFace = fHit;
                found = true;
                bestHit = {0U, body.sourceFeatureId, fHit.faceIndex,
                           fHit.hitPointWorld.x(), fHit.hitPointWorld.y(), fHit.hitPointWorld.z(),
                           QStringLiteral("normal:%1,%2,%3")
                               .arg(fHit.normalOutwardWorld.x(), 0, 'f', 6)
                               .arg(fHit.normalOutwardWorld.y(), 0, 'f', 6)
                               .arg(fHit.normalOutwardWorld.z(), 0, 'f', 6)};
            }
        }
    }

    const bool stlLocked = m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->isStlLocked();
    if (m_scanState && m_scanState->hasRawMesh() && m_scanState->bvh && !m_scanState->bvh->empty() &&
        !stlLocked && (!m_vtkWidget || m_vtkWidget->isMeshVisible())) {
        Eigen::Vector3d rawO, rawD;
        if (m_scanState->transform.worldRayToRaw(rayO, unitD, rawO, rawD)) {
            TubeCAD::Scan::QueryFilter filter;
            if (m_scanState->cropActive && m_scanState->cropBox.valid) filter.cropBox = &m_scanState->cropBox;
            if (!m_scanState->hiddenTriangleFlags.empty()) filter.hiddenFlags = &m_scanState->hiddenTriangleFlags;
            filter.frontFacingOnly = true;
            filter.viewToCameraDir = -rawD;
            TubeCAD::Scan::RayHit hit;
            bool ok = m_scanState->bvh->raycast(rawO, rawD, hit, &filter);
            if (!ok) { filter.frontFacingOnly = false; ok = m_scanState->bvh->raycast(rawO, rawD, hit, &filter); }
            if (ok) {
                const Eigen::Vector3d worldPt = m_scanState->transform.rawToWorld(hit.position);
                const double stlT = (worldPt - rayO).dot(unitD);
                if (stlT > 1e-4 && stlT < bestT) {
                    m_scanState->lastCameraDirRaw = rawD;
                    bestT = stlT;
                    found = true;
                    bestHit = {TubeCAD::App::kScanMeshSelectionMask, static_cast<int>(hit.triangleIndex), -1,
                               worldPt.x(), worldPt.y(), worldPt.z(), QString()};
                }
            }
        }
    }

    if (!found) return;
    if (holeTool && bestSolidFace.hit && bestHit.categoryMask == 0U &&
        bestSolidFace.surfaceType == GeomAbs_Plane && !bestSolidFace.face.IsNull()) {
        const auto* fObj = m_partDocument ? m_partDocument->feature(bestSolidFace.featureOrMemberId) : nullptr;
        const QString fLbl = QStringLiteral("Face #%1 · %2")
            .arg(bestSolidFace.faceIndex)
            .arg(fObj ? fObj->name() : QStringLiteral("Body"));
        if (holeTool->bindPickedPlanarFace(
                bestSolidFace.featureOrMemberId, bestSolidFace.bodyId,
                bestSolidFace.face, bestSolidFace.hitPointWorld, fLbl)) {
            if (card) {
                card->setPickSlotCount(0, 1);
                card->setSelectionChips(0, {fLbl});
                card->setValidationSummary(holeTool->validate());
            }
            syncCardProperties(); syncLiveMetricBanner(); syncWrenchPreview();
            return;
        }
    }
    m_coordinator->handleEntityPicked(bestHit);
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_coordinator->activeTool()) {
        m_fusionShell->floatingCommandCard()->setValidationSummary(m_coordinator->activeTool()->validate());
    }
    syncCardProperties(); syncLiveMetricBanner(); syncWrenchPreview();
}

void SolidToolController::onPointPicked(double x, double y, double z)
{
    if (!hasActiveTool() || activeCommandId() != QLatin1String("part.hole_wizard") || (m_vtkWidget && m_vtkWidget->isRawRayPickMode())) return;
    m_coordinator->handleEntityPicked({0U, -1, -1, x, y, z, QString()});
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_coordinator->activeTool()) {
        m_fusionShell->floatingCommandCard()->setValidationSummary(m_coordinator->activeTool()->validate());
    }
    syncCardProperties(); syncLiveMetricBanner(); syncWrenchPreview();
}

void SolidToolController::onSolidBodyVisibilityChanged(int bodyId, bool visible)
{
    if (visible) m_hiddenBodyIds.erase(bodyId); else m_hiddenBodyIds.insert(bodyId);
    applyVisibleBodiesToViewport(false);
}
#endif
