// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Point3.h
#pragma once

#include "Vector3.h"
#include <gp_Pnt.hxx>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Point wrapper around gp_Pnt
 */
class Point3 {
public:
    Point3() : m_pnt(0, 0, 0) {}
    Point3(double x, double y, double z) : m_pnt(x, y, z) {}
    explicit Point3(const gp_Pnt& pnt) : m_pnt(pnt) {}

    // Accessors
    double x() const { return m_pnt.X(); }
    double y() const { return m_pnt.Y(); }
    double z() const { return m_pnt.Z(); }

    void setX(double x) { m_pnt.SetX(x); }
    void setY(double y) { m_pnt.SetY(y); }
    void setZ(double z) { m_pnt.SetZ(z); }

    // Operations
    double distanceTo(const Point3& other) const {
        return m_pnt.Distance(other.m_pnt);
    }

    double distanceSquaredTo(const Point3& other) const {
        return m_pnt.SquareDistance(other.m_pnt);
    }

    Point3 midpoint(const Point3& other) const {
        return Point3(
            (x() + other.x()) / 2.0,
            (y() + other.y()) / 2.0,
            (z() + other.z()) / 2.0
        );
    }

    // Point + Vector = Point
    Point3 operator+(const Vector3& vec) const {
        return Point3(m_pnt.Translated(vec.toOcct()));
    }

    Point3& operator+=(const Vector3& vec) {
        m_pnt.Translate(vec.toOcct());
        return *this;
    }

    // Point - Point = Vector
    Vector3 operator-(const Point3& other) const {
        return Vector3(
            x() - other.x(),
            y() - other.y(),
            z() - other.z()
        );
    }

    // Point - Vector = Point
    Point3 operator-(const Vector3& vec) const {
        return Point3(
            x() - vec.x(),
            y() - vec.y(),
            z() - vec.z()
        );
    }

    bool operator==(const Point3& other) const {
        return m_pnt.IsEqual(other.m_pnt, 1e-10);
    }

    bool operator!=(const Point3& other) const {
        return !(*this == other);
    }

    // OCCT interop
    const gp_Pnt& toOcct() const { return m_pnt; }
    gp_Pnt& toOcct() { return m_pnt; }

    // Static helpers
    static Point3 origin() { return Point3(0, 0, 0); }

private:
    gp_Pnt m_pnt;
};

} // namespace TubeCAD::Geometry
