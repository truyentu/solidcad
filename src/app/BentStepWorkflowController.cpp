/**
 * @file BentStepWorkflowController.cpp
 * @brief Bent STEP import, straight-surface unfolding, YBC/report export, and STEP-only conversion
 */

#include "BentStepWorkflowController.h"

#include "BentStepPipelineHelpers.h"
#include "app/TubeConversionSession.h"
#include "app/TubeExportActionState.h"
#include "app/TubeExportMetadata.h"
#include "app/TubeExportPathGuard.h"
#include "core/export/StraightConversionReport.h"
#include "core/export/StraightTubeStepWriter.h"
#include "core/import/step/StepOnlyTubeUnfolder.h"
#include "core/import/step/StepUnitNormalizer.h"
#include "core/tube/TubeConversionOverlay.h"
#include "core/tube/YbcCompatibilityExporter.h"
#include "ui/TubeFeatureListPanel.h"
#include "viewer/PreviewTransform.h"
#include "viewer/VTKViewerWidget.h"

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Shape.hxx>

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QThread>
#include <QWidget>

#include <algorithm>

using namespace TubeCAD::App::Detail;

BentStepWorkflowController::BentStepWorkflowController(QWidget* parentWidget,
                                                       VTKViewerWidget* vtkWidget,
                                                       QDockWidget* tubeFeatureListDock,
                                                       TubeFeatureListPanel* tubeFeatureListPanel,
                                                       QObject* parent)
    : QObject(parent)
    , m_parentWidget(parentWidget)
    , m_vtkWidget(vtkWidget)
    , m_tubeFeatureListDock(tubeFeatureListDock)
    , m_tubeFeatureListPanel(tubeFeatureListPanel)
{
}

BentStepWorkflowController::~BentStepWorkflowController()
{
    for (const QPointer<QThread>& worker : m_activeWorkers) {
        if (worker) {
            worker->wait();
        }
    }
    m_activeWorkers.clear();
}

