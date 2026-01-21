// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/NormalMode.h
#pragma once

#include "IViewerMode.h"

namespace TubeCAD::Viewer {

class ViewerWidget;

/**
 * @brief Normal viewing mode
 *
 * Standard camera controls (pan, zoom, rotate).
 * Click to select features.
 */
class NormalMode : public IViewerMode {
    Q_OBJECT

public:
    explicit NormalMode(ViewerWidget* viewer);
    ~NormalMode() override = default;

    QString name() const override { return "Normal"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

private:
    int m_lastX = 0;
    int m_lastY = 0;
};

} // namespace TubeCAD::Viewer
