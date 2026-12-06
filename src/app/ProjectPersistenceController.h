/**
 * @file ProjectPersistenceController.h
 * @brief Coordinates .tcproj (v2) / .tubeproj (legacy) project I/O and Part STEP export
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <functional>

class FeaturePropertyPanel;
class FeatureTreeWidget;
class FusionShellController;
class ProjectManager;
class ProjectSessionStateBridge;
class QUndoStack;
class QWidget;
class ReferencePlaneVisualizer;
class RollCageProject;
class ScanDatumController;
class ScanPrepController;
class SegmentManager;
class SegmentWorkflowController;
class StlLoader;
class TubeFrameController;
class TubePanelController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}
#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#endif

class ProjectPersistenceController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<QWidget> parentWidget;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<StlLoader> stlLoader;
        QPointer<SegmentManager> segmentManager;
        QPointer<RollCageProject> rollCageProject;
        QPointer<TubePanelController> tubePanelController;
        QPointer<SegmentWorkflowController> segmentController;
        QPointer<FusionShellController> fusionShell;
        QPointer<QUndoStack> undoStack;
#ifdef TUBECAD_NEW_MODEL
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<FeatureTreeWidget> featureTreeWidget;
        QPointer<FeaturePropertyPanel> featurePropertyPanel;
        QPointer<ReferencePlaneVisualizer> referencePlaneVisualizer;
        QPointer<ScanPrepController> scanPrepController;
        QPointer<ScanDatumController> scanDatumController;
        QPointer<TubeFrameController> tubeFrameController;
#endif
        std::function<QString()> currentStlPathProvider;
        std::function<void(const QString&)> loadStlCallback;
        std::function<void()> clearScanStateCallback;
        std::function<void()> beforeProjectReloadCallback;
    };

    explicit ProjectPersistenceController(Deps deps, QObject* parent = nullptr);
    ~ProjectPersistenceController() override = default;

    static QString projectFileFilter();
    QString currentProjectPath() const { return m_currentProjectPath; }
    int lastLoadedSchemaVersion() const noexcept { return m_lastLoadedSchemaVersion; }
#ifdef TUBECAD_NEW_MODEL
    void setSheetMetalPersistenceHooks(
        std::function<TubeCAD::SheetMetalCore::SheetMetalAssembly()> captureProvider,
        std::function<void(const TubeCAD::SheetMetalCore::SheetMetalAssembly&)> restoreCallback)
    {
        m_sheetMetalCaptureProvider = std::move(captureProvider);
        m_sheetMetalRestoreCallback = std::move(restoreCallback);
    }
    void setSurfaceBeforeSaveHook(std::function<bool()> hook) { m_surfaceBeforeSaveHook = std::move(hook); }
    void setEmbedCachedBrepZDefault(bool embed) noexcept { m_embedCachedBrepZDefault = embed; }
    bool embedCachedBrepZDefault() const noexcept { return m_embedCachedBrepZDefault; }
    const QStringList& lastLoadWarnings() const noexcept { return m_lastLoadWarnings; }
#endif

public slots:
    bool saveProject();
    bool saveProjectFile(const QString& filePath, int schemaVersion = 3, bool interactive = false);
    bool openProject();
    bool openProjectFile(const QString& filePath, bool interactive = false);
    bool importHardwareStep();
    bool exportPartStep();
    bool exportFlatPlateDxf();

signals:
    void statusMessage(const QString& message);
    void projectPathChanged(const QString& path);
    void shopExportSucceeded(const QString& exportKind);

private:
    bool openProjectFileImpl(const QString& filePath, bool interactive);
    bool saveV2Project(const QString& filePath, int schemaVersion = 3, bool interactive = true);
    bool saveLegacyTubeProject(const QString& filePath);
    bool openV2Project(const QString& filePath, bool interactive);
    bool openLegacyTubeProject(const QString& filePath, bool interactive);
    bool syncViewsAfterV2Load(const QString& filePath, const QString& scanPath,
                              bool hasRollCage, bool interactive);

    Deps m_deps;
    ProjectManager* m_legacyProjectManager = nullptr;
    ProjectSessionStateBridge* m_sessionBridge = nullptr;
    QString m_currentProjectPath;
    int m_lastLoadedSchemaVersion = 3;
    bool m_pinnedV2Compatible = false;
    bool m_ioBusy = false;
#ifdef TUBECAD_NEW_MODEL
    std::function<TubeCAD::SheetMetalCore::SheetMetalAssembly()> m_sheetMetalCaptureProvider;
    std::function<void(const TubeCAD::SheetMetalCore::SheetMetalAssembly&)> m_sheetMetalRestoreCallback;
    std::function<bool()> m_surfaceBeforeSaveHook;
    bool m_embedCachedBrepZDefault = true;
    QStringList m_lastLoadWarnings;
#endif
};
