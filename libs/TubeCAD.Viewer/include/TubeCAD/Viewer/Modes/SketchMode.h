// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h
#pragma once

#include "IViewerMode.h"
#include <memory>

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::Viewer {

class ViewerWidget;
class ITool;

/**
 * @brief Mode for 2D sketch editing (Workflow A)
 *
 * Features:
 * - Constrained 2D drawing on a plane
 * - Snap to grid and entities
 * - Tool switching (line, circle, arc)
 * - Constraint visualization
 */
class SketchMode : public IViewerMode {
    Q_OBJECT

public:
    explicit SketchMode(ViewerWidget* viewer);
    ~SketchMode() override;

    QString name() const override { return "Sketch"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Active Sketch ===
    void setActiveSketch(Model::Sketch* sketch);
    Model::Sketch* activeSketch() const { return m_activeSketch; }

    // === Tool Management ===
    enum class ToolType {
        Select,
        Line,
        Circle,
        Arc,
        Rectangle,
        Point
    };

    void setTool(ToolType tool);
    ToolType currentTool() const { return m_currentToolType; }

signals:
    void sketchCompleted();
    void sketchCancelled();
    void toolChanged(ToolType tool);

private:
    Model::Sketch* m_activeSketch = nullptr;
    ToolType m_currentToolType = ToolType::Select;
    std::unique_ptr<ITool> m_lineTool;
    std::unique_ptr<ITool> m_circleTool;
    ITool* m_currentTool = nullptr;
};

} // namespace TubeCAD::Viewer
