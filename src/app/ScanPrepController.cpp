/**
 * @file ScanPrepController.cpp
 * @brief Wires ScanPrep tools, background ScanBvh builder, filtered VTK display LOD, and HUD controls
 */

#include "ScanPrepController.h"

#include "FusionShellController.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QMetaType>
#include <QThread>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrepOps.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanDatumTools.h>
#include <scan/ScanPrepTools.h>

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkIdTypeArray.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkSmartPointer.h>

namespace {

class BvhBuildWorker : public QThread {
public:
    explicit BvhBuildWorker(std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> mesh)
        : m_mesh(std::move(mesh)) {}
    std::shared_ptr<const TubeCAD::Scan::ScanBvh> takeBvh() noexcept { return std::move(m_bvh); }

protected:
    void run() override
    {
        try {
            if (m_mesh && !m_mesh->empty()) m_bvh = TubeCAD::Scan::ScanBvh::build(m_mesh);
        } catch (...) {
            m_bvh.reset();
        }
    }

private:
    std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> m_mesh;
    std::shared_ptr<const TubeCAD::Scan::ScanBvh> m_bvh;
};

vtkSmartPointer<vtkPolyData> buildTransformedPolyData(
    const TubeCAD::Scan::DisplayLodMesh& lod, const TubeCAD::Scan::ScanTransform& xf)
{
    const size_t numPts = static_cast<size_t>(lod.vertexCount());
    const size_t numTris = static_cast<size_t>(lod.lodTriangleCount);
    if (numPts == 0 || numTris == 0) return nullptr;

    vtkNew<vtkFloatArray> coords;
    coords->SetNumberOfComponents(3);
    coords->SetNumberOfTuples(static_cast<vtkIdType>(numPts));
    float* dst = coords->GetPointer(0);
    const float* src = lod.vertices.data();
    if (xf.isIdentity()) { std::copy(src, src + lod.vertices.size(), dst); }
    else {
        for (size_t i = 0; i < numPts; ++i) {
            const Eigen::Vector3d w = xf.rawToWorld({double(src[i * 3]), double(src[i * 3 + 1]), double(src[i * 3 + 2])});
            dst[i * 3] = static_cast<float>(w.x()); dst[i * 3 + 1] = static_cast<float>(w.y()); dst[i * 3 + 2] = static_cast<float>(w.z());
        }
    }
    vtkNew<vtkPoints> points; points->SetData(coords);
    vtkNew<vtkIdTypeArray> offsets; offsets->SetNumberOfValues(static_cast<vtkIdType>(numTris + 1));
    vtkIdType* offPtr = offsets->GetPointer(0);
    for (size_t i = 0; i <= numTris; ++i) offPtr[i] = static_cast<vtkIdType>(i * 3ULL);
    vtkNew<vtkIdTypeArray> connectivity; connectivity->SetNumberOfValues(static_cast<vtkIdType>(numTris * 3ULL));
    vtkIdType* connPtr = connectivity->GetPointer(0);
    const uint32_t* idxSrc = lod.indices.data();
    for (size_t i = 0; i < numTris * 3ULL; ++i) connPtr[i] = static_cast<vtkIdType>(idxSrc[i]);
    vtkNew<vtkCellArray> polys; polys->SetData(offsets, connectivity);
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points); poly->SetPolys(polys);
    return poly;
}

bool transformsEqual(const TubeCAD::Scan::ScanTransform& a, const TubeCAD::Scan::ScanTransform& b)
{
    return std::abs(a.scale - b.scale) <= 1e-12 &&
           (a.alignmentMatrix - b.alignmentMatrix).cwiseAbs().maxCoeff() <= 1e-12;
}

} // namespace

