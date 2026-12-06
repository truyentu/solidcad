/**
 * @file SolidWorksPayloadController.cpp
 * @brief SolidWorks tube payload import and straight-notched export workflow
 */

#include "SolidWorksPayloadController.h"

#include "core/export/StraightNotchedTubeExporter.h"
#include "core/import/solidworks/SolidWorksTubePayloadConverter.h"
#include "core/import/solidworks/SolidWorksTubePayloadReader.h"
#include "core/occt/RollCageProject.h"
#include "viewer/VTKViewerWidget.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QWidget>

#include <TopoDS_Shape.hxx>

SolidWorksPayloadController::SolidWorksPayloadController(QWidget* parentWidget,
                                                         VTKViewerWidget* vtkWidget,
                                                         RollCageProject* rollCageProject,
                                                         QObject* parent)
    : QObject(parent)
    , m_parentWidget(parentWidget)
    , m_vtkWidget(vtkWidget)
    , m_rollCageProject(rollCageProject)
{
}

void SolidWorksPayloadController::setRollCageProject(RollCageProject* project)
{
    m_rollCageProject = project;
}

void SolidWorksPayloadController::onImportSolidWorksTubePayload()
{
    const QString folderPath = QFileDialog::getExistingDirectory(
        m_parentWidget,
        tr("Import SolidWorks Tube Payload"),
        QString());
    if (folderPath.isEmpty()) {
        return;
    }

    using namespace TubeCAD::Import::SolidWorks;
    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(folderPath, error);
    if (!payload) {
        QMessageBox::critical(m_parentWidget, tr("SolidWorks Tube Payload"), error);
        return;
    }

    TopoDS_Shape sourceShape = reader.importStepShape(payload->stepPath, error);
    if (sourceShape.IsNull()) {
        QMessageBox::critical(m_parentWidget, tr("SolidWorks Tube Payload"), error);
        return;
    }

    SolidWorksTubePayloadConverter converter;
    auto tube = converter.toTubeMember(*payload, sourceShape, error);
    if (!tube) {
        QMessageBox::critical(m_parentWidget, tr("SolidWorks Tube Payload"), error);
        return;
    }

    RollCageProject project;
    project.addTube(*tube);

    const QString safeTubeName = payload->tubeName.isEmpty()
        ? QStringLiteral("solidworks_tube")
        : payload->tubeName;
    const QString outputBase = QDir(folderPath).filePath(safeTubeName + QStringLiteral("_straight"));

    TubeCAD::Export::StraightExportOptions options;
    options.writeStep = true;
    options.writeStl = false;
    options.writeReport = true;
    // Avoid STEP-edge fallback scanning for SolidWorks payloads. It is expensive
    // and treats normal tube seams as notch candidates. Explicit TubeNotch_*
    // boundary loops are safe because the macro already identified them.
    options.extractNotches = !tube->explicitNotchLoops.empty();

    TubeCAD::Export::StraightNotchedTubeExporter exporter;
    const auto result = exporter.exportTube(project, tube->id, outputBase, options);
    if (!result.success) {
        QMessageBox::critical(m_parentWidget,
            tr("SolidWorks Tube Payload"),
            result.errorMessage.isEmpty() ? tr("Straight tube export failed.") : result.errorMessage);
        return;
    }

    const QString straightStepPath = outputBase + QStringLiteral(".step");
    TopoDS_Shape straightShape = reader.importStepShape(straightStepPath, error);
#ifdef TUBECAD_NEW_MODEL
    if (m_vtkWidget) {
        m_vtkWidget->clearSolidWorksPayloadPreview();
        m_vtkWidget->setPreviewSourceShape(sourceShape);
        if (!straightShape.IsNull()) {
            m_vtkWidget->setPreviewStraightShape(straightShape);
        }
    }
#endif

    emit payloadImported(safeTubeName);
    emit statusMessage(tr("Imported SolidWorks tube payload and generated straight output."));
    QString message = tr("Generated straight tube outputs:\n%1")
        .arg(result.outputFiles.join(QStringLiteral("\n")));
    if (straightShape.IsNull() && !error.isEmpty()) {
        message += tr("\n\nPreview warning:\n%1").arg(error);
    }
    if (!result.warnings.isEmpty()) {
        message += tr("\n\nWarnings:\n%1").arg(result.warnings.join(QStringLiteral("\n")));
    }
    QMessageBox::information(m_parentWidget, tr("SolidWorks Tube Payload"), message);
}

