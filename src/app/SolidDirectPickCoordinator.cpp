// src/app/SolidDirectPickCoordinator.cpp
#include "SolidDirectPickCoordinator.h"
#include "SolidDirectPickB3Ops.h"
#include "StageB3SolidToolsRegistration.h"

#include "FusionShellController.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/Surface3DCurveOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <QPushButton>
#include <QTimer>
#include <cmath>
#include <limits>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkCommand.h>
#include <vtkNew.h>
#include <vtkRenderer.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/Mirror3DTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>
#include <solid/RibTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>
#include <solid/SweepLoftTools.h>

namespace {

bool pointInPoly2D(const std::vector<Eigen::Vector2d>& poly, double sx, double sy)
{
    if (poly.size() < 3) return false;
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const double x1 = poly[i].x(), y1 = poly[i].y();
        const double x2 = poly[j].x(), y2 = poly[j].y();
        if (((y1 > sy) != (y2 > sy)) && (sx < (x2 - x1) * (sy - y1) / ((y2 - y1) + 1e-12) + x1)) {
            inside = !inside;
        }
    }
    return inside;
}

bool pointInSketchProfile(const TubeCAD::Model::SketchProfile& prof, double sx, double sy)
{
    if (!pointInPoly2D(prof.outerPolygon2D, sx, sy)) return false;
    for (const auto& hole : prof.innerPolygons2D) {
        if (pointInPoly2D(hole, sx, sy)) return false;
    }
    return true;
}

} // namespace
#endif

SolidDirectPickCoordinator::SolidDirectPickCoordinator(
    TubeCAD::Model::PartDocument* partDocument,
    SolidToolController* solidController,
    FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget,
    QObject* parent)
    : QObject(parent)
    , m_partDocument(partDocument)
    , m_solidController(solidController)
    , m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_vtkWidget) {
        m_flipArrowBtn = new QPushButton(QStringLiteral("⇄ Flip"), m_vtkWidget);
        m_flipArrowBtn->setObjectName(QStringLiteral("SolidWorksFlipDirectionPill"));
        m_flipArrowBtn->setCursor(Qt::PointingHandCursor);
        m_flipArrowBtn->setToolTip(tr("Flip feature direction (180°)"));
        m_flipArrowBtn->setStyleSheet(QStringLiteral(
            "QPushButton#SolidWorksFlipDirectionPill {"
            " background: rgba(15, 23, 42, 238); color: #fde68a;"
            " border: 1.5px solid #f59e0b; border-radius: 11px;"
            " padding: 3px 9px; font-size: 11px; font-weight: 800; }"
            "QPushButton#SolidWorksFlipDirectionPill:hover {"
            " background: #d97706; color: #ffffff; border-color: #fef08a; }"));
        m_flipArrowBtn->hide();
        connect(m_flipArrowBtn, &QPushButton::clicked, this, &SolidDirectPickCoordinator::onFlipDirectionClicked);

        if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
            vtkNew<vtkCallbackCommand> cb;
            cb->SetClientData(this);
            cb->SetCallback([](vtkObject*, unsigned long, void* clientData, void*) {
                if (auto* self = static_cast<SolidDirectPickCoordinator*>(clientData)) {
                    self->updateFlipArrowButtonPosition();
                }
            });
            m_cameraObserverTag = ren->GetActiveCamera()->AddObserver(vtkCommand::ModifiedEvent, cb);
        }
        m_vtkWidget->installEventFilter(this);
    }

    if (m_solidController && m_solidController->coordinator()) {
        connect(m_solidController->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, &SolidDirectPickCoordinator::onActiveToolChanged);
        connect(m_solidController->coordinator(), &TubeCAD::App::InteractionCoordinator::validationChanged,
                this, [this](const TubeCAD::App::ValidationSummary&) { refreshExtendedPreview(); });
        connect(m_solidController->coordinator(), &TubeCAD::App::InteractionCoordinator::viewportRefreshRequested,
                this, &SolidDirectPickCoordinator::refreshExtendedPreview);
    }
    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        m_fusionShell->floatingCommandCard()->installEventFilter(this);
        connect(m_fusionShell->floatingCommandCard(), &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                this, [this](const QString& key, const QVariant&) {
            if (key == QLatin1String("direction")) {
                if (auto* ext = m_solidController ? dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(m_solidController->activeInteractiveTool()) : nullptr) {
                    if (ext->directionIndex() == 4 && m_partDocument && m_partDocument->bodyRegistry().activeCount() == 0 &&
                        m_tubeController && m_tubeController->session() && !m_tubeController->session()->assembly.members().empty()) {
                        const auto& m = m_tubeController->session()->assembly.members().back();
                        if (!m.activeShape().IsNull()) ext->setExternalUpToBodyShape(m.activeShape(), m.name());
                    }
                }
            }
            refreshExtendedPreview();
        });
    }
    if (m_vtkWidget) {
        connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked,
                this, &SolidDirectPickCoordinator::onViewportRayPicked);
    }
