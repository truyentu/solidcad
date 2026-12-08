// libs/TubeCAD.SubDCore/src/SubDCageDeformers.cpp
// Layer 1 pure C++17 + Eigen3 Sub-D control cage deformers (SF-22):
// Bend, Twist, Taper, Hinge (100% quad manifold) & Curve Deform (Bishop RMF).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDCageDeformers.h>

#include "SubDBishopRmfHelper.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

Eigen::Vector3d rotateAroundAxis(const Eigen::Vector3d& p,
                                 const Eigen::Vector3d& origin,
                                 const Eigen::Vector3d& unitAxis,
                                 double angleRad) noexcept
{
    const Eigen::Vector3d v = p - origin;
    const double c = std::cos(angleRad);
    const double s = std::sin(angleRad);
    return origin + v * c + unitAxis.cross(v) * s + unitAxis * (unitAxis.dot(v) * (1.0 - c));
}

bool computeAxisBounds(const SubDCage& cage,
                       const Eigen::Vector3d& origin,
                       const Eigen::Vector3d& unitAxis,
                       bool useBounds,
                       double optMin,
                       double optMax,
                       double& outMin,
                       double& outMax) noexcept
{
    if (useBounds) {
        if (!std::isfinite(optMin) || !std::isfinite(optMax) || optMax <= optMin + 1e-6) return false;
        outMin = optMin;
        outMax = optMax;
        return true;
    }
    outMin = std::numeric_limits<double>::infinity();
    outMax = -std::numeric_limits<double>::infinity();
    for (const auto& p : cage.vertices()) {
        const double s = (p - origin).dot(unitAxis);
        outMin = std::min(outMin, s);
        outMax = std::max(outMax, s);
    }
    return std::isfinite(outMin) && std::isfinite(outMax) && (outMax > outMin + 1e-6);
}

} // namespace

CageDeformResult SubDCageDeformers::deformBend(const SubDCage& input, const BendDeformOptions& opts)
{
    CageDeformResult res;
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) { res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS"; return res; }
    if (!opts.origin.allFinite() || !opts.spineAxis.allFinite() || !opts.bendDir.allFinite() ||
        !std::isfinite(opts.angleDeg) || opts.spineAxis.norm() <= 1e-9 || opts.bendDir.norm() <= 1e-9 ||
        opts.spineAxis.cross(opts.bendDir).norm() <= 1e-9) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        res.errorMessage = "deformBend requires finite non-collinear spineAxis and bendDir.";
        return res;
    }

    const Eigen::Vector3d eS = opts.spineAxis.normalized();
    const Eigen::Vector3d eB = (opts.bendDir - opts.bendDir.dot(eS) * eS).normalized();
    const Eigen::Vector3d eW = eS.cross(eB).normalized();

    double s0 = 0.0, s1 = 0.0;
    if (!computeAxisBounds(input, opts.origin, eS, opts.useBounds, opts.minBoundMm, opts.maxBoundMm, s0, s1)) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    SubDCage out = input;
    const double thetaTotal = opts.angleDeg * kDegToRad;
    if (std::abs(thetaTotal) > 1e-9) {
        const double R = (s1 - s0) / thetaTotal;
        const double sinTot = std::sin(thetaTotal), cosTot = std::cos(thetaTotal);
        for (size_t i = 0; i < out.vertexCount(); ++i) {
            if (opts.respectPinned && out.isVertexPinned(static_cast<int>(i))) continue;
            const Eigen::Vector3d d = out.vertices()[i] - opts.origin;
            const double s = d.dot(eS), b = d.dot(eB), w = d.dot(eW);
            double sp = s, bp = b;
            if (s >= s0 && s <= s1) {
                const double phi = (s - s0) / R;
                sp = s0 + (R - b) * std::sin(phi);
                bp = R - (R - b) * std::cos(phi);
            } else if (s > s1) {
                const double ds = s - s1;
                sp = s0 + (R - b) * sinTot + ds * cosTot;
                bp = R - (R - b) * cosTot + ds * sinTot;
            }
            out.vertices()[i] = opts.origin + sp * eS + bp * eB + w * eW;
        }
    }

    res.ok = out.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(out);
    else res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
    return res;
}

CageDeformResult SubDCageDeformers::deformTwist(const SubDCage& input, const TwistDeformOptions& opts)
{
    CageDeformResult res;
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) { res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS"; return res; }
    if (!opts.origin.allFinite() || !opts.twistAxis.allFinite() || !std::isfinite(opts.totalAngleDeg) ||
        opts.twistAxis.norm() <= 1e-9) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    const Eigen::Vector3d axis = opts.twistAxis.normalized();
    double s0 = 0.0, s1 = 0.0;
    if (!computeAxisBounds(input, opts.origin, axis, opts.useBounds, opts.minBoundMm, opts.maxBoundMm, s0, s1)) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    SubDCage out = input;
    const double L = s1 - s0, totalRad = opts.totalAngleDeg * kDegToRad;
    for (size_t i = 0; i < out.vertexCount(); ++i) {
        if (opts.respectPinned && out.isVertexPinned(static_cast<int>(i))) continue;
        double t = std::clamp(((out.vertices()[i] - opts.origin).dot(axis) - s0) / L, 0.0, 1.0);
        if (opts.smoothFalloff) t = t * t * (3.0 - 2.0 * t);
        out.vertices()[i] = rotateAroundAxis(out.vertices()[i], opts.origin, axis, t * totalRad);
    }

    res.ok = out.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(out);
    else res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
    return res;
}

