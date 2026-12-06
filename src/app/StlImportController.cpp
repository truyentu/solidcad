/**
 * @file StlImportController.cpp
 * @brief Implements STL import dialog, async loader progress/completion/error handling, and .stl drag/drop
 */

#include "StlImportController.h"

#include "FusionShellController.h"
#include "TubePanelController.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkStlLoader.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QUrl>
#include <QWidget>

#include <utility>
#include <vtkPolyData.h>

StlImportController::StlImportController(Deps deps, QObject* parent)
    : QObject(parent), m_parentWidget(deps.parentWidget), m_vtkWidget(deps.vtkWidget)
    , m_stlLoader(deps.stlLoader), m_progressBar(deps.progressBar)
    , m_fusionShell(deps.fusionShell), m_tubePanelController(deps.tubePanelController)
    , m_statusCallback(std::move(deps.statusCallback))
    , m_polygonCountCallback(std::move(deps.polygonCountCallback))
    , m_windowTitleCallback(std::move(deps.windowTitleCallback))
    , m_clearScanStateCallback(std::move(deps.clearScanStateCallback))
{
    if (m_stlLoader) {
        connect(m_stlLoader.data(), &StlLoader::loadStarted, this, &StlImportController::onStlLoadStarted);
        connect(m_stlLoader.data(), &StlLoader::loadComplete, this, &StlImportController::onStlLoadComplete);
        connect(m_stlLoader.data(), &StlLoader::loadError, this, &StlImportController::onStlLoadError);
        connect(m_stlLoader.data(), &StlLoader::loadProgress, this, &StlImportController::onStlLoadProgress);
    }
}

StlImportController::~StlImportController() { restoreWaitCursorIfActive(); }

void StlImportController::restoreWaitCursorIfActive()
{
    if (m_stlLoadingActive) { m_stlLoadingActive = false; QApplication::restoreOverrideCursor(); }
}

void StlImportController::clearCurrentFilePath()
{
    m_currentFilePath.clear();
    if (m_stlLoader && m_stlLoader->isLoading()) {
        m_stlLoader->cancelAsync();
    }
    if (m_progressBar) m_progressBar->setVisible(false);
    restoreWaitCursorIfActive();
}

void StlImportController::onImportSTL()
{
    const QString filePath = QFileDialog::getOpenFileName(
        m_parentWidget, tr("Import STL File"), QString(), tr("STL Files (*.stl *.STL);;All Files (*.*)"));
    if (!filePath.isEmpty()) loadSTLFile(filePath);
}

void StlImportController::loadSTLFile(const QString& filePath)
{
    if (!m_stlLoader) return;
    if (m_stlLoader->isLoading()) {
        if (m_statusCallback) m_statusCallback(tr("Already loading an STL file — please wait"));
        return;
    }
    m_currentFilePath = filePath;
    m_stlLoader->loadAsync(filePath);
}

bool StlImportController::handleDragEnterEvent(QDragEnterEvent* event) const
{
    if (!event || !event->mimeData() || !event->mimeData()->hasUrls()) return false;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.toLocalFile().toLower().endsWith(QStringLiteral(".stl"))) { event->acceptProposedAction(); return true; }
    }
    return false;
}

bool StlImportController::handleDropEvent(QDropEvent* event)
{
    if (!event || !event->mimeData() || !event->mimeData()->hasUrls()) return false;
    for (const QUrl& url : event->mimeData()->urls()) {
        const QString filePath = url.toLocalFile();
        if (filePath.toLower().endsWith(QStringLiteral(".stl"))) { loadSTLFile(filePath); return true; }
    }
    return false;
}

void StlImportController::onStlLoadStarted(const QString& filePath)
{
    if (m_progressBar) { m_progressBar->setVisible(true); m_progressBar->setRange(0, 0); }
    if (m_statusCallback) m_statusCallback(QStringLiteral("Loading: %1").arg(QFileInfo(filePath).fileName()));
    if (!m_stlLoadingActive) { m_stlLoadingActive = true; QApplication::setOverrideCursor(Qt::WaitCursor); }
}

void StlImportController::onStlLoadComplete(vtkPolyData* data)
{
    if (m_progressBar) m_progressBar->setVisible(false);
    restoreWaitCursorIfActive();
    if (!data) return;
    if (m_vtkWidget) { m_vtkWidget->setMeshData(data); m_vtkWidget->resetCamera(); }

    const auto& result = m_stlLoader->lastResult();
    const QString fileName = QFileInfo(m_currentFilePath).fileName();
    const qint64 totalMs = static_cast<qint64>(result.loadTimeMs + result.lodBuildTimeMs + 0.5);
    const QString statusMsg = result.wasDecimated
        ? QStringLiteral("Loaded: %1 (%2 raw / %3 LOD — %4 ms)")
              .arg(fileName, FusionShellController::formatCompactTriangleCount(result.originalTriangles),
                   FusionShellController::formatCompactTriangleCount(result.displayTriangles)).arg(totalMs)
        : QStringLiteral("Loaded: %1 (%L2 triangles)").arg(fileName).arg(result.displayTriangles);

    if (m_statusCallback) m_statusCallback(statusMsg);
    if (m_polygonCountCallback) m_polygonCountCallback(result.displayTriangles, result.originalTriangles, result.wasDecimated);
    if (m_tubePanelController) m_tubePanelController->setAutoExtractEnabled(true);
    if (m_fusionShell) m_fusionShell->recordScanLoaded(fileName, result.originalTriangles, result.displayTriangles, result.wasDecimated);
    if (m_windowTitleCallback) m_windowTitleCallback(QStringLiteral("TubeCAD — Scan-Referenced Fabrication CAD — %1").arg(fileName));
}

void StlImportController::onStlLoadProgress(int percent, const QString& stage)
{
    if (m_progressBar) { m_progressBar->setRange(0, 100); m_progressBar->setValue(percent); }
    if (m_statusCallback) m_statusCallback(QStringLiteral("Loading: %1 (%2%)").arg(stage).arg(percent));
}

void StlImportController::onStlLoadError(const QString& error)
{
    if (m_progressBar) m_progressBar->setVisible(false);
    restoreWaitCursorIfActive();
    m_currentFilePath.clear();
    if (m_vtkWidget) m_vtkWidget->clearMesh();
    if (m_clearScanStateCallback) m_clearScanStateCallback();
    if (m_polygonCountCallback) m_polygonCountCallback(0, 0, false);
    QMessageBox::critical(m_parentWidget, tr("Error"), tr("Failed to load STL: %1").arg(error));
    if (m_statusCallback) m_statusCallback(tr("Error loading file"));
}