#endif
}

SolidDirectPickCoordinator::~SolidDirectPickCoordinator()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_cameraObserverTag != 0 && m_vtkWidget) {
        if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
            ren->GetActiveCamera()->RemoveObserver(m_cameraObserverTag);
        }
        m_cameraObserverTag = 0;
    }
#endif
    releasePickOverride();
}

void SolidDirectPickCoordinator::releasePickOverride()
{
    if (m_rayOverrideActive && m_vtkWidget) {
        m_vtkWidget->setRawRayPickMode(false);
        m_vtkWidget->setPickingEnabled(m_prevPickingEnabled);
    }
    m_rayOverrideActive = false;
}

void SolidDirectPickCoordinator::setTubeFrameController(TubeFrameController* tubeController)
{
    m_tubeController = tubeController;
}

void SolidDirectPickCoordinator::setViewportOverlays(
    DocumentSketchesOverlay* sketchesOverlay, ReferencePlaneVisualizer* refPlaneVis)
{
    m_docSketchesOverlay = sketchesOverlay;
    m_refPlaneVis = refPlaneVis;
}

void SolidDirectPickCoordinator::setSurface3DCurveOverlay(TubeCAD::AppShell::Surface3DCurveOverlay* overlay)
{
    m_surfaceCurveOverlay = overlay;
}

bool SolidDirectPickCoordinator::tryPickSweep3DCurve(const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_surfaceCurveOverlay || !m_solidController || !m_partDocument) return false;
    auto* sw = dynamic_cast<TubeCAD::App::SweepTool*>(m_solidController->activeInteractiveTool());
    if (!sw) return false;
    int pickedFeatId = -1;
    std::vector<TubeCAD::Model::TopoRef> pickedRefs;
    if (!m_surfaceCurveOverlay->pickNearestCurve(rayO, unitD, 12.0, pickedFeatId, &pickedRefs) ||
        pickedFeatId <= 0 || pickedRefs.empty()) {
        return false;
    }
    applyFeatureBodySelection(pickedFeatId);
    return true;
#else
    Q_UNUSED(rayO); Q_UNUSED(unitD); return false;
#endif
}

void SolidDirectPickCoordinator::onActiveToolChanged(const QString& commandId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const bool needsRay = (commandId == QLatin1String("part.fillet") ||
                           commandId == QLatin1String("part.chamfer") ||
                           commandId == QLatin1String("part.extrude") ||
                           commandId == QLatin1String("part.cut_extrude") ||
                           commandId == QLatin1String("part.revolve") ||
                           commandId == QLatin1String("part.sweep") ||
                           commandId == QLatin1String("part.loft") ||
                           commandId == QLatin1String("part.rib") ||
                           commandId == QLatin1String("part.shell") ||
                           commandId == QLatin1String("part.offset_face") ||
                           commandId == QLatin1String("part.split_body") ||
                           commandId == QLatin1String("part.combine") ||
                           commandId == QLatin1String("part.mirror_3d") ||
                           commandId == QLatin1String("part.transform_body") ||
                           commandId == QLatin1String("part.pattern_3d"));
    if (needsRay && m_vtkWidget) {
        if (!m_rayOverrideActive) {
            m_prevPickingEnabled = m_vtkWidget->isPickingEnabled();
            m_rayOverrideActive = true;
        }
        m_vtkWidget->setPickingEnabled(true);
        m_vtkWidget->setRawRayPickMode(true);
        QPointer<VTKViewerWidget> vw = m_vtkWidget;
        QTimer::singleShot(0, this, [this, vw]() {
            if (m_rayOverrideActive && vw) {
                vw->setPickingEnabled(true);
                vw->setRawRayPickMode(true);
            }
        });
    } else {
        releasePickOverride();
    }
    if (commandId.isEmpty()) {
        clearExtendedToolVisuals();
        if (m_flipArrowBtn) {
            m_hasArrowTipWorld = false;
            m_flipArrowBtn->hide();
        }
    } else if ((commandId == QLatin1String("part.sweep") || commandId == QLatin1String("part.loft") ||
                commandId == QLatin1String("part.revolve")) && m_docSketchesOverlay) {
        m_docSketchesOverlay->setVisible(true);
        m_docSketchesOverlay->updateAll();
    }
    refreshExtendedPreview();
#else
    Q_UNUSED(commandId);
#endif
}

