/**
 * @file ScanPrepController.h
 * @brief Coordinates Scan & Prep tools, async ScanBvh worker, filtered display LOD, and HUD wiring
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class FusionShellController;
class QThread;
class QUndoStack;
class ReferencePlaneVisualizer;
class StlLoader;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include "viewer/VtkStlLoader.h"
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <scan/ScanToolState.h>
#endif

class ScanPrepController : public QObject
{
    Q_OBJECT

public:
    explicit ScanPrepController(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        StlLoader* stlLoader,
        ReferencePlaneVisualizer* referencePlaneVisualizer,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~ScanPrepController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }
    void setPolygonCountUpdater(std::function<void(qint64, qint64, bool)> updater)
    {
        m_polygonCountUpdater = std::move(updater);
    }

    bool activateTool(const QString& commandId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();

    void handleHudCropBoxToggled(bool enabled);
    void clearScanState();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    std::shared_ptr<TubeCAD::App::ScanSessionState> sessionState() const { return m_state; }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
#endif

signals:
    void statusMessage(const QString& message);
    void scanBvhReady();

private:
    void registerScanTools();
    void wireSignals();
    void syncCardMetrics();
    void syncCardProperties();
    void restoreTemporaryPicking();
    void hideOwnedCard();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void onStlLoadCompleteEx(const StlLoader::LoadResult& result);
    void startAsyncBvhBuild(std::shared_ptr<const TubeCAD::Scan::ImmutableRawMesh> rawMesh);
    void removeFinishedWorker(QThread* worker);
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void rebuildDisplayMesh();
    void refreshReferencePlanes(bool makeVisible);

    std::shared_ptr<TubeCAD::App::ScanSessionState> m_state;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
    TubeCAD::Scan::ScanTransform m_lastRenderedTransform;
    std::vector<QPointer<QThread>> m_bvhWorkers;
    uint64_t m_bvhGeneration = 0;
#endif

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<StlLoader> m_stlLoader;
    QPointer<ReferencePlaneVisualizer> m_referencePlaneVisualizer;
    QPointer<QUndoStack> m_undoStack;

    std::function<void()> m_beforeActivateHook;
    std::function<void(qint64, qint64, bool)> m_polygonCountUpdater;
    QString m_pendingScanFileName;
    QString m_scanFileName;
    QString m_lastDiagnosticMessage;
    bool m_tempPickingActive = false;
    bool m_pickingBeforeTool = false;
};
