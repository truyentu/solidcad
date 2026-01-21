// libs/TubeCAD.Viewer/src/Modes/NormalMode.cpp
#include <TubeCAD/Viewer/Modes/NormalMode.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Selection/SelectionManager.h>

namespace TubeCAD::Viewer {

NormalMode::NormalMode(ViewerWidget* viewer)
    : IViewerMode(viewer)
{
}

void NormalMode::activate() {
    // Normal mode is always active - no special setup needed
}

void NormalMode::deactivate() {
    // Nothing to cleanup
}

void NormalMode::onMousePress(int x, int y, Qt::MouseButton button) {
    m_lastX = x;
    m_lastY = y;

    if (button == Qt::LeftButton) {
        // Try to select at click position
        if (viewer()->selectionManager()) {
            viewer()->selectionManager()->selectAt(x, y, false);
        }
    }
}

void NormalMode::onMouseMove(int x, int y) {
    // Update preselection highlight
    if (viewer()->selectionManager()) {
        viewer()->selectionManager()->updatePreselection(x, y);
    }
    m_lastX = x;
    m_lastY = y;
}

void NormalMode::onMouseRelease(int x, int y, Qt::MouseButton button) {
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(button);
}

void NormalMode::onKeyPress(int key) {
    switch (key) {
        case Qt::Key_Escape:
            if (viewer()->selectionManager()) {
                viewer()->selectionManager()->clearSelection();
            }
            break;
        case Qt::Key_Delete:
            // TODO: Delete selected features
            break;
    }
}

} // namespace TubeCAD::Viewer
