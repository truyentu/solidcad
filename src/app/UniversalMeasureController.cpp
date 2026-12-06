// src/app/UniversalMeasureController.cpp
#include "UniversalMeasureController.h"

#include "FusionShellController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "TubeFrameController.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/UniversalMeasureOverlay.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanPrepTools.h>
#include <tube/TubeToolSession.h>
#endif

#include <QClipboard>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <vtkCamera.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

double screenPixelsToWorldMm(VTKViewerWidget* vtk, const Eigen::Vector3d& pt, double px)
{
    if (!vtk || !vtk->getRenderer() || vtk->height() <= 0) return 4.0;
    auto* cam = vtk->getRenderer()->GetActiveCamera();
    if (!cam) return 4.0;
    const double dpr = std::max(0.5, vtk->devicePixelRatioF());
    const double vpH = std::max(1.0, static_cast<double>(vtk->height()) * dpr);
    if (cam->GetParallelProjection()) {
        return std::clamp((2.0 * cam->GetParallelScale() / vpH) * (px * dpr), 0.25, 25.0);
    }
    double cp[3] = {0, 0, 0};
    cam->GetPosition(cp);
    const double dist = (pt - Eigen::Vector3d(cp[0], cp[1], cp[2])).norm();
    const double worldH = 2.0 * dist * std::tan(0.5 * cam->GetViewAngle() * 3.14159265358979323846 / 180.0);
    return std::clamp((worldH / vpH) * (px * dpr), 0.25, 25.0);
}

} // namespace

UniversalMeasureController::UniversalMeasureController(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    if (m_deps.vtkWidget) {
        m_overlay = std::make_unique<UniversalMeasureOverlay>(m_deps.vtkWidget, this);
        connect(m_deps.vtkWidget.data(), &VTKViewerWidget::viewportRayPicked,
                this, &UniversalMeasureController::onViewportRayPicked);
        m_deps.vtkWidget->installEventFilter(this);
    }
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.fusionShell) {
        if (auto* card = m_deps.fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                    this, &UniversalMeasureController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::selectionChipRemoved,
                    this, &UniversalMeasureController::onCardChipRemoved);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested,
                    this, &UniversalMeasureController::onCardCommit);
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested,
                    this, &UniversalMeasureController::onCardCancel);
        }
    }
#endif
}

UniversalMeasureController::~UniversalMeasureController()
{
    restoreTemporaryPicking();
    m_overlay.reset();
}

bool UniversalMeasureController::eventFilter(QObject* watched, QEvent* event)
{
    if (m_active && event && (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            deactivate();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void UniversalMeasureController::activate()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.beforeActivateHook) m_deps.beforeActivateHook();
    if (m_deps.solidController && m_deps.solidController->hasActiveTool()) m_deps.solidController->cancelActiveTool();
    if (m_deps.tubeController && m_deps.tubeController->hasActiveTool()) m_deps.tubeController->cancelActiveTool();
    if (m_deps.scanPrepController && m_deps.scanPrepController->hasActiveTool()) m_deps.scanPrepController->cancelActiveTool();
    if (m_deps.scanDatumController && m_deps.scanDatumController->hasActiveTool()) m_deps.scanDatumController->cancelActiveTool();

    m_active = true;
    m_idleEntities.clear();
    m_pickedEntities.clear();
    m_lastResult = {};
    if (m_overlay) m_overlay->clear();

    if (m_deps.vtkWidget) {
        if (!m_tempPickingActive) {
            m_prevPickingEnabled = m_deps.vtkWidget->isPickingEnabled();
            m_tempPickingActive = true;
        }
        m_deps.vtkWidget->setPickingEnabled(true);
        m_deps.vtkWidget->setRawRayPickMode(true);
    }

    bindCard();
    emit activeChanged(true);
    emit statusMessage(tr("Universal Measure 3D active — click any 1 or 2 B-Rep, Tube, Datum, or STL entities"));
#endif
}

void UniversalMeasureController::deactivate()
{
    if (!m_active) return;
    m_active = false;
    m_pickedEntities.clear();
    m_lastResult = {};
    restoreTemporaryPicking();
    if (m_overlay) m_overlay->clear();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.fusionShell) {
        if (auto* card = m_deps.fusionShell->floatingCommandCard();
            card && card->commandId() == QLatin1String("scan.measure")) {
            m_deps.fusionShell->hideFloatingCommandCard();
        }
    }
#endif
    emit activeChanged(false);
    emit statusMessage(tr("Measure 3D closed"));
}

void UniversalMeasureController::clearSelection()
{
    m_pickedEntities.clear();
    m_lastResult = {};
    if (m_overlay) m_overlay->clear();
    syncCardAndOverlay();
}

