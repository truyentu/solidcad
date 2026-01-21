// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Matrix4.h
#pragma once

#include "Point3.h"
#include "Vector3.h"
#include <gp_Trsf.hxx>
#include <gp_GTrsf.hxx>

namespace TubeCAD::Geometry {

/**
 * @brief 4x4 Transformation matrix wrapper around gp_Trsf
 *
 * Represents rotation, translation, and scale transformations.
 */
class Matrix4 {
public:
    Matrix4() : m_trsf() {}
    explicit Matrix4(const gp_Trsf& trsf) : m_trsf(trsf) {}

    // Translation
    static Matrix4 translation(double x, double y, double z) {
        Matrix4 m;
        m.m_trsf.SetTranslation(gp_Vec(x, y, z));
        return m;
    }

    static Matrix4 translation(const Vector3& v) {
        return translation(v.x(), v.y(), v.z());
    }

    // Rotation around axis
    static Matrix4 rotation(const Point3& origin, const Vector3& axis, double angleRad) {
        Matrix4 m;
        gp_Ax1 ax(origin.toOcct(), gp_Dir(axis.x(), axis.y(), axis.z()));
        m.m_trsf.SetRotation(ax, angleRad);
        return m;
    }

    // Rotation around X axis
    static Matrix4 rotationX(double angleRad) {
        return rotation(Point3::origin(), Vector3::unitX(), angleRad);
    }

    // Rotation around Y axis
    static Matrix4 rotationY(double angleRad) {
        return rotation(Point3::origin(), Vector3::unitY(), angleRad);
    }

    // Rotation around Z axis
    static Matrix4 rotationZ(double angleRad) {
        return rotation(Point3::origin(), Vector3::unitZ(), angleRad);
    }

    // Uniform scale
    static Matrix4 scale(double s) {
        Matrix4 m;
        m.m_trsf.SetScale(gp_Pnt(0, 0, 0), s);
        return m;
    }

    // Identity matrix
    static Matrix4 identity() {
        return Matrix4();
    }

    // Multiply matrices
    Matrix4 operator*(const Matrix4& other) const {
        Matrix4 result;
        result.m_trsf = m_trsf.Multiplied(other.m_trsf);
        return result;
    }

    Matrix4& operator*=(const Matrix4& other) {
        m_trsf.Multiply(other.m_trsf);
        return *this;
    }

    // Transform a point
    Point3 transform(const Point3& p) const {
        return Point3(p.toOcct().Transformed(m_trsf));
    }

    // Transform a vector
    Vector3 transform(const Vector3& v) const {
        return Vector3(v.toOcct().Transformed(m_trsf));
    }

    // Get inverse
    Matrix4 inverse() const {
        Matrix4 result;
        result.m_trsf = m_trsf.Inverted();
        return result;
    }

    // Get translation component
    Vector3 getTranslation() const {
        gp_XYZ t = m_trsf.TranslationPart();
        return Vector3(t.X(), t.Y(), t.Z());
    }

    // Check if identity
    bool isIdentity() const {
        return m_trsf.IsNegative() == false &&
               m_trsf.ScaleFactor() == 1.0 &&
               m_trsf.TranslationPart().Modulus() < 1e-10;
    }

    // OCCT interop
    const gp_Trsf& toOcct() const { return m_trsf; }
    gp_Trsf& toOcct() { return m_trsf; }

private:
    gp_Trsf m_trsf;
};

} // namespace TubeCAD::Geometry
