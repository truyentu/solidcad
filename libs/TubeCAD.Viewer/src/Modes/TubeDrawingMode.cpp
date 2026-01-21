// libs/TubeCAD.Viewer/src/Modes/TubeDrawingMode.cpp
#include <TubeCAD/Viewer/Modes/TubeDrawingMode.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>

namespace TubeCAD::Viewer {

TubeDrawingMode::TubeDrawingMode(ViewerWidget* viewer)
    : IViewerMode(viewer)
{
    m_tool = std::make_unique<TubeDrawingTool>(viewer, this);

    connect(m_tool.get(), &TubeDrawingTool::centerlineCompleted,
            this, [this]() {
                emit tubeCompleted(m_activeTube);
            });
}

TubeDrawingMode::~TubeDrawingMode() = default;

void TubeDrawingMode::activate() {
    if (m_tool) {
        m_tool->setOuterDiameter(m_outerDiameter);
        m_tool->setDefaultBendRadius(m_defaultBendRadius);
        m_tool->activate();
    }
}

void TubeDrawingMode::deactivate() {
    if (m_tool) {
        m_tool->deactivate();
    }
}

void TubeDrawingMode::setActiveTube(Model::TubeFeature* tube) {
    m_activeTube = tube;
    if (tube) {
        m_outerDiameter = tube->outerDiameter();
        m_defaultBendRadius = tube->bendRadius();
        if (m_tool) {
            m_tool->setOuterDiameter(m_outerDiameter);
            m_tool->setDefaultBendRadius(m_defaultBendRadius);
        }
    }
}

void TubeDrawingMode::setOuterDiameter(double od) {
    m_outerDiameter = od;
    if (m_tool) {
        m_tool->setOuterDiameter(od);
    }
}

void TubeDrawingMode::setDefaultBendRadius(double radius) {
    m_defaultBendRadius = radius;
    if (m_tool) {
        m_tool->setDefaultBendRadius(radius);
    }
}

void TubeDrawingMode::onMousePress(int x, int y, Qt::MouseButton button) {
    if (m_tool) {
        m_tool->onMousePress(x, y, button);
    }
}

void TubeDrawingMode::onMouseMove(int x, int y) {
    if (m_tool) {
        m_tool->onMouseMove(x, y);
    }
}

void TubeDrawingMode::onMouseRelease(int x, int y, Qt::MouseButton button) {
    if (m_tool) {
        m_tool->onMouseRelease(x, y, button);
    }
}

void TubeDrawingMode::onKeyPress(int key) {
    if (m_tool) {
        m_tool->onKeyPress(key);
    }

    switch (key) {
        case Qt::Key_Escape:
            m_tool->clear();
            emit tubeCancelled();
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            emit tubeCompleted(m_activeTube);
            break;
    }
}

} // namespace TubeCAD::Viewer
