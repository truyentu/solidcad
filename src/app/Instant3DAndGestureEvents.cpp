// src/app/Instant3DAndGestureEvents.cpp
// Implements Multi-Axis SOLIDWORKS Instant3D Live Ruler (Dual Handles, Flip-Through-Zero, Side-Face Push/Pull,
// Sketch-to-Extrude, Sharp-Edge Fillet/Chamfer, Direct Keyboard Quick-Edit), QUndoCommand commit & RMB Gestures.
#include "SelectOtherAndGestureController.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>
#include <solid/SolidModifyTools.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <vtkCamera.h>
#include <vtkRenderer.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QUndoStack>

#include <algorithm>
#include <cmath>

namespace {

Eigen::Vector3d sketchAnchor3D(const TubeCAD::Model::Sketch& sk)
{
    const auto& pl = sk.plane();
    const auto profs = sk.closedProfiles();
    if (!profs.empty() && !profs.front().outerPolygon2D.empty()) {
        Eigen::Vector2d c = Eigen::Vector2d::Zero();
        for (const auto& pt : profs.front().outerPolygon2D) c += pt;
        c /= static_cast<double>(profs.front().outerPolygon2D.size());
        const auto w = pl.toWorld3D(c.x(), c.y());
        return Eigen::Vector3d(w.x(), w.y(), w.z());
    }
    return Eigen::Vector3d(pl.origin().x(), pl.origin().y(), pl.origin().z());
}

bool isTransientPreviewKind(TubeCAD::AppShell::Instant3DTargetKind kind)
{
    using K = TubeCAD::AppShell::Instant3DTargetKind;
    return kind == K::SideFacePushPull || kind == K::SketchToExtrude ||
           kind == K::SharpEdgeFillet || kind == K::SharpEdgeChamferSym ||
           kind == K::SharpEdgeChamferD1 || kind == K::SharpEdgeChamferD2;
}

bool isSharpEdgeKind(TubeCAD::AppShell::Instant3DTargetKind kind)
{
    using K = TubeCAD::AppShell::Instant3DTargetKind;
    return kind == K::SharpEdgeFillet || kind == K::SharpEdgeChamferSym ||
           kind == K::SharpEdgeChamferD1 || kind == K::SharpEdgeChamferD2;
}

} // namespace

void SelectOtherAndGestureController::syncFullDocumentTreeViews()
{
    if (m_solidController) m_solidController->forceRefreshViews();
}

