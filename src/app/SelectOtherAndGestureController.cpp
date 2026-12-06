// src/app/SelectOtherAndGestureController.cpp
#include "SelectOtherAndGestureController.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "ScanPrepController.h"
#include "SketchSessionController.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <BRepIntCurveSurface_Inter.hxx>
#include <Standard_Failure.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>

#include <QApplication>
#include <QCursor>
#include <QShortcut>
#include <QToolButton>
#include <QUndoStack>

#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

SelectOtherAndGestureController::SelectOtherAndGestureController(
    TubeCAD::Model::PartDocument* partDocument,
    FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget,
    FeatureTreeWidget* featureTree,
    SketchSessionController* sketchSession,
    SolidToolController* solidController,
    TubeFrameController* tubeController,
    ScanPrepController* scanPrepController,
    QUndoStack* undoStack,
    QObject* parent)
    : QObject(parent)
    , m_partDocument(partDocument)
    , m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget)
    , m_featureTree(featureTree)
    , m_sketchSession(sketchSession)
    , m_solidController(solidController)
    , m_tubeController(tubeController)
    , m_scanPrep(scanPrepController)
    , m_undoStack(undoStack)
{
    if (!m_vtkWidget) return;

    m_selectOtherPopup = new TubeCAD::UI::SelectOtherPopup(m_vtkWidget);
    m_gestureWheel = new TubeCAD::UI::MouseGestureWheelOverlay(m_vtkWidget);
    m_instant3DOverlay = new TubeCAD::UI::Instant3DRulerOverlay(m_vtkWidget);
    m_transientPreviewOverlay = new SolidFeaturePreviewOverlay(m_vtkWidget->getRenderer(), this);
    connect(m_instant3DOverlay, &TubeCAD::UI::Instant3DRulerOverlay::inlineValueSubmitted,
            this, &SelectOtherAndGestureController::onQuickEditValueSubmitted);

    connect(m_selectOtherPopup, &TubeCAD::UI::SelectOtherPopup::candidateHighlighted,
            this, &SelectOtherAndGestureController::onCandidateHighlighted);
    connect(m_selectOtherPopup, &TubeCAD::UI::SelectOtherPopup::candidateSelected,
            this, &SelectOtherAndGestureController::onCandidateSelected);
    connect(m_selectOtherPopup, &TubeCAD::UI::SelectOtherPopup::candidateHideToggled,
            this, &SelectOtherAndGestureController::onCandidateHideToggled);
    connect(m_selectOtherPopup, &TubeCAD::UI::SelectOtherPopup::popupClosed,
            this, &SelectOtherAndGestureController::restoreTemporaryHiddenLayers);

    if (m_solidController && m_solidController->coordinator()) {
        connect(m_solidController->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [this](const QString&) { refreshInstant3DHandle(); });
        connect(m_solidController->coordinator(), &TubeCAD::App::InteractionCoordinator::validationChanged,
                this, [this](const TubeCAD::App::ValidationSummary&) { refreshInstant3DHandle(); });
    }
    if (m_partDocument) {
        connect(m_partDocument, &TubeCAD::Model::PartDocument::recomputeFinished,
                this, &SelectOtherAndGestureController::refreshInstant3DHandle);
    }
    if (m_sketchSession) {
        connect(m_sketchSession, &SketchSessionController::sketchModeEntered,
                this, [this]() { if (m_instant3DOverlay) m_instant3DOverlay->clearHandle(); });
        connect(m_sketchSession, &SketchSessionController::sketchModeExited,
                this, &SelectOtherAndGestureController::refreshInstant3DHandle);
        connect(m_sketchSession, &SketchSessionController::pendingPlaneSelectionChanged,
                this, [this](bool) { refreshInstant3DHandle(); });
    }

    if (m_fusionShell && m_fusionShell->ribbonBar()) {
        if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("part.instant3d"))) {
            btn->setChecked(m_instant3DEnabled);
        }
        connect(m_fusionShell->ribbonBar(), &TubeCAD::UI::WorkflowRibbonBar::activeTabChanged,
                this, [this](TubeCAD::App::WorkflowTab) {
            if (m_selectOtherPopup) m_selectOtherPopup->hide();
            refreshInstant3DHandle();
        });
    }
    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        m_fusionShell->floatingCommandCard()->installEventFilter(this);
    }

    if (QWidget* topWin = m_vtkWidget->window()) {
        connect(new QShortcut(QKeySequence(QStringLiteral("Shift+O")), topWin), &QShortcut::activated,
                this, &SelectOtherAndGestureController::triggerSelectOtherAtCursor);
        connect(new QShortcut(QKeySequence(QStringLiteral("Shift+G")), topWin), &QShortcut::activated,
                this, &SelectOtherAndGestureController::triggerMouseGestureWheelAtCursor);
    }

    if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
        m_camObserver = vtkSmartPointer<vtkCallbackCommand>::New();
        m_camObserver->SetClientData(this);
        m_camObserver->SetCallback([](vtkObject*, unsigned long, void* client, void*) {
            if (auto* self = static_cast<SelectOtherAndGestureController*>(client)) {
                if (self->m_instant3DOverlay && self->m_instant3DOverlay->isVisible()) {
                    self->refreshInstant3DHandle();
                }
            }
        });
        ren->GetActiveCamera()->AddObserver(vtkCommand::ModifiedEvent, m_camObserver);
    }

    m_vtkWidget->installEventFilter(this);
    qApp->installEventFilter(this);
}