void SolidDirectPickCoordinator::applySketchSelection(int sketchId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (sketchId < 0 || !m_solidController || !m_solidController->hasActiveTool() || !m_partDocument) return;
    auto* coord = m_solidController->coordinator();
    auto* active = m_solidController->activeInteractiveTool();
    if (!coord || !active) return;

    if (dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(active) ||
        dynamic_cast<TubeCAD::App::RevolveTool*>(active) ||
        dynamic_cast<TubeCAD::App::RibTool*>(active)) {
        coord->handlePropertyChanged(QStringLiteral("sketchId"), sketchId);
    } else if (dynamic_cast<TubeCAD::App::SweepTool*>(active) ||
               dynamic_cast<TubeCAD::App::LoftTool*>(active)) {
        coord->handleEntityPicked({0U, sketchId, -1, 0.0, 0.0, 0.0, QString()});
    } else {
        return;
    }

    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* card = m_fusionShell->floatingCommandCard();
        if (const auto desc = coord->activeDescriptor(); desc.has_value()) {
            card->bindSchema(*desc, active->propertySchema());
        }
        card->setValidationSummary(active->validate());
        if (const auto* m = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active)) {
            card->setLiveMetric(QStringLiteral("status"), m->liveMetricText(), m->liveMetricSeverity());
        }
    }
    refreshExtendedPreview();
#else
    Q_UNUSED(sketchId);
#endif
}

void SolidDirectPickCoordinator::applyPlaneSelection(int planeId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (planeId == 0 || !m_solidController || !m_solidController->hasActiveTool() || !m_partDocument) return;
    const auto* rp = m_partDocument->referencePlane(planeId);
    if (!rp) return;
    auto* coord = m_solidController->coordinator();
    auto* active = m_solidController->activeInteractiveTool();
    if (!coord || !active) return;

    if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(active)) {
        pat->setCustomMirrorPlane(rp->plane, rp->name);
    } else if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(active)) {
        mir->setMirrorPlane(rp->plane, rp->name);
    } else if (dynamic_cast<TubeCAD::App::SplitBodyTool*>(active)) {
        coord->handlePropertyChanged(QStringLiteral("planeId"), planeId);
    } else {
        return;
    }

    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* card = m_fusionShell->floatingCommandCard();
        if (const auto desc = coord->activeDescriptor(); desc.has_value()) {
            card->bindSchema(*desc, active->propertySchema());
        }
        card->setValidationSummary(active->validate());
        if (const auto* m = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active)) {
            card->setLiveMetric(QStringLiteral("status"), m->liveMetricText(), m->liveMetricSeverity());
        }
    }
    refreshExtendedPreview();
#else
    Q_UNUSED(planeId);
#endif
}