void SelectOtherAndGestureController::refreshInstant3DHandle()
{
    if (!m_instant3DOverlay || !m_vtkWidget) return;
    if (!m_instant3DEnabled ||
        (m_sketchSession && (m_sketchSession->currentSketch() != nullptr || m_sketchSession->isPendingPlaneSelection()))) {
        m_instant3DOverlay->clearHandle();
        if (m_transientPreviewOverlay && !m_draggingInstant3D) m_transientPreviewOverlay->clear();
        return;
    }

    using namespace TubeCAD::AppShell;
    Instant3DResolvedHandles handles;
    const bool cardVisible = m_fusionShell && m_fusionShell->floatingCommandCard() &&
                             m_fusionShell->floatingCommandCard()->isVisible();

    if (m_draggingInstant3D && isTransientPreviewKind(m_dragStartSpec.kind)) {
        Instant3DHandleSpec liveSpec = m_dragStartSpec;
        liveSpec.currentValue = m_lastDraggedSnappedVal;
        liveSpec.displaySpanMm = (m_lastDraggedSnappedVal < 0.0 ? -1.0 : 1.0) *
                                 std::max(14.0, std::abs(m_lastDraggedSnappedVal));
        handles.primary = liveSpec;
    } else if (m_solidController && m_solidController->hasActiveTool()) {
        auto* active = m_solidController->activeInteractiveTool();
        if (const auto* ext = dynamic_cast<const TubeCAD::App::ExtrudeCutTool*>(active);
            ext && ext->isReadyToPreview() && ext->directionIndex() <= 2) {
            TubeCAD::Model::Sketch* sk = (m_partDocument && ext->targetSketchId() >= 0)
                ? m_partDocument->sketch(ext->targetSketchId())
                : ((m_partDocument && !m_partDocument->sketches().empty()) ? m_partDocument->sketches().back() : nullptr);
            if (sk) {
                const auto& pl = sk->plane();
                const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
                const Eigen::Vector3d effDir = ext->isFlipped() ? -skNorm : skNorm;
                handles.primary = {Instant3DTargetKind::ExtrudeDepth1, -1, sk->id(), -1, sketchAnchor3D(*sk),
                                   effDir, ext->depthMm(), std::max(12.0, ext->depthMm()),
                                   ext->isFlipped(), ext->descriptor().label, QStringLiteral("mm")};
            }
        } else if (const auto* off = dynamic_cast<const TubeCAD::App::OffsetFaceTool*>(active); off && m_partDocument) {
            auto* tgt = m_partDocument->feature(off->targetBodyId());
            if (!tgt && !m_partDocument->bodyRegistry().activeBodies().empty())
                tgt = m_partDocument->feature(m_partDocument->bodyRegistry().activeBodies().back().sourceFeatureId);
            if (tgt && tgt->hasShape()) {
                Eigen::Vector3d fc, fn; bool planar = false;
                if (Instant3DManipulatorOps::computeFaceCentroidAndNormal(tgt->shape(), off->selectedFaceIndex(), fc, fn, planar)) {
                    handles.primary = {Instant3DTargetKind::OffsetFaceNormal, tgt->id(), -1, off->selectedFaceIndex(),
                                       fc, fn, off->offsetMm(), std::max(16.0, std::abs(off->offsetMm())),
                                       false, QStringLiteral("Offset"), QStringLiteral("mm")};
                }
            }
        } else if (const auto* fcTool = dynamic_cast<const TubeCAD::App::FilletChamferTool*>(active); fcTool && m_partDocument) {
            auto* tgt = m_partDocument->feature(fcTool->targetFeatureId());
            if (!tgt && !m_partDocument->bodyRegistry().activeBodies().empty())
                tgt = m_partDocument->feature(m_partDocument->bodyRegistry().activeBodies().back().sourceFeatureId);
            if (tgt && tgt->hasShape() && (fcTool->isAllEdges() || !fcTool->selectedEdgeRefs().empty())) {
                Bnd_Box box; BRepBndLib::Add(tgt->shape(), box);
                double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; box.Get(x0, y0, z0, x1, y1, z1);
                const Eigen::Vector3d base = !fcTool->selectedEdgeRefs().empty()
                    ? Eigen::Vector3d(fcTool->selectedEdgeRefs().front().centroid[0],
                                      fcTool->selectedEdgeRefs().front().centroid[1],
                                      fcTool->selectedEdgeRefs().front().centroid[2])
                    : Eigen::Vector3d(x1, y1, z1);
                handles.primary = {fcTool->isChamferMode() ? Instant3DTargetKind::ChamferDistance : Instant3DTargetKind::FilletRadius,
                                   tgt->id(), -1, -1, base, Eigen::Vector3d(1.0, 1.0, 1.0).normalized(),
                                   fcTool->sizeMm(), std::clamp(fcTool->sizeMm() * 4.0, 18.0, 48.0), false,
                                   fcTool->isChamferMode() ? QStringLiteral("Chamfer D1") : QStringLiteral("Fillet R"), QStringLiteral("mm")};
                if (fcTool->isChamferMode() && fcTool->chamferType() == 1) {
                    handles.secondary = {Instant3DTargetKind::ChamferDistance2, tgt->id(), -1, -1,
                                         base, Eigen::Vector3d(-1.0, 1.0, 0.5).normalized(),
                                         fcTool->effectiveSize2Mm(), std::clamp(fcTool->effectiveSize2Mm() * 4.0, 18.0, 48.0),
                                         false, QStringLiteral("Chamfer D2"), QStringLiteral("mm")};
                }
            }
        } else if (const auto* revTool = dynamic_cast<const TubeCAD::App::RevolveTool*>(active);
                   revTool && revTool->isReadyToPreview() && m_partDocument) {
            TubeCAD::Model::Sketch* sk = (revTool->targetSketchId() >= 0)
                ? m_partDocument->sketch(revTool->targetSketchId())
                : (!m_partDocument->sketches().empty() ? m_partDocument->sketches().back() : nullptr);
            if (sk) {
                const auto n = sk->plane().normal().normalized();
                handles.primary = {Instant3DTargetKind::RevolveAngle, -1, sk->id(), -1, sketchAnchor3D(*sk),
                                   Eigen::Vector3d(n.x(), n.y(), n.z()), revTool->angleDeg(), 32.0, false,
                                   QStringLiteral("Revolve"), QStringLiteral("°")};
            }
        }
    } else if (m_historyController && m_historyController->isEditingFeature()) {
        if (m_partDocument && m_historyController->canInstant3DDriveActiveEdit()) {
            auto* cand = m_partDocument->feature(m_historyController->editingFeatureId());
            if (auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(cand); ext && ext->sketch()) {
                const auto& pl = ext->sketch()->plane();
                const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
                const Eigen::Vector3d effDir = m_historyController->editingWorkingFlagB() ? -skNorm : skNorm;
                handles.primary = {Instant3DTargetKind::ExtrudeDepth1, ext->id(), -1, -1, sketchAnchor3D(*ext->sketch()),
                                   effDir, m_historyController->editingWorkingV1(),
                                   std::max(12.0, std::abs(m_historyController->editingWorkingV1())),
                                   m_historyController->editingWorkingFlagB(), ext->name(), QStringLiteral("mm")};
            } else if (auto* cut = dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(cand); cut && cut->sketch()) {
                const auto& pl = cut->sketch()->plane();
                const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
                const Eigen::Vector3d effDir = m_historyController->editingWorkingFlagB() ? -skNorm : skNorm;
                handles.primary = {Instant3DTargetKind::ExtrudeDepth1, cut->id(), -1, -1, sketchAnchor3D(*cut->sketch()),
                                   effDir, m_historyController->editingWorkingV1(),
                                   std::max(12.0, std::abs(m_historyController->editingWorkingV1())),
                                   m_historyController->editingWorkingFlagB(), cut->name(), QStringLiteral("mm")};
            } else if (auto* off = dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(cand);
                       off && off->targetBody() && off->targetBody()->hasShape()) {
                Eigen::Vector3d fc, fn; bool planar = false;
                if (Instant3DManipulatorOps::computeFaceCentroidAndNormal(off->targetBody()->shape(), off->faceIndex(), fc, fn, planar)) {
                    const double workOff = m_historyController->editingWorkingV1();
                    handles.primary = {Instant3DTargetKind::OffsetFaceNormal, off->id(), -1, off->faceIndex(),
                                       fc + fn * workOff, fn, workOff, std::max(16.0, std::abs(workOff)),
                                       false, off->name(), QStringLiteral("mm")};
                }
            }
        }
    } else if (cardVisible) {
        m_instant3DOverlay->clearHandle();
        return;
    } else if (m_partDocument) {
        handles = Instant3DManipulatorOps::resolveIdleHandles(
            m_partDocument, m_selectedFeatureId, m_selectedSketchId, m_selectedFaceCtx, m_selectedEdgeCtx);
    }

    m_resolvedHandles = handles;
    if (!handles.hasPrimary()) { m_instant3DOverlay->clearHandle(); return; }

    Eigen::Vector3d camPos(0.0, 0.0, 400.0);
    if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
        double cp[3] = {0.0, 0.0, 400.0}; ren->GetActiveCamera()->GetPosition(cp);
        camPos = Eigen::Vector3d(cp[0], cp[1], cp[2]);
    }
    auto projFn = [this](const Eigen::Vector3d& wp, QPointF& outScreen) { return worldPointToScreenPosF(wp, outScreen); };
    const auto priProj = Instant3DManipulatorOps::projectHandleAxisToScreen(handles.primary, camPos, projFn);
    if (!priProj.valid) { m_instant3DOverlay->clearHandle(); return; }
    if (!m_draggingInstant3D) m_pixelsPerMm = priProj.pixelsPerMm;

    m_instant3DOverlay->setHandleState(
        priProj.basePx, priProj.tipPx, handles.primary.currentValue, handles.primary.label,
        m_draggingInstant3D && !m_draggingSecondary, handles.primary.unitSuffix);

    if (handles.hasSecondary()) {
        const auto secProj = Instant3DManipulatorOps::projectHandleAxisToScreen(handles.secondary, camPos, projFn);
        if (secProj.valid) {
            m_instant3DOverlay->setSecondaryHandleState(
                secProj.basePx, secProj.tipPx, handles.secondary.currentValue, handles.secondary.label,
                m_draggingInstant3D && m_draggingSecondary, handles.secondary.unitSuffix);
        } else m_instant3DOverlay->clearSecondaryHandle();
    } else m_instant3DOverlay->clearSecondaryHandle();

    if (m_selectOtherPopup && m_selectOtherPopup->isVisible()) m_selectOtherPopup->raise();
}

