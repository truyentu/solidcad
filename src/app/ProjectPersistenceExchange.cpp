/**
 * @file ProjectPersistenceExchange.cpp
 * @brief STEP hardware import, Part STEP export, and 1:1 Flat Plate DXF export slots for ProjectPersistenceController
 */

#include "ProjectPersistenceController.h"

#include "FusionShellController.h"
#include "ProjectSessionStateBridge.h"
#include "SurfaceExportAndSaveDialogs.h"
#include "core/occt/RollCageProject.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkStlLoader.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTreeWidgetItem>
#include <QUndoCommand>
#include <QUndoStack>

#include <memory>
#include <utility>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#endif

namespace {

struct ExchangeWaitCursor {
    ExchangeWaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~ExchangeWaitCursor() { QApplication::restoreOverrideCursor(); }
    ExchangeWaitCursor(const ExchangeWaitCursor&) = delete;
    ExchangeWaitCursor& operator=(const ExchangeWaitCursor&) = delete;
};

struct ExchangeBusyGuard {
    QPointer<ProjectPersistenceController> owner;
    bool* flag = nullptr;
    ExchangeBusyGuard(ProjectPersistenceController* obj, bool& f) : owner(obj), flag(&f) { *flag = true; }
    ~ExchangeBusyGuard() { if (owner && flag) *flag = false; }
    ExchangeBusyGuard(const ExchangeBusyGuard&) = delete;
    ExchangeBusyGuard& operator=(const ExchangeBusyGuard&) = delete;
};

#ifdef TUBECAD_NEW_MODEL
class AddImportedBodyCommand : public QUndoCommand {
public:
    AddImportedBodyCommand(TubeCAD::Model::PartDocument* doc,
                           std::unique_ptr<TubeCAD::Model::ImportedBodyFeature> feat,
                           const QString& text)
        : QUndoCommand(text), m_doc(doc), m_initialFeature(std::move(feat))
        , m_featureId(m_initialFeature ? m_initialFeature->id() : -1) {}

    void redo() override {
        if (!m_doc) return;
        if (m_initialFeature) {
            m_featureId = m_initialFeature->id();
            m_doc->addFeature(std::move(m_initialFeature));
            m_doc->recompute();
        } else if (m_detached.feature) {
            m_doc->restoreDetachedFeature(std::move(m_detached));
        }
    }

    void undo() override {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    std::unique_ptr<TubeCAD::Model::IFeature> m_initialFeature;
    TubeCAD::Model::DetachedFeatureRecord m_detached;
    int m_featureId = -1;
};

QString resolveDefaultExportStem(const TubeCAD::Model::PartDocument* doc, const QString& projectPath)
{
    QString stem = doc ? doc->name().trimmed() : QString();
    if (stem.isEmpty() || stem == QLatin1String("Untitled")) {
        stem = !projectPath.isEmpty() ? QFileInfo(projectPath).baseName() : QStringLiteral("part");
    }
    return stem;
}

QString sanitizePanelFileComponent(const QString& raw, int panelUid)
{
    QString s = raw.trimmed();
    for (QChar& ch : s) {
        if (ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QLatin1Char(':') ||
            ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"') ||
            ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|') || ch.unicode() < 32) {
            ch = QLatin1Char('_');
        }
    }
    while (s.contains(QLatin1String(".."))) s.replace(QLatin1String(".."), QLatin1String("_"));
    while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))) s.chop(1);
    return s.isEmpty() ? QStringLiteral("panel_%1").arg(panelUid) : s;
}
#endif

} // namespace

