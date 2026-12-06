/**
 * @file SketchFabController.h
 * @brief Coordinates contextual SKETCH 2D fabrication/SmartFit/Project tools, Closed-Profile shading & live DOF badge
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>

class FusionShellController;
class QUndoStack;
class ScanPrepController;
class SketchConstraintController;
class SketchInteractorStyle;
class SketchProfileOverlay;
class SketchToolbar;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <sketch/SketchToolState.h>
#endif

class SketchFabController : public QObject
{
    Q_OBJECT

public:
    explicit SketchFabController(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        SketchVisualizer* sketchVisualizer,
        SketchInteractorStyle* sketchInteractorStyle,
        SketchConstraintController* sketchConstraintController,
        SketchToolbar* sketchToolbar,
        ScanPrepController* scanPrepController,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~SketchFabController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }

    bool activateTool(const QString& commandId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();

    void toggleSelectedConstruction();
    void sliceStlOnActiveSketchPlane();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void setExternalDatumProviders(
        std::function<std::vector<TubeCAD::App::ExternalDatumPoint3D>()> pointsFn,
        std::function<std::vector<TubeCAD::App::ExternalDatumAxis3D>()> axesFn);
    std::shared_ptr<TubeCAD::App::SketchToolState> sketchToolState() const { return m_state; }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
    SketchProfileOverlay* profileOverlay() const { return m_profileOverlay.get(); }
#endif
    void onSketchEntered(int sketchId);
    void onSketchExited();
    void refreshSketchOverlay(bool notifyPartDocument = false, int sketchIdOverride = -1);

signals:
    void statusMessage(const QString& message);
    void sketchGeometryUpdated();

private:
    void registerSketchTools();
    void wireSignals();
    void syncSelectionToState();
    void syncCardMetrics();
    void hideOwnedCard();
    void updateSolveSpaceBadge(bool solved);

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);

    std::shared_ptr<TubeCAD::App::SketchToolState> m_state;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
    std::unique_ptr<SketchProfileOverlay> m_profileOverlay;
#endif

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<SketchVisualizer> m_sketchVisualizer;
    QPointer<SketchInteractorStyle> m_sketchInteractorStyle;
    QPointer<SketchConstraintController> m_sketchConstraintController;
    QPointer<SketchToolbar> m_sketchToolbar;
    QPointer<ScanPrepController> m_scanPrepController;
    QPointer<QUndoStack> m_undoStack;

    std::function<void()> m_beforeActivateHook;
    QString m_lastDiagnosticMessage;
};
