// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Plane.h
#pragma once

#include "Point3.h"
#include "Vector3.h"
#include <gp_Pln.hxx>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Plane wrapper around gp_Pln
 */
class Plane {
public:
    Plane() : m_pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)) {}

    Plane(const Point3& origin, const Vector3& normal)
        : m_pln(origin.toOcct(), gp_Dir(normal.toOcct())) {}

    explicit Plane(const gp_Pln& pln) : m_pln(pln) {}

    // Accessors
    Point3 origin() const { return Point3(m_pln.Location()); }
    Vector3 normal() const { return Vector3(m_pln.Axis().Direction().X(),
                                            m_pln.Axis().Direction().Y(),
                                            m_pln.Axis().Direction().Z()); }

    Vector3 xAxis() const { return Vector3(m_pln.XAxis().Direction().X(),
                                           m_pln.XAxis().Direction().Y(),
                                           m_pln.XAxis().Direction().Z()); }

    Vector3 yAxis() const { return Vector3(m_pln.YAxis().Direction().X(),
                                           m_pln.YAxis().Direction().Y(),
                                           m_pln.YAxis().Direction().Z()); }

    // Distance from point to plane
    double distance(const Point3& point) const {
        return m_pln.Distance(point.toOcct());
    }

    // Project point onto plane
    Point3 project(const Point3& point) const {
        gp_Pnt projected = point.toOcct();
        double d = m_pln.Distance(projected);
        gp_Vec n(m_pln.Axis().Direction());
        projected.Translate(-d * n);
        return Point3(projected);
    }

    // OCCT interop
    const gp_Pln& toOcct() const { return m_pln; }
    gp_Pln& toOcct() { return m_pln; }

    // Standard planes
    static Plane XY() { return Plane(Point3::origin(), Vector3::unitZ()); }
    static Plane XZ() { return Plane(Point3::origin(), Vector3::unitY()); }
    static Plane YZ() { return Plane(Point3::origin(), Vector3::unitX()); }

private:
    gp_Pln m_pln;
};

} // namespace TubeCAD::Geometry