ScanPrepController::ScanPrepController(
    TubeCAD::Model::PartDocument* partDocument, FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget, StlLoader* stlLoader,
    ReferencePlaneVisualizer* referencePlaneVisualizer, QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_partDocument(partDocument), m_fusionShell(fusionShell), m_vtkWidget(vtkWidget)
    , m_stlLoader(stlLoader), m_referencePlaneVisualizer(referencePlaneVisualizer), m_undoStack(undoStack)
{
    m_state = std::make_shared<TubeCAD::App::ScanSessionState>();
    m_state->partDocument = m_partDocument;
    QPointer<ScanPrepController> self(this);
    m_state->onDisplayChanged = [self]() { if (self) self->rebuildDisplayMesh(); };
    m_state->onReferencePlaneCreated = [self](const QString& name, const TubeCAD::Geometry::Plane&) {
        if (!self) return;
        self->refreshReferencePlanes(true);
        emit self->statusMessage(tr("Reference plane created: %1").arg(name));
    };
    m_state->onReferencePlanesChanged = [self]() { if (self) self->refreshReferencePlanes(false); };

    registerScanTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(m_registry, m_undoStack.data(), this);
    wireSignals();
}

ScanPrepController::~ScanPrepController()
{
    ++m_bvhGeneration;
    restoreTemporaryPicking();
    if (m_state) { m_state->onDisplayChanged = nullptr; m_state->onReferencePlaneCreated = nullptr; m_state->onReferencePlanesChanged = nullptr; m_state->clear(); }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool owns = card->commandId().isEmpty() || m_registry.hasCommand(card->commandId());
            card->disconnect(this);
            if (owns) m_fusionShell->hideFloatingCommandCard();
        }
    }
    if (m_coordinator) { m_coordinator->disconnect(this); m_coordinator.reset(); }
    for (auto& wPtr : m_bvhWorkers) { if (QThread* w = wPtr.data()) { w->disconnect(this); w->wait(); delete w; } }
    m_bvhWorkers.clear(); m_state.reset();
}

bool ScanPrepController::activateTool(const QString& commandId)
{
    if (!m_coordinator) return false;
    if (m_beforeActivateHook) m_beforeActivateHook();
    m_lastDiagnosticMessage.clear();
    return m_coordinator->activateTool(commandId);
}

bool ScanPrepController::hasActiveTool() const { return m_coordinator && m_coordinator->activeTool() != nullptr; }
QString ScanPrepController::activeCommandId() const { return m_coordinator ? m_coordinator->activeCommandId() : QString(); }

void ScanPrepController::cancelActiveTool()
{
    if (!hasActiveTool()) return;
    m_coordinator->handleEscape(); restoreTemporaryPicking(); hideOwnedCard();
    if (m_fusionShell && m_fusionShell->viewportHud() && m_state) m_fusionShell->viewportHud()->setCropBoxEnabled(m_state->cropActive);
    emit statusMessage(tr("Scan tool cancelled"));
}

bool ScanPrepController::commitActiveTool()
{
    if (!hasActiveTool()) return false;
    const auto desc = m_coordinator->activeDescriptor();
    const QString cmdId = desc.has_value() ? desc->id : QString();
    const QString label = desc.has_value() ? desc->label : QStringLiteral("Scan tool");

    if (cmdId == QLatin1String("scan.measure")) {
        QString readout = tr("3D Measure closed");
        if (const auto* m = dynamic_cast<const TubeCAD::App::IScanToolMetrics*>(m_coordinator->activeTool())) {
            readout = tr("3D Measure: %1").arg(m->liveMetricText());
        }
        m_coordinator->handleEscape(); restoreTemporaryPicking(); hideOwnedCard();
        emit statusMessage(readout); return true;
    }

    m_lastDiagnosticMessage.clear();
    if (!m_coordinator->requestCommit()) {
        if (!m_lastDiagnosticMessage.isEmpty()) emit statusMessage(tr("%1: %2").arg(label, m_lastDiagnosticMessage));
        return false;
    }
    restoreTemporaryPicking(); hideOwnedCard();

    if (cmdId == QLatin1String("scan.clean_islands") && m_state)
        emit statusMessage(tr("Clean Islands applied: %L1 islands hidden (%L2 triangles)").arg(m_state->hiddenIslandCount).arg(m_state->hiddenTriangleCount));
    else if (cmdId == QLatin1String("scan.crop_box") && m_state)
        emit statusMessage(m_state->cropActive ? tr("Crop Box applied") : tr("Crop Box disabled — full scan restored"));
    else if (cmdId == QLatin1String("scan.caliper") && m_state)
        emit statusMessage(tr("2-Pt Caliper applied (scale %1x)").arg(m_state->transform.scale, 0, 'f', 4));
    else if (cmdId == QLatin1String("scan.align_321"))
        emit statusMessage(tr("3-2-1 Alignment applied"));
    return true;
}

