/**
 * @file LiveSectionOverlay.h
 * @brief VTK 3D Live Section polyline overlay and hardware vtkPlane Auto-Clip manager
 */

#pragma once

#include <QObject>
#include <QPointer>

#include <Eigen/Core>

#include <vtkSmartPointer.h>

#include <vector>

class VTKViewerWidget;
class vtkActor;
class vtkPlane;
class vtkPolyDataMapper;

class LiveSectionOverlay : public QObject
{
    Q_OBJECT

public:
    explicit LiveSectionOverlay(VTKViewerWidget* viewerWidget, QObject* parent = nullptr);
    ~LiveSectionOverlay() override;

    void setSectionPolylines(const std::vector<std::vector<Eigen::Vector3d>>& polylines);
    void setAutoClipPlane(bool enabled, const Eigen::Vector3d& origin, const Eigen::Vector3d& normal);
    void reapplyAutoClip();
    void clear();

    bool isSectionVisible() const noexcept { return m_sectionVisible; }
    bool isAutoClipEnabled() const noexcept { return m_autoClipEnabled; }

private:
    void applyAutoClipToMapper(bool triggerRender);
    void renderIfVisible();

    QPointer<VTKViewerWidget> m_viewerWidget;
    vtkSmartPointer<vtkPolyDataMapper> m_mapper;
    vtkSmartPointer<vtkActor> m_actor;
    vtkSmartPointer<vtkPlane> m_clipPlane;

    bool m_actorAdded = false;
    bool m_sectionVisible = false;
    bool m_autoClipEnabled = false;
    Eigen::Vector3d m_clipOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_clipNormal = Eigen::Vector3d::UnitZ();
};
