// src/app/SketchRelationPopupController.cpp
// Coordinates In-Context Relation Popup, Onshape-style persistent Add Relation mode & Click-to-Delete Badges.
#include "SketchRelationPopupController.h"

#include "FusionShellController.h"
#include "SketchConstraintController.h"
#include "SketchInContextRelationPopup.h"
#include "SketchRelationBadgeOverlay.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

SketchRelationPopupController::SketchRelationPopupController(
    VTKViewerWidget* vtkWidget,
    FusionShellController* fusionShell,
    SketchInteractorStyle* style,
    SketchVisualizer* visualizer,
    SketchConstraintController* constraintCtrl,
    ActiveSketchProvider sketchProvider,
    QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
    , m_fusionShell(fusionShell)
    , m_style(style)
    , m_visualizer(visualizer)
    , m_constraintCtrl(constraintCtrl)
    , m_sketchProvider(std::move(sketchProvider))
{
    if (m_vtkWidget) {
        m_badgeOverlay = new SketchRelationBadgeOverlay(m_vtkWidget);
        m_popup = new SketchInContextRelationPopup(m_vtkWidget);
        m_vtkWidget->installEventFilter(this);

        connect(m_popup, &SketchInContextRelationPopup::relationTriggered,
                this, &SketchRelationPopupController::onRelationTriggered);
        connect(m_badgeOverlay, &SketchRelationBadgeOverlay::badgeHovered,
                this, &SketchRelationPopupController::onBadgeHovered);
        connect(m_badgeOverlay, &SketchRelationBadgeOverlay::deleteConstraintRequested,
                this, &SketchRelationPopupController::onBadgeDeleteRequested);
    }

    if (m_style) {
        connect(m_style, &SketchInteractorStyle::entitySelected,
                this, &SketchRelationPopupController::onEntitySelectedFromCanvas);
        connect(m_style, &SketchInteractorStyle::toolChanged, this, [this](SketchTool tool) {
            if (tool != SketchTool::None) {
                dismissPopup();
                if (m_addRelationMode) setAddRelationMode(false);
            }
        });
    }
}

void SketchRelationPopupController::applyTheme(bool dark)
{
    if (m_popup) m_popup->applyTheme(dark);
    if (m_badgeOverlay) m_badgeOverlay->applyTheme(dark);
}

void SketchRelationPopupController::setAddRelationMode(bool enabled)
{
    if (m_addRelationMode == enabled) return;
    m_addRelationMode = enabled;
    if (m_style) {
        if (enabled && m_style->GetTool() != SketchTool::None) {
            m_style->SetTool(SketchTool::None);
        }
        m_style->setPersistentMultiSelect(enabled);
    }
    if (!enabled) {
        m_orderedSelection.clear();
        dismissPopup();
    } else {
        emit statusMessage(QStringLiteral("Add Relation: click 1..3 entities sequentially (no Ctrl needed) — Esc to exit"));
    }
    emit addRelationModeChanged(enabled);
}

void SketchRelationPopupController::dismissPopup()
{
    if (m_popup) m_popup->dismiss();
}

void SketchRelationPopupController::refreshBadges()
{
    if (!m_badgeOverlay || !m_vtkWidget) return;
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (!sk || !ren || m_vtkWidget->height() <= 0) {
        m_badgeOverlay->clearBadges();
        return;
    }

    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const int vpH = m_vtkWidget->height();
    const QRect bounds = m_vtkWidget->rect().adjusted(-20, -20, 20, 20);
    m_badgeOverlay->refreshFromSketch(*sk, [sk, ren, dpr, vpH, bounds](double u, double v, QPoint& outQt) -> bool {
        const auto w = sk->plane().toWorld3D(u, v);
        ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
        ren->WorldToDisplay();
        double dp[3] = {0.0, 0.0, 0.0};
        ren->GetDisplayPoint(dp);
        outQt = QPoint(static_cast<int>(std::lround(dp[0] / dpr)),
                       vpH - static_cast<int>(std::lround(dp[1] / dpr)));
        return bounds.contains(outQt);
    });
}

QRect SketchRelationPopupController::activeCommandCardRectInViewport() const
{
    if (!m_fusionShell || !m_vtkWidget) return QRect();
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card || !card->isVisible()) return QRect();
    const QPoint tl = m_vtkWidget->mapFromGlobal(card->mapToGlobal(QPoint(0, 0)));
    return QRect(tl, card->size());
}

