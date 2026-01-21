// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/LineTool.h
#pragma once

#include "ISketchTool.h"
#include <gp_Pnt2d.hxx>
#include <optional>

namespace TubeCAD::Viewer {

/**
 * @brief Tool for drawing lines in sketch mode
 */
class LineTool : public ISketchTool {
    Q_OBJECT

public:
    explicit LineTool(QObject* parent = nullptr);
    ~LineTool() override = default;

    QString name() const override { return "Line"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

private:
    std::optional<gp_Pnt2d> m_startPoint;
    gp_Pnt2d m_currentPoint;
    bool m_isDrawing = false;
};

} // namespace TubeCAD::Viewer
