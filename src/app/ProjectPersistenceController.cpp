/**
 * @file ProjectPersistenceController.cpp
 * @brief Implements .tcproj v2 atomic persistence, .tubeproj compatibility, and Part STEP export
 */

#include "ProjectPersistenceController.h"

#include "DatumSelectionCoordinator.h"
#include "FusionShellController.h"
#include "ProjectSessionStateBridge.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SegmentWorkflowController.h"
#include "TubeFrameController.h"
#include "TubePanelController.h"
#include "core/ProjectManager.h"
#include "core/occt/RollCageProject.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/SegmentManager.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkStlLoader.h"

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QUndoStack>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeaturePropertyPanel.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#endif

namespace {

QString iconForFeatureType(const QString& typeName)
{
    if (typeName == QLatin1String("CutExtrudeFeature") || typeName == QLatin1String("CutRevolveFeature"))
        return QStringLiteral("cut_extrude");
    if (typeName == QLatin1String("RevolveFeature")) return QStringLiteral("revolve");
    if (typeName == QLatin1String("FilletFeature"))  return QStringLiteral("fillet");
    if (typeName == QLatin1String("ChamferFeature")) return QStringLiteral("chamfer");
    if (typeName == QLatin1String("TubeFeature") || typeName == QLatin1String("SweepFeature"))
        return QStringLiteral("tube_route");
    if (typeName == QLatin1String("HoleWizardFeature")) return QStringLiteral("fit_cylinder");
    if (typeName == QLatin1String("OffsetFaceFeature")) return QStringLiteral("extrude");
    if (typeName == QLatin1String("ShellFeature")) return QStringLiteral("crop_box");
    if (typeName == QLatin1String("SplitBodyFeature")) return QStringLiteral("live_slice");
    if (typeName == QLatin1String("Pattern3DFeature") || typeName == QLatin1String("TransformBodyFeature"))
        return QStringLiteral("align_321");
    if (typeName == QLatin1String("ImportedBodyFeature")) return QStringLiteral("import_step");
    return QStringLiteral("extrude");
}

struct ScopedWaitCursor {
    ScopedWaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~ScopedWaitCursor() { QApplication::restoreOverrideCursor(); }
    ScopedWaitCursor(const ScopedWaitCursor&) = delete;
    ScopedWaitCursor& operator=(const ScopedWaitCursor&) = delete;
    ScopedWaitCursor(ScopedWaitCursor&&) = delete;
    ScopedWaitCursor& operator=(ScopedWaitCursor&&) = delete;
};

struct ScopedFlag {
    QPointer<ProjectPersistenceController> owner;
    bool* flag = nullptr;
    ScopedFlag(ProjectPersistenceController* obj, bool& f) : owner(obj), flag(&f) { *flag = true; }
    ~ScopedFlag() { if (owner && flag) *flag = false; }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;
    ScopedFlag(ScopedFlag&&) = delete;
    ScopedFlag& operator=(ScopedFlag&&) = delete;
};

bool isSafeSidecarFileName(const QString& sidecar)
{
    return !sidecar.isEmpty() &&
           QFileInfo(sidecar).fileName() == sidecar &&
           !sidecar.contains(QLatin1String("..")) &&
           !QDir::isAbsolutePath(sidecar) &&
           !sidecar.contains(QLatin1Char('/')) &&
           !sidecar.contains(QLatin1Char('\\')) &&
           !sidecar.contains(QLatin1Char(':'));
}

bool dispatchScanLoad(const QString& scanPath,
                      StlLoader* stlLoader,
                      const std::function<void(const QString&)>& loadStlCallback,
                      VTKViewerWidget* vtkWidget,
                      const std::function<void()>& clearScanStateCallback,
                      QWidget* parentWidget,
                      bool interactive)
{
    if (scanPath.isEmpty()) return false;
    if (stlLoader && stlLoader->isLoading()) stlLoader->cancelAsync();
    if (vtkWidget) vtkWidget->clearMesh();
    if (clearScanStateCallback) clearScanStateCallback();
    if (QFileInfo::exists(scanPath) && loadStlCallback) {
        loadStlCallback(scanPath);
        return stlLoader ? stlLoader->isLoading() : true;
    }
    if (interactive) {
        QMessageBox::warning(parentWidget, QObject::tr("Scan STL Not Found"),
            QObject::tr("Referenced scan file was not found:\n%1").arg(scanPath));
    }
    return false;
}

} // namespace

