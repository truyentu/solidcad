/**
 * @file FinishedSketchViewportController.cpp
 * @brief Coordinates 3D viewport display, Scene Browser visibility, selection/hover, and direct picking for finished Sketches
 */

#include "FinishedSketchViewportController.h"

#include "DatumSelectionCoordinator.h"
#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "PlaneContextToolbar.h"
#include "ProjectPersistenceController.h"
#include "SelectOtherAndGestureController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "SolidDirectPickCoordinator.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "ViewAndShortcutController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <QEvent>
#include <QMouseEvent>

#include <cmath>
#include <utility>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#endif
#ifdef TUBECAD_HAS_FUSION_SHELL
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#endif

FinishedSketchViewportController::FinishedSketchViewportController(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    if (!m_deps.vtkWidget || !m_deps.vtkWidget->getRenderer() || !m_deps.partDocument) return;

    m_overlay = std::make_unique<DocumentSketchesOverlay>(m_deps.vtkWidget->getRenderer(), this);
    m_overlay->setPartDocument(m_deps.partDocument.data());
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.sketchSession) {
        m_deps.sketchSession->setDocumentSketchesOverlay(m_overlay.get());
    }
#endif

    wireSignals();
    m_deps.vtkWidget->installEventFilter(this);
    syncOverlayAndBrowser();
}

FinishedSketchViewportController::~FinishedSketchViewportController()
{
    if (m_deps.vtkWidget) m_deps.vtkWidget->removeEventFilter(this);
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.sketchSession) m_deps.sketchSession->setDocumentSketchesOverlay(nullptr);
#endif
    if (m_overlay) m_overlay->clearAll();
}

