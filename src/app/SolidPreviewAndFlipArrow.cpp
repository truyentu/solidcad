// src/app/SolidPreviewAndFlipArrow.cpp
// INS-SW-03, INS-SW-07 & Wave 1/2: Live 3D preview routing + on-canvas 3D direction vector arrow & clickable Flip pill.
#include "SolidDirectPickCoordinator.h"

#include "FusionShellController.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <algorithm>
#include <cmath>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <vtkRenderer.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TopoDS.hxx>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>
#include <solid/RibTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidToolHelpers.h>

namespace {
Eigen::Vector3d sketchCentroidWorld(const TubeCAD::Model::Sketch* sk)
{
    if (!sk) return Eigen::Vector3d::Zero();
    const auto profiles = sk->closedProfiles();
    if (!profiles.empty() && !profiles.front().outerPolygon2D.empty()) {
        Eigen::Vector2d sum = Eigen::Vector2d::Zero();
        for (const auto& p : profiles.front().outerPolygon2D) sum += p;
        sum /= static_cast<double>(profiles.front().outerPolygon2D.size());
        const auto w = sk->plane().toWorld3D(sum.x(), sum.y());
        return {w.x(), w.y(), w.z()};
    }
    if (!sk->lines().empty() && sk->lines().front()->startPoint() && sk->lines().front()->endPoint()) {
        const auto* l = sk->lines().front();
        const auto w = sk->plane().toWorld3D(
            0.5 * (l->startPoint()->x() + l->endPoint()->x()),
            0.5 * (l->startPoint()->y() + l->endPoint()->y()));
        return {w.x(), w.y(), w.z()};
    }
    const auto o = sk->plane().origin();
    return {o.x(), o.y(), o.z()};
}
} // namespace
#endif

void SolidDirectPickCoordinator::onFlipDirectionClicked()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_solidController || !m_solidController->hasActiveTool()) return;
    auto* coord = m_solidController->coordinator();
    auto* active = m_solidController->activeInteractiveTool();
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!coord || !active) return;

    if (auto* ext = dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(active)) {
        const bool next = !ext->isFlipped();
        coord->handlePropertyChanged(QStringLiteral("flip"), next);
        if (card) card->syncPropertyValue(QStringLiteral("flip"), next);
    } else if (auto* rev = dynamic_cast<TubeCAD::App::RevolveTool*>(active)) {
        const bool next = !rev->isReversed();
        coord->handlePropertyChanged(QStringLiteral("reverse"), next);
        if (card) card->syncPropertyValue(QStringLiteral("reverse"), next);
    } else if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(active);
               fc && fc->isChamferMode() && (fc->chamferType() == 1 || fc->chamferType() == 2)) {
        const bool next = !fc->isFlipSides();
        coord->handlePropertyChanged(QStringLiteral("flipSides"), next);
        if (card) card->syncPropertyValue(QStringLiteral("flipSides"), next);
    } else if (auto* rib = dynamic_cast<TubeCAD::App::RibTool*>(active)) {
        const bool next = !rib->isMaterialFlipped();
        coord->handlePropertyChanged(QStringLiteral("flipMaterial"), next);
        if (card) card->syncPropertyValue(QStringLiteral("flipMaterial"), next);
    } else if (auto* off = dynamic_cast<TubeCAD::App::OffsetFaceTool*>(active)) {
        const double next = -off->offsetMm();
        coord->handlePropertyChanged(QStringLiteral("offsetMm"), next);
        if (card) card->syncPropertyValue(QStringLiteral("offsetMm"), next);
    } else {
        return;
    }

    if (card) {
        card->setValidationSummary(active->validate());
        if (const auto* m = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active)) {
            card->setLiveMetric(QStringLiteral("status"), m->liveMetricText(), m->liveMetricSeverity());
        }
    }
    refreshExtendedPreview();
    emit statusMessage(tr("Reversed feature direction"));
#endif
}

bool SolidDirectPickCoordinator::eventFilter(QObject* watched, QEvent* event)
{
    if (event) {
        if (watched == m_vtkWidget && event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->buttons() == Qt::NoButton) handleExtendedViewportHover(me->position().toPoint());
        } else if ((watched == m_vtkWidget && event->type() == QEvent::Resize) ||
                   (m_fusionShell && watched == m_fusionShell->floatingCommandCard() &&
                    (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
                     event->type() == QEvent::Resize || event->type() == QEvent::Move))) {
            updateFlipArrowButtonPosition();
        }
    }
    return QObject::eventFilter(watched, event);
}

