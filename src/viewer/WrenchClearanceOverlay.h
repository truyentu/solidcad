/**
 * @file WrenchClearanceOverlay.h
 * @brief Layer-3 translucent VTK cylinder preview for DIN 3124 virtual socket wrench clearance
 */

#pragma once

#include <Eigen/Core>
#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

class vtkActor;
class vtkCylinderSource;
class vtkMatrix4x4;
class vtkPolyDataMapper;
class vtkRenderer;

class WrenchClearanceOverlay : public QObject
{
    Q_OBJECT

public:
    explicit WrenchClearanceOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~WrenchClearanceOverlay() override;

    void update(const Eigen::Vector3d& origin,
                const Eigen::Vector3d& axis,
                double socketRadiusMm,
                double socketLengthMm,
                bool collision);
    void clear();

    bool isVisible() const noexcept { return m_visible; }

private:
    void renderIfReady();

    vtkWeakPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkCylinderSource> m_cylinder;
    vtkSmartPointer<vtkPolyDataMapper> m_mapper;
    vtkSmartPointer<vtkActor> m_actor;
    vtkSmartPointer<vtkMatrix4x4> m_matrix;

    bool m_actorAdded = false;
    bool m_visible = false;
};