void UniversalMeasureController::restoreTemporaryPicking()
{
    if (m_tempPickingActive && m_deps.vtkWidget) {
        m_deps.vtkWidget->setRawRayPickMode(false);
        m_deps.vtkWidget->setPickingEnabled(m_prevPickingEnabled);
    }
    m_tempPickingActive = false;
}

void UniversalMeasureController::bindCard()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.fusionShell || !m_deps.fusionShell->floatingCommandCard()) return;
    TubeCAD::App::CommandDescriptor desc;
    desc.id = QStringLiteral("scan.measure");
    desc.label = QStringLiteral("Measure 3D");
    desc.iconPath = QStringLiteral("measure");

    TubeCAD::App::PropertySchema s;
    s.addField(TubeCAD::App::PickSlotField{
        QStringLiteral("entities"), QStringLiteral("Entities (B-Rep / Tube / STL)"),
        0U, 0, 2, false});
    s.addField(TubeCAD::App::SegmentedToggleField{
        QStringLiteral("distanceMode"), QStringLiteral("Distance Mode"),
        {QStringLiteral("Min Clear"), QStringLiteral("Center-to-Center"), QStringLiteral("Max Extent")},
        static_cast<int>(m_distanceMode)});
    s.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("showDelta"), QStringLiteral("Show ΔX / ΔY / ΔZ 3D Overlay"), m_showDeltaXyz});
    s.addField(TubeCAD::App::CheckboxField{
        QStringLiteral("copyOnOk"), QStringLiteral("Copy Report on OK"), m_copyOnOk});
    s.addField(TubeCAD::App::LiveMetricBanner{
        QStringLiteral("measure_result"), QStringLiteral("Measurement"),
        TubeCAD::App::DiagnosticSeverity::Info,
        m_lastResult.formatCardSummary()});

    auto* card = m_deps.fusionShell->floatingCommandCard();
    card->bindSchema(desc, s);
    card->setValidationSummary(TubeCAD::App::ValidationSummary::ok());
    m_deps.fusionShell->showFloatingCommandCard();
    syncCardAndOverlay();
#endif
}

void UniversalMeasureController::syncCardAndOverlay()
{
    if (m_pickedEntities.size() == 1) {
        m_lastResult = TubeCAD::Model::UniversalMeasureEngine::measureSingle(m_pickedEntities[0]);
    } else if (m_pickedEntities.size() >= 2) {
        m_lastResult = TubeCAD::Model::UniversalMeasureEngine::measurePair(
            m_pickedEntities[0], m_pickedEntities[1], m_distanceMode);
    } else {
        m_lastResult = {};
    }

    if (m_overlay) {
        if (m_lastResult.valid) m_overlay->setMeasurement(m_lastResult, m_showDeltaXyz, false);
        else m_overlay->clear();
    }

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.statusBarV2) {
        m_deps.statusBarV2->setInstantMeasureText(
            m_lastResult.valid ? m_lastResult.formatStatusBarSummary() : QString());
    }
    if (m_deps.fusionShell && m_deps.fusionShell->floatingCommandCard()) {
        auto* card = m_deps.fusionShell->floatingCommandCard();
        if (card->commandId() == QLatin1String("scan.measure")) {
            QStringList chips;
            for (const auto& e : m_pickedEntities) chips.append(e.label);
            card->setPickSlotCount(0, static_cast<int>(chips.size()));
            card->setSelectionChips(0, chips);
            card->setLiveMetric(QStringLiteral("measure_result"), m_lastResult.formatCardSummary(),
                                TubeCAD::App::DiagnosticSeverity::Info);
        }
    }
#endif
    emit measurementUpdated(m_lastResult);
}

void UniversalMeasureController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!m_active) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;
    if (!card || card->commandId() != QLatin1String("scan.measure")) return;
    if (key == QLatin1String("distanceMode")) {
        m_distanceMode = static_cast<TubeCAD::Model::MeasureDistanceMode>(std::clamp(value.toInt(), 0, 2));
        syncCardAndOverlay();
    } else if (key == QLatin1String("showDelta")) {
        m_showDeltaXyz = value.toBool();
        syncCardAndOverlay();
    } else if (key == QLatin1String("copyOnOk")) {
        m_copyOnOk = value.toBool();
    }
#else
    Q_UNUSED(key); Q_UNUSED(value);
#endif
}

void UniversalMeasureController::onCardChipRemoved(int slotIndex, int chipIndex)
{
    if (!m_active || slotIndex != 0 || chipIndex < 0) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;
    if (!card || card->commandId() != QLatin1String("scan.measure")) return;
    if (static_cast<size_t>(chipIndex) < m_pickedEntities.size()) {
        m_pickedEntities.erase(m_pickedEntities.begin() + chipIndex);
        syncCardAndOverlay();
    }
#else
    Q_UNUSED(chipIndex);
#endif
}

