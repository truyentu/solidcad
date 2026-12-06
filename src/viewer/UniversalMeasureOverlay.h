// src/viewer/UniversalMeasureOverlay.h
#pragma once

#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>

#include <Eigen/Core>
#include <QObject>
#include <QPointer>
#include <QString>

#include <vtkActor.h>
#include <vtkCallbackCommand.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

class QLabel;
class VTKViewerWidget;

class UniversalMeasureOverlay : public QObject {
    Q_OBJECT

public:
    explicit UniversalMeasureOverlay(VTKViewerWidget* vtkWidget, QObject* parent = nullptr);
    ~UniversalMeasureOverlay() override;

    void setMeasurement(const TubeCAD::Model::MeasureResult& result,
                        bool showDeltaXyz = true,
                        bool lightweightIdleMode = false);
    void clear();
    bool isVisible() const noexcept { return m_visible; }

private:
    static void onVtkRenderEnd(vtkObject* caller, unsigned long eid, void* clientData, void* callData);
    void updateLabelScreenPosition();
    void removeAllActorsNoRender();
    vtkSmartPointer<vtkActor> makeLineActor(const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                                            double r, double g, double bl, float lineWidth,
                                            bool dashed = false);
    vtkSmartPointer<vtkActor> makeSphereActor(const Eigen::Vector3d& center, double radiusMm,
                                              double r, double g, double bl);

    QPointer<VTKViewerWidget> m_vtkWidget;
    vtkWeakPointer<vtkRenderer> m_renderer;
    QPointer<QLabel> m_calloutLabel;

    vtkSmartPointer<vtkActor> m_mainLineActor;
    vtkSmartPointer<vtkActor> m_p1SphereActor;
    vtkSmartPointer<vtkActor> m_p2SphereActor;
    vtkSmartPointer<vtkActor> m_dxActor;
    vtkSmartPointer<vtkActor> m_dyActor;
    vtkSmartPointer<vtkActor> m_dzActor;
    vtkSmartPointer<vtkCallbackCommand> m_endRenderCb;
    unsigned long m_endRenderTag = 0;

    bool m_visible = false;
    Eigen::Vector3d m_anchorWorld = Eigen::Vector3d::Zero();
};