void FinishedSketchViewportController::wireSignals()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.sketchSession) {
        connect(m_deps.sketchSession.data(), &SketchSessionController::sketchModeEntered, this, [this]() {
            const int activeId = (m_deps.sketchSession && m_deps.sketchSession->currentSketch())
                ? m_deps.sketchSession->currentSketch()->id() : -1;
            if (m_overlay) {
                m_overlay->setHoveredSketch(-1);
                m_overlay->setSelectedSketch(-1);
                m_overlay->setEditingSketchId(activeId);
            }
            syncOverlayAndBrowser();
        });
        connect(m_deps.sketchSession.data(), &SketchSessionController::sketchModeExited, this, [this]() {
            if (m_overlay) m_overlay->setEditingSketchId(-1);
            syncOverlayAndBrowser();
        });
    }

    if (m_deps.sketchFab) {
        connect(m_deps.sketchFab.data(), &SketchFabController::sketchGeometryUpdated,
                this, &FinishedSketchViewportController::syncOverlayAndBrowser);
    }

    if (m_deps.partDocument) {
        auto* doc = m_deps.partDocument.data();
        connect(doc, &TubeCAD::Model::PartDocument::recomputeFinished,
                this, &FinishedSketchViewportController::syncOverlayAndBrowser);
        connect(doc, &TubeCAD::Model::PartDocument::featureAdded,
                this, [this](int) { syncOverlayAndBrowser(); });
        connect(doc, &TubeCAD::Model::PartDocument::featureRemoved,
                this, [this](int) { syncOverlayAndBrowser(); });
        connect(doc, &TubeCAD::Model::PartDocument::featureModified,
                this, [this](int) { syncOverlayAndBrowser(); });
        connect(doc, &TubeCAD::Model::PartDocument::sketchRemoved,
                this, [this](TubeCAD::Model::Sketch*) { syncOverlayAndBrowser(); });
    }

    if (m_deps.persistenceController) {
        connect(m_deps.persistenceController.data(), &ProjectPersistenceController::projectPathChanged,
                this, [this](const QString&) { syncOverlayAndBrowser(); });
    }

    if (m_deps.fusionShell) {
        connect(m_deps.fusionShell.data(), &FusionShellController::themeDisplayUpdated,
                this, [this](const QString&) { if (m_overlay) m_overlay->updateAll(); });
        connect(m_deps.fusionShell.data(), &FusionShellController::sketchVisibilityRequested,
                this, &FinishedSketchViewportController::setSketchVisibilityFromBrowser);
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (auto* sb = m_deps.fusionShell->sceneBrowser()) {
            connect(sb, &TubeCAD::UI::SceneBrowserPanel::itemHovered, this, [this](const QString& id) {
                if (!m_overlay) return;
                if (id.startsWith(QLatin1String("sketch_"))) {
                    bool ok = false;
                    const int skId = id.mid(7).toInt(&ok);
                    m_overlay->setHoveredSketch(ok ? skId : -1);
                } else {
                    m_overlay->setHoveredSketch(-1);
                }
            });
        }
#endif
    }

    if (m_deps.featureTree) {
        connect(m_deps.featureTree.data(), &FeatureTreeWidget::sketchSelected,
                this, [this](TubeCAD::Model::Sketch* sk) { selectSketchHighlightOnly(sk ? sk->id() : -1); });
        connect(m_deps.featureTree.data(), &FeatureTreeWidget::featureSelected,
                this, [this](TubeCAD::Model::IFeature*) { selectSketchHighlightOnly(-1); });
        connect(m_deps.featureTree.data(), &FeatureTreeWidget::planeSelected,
                this, [this](int) { selectSketchHighlightOnly(-1); });
        connect(m_deps.featureTree.data(), &FeatureTreeWidget::sketchToggleVisibilityRequested,
                this, [this](TubeCAD::Model::Sketch* sk) { if (sk) toggleSketchVisibility(sk->id()); });
    }

    if (m_deps.datumSelection) {
        connect(m_deps.datumSelection.data(), &DatumSelectionCoordinator::sketchBrowserSelected,
                this, &FinishedSketchViewportController::selectSketchHighlightOnly);
        connect(m_deps.datumSelection.data(), &DatumSelectionCoordinator::planeSelectionChanged,
                this, [this](int plId) { if (plId != 0) selectSketchHighlightOnly(-1); });
        connect(m_deps.datumSelection.data(), &DatumSelectionCoordinator::solidOrFeatureBrowserSelected,
                this, [this](int, int) { selectSketchHighlightOnly(-1); });

        if (PlaneContextToolbar* bar = m_deps.datumSelection->planeContextToolbar()) {
            connect(bar, &PlaneContextToolbar::sketchEditRequested, this, [this, bar](int skId) {
                bar->dismiss();
                if (m_deps.partDocument && m_deps.sketchSession) {
                    if (auto* sk = m_deps.partDocument->sketch(skId)) m_deps.sketchSession->onEditSketch(sk);
                }
            });
            connect(bar, &PlaneContextToolbar::sketchExtrudeRequested, this, [this, bar](int skId) {
                bar->dismiss();
                if (m_deps.fusionShell && m_deps.fusionShell->ribbonBar()) {
                    m_deps.fusionShell->ribbonBar()->setActiveTab(TubeCAD::App::WorkflowTab::Solid3D);
                }
                if (m_deps.solidController) m_deps.solidController->activateToolForSketch(QStringLiteral("part.extrude"), skId);
            });
            connect(bar, &PlaneContextToolbar::sketchCutRequested, this, [this, bar](int skId) {
                bar->dismiss();
                if (m_deps.fusionShell && m_deps.fusionShell->ribbonBar()) {
                    m_deps.fusionShell->ribbonBar()->setActiveTab(TubeCAD::App::WorkflowTab::Solid3D);
                }
                if (m_deps.solidController) m_deps.solidController->activateToolForSketch(QStringLiteral("part.cut_extrude"), skId);
            });
            connect(bar, &PlaneContextToolbar::sketchNormalToRequested, this, [this](int skId) {
                if (!m_deps.partDocument || !m_deps.vtkWidget) return;
                if (auto* sk = m_deps.partDocument->sketch(skId)) {
                    const auto& pl = sk->plane();
                    m_deps.vtkWidget->orientCameraToPlane(
                        pl.normal().x(), pl.normal().y(), pl.normal().z(),
                        pl.origin().x(), pl.origin().y(), pl.origin().z());
                }
            });
            connect(bar, &PlaneContextToolbar::sketchHideRequested, this, [this, bar](int skId) {
                bar->dismiss();
                toggleSketchVisibility(skId);
            });
        }
    }

    if (m_deps.historyController) {
        connect(m_deps.historyController.data(), &ParametricHistoryController::timelineNodeSelected,
                this, [this](const QString& nid) {
            if (nid.startsWith(QLatin1String("sketch_"))) {
                bool ok = false;
                const int skId = nid.mid(7).toInt(&ok);
                selectSketchHighlightOnly(ok ? skId : -1);
            } else {
                selectSketchHighlightOnly(-1);
            }
        });
        connect(m_deps.historyController.data(), &ParametricHistoryController::sketchToggleVisibilityRequested,
                this, &FinishedSketchViewportController::toggleSketchVisibility);
    }