void ScanPrepController::handleHudCropBoxToggled(bool enabled)
{
    if (!m_state || !m_state->hasRawMesh()) {
        if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setCropBoxEnabled(false);
        emit statusMessage(tr("Import an STL scan first to use Crop Box"));
        return;
    }
    if (enabled) { activateTool(QStringLiteral("scan.crop_box")); return; }
    if (activeCommandId() == QLatin1String("scan.crop_box")) cancelActiveTool();
    if (m_state->cropActive) {
        if (auto cmd = TubeCAD::App::makeClearScanCropCommand(m_state)) {
            if (m_undoStack) m_undoStack->push(cmd.release());
            else cmd->redo();
        }
        emit statusMessage(tr("Crop Box cleared — full scan restored"));
    }
}

void ScanPrepController::clearScanState()
{
    ++m_bvhGeneration;
    if (hasActiveTool()) cancelActiveTool();
    if (m_state) m_state->clear();
    m_lastRenderedTransform.reset();
    m_pendingScanFileName.clear();
    m_scanFileName.clear();
    if (m_referencePlaneVisualizer) m_referencePlaneVisualizer->adaptPlaneSizeToSceneSpan(0.0);
    if (m_fusionShell) {
        if (auto* browser = m_fusionShell->sceneBrowser()) browser->removeItem(QStringLiteral("stl_scan"));
        if (auto* hud = m_fusionShell->viewportHud()) hud->setCropBoxEnabled(false);
    }
}

void ScanPrepController::registerScanTools()
{
    const auto st = m_state;
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::CaliperScaleTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::CropBoxTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::CleanIslandsTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::Align321Tool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SymmetryPlaneTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::Measure3DTool>(st); });
}

void ScanPrepController::wireSignals()
{
    if (m_stlLoader) {
        connect(m_stlLoader.data(), &StlLoader::loadStarted, this, [this](const QString& p) { m_pendingScanFileName = QFileInfo(p).fileName(); });
        connect(m_stlLoader.data(), &StlLoader::loadCompleteEx, this, &ScanPrepController::onStlLoadCompleteEx);
    }
    if (m_vtkWidget) connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked, this, &ScanPrepController::onViewportRayPicked);
    if (m_coordinator) {
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, this, &ScanPrepController::onActiveToolChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged, this, &ScanPrepController::onValidationChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged, this, [this](const QString& p) { if (!p.isEmpty()) emit statusMessage(p); });
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this, &ScanPrepController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, [this]() { if (hasActiveTool()) commitActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, [this]() { if (hasActiveTool()) cancelActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::pickSlotSelected, this, [this](int idx) { if (hasActiveTool() && m_coordinator) m_coordinator->setActivePickSlot(idx); });
        }
    }
}

void ScanPrepController::hideOwnedCard()
{
    if (!m_fusionShell) return;
    if (auto* card = m_fusionShell->floatingCommandCard();
        !card || card->commandId().isEmpty() || m_registry.hasCommand(card->commandId())) {
        m_fusionShell->hideFloatingCommandCard();
    }
}

void ScanPrepController::restoreTemporaryPicking()
{
    if (m_vtkWidget) m_vtkWidget->setRawRayPickMode(false);
    if (m_tempPickingActive && m_vtkWidget) m_vtkWidget->setPickingEnabled(m_pickingBeforeTool);
    m_tempPickingActive = false;
}

TubeCAD::App::PropertyValue ScanPrepController::variantToPropertyValue(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: return value.toInt();
    case QMetaType::Double: case QMetaType::Float: return value.toDouble();
    default: return value.toString();
    }
}

void ScanPrepController::onStlLoadCompleteEx(const StlLoader::LoadResult& result)
{
    if (!m_state || !result.rawMesh || result.rawMesh->empty()) return;
    if (hasActiveTool()) cancelActiveTool();
    if (!m_pendingScanFileName.isEmpty()) m_scanFileName = m_pendingScanFileName;
    m_state->resetForNewMesh(result.rawMesh);
    m_lastRenderedTransform.reset();
    if (m_referencePlaneVisualizer) {
        const auto wb = TubeCAD::App::transformBoundsToWorld(result.rawMesh->bounds(), m_state->transform);
        if (wb.valid) m_referencePlaneVisualizer->adaptPlaneSizeToWorldBounds(wb.min[0], wb.min[1], wb.min[2], wb.max[0], wb.max[1], wb.max[2]);
        if (m_vtkWidget) m_vtkWidget->resetCamera();
    }
    if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setCropBoxEnabled(false);
    startAsyncBvhBuild(result.rawMesh);
}