ProjectPersistenceController::ProjectPersistenceController(Deps deps, QObject* parent)
    : QObject(parent), m_deps(std::move(deps)), m_legacyProjectManager(new ProjectManager(this))
{
#ifdef TUBECAD_NEW_MODEL
    ProjectSessionStateBridge::Deps bd;
    bd.partDocument = m_deps.partDocument;
    bd.stlLoader = m_deps.stlLoader;
    bd.rollCageProject = m_deps.rollCageProject;
#if defined(TUBECAD_HAS_FUSION_SHELL)
    bd.datumPointOverlay = m_deps.scanDatumController ? m_deps.scanDatumController->datumPointOverlay() : nullptr;
    bd.viewportHud = m_deps.fusionShell ? m_deps.fusionShell->viewportHud() : nullptr;
    bd.scanSession = m_deps.scanPrepController ? m_deps.scanPrepController->sessionState() : nullptr;
    bd.tubeSession = m_deps.tubeFrameController ? m_deps.tubeFrameController->session() : nullptr;
    bd.hiddenTubeIdsProvider = [tf = m_deps.tubeFrameController]() {
        return tf ? tf->hiddenMemberIds() : std::vector<int>{};
    };
    bd.restoreTubeAssemblyCallback = [tf = m_deps.tubeFrameController](
        TubeCAD::TubeCore::TubeFrameAssembly asmState, const std::vector<int>& hid) {
        if (tf) tf->restoreAssemblyState(std::move(asmState), hid);
    };
    bd.appendDatumsToBrowserCallback = [sd = m_deps.scanDatumController]() {
        if (sd && sd->selectionCoordinator()) sd->selectionCoordinator()->appendDatumsToBrowser();
    };
#endif
    m_sessionBridge = new ProjectSessionStateBridge(std::move(bd), this);
#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.scanPrepController) {
        connect(m_deps.scanPrepController.data(), &ScanPrepController::scanBvhReady,
                m_sessionBridge, &ProjectSessionStateBridge::notifyScanBvhReady);
    }
#endif
#endif
}

QString ProjectPersistenceController::projectFileFilter()
{
    return tr("TubeCAD Project v3 (*.tcproj);;TubeCAD Project v2 Compatible (*.tcproj);;Legacy Tube Project (*.tubeproj);;All Files (*)");
}

bool ProjectPersistenceController::saveProject()
{
    if (m_ioBusy) return false;
    ScopedFlag busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);

    int targetSchemaVer = m_pinnedV2Compatible ? 2 : 3;
    QString filePath = m_currentProjectPath;
    if (filePath.isEmpty()) {
        QString defaultName = QStringLiteral("project.tcproj");
        const QString stlPath = m_deps.currentStlPathProvider ? m_deps.currentStlPathProvider() : QString();
        if (!stlPath.isEmpty()) defaultName = QFileInfo(stlPath).baseName() + QStringLiteral(".tcproj");
        QString selectedFilter;
        filePath = QFileDialog::getSaveFileName(m_deps.parentWidget, tr("Save Project"), defaultName, projectFileFilter(), &selectedFilter);
        if (!self) return false;
        m_pinnedV2Compatible = selectedFilter.contains(QLatin1String("v2"), Qt::CaseInsensitive);
        targetSchemaVer = m_pinnedV2Compatible ? 2 : 3;
    }
    if (filePath.isEmpty()) return false;

    const bool isLegacy = filePath.endsWith(QStringLiteral(".tubeproj"), Qt::CaseInsensitive);
    if (!isLegacy && !filePath.endsWith(QStringLiteral(".tcproj"), Qt::CaseInsensitive)) filePath += QStringLiteral(".tcproj");
    const bool ok = isLegacy ? saveLegacyTubeProject(filePath) : saveV2Project(filePath, targetSchemaVer, true);
    if (!self) return ok;
    if (ok) {
        m_currentProjectPath = filePath;
        if (!isLegacy) m_lastLoadedSchemaVersion = targetSchemaVer;
        if (m_deps.undoStack) m_deps.undoStack->setClean();
        emit projectPathChanged(filePath);
        emit statusMessage(tr("Project saved: %1").arg(QFileInfo(filePath).fileName()));
        QMessageBox::information(m_deps.parentWidget, tr("Save Project"), tr("Project saved successfully to:\n%1").arg(filePath));
    }
    return ok;
}