SelectOtherAndGestureController::~SelectOtherAndGestureController()
{
    qApp->removeEventFilter(this);
    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera() && m_camObserver) {
        m_vtkWidget->getRenderer()->GetActiveCamera()->RemoveObserver(m_camObserver);
    }
}

void SelectOtherAndGestureController::setHistoryController(ParametricHistoryController* historyCtrl)
{
    m_historyController = historyCtrl;
    if (m_historyController) {
        connect(m_historyController, &ParametricHistoryController::editSessionChanged,
                this, &SelectOtherAndGestureController::refreshInstant3DHandle);
    }
}

void SelectOtherAndGestureController::setReferencePlaneVisualizer(ReferencePlaneVisualizer* refPlaneVis)
{
    m_refPlaneVis = refPlaneVis;
}

void SelectOtherAndGestureController::setInstant3DEnabled(bool enabled)
{
    m_instant3DEnabled = enabled;
    if (m_fusionShell && m_fusionShell->ribbonBar()) {
        if (auto* btn = m_fusionShell->ribbonBar()->actionButton(QStringLiteral("part.instant3d"))) {
            btn->setChecked(enabled);
        }
    }
    refreshInstant3DHandle();
    emit statusMessage(enabled
        ? tr("Instant3D ON — drag 3D ruler arrow to adjust Depth / Offset live (5 mm snap, Shift = 0.5 mm)")
        : tr("Instant3D OFF"));
}

void SelectOtherAndGestureController::setSelectedFeatureForInstant3D(int featureId)
{
    m_selectedFeatureId = featureId;
    if (featureId >= 0) m_selectedSketchId = -1;
    if (!m_selectedFaceCtx.has_value() || m_selectedFaceCtx->featureId != featureId) m_selectedFaceCtx.reset();
    if (!m_selectedEdgeCtx.has_value() || m_selectedEdgeCtx->featureId != featureId) m_selectedEdgeCtx.reset();
    refreshInstant3DHandle();
}

void SelectOtherAndGestureController::setSelectedSketchForInstant3D(int sketchId)
{
    m_selectedSketchId = sketchId;
    if (sketchId >= 0) {
        m_selectedFeatureId = -1;
        m_selectedFaceCtx.reset();
        m_selectedEdgeCtx.reset();
    }
    refreshInstant3DHandle();
}

void SelectOtherAndGestureController::setSelectedSolidFaceForInstant3D(
    const std::optional<TubeCAD::AppShell::SelectedSolidFaceContext>& faceCtx)
{
    m_selectedFaceCtx = faceCtx;
    if (faceCtx.has_value()) m_selectedEdgeCtx.reset();
    if (faceCtx.has_value() && faceCtx->featureId >= 0) {
        m_selectedFeatureId = faceCtx->featureId;
        m_selectedSketchId = -1;
    }
    refreshInstant3DHandle();
}

void SelectOtherAndGestureController::setSelectedSolidEdgeForInstant3D(
    const std::optional<TubeCAD::AppShell::SelectedSolidEdgeContext>& edgeCtx)
{
    m_selectedEdgeCtx = edgeCtx;
    if (edgeCtx.has_value()) {
        m_selectedFaceCtx.reset();
        m_selectedSketchId = -1;
        if (edgeCtx->featureId >= 0) m_selectedFeatureId = edgeCtx->featureId;
    }
    refreshInstant3DHandle();
}

