// libs/TubeCAD.SubDCore/src/ShrinkWrapDeviationAndZones.cpp
// Private Layer 1 companion helpers for ShrinkWrapSolver: Pin/Free-Pull weights, smoothFitRatio & SignedDeviationMap.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include "ShrinkWrapDeviationAndZones.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

void evalStencilPosNormal(const LimitStencilRow& st,
                          const std::vector<Eigen::Vector3d>& verts,
                          Eigen::Vector3d& outP,
                          Eigen::Vector3d& outN)
{
    outP.setZero();
    Eigen::Vector3d du = Eigen::Vector3d::Zero();
    Eigen::Vector3d dv = Eigen::Vector3d::Zero();
    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
        const auto& v = verts[static_cast<size_t>(st.cvIndices[k])];
        outP += st.wP[k] * v;
        du += st.wDu[k] * v;
        dv += st.wDv[k] * v;
    }
    const Eigen::Vector3d c = du.cross(dv);
    const double cl = c.norm();
    if (cl > 1e-12) outN = c / cl;
    else outN.setZero();
}

} // namespace

EffectiveShrinkWeights resolveEffectiveShrinkWeights(const ShrinkWrapOptions& opts) noexcept
{
    EffectiveShrinkWeights w;
    w.wThinPlate = opts.wThinPlate;
    w.wBoundaryFairing = opts.wBoundaryFairing;
    if (std::isfinite(opts.smoothFitRatio) && opts.smoothFitRatio >= 0.0 && opts.smoothFitRatio <= 1.0) {
        const double om = 1.0 - opts.smoothFitRatio;
        w.wThinPlate = 0.01 + 0.12 * om * om;
        w.wBoundaryFairing = 0.05 + 0.80 * om * om;
    }
    return w;
}

SampleZoneClassification classifySampleZones(const SubDCage& cage,
                                             const std::vector<SampleSpec>& samples,
                                             const ShrinkWrapOptions& opts)
{
    SampleZoneClassification out;
    const size_t nS = samples.size();
    const size_t nV = cage.vertexCount();
    out.sampleWeights.assign(nS, 1.0);
    out.isFreePullSample.assign(nS, false);
    out.isPinnedSample.assign(nS, false);
    out.isInteriorFreePullVert.assign(nV, false);

    if (!opts.respectPinFreePull || (cage.pinnedVertices().empty() && cage.freePullVertices().empty())) {
        return out;
    }

    const double wPin = std::clamp(opts.pinWeight, 0.5, 10.0);
    for (size_t v = 0; v < nV; ++v) {
        if (cage.isVertexFreePull(static_cast<int>(v))) {
            out.isInteriorFreePullVert[v] = true;
        }
    }

    for (size_t i = 0; i < nS; ++i) {
        const auto& sp = samples[i];
        const auto& fv = cage.faces()[static_cast<size_t>(sp.baseFace)];

        bool faceHasFreePull = false;
        int pinCornerCnt = 0;
        for (int vi : fv) {
            if (cage.isVertexFreePull(vi)) faceHasFreePull = true;
            if (cage.isVertexPinned(vi)) pinCornerCnt++;
        }

        double freeWeightSum = 0.0;
        double pinWeightSum = 0.0;
        for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k) {
            const int cv = sp.stencil.cvIndices[k];
            const double w = std::max(0.0, sp.stencil.wP[k]);
            if (cage.isVertexFreePull(cv)) freeWeightSum += w;
            if (cage.isVertexPinned(cv)) pinWeightSum += w;
        }

        if (faceHasFreePull || freeWeightSum > 0.10) {
            out.sampleWeights[i] = 0.0;
            out.isFreePullSample[i] = true;
        } else if (pinCornerCnt == static_cast<int>(fv.size()) || pinWeightSum > 0.50) {
            out.sampleWeights[i] = wPin;
            out.isPinnedSample[i] = true;
        }
    }
    return out;
}

SignedDeviationMap computeSignedDeviationMap(const SubDCage& cage,
                                             const std::vector<SampleSpec>& samples,
                                             const Scan::ScanBvh& targetBvh,
                                             const PointSpatialHash& holeHash,
                                             const ShrinkWrapOptions& opts,
                                             double normalSign)
{
    SignedDeviationMap map;
    const auto zones = classifySampleZones(cage, samples, opts);
    const double minCos = std::cos(std::clamp(opts.maxNormalAngleDeg, 5.0, 89.0) * kDegToRad);

    std::vector<double> absDists;
    absDists.reserve(samples.size());
    map.perSampleSignedMm.reserve(samples.size());
    map.samplePositions.reserve(samples.size());

    double sumSq = 0.0;
    double minSigned = std::numeric_limits<double>::infinity();
    double maxSigned = -std::numeric_limits<double>::infinity();

    for (size_t i = 0; i < samples.size(); ++i) {
        if (samples[i].isBoundary) continue; // Interior surface samples per GB-SF-01 (excludes jagged crop rim)
        if (opts.respectPinFreePull && zones.isFreePullSample[i]) continue;
        Eigen::Vector3d pS, nS;
        evalStencilPosNormal(samples[i].stencil, cage.vertices(), pS, nS);
        if (nS.squaredNorm() < 0.5) continue;

        Scan::ClosestPointHit hit;
        if (!targetBvh.closestPoint(pS, hit, opts.maxSearchDistMm)) continue;
        const Eigen::Vector3d targetN = (normalSign * hit.normal).normalized();
        if (std::abs(nS.dot(targetN)) < minCos) continue;
        if (!holeHash.empty() && holeHash.hasPointWithin(hit.position, opts.holeRimExcludeRadiusMm)) continue;

        const double sgn = ((pS - hit.position).dot(targetN) >= 0.0) ? 1.0 : -1.0;
        const double signedD = sgn * hit.distance;

        map.perSampleSignedMm.push_back(signedD);
        map.samplePositions.push_back(pS);
        absDists.push_back(hit.distance);
        sumSq += hit.distance * hit.distance;
        minSigned = std::min(minSigned, signedD);
        maxSigned = std::max(maxSigned, signedD);
    }

    if (!absDists.empty()) {
        std::sort(absDists.begin(), absDists.end());
        const size_t n = absDists.size();
        map.validSampleCount = static_cast<int>(n);
        map.rmsMm = std::sqrt(sumSq / static_cast<double>(n));
        map.p95Mm = absDists[static_cast<size_t>(std::floor(0.95 * static_cast<double>(n - 1ULL)))];
        map.p99Mm = absDists[static_cast<size_t>(std::floor(0.99 * static_cast<double>(n - 1ULL)))];
        map.maxMm = absDists.back();
        map.minSignedMm = minSigned;
        map.maxSignedMm = maxSigned;
    }
    return map;
}

} // namespace TubeCAD::SubDCore::Detail