bool ProjectPersistenceController::importHardwareStep()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_ioBusy || !m_deps.partDocument) return false;
    ExchangeBusyGuard busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);

    const QString filePath = QFileDialog::getOpenFileName(
        m_deps.parentWidget, tr("Import Hardware STEP"), QString(),
        tr("STEP Files (*.step *.stp *.STEP *.STP);;All Files (*)"));
    if (!self || !m_deps.partDocument || filePath.isEmpty()) return false;

    TopoDS_Shape importedShape;
    QString errMsg;
    bool ok = false;
    { ExchangeWaitCursor wait; ok = TubeCAD::Model::StepHardwareImporter::importStepFile(filePath, importedShape, errMsg); }
    if (!self || !m_deps.partDocument) return false;
    if (!ok || importedShape.IsNull()) {
        const QString reason = errMsg.isEmpty() ? tr("Failed to read valid solid geometry from STEP file.") : errMsg;
        emit statusMessage(tr("Import STEP failed: %1").arg(reason));
        QMessageBox::warning(m_deps.parentWidget, tr("Import Hardware STEP"), reason);
        return false;
    }

    const int bodiesBefore = m_deps.partDocument->bodyRegistry().activeCount();
    const int newId = m_deps.partDocument->nextObjectId();
    auto feat = std::make_unique<TubeCAD::Model::ImportedBodyFeature>(newId);
    const QString baseName = QFileInfo(filePath).completeBaseName().trimmed();
    if (!baseName.isEmpty()) feat->setName(baseName);
    feat->setSourceStepPath(filePath);
    feat->setImportedShape(importedShape);
    if (!feat->recompute()) {
        emit statusMessage(tr("Import STEP failed: %1").arg(feat->errorMessage()));
        QMessageBox::warning(m_deps.parentWidget, tr("Import Hardware STEP"), feat->errorMessage());
        return false;
    }

    const QString cmdLabel = tr("Import STEP: %1").arg(QFileInfo(filePath).fileName());
    if (m_deps.undoStack) {
        m_deps.undoStack->push(new AddImportedBodyCommand(m_deps.partDocument.data(), std::move(feat), cmdLabel));
    } else {
        m_deps.partDocument->addFeature(std::move(feat));
        m_deps.partDocument->recompute();
    }
    if (!self || !m_deps.partDocument) return true;

    if (m_deps.vtkWidget) {
        const TopoDS_Shape& combined = m_deps.partDocument->shape();
        if (!combined.IsNull()) {
#ifndef TUBECAD_HAS_FUSION_SHELL
            m_deps.vtkWidget->setPartDocumentShape(combined);
            m_deps.vtkWidget->setFeatureShapeVisible(true);
#endif
            if (bodiesBefore == 0) {
                m_deps.vtkWidget->setViewIsometric();
                m_deps.vtkWidget->resetCamera();
            }
        }
    }
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->updateFeature(newId);

    const int activeBodies = m_deps.partDocument->bodyRegistry().activeCount();
    emit statusMessage(tr("Imported STEP hardware '%1' (%2 active solid %3)")
        .arg(QFileInfo(filePath).fileName()).arg(activeBodies)
        .arg(activeBodies == 1 ? tr("body") : tr("bodies")));
    return true;
#else
    return false;
#endif
}

