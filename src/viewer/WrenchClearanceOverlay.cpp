/**
 * @file WrenchClearanceOverlay.cpp
 * @brief Renders a translucent green/red DIN 3124 virtual socket cylinder in VTK
 */

#include "WrenchClearanceOverlay.h"

#include <Eigen/Geometry>

#include <vtkActor.h>
#include <vtkCylinderSource.h>
#include <vtkMatrix4x4.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kFlangeOffsetMm = 1.0;

constexpr double kClearR = 0.06;
constexpr double kClearG = 0.73;
constexpr double kClearB = 0.51;
constexpr double kClearOpacity = 0.38;

constexpr double kCollisionR = 0.94;
constexpr double kCollisionG = 0.27;
constexpr double kCollisionB = 0.27;
constexpr double kCollisionOpacity = 0.48;

} // namespace

WrenchClearanceOverlay::WrenchClearanceOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
    m_cylinder = vtkSmartPointer<vtkCylinderSource>::New();
    m_cylinder->SetResolution(48);
    m_cylinder->CappingOn();
    m_cylinder->SetCenter(0.0, 0.0, 0.0);
    m_cylinder->SetRadius(13.0);
    m_cylinder->SetHeight(59.0);

    m_mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_mapper->SetInputConnection(m_cylinder->GetOutputPort());
    m_mapper->ScalarVisibilityOff();

    m_matrix = vtkSmartPointer<vtkMatrix4x4>::New();
    m_matrix->Identity();

    m_actor = vtkSmartPointer<vtkActor>::New();
    m_actor->SetMapper(m_mapper);
    m_actor->SetUserMatrix(m_matrix);
    m_actor->PickableOff();
    m_actor->SetVisibility(0);

    if (vtkProperty* prop = m_actor->GetProperty()) {
        prop->SetColor(kClearR, kClearG, kClearB);
        prop->SetOpacity(kClearOpacity);
        prop->SetAmbient(0.25);
        prop->SetDiffuse(0.75);
        prop->SetSpecular(0.15);
        prop->BackfaceCullingOff();
        prop->FrontfaceCullingOff();
    }
}

WrenchClearanceOverlay::~WrenchClearanceOverlay()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && m_actorAdded && m_actor) {
        ren->RemoveActor(m_actor);
    }
    m_actorAdded = false;
    m_visible = false;
}

void WrenchClearanceOverlay::update(const Eigen::Vector3d& origin,
                                    const Eigen::Vector3d& axis,
                                    double socketRadiusMm,
                                    double socketLengthMm,
                                    bool collision)
{
    const double axisLen = axis.norm();
    if (!origin.allFinite() || !axis.allFinite() ||
        !std::isfinite(axisLen) || axisLen <= 1e-9 ||
        !std::isfinite(socketRadiusMm) || socketRadiusMm <= 1e-3 ||
        !std::isfinite(socketLengthMm) || socketLengthMm <= kFlangeOffsetMm + 0.1) {
        clear();
        return;
    }

    const Eigen::Vector3d ey = axis / axisLen;
    const Eigen::Vector3d ref = (std::abs(ey.x()) < 0.9)
        ? Eigen::Vector3d(1.0, 0.0, 0.0)
        : Eigen::Vector3d(0.0, 1.0, 0.0);
    const Eigen::Vector3d ex = ey.cross(ref).normalized();
    const Eigen::Vector3d ez = ex.cross(ey).normalized();

    const double height = std::max(0.5, socketLengthMm - kFlangeOffsetMm);
    const Eigen::Vector3d mid = origin + (kFlangeOffsetMm + 0.5 * height) * ey;

    m_cylinder->SetRadius(socketRadiusMm);
    m_cylinder->SetHeight(height);
    m_cylinder->Update();

    // Map vtkCylinderSource local +Y axis onto outward unit axis ey, centered at mid.
    m_matrix->Identity();
    for (int r = 0; r < 3; ++r) {
        m_matrix->SetElement(r, 0, ex[r]);
        m_matrix->SetElement(r, 1, ey[r]);
        m_matrix->SetElement(r, 2, ez[r]);
        m_matrix->SetElement(r, 3, mid[r]);
    }
    m_matrix->Modified();

    if (vtkProperty* prop = m_actor->GetProperty()) {
        if (collision) {
            prop->SetColor(kCollisionR, kCollisionG, kCollisionB);
            prop->SetOpacity(kCollisionOpacity);
        } else {
            prop->SetColor(kClearR, kClearG, kClearB);
            prop->SetOpacity(kClearOpacity);
        }
    }

    if (vtkRenderer* ren = m_renderer.Get(); ren && !m_actorAdded) {
        ren->AddActor(m_actor);
        m_actorAdded = true;
    }
    m_actor->SetVisibility(1);
    m_visible = true;
    renderIfReady();
}

void WrenchClearanceOverlay::clear()
{
    const bool wasVisible = m_visible || (m_actor && m_actor->GetVisibility() != 0) || m_actorAdded;
    if (m_actor) {
        m_actor->SetVisibility(0);
    }
    if (vtkRenderer* ren = m_renderer.Get(); ren && m_actorAdded && m_actor) {
        ren->RemoveActor(m_actor);
        m_actorAdded = false;
    }
    m_visible = false;
    if (wasVisible) {
        renderIfReady();
    }
}

void WrenchClearanceOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}