bool SelectOtherAndGestureController::screenPosToWorldRay(
    const QPoint& pos, Eigen::Vector3d& outOrigin, Eigen::Vector3d& outDir) const
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren || m_vtkWidget->height() <= 0) return false;
    const double dpr = m_vtkWidget->devicePixelRatioF();
    const double vx = pos.x() * dpr;
    const double vy = (m_vtkWidget->height() - pos.y()) * dpr;

    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld();
    double nw[4]; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld();
    double fw[4]; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;

    outOrigin = Eigen::Vector3d(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const Eigen::Vector3d farPt(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]);
    const Eigen::Vector3d diff = farPt - outOrigin;
    if (!diff.allFinite() || diff.norm() <= 1e-9) return false;
    outDir = diff.normalized();
    return true;
}

bool SelectOtherAndGestureController::worldPointToScreenPosF(
    const Eigen::Vector3d& worldPt, QPointF& outScreen) const
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren || m_vtkWidget->height() <= 0 || !worldPt.allFinite()) return false;
    const double dpr = std::max(1.0, m_vtkWidget->devicePixelRatioF());
    ren->SetWorldPoint(worldPt.x(), worldPt.y(), worldPt.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    if (!std::isfinite(dp[0]) || !std::isfinite(dp[1])) return false;
    outScreen = QPointF(dp[0] / dpr, static_cast<double>(m_vtkWidget->height()) - dp[1] / dpr);
    return true;
}

bool SelectOtherAndGestureController::worldPointToScreenPos(
    const Eigen::Vector3d& worldPt, QPoint& outScreen) const
{
    QPointF fp;
    if (!worldPointToScreenPosF(worldPt, fp)) return false;
    outScreen = QPoint(static_cast<int>(std::lround(fp.x())), static_cast<int>(std::lround(fp.y())));
    return true;
}

std::vector<TubeCAD::Viewer::PickCandidate> SelectOtherAndGestureController::gatherRayCandidates(
    const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD) const
{
    using Cat = TubeCAD::Viewer::SelectionCategory;
    std::vector<TubeCAD::Viewer::PickCandidate> raw;

    if (m_partDocument) {
        for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            try {
                const gp_Lin lin(gp_Pnt(rayO.x(), rayO.y(), rayO.z()),
                                 gp_Dir(unitD.x(), unitD.y(), unitD.z()));
                BRepIntCurveSurface_Inter inter;
                inter.Init(body.shape, lin, 1e-3);
                int hitOrdinal = 1;
                for (; inter.More(); inter.Next()) {
                    const double w = inter.W();
                    if (!std::isfinite(w) || w <= 1e-4) continue;
                    const gp_Pnt p = inter.Pnt();
                    raw.push_back({
                        Cat::BRepFace, body.sourceFeatureId, hitOrdinal - 1, 0.0, w,
                        p.X(), p.Y(), p.Z(),
                        QStringLiteral("%1 · Face #%2").arg(body.name).arg(hitOrdinal)
                    });
                    ++hitOrdinal;
                }
            } catch (const Standard_Failure&) {
            }

            const auto edgeHit = TubeCAD::Model::SolidEdgeSelector::pickClosestEdgeAlongRay(
                body.shape, rayO, unitD, 22.0);
            if (edgeHit.valid) {
                raw.push_back({
                    Cat::BRepEdge, body.sourceFeatureId, edgeHit.edgeIndex1Based - 1, 2.0, edgeHit.rayParamT,
                    edgeHit.closestPointOnEdge.x(), edgeHit.closestPointOnEdge.y(), edgeHit.closestPointOnEdge.z(),
                    QStringLiteral("%1 · Edge #%2").arg(body.name).arg(edgeHit.edgeIndex1Based)
                });
            }
        }

        for (const auto& rp : m_partDocument->referencePlanes()) {
            if (!rp.isVisible) continue;
            const auto n = rp.plane.normal();
            const Eigen::Vector3d pn(n.x(), n.y(), n.z());
            const Eigen::Vector3d po(rp.plane.origin().x(), rp.plane.origin().y(), rp.plane.origin().z());
            const double denom = unitD.dot(pn);
            if (std::abs(denom) <= 1e-5) continue;
            const double t = (po - rayO).dot(pn) / denom;
            if (t <= 1e-4) continue;
            const Eigen::Vector3d hp = rayO + unitD * t;
            const auto [u, v] = rp.plane.toLocal2D(TubeCAD::Geometry::Point3(hp.x(), hp.y(), hp.z()));
            const double halfSpan = m_refPlaneVis ? (0.5 * m_refPlaneVis->effectivePlaneSize(rp)) : 180.0;
            if (std::abs(u) <= halfSpan && std::abs(v) <= halfSpan) {
                raw.push_back({Cat::DatumPlane, rp.id, 0, 4.0, t, hp.x(), hp.y(), hp.z(), rp.name});
            }
        }
    }

    if (m_tubeController && m_tubeController->session()) {
        for (const auto& m : m_tubeController->session()->assembly.members()) {
            if (m.activeShape().IsNull()) continue;
            double hitT = 0.0; Eigen::Vector3d hitP, hitN;
            if (TubeCAD::AppShell::raycastSolidBody(m.activeShape(), rayO, unitD, hitT, hitP, hitN)) {
                raw.push_back({
                    Cat::TubeBody, m.id, 0, 0.0, hitT, hitP.x(), hitP.y(), hitP.z(),
                    QStringLiteral("%1 (Ø%2)").arg(m.name()).arg(m.outerDiameterMm(), 0, 'f', 1)
                });
            }
        }
    }

    if (m_scanPrep && m_scanPrep->sessionState()) {
        const auto scan = m_scanPrep->sessionState();
        if (scan->hasRawMesh() && scan->bvh && !scan->bvh->empty()) {
            Eigen::Vector3d rawO, rawD;
            if (scan->transform.worldRayToRaw(rayO, unitD, rawO, rawD)) {
                TubeCAD::Scan::RayHit hit;
                if (scan->bvh->raycast(rawO, rawD, hit, nullptr)) {
                    const Eigen::Vector3d wp = scan->transform.rawToWorld(hit.position);
                    const double stlT = (wp - rayO).dot(unitD);
                    if (stlT > 1e-4) {
                        raw.push_back({
                            Cat::ScanMeshTriangle, static_cast<int>(hit.triangleIndex), 0, 0.0, stlT,
                            wp.x(), wp.y(), wp.z(),
                            QStringLiteral("STL Reference Scan (Tri #%1)").arg(hit.triangleIndex)
                        });
                    }
                }
            }
        }
    }

    TubeCAD::Viewer::SelectionArbitrator arb;
    arb.setStlLocked(false);
    arb.setSnapRadiusPx(32.0);
    return arb.selectOtherByRayDepth(raw);
}

