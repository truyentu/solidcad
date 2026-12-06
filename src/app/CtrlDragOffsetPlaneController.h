// src/app/CtrlDragOffsetPlaneController.h
// SOLIDWORKS-style Ctrl + LMB Drag on any Reference Plane in 3D viewport -> live quick Offset Plane (B2-03).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <Eigen/Core>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class QUndoStack;
class ReferencePlaneVisualizer;
class VTKViewerWidget;

namespace TubeCAD::App {
struct ScanSessionState;
}

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class CtrlDragOffsetPlaneController : public QObject {
    Q_OBJECT

public:
    CtrlDragOffsetPlaneController(
        VTKViewerWidget* vtkWidget,
        ReferencePlaneVisualizer* planeVis,
        TubeCAD::Model::PartDocument* partDoc,
        std::shared_ptr<TubeCAD::App::ScanSessionState> scanState,
        QUndoStack* undoStack,
        std::function<bool()> canStartDragCheck,
        QObject* parent = nullptr);

    static double snapOffsetMm(double rawOffsetMm, bool fineShift);
    bool isDragging() const noexcept { return m_dragging; }

signals:
    void statusMessage(const QString& msg);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool computeOffsetAlongNormal(const QPoint& screenPos, double& outOffsetMm) const;
    void cancelDrag();

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<ReferencePlaneVisualizer> m_planeVis;
    QPointer<TubeCAD::Model::PartDocument> m_partDoc;
    std::shared_ptr<TubeCAD::App::ScanSessionState> m_scanState;
    QPointer<QUndoStack> m_undoStack;
    std::function<bool()> m_canStartDrag;

    bool m_dragging = false;
    int m_sourcePlaneId = 0;
    QString m_sourcePlaneName;
    TubeCAD::Geometry::Plane m_sourcePlane = TubeCAD::Geometry::Plane::XY();
    double m_startAnchorT = 0.0;
    double m_currentOffsetMm = 0.0;
};

} // namespace TubeCAD::AppShell