#endif
}

void FinishedSketchViewportController::syncOverlayAndBrowser()
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_overlay || !m_deps.partDocument) return;
    const int editingId = (m_deps.sketchSession && m_deps.sketchSession->currentSketch())
        ? m_deps.sketchSession->currentSketch()->id() : -1;
    if (m_overlay->editingSketchId() != editingId) {
        m_overlay->setEditingSketchId(editingId);
    } else {
        m_overlay->updateAll();
    }

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        auto* sb = m_deps.fusionShell->sceneBrowser();
        for (const auto* sk : m_deps.partDocument->sketches()) {
            if (!sk) continue;
            sb->setItemVisible(QStringLiteral("sketch_%1").arg(sk->id()), m_overlay->isSketchVisible(sk->id()));
        }
    }
#endif
#endif
}

void FinishedSketchViewportController::selectSketchHighlightOnly(int sketchId)
{
    if (m_overlay) m_overlay->setSelectedSketch(sketchId);
}

void FinishedSketchViewportController::setSketchVisibilityFromBrowser(int sketchId, bool visible)
{
    if (!m_overlay) return;
    m_overlay->setSketchVisibilityOverride(sketchId, visible);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        m_deps.fusionShell->sceneBrowser()->setItemVisible(QStringLiteral("sketch_%1").arg(sketchId), visible);
    }
#endif
}

void FinishedSketchViewportController::toggleSketchVisibility(int sketchId)
{
    if (!m_overlay || !m_deps.partDocument) return;
    auto* sk = m_deps.partDocument->sketch(sketchId);
    if (!sk) return;
    const bool next = !m_overlay->isSketchVisible(sketchId);
    setSketchVisibilityFromBrowser(sketchId, next);
    emit statusMessage(next ? tr("%1 visible in 3D viewport").arg(sk->name())
                            : tr("%1 hidden in 3D viewport").arg(sk->name()));
}

bool FinishedSketchViewportController::isIdle3DSelectionMode() const
{
    if (!m_deps.vtkWidget || !m_overlay) return false;
    if (m_deps.sketchSession && (m_deps.sketchSession->currentSketch() != nullptr ||
                                 m_deps.sketchSession->isPendingPlaneSelection())) {
        return false;
    }
    if (m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive()) return false;
    if (m_deps.vtkWidget->isPickingEnabled() || m_deps.vtkWidget->isSnapEnabled() ||
        m_deps.vtkWidget->isSegmentModeEnabled()) {
        return false;
    }
    return true;
}

void FinishedSketchViewportController::qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY, double& dpr) const
{
    dpr = m_deps.vtkWidget ? std::max(1.0, m_deps.vtkWidget->devicePixelRatioF()) : 1.0;
    vtkX = static_cast<int>(std::lround(qtPos.x() * dpr));
    vtkY = m_deps.vtkWidget
        ? static_cast<int>(std::lround((m_deps.vtkWidget->height() - 1.0 - qtPos.y()) * dpr))
        : 0;
}

int FinishedSketchViewportController::hitTestSketchAtQtPos(const QPoint& qtPos, double baseTolPx) const
{
    if (!m_overlay || !isIdle3DSelectionMode()) return -1;
    int vx = 0, vy = 0;
    double dpr = 1.0;
    qtToVtkDisplay(qtPos, vx, vy, dpr);
    return m_overlay->findSketchAtScreenPos(vx, vy, baseTolPx * dpr);
}

