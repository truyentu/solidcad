// libs/TubeCAD.Model/src/Sketch/SketchCircle.cpp
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

namespace TubeCAD::Model {

SketchCircle::SketchCircle(Sketch* parent, int id, SketchPoint* center, double radius)
    : m_id(id), m_sketch(parent), m_center(center), m_radius(radius)
{
}

bool SketchCircle::isFullyConstrained() const {
    // Circle is constrained if center is constrained and radius is constrained
    return m_center->isFullyConstrained() && !m_constraints.empty();
}

void SketchCircle::boundingBox(Geometry::Point3& min, Geometry::Point3& max) const {
    double cx = m_center->x();
    double cy = m_center->y();

    min = Geometry::Point3(cx - m_radius, cy - m_radius, 0);
    max = Geometry::Point3(cx + m_radius, cy + m_radius, 0);
}

} // namespace TubeCAD::Model