void SelectOtherAndGestureController::applyInstant3DValue(double snappedVal)
{
    m_lastDraggedSnappedVal = snappedVal;

    if (m_solidController && m_solidController->hasActiveTool() && m_solidController->coordinator()) {
        auto* active = m_solidController->activeInteractiveTool();
        auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
        if (dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(active)) {
            const bool newFlip = (snappedVal < 0.0) ? !m_dragStartSpec.startFlipped : m_dragStartSpec.startFlipped;
            const double newDepth = std::max(0.5, std::abs(snappedVal));
            m_solidController->coordinator()->handlePropertyChanged(QStringLiteral("flip"), newFlip);
            m_solidController->coordinator()->handlePropertyChanged(QStringLiteral("depth"), newDepth);
            if (card) { card->syncPropertyValue(QStringLiteral("flip"), newFlip); card->syncPropertyValue(QStringLiteral("depth"), newDepth); }
            refreshInstant3DHandle(); return;
        }
        if (dynamic_cast<TubeCAD::App::OffsetFaceTool*>(active)) {
            m_solidController->coordinator()->handlePropertyChanged(QStringLiteral("offsetMm"), snappedVal);
            if (card) card->syncPropertyValue(QStringLiteral("offsetMm"), snappedVal);
            refreshInstant3DHandle(); return;
        }
        if (dynamic_cast<TubeCAD::App::FilletChamferTool*>(active)) {
            const QString key = (m_dragStartSpec.kind == TubeCAD::AppShell::Instant3DTargetKind::ChamferDistance2)
                ? QStringLiteral("size2") : QStringLiteral("size");
            m_solidController->coordinator()->handlePropertyChanged(key, std::max(0.05, std::abs(snappedVal)));
            if (card) card->syncPropertyValue(key, std::max(0.05, std::abs(snappedVal)));
            refreshInstant3DHandle(); return;
        }
        if (dynamic_cast<TubeCAD::App::RevolveTool*>(active)) {
            m_solidController->coordinator()->handlePropertyChanged(QStringLiteral("angle"), snappedVal);
            if (card) card->syncPropertyValue(QStringLiteral("angle"), snappedVal);
            refreshInstant3DHandle(); return;
        }
    }

    if (m_historyController && m_historyController->canInstant3DDriveActiveEdit()) {
        m_historyController->setExternalEditDepthOrOffset(
            m_dragStartSpec.kind == TubeCAD::AppShell::Instant3DTargetKind::OffsetFaceNormal
                ? snappedVal : std::max(0.5, std::abs(snappedVal)));
        return;
    }

    if (isTransientPreviewKind(m_dragStartSpec.kind)) {
        if (m_transientPreviewOverlay && m_partDocument) {
            bool isCut = false;
            const TopoDS_Shape preview = TubeCAD::AppShell::Instant3DManipulatorOps::buildTransientDragPreview(
                m_partDocument, m_dragStartSpec, snappedVal, isCut);
            if (preview.IsNull()) m_transientPreviewOverlay->clear();
            else m_transientPreviewOverlay->setPreviewShape(preview, isCut, isSharpEdgeKind(m_dragStartSpec.kind));
        }
        refreshInstant3DHandle();
        return;
    }

    TubeCAD::AppShell::Instant3DManipulatorOps::applyLiveInPlaceDrag(
        m_partDocument, m_dragStartSpec, snappedVal,
        [solid = m_solidController]() { if (solid) solid->forceRefreshViews(); });
    refreshInstant3DHandle();
}