CageDeformResult SubDCageDeformers::deformTaper(const SubDCage& input, const TaperDeformOptions& opts)
{
    CageDeformResult res;
    if (!std::isfinite(opts.startScale) || !std::isfinite(opts.endScale) ||
        opts.startScale <= 0.05 || opts.endScale <= 0.05) {
        res.diagnosticCode = "ERR_DEFORM_DEGENERATE_SCALE";
        res.errorMessage = "deformTaper requires finite startScale > 0.05 and endScale > 0.05.";
        return res;
    }
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) { res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS"; return res; }
    if (!opts.origin.allFinite() || !opts.taperAxis.allFinite() || opts.taperAxis.norm() <= 1e-9) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    const Eigen::Vector3d axis = opts.taperAxis.normalized();
    double s0 = 0.0, s1 = 0.0;
    if (!computeAxisBounds(input, opts.origin, axis, opts.useBounds, opts.minBoundMm, opts.maxBoundMm, s0, s1)) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    SubDCage out = input;
    const double L = s1 - s0;
    for (size_t i = 0; i < out.vertexCount(); ++i) {
        if (opts.respectPinned && out.isVertexPinned(static_cast<int>(i))) continue;
        const Eigen::Vector3d d = out.vertices()[i] - opts.origin;
        const double s = d.dot(axis);
        const double t = std::clamp((s - s0) / L, 0.0, 1.0);
        const double sc = (1.0 - t) * opts.startScale + t * opts.endScale;
        out.vertices()[i] = opts.origin + s * axis + sc * (d - s * axis);
    }

    res.ok = out.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(out);
    else res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
    return res;
}

CageDeformResult SubDCageDeformers::deformHinge(const SubDCage& input, const HingeDeformOptions& opts)
{
    CageDeformResult res;
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) { res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS"; return res; }
    const Eigen::Vector3d axisVec = opts.hingeP1 - opts.hingeP0;
    if (opts.faceIndices.empty() || !opts.hingeP0.allFinite() || !opts.hingeP1.allFinite() ||
        !std::isfinite(opts.angleDeg) || axisVec.norm() <= 1e-6 || opts.steps < 1 ||
        std::abs(opts.angleDeg) <= 1e-6 || std::abs(opts.angleDeg) >= 360.0) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    std::unordered_set<int> selFaces;
    for (int fi : opts.faceIndices) {
        if (fi < 0 || fi >= static_cast<int>(input.faceCount())) {
            res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
            return res;
        }
        selFaces.insert(fi);
    }

    const Eigen::Vector3d axis = axisVec.normalized();
    const double totalRad = opts.angleDeg * kDegToRad;
    SubDCage out = input;

    std::unordered_set<int> selVerts;
    Eigen::Vector3d selCentroid = Eigen::Vector3d::Zero();
    for (int fi : selFaces) {
        for (int vi : input.faces()[static_cast<size_t>(fi)]) {
            if (selVerts.insert(vi).second) selCentroid += input.vertices()[static_cast<size_t>(vi)];
        }
    }
    if (selVerts.empty()) { res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS"; return res; }
    selCentroid /= static_cast<double>(selVerts.size());

    if (opts.rotateOnly) {
        for (int vi : selVerts) {
            out.vertices()[static_cast<size_t>(vi)] =
                rotateAroundAxis(out.vertices()[static_cast<size_t>(vi)], opts.hingeP0, axis, totalRad);
        }
        res.ok = out.validate(res.stats, &res.errorMessage);
        if (res.ok) res.cage = std::move(out);
        else res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        return res;
    }

    const Eigen::Vector3d cRad = (selCentroid - opts.hingeP0) - (selCentroid - opts.hingeP0).dot(axis) * axis;
    if (cRad.norm() <= 1e-4) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
        res.errorMessage = "Hinge extrusion axis cannot pass directly through selected face centroid.";
        return res;
    }
    const Eigen::Vector3d radDir = cRad.normalized();
    double minRad = std::numeric_limits<double>::infinity();
    for (int vi : selVerts) {
        const Eigen::Vector3d d = input.vertices()[static_cast<size_t>(vi)] - opts.hingeP0;
        const Eigen::Vector3d dPerp = d - d.dot(axis) * axis;
        if (dPerp.dot(radDir) < -1e-4) {
            res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
            res.errorMessage = "Hinge extrusion axis splits selected faces across opposite sides.";
            return res;
        }
        minRad = std::min(minRad, dPerp.norm());
    }
    Eigen::Vector3d effP0 = opts.hingeP0;
    if (minRad < 1e-3) effP0 -= 0.05 * radDir;

    struct BdyEdge { int u = -1, v = -1, groupTag = 0; };
    const auto edgeMap = input.buildEdgeMap();
    std::vector<BdyEdge> bdyEdges;
    for (int fi : selFaces) {
        const auto& fv = input.faces()[static_cast<size_t>(fi)];
        const int grp = input.faceBoundaryGroup(fi);
        const size_t fn = fv.size();
        for (size_t k = 0; k < fn; ++k) {
            const int u = fv[k], v = fv[(k + 1ULL) % fn];
            const auto it = edgeMap.find(SubDCage::makeEdgeKey(u, v));
            if (it == edgeMap.end()) continue;
            bool shared = false;
            for (int incF : it->second.incidentFaces) {
                if (incF != fi && selFaces.count(incF) > 0ULL) { shared = true; break; }
            }
            if (!shared) bdyEdges.push_back({u, v, grp});
        }
    }

    std::unordered_map<int, int> prevMap;
    for (int vi : selVerts) prevMap[vi] = vi;
    for (int step = 1; step <= opts.steps; ++step) {
        const double ang = totalRad * (static_cast<double>(step) / static_cast<double>(opts.steps));
        std::unordered_map<int, int> currMap;
        currMap.reserve(selVerts.size());
        for (int origV : selVerts) {
            currMap[origV] = out.addVertex(rotateAroundAxis(input.vertices()[static_cast<size_t>(origV)], effP0, axis, ang));
        }
        for (const auto& be : bdyEdges) out.addFace({prevMap[be.u], prevMap[be.v], currMap[be.v], currMap[be.u]}, be.groupTag);
        prevMap.swap(currMap);
    }
    for (int fi : selFaces) {
        for (int& vi : out.faces()[static_cast<size_t>(fi)]) vi = prevMap[vi];
    }

    res.ok = out.validate(res.stats, &res.errorMessage) && (res.stats.nonManifoldEdgeCount == 0ULL);
    if (res.ok) res.cage = std::move(out);
    else res.diagnosticCode = "ERR_DEFORM_INVALID_PARAMS";
    return res;
}

