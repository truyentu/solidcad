/**
 * @file SolidFaceSketchCoordinator.h
 * @brief Coordinates SOLIDWORKS 3D Solid Face & Sharp-Edge hover/selection, quick-action bar, Sketch entry & Instant3D
 */

#pragma once

#include "Instant3DManipulatorOps.h"

#include <TubeCAD/Geometry/Math/Plane.h>

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <memory>
#include <optional>

class DatumPointOverlay;
class DatumSelectionCoordinator;
class FinishedSketchViewportController;
class PlaneContextToolbar;
class ReferencePlaneVisualizer;
class SelectOtherAndGestureController;
class SketchSessionController;
class SolidFaceSelectionOverlay;
class SolidFeaturePreviewOverlay;
class VTKViewerWidget;
class ViewAndShortcutController;

namespace TubeCAD::Model {
class PartDocument;
}

class SolidFaceSketchCoordinator : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<DatumSelectionCoordinator> datumSelection;
        QPointer<ReferencePlaneVisualizer> referencePlaneVis;
        QPointer<DatumPointOverlay> datumPointOverlay;
        QPointer<SketchSessionController> sketchSession;
        QPointer<ViewAndShortcutController> viewController;
        QPointer<SelectOtherAndGestureController> selectGestureController;
        QPointer<FinishedSketchViewportController> finishedSketchController;
        std::function<bool()> isWorkbenchToolActive;
        std::function<bool()> isSketchModeActive;
        std::function<void(int featureId, int bodyId)> selectFeatureEverywhere;
        std::function<void(const TubeCAD::Geometry::Plane&, const QString&)> sliceStlOnFacePlane;
        std::function<void(const QString&)> statusCallback;
    };

    explicit SolidFaceSketchCoordinator(Deps deps, QObject* parent = nullptr);
    ~SolidFaceSketchCoordinator() override;

    SolidFaceSelectionOverlay* overlay() const noexcept { return m_overlay.get(); }
    void setIdleMeasureCallback(std::function<void(const TopoDS_Shape&, int, const QString&, const Eigen::Vector3d&, bool)> cb)
    {
        m_onIdleMeasured = std::move(cb);
    }
    bool handleSolidBodyClicked(const QPoint& vpPos, int vtkScreenX, int vtkScreenY);
    void clearFaceSelection();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool isIdle3DMode() const;
    void qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY) const;
    void updateHoverAt(const QPoint& qtPos);

    Deps m_deps;
    std::unique_ptr<SolidFaceSelectionOverlay> m_overlay;
    std::unique_ptr<SolidFeaturePreviewOverlay> m_edgeOverlay;
    std::optional<TubeCAD::AppShell::SelectedSolidFaceContext> m_selectedFaceCtx;
    std::optional<TubeCAD::AppShell::SelectedSolidEdgeContext> m_selectedEdgeCtx;
    TubeCAD::AppShell::EdgeInstantMode m_preferredEdgeMode = TubeCAD::AppShell::EdgeInstantMode::Fillet;
    std::optional<TubeCAD::Geometry::Plane> m_selectedPlanarGeom;
    QElapsedTimer m_hoverTimer;
    std::function<void(const TopoDS_Shape&, int, const QString&, const Eigen::Vector3d&, bool)> m_onIdleMeasured;
};
