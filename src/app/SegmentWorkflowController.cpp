/**
 * @file SegmentWorkflowController.cpp
 * @brief Interactive segment mode (line, arc, tangent arc, undo/redo, STEP export)
 */

#include "SegmentWorkflowController.h"

#include "TubePanelController.h"
#include "commands/TubeCommands.h"
#include "core/occt/TubeBuilder.h"
#include "viewer/SegmentManager.h"
#include "viewer/VTKViewerWidget.h"

#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QUndoStack>
#include <QWidget>

SegmentWorkflowController::SegmentWorkflowController(QWidget* parentWidget,
                                                     VTKViewerWidget* vtkWidget,
                                                     SegmentManager* segmentManager,
                                                     TubeBuilder* tubeBuilder,
                                                     TubePanelController* tubePanel,
                                                     CurrentFileProvider currentFileProvider,
                                                     QObject* parent)
    : QObject(parent)
    , m_parentWidget(parentWidget)
    , m_vtkWidget(vtkWidget)
    , m_segmentManager(segmentManager)
    , m_tubeBuilder(tubeBuilder)
    , m_tubePanel(tubePanel)
    , m_currentFileProvider(std::move(currentFileProvider))
{
    bindPanelControls();
    bindSegmentManagerSignals();
}

void SegmentWorkflowController::setUndoStack(QUndoStack* undoStack)
{
    m_undoStack = undoStack;
}

void SegmentWorkflowController::bindPanelControls()
{
    if (!m_tubePanel) return;
    if (auto* combo = m_tubePanel->segmentModeCombo()) {
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &SegmentWorkflowController::onSegmentModeChanged);
    }
    if (auto* btn = m_tubePanel->createLineButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onCreateLineSegment);
    }
    if (auto* btn = m_tubePanel->createArcButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onCreateArcSegment);
    }
    if (auto* btn = m_tubePanel->createTangentArcButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onCreateTangentArc);
    }
    if (auto* btn = m_tubePanel->deletePointButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onDeleteSelectedPoint);
    }
    if (auto* btn = m_tubePanel->clearSegmentsButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onClearAllSegments);
    }
    if (auto* btn = m_tubePanel->exportSegmentsButton()) {
        connect(btn, &QPushButton::clicked, this, &SegmentWorkflowController::onExportSegmentsSTEP);
    }
}

void SegmentWorkflowController::bindSegmentManagerSignals()
{
    if (!m_segmentManager) return;

    connect(m_segmentManager, &SegmentManager::pointAdded, this, [this](int index) {
        updateSegmentButtons();
        emit statusMessage(QStringLiteral("Added segment point #%1").arg(index + 1));
    });

    connect(m_segmentManager, &SegmentManager::selectionChanged, this, [this](int index) {
        if (m_tubePanel && m_tubePanel->deletePointButton()) {
            m_tubePanel->deletePointButton()->setEnabled(index >= 0);
        }
        updateSegmentButtons();
    });

    connect(m_segmentManager, &SegmentManager::multiSelectionChanged,
            this, [this](const std::vector<int>& selected) {
        if (m_tubePanel) {
            if (auto* b = m_tubePanel->createLineButton()) b->setEnabled(selected.size() == 2);
            if (auto* b = m_tubePanel->createArcButton()) b->setEnabled(selected.size() == 3);
            if (auto* b = m_tubePanel->createTangentArcButton()) b->setEnabled(selected.size() == 2);
        }
        if (selected.size() > 1) {
            QString pts;
            for (size_t i = 0; i < selected.size(); ++i) {
                if (i > 0) pts += QStringLiteral(", ");
                pts += QString::number(selected[i] + 1);
            }
            emit statusMessage(QStringLiteral("Selected %1 points: [%2]").arg(selected.size()).arg(pts));
        }
    });

    connect(m_segmentManager, &SegmentManager::segmentCreated, this, [this](int index) {
        updateSegmentButtons();
        if (m_tubePanel && m_tubePanel->exportSegmentsButton()) {
            m_tubePanel->exportSegmentsButton()->setEnabled(m_segmentManager->segmentCount() > 0);
        }
        emit segmentCreated(index);
        emit statusMessage(QStringLiteral("Created segment #%1").arg(index + 1));
    });
}