CageDeformResult SubDCageDeformers::deformAlongCurve(const SubDCage& input, const CurveDeformOptions& opts)
{
    CageDeformResult res;
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) { res.diagnosticCode = "ERR_DEFORM_INVALID_CURVE"; return res; }
    if (!opts.sourceOrigin.allFinite() || !opts.sourceAxis.allFinite() || !opts.sourceUp.allFinite() ||
        !std::isfinite(opts.startOffsetMm) || opts.sourceAxis.norm() <= 1e-9 || opts.curvePoints.size() < 2ULL) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_CURVE";
        return res;
    }

    const Eigen::Vector3d srcT = opts.sourceAxis.normalized();
    Eigen::Vector3d srcR = opts.sourceUp - opts.sourceUp.dot(srcT) * srcT;
    if (srcR.norm() <= 1e-8) {
        const Eigen::Vector3d alt = (std::abs(srcT.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        srcR = alt - alt.dot(srcT) * srcT;
    }
    srcR.normalize();
    const Eigen::Vector3d srcS = srcT.cross(srcR).normalized();

    std::vector<Detail::RmfSample> table;
    if (!Detail::buildBishopRmfTable(opts.curvePoints, srcR, table, res.maxTwistJumpDeg)) {
        res.diagnosticCode = "ERR_DEFORM_INVALID_CURVE";
        return res;
    }

    double uMin = std::numeric_limits<double>::infinity(), uMax = -std::numeric_limits<double>::infinity();
    for (const auto& p : input.vertices()) {
        const double u = (p - opts.sourceOrigin).dot(srcT);
        uMin = std::min(uMin, u);
        uMax = std::max(uMax, u);
    }
    const double uSpan = std::max(uMax - uMin, 1e-6), curveLen = table.back().arcS;

    SubDCage out = input;
    for (size_t i = 0; i < out.vertexCount(); ++i) {
        if (opts.respectPinned && out.isVertexPinned(static_cast<int>(i))) continue;
        const Eigen::Vector3d d = out.vertices()[i] - opts.sourceOrigin;
        const double u = d.dot(srcT), vr = d.dot(srcR), vs = d.dot(srcS);
        const double s = opts.fitFullCurveLength ? (((u - uMin) / uSpan) * curveLen) : (opts.startOffsetMm + (u - uMin));
        Eigen::Vector3d cPos, cR, cS;
        Detail::evaluateRmfAtArcLength(table, s, cPos, cR, cS);
        out.vertices()[i] = cPos + vr * cR + vs * cS;
    }

    res.ok = out.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(out);
    else res.diagnosticCode = "ERR_DEFORM_INVALID_CURVE";
    return res;
}

} // namespace TubeCAD::SubDCore
