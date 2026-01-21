// libs/TubeCAD.Model/src/Drawing/DrawingView.cpp
#include <TubeCAD/Model/Drawing/DrawingView.h>

namespace TubeCAD::Model {

DrawingView::DrawingView(IDocument* source, ViewType type)
    : m_viewType(type)
    , m_source(source)
{
    // Set default name based on view type
    switch (type) {
        case ViewType::Front: m_name = "Front View"; break;
        case ViewType::Back: m_name = "Back View"; break;
        case ViewType::Left: m_name = "Left View"; break;
        case ViewType::Right: m_name = "Right View"; break;
        case ViewType::Top: m_name = "Top View"; break;
        case ViewType::Bottom: m_name = "Bottom View"; break;
        case ViewType::Isometric: m_name = "Isometric View"; break;
        case ViewType::Section: m_name = "Section View"; break;
        case ViewType::Detail: m_name = "Detail View"; break;
    }
}

void DrawingView::setPosition(double x, double y) {
    m_posX = x;
    m_posY = y;
}

void DrawingView::setScale(double scale) {
    m_scale = scale;
}

void DrawingView::setRotation(double degrees) {
    m_rotation = degrees;
}

void DrawingView::setShowHiddenLines(bool show) {
    m_showHiddenLines = show;
}

void DrawingView::rebuild() {
    // TODO: Implement view projection
    // This would use HLRBRep_Algo for hidden line removal
}

void DrawingView::setSectionPlane(const Geometry::Plane& plane) {
    m_sectionPlane = plane;
}

void DrawingView::setDetailRegion(double cx, double cy, double radius) {
    m_detailCenterX = cx;
    m_detailCenterY = cy;
    m_detailRadius = radius;
}

} // namespace TubeCAD::Model