bool ProjectPersistenceController::openProject()
{
    if (m_ioBusy) return false;
    ScopedFlag busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);

    const QString filePath = QFileDialog::getOpenFileName(
        m_deps.parentWidget, tr("Open Project"), QString(), projectFileFilter());
    if (!self || filePath.isEmpty()) return false;
    return openProjectFileImpl(filePath, true);
}

bool ProjectPersistenceController::openProjectFile(const QString& filePath, bool interactive)
{
    if (m_ioBusy) return false;
    ScopedFlag busy(this, m_ioBusy);
    return openProjectFileImpl(filePath, interactive);
}

bool ProjectPersistenceController::openProjectFileImpl(const QString& filePath, bool interactive)
{
    if (filePath.trimmed().isEmpty()) return false;
    m_pinnedV2Compatible = false;
    return filePath.endsWith(QStringLiteral(".tubeproj"), Qt::CaseInsensitive)
        ? openLegacyTubeProject(filePath, interactive)
        : openV2Project(filePath, interactive);
}

bool ProjectPersistenceController::saveLegacyTubeProject(const QString& filePath)
{
    QPointer<ProjectPersistenceController> self(this);
    if (!m_legacyProjectManager || !m_deps.segmentManager || !m_deps.tubePanelController) return false;
    const QString stlPath = m_deps.currentStlPathProvider ? m_deps.currentStlPathProvider() : QString();
    bool ok = false;
    {
        ScopedWaitCursor wait;
        ok = m_legacyProjectManager->saveProject(filePath, m_deps.segmentManager, stlPath,
            m_deps.tubePanelController->outerDiameter(), m_deps.tubePanelController->bendRadius());
        if (ok && m_deps.rollCageProject && m_deps.rollCageProject->tubeCount() > 0) {
            QString rcPath = filePath;
            rcPath.replace(QStringLiteral(".tubeproj"), QStringLiteral(".rollcage.json"));
            if (!m_deps.rollCageProject->saveProject(rcPath)) qWarning() << "Failed to save RollCageProject to" << rcPath;
        }
    }
    if (!self) return ok;
    if (!ok) {
        QMessageBox::critical(m_deps.parentWidget, tr("Save Error"),
            tr("Failed to save project:\n%1").arg(m_legacyProjectManager->lastError()));
    }
    return ok;
}