void SolidDirectPickCoordinator::applyFeatureBodySelection(int featureId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (featureId <= 0 || !m_solidController || !m_solidController->hasActiveTool() || !m_partDocument) return;
    if (!m_partDocument->feature(featureId)) return;
    auto* coord = m_solidController->coordinator();
    auto* active = m_solidController->activeInteractiveTool();
    if (!coord || !active) return;

    if (auto* sw = dynamic_cast<TubeCAD::App::SweepTool*>(active)) {
        if (auto* cf = dynamic_cast<TubeCAD::Model::SubD3DCurveFeature*>(m_partDocument->feature(featureId)); cf && cf->isValid()) {
            const auto refs = cf->capturePathEdgeRefs();
            if (!refs.empty()) {
                sw->setPicked3DEdgePath(refs, cf->id());
                if (m_surfaceCurveOverlay) m_surfaceCurveOverlay->setHighlightedCurve(cf->id());
                if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                    auto* card = m_fusionShell->floatingCommandCard();
                    if (const auto desc = coord->activeDescriptor(); desc.has_value()) card->bindSchema(*desc, sw->propertySchema());
                    card->setValidationSummary(sw->validate());
                    card->setLiveMetric(QStringLiteral("status"), sw->liveMetricText(), sw->liveMetricSeverity());
                }
                refreshExtendedPreview();
                emit statusMessage(tr("Sweep 3D path set to '%1' (%2 edge(s))").arg(cf->name()).arg(refs.size()));
                return;
            }
        }
    }

    QString b3Msg;
    if (TubeCAD::AppShell::tryHandleStageB3BodySelected(
            {m_partDocument.data(), m_solidController.data(), m_fusionShell.data(), m_tubeController.data(), m_refPlaneVis.data(), m_vtkWidget.data(), m_lastHoverQtPos},
            featureId, b3Msg)) {
        refreshExtendedPreview();
        if (!b3Msg.isEmpty()) emit statusMessage(b3Msg);
        return;
    }

    coord->handlePropertyChanged(QStringLiteral("targetFeatureId"), featureId);
    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* card = m_fusionShell->floatingCommandCard();
        card->setValidationSummary(active->validate());
        if (const auto* m = dynamic_cast<const TubeCAD::App::ISolidToolMetrics*>(active)) {
            card->setLiveMetric(QStringLiteral("status"), m->liveMetricText(), m->liveMetricSeverity());
        }
    }
    refreshExtendedPreview();
#else
    Q_UNUSED(featureId);
#endif
}

void SolidDirectPickCoordinator::applyTubeMemberSelection(int memberId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (memberId <= 0 || !m_tubeController || !m_tubeController->session()) return;
    const auto* m = m_tubeController->session()->assembly.member(memberId);
    if (!m || m->activeShape().IsNull()) return;
    if (m_solidController && m_solidController->hasActiveTool()) {
        QString b3Msg;
        if (TubeCAD::AppShell::tryHandleStageB3TubeSelected(
                {m_partDocument.data(), m_solidController.data(), m_fusionShell.data(), m_tubeController.data(), m_refPlaneVis.data(), m_vtkWidget.data(), m_lastHoverQtPos},
                memberId, b3Msg)) {
            refreshExtendedPreview();
            if (!b3Msg.isEmpty()) emit statusMessage(b3Msg);
            return;
        }
        if (auto* ext = dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(m_solidController->activeInteractiveTool())) {
            ext->setExternalUpToBodyShape(m->activeShape(), m->name());
            if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                m_fusionShell->floatingCommandCard()->setValidationSummary(ext->validate());
                m_fusionShell->floatingCommandCard()->setLiveMetric(QStringLiteral("status"), ext->liveMetricText(), ext->liveMetricSeverity());
            }
            refreshExtendedPreview();
        }
    }
#else
    Q_UNUSED(memberId);
#endif
}

