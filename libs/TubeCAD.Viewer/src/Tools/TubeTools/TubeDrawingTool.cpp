// libs/TubeCAD.Viewer/src/Tools/TubeTools/TubeDrawingTool.cpp
#include <TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h>
#include <TubeCAD/Viewer/Core/ViewerWidget.h>

namespace TubeCAD::Viewer {

TubeDrawingTool::TubeDrawingTool(ViewerWidget* viewer, QObject* parent)
    : ITool(parent)
    , m_viewer(viewer)
{
}

TubeDrawingTool::~TubeDrawingTool() = default;

void TubeDrawingTool::activate() {
    clear();
}

void TubeDrawingTool::deactivate() {
    // Keep points in case mode is reactivated
}

void TubeDrawingTool::clear() {
    m_points.clear();
    m_hasPreview = false;
}

void TubeDrawingTool::onMousePress(int x, int y, Qt::MouseButton button) {
    if (button == Qt::LeftButton) {
        // Try to pick a point on mesh
        auto pickResult = m_viewer->pickPointOnMesh(x, y);
        if (pickResult) {
            gp_Pnt point = *pickResult;

            if (m_points.empty()) {
                // First point - anchor
                m_points.push_back(point);
                emit anchorPlaced(point);
            } else {
                // Subsequent points
                m_points.push_back(point);
                emit pointAdded(static_cast<int>(m_points.size()) - 1, point);

                // Check if bend is needed
                if (m_points.size() >= 3 && m_autoArcEnabled) {
                    // TODO: Calculate angle and emit bendRadiusRequired if needed
                }
            }
        }
    } else if (button == Qt::RightButton) {
        // Undo last point
        if (!m_points.empty()) {
            m_points.pop_back();
        }
    }
}

void TubeDrawingTool::onMouseMove(int x, int y) {
    // Update preview point
    auto pickResult = m_viewer->pickPointOnMesh(x, y);
    if (pickResult) {
        m_previewPoint = *pickResult;
        m_hasPreview = true;

        if (!m_points.empty()) {
            emit pointMoved(static_cast<int>(m_points.size()), m_previewPoint);
        }
    } else {
        m_hasPreview = false;
    }
}

void TubeDrawingTool::onMouseRelease(int x, int y, Qt::MouseButton button) {
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(button);
}

void TubeDrawingTool::onKeyPress(int key) {
    switch (key) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_points.size() >= 2) {
                emit centerlineCompleted();
            }
            break;

        case Qt::Key_Escape:
            clear();
            emit toolCancelled();
            break;

        case Qt::Key_Backspace:
        case Qt::Key_Z:
            // Undo last point
            if (!m_points.empty()) {
                m_points.pop_back();
            }
            break;
    }
}

} // namespace TubeCAD::Viewer