bool ProjectPersistenceController::openV2Project(const QString& filePath, bool interactive)
{
#ifdef TUBECAD_NEW_MODEL
    QPointer<ProjectPersistenceController> self(this);
    if (!m_deps.partDocument) return false;

    // Stage load BEFORE mutating live UI/scene so failed loads leave active document untouched.
    TubeCAD::Model::PartDocument staged;
    TubeCAD::Model::ProjectMetadataV2 meta;
    TubeCAD::SheetMetalCore::SheetMetalAssembly stagedSheetMetal;
    QString error;
    QStringList stagedWarnings;
    bool ok = false;
    int loadedSchemaVer = 2;
    if (!QFileInfo::exists(filePath)) {
        error = tr("Project file does not exist: %1").arg(filePath);
    } else {
        ScopedWaitCursor wait;
        TubeCAD::Workspace::CadWorkspaceDocument stagedWs;
        const bool loadedDoc = stagedWs.loadFromFile(filePath, &error);
        if (loadedDoc) {
            loadedSchemaVer = stagedWs.lastLoadedSchemaVersion();
            for (const auto& w : stagedWs.lastLoadWarnings()) stagedWarnings.append(w);
            staged.takeStateFrom(stagedWs.partDocument());
            stagedSheetMetal = stagedWs.sheetMetalAssembly();
            meta.scanRef = stagedWs.scanRef();
            meta.scanState = stagedWs.scanState();
            meta.topoRefs = stagedWs.rootTopoRefs();
            meta.legacyTubeData = stagedWs.legacyTubeData();
            meta.rollCageData = stagedWs.rollCageData();
            if (!stagedWs.tubeAssembly().members().empty()) {
                meta.tubeFrameData = TubeCAD::TubeCore::TubeFrameCodec::serializeAssembly(
                    stagedWs.tubeAssembly(), stagedWs.hiddenTubeMemberIds());
            }
        }
        ok = loadedDoc && (!m_sessionBridge || m_sessionBridge->stageExtraMetadataForLoad(meta, &error));
    }
    if (!self) return false;
    if (!ok) {
        emit statusMessage(tr("Failed to load project: %1").arg(error));
        if (interactive) {
            QMessageBox::critical(m_deps.parentWidget, tr("Load Error"), tr("Failed to load project:\n%1").arg(error));
        }
        return false;
    }

    if (m_sessionBridge) m_sessionBridge->cancelPendingAsyncScanRestore();
    if (m_deps.stlLoader && m_deps.stlLoader->isLoading()) m_deps.stlLoader->cancelAsync();
    if (m_deps.beforeProjectReloadCallback) m_deps.beforeProjectReloadCallback();
    if (!self || !m_deps.partDocument) return false;

    // Clear raw-pointer UI panels before replacing PartDocument ownership.
    if (m_deps.featurePropertyPanel) m_deps.featurePropertyPanel->clearFeature();
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->clear();
    {
        const QSignalBlocker blocker(m_deps.partDocument.data());
        if (m_deps.undoStack) { m_deps.undoStack->clear(); m_deps.undoStack->setClean(); }
        m_deps.partDocument->takeStateFrom(staged);
        m_deps.partDocument->setFilePath(filePath);
        m_deps.partDocument->setModified(false);
    }

    bool hasRollCage = false;
    const QString sidecar = meta.rollCageData.value(QStringLiteral("sidecarFile")).toString();
    if (m_deps.rollCageProject) {
        if (isSafeSidecarFileName(sidecar)) {
            const QString absSidecar = QDir(QFileInfo(filePath).absolutePath()).filePath(sidecar);
            if (QFile::exists(absSidecar)) {
                hasRollCage = m_deps.rollCageProject->loadProject(absSidecar);
            }
        }
        if (!hasRollCage) {
            m_deps.rollCageProject->clearAllTubes();
            m_deps.rollCageProject->clearNodes();
        }
    }

    m_currentProjectPath = filePath;
    m_lastLoadedSchemaVersion = loadedSchemaVer;
    const bool asyncScan = syncViewsAfterV2Load(filePath, meta.scanRef.filePath, hasRollCage, interactive);
    if (!self || !m_deps.partDocument) return false;
    if (m_sessionBridge) m_sessionBridge->applyCommittedMetadata(meta, asyncScan, hasRollCage);
    if (m_sheetMetalRestoreCallback) m_sheetMetalRestoreCallback(stagedSheetMetal);
    m_lastLoadWarnings = stagedWarnings;
    if (!m_lastLoadWarnings.isEmpty()) { emit statusMessage(tr("Loaded with warning: %1").arg(m_lastLoadWarnings.join(QStringLiteral("; ")))); if (interactive) QMessageBox::warning(m_deps.parentWidget, tr("Project Load Warning"), m_lastLoadWarnings.join(QLatin1Char('\n'))); }
    emit projectPathChanged(filePath);
    return true;
#else
    Q_UNUSED(filePath); Q_UNUSED(interactive); return false;
#endif
}