void SegmentWorkflowController::onSegmentModeChanged(int index)
{
    if (m_vtkWidget) {
        m_vtkWidget->setSegmentModeEnabled(index >= 0);
    }
    if (m_segmentManager && m_tubePanel) {
        m_segmentManager->setTubeRadius(m_tubePanel->outerDiameter() / 2.0);
    }
    const QString label = (m_tubePanel && m_tubePanel->segmentModeCombo())
        ? m_tubePanel->segmentModeCombo()->currentText()
        : QString::number(index);
    emit statusMessage(QStringLiteral("Segment mode: %1").arg(label));
}

void SegmentWorkflowController::updateSegmentButtons()
{
    if (!m_segmentManager || !m_tubePanel) return;
    const int selectionCount = m_segmentManager->selectionCount();
    if (auto* b = m_tubePanel->createLineButton()) b->setEnabled(selectionCount == 2);
    if (auto* b = m_tubePanel->createArcButton()) b->setEnabled(selectionCount == 3);
    if (auto* b = m_tubePanel->createTangentArcButton()) b->setEnabled(selectionCount == 2);
    if (auto* b = m_tubePanel->deletePointButton()) b->setEnabled(m_segmentManager->selectedPoint() >= 0);
}

void SegmentWorkflowController::onCreateLineSegment()
{
    if (!m_segmentManager || !m_undoStack) return;
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 2) {
        QMessageBox::warning(m_parentWidget, tr("Create Line"),
            tr("Please select exactly 2 points to create a line segment.\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    const int p1 = selected[0];
    const int p2 = selected[1];
    auto* cmd = new CreateLineSegmentCommand(m_segmentManager, p1, p2);
    m_undoStack->push(cmd);

    const int segIdx = cmd->createdSegmentIndex();
    if (segIdx >= 0) {
        emit statusMessage(QStringLiteral("Created line segment #%1 from points %2 to %3")
            .arg(segIdx + 1).arg(p1 + 1).arg(p2 + 1));
        m_segmentManager->clearSelection();
        if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    }
}

void SegmentWorkflowController::onCreateArcSegment()
{
    if (!m_segmentManager || !m_undoStack) return;
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 3) {
        QMessageBox::warning(m_parentWidget, tr("Create Arc"),
            tr("Please select exactly 3 points to create an arc segment.\n"
               "Points should be: start, middle (on arc), end.\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    const int p1 = selected[0];
    const int p2 = selected[1];
    const int p3 = selected[2];
    auto* cmd = new CreateArcSegmentCommand(m_segmentManager, p1, p2, p3);
    m_undoStack->push(cmd);

    const int segIdx = cmd->createdSegmentIndex();
    if (segIdx >= 0) {
        emit statusMessage(QStringLiteral("Created arc segment #%1 through points %2, %3, %4")
            .arg(segIdx + 1).arg(p1 + 1).arg(p2 + 1).arg(p3 + 1));
        m_segmentManager->clearSelection();
        if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    } else {
        QMessageBox::warning(m_parentWidget, tr("Create Arc"),
            tr("Failed to create arc - points may be collinear."));
    }
}

void SegmentWorkflowController::onCreateTangentArc()
{
    if (!m_segmentManager || !m_undoStack) return;
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 2) {
        QMessageBox::warning(m_parentWidget, tr("Create Tangent Arc"),
            tr("Please select exactly 2 points to create a tangent arc.\n\n"
               "The 2 points must be endpoints of different line segments.\n"
               "The arc will connect these endpoints with tangent continuity.\n\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    const int p1 = selected[0];
    const int p2 = selected[1];
    double bendRadius = m_tubePanel ? m_tubePanel->bendRadius() : 75.0;
    if (bendRadius <= 0.0 && m_tubePanel) bendRadius = m_tubePanel->outerDiameter();

    auto* cmd = new CreateTangentArcCommand(m_segmentManager, p1, p2, bendRadius);
    m_undoStack->push(cmd);

    const int arcIdx = cmd->createdSegmentIndex();
    if (arcIdx >= 0) {
        emit statusMessage(QStringLiteral("Created tangent arc #%1 between points %2 and %3 (R=%4)")
            .arg(arcIdx + 1).arg(p1 + 1).arg(p2 + 1).arg(bendRadius, 0, 'f', 1));
        m_segmentManager->clearSelection();
        if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    } else {
        QMessageBox::warning(m_parentWidget, tr("Create Tangent Arc"),
            tr("Failed to create tangent arc.\n\nPossible reasons:\n"
               "- Selected points are not endpoints of line segments\n"
               "- Points are on the same segment\n- Lines are parallel or collinear"));
    }
}

void SegmentWorkflowController::onDeleteSelectedPoint()
{
    if (!m_segmentManager || !m_undoStack) return;
    const int selected = m_segmentManager->selectedPoint();
    if (selected >= 0) {
        m_undoStack->push(new RemovePointCommand(m_segmentManager, selected));
        if (m_tubePanel && m_tubePanel->deletePointButton()) {
            m_tubePanel->deletePointButton()->setEnabled(false);
        }
        emit statusMessage(QStringLiteral("Deleted point #%1").arg(selected + 1));
        if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    }
}

void SegmentWorkflowController::onClearAllSegments()
{
    if (!m_segmentManager || !m_undoStack) return;
    m_undoStack->push(new ClearAllCommand(m_segmentManager));
    if (m_tubePanel) {
        if (auto* b = m_tubePanel->deletePointButton()) b->setEnabled(false);
        if (auto* b = m_tubePanel->createLineButton()) b->setEnabled(false);
        if (auto* b = m_tubePanel->createArcButton()) b->setEnabled(false);
        if (auto* b = m_tubePanel->createTangentArcButton()) b->setEnabled(false);
        if (auto* b = m_tubePanel->exportSegmentsButton()) b->setEnabled(false);
    }
    emit statusMessage(QStringLiteral("Cleared all segments and points"));
    if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

void SegmentWorkflowController::onExportSegmentsSTEP()
{
    if (!m_segmentManager || !m_tubeBuilder) return;
    const auto segments = m_segmentManager->getSegmentsForExport();
    if (segments.empty()) {
        QMessageBox::warning(m_parentWidget, tr("Export Segments"),
            tr("No segments to export. Create Line and Arc segments first."));
        return;
    }

    if (m_tubePanel) {
        m_tubeBuilder->setOuterDiameter(m_tubePanel->outerDiameter());
        m_tubeBuilder->setDefaultBendRadius(m_tubePanel->bendRadius());
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (!m_tubeBuilder->buildSolidPipeFromSegments(segments)) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(m_parentWidget, tr("Build Error"),
            tr("Failed to build solid pipe from segments:\n%1")
                .arg(QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }
    QApplication::restoreOverrideCursor();

    QString defaultName = QStringLiteral("tube_from_segments.step");
    const QString currentFile = m_currentFileProvider ? m_currentFileProvider() : QString();
    if (!currentFile.isEmpty()) {
        defaultName = QFileInfo(currentFile).baseName() + QStringLiteral("_segments.step");
    }

    const QString filePath = QFileDialog::getSaveFileName(
        m_parentWidget, tr("Export Tube to STEP"), defaultName,
        tr("STEP Files (*.step *.stp)"));
    if (filePath.isEmpty()) return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool exported = m_tubeBuilder->exportSTEP(filePath.toStdString());
    QApplication::restoreOverrideCursor();

    if (exported) {
        emit statusMessage(QStringLiteral("Exported tube to: %1").arg(filePath));
        QMessageBox::information(m_parentWidget, tr("Export Complete"),
            tr("Tube exported successfully to:\n%1").arg(filePath));
    } else {
        QMessageBox::critical(m_parentWidget, tr("Export Error"),
            tr("Failed to export STEP file:\n%1")
                .arg(QString::fromStdString(m_tubeBuilder->lastError())));
    }
}