void SolidWorksPayloadController::onExportSelectedStraightNotchedTube()
{
    if (!m_rollCageProject) {
        QMessageBox::warning(m_parentWidget, tr("Straight Tube Export"),
            tr("No roll cage project is loaded."));
        return;
    }

    const TubeMember* selectedTube = nullptr;
    for (const TubeMember& tube : m_rollCageProject->tubes()) {
        if (tube.isSelected) {
            selectedTube = &tube;
            break;
        }
    }

    if (!selectedTube) {
        QMessageBox::warning(m_parentWidget, tr("Straight Tube Export"),
            tr("Select a built tube before exporting."));
        return;
    }

    if (!selectedTube->isBuilt) {
        QMessageBox::warning(m_parentWidget, tr("Straight Tube Export"),
            tr("Tube '%1' must be built before straight export.").arg(selectedTube->name));
        return;
    }

    const QString filePath = QFileDialog::getSaveFileName(
        m_parentWidget,
        tr("Straight Tube Export"),
        QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)"));
    if (filePath.isEmpty()) {
        return;
    }

    TubeCAD::Export::StraightExportOptions options;
    options.writeStep = true;
    options.writeStl = false;
    options.writeReport = true;

    TubeCAD::Export::StraightNotchedTubeExporter exporter;
    const auto result = exporter.exportTube(*m_rollCageProject, selectedTube->id, filePath, options);
    if (!result.success) {
        QMessageBox::critical(m_parentWidget, tr("Straight Tube Export"),
            result.errorMessage.isEmpty() ? tr("Straight tube export failed.") : result.errorMessage);
        return;
    }

    emit statusMessage(QString("Exported straight tube: %1").arg(QFileInfo(filePath).fileName()));
    QString message = tr("Straight tube export completed.\n\nOutputs:\n%1")
        .arg(result.outputFiles.join(QStringLiteral("\n")));
    if (!result.warnings.isEmpty()) {
        message += tr("\n\nWarnings:\n%1").arg(result.warnings.join(QStringLiteral("\n")));
    }
    QMessageBox::information(m_parentWidget, tr("Straight Tube Export"), message);
}

void SolidWorksPayloadController::onExportAllStraightNotchedTubes()
{
    if (!m_rollCageProject) {
        QMessageBox::warning(m_parentWidget, tr("Straight Tube Export"),
            tr("No roll cage project is loaded."));
        return;
    }

    const QString folderPath = QFileDialog::getExistingDirectory(
        m_parentWidget,
        tr("Straight Tube Export"),
        QString());
    if (folderPath.isEmpty()) {
        return;
    }

    TubeCAD::Export::StraightExportOptions options;
    options.writeStep = true;
    options.writeStl = false;
    options.writeReport = true;

    TubeCAD::Export::StraightNotchedTubeExporter exporter;
    const auto result = exporter.exportAll(*m_rollCageProject, folderPath, options);
    if (!result.success) {
        QMessageBox::critical(m_parentWidget, tr("Straight Tube Export"),
            result.errorMessage.isEmpty() ? tr("Straight tube batch export failed.") : result.errorMessage);
        return;
    }

    emit statusMessage(QString("Exported straight tube batch: %1 files").arg(result.outputFiles.size()));
    QString message = tr("Straight tube batch export completed.\n\nOutputs:\n%1")
        .arg(result.outputFiles.join(QStringLiteral("\n")));
    if (!result.warnings.isEmpty()) {
        message += tr("\n\nWarnings:\n%1").arg(result.warnings.join(QStringLiteral("\n")));
    }
    QMessageBox::information(m_parentWidget, tr("Straight Tube Export"), message);
}