void UniversalMeasureController::onCardCommit()
{
    if (!m_active) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;
    if (!card || card->commandId() != QLatin1String("scan.measure")) return;
    if (m_copyOnOk && m_lastResult.valid && QGuiApplication::clipboard()) {
        QGuiApplication::clipboard()->setText(m_lastResult.formatClipboardReport());
        emit statusMessage(tr("Measurement copied to clipboard: %1").arg(m_lastResult.formatStatusBarSummary()));
    }
    deactivate();
#endif
}

void UniversalMeasureController::onCardCancel()
{
    if (!m_active) return;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* card = m_deps.fusionShell ? m_deps.fusionShell->floatingCommandCard() : nullptr;
    if (!card || card->commandId() != QLatin1String("scan.measure")) return;
    deactivate();
#endif
}

std::optional<TubeCAD::Model::MeasureEntity> UniversalMeasureController::raycastUnifiedEntity(
    const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD) const
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    using Engine = TubeCAD::Model::UniversalMeasureEngine;
    double bestFaceT = std::numeric_limits<double>::infinity();
    std::optional<TubeCAD::Model::MeasureEntity> bestFaceEnt;

    double bestEdgeT = std::numeric_limits<double>::infinity();
    double bestEdgePerp = std::numeric_limits<double>::infinity();
    std::optional<TubeCAD::Model::MeasureEntity> bestEdgeEnt;

    auto scanShape = [&](const TopoDS_Shape& shape, int bodyId, int sourceId, int domainKind,
                         const QString& domainTag, const QString& ownerName,
                         const TubeCAD::Model::FeatureShapeHistory* hist) {
        if (shape.IsNull()) return;
        TubeCAD::AppShell::BRepFaceRayHit fHit;
        if (TubeCAD::AppShell::raycastSolidBodyDetailed(shape, rayO, unitD, bodyId, sourceId, domainKind, hist, fHit) &&
            fHit.rayT < bestFaceT) {
            bestFaceT = fHit.rayT;
            const QString lbl = QStringLiteral("%1 · Face #%2").arg(ownerName).arg(fHit.faceIndex + 1);
            bestFaceEnt = Engine::fromFace(fHit.face, domainTag, lbl, fHit.hitPointWorld, sourceId);
        }
        const double maxOcc = std::isfinite(bestFaceT) ? (bestFaceT + 1.0) : 1e9;
        const Eigen::Vector3d refPt = fHit.hit ? fHit.hitPointWorld : (rayO + unitD * 200.0);
        const double snapMm = screenPixelsToWorldMm(m_deps.vtkWidget, refPt, 9.5);
        TubeCAD::AppShell::BRepEdgeOrVertexRayHit evHit;
        if (TubeCAD::AppShell::raycastSolidEdgeOrVertex(
                shape, rayO, unitD, snapMm, maxOcc, bodyId, sourceId, domainKind, hist, true, true, true, evHit) &&
            evHit.hit && evHit.perpDistMm < bestEdgePerp) {
            bestEdgePerp = evHit.perpDistMm;
            bestEdgeT = evHit.rayT;
            if (evHit.kind == TubeCAD::AppShell::BRepEdgeOrVertexRayHit::Kind::Vertex && !evHit.vertex.IsNull()) {
                bestEdgeEnt = Engine::fromVertex(evHit.vertex, domainTag, QStringLiteral("%1 · Vertex").arg(ownerName), sourceId);
            } else if (!evHit.edge.IsNull()) {
                bestEdgeEnt = Engine::fromEdge(evHit.edge, domainTag, QString(), sourceId);
            }
        }
    };

    // 1. PartDocument B-Rep active solid bodies
    if (m_deps.partDocument && (!m_deps.vtkWidget || m_deps.vtkWidget->isFeatureShapeVisible())) {
        for (const auto& body : m_deps.partDocument->bodyRegistry().activeBodies()) {
            const auto* srcF = m_deps.partDocument->feature(body.sourceFeatureId);
            scanShape(body.shape, body.bodyId, body.sourceFeatureId, 0,
                      QStringLiteral("B-Rep"), body.name, srcF ? srcF->shapeHistory() : nullptr);
        }
    }

    // 2. TubeFrameAssembly active tube members
    if (m_deps.tubeController && m_deps.tubeController->session()) {
        const auto hidden = m_deps.tubeController->hiddenMemberIds();
        for (const auto& m : m_deps.tubeController->session()->assembly.members()) {
            if (std::find(hidden.begin(), hidden.end(), m.id) != hidden.end()) continue;
            scanShape(m.activeShape(), m.id, m.id, 1, QStringLiteral("Tube"), m.name(), nullptr);
        }
    }

    // 3. Optional STL Scan BVH (if loaded, visible, and unlocked)
    if (m_deps.scanDatumController && m_deps.scanDatumController->scanSessionState()) {
        const auto st = m_deps.scanDatumController->scanSessionState();
        const bool stlLocked = m_deps.fusionShell && m_deps.fusionShell->viewportHud() &&
                               m_deps.fusionShell->viewportHud()->isStlLocked();
        if (st->hasRawMesh() && st->bvh && !st->bvh->empty() && !stlLocked &&
            (!m_deps.vtkWidget || m_deps.vtkWidget->isMeshVisible())) {
            Eigen::Vector3d rawO, rawD;
            if (st->transform.worldRayToRaw(rayO, unitD, rawO, rawD)) {
                TubeCAD::Scan::QueryFilter filter;
                if (st->cropActive && st->cropBox.valid) filter.cropBox = &st->cropBox;
                if (!st->hiddenTriangleFlags.empty()) filter.hiddenFlags = &st->hiddenTriangleFlags;
                filter.frontFacingOnly = true;
                filter.viewToCameraDir = -rawD;
                TubeCAD::Scan::RayHit hit;
                bool ok = st->bvh->raycast(rawO, rawD, hit, &filter);
                if (!ok) { filter.frontFacingOnly = false; ok = st->bvh->raycast(rawO, rawD, hit, &filter); }
                if (ok) {
                    const Eigen::Vector3d wp = st->transform.rawToWorld(hit.position);
                    const double stlT = (wp - rayO).dot(unitD);
                    if (stlT > 1e-4 && stlT < bestFaceT) {
                        bestFaceT = stlT;
                        const Eigen::Vector3d wn = (st->transform.rawToWorld(hit.position + hit.normal) - wp).normalized();
                        bestFaceEnt = Engine::fromPoint(
                            wp, TubeCAD::Model::MeasureEntityKind::StlPoint, QStringLiteral("STL"),
                            QStringLiteral("STL Mesh Pt (Tri #%1)").arg(hit.triangleIndex), wn, true,
                            static_cast<int>(hit.triangleIndex));
                    }
                }
            }
        }
    }

    if (bestEdgeEnt.has_value() && bestEdgeT <= bestFaceT + 0.5) return bestEdgeEnt;
    if (bestFaceEnt.has_value()) return bestFaceEnt;
    return std::nullopt;