void SelectOtherAndGestureController::onQuickEditValueSubmitted(bool isSecondary, double value)
{
    const auto spec = isSecondary ? m_resolvedHandles.secondary : m_resolvedHandles.primary;
    if (spec.kind == TubeCAD::AppShell::Instant3DTargetKind::None) return;
    m_dragStartSpec = spec;
    applyInstant3DValue(value);
    commitInstant3DUndoIfChanged();
    refreshInstant3DHandle();
    emit statusMessage(tr("Instant3D set to %1 %2").arg(value, 0, 'f', 2).arg(spec.unitSuffix));
}

void SelectOtherAndGestureController::cancelActiveInstant3DDrag()
{
    m_draggingInstant3D = false;
    m_draggingSecondary = false;
    if (m_transientPreviewOverlay) m_transientPreviewOverlay->clear();
    if (!isTransientPreviewKind(m_dragStartSpec.kind)) {
        if (m_solidController && m_solidController->hasActiveTool()) applyInstant3DValue(m_dragStartSpec.currentValue);
        else if (m_historyController && m_historyController->canInstant3DDriveActiveEdit())
            m_historyController->setExternalEditDepthOrOffset(m_dragStartSpec.currentValue);
        else {
            TubeCAD::AppShell::Instant3DManipulatorOps::restoreCancelledInPlaceDrag(
                m_partDocument, m_dragStartSpec, [solid = m_solidController]() { if (solid) solid->forceRefreshViews(); });
        }
    }
    refreshInstant3DHandle();
}