void FinishedSketchViewportController::selectSketchEverywhere(int sketchId)
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_deps.partDocument || sketchId < 0) return;
    auto* sk = m_deps.partDocument->sketch(sketchId);
    if (!sk) return;
    emit viewportSketchSelected(sketchId);
    if (m_deps.datumSelection) {
        if (auto* bar = m_deps.datumSelection->planeContextToolbar(); bar && isIdle3DSelectionMode()) {
            bar->showForSketch(sketchId, sk->name());
        } else {
            m_deps.datumSelection->dismissPlaneToolbarOnly();
        }
    }
    if (m_deps.referencePlaneVis) m_deps.referencePlaneVis->clearSelection();
    if (m_deps.featureTree) m_deps.featureTree->selectSketchItem(sketchId);
#ifdef TUBECAD_HAS_FUSION_SHELL
    const QString bid = QStringLiteral("sketch_%1").arg(sketchId);
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->selectItemById(bid);
    if (m_deps.fusionShell && m_deps.fusionShell->timelineBar()) m_deps.fusionShell->timelineBar()->setSelectedNode(bid);
#endif
    if (m_deps.viewController) m_deps.viewController->updateBreadcrumbsForSketch(sketchId);
    if (m_deps.solidPick) m_deps.solidPick->applySketchSelection(sketchId);
    if (m_selectGesture) m_selectGesture->setSelectedSketchForInstant3D(sketchId);
    if (m_overlay) m_overlay->setSelectedSketch(sketchId);
    emit statusMessage(tr("Selected %1 — click [Edit Sketch / Extrude / Cut], drag Instant3D arrow, or double-click").arg(sk->name()));
#else
    Q_UNUSED(sketchId);
#endif
}

void FinishedSketchViewportController::setSelectGestureController(SelectOtherAndGestureController* ctrl)
{
    m_selectGesture = ctrl;
}

bool FinishedSketchViewportController::eventFilter(QObject* watched, QEvent* event)
{
#ifdef TUBECAD_NEW_MODEL
    if (watched != m_deps.vtkWidget || !event || !m_overlay) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Leave) {
        m_overlay->setHoveredSketch(-1);
        return false;
    }

    if (!isIdle3DSelectionMode()) {
        m_pressedSketchId = -1;
        return false;
    }

    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->buttons() != Qt::NoButton) return false;
        int vx = 0, vy = 0; double dpr = 1.0;
        qtToVtkDisplay(me->position().toPoint(), vx, vy, dpr);
        const int hovId = m_overlay->findSketchAtScreenPos(vx, vy, 10.0 * dpr);
        m_overlay->setHoveredSketch(hovId);
        if (hovId >= 0) {
            if (m_deps.referencePlaneVis) m_deps.referencePlaneVis->setHoveredPlane(0);
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && !me->modifiers().testFlag(Qt::AltModifier)) {
            int vx = 0, vy = 0; double dpr = 1.0;
            const QPoint pos = me->position().toPoint();
            qtToVtkDisplay(pos, vx, vy, dpr);
            const int hitId = m_overlay->findSketchAtScreenPos(vx, vy, 10.0 * dpr);
            if (hitId >= 0) {
                m_pressedSketchId = hitId;
                m_pressPos = pos;
                return true;
            }
        }
        m_pressedSketchId = -1;
        return false;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && m_pressedSketchId >= 0) {
            const int targetId = m_pressedSketchId;
            m_pressedSketchId = -1;
            const QPoint delta = me->position().toPoint() - m_pressPos;
            if (std::hypot(delta.x(), delta.y()) <= 6.0) {
                selectSketchEverywhere(targetId);
            }
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonDblClick) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && m_deps.partDocument && m_deps.sketchSession) {
            int vx = 0, vy = 0; double dpr = 1.0;
            qtToVtkDisplay(me->position().toPoint(), vx, vy, dpr);
            const int hitId = m_overlay->findSketchAtScreenPos(vx, vy, 12.0 * dpr);
            if (hitId >= 0) {
                m_pressedSketchId = -1;
                if (auto* sk = m_deps.partDocument->sketch(hitId)) {
                    m_deps.sketchSession->onEditSketch(sk);
                    return true;
                }
            }
        }
    }
#else
    Q_UNUSED(watched);
    Q_UNUSED(event);
#endif
    return false;
}
