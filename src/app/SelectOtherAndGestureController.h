// src/app/SelectOtherAndGestureController.h
// INS-SW-05 & Wave 2: Select Other popup, 8-Way RMB Mouse Gestures, Multi-Axis Instant3D Ruler & Quick-Edit.
#pragma once

#include "Instant3DManipulatorOps.h"

#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <vtkSmartPointer.h>

#include <optional>
#include <vector>

class FeatureTreeWidget;
class FusionShellController;
class ParametricHistoryController;
class QUndoStack;
class ReferencePlaneVisualizer;
class ScanPrepController;
class SketchSessionController;
class SolidFeaturePreviewOverlay;
class SolidToolController;
class TubeFrameController;
class VTKViewerWidget;
class vtkCallbackCommand;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::UI {
class Instant3DRulerOverlay;
class MouseGestureWheelOverlay;
class SelectOtherPopup;
}

class SelectOtherAndGestureController : public QObject {
    Q_OBJECT
public:
    explicit SelectOtherAndGestureController(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        FeatureTreeWidget* featureTree,
        SketchSessionController* sketchSession,
        SolidToolController* solidController,
        TubeFrameController* tubeController,
        ScanPrepController* scanPrepController,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~SelectOtherAndGestureController() override;

public slots:
    void setHistoryController(ParametricHistoryController* historyCtrl);
    void setReferencePlaneVisualizer(ReferencePlaneVisualizer* refPlaneVis);
    void triggerSelectOtherAtCursor();
    void triggerSelectOtherAtPos(const QPoint& viewportPos);
    void triggerMouseGestureWheelAtCursor();
    void setInstant3DEnabled(bool enabled);
    bool isInstant3DEnabled() const { return m_instant3DEnabled; }
    void setSelectedFeatureForInstant3D(int featureId);
    void setSelectedSketchForInstant3D(int sketchId);
    void setSelectedSolidFaceForInstant3D(const std::optional<TubeCAD::AppShell::SelectedSolidFaceContext>& faceCtx);
    void setSelectedSolidEdgeForInstant3D(const std::optional<TubeCAD::AppShell::SelectedSolidEdgeContext>& edgeCtx);
    int selectedFeatureId() const { return m_selectedFeatureId; }
    void refreshInstant3DHandle();

signals:
    void statusMessage(const QString& message);
    void gestureCommandDispatched(const QString& commandId);
    void planeCandidatePicked(int planeId);
    void featureCandidatePicked(int featureId);
    void instant3DCreatedFeature(int newFeatureId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool screenPosToWorldRay(const QPoint& pos, Eigen::Vector3d& outOrigin, Eigen::Vector3d& outDir) const;
    bool worldPointToScreenPos(const Eigen::Vector3d& worldPt, QPoint& outScreen) const;
    bool worldPointToScreenPosF(const Eigen::Vector3d& worldPt, QPointF& outScreen) const;
    std::vector<TubeCAD::Viewer::PickCandidate> gatherRayCandidates(
        const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD) const;
    void onCandidateHighlighted(int index);
    void onCandidateSelected(int index);
    void onCandidateHideToggled(int index, bool hidden);
    void restoreTemporaryHiddenLayers();
    void applyInstant3DValue(double snappedVal);
    void onQuickEditValueSubmitted(bool isSecondary, double value);
    void cancelActiveInstant3DDrag();
    void commitInstant3DUndoIfChanged();
    void syncFullDocumentTreeViews();

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FeatureTreeWidget> m_featureTree;
    QPointer<SketchSessionController> m_sketchSession;
    QPointer<SolidToolController> m_solidController;
    QPointer<TubeFrameController> m_tubeController;
    QPointer<ScanPrepController> m_scanPrep;
    QPointer<ParametricHistoryController> m_historyController;
    QPointer<ReferencePlaneVisualizer> m_refPlaneVis;
    QPointer<QUndoStack> m_undoStack;

    QPointer<TubeCAD::UI::SelectOtherPopup> m_selectOtherPopup;
    QPointer<TubeCAD::UI::MouseGestureWheelOverlay> m_gestureWheel;
    QPointer<TubeCAD::UI::Instant3DRulerOverlay> m_instant3DOverlay;
    QPointer<SolidFeaturePreviewOverlay> m_transientPreviewOverlay;

    std::vector<TubeCAD::Viewer::PickCandidate> m_activeCandidates;
    Eigen::Vector3d m_lastRayO = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_lastRayD = -Eigen::Vector3d::UnitZ();
    bool m_tempHiddenStl = false;
    std::vector<int> m_tempHiddenBodyIds;
    QPoint m_lastMousePos{420, 320};

    bool m_rmbPressed = false;
    bool m_gestureActive = false;
    bool m_stickyGesture = false;
    QPoint m_rmbPressPos{0, 0};

    bool m_instant3DEnabled = true;
    bool m_draggingInstant3D = false;
    bool m_draggingSecondary = false;
    bool m_pressedOnPill = false;
    bool m_dragMovedBeyondClick = false;
    int m_selectedFeatureId = -1;
    int m_selectedSketchId = -1;
    std::optional<TubeCAD::AppShell::SelectedSolidFaceContext> m_selectedFaceCtx;
    std::optional<TubeCAD::AppShell::SelectedSolidEdgeContext> m_selectedEdgeCtx;
    TubeCAD::AppShell::Instant3DResolvedHandles m_resolvedHandles;
    TubeCAD::AppShell::Instant3DHandleSpec m_dragStartSpec;
    double m_lastDraggedSnappedVal = 0.0;
    QPoint m_dragStartMousePx{0, 0};
    QPointF m_dragUnitScreenDir{0.0, -1.0};
    double m_pixelsPerMm = 2.0;
    vtkSmartPointer<vtkCallbackCommand> m_camObserver;
};