void SelectOtherAndGestureController::triggerSelectOtherAtCursor()
{
    if (!m_vtkWidget) return;
    QPoint pos = m_vtkWidget->mapFromGlobal(QCursor::pos());
    if (!m_vtkWidget->rect().contains(pos)) pos = m_lastMousePos;
    if (!m_vtkWidget->rect().contains(pos)) pos = m_vtkWidget->rect().center();
    triggerSelectOtherAtPos(pos);
}

void SelectOtherAndGestureController::triggerSelectOtherAtPos(const QPoint& viewportPos)
{
    if (!m_vtkWidget || !m_selectOtherPopup) return;
    restoreTemporaryHiddenLayers();
    Eigen::Vector3d rayO, unitD;
    std::vector<TubeCAD::Viewer::PickCandidate> cands;
    if (screenPosToWorldRay(viewportPos, rayO, unitD)) {
        m_lastRayO = rayO; m_lastRayD = unitD;
        cands = gatherRayCandidates(rayO, unitD);
    }
    if (cands.empty() && screenPosToWorldRay(m_vtkWidget->rect().center(), rayO, unitD)) {
        m_lastRayO = rayO; m_lastRayD = unitD;
        cands = gatherRayCandidates(rayO, unitD);
    }
    m_activeCandidates = cands;
    if (m_activeCandidates.empty()) {
        emit statusMessage(tr("Select Other: 0 entities under ray — point at STL scan, solid body, plane, or tube"));
        return;
    }
    m_selectOtherPopup->showCandidates(m_activeCandidates, viewportPos);
    emit statusMessage(tr("Select Other: %1 ray hit(s) — LMB to select, RMB to temporarily hide occluder")
        .arg(m_activeCandidates.size()));
}

void SelectOtherAndGestureController::onCandidateHighlighted(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= m_activeCandidates.size()) return;
    const auto& c = m_activeCandidates[static_cast<size_t>(index)];
    emit statusMessage(tr("Select Other preview: %1 (d = %2 mm)").arg(c.label).arg(c.rayDepth, 0, 'f', 1));
}

