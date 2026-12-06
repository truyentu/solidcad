/**
 * @file ScanDatumController.h
 * @brief Coordinates Tab 2 STL Datum/Fit tools, LiveSectionOverlay, real vtkPlane Auto-Clip, and HUD wiring
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <TopoDS_Shape.hxx>

class DatumManager;
class DatumPointOverlay;
class DatumSelectionCoordinator;
class FeatureTreeWidget;
class FusionShellController;
class LiveSectionOverlay;
class QUndoStack;
class ReferencePlaneVisualizer;
class ScanPrepController;
class SketchSessionController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <scan/ScanToolState.h>
#include <sketch/SketchToolState.h>
#endif

class ScanDatumController : public QObject
{
    Q_OBJECT

public:
    explicit ScanDatumController(
        TubeCAD::Model::PartDocument* partDocument,
        DatumManager* datumManager,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        ReferencePlaneVisualizer* referencePlaneVisualizer,
        ScanPrepController* scanPrepController,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~ScanDatumController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }
    void setTubeShapesProvider(std::function<std::vector<std::pair<int, TopoDS_Shape>>()> provider)
    {
        m_tubeShapesProvider = std::move(provider);
    }

    bool activateTool(const QString& commandId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();

    void handleHudLiveSliceToggled(bool enabled);
    void handleHudAutoClipToggled(bool enabled);
    void clearDatumOverlay();
    void clearSessionDatums();
    void dismissPlaneContextUi();
    void attachSelectionWorkbench(FeatureTreeWidget* featureTree,
                                  SketchSessionController* sketchSession,
                                  std::function<bool()> isWorkbenchToolActive,
                                  std::function<bool()> isSketchModeActive);
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    DatumSelectionCoordinator* selectionCoordinator() const { return m_selectionCoordinator.get(); }
    DatumPointOverlay* datumPointOverlay() const { return m_datumPointOverlay.get(); }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
    std::shared_ptr<TubeCAD::App::ScanSessionState> scanSessionState() const { return m_state; }
    std::vector<TubeCAD::App::ExternalDatumPoint3D> externalDatumPoints() const;
    std::vector<TubeCAD::App::ExternalDatumAxis3D> externalDatumAxes() const;
#endif

signals:
    void statusMessage(const QString& message);

private:
    void registerDatumTools();
    void wireSignals();
    void syncCardMetrics();
    void syncCardProperties();
    void restoreTemporaryPicking();
    void hideOwnedCard();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void injectPickedWorldPoint(const Eigen::Vector3d& worldPt, const QString& sourceName);
    void syncLiveSectionOverlay();
    void syncDraftPreviewOverlay();

    std::shared_ptr<TubeCAD::App::ScanSessionState> m_state;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
    std::unique_ptr<LiveSectionOverlay> m_liveSectionOverlay;
    std::unique_ptr<DatumPointOverlay> m_datumPointOverlay;
    std::unique_ptr<DatumSelectionCoordinator> m_selectionCoordinator;
#endif

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<DatumManager> m_datumManager;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<ReferencePlaneVisualizer> m_referencePlaneVisualizer;
    QPointer<ScanPrepController> m_scanPrepController;
    QPointer<QUndoStack> m_undoStack;

    std::function<void()> m_beforeActivateHook;
    std::function<std::vector<std::pair<int, TopoDS_Shape>>()> m_tubeShapesProvider;
    QString m_lastDiagnosticMessage;
    bool m_tempPickingActive = false;
    bool m_pickingBeforeTool = false;
};
