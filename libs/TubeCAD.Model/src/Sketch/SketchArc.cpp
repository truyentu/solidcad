// libs/TubeCAD.Model/src/Sketch/SketchArc.cpp
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

SketchArc::SketchArc(Sketch* parent, int id, SketchPoint* center,
                     SketchPoint* start, SketchPoint* end)
    : m_id(id), m_sketch(parent), m_center(center), m_start(start), m_end(end)
{
}

bool SketchArc::isFullyConstrained() const {
    return m_center->isFullyConstrained() &&
           m_start->isFullyConstrained() &&
           m_end->isFullyConstrained();
}

void SketchArc::boundingBox(Geometry::Point3& min, Geometry::Point3& max) const {
    // Simplified: use bounding box of center and radius
    double r = radius();
    double cx = m_center->x();
    double cy = m_center->y();

    // For a proper implementation, we'd need to check if the arc
    // crosses the cardinal directions. For now, use full circle bounds.
    min = Geometry::Point3(cx - r, cy - r, 0);
    max = Geometry::Point3(cx + r, cy + r, 0);
}

double SketchArc::radius() const {
    double dx = m_start->x() - m_center->x();
    double dy = m_start->y() - m_center->y();
    return std::sqrt(dx * dx + dy * dy);
}

double SketchArc::startAngle() const {
    double dx = m_start->x() - m_center->x();
    double dy = m_start->y() - m_center->y();
    return std::atan2(dy, dx);
}

double SketchArc::endAngle() const {
    double dx = m_end->x() - m_center->x();
    double dy = m_end->y() - m_center->y();
    return std::atan2(dy, dx);
}

double SketchArc::sweepAngle() const {
    double start = startAngle();
    double end = endAngle();
    double sweep = end - start;

    // Normalize to positive angle
    if (sweep < 0) sweep += 2.0 * M_PI;

    return sweep;
}

double SketchArc::arcLength() const {
    return radius() * sweepAngle();
}

} // namespace TubeCAD::Model