void BentStepWorkflowController::startTrackedWorker(QThread* worker)
{
    if (!worker) return;
    m_activeWorkers.erase(
        std::remove_if(m_activeWorkers.begin(), m_activeWorkers.end(),
                       [](const QPointer<QThread>& w) { return w.isNull() || w->isFinished(); }),
        m_activeWorkers.end());
    QPointer<QThread> tracked(worker);
    m_activeWorkers.push_back(tracked);
    connect(worker, &QThread::finished, this, [this, tracked]() {
        m_activeWorkers.erase(
            std::remove_if(m_activeWorkers.begin(), m_activeWorkers.end(),
                           [&tracked](const QPointer<QThread>& w) { return w.isNull() || w == tracked; }),
            m_activeWorkers.end());
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void BentStepWorkflowController::setExportActions(QAction* straightAction,
                                                  QAction* ybcAction,
                                                  QAction* reportAction)
{
    m_exportBentStraightAction = straightAction;
    m_exportBentYbcAction = ybcAction;
    m_exportBentReportAction = reportAction;
}

void BentStepWorkflowController::setFeatureListWidgets(QDockWidget* dock, TubeFeatureListPanel* panel)
{
    m_tubeFeatureListDock = dock;
    m_tubeFeatureListPanel = panel;
}

void BentStepWorkflowController::setExportActionsEnabled(bool straightEnabled,
                                                         bool ybcEnabled,
                                                         bool reportEnabled)
{
    if (m_exportBentStraightAction) m_exportBentStraightAction->setEnabled(straightEnabled);
    if (m_exportBentYbcAction) m_exportBentYbcAction->setEnabled(ybcEnabled);
    if (m_exportBentReportAction) m_exportBentReportAction->setEnabled(reportEnabled);
}

QString BentStepWorkflowController::chooseSafeExportPath(const QString& title,
                                                         const QString& filter,
                                                         const QString& selfOverwriteWarning) const
{
    const QString path = QFileDialog::getSaveFileName(m_parentWidget, title, QString(), filter);
    if (path.isEmpty()) return {};
    if (!TubeCAD::App::isSafeExportTarget(m_bentInputStepPath, path)) {
        QMessageBox::warning(m_parentWidget, title, selfOverwriteWarning);
        return {};
    }
    if (QFileInfo::exists(path) &&
        QMessageBox::question(m_parentWidget, tr("Overwrite output"),
            tr("The output file already exists. Overwrite it?")) != QMessageBox::Yes) {
        return {};
    }
    return path;
}

void BentStepWorkflowController::onImportBentStep()
{
    const QString inputStepPath = QFileDialog::getOpenFileName(
        m_parentWidget, tr("Import Bent STEP"), QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)"));
    if (inputStepPath.isEmpty()) return;

    if (!m_tubeSession) {
        m_tubeSession = std::make_unique<TubeCAD::App::TubeConversionSession>();
    }

    QFile sourceFile(inputStepPath);
    QByteArray sourceBytes;
    if (sourceFile.open(QIODevice::ReadOnly)) {
        sourceBytes = sourceFile.readAll();
    }
    m_bentInputStepPath = inputStepPath;
    m_bentSourceFingerprint = TubeCAD::App::sourceFingerprint(sourceBytes);
    m_bentStraightOutput = {};
    m_bentDatum = {};
    m_bentYbc = {};
    m_bentOuterRadiusMm = 0.0;
    m_bentExportRevision = -1;
    setExportActionsEnabled(false, false, false);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const TubeCAD::Import::StepLoadResult loaded =
        TubeCAD::Import::StepUnitNormalizer().load(inputStepPath);
    QApplication::restoreOverrideCursor();

    m_tubeSession->setSource(loaded);
#ifdef TUBECAD_NEW_MODEL
    if (m_vtkWidget) {
        m_vtkWidget->clearTubeOverlays();
        m_vtkWidget->clearSolidWorksPayloadPreview();
    }
#endif
    if (!loaded.success || loaded.shape.IsNull()) {
        emit statusMessage(tr("Bent STEP import failed."));
        QMessageBox::critical(m_parentWidget, tr("Import Bent STEP"),
            loaded.errorMessage.isEmpty() ? tr("Failed to read STEP file.") : loaded.errorMessage);
        return;
    }

    // Display (and mesh) the source on the UI thread before the worker starts,
    // so the worker only reads the shape and never races the mesher.
#ifdef TUBECAD_NEW_MODEL
    if (m_vtkWidget) {
        m_vtkWidget->setPreviewSourceShape(loaded.shape);
        m_vtkWidget->resetCamera();
    }
#endif
    emit bentStepImported(QFileInfo(inputStepPath).fileName());

    const int revision = m_tubeSession->sessionRevision();
    const TopoDS_Shape shape = m_tubeSession->sourceShape();
    const TubeCAD::Tube::ToleranceProfile tol = m_tubeSession->tolerances();
    m_tubeSession->beginAnalysis();
    emit statusMessage(tr("Analyzing bent tube (%1)...").arg(loaded.detectedUnit));

    QPointer<BentStepWorkflowController> self(this);
    QThread* worker = QThread::create([self, shape, tol, revision]() {
        BentStepAnalysis analysis = analyzeBentStep(shape, tol);
        if (auto* app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, [self, revision, analysis = std::move(analysis)]() {
            if (!self || !self->m_tubeSession) return;
            if (!self->m_tubeSession->applyAnalysisOutcome(revision, analysis.outcome)) return;

            self->m_bentExportRevision = revision;
            if (self->m_exportBentReportAction) self->m_exportBentReportAction->setEnabled(true);

            const QString status = conversionStatusName(analysis.outcome);
            if (analysis.outcome != TubeCAD::App::ConversionStatus::NeedsDatumConfirmation) {
                emit self->statusMessage(tr("Bent tube analysis: %1 — export locked.").arg(status));
                QString text = tr("Status: %1\n\n%2").arg(status, analysis.message);
                if (!analysis.warnings.isEmpty()) {
                    text += tr("\n\nWarnings:\n%1").arg(analysis.warnings.join(QStringLiteral("\n")));
                }
                QMessageBox::warning(self->m_parentWidget, tr("Import Bent STEP"), text);
                return;
            }

            self->m_bentDatum = analysis.datum;
            self->m_bentOuterRadiusMm = analysis.outerRadiusMm;
            self->m_bentYbc = TubeCAD::Tube::YbcCalculator().calculate(analysis.segments, analysis.datum);
            self->m_bentExportRevision = revision;
            if (self->m_exportBentYbcAction) {
                self->m_exportBentYbcAction->setEnabled(analysis.datum.ybcExportable && self->m_bentYbc.success);
            }
            if (self->m_exportBentReportAction) self->m_exportBentReportAction->setEnabled(true);

            const double chordMm = self->m_tubeSession->tolerances().samplingChordMm;
            const auto markers = TubeCAD::Tube::buildBendMarkers(analysis.segments);
#ifdef TUBECAD_NEW_MODEL
            if (self->m_vtkWidget) {
                self->m_vtkWidget->setCenterlineOverlay(
                    TubeCAD::Tube::sampleCenterlinePolyline(analysis.segments, chordMm));
                self->m_vtkWidget->setBendMarkers(markers, analysis.outerRadiusMm);
                self->m_vtkWidget->setDatumOverlay(
                    analysis.datum,
                    TubeCAD::Tube::sampleThetaZeroLine(analysis.segments, analysis.datum.angularZero,
                                                       analysis.outerRadiusMm, chordMm),
                    analysis.outerRadiusMm);
            }
#endif
            emit self->statusMessage(
                tr("Bent tube: OD R=%1 mm, L=%2 mm, %3 bend(s), datum %4 — confirm datum to convert.")
                    .arg(analysis.outerRadiusMm, 0, 'f', 3)
                    .arg(analysis.totalLengthMm, 0, 'f', 3)
                    .arg(markers.size())
                    .arg(analysis.datum.datumEndIndex == 0 ? QStringLiteral("A") : QStringLiteral("B")));
            }, Qt::QueuedConnection);
        }
    });
    startTrackedWorker(worker);
}

void BentStepWorkflowController::onConvertBentToStraight()
{
    if (!m_tubeSession || m_tubeSession->sourceShape().IsNull()) {
        QMessageBox::warning(m_parentWidget, tr("Convert Bent STEP"),
            tr("Import a bent STEP tube before converting it."));
        return;
    }
    if (m_tubeSession->status() != TubeCAD::App::ConversionStatus::NeedsDatumConfirmation &&
        m_tubeSession->status() != TubeCAD::App::ConversionStatus::ReadyToConvert) {
        QMessageBox::warning(m_parentWidget, tr("Convert Bent STEP"),
            tr("The imported tube is not ready to convert."));
        return;
    }

    if (!m_tubeSession->datumConfirmed()) {
        const auto answer = QMessageBox::question(
            m_parentWidget, tr("Confirm datum A"),
            tr("Use the displayed end A and theta=0 datum for this conversion?"));
        if (answer != QMessageBox::Yes) return;
        m_tubeSession->confirmDatum(true);
    }

    const int revision = m_tubeSession->sessionRevision();
    const TopoDS_Shape sourceShape = m_tubeSession->sourceShape();
    const TubeCAD::Tube::ToleranceProfile tol = m_tubeSession->tolerances();
    m_tubeSession->beginAnalysis();
    emit statusMessage(tr("Converting bent tube to straight preview..."));

    QPointer<BentStepWorkflowController> self(this);
    QThread* worker = QThread::create([self, sourceShape, tol, revision]() {
        BentStepConversion conversion = convertBentStep(sourceShape, tol, true);
        if (auto* app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, [self, revision, conversion = std::move(conversion)]() {
            if (!self || !self->m_tubeSession) return;
            if (!self->m_tubeSession->acceptResult(revision, conversion.output)) return;

            self->m_bentStraightOutput = conversion.output;
            self->m_bentDatum = conversion.datum;
            self->m_bentYbc = conversion.ybc;
            self->m_bentExportRevision = revision;
            const auto exportState = TubeCAD::App::exportActionAvailability(
                true, conversion.output.laserExportEligible,
                conversion.datum.ybcExportable, conversion.ybc.success);
            self->setExportActionsEnabled(
                exportState.straightSurface, exportState.ybc, exportState.report);

            if (self->m_tubeFeatureListPanel && self->m_tubeFeatureListDock) {
                self->m_tubeFeatureListPanel->setFeatures(conversion.mapping.features, conversion.segments);
                self->m_tubeFeatureListDock->show();
            }

            if (conversion.output.shape.IsNull()) {
                emit self->statusMessage(tr("Straight preview could not be built."));
                QMessageBox::warning(self->m_parentWidget, tr("Convert Bent STEP"),
                    conversion.warnings.isEmpty()
                        ? tr("No analytic straight OD preview was produced.")
                        : conversion.warnings.join(QStringLiteral("\n")));
                return;
            }

            Bnd_Box sourceBounds;
            Bnd_Box straightBounds;
            BRepBndLib::AddOptimal(self->m_tubeSession->sourceShape(), sourceBounds,
                                   Standard_False, Standard_False);
            BRepBndLib::AddOptimal(conversion.output.shape, straightBounds,
                                   Standard_False, Standard_False);
            const gp_Trsf transform = TubeCAD::Viewer::previewTransformFor(
                sourceBounds, straightBounds, 40.0);
#ifdef TUBECAD_NEW_MODEL
            if (self->m_vtkWidget) {
                self->m_vtkWidget->setFeatureCorrespondence(conversion.mapping.features, transform);
                self->m_vtkWidget->setPreviewStraightShape(conversion.output.shape, transform);
                self->m_vtkWidget->resetCamera();
            }
#endif
            const QString summary = conversion.output.laserExportEligible
                ? tr("Straight analytic OD preview is ready in memory.")
                : tr("Straight preview has completeness warnings; export remains locked.");
            emit self->bentStepConverted(summary);
            emit self->statusMessage(summary);
            }, Qt::QueuedConnection);
        }
    });
    startTrackedWorker(worker);
}

void BentStepWorkflowController::onExportBentStraightSurface()
{
    if (!m_tubeSession || !m_bentStraightOutput.laserExportEligible ||
        m_bentExportRevision != m_tubeSession->sessionRevision()) {
        QMessageBox::warning(m_parentWidget, tr("Export Straight Surface"),
            tr("Straight surface export is not available for the current result."));
        return;
    }
    const QString path = chooseSafeExportPath(
        tr("Export Straight Surface"),
        tr("STEP Files (*.step *.stp);;All Files (*.*)"),
        tr("Output STEP must not overwrite the imported STEP file."));
    if (path.isEmpty()) return;

    QStringList warnings;
    if (!TubeCAD::Export::StraightTubeStepWriter().writeStep(
            m_bentStraightOutput.shape, {}, path, false, warnings)) {
        QMessageBox::critical(m_parentWidget, tr("Export Straight Surface"),
            warnings.join(QStringLiteral("\n")));
        return;
    }
    const QJsonObject metadata = TubeCAD::App::makeExportMetadata(
        m_bentSourceFingerprint, m_bentExportRevision, m_bentDatum);
    QFile metadataFile(path + QStringLiteral(".metadata.json"));
    if (!metadataFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        metadataFile.write(QJsonDocument(metadata).toJson(QJsonDocument::Indented)) < 0) {
        QMessageBox::critical(m_parentWidget, tr("Export Straight Surface"),
            tr("STEP was written but its paired metadata sidecar could not be written."));
        return;
    }
    emit statusMessage(tr("Exported straight surface: %1").arg(QFileInfo(path).fileName()));
}

void BentStepWorkflowController::onExportBentYbc()
{
    if (!m_tubeSession || !m_bentYbc.success || !m_bentDatum.ybcExportable ||
        m_bentExportRevision != m_tubeSession->sessionRevision()) {
        QMessageBox::warning(m_parentWidget, tr("Export YBC"),
            tr("YBC export is not available for the current datum/result."));
        return;
    }
    const QString path = chooseSafeExportPath(
        tr("Export YBC"),
        tr("JSON Files (*.json);;All Files (*.*)"),
        tr("Output JSON must not overwrite the imported STEP file."));
    if (path.isEmpty()) return;

    TubeCAD::Tube::YbcExportOptions options;
    options.diameterMm = m_bentOuterRadiusMm * 2.0;
    auto built = TubeCAD::Tube::YbcCompatibilityExporter().buildJson(m_bentYbc, options);
    built.json.insert(QStringLiteral("exportMetadata"),
                      TubeCAD::App::makeExportMetadata(
                          m_bentSourceFingerprint, m_bentExportRevision, m_bentDatum));
    QString error;
    if (!TubeCAD::Tube::YbcCompatibilityExporter().writeJson(built, path, error)) {
        QMessageBox::critical(m_parentWidget, tr("Export YBC"), error);
        return;
    }
    emit statusMessage(tr("Exported YBC: %1").arg(QFileInfo(path).fileName()));
}

void BentStepWorkflowController::onExportBentReport()
{
    if (!m_tubeSession || m_bentExportRevision != m_tubeSession->sessionRevision()) {
        QMessageBox::warning(m_parentWidget, tr("Export Report"),
            tr("No current bent-tube analysis report is available."));
        return;
    }
    const QString path = chooseSafeExportPath(
        tr("Export Report"),
        tr("JSON Files (*.json);;All Files (*.*)"),
        tr("Output JSON must not overwrite the imported STEP file."));
    if (path.isEmpty()) return;

    auto report = TubeCAD::Export::StraightConversionReport().buildReport(
        m_bentStraightOutput, {}, {}, m_tubeSession->tolerances());
    report.insert(QStringLiteral("exportMetadata"),
                  TubeCAD::App::makeExportMetadata(
                      m_bentSourceFingerprint, m_bentExportRevision, m_bentDatum));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write(QJsonDocument(report).toJson(QJsonDocument::Indented)) < 0) {
        QMessageBox::critical(m_parentWidget, tr("Export Report"),
            tr("Failed to write report: %1").arg(path));
        return;
    }
    emit statusMessage(tr("Exported report: %1").arg(QFileInfo(path).fileName()));
}