bool ProjectPersistenceController::exportPartStep()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_ioBusy) return false;
    ExchangeBusyGuard busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);

    if (m_surfaceBeforeSaveHook && !m_surfaceBeforeSaveHook()) {
        const QString msg = tr("Background Surface worker is still busy; STEP export aborted safely.");
        emit statusMessage(msg);
        QMessageBox::warning(m_deps.parentWidget, tr("Export Part STEP"), msg);
        return false;
    }
    if (!self || !m_deps.partDocument || m_deps.partDocument->bodyRegistry().activeCount() == 0) {
        const QString msg = tr("No active 3D solid or surface bodies in PartDocument to export.");
        emit statusMessage(msg);
        QMessageBox::information(m_deps.parentWidget, tr("Export Part STEP"), msg);
        return false;
    }

    const bool darkTheme = m_deps.fusionShell &&
        m_deps.fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive);
    TubeCAD::AppShell::SurfaceExportStepDialog stepDlg(*m_deps.partDocument, darkTheme, m_deps.parentWidget);
    if (stepDlg.activeShellCount() > 0 || stepDlg.activePanelCount() >= 2) {
        if (stepDlg.exec() != QDialog::Accepted) return false;
        if (!self || !m_deps.partDocument) return false;
    }

    TubeCAD::Model::StepExportOptions opts;
    opts.allowSurfaceShells = !stepDlg.isSolidOnly();
    const bool splitByPanel = stepDlg.splitByPanelUid();

    const QString defaultName = resolveDefaultExportStem(m_deps.partDocument.data(), m_currentProjectPath);
    QString filePath = QFileDialog::getSaveFileName(
        m_deps.parentWidget, tr("Export Part STEP (AP214)"),
        defaultName + QStringLiteral(".step"), tr("STEP Files (*.step *.stp);;All Files (*)"));
    if (!self || !m_deps.partDocument || filePath.isEmpty()) return false;
    if (!filePath.endsWith(QStringLiteral(".step"), Qt::CaseInsensitive) &&
        !filePath.endsWith(QStringLiteral(".stp"), Qt::CaseInsensitive)) filePath += QStringLiteral(".step");

    TubeCAD::Model::StepExportResult res;
    if (splitByPanel) {
        const QFileInfo fi(filePath);
        const QString dirPath = fi.absolutePath();
        const QString baseStem = fi.completeBaseName();
        int exportedPanels = 0;
        {
            ExchangeWaitCursor wait;
            for (const auto& body : m_deps.partDocument->bodyRegistry().activeBodies()) {
                if (body.panelUid <= 0) continue;
                TubeCAD::Model::StepExportOptions pOpts = opts;
                pOpts.selectedBodyIds = {body.bodyId};
                const QString safeName = sanitizePanelFileComponent(body.name, body.panelUid);
                const QString panelPath = QDir(dirPath).filePath(
                    QStringLiteral("%1_%2.step").arg(baseStem, safeName));
                const auto pRes = TubeCAD::Model::StepPartExporter::exportDocument(*m_deps.partDocument, panelPath, pOpts);
                if (pRes.ok) {
                    ++exportedPanels;
                    res.ok = true;
                    res.exportedBodyCount += pRes.exportedBodyCount;
                    res.exportedShellCount += pRes.exportedShellCount;
                    res.totalVolumeMm3 += pRes.totalVolumeMm3;
                    if (!pRes.warningCode.isEmpty()) res.warningCode = pRes.warningCode;
                } else if (res.errorMessage.isEmpty()) {
                    res.errorCode = pRes.errorCode;
                    res.errorMessage = pRes.errorMessage;
                }
            }
        }
        if (exportedPanels == 0 && !res.ok && res.errorMessage.isEmpty()) {
            res.errorMessage = tr("No split panels matched active STEP export filter.");
        }
    } else {
        ExchangeWaitCursor wait;
        res = TubeCAD::Model::StepPartExporter::exportDocument(*m_deps.partDocument, filePath, opts);
    }
    if (!self) return res.ok;
    if (!res.ok) {
        const QString detail = res.errorCode.isEmpty()
            ? res.errorMessage
            : QStringLiteral("[%1] %2").arg(res.errorCode, res.errorMessage);
        emit statusMessage(tr("Part STEP export failed: %1").arg(detail));
        QMessageBox::critical(m_deps.parentWidget, tr("Export Part STEP Error"), detail);
        return false;
    }

    QString summary = tr("Exported %1 body(s) (%2 shell(s), volume %3 mm³) to %4")
        .arg(res.exportedBodyCount).arg(res.exportedShellCount)
        .arg(res.totalVolumeMm3, 0, 'f', 2).arg(QFileInfo(filePath).fileName());
    if (!res.warningCode.isEmpty()) summary += QStringLiteral(" [%1]").arg(res.warningCode);
    emit shopExportSucceeded(QStringLiteral("PartSTEP"));
    emit statusMessage(summary);
    QMessageBox::information(m_deps.parentWidget, tr("Export Part STEP"), tr("%1\n\nPath: %2").arg(summary, filePath));
    return true;
