/**
 * @file SketchSessionController.h
 * @brief Coordinates 2D parametric sketch lifecycle, plane/face selection, and SketchInteractorStyle tools
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

#include <TubeCAD/Model/Core/TopoRef.h>
#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Geometry/Math/Plane.h>
#include <sketch/SketchToolState.h>
#include <vtkSmartPointer.h>
#endif

class FeatureTreeWidget;
class DocumentSketchesOverlay;
class FusionShellController;
class QWidget;
class ReferencePlaneVisualizer;
class SketchFabController;
class SketchInteractorStyle;
class SketchToolbar;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Geometry {
class Plane;
}

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class SketchSessionController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<QWidget> parentWidget;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<SketchToolbar> sketchToolbar;
#ifdef TUBECAD_NEW_MODEL
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<FeatureTreeWidget> featureTreeWidget;
        QPointer<ReferencePlaneVisualizer> referencePlaneVisualizer;
        QPointer<SketchVisualizer> sketchVisualizer;
        QPointer<SketchFabController> sketchFabController;
        vtkSmartPointer<SketchInteractorStyle> sketchInteractorStyle;
#endif
        std::function<void()> cancelActiveToolsCallback;
    };

    explicit SketchSessionController(Deps deps, QObject* parent = nullptr);
    ~SketchSessionController() override;

    TubeCAD::Model::Sketch* currentSketch() const { return m_currentSketch; }
    bool isPendingPlaneSelection() const { return m_pendingPlaneSelection; }
    void setDocumentSketchesOverlay(DocumentSketchesOverlay* overlay);
    void setPreselectedSolidFacePlane(
        const TubeCAD::Geometry::Plane& plane,
        const QString& label,
        int hostFeatureId = -1,
        const TubeCAD::Model::TopoRef& faceRef = {});
    void clearPreselectedSolidFacePlane();
    bool hasPreselectedSolidFacePlane() const noexcept;
    void createSketchOnSolidFacePlane(
        const TubeCAD::Geometry::Plane& plane,
        const QString& label,
        int hostFeatureId = -1,
        const TubeCAD::Model::TopoRef& faceRef = {});

    bool cancelPendingPlaneSelection();
    void handleSketchEscape();
    void teardownForReload();
    void shutdown();

public slots:
    void onNewSketch();
    void onPlaneSelected(int planeId);
    void onPlaneDoubleClicked(int planeId);
    void onNormalToPlane(int planeId);
    void onNormalToActiveOrSelected();
    void onFaceSelected(int screenX, int screenY);
    void onSketchSolidFaceDirect(int vtkScreenX, int vtkScreenY);
    void onNormalToSolidFace(int vtkScreenX, int vtkScreenY);
    void onCloseSketch();
    void onCancelAndDiscardSketch();
    void onEditSketch(TubeCAD::Model::Sketch* sketch);
    void onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch);

    void onSketchLineTool();
    void onSketchCircleTool();
    void onSketchRectangleTool();
    void onSketchArcTool();
    void onSketchTrimTool();
    void onSketchOffsetTool();
    void onSketchSmartDimensionTool();
    void updateFeatureVisualization();

signals:
    void sketchModeEntered();
    void sketchModeExited();
    void pendingPlaneSelectionChanged(bool pending);
    void normalToPlaneDelegated(int planeId);
    void normalToSolidFaceDelegated(int vtkScreenX, int vtkScreenY);
    void preselectedSolidFaceCleared();
    void statusMessage(const QString& message);

private:
#ifdef TUBECAD_NEW_MODEL
    void wireSignals();
    void capturePlanesVisibleIn3D();
    void finishPlaneSelectionUi();
    void enterSketchSessionUi(TubeCAD::Model::Sketch* sketch, const QString& statusText);
    void createSketchOnPlane(
        const TubeCAD::Geometry::Plane& plane,
        const QString& planeName,
        int refPlaneId = 0,
        int hostFeatureId = -1,
        const TubeCAD::Model::TopoRef& faceRef = {});
    void activateDrawingTool(int toolCode, const QString& prompt);
#endif

    Deps m_deps;
    QPointer<DocumentSketchesOverlay> m_documentSketchesOverlay;
    TubeCAD::Model::Sketch* m_currentSketch = nullptr;
    bool m_pendingPlaneSelection = false;
    bool m_planesVisibleIn3D = true;
    bool m_createdNewInSession = false;
#ifdef TUBECAD_NEW_MODEL
    TubeCAD::App::SketchSnapshot m_editStartSnapshot;
    std::optional<TubeCAD::Geometry::Plane> m_preselectedSolidFacePlane;
    QString m_preselectedSolidFaceLabel;
    int m_preselectedHostFeatureId = -1;
    TubeCAD::Model::TopoRef m_preselectedFaceRef;
#endif
};
