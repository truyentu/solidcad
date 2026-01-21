// libs/TubeCAD.Model/src/Sketch/SketchPoint.cpp
#include <TubeCAD/Model/Sketch/SketchPoint.h>

namespace TubeCAD::Model {

SketchPoint::SketchPoint(Sketch* parent, int id, double x, double y)
    : m_id(id), m_sketch(parent), m_x(x), m_y(y)
{
}

void SketchPoint::boundingBox(Geometry::Point3& min, Geometry::Point3& max) const {
    min = Geometry::Point3(m_x, m_y, 0);
    max = Geometry::Point3(m_x, m_y, 0);
}

} // namespace TubeCAD::Model