void SolidDirectPickCoordinator::updateFlipArrowButtonPosition()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_flipArrowBtn || !m_vtkWidget) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (!m_hasArrowTipWorld || !ren || m_vtkWidget->height() <= 0 || !m_solidController || !m_solidController->hasActiveTool()) {
        m_flipArrowBtn->hide();
        return;
    }
    ren->SetWorldPoint(m_arrowTipWorld.x(), m_arrowTipWorld.y(), m_arrowTipWorld.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const int sx = static_cast<int>(std::lround(dp[0] / dpr)) + 10;
    const int sy = m_vtkWidget->height() - static_cast<int>(std::lround(dp[1] / dpr)) - 12;
    m_flipArrowBtn->adjustSize();
    const int bw = m_flipArrowBtn->width(), bh = m_flipArrowBtn->height();

    int sLeft = 12, sTop = 58, sRight = m_vtkWidget->width() - 12, sBottom = m_vtkWidget->height() - 14;
    QRect cubeRect, rulerPill, rulerBox;
    for (QObject* ch : m_vtkWidget->children()) {
        auto* w = qobject_cast<QWidget*>(ch);
        if (!w || w == m_flipArrowBtn || w->isHidden()) continue;
        if (qobject_cast<TubeCAD::UI::FloatingCommandCard*>(w)) {
            if (w->geometry().center().x() < m_vtkWidget->width() / 2) {
                sLeft = std::max(sLeft, w->geometry().right() + 14);
            } else {
                sRight = std::min(sRight, w->geometry().left() - 14);
            }
        }
        else if (qobject_cast<TubeCAD::UI::ViewportHudOverlay*>(w) || qobject_cast<TubeCAD::UI::ConfirmationCornerWidget*>(w))
            sTop = std::max(sTop, w->geometry().bottom() + 8);
        else if (qobject_cast<TubeCAD::UI::ViewCubeOverlayWidget*>(w))
            cubeRect = w->geometry().adjusted(-6, -6, 8, 8);
        else if (auto* r = qobject_cast<TubeCAD::UI::Instant3DRulerOverlay*>(w); r && r->isHandleActive()) {
            rulerPill = r->lastPillRect().adjusted(-6, -6, 6, 6);
            rulerBox = r->paintedRulerBounds().adjusted(-4, -4, 4, 4);
        }
    }

    int cx = std::clamp(sx, sLeft, std::max(sLeft, sRight - bw));
    int cy = std::clamp(sy, sTop, std::max(sTop, sBottom - bh));
    auto collides = [&](int x, int y) {
        const QRect cand(x, y, bw, bh);
        return (cubeRect.isValid() && cand.intersects(cubeRect)) ||
               (rulerPill.isValid() && cand.intersects(rulerPill)) ||
               (rulerBox.isValid() && cand.intersects(rulerBox));
    };
    if (collides(cx, cy) && rulerPill.isValid()) {
        const int tryBelowY = std::clamp(std::max(rulerPill.bottom(), rulerBox.bottom()) + 6, sTop, std::max(sTop, sBottom - bh));
        const int tryLeftX = std::clamp(std::min(rulerPill.left(), rulerBox.left()) - bw - 8, sLeft, std::max(sLeft, sRight - bw));
        if (!collides(cx, tryBelowY)) cy = tryBelowY;
        else if (!collides(tryLeftX, cy)) cx = tryLeftX;
        else cy = tryBelowY;
    }
    if (cubeRect.isValid() && QRect(cx, cy, bw, bh).intersects(cubeRect)) {
        if (cubeRect.right() + 8 + bw <= sRight) cx = cubeRect.right() + 8;
        else cy = std::clamp(cubeRect.bottom() + 8, sTop, std::max(sTop, sBottom - bh));
    }
    m_flipArrowBtn->move(cx, cy);
    m_flipArrowBtn->show();
    m_flipArrowBtn->raise();
#endif
}