void SelectOtherAndGestureController::commitInstant3DUndoIfChanged()
{
    if (m_transientPreviewOverlay) m_transientPreviewOverlay->clear();
    if (!m_partDocument) return;
    if (m_solidController && m_solidController->hasActiveTool()) return;
    if (m_historyController && m_historyController->isEditingFeature()) return;

    const bool createsNewFeature = isTransientPreviewKind(m_dragStartSpec.kind);
    const int resId = TubeCAD::AppShell::Instant3DManipulatorOps::commitDragWithUndo(
        m_partDocument, m_undoStack, m_dragStartSpec, m_lastDraggedSnappedVal,
        [this]() { syncFullDocumentTreeViews(); });

    if (createsNewFeature && resId >= 0) {
        m_selectedFaceCtx.reset();
        m_selectedEdgeCtx.reset();
        m_selectedSketchId = -1;
        m_selectedFeatureId = resId;
        emit instant3DCreatedFeature(resId);
    }
}

bool SelectOtherAndGestureController::eventFilter(QObject* watched, QEvent* event)
{
    if (!event) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::MouseButtonPress && m_selectOtherPopup && m_selectOtherPopup->isVisible()) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (!m_selectOtherPopup->rect().contains(m_selectOtherPopup->mapFromGlobal(me->globalPosition().toPoint())))
            m_selectOtherPopup->hide();
    }
    if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (m_selectOtherPopup && m_selectOtherPopup->isVisible()) {
                if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
                m_selectOtherPopup->hide();
                if (m_vtkWidget) m_vtkWidget->setFocus();
                return true;
            }
            if (m_gestureActive && m_gestureWheel) {
                if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
                m_gestureActive = m_stickyGesture = m_rmbPressed = false;
                m_gestureWheel->hide();
                emit statusMessage(tr("Mouse Gesture cancelled (Esc)"));
                return true;
            }
            if (m_draggingInstant3D) {
                if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
                const double prevVal = m_dragStartSpec.currentValue;
                cancelActiveInstant3DDrag();
                emit statusMessage(tr("Instant3D drag cancelled — restored %1").arg(prevVal, 0, 'f', 1));
                return true;
            }
        }

        // Direct Keyboard Numeric Quick-Edit: typing 0..9 or '-' while Instant3D ruler is active opens inline box!
        if (event->type() == QEvent::KeyPress && m_instant3DOverlay && m_instant3DOverlay->isHandleActive() &&
            !m_instant3DOverlay->isInlineEditing() && !m_draggingInstant3D &&
            (ke->modifiers() == Qt::NoModifier || ke->modifiers() == Qt::KeypadModifier)) {
            QWidget* fw = QApplication::focusWidget();
            const bool typingInField = qobject_cast<QLineEdit*>(fw) || qobject_cast<QAbstractSpinBox*>(fw);
            const QString txt = ke->text();
            if (!typingInField && txt.size() == 1 && (txt[0].isDigit() || txt[0] == QLatin1Char('-'))) {
                m_instant3DOverlay->beginInlineEdit(false, txt);
                return true;
            }
        }
    }

    if (m_fusionShell && watched == m_fusionShell->floatingCommandCard() &&
        (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
         event->type() == QEvent::Resize || event->type() == QEvent::Move)) {
        refreshInstant3DHandle();
        return QObject::eventFilter(watched, event);
    }
    if (watched != m_vtkWidget) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Resize) {
        refreshInstant3DHandle();
    } else if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        m_lastMousePos = me->position().toPoint();

        if (m_stickyGesture && m_gestureActive && m_gestureWheel) {
            m_stickyGesture = m_gestureActive = false;
            m_gestureWheel->updateCursorPos(m_lastMousePos);
            const QString cmd = (me->button() == Qt::LeftButton) ? m_gestureWheel->finishGesture() : QString();
            m_gestureWheel->hide();
            if (!cmd.isEmpty()) { emit gestureCommandDispatched(cmd); emit statusMessage(tr("Mouse Gesture triggered '%1'").arg(cmd)); }
            else emit statusMessage(tr("Mouse Gesture canceled"));
            return true;
        }

        if (me->button() == Qt::LeftButton && (me->modifiers() & Qt::AltModifier)) {
            triggerSelectOtherAtPos(m_lastMousePos);
            return true;
        }
        if (me->button() == Qt::LeftButton &&
            (!m_sketchSession || !m_sketchSession->isPendingPlaneSelection()) && m_instant3DOverlay) {
            bool pillSec = false;
            const bool onPill = m_instant3DOverlay->hitTestPillOnly(m_lastMousePos, &pillSec);
            const bool hitPri = m_instant3DOverlay->hitTestHandle(m_lastMousePos, 24);
            const bool hitSec = !hitPri && m_instant3DOverlay->hitTestSecondaryHandle(m_lastMousePos, 24);
            if ((hitPri && m_resolvedHandles.hasPrimary()) || (hitSec && m_resolvedHandles.hasSecondary())) {
                m_draggingInstant3D = true;
                m_draggingSecondary = onPill ? pillSec : hitSec;
                m_pressedOnPill = onPill;
                m_dragMovedBeyondClick = false;
                m_dragStartSpec = m_draggingSecondary ? m_resolvedHandles.secondary : m_resolvedHandles.primary;
                m_lastDraggedSnappedVal = m_dragStartSpec.currentValue;
                m_dragStartMousePx = m_lastMousePos;

                Eigen::Vector3d camPos(0.0, 0.0, 400.0);
                if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
                    double cp[3] = {0.0, 0.0, 400.0}; ren->GetActiveCamera()->GetPosition(cp);
                    camPos = Eigen::Vector3d(cp[0], cp[1], cp[2]);
                }
                const auto startProj = TubeCAD::AppShell::Instant3DManipulatorOps::projectHandleAxisToScreen(
                    m_dragStartSpec, camPos,
                    [this](const Eigen::Vector3d& wp, QPointF& outScreen) { return worldPointToScreenPosF(wp, outScreen); });
                if (startProj.valid) { m_dragUnitScreenDir = startProj.unitScreenDir; m_pixelsPerMm = startProj.pixelsPerMm; }
                refreshInstant3DHandle();
                return true;
            }
        }
        if (me->button() == Qt::RightButton && me->modifiers() == Qt::NoModifier) {
            m_rmbPressed = true; m_gestureActive = false; m_rmbPressPos = m_lastMousePos;
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        m_lastMousePos = me->position().toPoint();

        if (m_draggingInstant3D && m_instant3DOverlay) {
            const QPointF deltaPx(m_lastMousePos - m_dragStartMousePx);
            if (std::hypot(deltaPx.x(), deltaPx.y()) > 4.0) m_dragMovedBeyondClick = true;
            if (!m_dragMovedBeyondClick && m_pressedOnPill) return true;
            const double scalePerUnit = (m_dragStartSpec.unitSuffix == QStringLiteral("°")) ? 2.2 : std::max(0.4, m_pixelsPerMm);
            const double rawDelta = (deltaPx.x() * m_dragUnitScreenDir.x() + deltaPx.y() * m_dragUnitScreenDir.y()) / scalePerUnit;
            const double snapped = TubeCAD::AppShell::Instant3DManipulatorOps::snapDraggedValue(
                m_dragStartSpec, rawDelta, (me->modifiers() & Qt::ShiftModifier) != 0);
            applyInstant3DValue(snapped);
            return true;
        }

        if (m_stickyGesture && m_gestureActive && m_gestureWheel) { m_gestureWheel->updateCursorPos(m_lastMousePos); return true; }
        if (m_rmbPressed && (me->buttons() & Qt::RightButton)) {
            if (!m_gestureActive && std::hypot(m_lastMousePos.x() - m_rmbPressPos.x(), m_lastMousePos.y() - m_rmbPressPos.y()) >= 14.0 && m_gestureWheel) {
                m_gestureActive = true;
                m_gestureWheel->openWheel(m_rmbPressPos, m_sketchSession && (m_sketchSession->currentSketch() != nullptr));
            }
            if (m_gestureActive && m_gestureWheel) { m_gestureWheel->updateCursorPos(m_lastMousePos); return true; }
        } else m_rmbPressed = false;
    } else if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && m_draggingInstant3D) {
            const bool openEdit = m_pressedOnPill && !m_dragMovedBeyondClick;
            const bool editSec = m_draggingSecondary;
            m_draggingInstant3D = m_draggingSecondary = m_pressedOnPill = false;
            if (openEdit && m_instant3DOverlay) {
                refreshInstant3DHandle();
                m_instant3DOverlay->beginInlineEdit(editSec);
                emit statusMessage(tr("Instant3D Quick-Edit: type exact value (Tab = switch D1/D2, Enter = apply, Esc = cancel)"));
                return true;
            }
            commitInstant3DUndoIfChanged();
            refreshInstant3DHandle();
            emit statusMessage(tr("Instant3D updated to %1 %2")
                .arg(m_lastDraggedSnappedVal, 0, 'f', 1).arg(m_dragStartSpec.unitSuffix));
            return true;
        }
        if (me->button() == Qt::RightButton) {
            m_rmbPressed = false;
            if (m_gestureActive && m_gestureWheel) {
                m_gestureActive = false;
                m_gestureWheel->updateCursorPos(me->position().toPoint());
                const QString cmd = m_gestureWheel->finishGesture();
                if (!cmd.isEmpty()) { emit gestureCommandDispatched(cmd); emit statusMessage(tr("Mouse Gesture triggered '%1'").arg(cmd)); }
                else emit statusMessage(tr("Mouse Gesture canceled inside center hub"));
                return true;
            }
        }
    }
    return QObject::eventFilter(watched, event);
}
