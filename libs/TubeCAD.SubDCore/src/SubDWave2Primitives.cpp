// libs/TubeCAD.SubDCore/src/SubDWave2Primitives.cpp
// Layer 1 pure C++17 + Eigen3 Wave 2 extended Sub-D primitives (SF-02):
// Torus, Cone/Frustum (100% quad pureQuadCap) & Draw on arbitrary 3D Plane.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDWave2Primitives.h>

#include "SubDWave2DrawOnPlaneHelpers.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool buildOrthonormalFrame(const Eigen::Vector3d& axis,
                           Eigen::Vector3d& uOut,
                           Eigen::Vector3d& vOut,
                           Eigen::Vector3d& wOut) noexcept
{
    if (!axis.allFinite()) return false;
    const double len = axis.norm();
    if (len <= 1e-9) return false;
    wOut = axis / len;
    const Eigen::Vector3d ref = (std::abs(wOut.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    uOut = (ref - ref.dot(wOut) * wOut).normalized();
    vOut = wOut.cross(uOut).normalized();
    return uOut.allFinite() && vOut.allFinite();
}

double circleLimitShrinkFactor(int segs) noexcept
{
    return (2.0 + std::cos(2.0 * kPi / static_cast<double>(segs))) / 3.0;
}

void addPureQuadCap(SubDCage& cage,
                    const std::vector<int>& ringVerts,
                    const Eigen::Vector3d& centerPt,
                    bool reverseWinding,
                    int groupTag)
{
    const int n = static_cast<int>(ringVerts.size());
    const int cIdx = cage.addVertex(centerPt);
    std::vector<int> midRing(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const Eigen::Vector3d& rp = cage.vertices()[static_cast<size_t>(ringVerts[static_cast<size_t>(i)])];
        midRing[static_cast<size_t>(i)] = cage.addVertex(0.5 * (centerPt + rp));
    }
    for (int i = 0; i < n; ++i) {
        const int in = (i + 1) % n;
        const int r0 = ringVerts[static_cast<size_t>(i)], r1 = ringVerts[static_cast<size_t>(in)];
        const int m0 = midRing[static_cast<size_t>(i)], m1 = midRing[static_cast<size_t>(in)];
        if (!reverseWinding) cage.addFace({m0, r0, r1, m1}, groupTag);
        else cage.addFace({m1, r1, r0, m0}, groupTag);
    }
    const int half = n / 2;
    for (int k = 0; k < half; ++k) {
        const int m0 = midRing[static_cast<size_t>(2 * k)];
        const int m1 = midRing[static_cast<size_t>(2 * k + 1)];
        const int m2 = midRing[static_cast<size_t>((2 * k + 2) % n)];
        if (!reverseWinding) cage.addFace({cIdx, m0, m1, m2}, groupTag);
        else cage.addFace({cIdx, m2, m1, m0}, groupTag);
    }
}

} // namespace

Wave2PrimitiveResult SubDWave2Primitives::makeTorus(const TorusPrimitiveOptions& opts)
{
    Wave2PrimitiveResult res;
    if (!std::isfinite(opts.majorRadiusMm) || !std::isfinite(opts.minorRadiusMm) ||
        !opts.center.allFinite() || !opts.axis.allFinite() ||
        opts.majorRadiusMm <= 1e-4 || opts.minorRadiusMm <= 1e-4 ||
        opts.majorRadiusMm <= opts.minorRadiusMm + 1e-4 ||
        opts.majorSegs < 6 || opts.minorSegs < 4) {
        res.diagnosticCode = "ERR_INVALID_TORUS_PARAMS";
        res.errorMessage = "Torus requires finite majorRadiusMm > minorRadiusMm > 0, majorSegs >= 6, minorSegs >= 4.";
        return res;
    }

    Eigen::Vector3d uAxis, vAxis, wAxis;
    if (!buildOrthonormalFrame(opts.axis, uAxis, vAxis, wAxis)) {
        res.diagnosticCode = "ERR_INVALID_TORUS_PARAMS";
        res.errorMessage = "Torus axis must be finite and non-zero.";
        return res;
    }

    double rMajorCtrl = opts.majorRadiusMm;
    double rMinorRadialCtrl = opts.minorRadiusMm;
    double rMinorAxialCtrl = opts.minorRadiusMm;
    if (opts.compensateLimitRadius) {
        const double cMaj = circleLimitShrinkFactor(opts.majorSegs);
        const double cMin = circleLimitShrinkFactor(opts.minorSegs);
        rMajorCtrl = opts.majorRadiusMm / cMaj;
        rMinorRadialCtrl = std::min(opts.minorRadiusMm / (cMaj * cMin), 0.95 * rMajorCtrl);
        rMinorAxialCtrl = opts.minorRadiusMm / cMin;
    }

    SubDCage cage;
    for (int i = 0; i < opts.majorSegs; ++i) {
        const double theta = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(opts.majorSegs);
        const Eigen::Vector3d rDir = std::cos(theta) * uAxis + std::sin(theta) * vAxis;
        for (int j = 0; j < opts.minorSegs; ++j) {
            const double phi = 2.0 * kPi * static_cast<double>(j) / static_cast<double>(opts.minorSegs);
            cage.addVertex(opts.center +
                (rMajorCtrl + rMinorRadialCtrl * std::cos(phi)) * rDir +
                (rMinorAxialCtrl * std::sin(phi)) * wAxis);
        }
    }
    for (int i = 0; i < opts.majorSegs; ++i) {
        const int iNext = (i + 1) % opts.majorSegs;
        for (int j = 0; j < opts.minorSegs; ++j) {
            const int jNext = (j + 1) % opts.minorSegs;
            cage.addFace({i * opts.minorSegs + j, iNext * opts.minorSegs + j,
                          iNext * opts.minorSegs + jNext, i * opts.minorSegs + jNext}, opts.boundaryGroupTag);
        }
    }

    res.ok = cage.validate(res.stats, &res.errorMessage) && res.stats.isClosedManifold;
    if (res.ok) res.cage = std::move(cage);
    else res.diagnosticCode = "ERR_INVALID_TORUS_PARAMS";
    return res;
}

Wave2PrimitiveResult SubDWave2Primitives::makeCone(const ConePrimitiveOptions& opts)
{
    Wave2PrimitiveResult res;
    if (!std::isfinite(opts.bottomRadiusMm) || !std::isfinite(opts.topRadiusMm) ||
        !std::isfinite(opts.heightMm) || !opts.baseCenter.allFinite() || !opts.axis.allFinite() ||
        opts.bottomRadiusMm < 0.0 || opts.topRadiusMm < 0.0 ||
        (opts.bottomRadiusMm <= 1e-4 && opts.topRadiusMm <= 1e-4) ||
        opts.heightMm <= 1e-4 || opts.radialSegs < 6 || opts.heightSegs < 2 ||
        (opts.pureQuadCap && (opts.radialSegs % 2 != 0))) {
        res.diagnosticCode = "ERR_INVALID_CONE_PARAMS";
        res.errorMessage = "Cone requires heightMm > 0, >=1 radius > 0, heightSegs >= 2, radialSegs >= 6 (even for pureQuadCap).";
        return res;
    }

    Eigen::Vector3d uAxis, vAxis, wAxis;
    if (!buildOrthonormalFrame(opts.axis, uAxis, vAxis, wAxis)) {
        res.diagnosticCode = "ERR_INVALID_CONE_PARAMS";
        res.errorMessage = "Cone axis must be finite and non-zero.";
        return res;
    }

    constexpr double kApexMicroRadiusMm = 1e-2;
    const double rBotEff = (opts.bottomRadiusMm <= 1e-6) ? kApexMicroRadiusMm : opts.bottomRadiusMm;
    const double rTopEff = (opts.topRadiusMm <= 1e-6) ? kApexMicroRadiusMm : opts.topRadiusMm;
    const double invC = opts.compensateLimitRadius ? (1.0 / circleLimitShrinkFactor(opts.radialSegs)) : 1.0;

    SubDCage cage;
    for (int j = 0; j <= opts.heightSegs; ++j) {
        const double t = static_cast<double>(j) / static_cast<double>(opts.heightSegs);
        const double z = t * opts.heightMm;
        const double rCtrl = ((1.0 - t) * rBotEff + t * rTopEff) * invC;
        for (int i = 0; i < opts.radialSegs; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(opts.radialSegs);
            cage.addVertex(opts.baseCenter + z * wAxis + rCtrl * (std::cos(ang) * uAxis + std::sin(ang) * vAxis));
        }
    }
    for (int j = 0; j < opts.heightSegs; ++j) {
        for (int i = 0; i < opts.radialSegs; ++i) {
            const int in = (i + 1) % opts.radialSegs;
            cage.addFace({j * opts.radialSegs + i, j * opts.radialSegs + in,
                          (j + 1) * opts.radialSegs + in, (j + 1) * opts.radialSegs + i}, 0);
        }
    }

    if (opts.capped) {
        std::vector<int> botRing(static_cast<size_t>(opts.radialSegs));
        std::vector<int> topRing(static_cast<size_t>(opts.radialSegs));
        for (int i = 0; i < opts.radialSegs; ++i) {
            botRing[static_cast<size_t>(i)] = i;
            topRing[static_cast<size_t>(i)] = opts.heightSegs * opts.radialSegs + i;
        }
        if (opts.pureQuadCap) {
            addPureQuadCap(cage, botRing, opts.baseCenter, true, 1);
            addPureQuadCap(cage, topRing, opts.baseCenter + opts.heightMm * wAxis, false, 2);
        } else {
            cage.addFace(std::vector<int>(botRing.rbegin(), botRing.rend()), 1);
            cage.addFace(topRing, 2);
        }
        if (opts.creaseCapRims) {
            for (int i = 0; i < opts.radialSegs; ++i) {
                const int in = (i + 1) % opts.radialSegs;
                cage.setEdgeCrease(botRing[static_cast<size_t>(i)], botRing[static_cast<size_t>(in)], SubDCage::kHardCreaseSharpness);
                cage.setEdgeCrease(topRing[static_cast<size_t>(i)], topRing[static_cast<size_t>(in)], SubDCage::kHardCreaseSharpness);
            }
        }
    }

    res.ok = cage.validate(res.stats, &res.errorMessage) &&
             (opts.capped ? res.stats.isClosedManifold : res.stats.isOpenManifold);
    if (res.ok) res.cage = std::move(cage);
    else res.diagnosticCode = "ERR_INVALID_CONE_PARAMS";
    return res;
}

Wave2PrimitiveResult SubDWave2Primitives::makeDrawOnPlane(const DrawOnPlaneOptions& opts)
{
    Wave2PrimitiveResult res;
    if (!opts.planeOrigin.allFinite() || !opts.planeU.allFinite() || !opts.planeV.allFinite() ||
        opts.nx < 1 || opts.ny < 1) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        res.errorMessage = "DrawOnPlane requires finite plane axes and nx, ny >= 1.";
        return res;
    }

    const double uLen = opts.planeU.norm(), vLen = opts.planeV.norm();
    if (uLen <= 1e-9 || vLen <= 1e-9 || opts.planeU.cross(opts.planeV).norm() <= 1e-9) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        res.errorMessage = "DrawOnPlane planeU and planeV must be non-collinear.";
        return res;
    }
    const Eigen::Vector3d uHat = opts.planeU / uLen;
    const Eigen::Vector3d vOrtho = opts.planeV - opts.planeV.dot(uHat) * uHat;
    if (vOrtho.norm() <= 1e-9) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        return res;
    }
    const Eigen::Vector3d vHat = vOrtho.normalized();

    std::vector<Eigen::Vector2d> poly = opts.polygon2D;
    for (const auto& p : poly) {
        if (!p.allFinite()) { res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE"; return res; }
    }
    if (poly.size() >= 2ULL && (poly.front() - poly.back()).norm() <= 1e-9) poly.pop_back();
    if (poly.size() < 3ULL) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        res.errorMessage = "DrawOnPlane requires at least 3 distinct polygon vertices.";
        return res;
    }
    for (size_t i = 0; i < poly.size(); ++i) {
        if ((poly[(i + 1ULL) % poly.size()] - poly[i]).norm() <= 1e-6) {
            res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
            res.errorMessage = "DrawOnPlane polygon contains zero-length edge.";
            return res;
        }
    }
    if (Detail::isPolygonSelfIntersecting2D(poly)) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        res.errorMessage = "DrawOnPlane polygon is self-intersecting.";
        return res;
    }
    const double area = Detail::polygonSignedArea2D(poly);
    if (std::abs(area) <= 1e-6) {
        res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
        res.errorMessage = "DrawOnPlane polygon has degenerate zero area.";
        return res;
    }
    if (area < 0.0) std::reverse(poly.begin(), poly.end());

    std::vector<Eigen::Vector2d> pts2D;
    std::vector<std::vector<int>> quads;
    if (opts.mode == DrawOnPlaneMode::QuadPatch4Corner) {
        if (poly.size() != 4ULL) {
            res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
            res.errorMessage = "QuadPatch4Corner mode requires exactly 4 polygon corners.";
            return res;
        }
        const int stride = opts.nx + 1;
        pts2D.reserve(static_cast<size_t>((opts.nx + 1) * (opts.ny + 1)));
        for (int j = 0; j <= opts.ny; ++j) {
            const double t = static_cast<double>(j) / static_cast<double>(opts.ny);
            for (int i = 0; i <= opts.nx; ++i) {
                const double s = static_cast<double>(i) / static_cast<double>(opts.nx);
                pts2D.push_back((1.0 - s) * (1.0 - t) * poly[0] + s * (1.0 - t) * poly[1] +
                                s * t * poly[2] + (1.0 - s) * t * poly[3]);
            }
        }
        for (int j = 0; j < opts.ny; ++j) {
            for (int i = 0; i < opts.nx; ++i) {
                const int v0 = j * stride + i, v1 = v0 + 1, v2 = v1 + stride, v3 = v0 + stride;
                const auto& p0 = pts2D[static_cast<size_t>(v0)];
                const auto& p1 = pts2D[static_cast<size_t>(v1)];
                const auto& p2 = pts2D[static_cast<size_t>(v2)];
                const auto& p3 = pts2D[static_cast<size_t>(v3)];
                if (Detail::cross2D(p1 - p0, p2 - p0) <= 1e-9 ||
                    Detail::cross2D(p2 - p0, p3 - p0) <= 1e-9 ||
                    Detail::cross2D(p2 - p1, p3 - p1) <= 1e-9 ||
                    Detail::cross2D(p0 - p3, p1 - p3) <= 1e-9) {
                    res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
                    res.errorMessage = "QuadPatch4Corner produced concave or inverted quad.";
                    return res;
                }
                quads.push_back({v0, v1, v2, v3});
            }
        }
    } else if (!Detail::tryBuildGridFill2D(poly, opts.nx, opts.ny, pts2D, quads)) {
        std::vector<std::array<int, 3>> tris;
        if (!Detail::earClipTriangulateCCW(poly, tris)) {
            res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
            return res;
        }
        pts2D = poly;
        quads.clear();
        for (const auto& t : tris) quads.push_back({t[0], t[1], t[2]});
        Detail::midpointQuadSplit2D(pts2D, quads);
        if (opts.nx * opts.ny >= 16 && static_cast<int>(quads.size()) < (opts.nx * opts.ny) / 2) {
            Detail::midpointQuadSplit2D(pts2D, quads);
        }
    }

    SubDCage cage;
    for (const auto& uv : pts2D) cage.addVertex(opts.planeOrigin + uv.x() * uHat + uv.y() * vHat);
    for (const auto& q : quads) cage.addFace(q, opts.boundaryGroupTag);

    res.ok = cage.validate(res.stats, &res.errorMessage) &&
             res.stats.isOpenManifold && std::abs(res.stats.quadRatio - 1.0) <= 1e-12;
    if (res.ok) res.cage = std::move(cage);
    else res.diagnosticCode = "ERR_INVALID_DRAW_ON_PLANE";
    return res;
}

} // namespace TubeCAD::SubDCore
