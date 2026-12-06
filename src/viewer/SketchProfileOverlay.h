/**
 * @file SketchProfileOverlay.h
 * @brief Layer-3 translucent Fusion Blue shading overlay for detected 2D Sketch closed profiles
 */

#pragma once

#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

class vtkActor;
class vtkPolyDataMapper;
class vtkRenderer;

namespace TubeCAD::Model {
class Sketch;
}

class SketchProfileOverlay : public QObject
{
    Q_OBJECT

public:
    explicit SketchProfileOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SketchProfileOverlay() override;

    void setSketch(TubeCAD::Model::Sketch* sketch);
    void update();
    void clear();
    void setVisible(bool visible);
    void setOriginVisible(bool visible);

    bool isVisible() const noexcept { return m_visible; }
    bool isOriginVisible() const noexcept { return m_showOrigin; }
    int profileCount() const noexcept { return m_profileCount; }

private:
    void renderIfReady();

    vtkWeakPointer<vtkRenderer> m_renderer;
    TubeCAD::Model::Sketch* m_sketch = nullptr;

    vtkSmartPointer<vtkPolyDataMapper> m_mapper;
    vtkSmartPointer<vtkActor> m_actor;
    vtkSmartPointer<vtkPolyDataMapper> m_originMapper;
    vtkSmartPointer<vtkActor> m_originActor;

    bool m_actorAdded = false;
    bool m_originActorAdded = false;
    bool m_visible = false;
    bool m_showOrigin = true;
    int m_profileCount = 0;
};
