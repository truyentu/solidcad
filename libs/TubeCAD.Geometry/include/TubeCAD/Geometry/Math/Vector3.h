// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Vector3.h
#pragma once

#include <gp_Vec.hxx>
#include <cmath>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Vector wrapper around gp_Vec
 *
 * Provides simpler API than raw OpenCASCADE.
 */
class Vector3 {
public:
    Vector3() : m_vec(0, 0, 0) {}
    Vector3(double x, double y, double z) : m_vec(x, y, z) {}
    explicit Vector3(const gp_Vec& vec) : m_vec(vec) {}

    // Accessors
    double x() const { return m_vec.X(); }
    double y() const { return m_vec.Y(); }
    double z() const { return m_vec.Z(); }

    void setX(double x) { m_vec.SetX(x); }
    void setY(double y) { m_vec.SetY(y); }
    void setZ(double z) { m_vec.SetZ(z); }

    // Operations
    double length() const { return m_vec.Magnitude(); }
    double lengthSquared() const { return m_vec.SquareMagnitude(); }

    Vector3 normalized() const {
        if (length() < 1e-10) return Vector3(0, 0, 0);
        gp_Vec n = m_vec.Normalized();
        return Vector3(n);
    }

    void normalize() {
        if (length() >= 1e-10) {
            m_vec.Normalize();
        }
    }

    double dot(const Vector3& other) const {
        return m_vec.Dot(other.m_vec);
    }

    Vector3 cross(const Vector3& other) const {
        return Vector3(m_vec.Crossed(other.m_vec));
    }

    double angle(const Vector3& other) const {
        return m_vec.Angle(other.m_vec);
    }

    // Operators
    Vector3 operator+(const Vector3& other) const {
        return Vector3(m_vec.Added(other.m_vec));
    }

    Vector3 operator-(const Vector3& other) const {
        return Vector3(m_vec.Subtracted(other.m_vec));
    }

    Vector3 operator*(double scalar) const {
        return Vector3(m_vec.Multiplied(scalar));
    }

    Vector3 operator/(double scalar) const {
        return Vector3(m_vec.Divided(scalar));
    }

    Vector3 operator-() const {
        return Vector3(-x(), -y(), -z());
    }

    Vector3& operator+=(const Vector3& other) {
        m_vec.Add(other.m_vec);
        return *this;
    }

    Vector3& operator-=(const Vector3& other) {
        m_vec.Subtract(other.m_vec);
        return *this;
    }

    Vector3& operator*=(double scalar) {
        m_vec.Multiply(scalar);
        return *this;
    }

    bool operator==(const Vector3& other) const {
        return m_vec.IsEqual(other.m_vec, 1e-10, 1e-10);
    }

    bool operator!=(const Vector3& other) const {
        return !(*this == other);
    }

    // OCCT interop
    const gp_Vec& toOcct() const { return m_vec; }
    gp_Vec& toOcct() { return m_vec; }

    // Static helpers
    static Vector3 unitX() { return Vector3(1, 0, 0); }
    static Vector3 unitY() { return Vector3(0, 1, 0); }
    static Vector3 unitZ() { return Vector3(0, 0, 1); }
    static Vector3 zero() { return Vector3(0, 0, 0); }

private:
    gp_Vec m_vec;
};

// Non-member operators
inline Vector3 operator*(double scalar, const Vector3& vec) {
    return vec * scalar;
}

} // namespace TubeCAD::Geometry