bool ProjectPersistenceController::syncViewsAfterV2Load(
    const QString& filePath, const QString& scanPath, bool hasRollCage, bool interactive)
{
#ifdef TUBECAD_NEW_MODEL
    QPointer<ProjectPersistenceController> self(this);
    if (!m_deps.partDocument) return false;
    if (m_deps.featureTreeWidget) {
        m_deps.featureTreeWidget->clear();
        m_deps.featureTreeWidget->syncReferencePlanes(m_deps.partDocument->referencePlanes());
        for (auto* sk : m_deps.partDocument->sketches()) m_deps.featureTreeWidget->addSketch(sk);
        for (auto* f : m_deps.partDocument->features()) m_deps.featureTreeWidget->addFeature(f);
        m_deps.featureTreeWidget->setRollbackVisualState(m_deps.partDocument);
    }
    if (m_deps.referencePlaneVisualizer) {
        m_deps.referencePlaneVisualizer->updateAll();
        m_deps.referencePlaneVisualizer->setVisible(true);
    }

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell) {
        using Cat = TubeCAD::UI::SceneBrowserPanel::Category;
        if (auto* browser = m_deps.fusionShell->sceneBrowser()) {
            for (Cat c : {Cat::Scans, Cat::ReferenceDatums, Cat::Sketches, Cat::SolidBodies, Cat::RollCageTubes}) {
                browser->clearCategory(c);
            }
            auto isPlVis = [doc = m_deps.partDocument.data()](int id) { const auto* r = doc->referencePlane(id); return !r || r->isVisible; };
            browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_xy"), QStringLiteral("XY Plane (Front)"), isPlVis(-1), false);
            browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_xz"), QStringLiteral("XZ Plane (Top)"), isPlVis(-2), false);
            browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_yz"), QStringLiteral("YZ Plane (Right)"), isPlVis(-3), false);
            for (const auto& rp : m_deps.partDocument->referencePlanes()) {
                if (!rp.isDefault) browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_ref_%1").arg(rp.id), rp.name, rp.isVisible, false);
            }
            for (auto* sk : m_deps.partDocument->sketches()) {
                if (sk) browser->addItem(Cat::Sketches, QStringLiteral("sketch_%1").arg(sk->id()), sk->name(), true, false);
            }
            for (const auto& body : m_deps.partDocument->bodyRegistry().activeBodies()) {
                browser->addItem(Cat::SolidBodies, QStringLiteral("body_%1").arg(body.bodyId), body.name, true, false);
            }
            if (hasRollCage && m_deps.rollCageProject) {
                for (const auto& tube : m_deps.rollCageProject->tubes()) {
                    browser->addItem(Cat::RollCageTubes, QStringLiteral("rollcage_tube_%1").arg(tube.id), tube.name, tube.isVisible, false);
                }
            }
        }
        if (auto* timeline = m_deps.fusionShell->timelineBar()) {
            timeline->clearNodes();
            timeline->addNode(QStringLiteral("origin"), QStringLiteral("Origin (World XYZ)"), QStringLiteral("align_321"));
            QString lastId = QStringLiteral("origin");
            for (auto* sk : m_deps.partDocument->sketches()) {
                if (sk) { lastId = QStringLiteral("sketch_%1").arg(sk->id()); timeline->addNode(lastId, sk->name(), QStringLiteral("sketch_new")); }
            }
            for (auto* f : m_deps.partDocument->features()) {
                if (f) {
                    lastId = QStringLiteral("feature_%1").arg(f->id());
                    timeline->addNode(lastId, f->name(), iconForFeatureType(f->typeName()));
                    timeline->setNodeSuppressed(lastId, f->isSuppressed());
                }
            }
            timeline->setRollbackPosition(m_deps.partDocument->rollbackIndex(), m_deps.partDocument->featureCount());
            timeline->setSelectedNode(lastId);
        }
    }
#else
    Q_UNUSED(hasRollCage);
#endif

    if (m_deps.vtkWidget) {
        const TopoDS_Shape& shape = m_deps.partDocument->shape();
        if (!shape.IsNull()) {
            m_deps.vtkWidget->setPartDocumentShape(shape);
            m_deps.vtkWidget->setFeatureShapeVisible(true);
            m_deps.vtkWidget->setViewIsometric();
            m_deps.vtkWidget->resetCamera();
        } else {
            m_deps.vtkWidget->setFeatureShapeVisible(false);
        }
    }

    bool asyncScanDispatched = false;
    if (scanPath.isEmpty()) {
        if (m_deps.stlLoader && m_deps.stlLoader->isLoading()) m_deps.stlLoader->cancelAsync();
        if (m_deps.vtkWidget) m_deps.vtkWidget->clearMesh();
        if (m_deps.clearScanStateCallback) m_deps.clearScanStateCallback();
    } else {
        asyncScanDispatched = dispatchScanLoad(scanPath, m_deps.stlLoader.data(), m_deps.loadStlCallback,
                                               m_deps.vtkWidget.data(), m_deps.clearScanStateCallback,
                                               m_deps.parentWidget, interactive);
        if (!self || !m_deps.partDocument) return false;
    }

    const int activeBodies = m_deps.partDocument->bodyRegistry().activeCount();
    emit statusMessage(tr("Project loaded: %1 (%2 sketches, %3 features, %4 active %5)")
        .arg(QFileInfo(filePath).fileName()).arg(m_deps.partDocument->sketches().size())
        .arg(m_deps.partDocument->featureCount()).arg(activeBodies)
        .arg(activeBodies == 1 ? tr("body") : tr("bodies")));
    return asyncScanDispatched;