void ScanPrepController::startAsyncBvhBuild(std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> rawMesh)
{
    if (!rawMesh || rawMesh->empty()) return;
    const uint64_t gen = ++m_bvhGeneration;
    auto* worker = new BvhBuildWorker(std::move(rawMesh));
    m_bvhWorkers.emplace_back(worker);

    QPointer<ScanPrepController> self(this);
    connect(worker, &QThread::finished, this, [self, worker, gen]() {
        auto bvh = worker->takeBvh();
        if (self) self->removeFinishedWorker(worker);
        worker->deleteLater();
        if (!QCoreApplication::instance() || !self || !self->m_state) return;
        if (gen != self->m_bvhGeneration || !bvh || bvh->empty()) return;
        self->m_state->bvh = std::move(bvh);
        emit self->statusMessage(tr("Scan BVH ready: %L1 nodes (%2 ms)")
            .arg(static_cast<qint64>(self->m_state->bvh->nodeCount()))
            .arg(self->m_state->bvh->buildTimeMs(), 0, 'f', 1));
        emit self->scanBvhReady();
        if (self->hasActiveTool()) self->syncCardMetrics();
    });
    worker->start();
}

void ScanPrepController::removeFinishedWorker(QThread* worker)
{
    m_bvhWorkers.erase(std::remove_if(m_bvhWorkers.begin(), m_bvhWorkers.end(),
        [worker](const QPointer<QThread>& p) { return p.isNull() || p.data() == worker; }), m_bvhWorkers.end());
}

void ScanPrepController::onActiveToolChanged(const QString& commandId)
{
    if (!m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card) return;
    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        restoreTemporaryPicking();
        hideOwnedCard();
        return;
    }
    const auto desc = m_coordinator->activeDescriptor();
    auto* tool = m_coordinator->activeTool();
    if (!desc.has_value() || !tool) return;

    const auto schema = tool->propertySchema();
    card->bindSchema(*desc, schema);
    card->setValidationSummary(tool->validate());
    syncCardMetrics();
    m_fusionShell->showFloatingCommandCard();

    if (m_vtkWidget && schema.pickSlotCount() > 0) {
        if (!m_tempPickingActive) { m_pickingBeforeTool = m_vtkWidget->isPickingEnabled(); m_tempPickingActive = true; m_vtkWidget->setPickingEnabled(true); }
        m_vtkWidget->setRawRayPickMode(true);
    } else { restoreTemporaryPicking(); }
}

void ScanPrepController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
{
    m_lastDiagnosticMessage.clear();
    for (const auto& d : summary.diagnostics) {
        if (d.severity == TubeCAD::App::DiagnosticSeverity::Error || m_lastDiagnosticMessage.isEmpty()) m_lastDiagnosticMessage = d.message;
    }
    if (!hasActiveTool() || !m_fusionShell) return;
    if (auto* card = m_fusionShell->floatingCommandCard()) {
        card->setValidationSummary(summary);
        syncCardMetrics();
        if (card->isVisible()) m_fusionShell->showFloatingCommandCard();
    }
}

void ScanPrepController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!hasActiveTool()) return;
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    syncCardMetrics();
}

