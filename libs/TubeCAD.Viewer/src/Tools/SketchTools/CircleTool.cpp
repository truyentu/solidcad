// libs/TubeCAD.Viewer/src/Tools/SketchTools/CircleTool.cpp
#include <TubeCAD/Viewer/Tools/SketchTools/CircleTool.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <cmath>

namespace TubeCAD::Viewer {

CircleTool::CircleTool(QObject* parent)
    : ISketchTool(parent)
{
}

void CircleTool::activate() {
    m_centerPoint.reset();
    m_radius = 0.0;
    m_isDrawing = false;
}

void CircleTool::deactivate() {
    m_centerPoint.reset();
    m_radius = 0.0;
    m_isDrawing = false;
}

void CircleTool::onMousePress(int x, int y, Qt::MouseButton button) {
    if (button != Qt::LeftButton) return;

    // TODO: Convert screen coords to sketch coords
    gp_Pnt2d sketchPoint(x, y);

    if (!m_centerPoint) {
        m_centerPoint = sketchPoint;
        m_isDrawing = true;
    } else {
        // Complete circle
        double dx = sketchPoint.X() - m_centerPoint->X();
        double dy = sketchPoint.Y() - m_centerPoint->Y();
        m_radius = std::sqrt(dx * dx + dy * dy);

        if (m_sketch && m_radius > 0.1) {
            m_sketch->addCircle(m_centerPoint->X(), m_centerPoint->Y(), m_radius);
        }

        m_centerPoint.reset();
        m_isDrawing = false;

        emit toolCompleted();
    }
}

void CircleTool::onMouseMove(int x, int y) {
    if (m_isDrawing && m_centerPoint) {
        // TODO: Convert screen coords to sketch coords
        double dx = x - m_centerPoint->X();
        double dy = y - m_centerPoint->Y();
        m_radius = std::sqrt(dx * dx + dy * dy);
        // TODO: Update preview circle visualization
    }
}

void CircleTool::onMouseRelease(int x, int y, Qt::MouseButton button) {
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(button);
}

void CircleTool::onKeyPress(int key) {
    switch (key) {
        case Qt::Key_Escape:
            m_centerPoint.reset();
            m_isDrawing = false;
            emit toolCancelled();
            break;
    }
}

} // namespace TubeCAD::Viewer
