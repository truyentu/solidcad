// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/PointEditMode.h
#pragma once

#include "IViewerMode.h"

namespace TubeCAD::Viewer {

class ViewerWidget;

/**
 * @brief Mode for editing existing centerline points
 */
class PointEditMode : public IViewerMode {
    Q_OBJECT

public:
    explicit PointEditMode(ViewerWidget* viewer);
    ~PointEditMode() override = default;

    QString name() const override { return "Point Edit"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

private:
    int m_selectedPointIndex = -1;
    bool m_isDragging = false;
};

} // namespace TubeCAD::Viewer