void ScanPrepController::onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!hasActiveTool() || !m_state || !m_state->hasRawMesh()) return;
    const bool locked = m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->isStlLocked();
    if (locked || (m_vtkWidget && !m_vtkWidget->isMeshVisible())) {
        emit statusMessage(tr("STL scan is locked or hidden — unlock in HUD to pick"));
        return;
    }
    if (!m_state->bvh || m_state->bvh->empty()) {
        emit statusMessage(tr("Scan BVH is still building — wait ~2s for exact raw picking"));
        return;
    }
    Eigen::Vector3d rawOrig, rawDir;
    if (!m_state->transform.worldRayToRaw({ox, oy, oz}, {dx, dy, dz}, rawOrig, rawDir)) return;

    TubeCAD::Scan::QueryFilter filter;
    if (m_state->cropActive && m_state->cropBox.valid) filter.cropBox = &m_state->cropBox;
    if (!m_state->hiddenTriangleFlags.empty()) filter.hiddenFlags = &m_state->hiddenTriangleFlags;
    filter.frontFacingOnly = true;
    filter.viewToCameraDir = -rawDir;

    TubeCAD::Scan::RayHit hit;
    bool hitOk = m_state->bvh->raycast(rawOrig, rawDir, hit, &filter);
    if (!hitOk) {
        filter.frontFacingOnly = false;
        hitOk = m_state->bvh->raycast(rawOrig, rawDir, hit, &filter);
    }
    if (!hitOk) return;

    const Eigen::Vector3d worldPt = m_state->transform.rawToWorld(hit.position);
    m_coordinator->handleEntityPicked({
        TubeCAD::App::kScanMeshSelectionMask, static_cast<int>(hit.triangleIndex), -1,
        worldPt.x(), worldPt.y(), worldPt.z(), QString()
    });
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard(); card && m_coordinator->activeTool()) {
            card->setValidationSummary(m_coordinator->activeTool()->validate());
        }
    }
    syncCardProperties();
    syncCardMetrics();
}

void ScanPrepController::rebuildDisplayMesh()
{
    if (!m_state || !m_state->hasRawMesh() || !m_vtkWidget) return;
    const TubeCAD::Scan::BoundingBox3f* cropPtr = (m_state->cropActive && m_state->cropBox.valid) ? &m_state->cropBox : nullptr;
    const std::vector<uint8_t>* hiddenPtr = m_state->hiddenTriangleFlags.empty() ? nullptr : &m_state->hiddenTriangleFlags;
    const auto lod = TubeCAD::Scan::buildFilteredLod(*m_state->rawMesh, m_state->bvh.get(), cropPtr, hiddenPtr, 400000U);

    if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setCropBoxEnabled(m_state->cropActive);

    const qint64 rawTris = static_cast<qint64>(m_state->rawMesh->triangleCount());
    const qint64 dispTris = static_cast<qint64>(lod.lodTriangleCount);
    if (lod.empty()) {
        m_vtkWidget->clearMesh();
        if (m_state->liveSection.active) {
            m_state->liveSection.polylinesWorld.clear();
            m_state->liveSection.segmentCount = 0;
            m_state->notifyLiveSectionChanged();
        }
        if (m_polygonCountUpdater) m_polygonCountUpdater(0, rawTris, false);
        if (m_fusionShell) {
            if (!m_scanFileName.isEmpty()) m_fusionShell->recordScanLoaded(m_scanFileName, rawTris, 0, true);
            m_fusionShell->setPolygonStatus(QStringLiteral("0 tris (cropped)"));
        }
        emit statusMessage(tr("No scan triangles remain inside active filter"));
        return;
    }

    auto poly = buildTransformedPolyData(lod, m_state->transform);
    if (!poly) return;
    const bool xfChanged = !transformsEqual(m_lastRenderedTransform, m_state->transform);
    m_lastRenderedTransform = m_state->transform;

    const bool hadActor = (m_vtkWidget->meshActor() != nullptr);
    const bool wasVisible = hadActor ? m_vtkWidget->isMeshVisible() : true;
    const bool wasXRay = m_vtkWidget->isXRayMode();
    const double prevOpacity = (hadActor && m_vtkWidget->meshActor()->GetProperty())
        ? m_vtkWidget->meshActor()->GetProperty()->GetOpacity() : 1.0;

    if (wasXRay) {
        m_vtkWidget->setXRayMode(false);
        m_vtkWidget->setMeshData(poly);
        m_vtkWidget->setXRayMode(true);
    } else {
        m_vtkWidget->setMeshData(poly);
        if (hadActor && std::abs(prevOpacity - 1.0) > 1e-3) {
            m_vtkWidget->setMeshOpacity(prevOpacity);
        } else if (m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->stlOpacity() < 0.99) {
            m_vtkWidget->setMeshOpacity(m_fusionShell->viewportHud()->stlOpacity());
        }
    }
    if (hadActor && !wasVisible) m_vtkWidget->setMeshVisible(false);
    if (m_fusionShell && m_fusionShell->viewportHud() && m_vtkWidget->meshActor()) {
        m_vtkWidget->meshActor()->SetPickable(m_fusionShell->viewportHud()->isStlLocked() ? 0 : 1);
    }
    if (m_state->liveSection.active) {
        TubeCAD::App::sliceScanSessionWithPlane(
            *m_state, m_state->liveSection.planeOriginWorld,
            m_state->liveSection.planeNormalWorld, m_state->liveSection.autoClip);
    }
    if (m_referencePlaneVisualizer) {
        const auto wb = TubeCAD::App::transformBoundsToWorld(m_state->rawMesh->bounds(), m_state->transform);
        if (wb.valid) m_referencePlaneVisualizer->adaptPlaneSizeToWorldBounds(wb.min[0], wb.min[1], wb.min[2], wb.max[0], wb.max[1], wb.max[2]);
    }
    if (xfChanged) m_vtkWidget->resetCamera();
    if (m_polygonCountUpdater) m_polygonCountUpdater(dispTris, rawTris, lod.wasDecimated);
    if (m_fusionShell && !m_scanFileName.isEmpty()) m_fusionShell->recordScanLoaded(m_scanFileName, rawTris, dispTris, lod.wasDecimated);
}

