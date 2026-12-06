// src/app/SectionView3DCapAndGizmo.h
// Section View 3D Solid Cap (vtkCutter + vtkContourTriangulator), On-Canvas Drag/Rotate Gizmo & B-Rep Face Picker (B2-05d).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <Eigen/Core>
#include <QObject>
#include <QPointer>
#include <QString>
#include <TopoDS_Shape.hxx>
#include <vtkSmartPointer.h>

#include <vector>

class QEvent;
class QPoint;
class ReferencePlaneVisualizer;
class VTKViewerWidget;
class vtkActor;
class vtkPolyData;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class SectionView3DCapAndGizmo : public QObject {
    Q_OBJECT

public:
    explicit SectionView3DCapAndGizmo(VTKViewerWidget* vtkWidget, QObject* parent = nullptr);
    ~SectionView3DCapAndGizmo() override;

    void setReferencePlaneVisualizer(ReferencePlaneVisualizer* rpv) { m_planeVis = rpv; }

    // Pure headless geometry & VTK Section Cap pipeline (Decision D3: closed B-Rep & TubeFrame ONLY; skips open STL)
    static TubeCAD::Geometry::Plane computeOrientedSectionPlane(
        const TubeCAD::Geometry::Plane& basePlane,
        double offsetMm,
        double rotXDeg,
        double rotYDeg,
        bool flipNormal);

    static vtkSmartPointer<vtkPolyData> tessellateClosedBRepShape(
        const TopoDS_Shape& shape,
        double linearDeflection = 0.25);

    static vtkSmartPointer<vtkPolyData> buildCapForWatertightMesh(
        vtkPolyData* watertightMesh,
        const Eigen::Vector3d& planeOrigin,
        const Eigen::Vector3d& planeNormal,
        vtkSmartPointer<vtkPolyData>* outContourLines = nullptr);

    static vtkSmartPointer<vtkPolyData> buildCombinedSectionCaps(
        const TubeCAD::Model::PartDocument* doc,
        const std::vector<TopoDS_Shape>& tubeShapes,
        const Eigen::Vector3d& planeOrigin,
        const Eigen::Vector3d& planeNormal,
        vtkSmartPointer<vtkPolyData>* outCombinedLines = nullptr);

    void updateVisuals(
        const TubeCAD::Geometry::Plane& sectionPlane,
        bool showCap,
        const TubeCAD::Model::PartDocument* doc,
        const std::vector<TopoDS_Shape>& tubeShapes,
        double currentOffsetMm);

    void clearVisuals();
    bool isOwnedActor(const vtkActor* actor) const noexcept;

    void setPickFaceMode(bool enabled);
    bool isPickFaceMode() const noexcept { return m_pickFaceMode; }

signals:
    void offsetDragged(double newOffsetMm);
    void customPlanePicked(const TubeCAD::Geometry::Plane& plane, const QString& label);
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool computeScreenDistToPoint(const Eigen::Vector3d& worldPt, const QPoint& widgetPos, double& outPx) const;
    bool projectMouseToNormalOffset(const QPoint& widgetPos, double& outParam) const;
    bool tryPickPlanarFaceOrDatum(const QPoint& widgetPos, const TubeCAD::Model::PartDocument* doc);

    QPointer<VTKViewerWidget> m_vtkWidget;
    ReferencePlaneVisualizer* m_planeVis = nullptr;
    const TubeCAD::Model::PartDocument* m_lastDoc = nullptr;

    TubeCAD::Geometry::Plane m_currentPlane = TubeCAD::Geometry::Plane::XY();
    Eigen::Vector3d m_arrowTipWorld = Eigen::Vector3d::Zero();
    double m_baseOffsetMm = 0.0;
    double m_dragStartParam = 0.0;
    bool m_draggingOffset = false;
    bool m_pickFaceMode = false;
    bool m_active = false;

    vtkSmartPointer<vtkActor> m_guideActor;
    vtkSmartPointer<vtkActor> m_capActor;
    vtkSmartPointer<vtkActor> m_outlineActor;
    vtkSmartPointer<vtkActor> m_arrowActor;
};

} // namespace TubeCAD::AppShell