#else
    Q_UNUSED(rayO); Q_UNUSED(unitD);
    return std::nullopt;
#endif
}

void UniversalMeasureController::onViewportRayPicked(
    double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!m_active) return;
    const Eigen::Vector3d rayO(ox, oy, oz), rayD(dx, dy, dz);
    if (!rayO.allFinite() || !rayD.allFinite() || rayD.norm() <= 1e-9) return;
    const auto picked = raycastUnifiedEntity(rayO, rayD.normalized());
    if (!picked.has_value()) {
        emit statusMessage(tr("Measure 3D: click directly on a B-Rep solid, Tube, or STL surface"));
        return;
    }

    if (m_pickedEntities.size() >= 2) m_pickedEntities.clear();
    m_pickedEntities.push_back(*picked);
    syncCardAndOverlay();
    emit statusMessage(m_lastResult.valid ? m_lastResult.formatStatusBarSummary() : picked->label);
}

void UniversalMeasureController::handleIdleEntityPicked(const TubeCAD::Model::MeasureEntity& entity, bool ctrlHeld)
{
    if (m_active || !entity.isValid()) return;
    if (ctrlHeld && !m_idleEntities.empty()) {
        if (m_idleEntities.size() >= 2) m_idleEntities.erase(m_idleEntities.begin());
        m_idleEntities.push_back(entity);
    } else {
        m_idleEntities = {entity};
    }

    TubeCAD::Model::MeasureResult res;
    if (m_idleEntities.size() == 1) {
        res = TubeCAD::Model::UniversalMeasureEngine::measureSingle(m_idleEntities[0]);
        if (m_overlay) m_overlay->clear();
    } else {
        res = TubeCAD::Model::UniversalMeasureEngine::measurePair(
            m_idleEntities[0], m_idleEntities[1], TubeCAD::Model::MeasureDistanceMode::MinClearance);
        if (m_overlay && res.valid) m_overlay->setMeasurement(res, false, true);
    }

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.statusBarV2) {
        m_deps.statusBarV2->setInstantMeasureText(res.valid ? res.formatStatusBarSummary() : QString());
    }
#endif
    m_lastResult = res;
    emit measurementUpdated(res);
}

void UniversalMeasureController::clearIdleMeasure()
{
    if (m_active) return;
    m_idleEntities.clear();
    m_lastResult = {};
    if (m_overlay) m_overlay->clear();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.statusBarV2) m_deps.statusBarV2->setInstantMeasureText(QString());
#endif
    emit measurementUpdated(m_lastResult);
}
