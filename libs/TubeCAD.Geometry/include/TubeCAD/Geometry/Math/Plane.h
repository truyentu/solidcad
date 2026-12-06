// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Plane.h
#pragma once

#include "Point3.h"
#include "Vector3.h"
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <cmath>
#include <utility>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Plane wrapper around gp_Pln with orthonormal local frame helpers.
 */
class Plane {
public:
    Plane() : m_pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)) {}

    Plane(const Point3& origin, const Vector3& normal)
        : m_pln(origin.toOcct(), gp_Dir(normal.toOcct())) {}

    Plane(const Point3& origin, const Vector3& normal, const Vector3& xAxis)
        : m_pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1))
    {
        auto ok3 = [](double a, double b, double c) { return std::isfinite(a) && std::isfinite(b) && std::isfinite(c); };
        if (!ok3(origin.x(), origin.y(), origin.z()) || !ok3(normal.x(), normal.y(), normal.z())) return;
        const double nLen = normal.length();
        if (!std::isfinite(nLen) || nLen <= 1e-12) return;
        const gp_Dir nDir(normal.x() / nLen, normal.y() / nLen, normal.z() / nLen);
        if (ok3(xAxis.x(), xAxis.y(), xAxis.z())) {
            const double xAxisLen = xAxis.length();
            if (std::isfinite(xAxisLen) && xAxisLen > 1e-12) {
                const Vector3 xUnit(xAxis.x() / xAxisLen, xAxis.y() / xAxisLen, xAxis.z() / xAxisLen);
                const Vector3 nUnit(nDir.X(), nDir.Y(), nDir.Z());
                const Vector3 xProj = xUnit - nUnit * xUnit.dot(nUnit);
                if (const double projLen = xProj.length(); std::isfinite(projLen) && projLen > 1e-9) {
                    const gp_Dir xDir(xProj.x() / projLen, xProj.y() / projLen, xProj.z() / projLen);
                    m_pln = gp_Pln(gp_Ax3(origin.toOcct(), nDir, xDir));
                    return;
                }
            }
        }
        m_pln = gp_Pln(origin.toOcct(), nDir);
    }

    explicit Plane(const gp_Pln& pln) : m_pln(pln) {}

    // Accessors
    Point3 origin() const { return Point3(m_pln.Location()); }
    Vector3 normal() const {
        return Vector3(m_pln.Axis().Direction().X(),
                       m_pln.Axis().Direction().Y(),
                       m_pln.Axis().Direction().Z());
    }

    Vector3 xAxis() const {
        return Vector3(m_pln.XAxis().Direction().X(),
                       m_pln.XAxis().Direction().Y(),
                       m_pln.XAxis().Direction().Z());
    }

    Vector3 yAxis() const {
        return Vector3(m_pln.YAxis().Direction().X(),
                       m_pln.YAxis().Direction().Y(),
                       m_pln.YAxis().Direction().Z());
    }

    // Signed distance from point to plane along plane normal
    double signedDistance(const Point3& point) const {
        const gp_Vec rel(m_pln.Location(), point.toOcct());
        const gp_Vec n(m_pln.Axis().Direction());
        return rel.Dot(n);
    }

    // Unsigned distance from point to plane
    double distance(const Point3& point) const {
        return std::abs(signedDistance(point));
    }

    // Orthogonal projection of point onto plane (handles both sides cleanly)
    Point3 project(const Point3& point) const {
        gp_Pnt projected = point.toOcct();
        const double d = signedDistance(point);
        const gp_Vec n(m_pln.Axis().Direction());
        projected.Translate(-d * n);
        return Point3(projected);
    }

    // Orthonormal 2D <-> 3D frame conversions
    Point3 toWorld3D(double u, double v) const {
        const gp_Pnt o = m_pln.Location();
        const gp_Dir xd = m_pln.XAxis().Direction();
        const gp_Dir yd = m_pln.YAxis().Direction();
        return Point3(
            o.X() + u * xd.X() + v * yd.X(),
            o.Y() + u * xd.Y() + v * yd.Y(),
            o.Z() + u * xd.Z() + v * yd.Z());
    }

    std::pair<double, double> toLocal2D(const Point3& point) const {
        const gp_Vec rel(m_pln.Location(), point.toOcct());
        const double u = rel.Dot(gp_Vec(m_pln.XAxis().Direction()));
        const double v = rel.Dot(gp_Vec(m_pln.YAxis().Direction()));
        return {u, v};
    }

    gp_Ax2 toOcctAx2() const {
        return gp_Ax2(m_pln.Location(),
                      m_pln.Axis().Direction(),
                      m_pln.XAxis().Direction());
    }

    // Ray/line intersection with plane; returns false if ray is degenerate or parallel
    bool intersectRay(const Point3& rayOrigin, const Vector3& rayDir,
                      Point3& outHit, double eps = 1e-10) const {
        const double dirMag = rayDir.length();
        if (!std::isfinite(dirMag) || dirMag <= eps) {
            return false;
        }
        const double denom = rayDir.dot(normal());
        if (!std::isfinite(denom) || std::abs(denom) <= eps * dirMag) {
            return false;
        }
        const double t = -signedDistance(rayOrigin) / denom;
        if (!std::isfinite(t)) {
            return false;
        }
        const Point3 candidate = rayOrigin + rayDir * t;
        if (!std::isfinite(candidate.x()) || !std::isfinite(candidate.y()) || !std::isfinite(candidate.z())) {
            return false;
        }
        outHit = candidate;
        return true;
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
