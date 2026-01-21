// libs/TubeCAD.Model/src/Sketch/SketchLine.cpp
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <cmath>
#include <algorithm>

namespace TubeCAD::Model {

SketchLine::SketchLine(Sketch* parent, int id, SketchPoint* start, SketchPoint* end)
    : m_id(id), m_sketch(parent), m_start(start), m_end(end)
{
}

bool SketchLine::isFullyConstrained() const {
    return m_start->isFullyConstrained() && m_end->isFullyConstrained();
}

void SketchLine::boundingBox(Geometry::Point3& min, Geometry::Point3& max) const {
    double x1 = m_start->x(), y1 = m_start->y();
    double x2 = m_end->x(), y2 = m_end->y();

    min = Geometry::Point3(std::min(x1, x2), std::min(y1, y2), 0);
    max = Geometry::Point3(std::max(x1, x2), std::max(y1, y2), 0);
}

double SketchLine::length() const {
    double dx = m_end->x() - m_start->x();
    double dy = m_end->y() - m_start->y();
    return std::sqrt(dx * dx + dy * dy);
}

Geometry::Point3 SketchLine::midpoint() const {
    return Geometry::Point3(
        (m_start->x() + m_end->x()) / 2.0,
        (m_start->y() + m_end->y()) / 2.0,
        0
    );
}

Geometry::Vector3 SketchLine::direction() const {
    double dx = m_end->x() - m_start->x();
    double dy = m_end->y() - m_start->y();
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-10) return Geometry::Vector3(1, 0, 0);
    return Geometry::Vector3(dx / len, dy / len, 0);
}

} // namespace TubeCAD::Model