void SelectOtherAndGestureController::onCandidateSelected(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= m_activeCandidates.size()) return;
    const auto c = m_activeCandidates[static_cast<size_t>(index)];
    using Cat = TubeCAD::Viewer::SelectionCategory;

    if (c.category == Cat::DatumPlane) {
        emit planeCandidatePicked(c.entityId);
    } else if (c.category == Cat::BRepFace || c.category == Cat::BRepEdge) {
        if (m_solidController && m_solidController->hasActiveTool() && m_vtkWidget) {
            const Eigen::Vector3d nearHit = Eigen::Vector3d(c.worldX, c.worldY, c.worldZ) - m_lastRayD * 2.0;
            emit m_vtkWidget->viewportRayPicked(
                nearHit.x(), nearHit.y(), nearHit.z(), m_lastRayD.x(), m_lastRayD.y(), m_lastRayD.z());
        } else {
            emit featureCandidatePicked(c.entityId);
        }
    } else if (c.category == Cat::TubeBody) {
        if (m_tubeController && m_tubeController->hasActiveTool() && m_vtkWidget) {
            const Eigen::Vector3d nearHit = Eigen::Vector3d(c.worldX, c.worldY, c.worldZ) - m_lastRayD * 2.0;
            emit m_vtkWidget->viewportRayPicked(
                nearHit.x(), nearHit.y(), nearHit.z(), m_lastRayD.x(), m_lastRayD.y(), m_lastRayD.z());
        } else if (m_fusionShell && m_fusionShell->sceneBrowser()) {
            m_fusionShell->sceneBrowser()->selectItemById(QStringLiteral("tubeframe_%1").arg(c.entityId));
        }
    } else if (c.category == Cat::ScanMeshTriangle && m_fusionShell && m_fusionShell->sceneBrowser()) {
        m_fusionShell->sceneBrowser()->selectItemById(QStringLiteral("stl_scan"));
    }
    emit statusMessage(tr("Selected '%1' via Select Other (depth %2 mm)").arg(c.label).arg(c.rayDepth, 0, 'f', 1));
}

void SelectOtherAndGestureController::onCandidateHideToggled(int index, bool hidden)
{
    if (index < 0 || static_cast<size_t>(index) >= m_activeCandidates.size() || !m_vtkWidget) return;
    const auto& c = m_activeCandidates[static_cast<size_t>(index)];
    using Cat = TubeCAD::Viewer::SelectionCategory;

    if (c.category == Cat::ScanMeshTriangle) {
        m_tempHiddenStl = hidden;
        m_vtkWidget->setMeshVisible(!hidden);
        emit statusMessage(hidden ? tr("Temporarily hid STL Reference Scan") : tr("Restored STL Reference Scan"));
    } else if ((c.category == Cat::BRepFace || c.category == Cat::BRepEdge) && m_partDocument && m_fusionShell) {
        for (const auto& b : m_partDocument->bodyRegistry().activeBodies()) {
            if (b.sourceFeatureId == c.entityId) {
                if (hidden) {
                    if (std::find(m_tempHiddenBodyIds.begin(), m_tempHiddenBodyIds.end(), b.bodyId) == m_tempHiddenBodyIds.end())
                        m_tempHiddenBodyIds.push_back(b.bodyId);
                } else {
                    m_tempHiddenBodyIds.erase(std::remove(m_tempHiddenBodyIds.begin(), m_tempHiddenBodyIds.end(), b.bodyId), m_tempHiddenBodyIds.end());
                }
                emit m_fusionShell->solidBodyVisibilityChanged(b.bodyId, !hidden);
                break;
            }
        }
        emit statusMessage(hidden ? tr("Temporarily hid '%1'").arg(c.label) : tr("Restored '%1'").arg(c.label));
    }
}

void SelectOtherAndGestureController::restoreTemporaryHiddenLayers()
{
    if (m_tempHiddenStl && m_vtkWidget) {
        m_tempHiddenStl = false;
        m_vtkWidget->setMeshVisible(true);
    }
    if (!m_tempHiddenBodyIds.empty() && m_fusionShell) {
        const auto ids = std::move(m_tempHiddenBodyIds);
        m_tempHiddenBodyIds.clear();
        for (int bid : ids) emit m_fusionShell->solidBodyVisibilityChanged(bid, true);
    }
}

void SelectOtherAndGestureController::triggerMouseGestureWheelAtCursor()
{
    if (!m_vtkWidget || !m_gestureWheel) return;
    if (m_gestureActive && m_gestureWheel->isVisible()) {
        m_gestureActive = false;
        m_stickyGesture = false;
        m_gestureWheel->hide();
        return;
    }
    QPoint local = m_vtkWidget->mapFromGlobal(QCursor::pos());
    if (!m_vtkWidget->rect().adjusted(90, 90, -90, -90).contains(local)) {
        local = m_vtkWidget->rect().center();
    }
    m_gestureActive = true;
    m_stickyGesture = true;
    m_rmbPressed = false;
    const bool inSketch = m_sketchSession && (m_sketchSession->currentSketch() != nullptr);
    m_gestureWheel->openWheel(local, inSketch);
    emit statusMessage(tr("8-Way Mouse Gesture Wheel open — move to sector and click, or press Esc"));
}
