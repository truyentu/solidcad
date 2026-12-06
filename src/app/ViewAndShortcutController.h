// src/app/ViewAndShortcutController.h
// INS-SW-01: Persistent ViewCube, Spacebar 26-View Selector, Normal To (180° flip), S-Bar, D-Pill, Confirmation Corner & Breadcrumbs.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>

#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <vtkSmartPointer.h>

#include <optional>
#include <vector>

class FeatureTreeWidget;
class FusionShellController;
class MainWindow;
class ReferencePlaneVisualizer;
class SketchSessionController;
class VTKViewerWidget;
class vtkCallbackCommand;

namespace TubeCAD::Model {
class PartDocument;
}
namespace TubeCAD::UI {
class ConfirmationCornerWidget;
class PointerConfirmPill;
class SelectionBreadcrumbBar;
class ShortcutBarPopup;
class SpacebarOrientationOverlay;
class ViewCubeOverlayWidget;
}

class ViewAndShortcutController : public QObject
{
    Q_OBJECT
public:
    struct SavedViewState {
        QString name;
        TubeCAD::Geometry::Vector3 eyeDir = {1.0, 1.0, 1.0};
        TubeCAD::Geometry::Vector3 viewUp = {0.0, 1.0, 0.0};
    };

    explicit ViewAndShortcutController(
        MainWindow* mainWindow,
        VTKViewerWidget* vtkWidget,
        FusionShellController* fusionShell,
        TubeCAD::Model::PartDocument* partDocument,
        FeatureTreeWidget* featureTree,
        SketchSessionController* sketchSession,
        ReferencePlaneVisualizer* refPlaneVis = nullptr,
        QObject* parent = nullptr);
    ~ViewAndShortcutController() override;

public slots:
    void applyViewById(const QString& viewId);
    void rollCamera90(bool clockwise);
    void triggerNormalTo();
    void triggerNormalToPlane(int planeId);
    void triggerNormalToSolidFace(int vtkScreenX, int vtkScreenY);
    void toggleSpacebarPalette();
    void triggerSKeyShortcutBar();
    void triggerDKeyConfirmOrBreadcrumb();
    void restorePreviousView();
    void saveNamedView();
    void syncCameraToViewCube();
    void syncConfirmationCorner();
    void setSelectedPlaneId(int planeId);
    void setSelectedSolidFacePlane(const TubeCAD::Geometry::Plane& plane, const QString& label);
    void updateBreadcrumbsForFeature(int featureId);
    void updateBreadcrumbsForPlane(int planeId);
    void updateBreadcrumbsForSketch(int sketchId);
    void clearBreadcrumbs();
    void setModernShellMode(bool enabled);
    void setDarkTheme(bool dark);

signals:
    void statusMessage(const QString& message);
    void editFeatureRequestedFromBreadcrumb(int featureId);
    void breadcrumbPlaneActivated(int planeId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void applyCameraPose(const TubeCAD::Model::StandardViewSpec& spec, bool pushHistory = true);
    std::optional<TubeCAD::Geometry::Plane> resolveTargetNormalPlane(QString& outName, QString& outKey) const;
    int findMatchingReferencePlaneId(const TubeCAD::Geometry::Plane& plane, QString& outPlaneName) const;
    void handleConfirmAction();
    void handleCancelAction();
    void repositionOverlays();
    void loadSettings();
    void saveSettings() const;

    QPointer<MainWindow> m_mainWindow;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FeatureTreeWidget> m_featureTree;
    QPointer<SketchSessionController> m_sketchSession;
    QPointer<ReferencePlaneVisualizer> m_refPlaneVis;

    QPointer<TubeCAD::UI::ViewCubeOverlayWidget> m_viewCube;
    QPointer<TubeCAD::UI::SelectionBreadcrumbBar> m_breadcrumbBar;
    QPointer<TubeCAD::UI::SpacebarOrientationOverlay> m_spaceOverlay;
    QPointer<TubeCAD::UI::ShortcutBarPopup> m_shortcutPopup;
    QPointer<TubeCAD::UI::PointerConfirmPill> m_confirmPill;
    QPointer<TubeCAD::UI::ConfirmationCornerWidget> m_confirmCorner;

    TubeCAD::Model::AxonometricMode m_axoMode = TubeCAD::Model::AxonometricMode::Isometric;
    TubeCAD::Model::NormalFlipState m_normalFlipState;
    int m_selectedPlaneId = 0;
    std::optional<TubeCAD::Geometry::Plane> m_selectedSolidFacePlane;
    QString m_selectedSolidFaceLabel;
    bool m_applyingPose = false;
    bool m_modernShellMode = false;
    std::vector<SavedViewState> m_viewHistory;
    std::vector<SavedViewState> m_savedViews;
    QMap<QString, QStringList> m_pinnedByMode;
    QString m_lastShortcutModeKey = QStringLiteral("Solid3D");
    vtkSmartPointer<vtkCallbackCommand> m_camObserver;
};
