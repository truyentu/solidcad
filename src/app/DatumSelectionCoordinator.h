/**
 * @file DatumSelectionCoordinator.h
 * @brief Coordinates SolidWorks hover/selection glow, mouse navigation, and bidirectional SceneBrowser/FeatureTree/3D sync
 */

#pragma once

#include <Eigen/Core>

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class DatumManager;
class DatumPointOverlay;
class FeatureTreeWidget;
class FusionShellController;
class PlaneContextToolbar;
class ReferencePlaneVisualizer;
class SketchSessionController;
class SolidWorksViewportInteraction;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

class DatumSelectionCoordinator : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<DatumManager> datumManager;
        QPointer<FusionShellController> fusionShell;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<ReferencePlaneVisualizer> referencePlaneVisualizer;
        QPointer<DatumPointOverlay> datumPointOverlay;
        QPointer<FeatureTreeWidget> featureTreeWidget;
        QPointer<SketchSessionController> sketchSessionController;
        std::function<bool()> isWorkbenchToolActive;
        std::function<bool()> isSketchModeActive;
        std::function<bool(const QString& name, const Eigen::Vector3d& worldPos)> onDatumPointPickedForActiveTool;
        std::function<bool(int planeId, const QString& name)> onDatumPlanePickedForActiveTool;
        std::function<bool(const QString& name, const Eigen::Vector3d& p1, const Eigen::Vector3d& p2)> onDatumAxisPickedForActiveTool;
        std::function<void(int planeId)> onSliceStlOnPlaneRequested;
    };

    explicit DatumSelectionCoordinator(Deps deps, QObject* parent = nullptr);
    ~DatumSelectionCoordinator() override;

    void syncFeatureTreePlanes();
    void appendDatumsToBrowser();
    void selectPlaneByName(const QString& planeName);
    void selectPlaneById(int planeId);
    void dismissPlaneToolbarOnly();
    PlaneContextToolbar* planeContextToolbar() const noexcept { return m_planeContextBar.get(); }
    int addDatumAxis(const QString& name, const Eigen::Vector3d& origin,
                     const Eigen::Vector3d& dir, double radiusMm, const QString& kind);
    void removeDatumAxis(int datumId);
    int addDatumPoint(const QString& name, const Eigen::Vector3d& posWorld);
    void removeDatumPoint(int pointId);
    void handleDatumVisibilityToggled(const QString& browserId, bool visible);
    void clearAllSelections();

    static int browserIdToPlaneId(const QString& id);
    static QString planeIdToBrowserId(int planeId);
    static int browserIdToPointId(const QString& id);
    static int browserIdToAxisId(const QString& id);

signals:
    void statusMessage(const QString& message);
    void planeSelectionChanged(int planeId);
    void sketchBrowserSelected(int sketchId);
    void solidOrFeatureBrowserSelected(int featureId, int bodyId);
    void viewportSolidBodyClicked(const QPoint& viewportPos, int vtkScreenX, int vtkScreenY);
    void viewportSelectOtherRequested(const QPoint& viewportPos);

private:
    void wireBrowserSignals();
    void wireViewportSignals();
    void onBrowserItemSelected(const QString& id);
    void onBrowserItemHovered(const QString& id);
    void onBrowserItemDoubleClicked(const QString& id);
    void onBrowserContextMenuRequested(const QString& id, const QPoint& globalPos);
    void togglePlaneVisibility(int planeId);
    void togglePointVisibility(int pointId);
    void toggleAxisVisibility(int axisId);
    void activatePlaneContextSelection(int planeId);
    QString planeDisplayName(int planeId) const;

    Deps m_deps;
    std::unique_ptr<SolidWorksViewportInteraction> m_viewportInteraction;
    std::unique_ptr<PlaneContextToolbar> m_planeContextBar;
};