void SolidDirectPickCoordinator::refreshExtendedPreview()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_solidController) return;
    auto* overlay = m_solidController->featurePreviewOverlay();
    auto* active = m_solidController->activeInteractiveTool();
    if (!overlay || !active) {
        clearExtendedToolVisuals();
        m_hasArrowTipWorld = false;
        if (m_flipArrowBtn) m_flipArrowBtn->hide();
        return;
    }

    // Route through SolidToolController so In-Place body replacement & Generated-faces-only highlight apply!
    m_solidController->refreshLivePreview();
    syncExtendedToolVisuals();

    if (const auto* metrics = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active)) {
        if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
            m_fusionShell->floatingCommandCard()->setLiveMetric(
                QStringLiteral("status"), metrics->liveMetricText(), metrics->liveMetricSeverity());
        }
    }

    bool showArrow = false;
    Eigen::Vector3d arrowOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d arrowDir = Eigen::Vector3d::UnitZ();
    double arrowLen = 28.0;

    if (const auto* ext = dynamic_cast<const TubeCAD::App::ExtrudeCutTool*>(active); ext && m_partDocument) {
        if (const auto* sk = TubeCAD::App::findTargetSketch(m_partDocument.data(), ext->targetSketchId())) {
            const auto n = sk->plane().normal();
            arrowOrigin = sketchCentroidWorld(sk);
            arrowDir = (ext->isFlipped() ? -1.0 : 1.0) * Eigen::Vector3d(n.x(), n.y(), n.z());
            arrowLen = std::clamp(ext->depthMm(), 20.0, 55.0);
            showArrow = true;
        }
    } else if (const auto* rev = dynamic_cast<const TubeCAD::App::RevolveTool*>(active); rev && m_partDocument) {
        Eigen::Vector3d axO, axD;
        if (rev->axisMode() == 3 && rev->customAxis3D(axO, axD)) {
            arrowOrigin = axO;
            arrowDir = (rev->isReversed() ? -1.0 : 1.0) * axD;
            arrowLen = 34.0;
            showArrow = true;
        } else if (const auto* sk = TubeCAD::App::findTargetSketch(m_partDocument.data(), rev->targetSketchId())) {
            const auto n = sk->plane().normal();
            arrowOrigin = sketchCentroidWorld(sk);
            arrowDir = (rev->isReversed() ? -1.0 : 1.0) * Eigen::Vector3d(n.x(), n.y(), n.z());
            arrowLen = 24.0;
            showArrow = true;
        }
    } else if (const auto* fc = dynamic_cast<const TubeCAD::App::FilletChamferTool*>(active);
               fc && fc->isChamferMode() && (fc->chamferType() == 1 || fc->chamferType() == 2) &&
               !fc->selectedEdgeRefs().empty() && m_partDocument) {
        const auto& r = fc->selectedEdgeRefs().front();
        arrowOrigin = {r.centroid[0], r.centroid[1], r.centroid[2]};
        arrowDir = (fc->isFlipSides() ? -1.0 : 1.0) * Eigen::Vector3d::UnitZ();
        if (const auto* target = TubeCAD::App::findTargetActiveFeature(m_partDocument.data(), fc->targetFeatureId());
            target && target->hasShape()) {
            const auto res = TubeCAD::Model::SolidEdgeSelector::resolveEdge(r, target->shape(), target->shapeHistory());
            if (res.isValid()) {
                Eigen::Vector3d mid, setbackDir;
                if (TubeCAD::Model::ChamferFeature::computeSetbackArrow(
                        target->shape(), TopoDS::Edge(res.shape), fc->isFlipSides(), mid, setbackDir)) {
                    arrowOrigin = mid;
                    arrowDir = setbackDir;
                }
            }
        }
        arrowLen = std::clamp(fc->sizeMm() * 4.0, 16.0, 32.0);
        showArrow = true;
    } else if (const auto* rib = dynamic_cast<const TubeCAD::App::RibTool*>(active); rib) {
        if (const auto* sk = rib->targetRibSketch()) {
            const auto y = sk->plane().yAxis();
            arrowOrigin = sketchCentroidWorld(sk);
            arrowDir = (rib->isMaterialFlipped() ? 1.0 : -1.0) * Eigen::Vector3d(y.x(), y.y(), y.z());
            arrowLen = 22.0;
            showArrow = true;
        }
    } else if (const auto* off = dynamic_cast<const TubeCAD::App::OffsetFaceTool*>(active); off && m_partDocument) {
        Eigen::Vector3d faceAnchor, faceNormal;
        if (off->primaryFaceAnchorAndNormal(faceAnchor, faceNormal)) {
            arrowOrigin = faceAnchor;
            arrowDir = (off->offsetMm() >= 0.0 ? 1.0 : -1.0) * faceNormal;
            arrowLen = std::clamp(std::abs(off->offsetMm()) * 2.0, 18.0, 45.0);
            showArrow = true;
        } else if (const auto* target = TubeCAD::App::findTargetActiveFeature(m_partDocument.data(), off->targetBodyId())) {
            Bnd_Box bbox; BRepBndLib::Add(target->shape(), bbox);
            if (!bbox.IsVoid()) {
                double x0, y0, z0, x1, y1, z1; bbox.Get(x0, y0, z0, x1, y1, z1);
                arrowOrigin = {0.5 * (x0 + x1), 0.5 * (y0 + y1), z1};
                arrowDir = (off->offsetMm() >= 0.0 ? 1.0 : -1.0) * Eigen::Vector3d::UnitZ();
                arrowLen = std::clamp(std::abs(off->offsetMm()), 18.0, 45.0);
                showArrow = true;
            }
        }
    }

    overlay->setDirectionArrow(showArrow, arrowOrigin, arrowDir, arrowLen);
    m_hasArrowTipWorld = showArrow;
    if (showArrow && arrowDir.norm() > 1e-6) {
        m_arrowTipWorld = arrowOrigin + arrowDir.normalized() * arrowLen;
    }
    updateFlipArrowButtonPosition();
#endif
}
