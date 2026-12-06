// src/app/ParametricHistoryController.h
// INS-SW-04, INS-SW-08 & Stage 2B: FeatureRegistry-driven In-Place Edit Feature, Sketch Conflict Diagnostics & CadTransaction Undo.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <vector>

class FeatureTreeWidget;
class FusionShellController;
class QUndoStack;
class SolidToolController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class IFeature;
class PartDocument;
class Sketch;
} // namespace TubeCAD::Model

namespace TubeCAD::Workspace {
class FlightRecorder;
} // namespace TubeCAD::Workspace

class ParametricHistoryController : public QObject
{
    Q_OBJECT
public:
    explicit ParametricHistoryController(
        TubeCAD::Model::PartDocument* partDocument,
        FeatureTreeWidget* featureTree,
        FusionShellController* fusionShell,
        SolidToolController* solidController,
        VTKViewerWidget* vtkWidget,
        QUndoStack* undoStack,
        QObject* parent = nullptr);
    ~ParametricHistoryController() override;

    void setFlightRecorder(TubeCAD::Workspace::FlightRecorder* recorder) noexcept { m_flightRecorder = recorder; }

    bool isEditingFeature() const noexcept { return m_editingFeatureId >= 0; }
    int editingFeatureId() const noexcept { return m_editingFeatureId; }
    double editingWorkingV1() const noexcept;
    bool editingWorkingFlagB() const noexcept;
    bool canInstant3DDriveActiveEdit() const;
    void setExternalEditDepthOrOffset(double valMm);
    void setBeforeOpenCardHook(std::function<void()> hook) { m_beforeOpenCardHook = std::move(hook); }
    void setSurfaceEditHandler(std::function<bool(int)> handler) { m_surfaceEditHandler = std::move(handler); }
    void setReattachRefHandler(std::function<bool(int)> handler) { m_reattachRefHandler = std::move(handler); }

public slots:
    void openEditFeatureCard(int featureId);
    void cancelEditIfActive();
    void openEditSketchPlaneDialog(TubeCAD::Model::Sketch* sketch);
    void toggleSuppressFeature(int featureId, bool suppress);
    void requestDeleteFeatureWithCheck(int featureId);
    void deleteFeaturesUndoably(int featureId);
    void rollbackToFeature(int featureId);
    void rollbackToOrdinal(int featureOrdinal);
    void rollToEnd();
    void showWhatsWrongDialog(int focusFeatureId = -1);
    void showBrowserContextMenu(const QString& browserId, const QPoint& globalPos);
    void syncTreeAndTimelineState();

signals:
    void statusMessage(const QString& message);
    void timelineSketchEditRequested(TubeCAD::Model::Sketch* sketch);
    void sketchToggleVisibilityRequested(int sketchId);
    void timelineNodeSelected(const QString& nodeId);
    void editSessionChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onEditCardPropertyChanged(const QString& key, const QVariant& value);
    void updateEditFeatureLivePreview();
    void commitEditFeatureCard();
    void cancelEditFeatureCard();
    void showTimelineContextMenu(const QString& nodeId, const QPoint& globalPos);

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FeatureTreeWidget> m_featureTree;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<SolidToolController> m_solidController;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QUndoStack> m_undoStack;
    TubeCAD::Workspace::FlightRecorder* m_flightRecorder = nullptr;

    int m_editingFeatureId = -1;
    TubeCAD::Model::ParamBag m_initialBag;
    TubeCAD::Model::ParamBag m_workingBag;
    TubeCAD::Geometry::Plane m_splitBasePlane = TubeCAD::Geometry::Plane::YZ();
    double m_splitPlaneShiftMm = 0.0;
    std::vector<int> m_sketchChoiceIdsA;
    std::vector<int> m_sketchChoiceIdsB;
    std::function<void()> m_beforeOpenCardHook;
    std::function<bool(int)> m_surfaceEditHandler;
    std::function<bool(int)> m_reattachRefHandler;
};
