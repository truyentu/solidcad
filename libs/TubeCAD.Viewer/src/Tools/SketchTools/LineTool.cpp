// libs/TubeCAD.Viewer/src/Tools/SketchTools/LineTool.cpp
#include <TubeCAD/Viewer/Tools/SketchTools/LineTool.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

namespace TubeCAD::Viewer {

LineTool::LineTool(QObject* parent)
    : ISketchTool(parent)
{
}

void LineTool::activate() {
    m_startPoint.reset();
    m_isDrawing = false;
}

void LineTool::deactivate() {
    m_startPoint.reset();
    m_isDrawing = false;
}

void LineTool::onMousePress(int x, int y, Qt::MouseButton button) {
    if (button != Qt::LeftButton) return;

    // TODO: Convert screen coords to sketch coords
    gp_Pnt2d sketchPoint(x, y);

    if (!m_startPoint) {
        m_startPoint = sketchPoint;
        m_isDrawing = true;
    } else {
        // Complete line
        if (m_sketch) {
            m_sketch->addLine(m_startPoint->X(), m_startPoint->Y(),
                             sketchPoint.X(), sketchPoint.Y());
        }

        // Start next line from end point (chain mode)
        m_startPoint = sketchPoint;

        emit toolCompleted();
    }
}

void LineTool::onMouseMove(int x, int y) {
    if (m_isDrawing) {
        // TODO: Convert screen coords to sketch coords
        m_currentPoint = gp_Pnt2d(x, y);
        // TODO: Update preview line visualization
    }
}

void LineTool::onMouseRelease(int x, int y, Qt::MouseButton button) {
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(button);
}

void LineTool::onKeyPress(int key) {
    switch (key) {
        case Qt::Key_Escape:
            m_startPoint.reset();
            m_isDrawing = false;
            emit toolCancelled();
            break;
    }
}

} // namespace TubeCAD::Viewer