#else
    return false;
#endif
}

bool ProjectPersistenceController::exportFlatPlateDxf()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_ioBusy) return false;
    ExchangeBusyGuard busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);

    if (!m_deps.partDocument || m_deps.partDocument->bodyRegistry().activeCount() == 0) {
        const QString msg = tr("No active 3D solid bodies in PartDocument to export as flat plate DXF.");
        emit statusMessage(msg);
        QMessageBox::information(m_deps.parentWidget, tr("Export Flat Plate DXF (1:1)"), msg);
        return false;
    }

    const QString defaultName = resolveDefaultExportStem(m_deps.partDocument.data(), m_currentProjectPath);
    QString filePath = QFileDialog::getSaveFileName(
        m_deps.parentWidget, tr("Export Flat Plate DXF (1:1 Laser Cut)"),
        defaultName + QStringLiteral(".dxf"), tr("DXF R12 Files (*.dxf);;All Files (*)"));
    if (!self || !m_deps.partDocument || filePath.isEmpty()) return false;
    if (!filePath.endsWith(QStringLiteral(".dxf"), Qt::CaseInsensitive)) filePath += QStringLiteral(".dxf");

    TubeCAD::Model::FlatPlateDxfReport report;
    { ExchangeWaitCursor wait; report = TubeCAD::Model::FlatPlateDxfExporter::exportPartToDxf(*m_deps.partDocument, filePath); }
    if (!self) return report.success;

    if (!report.success) {
        const QString detail = report.errorCode.isEmpty()
            ? report.errorMessage
            : QStringLiteral("[%1] %2").arg(report.errorCode, report.errorMessage);
        emit statusMessage(tr("Flat Plate DXF export failed: %1").arg(detail));
        QMessageBox::warning(m_deps.parentWidget, tr("Export Flat Plate DXF (1:1)"), detail);
        return false;
    }

    const QString summary = tr("Exported 1:1 Flat Plate DXF (thickness %1 mm | outer: %2, holes: %3, total: %4 entities) to %5")
        .arg(report.thicknessMm, 0, 'f', 2)
        .arg(report.outerEntityCount)
        .arg(report.holeLoopCount)
        .arg(report.totalEntityCount)
        .arg(QFileInfo(filePath).fileName());
    emit shopExportSucceeded(QStringLiteral("FlatPlateDXF"));
    emit statusMessage(summary);
    QMessageBox::information(m_deps.parentWidget, tr("Export Flat Plate DXF (1:1)"),
                             tr("%1\n\nPath: %2").arg(summary, filePath));
    return true;
#else
    return false;
#endif
}

bool ProjectPersistenceController::saveProjectFile(const QString& filePath, int schemaVersion, bool interactive)
{
    if (m_ioBusy || filePath.trimmed().isEmpty()) return false;
    ExchangeBusyGuard busy(this, m_ioBusy);
    QPointer<ProjectPersistenceController> self(this);
    const bool isLegacy = filePath.endsWith(QStringLiteral(".tubeproj"), Qt::CaseInsensitive);
    const bool ok = isLegacy ? saveLegacyTubeProject(filePath) : saveV2Project(filePath, schemaVersion, interactive);
    if (self && ok) {
        m_currentProjectPath = filePath;
        if (!isLegacy) m_lastLoadedSchemaVersion = (schemaVersion == 2) ? 2 : 3;
        if (m_deps.undoStack) m_deps.undoStack->setClean();
        emit projectPathChanged(filePath);
    }
    return ok;
}