void BentStepWorkflowController::onConvertStepOnlyTube()
{
    const QString inputStepPath = QFileDialog::getOpenFileName(
        m_parentWidget, tr("Convert STEP-only Tube"), QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)"));
    if (inputStepPath.isEmpty()) return;

    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString debugRoot = findProjectRootForDebugOutput().filePath(QStringLiteral("debug_output/step_only_ui"));
    const QString debugFolder = QDir(debugRoot).filePath(timestamp);
    if (!QDir().mkpath(debugFolder)) {
        QMessageBox::critical(m_parentWidget, tr("STEP-only Tube Conversion"),
            tr("Failed to create debug output folder:\n%1").arg(debugFolder));
        return;
    }

    const QString packageInputPath = QDir(debugFolder).filePath(QStringLiteral("input.step"));
    QString conversionInputPath = inputStepPath;
    QStringList packageWarnings;
    if (QFileInfo::exists(packageInputPath)) QFile::remove(packageInputPath);
    if (QFile::copy(inputStepPath, packageInputPath)) {
        conversionInputPath = packageInputPath;
    } else {
        packageWarnings << tr("Failed to copy input STEP into debug package; conversion used original input path.");
    }

    emit statusMessage(tr("Converting STEP-only tube..."));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    TubeCAD::Import::StepOnlyTubeUnfolder unfolder;
    TubeCAD::Import::StepOnlyUnfoldOptions options;
    TubeCAD::Import::StepOnlyUnfoldResult packagedResult =
        unfolder.unfold(conversionInputPath, debugFolder, options);
    QApplication::restoreOverrideCursor();

    packagedResult.warnings += packageWarnings;
    writeStepOnlyUiDebugFiles(debugFolder, inputStepPath, conversionInputPath, packagedResult);

    if (!packagedResult.success) {
        emit statusMessage(tr("STEP-only conversion failed."));
        QString message = packagedResult.errorMessage.isEmpty()
            ? tr("STEP-only conversion failed.")
            : packagedResult.errorMessage;
        message += tr("\n\nDebug package:\n%1").arg(debugFolder);
        if (!packagedResult.warnings.isEmpty()) {
            message += tr("\n\nWarnings:\n%1").arg(packagedResult.warnings.join(QStringLiteral("\n")));
        }
        QMessageBox::critical(m_parentWidget, tr("STEP-only Tube Conversion"), message);
        return;
    }

    emit statusMessage(tr("STEP-only tube converted."));
    QString message = tr("STEP-only conversion succeeded.\n\n"
                         "Input:\n%1\n\nOutput STEP:\n%2\n\nReport:\n%3\n\nDebug package:\n%4\n\n"
                         "OD faces: %5\nTrim loops: %6\nCam-safe: %7\n"
                         "Cam-safe faces: %8\nCam-safe cylindrical surfaces: %9")
        .arg(inputStepPath, packagedResult.outputStepPath, packagedResult.outputReportPath, debugFolder)
        .arg(packagedResult.analysisReport.odFaceCount)
        .arg(packagedResult.analysisReport.trimLoopCount)
        .arg(packagedResult.camSafe ? tr("true") : tr("false"))
        .arg(packagedResult.camSafeFaceCount)
        .arg(packagedResult.camSafeCylindricalSurfaceCount);
    if (!packagedResult.warnings.isEmpty()) {
        message += tr("\n\nWarnings:\n%1").arg(packagedResult.warnings.join(QStringLiteral("\n")));
    }
    QMessageBox::information(m_parentWidget, tr("STEP-only Tube Conversion"), message);
}
