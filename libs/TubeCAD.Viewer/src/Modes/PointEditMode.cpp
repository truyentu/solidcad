// libs/TubeCAD.Viewer/src/Modes/PointEditMode.cpp
#include <TubeCAD/Viewer/Modes/PointEditMode.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>

namespace TubeCAD::Viewer {

PointEditMode::PointEditMode(ViewerWidget* viewer)
    : IViewerMode(viewer)
{
}

void PointEditMode::activate() {
    m_selectedPointIndex = -1;
    m_isDragging = false;
}

void PointEditMode::deactivate() {
    m_selectedPointIndex = -1;
    m_isDragging = false;
}

void PointEditMode::onMousePress(int x, int y, Qt::MouseButton button) {
    if (button == Qt::LeftButton) {
        // TODO: Pick centerline point at position
        // m_selectedPointIndex = pickPoint(x, y);
        if (m_selectedPointIndex >= 0) {
            m_isDragging = true;
        }
    }
    Q_UNUSED(x);
    Q_UNUSED(y);
}

void PointEditMode::onMouseMove(int x, int y) {
    if (m_isDragging && m_selectedPointIndex >= 0) {
        // TODO: Move point to new position
        auto pickResult = viewer()->pickPointOnMesh(x, y);
        if (pickResult) {
            // Update point position
            viewer()->refresh();
        }
    }
}

void PointEditMode::onMouseRelease(int x, int y, Qt::MouseButton button) {
    Q_UNUSED(x);
    Q_UNUSED(y);
    if (button == Qt::LeftButton) {
        m_isDragging = false;
    }
}

void PointEditMode::onKeyPress(int key) {
    switch (key) {
        case Qt::Key_Escape:
            emit modeCancelled();
            break;
        case Qt::Key_Delete:
            if (m_selectedPointIndex >= 0) {
                // TODO: Delete selected point
            }
            break;
    }
}

} // namespace TubeCAD::Viewer