bool ProjectPersistenceController::saveV2Project(const QString& filePath, int schemaVersion, bool interactive)
{
#ifdef TUBECAD_NEW_MODEL
    QPointer<ProjectPersistenceController> self(this);
    if (!m_deps.partDocument) return saveLegacyTubeProject(filePath);
    TubeCAD::Model::ProjectMetadataV2 meta;
    meta.scanRef.filePath = m_deps.currentStlPathProvider ? m_deps.currentStlPathProvider() : QString();
    if (!meta.scanRef.filePath.isEmpty() && m_deps.stlLoader) {
        meta.scanRef.originalTriangles = m_deps.stlLoader->lastResult().originalTriangles;
        meta.scanRef.displayTriangles = m_deps.stlLoader->lastResult().displayTriangles;
    }
    if (m_deps.rollCageProject && m_deps.rollCageProject->tubeCount() > 0) {
        const QString sidecar = QFileInfo(filePath).completeBaseName() + QStringLiteral(".rollcage.json");
        const bool safeSidecar = !sidecar.isEmpty() && QFileInfo(sidecar).fileName() == sidecar &&
            !sidecar.contains(QLatin1String("..")) && !QDir::isAbsolutePath(sidecar) &&
            !sidecar.contains(QLatin1Char('/')) && !sidecar.contains(QLatin1Char('\\')) && !sidecar.contains(QLatin1Char(':'));
        if (safeSidecar && m_deps.rollCageProject->saveProject(QDir(QFileInfo(filePath).absolutePath()).filePath(sidecar))) {
            meta.rollCageData[QStringLiteral("sidecarFile")] = sidecar;
        }
    }
    if (m_sessionBridge) m_sessionBridge->captureIntoMetadata(meta);

    if (m_surfaceBeforeSaveHook && !m_surfaceBeforeSaveHook()) {
        const QString msg = tr("Background Surface worker timed out; save aborted safely to avoid incomplete B-Rep.");
        emit statusMessage(msg);
        if (interactive) QMessageBox::warning(m_deps.parentWidget, tr("Save Project"), msg);
        return false;
    }
    if (!self || !m_deps.partDocument) return false;

    bool embedBrep = m_embedCachedBrepZDefault;
    if (interactive && schemaVersion >= 3) {
        bool hasSubD = false;
        for (const auto* f : m_deps.partDocument->features()) {
            if (dynamic_cast<const TubeCAD::Model::SubDSurfaceFeature*>(f)) { hasSubD = true; break; }
        }
        if (hasSubD) {
            const bool darkTheme = m_deps.fusionShell &&
                m_deps.fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive);
            TubeCAD::AppShell::SurfaceSaveOptionsDialog optDlg(embedBrep, darkTheme, m_deps.parentWidget);
            if (optDlg.exec() != QDialog::Accepted) return false;
            embedBrep = optDlg.embedCachedBrepZ();
            m_embedCachedBrepZDefault = embedBrep;
        }
    }

    TubeCAD::Workspace::CadWorkspaceDocument ws(m_deps.partDocument.data());
    ws.setEmbedCachedBrepZ(embedBrep);
    ws.scanRef() = meta.scanRef;
    ws.scanState() = meta.scanState;
    ws.rootTopoRefs() = meta.topoRefs;
    ws.legacyTubeData() = meta.legacyTubeData;
    ws.rollCageData() = meta.rollCageData;
    if (!meta.tubeFrameData.isEmpty()) {
        TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(meta.tubeFrameData, ws.tubeAssembly(), &ws.hiddenTubeMemberIds());
    }
    if (m_sheetMetalCaptureProvider) {
        ws.sheetMetalAssembly() = m_sheetMetalCaptureProvider();
    }
    QString error;
    bool ok = false;
    { ExchangeWaitCursor wait; ok = ws.saveToFile(filePath, schemaVersion, &error); }
    if (!self) return ok;
    if (ok && m_deps.partDocument) {
        m_deps.partDocument->setFilePath(filePath);
        m_deps.partDocument->setModified(false);
    } else if (!ok) {
        emit statusMessage(tr("Save failed: %1").arg(error));
        if (interactive) QMessageBox::critical(m_deps.parentWidget, tr("Save Error"), tr("Failed to save project:\n%1").arg(error));
    }
    return ok;
#else
    Q_UNUSED(schemaVersion); Q_UNUSED(interactive);
    return saveLegacyTubeProject(filePath);
#endif
}
