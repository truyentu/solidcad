/**
 * @file StlImportController.h
 * @brief Coordinates STL file dialog import, async StlLoader progress/completion/error, and .stl drag/drop
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class FusionShellController;
class QDragEnterEvent;
class QDropEvent;
class QProgressBar;
class QWidget;
class StlLoader;
class TubePanelController;
class VTKViewerWidget;
class vtkPolyData;

class StlImportController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QWidget* parentWidget = nullptr;
        VTKViewerWidget* vtkWidget = nullptr;
        StlLoader* stlLoader = nullptr;
        QProgressBar* progressBar = nullptr;
        FusionShellController* fusionShell = nullptr;
        TubePanelController* tubePanelController = nullptr;
        std::function<void(const QString&)> statusCallback;
        std::function<void(qint64, qint64, bool)> polygonCountCallback;
        std::function<void(const QString&)> windowTitleCallback;
        std::function<void()> clearScanStateCallback;
    };

    explicit StlImportController(Deps deps, QObject* parent = nullptr);
    ~StlImportController() override;

    const QString& currentFilePath() const { return m_currentFilePath; }
    void clearCurrentFilePath();

    void onImportSTL();
    void loadSTLFile(const QString& filePath);
    bool handleDragEnterEvent(QDragEnterEvent* event) const;
    bool handleDropEvent(QDropEvent* event);

private slots:
    void onStlLoadStarted(const QString& filePath);
    void onStlLoadComplete(vtkPolyData* data);
    void onStlLoadProgress(int percent, const QString& stage);
    void onStlLoadError(const QString& error);

private:
    void restoreWaitCursorIfActive();

    QPointer<QWidget> m_parentWidget;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<StlLoader> m_stlLoader;
    QPointer<QProgressBar> m_progressBar;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<TubePanelController> m_tubePanelController;
    std::function<void(const QString&)> m_statusCallback;
    std::function<void(qint64, qint64, bool)> m_polygonCountCallback;
    std::function<void(const QString&)> m_windowTitleCallback;
    std::function<void()> m_clearScanStateCallback;

    QString m_currentFilePath;
    bool m_stlLoadingActive = false;
};