void SolidDirectPickCoordinator::onViewportRayPicked(
    double ox, double oy, double oz, double dx, double dy, double dz)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_solidController || !m_solidController->hasActiveTool() || !m_partDocument) return;
    const Eigen::Vector3d rayO(ox, oy, oz), rayD(dx, dy, dz);
    if (!rayO.allFinite() || !rayD.allFinite() || rayD.norm() <= 1e-9) return;
    const Eigen::Vector3d unitD = rayD.normalized();

    if (tryHandleExtendedRayPick(rayO, unitD)) return;

    auto* active = m_solidController->activeInteractiveTool();
    if (auto* ext = dynamic_cast<TubeCAD::App::ExtrudeCutTool*>(active)) {
        if (ext->directionIndex() == 4) {
            double bestT = std::numeric_limits<double>::infinity();
            int hitFeatId = -1;
            TopoDS_Shape hitTubeShape;
            QString hitTubeName;
            for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
                if (body.shape.IsNull()) continue;
                double t = 0.0; Eigen::Vector3d hp, hn;
                if (TubeCAD::AppShell::raycastSolidBody(body.shape, rayO, unitD, t, hp, hn) && t < bestT) {
                    bestT = t; hitFeatId = body.sourceFeatureId; hitTubeShape.Nullify();
                }
            }
            if (m_tubeController && m_tubeController->session()) {
                for (const auto& m : m_tubeController->session()->assembly.members()) {
                    if (m.activeShape().IsNull()) continue;
                    double t = 0.0; Eigen::Vector3d hp, hn;
                    if (TubeCAD::AppShell::raycastSolidBody(m.activeShape(), rayO, unitD, t, hp, hn) && t < bestT) {
                        bestT = t; hitFeatId = -1; hitTubeShape = m.activeShape(); hitTubeName = m.name();
                    }
                }
            }
            if (!hitTubeShape.IsNull()) {
                ext->setExternalUpToBodyShape(hitTubeShape, hitTubeName);
                refreshExtendedPreview();
                emit statusMessage(tr("Extrude Up to Body target set to tube '%1'").arg(hitTubeName));
                return;
            }
            if (hitFeatId > 0) {
                applyFeatureBodySelection(hitFeatId);
                emit statusMessage(tr("Extrude Up to Body target updated"));
                return;
            }
        }

        TubeCAD::Model::Sketch* sk = ext->targetSketchId() >= 0
            ? m_partDocument->sketch(ext->targetSketchId())
            : (m_partDocument->sketches().empty() ? nullptr : m_partDocument->sketches().back());
        if (!sk) return;
        const auto& pl = sk->plane();
        const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
        const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
        const double denom = unitD.dot(pn);
        if (std::abs(denom) > 1e-6) {
            const double t = (po - rayO).dot(pn) / denom;
            if (t > 0.0) {
                const Eigen::Vector3d wp = rayO + unitD * t;
                const auto [u, v] = pl.toLocal2D(TubeCAD::Geometry::Point3(wp.x(), wp.y(), wp.z()));
                const auto profiles = sk->closedProfiles();
                for (size_t i = 0; i < profiles.size(); ++i) {
                    if (pointInSketchProfile(profiles[i], u, v)) {
                        ext->toggleSelectedContourIndex(static_cast<int>(i));
                        refreshExtendedPreview();
                        emit statusMessage(tr("Toggled Contour #%1 (%2 selected)")
                            .arg(i + 1).arg(ext->selectedContourIndices().size()));
                        return;
                    }
                }
            }
        }
        return;
    }

    int closestFeatId = -1;
    double closestHitT = std::numeric_limits<double>::infinity();
    Eigen::Vector3d closestP = Eigen::Vector3d::Zero(), closestN = Eigen::Vector3d::UnitZ();
    for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        double hitT = 0.0; Eigen::Vector3d hitP, hitN;
        if (TubeCAD::AppShell::raycastSolidBody(body.shape, rayO, unitD, hitT, hitP, hitN) && hitT < closestHitT) {
            closestHitT = hitT; closestFeatId = body.sourceFeatureId; closestP = hitP; closestN = hitN;
        }
    }
    if (closestFeatId < 0) return;

    if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(active)) {
        pat->setCustomMirrorPlane(
            TubeCAD::Geometry::Plane({closestP.x(), closestP.y(), closestP.z()}, {closestN.x(), closestN.y(), closestN.z()}),
            QStringLiteral("Picked Solid Face"));
        refreshExtendedPreview();
        emit statusMessage(tr("Mirror/Pattern plane set from picked 3D solid face"));
        return;
    }

    if (auto* sh = dynamic_cast<TubeCAD::App::ShellTool*>(active)) {
        if (sh->toggleFaceAtPoint(closestFeatId, closestP, closestN)) {
            if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                auto* card = m_fusionShell->floatingCommandCard();
                TubeCAD::AppShell::syncStageB3CardChips(active, card);
                card->setValidationSummary(sh->validate());
                card->setLiveMetric(QStringLiteral("status"), sh->liveMetricText(), sh->liveMetricSeverity());
            }
            refreshExtendedPreview();
            emit statusMessage(tr("Shell faces to remove: %1 selected").arg(sh->selectedFaceIndices().size()));
        }
        return;
    }

    if (auto* off = dynamic_cast<TubeCAD::App::OffsetFaceTool*>(active)) {
        if (off->pickFaceAtPoint(closestFeatId, closestP, closestN)) {
            if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                auto* card = m_fusionShell->floatingCommandCard();
                TubeCAD::AppShell::syncStageB3CardChips(active, card);
                card->setValidationSummary(off->validate());
                card->setLiveMetric(QStringLiteral("status"), off->liveMetricText(), off->liveMetricSeverity());
            }
            refreshExtendedPreview();
            emit statusMessage(tr("Offset Face selection: %1 face(s)").arg(off->selectedFaceIndices().size()));
        }
        return;
    }
#else
    Q_UNUSED(ox); Q_UNUSED(oy); Q_UNUSED(oz); Q_UNUSED(dx); Q_UNUSED(dy); Q_UNUSED(dz);
#endif
}