void SketchRelationPopupController::onEntitySelectedFromCanvas(int entityId)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !m_visualizer || !m_popup || (m_style && m_style->GetTool() != SketchTool::None)) {
        dismissPopup();
        return;
    }

    const auto& selSet = m_visualizer->selectedEntityIds();
    if (selSet.empty() || entityId < 0) {
        m_orderedSelection.clear();
        dismissPopup();
        return;
    }

    // Preserve exact user click order (important for 3-entity Symmetric axis priority!)
    m_orderedSelection.erase(
        std::remove_if(m_orderedSelection.begin(), m_orderedSelection.end(),
                       [&selSet](int id) { return selSet.find(id) == selSet.end(); }),
        m_orderedSelection.end());
    for (int id : selSet) {
        if (std::find(m_orderedSelection.begin(), m_orderedSelection.end(), id) == m_orderedSelection.end()) {
            m_orderedSelection.push_back(id);
        }
    }
    if (entityId > 0 && selSet.count(entityId) > 0) {
        m_orderedSelection.erase(std::remove(m_orderedSelection.begin(), m_orderedSelection.end(), entityId),
                                 m_orderedSelection.end());
        m_orderedSelection.push_back(entityId);
    }

    const auto options = TubeCAD::Model::SketchRelationOps::evaluateValidRelations(*sk, m_orderedSelection);
    if (options.empty()) {
        dismissPopup();
        return;
    }
    m_popup->showNear(m_lastCursorQt, options, activeCommandCardRectInViewport());
}

void SketchRelationPopupController::onRelationTriggered(TubeCAD::Model::SketchRelationKind kind)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || m_orderedSelection.empty()) return;

    const std::vector<int> ids = m_orderedSelection;
    TubeCAD::Model::RelationApplyResult applyRes;

    if (m_constraintCtrl) {
        m_constraintCtrl->runCustomSketchMutationUndoable(
            QStringLiteral("Add Sketch Relation"),
            [kind, ids, &applyRes](TubeCAD::Model::Sketch& targetSk) -> bool {
                applyRes = TubeCAD::Model::SketchRelationOps::applyRelation(targetSk, kind, ids);
                return applyRes.success;
            });
    } else {
        applyRes = TubeCAD::Model::SketchRelationOps::applyRelation(*sk, kind, ids);
        if (applyRes.success) sk->solve();
    }

    if (m_visualizer) {
        m_visualizer->clearHighlight();
        m_visualizer->updateAll();
        m_visualizer->updateDimensions();
    }
    m_orderedSelection.clear();
    dismissPopup();
    refreshBadges();

    if (!applyRes.message.isEmpty()) emit statusMessage(applyRes.message);
    if (applyRes.success && m_style) emit m_style->sketchModified();
}

void SketchRelationPopupController::onBadgeHovered(int, const std::vector<int>& entityIds)
{
    if (!m_visualizer) return;
    if (entityIds.empty()) m_visualizer->setHoverEntity(-1);
    else m_visualizer->setHoverEntity(entityIds.front());
}

void SketchRelationPopupController::onBadgeDeleteRequested(int constraintId)
{
    if (constraintId <= 0) return;
    bool removed = false;
    if (m_constraintCtrl) {
        removed = m_constraintCtrl->removeConstraintUndoable(constraintId);
    } else if (auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr) {
        removed = sk->removeConstraint(constraintId);
        if (removed) sk->solve();
    }

    if (removed) {
        if (m_visualizer) {
            m_visualizer->setHoverEntity(-1);
            m_visualizer->updateAll();
            m_visualizer->updateDimensions();
        }
        refreshBadges();
        emit statusMessage(QStringLiteral("Deleted constraint #%1 (Ctrl+Z to undo)").arg(constraintId));
        if (m_style) emit m_style->sketchModified();
    }
}

bool SketchRelationPopupController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_vtkWidget && event) {
        if (event->type() == QEvent::MouseMove) {
            const auto* me = static_cast<const QMouseEvent*>(event);
            m_lastCursorQt = me->position().toPoint();
            if (m_popup && m_popup->shouldAutoHideForCursor(m_lastCursorQt, 120)) {
                m_popup->dismiss();
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            const auto* me = static_cast<const QMouseEvent*>(event);
            m_lastCursorQt = me->position().toPoint();
        } else if (event->type() == QEvent::KeyPress) {
            const auto* ke = static_cast<const QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Escape) {
                if (m_popup && m_popup->isVisible()) {
                    dismissPopup();
                    return false;
                }
                if (m_addRelationMode) {
                    setAddRelationMode(false);
                    return true;
                }
            }
        }
    }
    return QObject::eventFilter(watched, event);
}
