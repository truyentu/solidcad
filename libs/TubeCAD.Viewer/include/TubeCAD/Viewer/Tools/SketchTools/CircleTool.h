// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/CircleTool.h
#pragma once

#include "ISketchTool.h"
#include <gp_Pnt2d.hxx>
#include <optional>

namespace TubeCAD::Viewer {

/**
 * @brief Tool for drawing circles in sketch mode
 */
class CircleTool : public ISketchTool {
    Q_OBJECT

public:
    explicit CircleTool(QObject* parent = nullptr);
    ~CircleTool() override = default;

    QString name() const override { return "Circle"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

private:
    std::optional<gp_Pnt2d> m_centerPoint;
    double m_radius = 0.0;
    bool m_isDrawing = false;
};

} // namespace TubeCAD::Viewer
