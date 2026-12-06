/**
 * @file FinishedSketchViewportController.h
 * @brief Coordinates 3D viewport display, Scene Browser visibility, selection/hover, and direct picking for finished Sketches
 */

#pragma once

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class DatumSelectionCoordinator;
class DocumentSketchesOverlay;
class FeatureTreeWidget;
class FusionShellController;
class ParametricHistoryController;
class ProjectPersistenceController;
class ReferencePlaneVisualizer;
class SelectOtherAndGestureController;
class SketchFabController;
class SketchSessionController;
class SolidDirectPickCoordinator;
class SolidToolController;
class VTKViewerWidget;
class ViewAndShortcutController;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class FinishedSketchViewportController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<FeatureTreeWidget> featureTree;
        QPointer<SketchSessionController> sketchSession;
        QPointer<SketchFabController> sketchFab;
        QPointer<SolidToolController> solidController;
        QPointer<SolidDirectPickCoordinator> solidPick;
        QPointer<ViewAndShortcutController> viewController;
        QPointer<ParametricHistoryController> historyController;
        QPointer<DatumSelectionCoordinator> datumSelection;
        QPointer<ReferencePlaneVisualizer> referencePlaneVis;
        QPointer<ProjectPersistenceController> persistenceController;
        std::function<bool()> isWorkbenchToolActive;
    };

    explicit FinishedSketchViewportController(Deps deps, QObject* parent = nullptr);
    ~FinishedSketchViewportController() override;

    DocumentSketchesOverlay* overlay() const noexcept { return m_overlay.get(); }
    void setSelectGestureController(SelectOtherAndGestureController* ctrl);
    int hitTestSketchAtQtPos(const QPoint& qtPos, double baseTolPx = 10.0) const;

    void syncOverlayAndBrowser();
    void selectSketchHighlightOnly(int sketchId);
    void toggleSketchVisibility(int sketchId);
    void setSketchVisibilityFromBrowser(int sketchId, bool visible);

signals:
    void statusMessage(const QString& message);
    void viewportSketchSelected(int sketchId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void wireSignals();
    bool isIdle3DSelectionMode() const;
    void qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY, double& dpr) const;
    void selectSketchEverywhere(int sketchId);

    Deps m_deps;
    QPointer<SelectOtherAndGestureController> m_selectGesture;
    std::unique_ptr<DocumentSketchesOverlay> m_overlay;
    int m_pressedSketchId = -1;
    QPoint m_pressPos;
};