void ScanPrepController::refreshReferencePlanes(bool makeVisible)
{
    if (m_referencePlaneVisualizer) { m_referencePlaneVisualizer->updateAll(); if (makeVisible) m_referencePlaneVisualizer->setVisible(true); }
    if (!m_fusionShell || !m_partDocument) return;
    auto* browser = m_fusionShell->sceneBrowser();
    if (!browser) return;
    using Cat = TubeCAD::UI::SceneBrowserPanel::Category;
    auto isPlVis = [doc = m_partDocument.data()](int id) { const auto* r = doc->referencePlane(id); return !r || r->isVisible; };
    browser->clearCategory(Cat::ReferenceDatums);
    browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_xy"), QStringLiteral("XY Plane (Front)"), isPlVis(-1), false);
    browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_xz"), QStringLiteral("XZ Plane (Top)"), isPlVis(-2), false);
    browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_yz"), QStringLiteral("YZ Plane (Right)"), isPlVis(-3), false);
    for (const auto& rp : m_partDocument->referencePlanes()) {
        if (!rp.isDefault) browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_ref_%1").arg(rp.id), rp.name, rp.isVisible, false);
    }
}

void ScanPrepController::syncCardMetrics()
{
    if (!hasActiveTool() || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (const auto* m = dynamic_cast<const TubeCAD::App::IScanToolMetrics*>(m_coordinator->activeTool()); card && m) {
        card->setLiveMetric(QStringLiteral("metric"), m->liveMetricText(), m->liveMetricSeverity());
        if (const int count = m->livePickCount(); count >= 0) card->setPickSlotCount(0, count);
    }
}

void ScanPrepController::syncCardProperties()
{
    if (!hasActiveTool() || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    const auto* m = dynamic_cast<const TubeCAD::App::IScanToolMetrics*>(m_coordinator->activeTool());
    if (!card || !m) return;
    for (const auto& [key, propVal] : m->syncedCardProperties()) {
        QVariant qv;
        std::visit([&qv](const auto& v) { qv = QVariant::fromValue(v); }, propVal);
        card->syncPropertyValue(key, qv);
    }
}
#else
ScanPrepController::ScanPrepController(TubeCAD::Model::PartDocument* doc, FusionShellController* shell, VTKViewerWidget* vtk, StlLoader* loader, ReferencePlaneVisualizer* rpv, QUndoStack* undo, QObject* parent)
    : QObject(parent), m_partDocument(doc), m_fusionShell(shell), m_vtkWidget(vtk), m_stlLoader(loader), m_referencePlaneVisualizer(rpv), m_undoStack(undo) {}
ScanPrepController::~ScanPrepController() = default;
bool ScanPrepController::activateTool(const QString&) { return false; }
bool ScanPrepController::hasActiveTool() const { return false; }
QString ScanPrepController::activeCommandId() const { return QString(); }
void ScanPrepController::cancelActiveTool() {} bool ScanPrepController::commitActiveTool() { return false; }
void ScanPrepController::handleHudCropBoxToggled(bool) {} void ScanPrepController::clearScanState() {}
void ScanPrepController::registerScanTools() {} void ScanPrepController::wireSignals() {}
void ScanPrepController::syncCardMetrics() {} void ScanPrepController::syncCardProperties() {}
void ScanPrepController::restoreTemporaryPicking() {} void ScanPrepController::hideOwnedCard() {}
#endif