#else
    Q_UNUSED(filePath); Q_UNUSED(scanPath); Q_UNUSED(hasRollCage); Q_UNUSED(interactive);
    return false;
#endif
}

bool ProjectPersistenceController::openLegacyTubeProject(const QString& filePath, bool interactive)
{
    QPointer<ProjectPersistenceController> self(this);
    if (!m_legacyProjectManager || !m_deps.segmentManager || !m_deps.tubePanelController) return false;
    QString stlPath;
    double outerDiameter = 50.0, bendRadius = 75.0;
    bool ok = false;
    { ScopedWaitCursor wait; ok = m_legacyProjectManager->loadProject(filePath, m_deps.segmentManager, stlPath, outerDiameter, bendRadius); }
    if (!self) return false;
    if (!ok) {
        if (interactive) {
            QMessageBox::critical(m_deps.parentWidget, tr("Load Error"),
                tr("Failed to load project:\n%1").arg(m_legacyProjectManager->lastError()));
        }
        return false;
    }

    if (m_sessionBridge) m_sessionBridge->cancelPendingAsyncScanRestore();
    if (m_deps.stlLoader && m_deps.stlLoader->isLoading()) m_deps.stlLoader->cancelAsync();
    if (m_deps.beforeProjectReloadCallback) m_deps.beforeProjectReloadCallback();
#ifdef TUBECAD_NEW_MODEL
    if (m_sheetMetalRestoreCallback) m_sheetMetalRestoreCallback(TubeCAD::SheetMetalCore::SheetMetalAssembly{});
#endif
    if (!self) return false;

    m_currentProjectPath = filePath;
    QString rcPath = filePath;
    rcPath.replace(QStringLiteral(".tubeproj"), QStringLiteral(".rollcage.json"));
    if (m_deps.rollCageProject) {
        if (QFile::exists(rcPath)) {
            m_deps.rollCageProject->loadProject(rcPath);
        } else {
            m_deps.rollCageProject->clearAllTubes();
            m_deps.rollCageProject->clearNodes();
        }
    }
    if (m_deps.tubePanelController) {
        m_deps.tubePanelController->setOuterDiameter(outerDiameter);
        m_deps.tubePanelController->setBendRadius(bendRadius);
    }
    if (stlPath.isEmpty()) {
        if (m_deps.stlLoader && m_deps.stlLoader->isLoading()) m_deps.stlLoader->cancelAsync();
        if (m_deps.vtkWidget) m_deps.vtkWidget->clearMesh();
        if (m_deps.clearScanStateCallback) m_deps.clearScanStateCallback();
    } else {
        dispatchScanLoad(stlPath, m_deps.stlLoader.data(), m_deps.loadStlCallback, m_deps.vtkWidget.data(),
                         m_deps.clearScanStateCallback, m_deps.parentWidget, interactive);
        if (!self) return false;
    }
    if (m_deps.undoStack) { m_deps.undoStack->clear(); m_deps.undoStack->setClean(); }
    if (m_deps.segmentManager) {
        m_deps.segmentManager->setTubeRadius(outerDiameter / 2.0);
        if (m_deps.vtkWidget) m_deps.vtkWidget->setTubeDiameter(outerDiameter);
        m_deps.segmentManager->setPointRadius(outerDiameter / 10.0 < 1.0 ? 1.0 : outerDiameter / 10.0);
        if (m_deps.segmentManager->pointCount() > 0) {
            if (m_deps.vtkWidget) m_deps.vtkWidget->setSegmentModeEnabled(true);
            if (m_deps.tubePanelController) m_deps.tubePanelController->setDragModeChecked(true);
            if (m_deps.segmentController) m_deps.segmentController->updateSegmentButtons();
        }
    }
    if (m_deps.vtkWidget && m_deps.vtkWidget->renderWindow()) m_deps.vtkWidget->renderWindow()->Render();

    emit projectPathChanged(filePath);
    if (m_deps.segmentManager) {
        emit statusMessage(tr("Project loaded: %1 (%2 points, %3 segments)")
            .arg(QFileInfo(filePath).fileName()).arg(m_deps.segmentManager->pointCount()).arg(m_deps.segmentManager->segmentCount()));
    }
    return true;
}
