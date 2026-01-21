// libs/TubeCAD.Viewer/src/Modes/SketchMode.cpp
#include <TubeCAD/Viewer/Modes/SketchMode.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Tools/SketchTools/LineTool.h>
#include <TubeCAD/Viewer/Tools/SketchTools/CircleTool.h>

namespace TubeCAD::Viewer {

SketchMode::SketchMode(ViewerWidget* viewer)
    : IViewerMode(viewer)
{
    m_lineTool = std::make_unique<LineTool>(this);
    m_circleTool = std::make_unique<CircleTool>(this);
}

SketchMode::~SketchMode() = default;

void SketchMode::activate() {
    // TODO: Set up sketch plane visualization
    // TODO: Switch to orthographic camera if needed
    setTool(ToolType::Select);
}

void SketchMode::deactivate() {
    if (m_currentTool) {
        m_currentTool->deactivate();
        m_currentTool = nullptr;
    }
}

void SketchMode::setActiveSketch(Model::Sketch* sketch) {
    m_activeSketch = sketch;
    // Update tools with new sketch
    if (auto* lineTool = dynamic_cast<LineTool*>(m_lineTool.get())) {
        lineTool->setSketch(sketch);
    }
    if (auto* circleTool = dynamic_cast<CircleTool*>(m_circleTool.get())) {
        circleTool->setSketch(sketch);
    }
}

void SketchMode::setTool(ToolType tool) {
    if (m_currentTool) {
        m_currentTool->deactivate();
    }

    m_currentToolType = tool;

    switch (tool) {
        case ToolType::Line:
            m_currentTool = m_lineTool.get();
            break;
        case ToolType::Circle:
            m_currentTool = m_circleTool.get();
            break;
        default:
            m_currentTool = nullptr;
            break;
    }

    if (m_currentTool) {
        m_currentTool->activate();
    }

    emit toolChanged(tool);
}

void SketchMode::onMousePress(int x, int y, Qt::MouseButton button) {
    if (m_currentTool) {
        m_currentTool->onMousePress(x, y, button);
    }
}

void SketchMode::onMouseMove(int x, int y) {
    if (m_currentTool) {
        m_currentTool->onMouseMove(x, y);
    }
}

void SketchMode::onMouseRelease(int x, int y, Qt::MouseButton button) {
    if (m_currentTool) {
        m_currentTool->onMouseRelease(x, y, button);
    }
}

void SketchMode::onKeyPress(int key) {
    if (m_currentTool) {
        m_currentTool->onKeyPress(key);
    }

    switch (key) {
        case Qt::Key_Escape:
            emit sketchCancelled();
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            emit sketchCompleted();
            break;
        case Qt::Key_L:
            setTool(ToolType::Line);
            break;
        case Qt::Key_C:
            setTool(ToolType::Circle);
            break;
    }
}

} // namespace TubeCAD::Viewer
