// libs/TubeCAD.SubDCore/src/SubDFastTessellatorDraft.cpp
// Layer 1 private companion helpers for SubDFastTessellator: BoxCage mesh sync & Draft Angle classifier.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDFastTessellator.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;
} // namespace

void buildFastTessBoxMeshTopology(const SubDCage& cage,
                                  FastTessMesh& bm,
                                  std::vector<int>& outBoxControlVertIds)
{
    bm = FastTessMesh{};
    outBoxControlVertIds.clear();
    const int nBaseFaces = static_cast<int>(cage.faceCount());
    for (int bf = 0; bf < nBaseFaces; ++bf) {
        const auto& fv = cage.faces()[static_cast<size_t>(bf)];
        if (fv.size() == 4ULL) {
            const int b = static_cast<int>(outBoxControlVertIds.size());
            for (int k = 0; k < 4; ++k) {
                outBoxControlVertIds.push_back(fv[static_cast<size_t>(k)]);
                bm.sampleBaseFace.push_back(bf);
                bm.sampleUvs.emplace_back((k == 1 || k == 2) ? 1.0 : 0.0, (k >= 2) ? 1.0 : 0.0);
            }
            bm.quadIndices.push_back({b, b + 1, b + 2, b + 3});
            bm.displayQuadBaseFace.push_back(bf);
        } else if (fv.size() >= 3ULL) {
            // Preserve triangles & N-gons in BoxCage mode via degenerate-4th-vertex fan quads
            for (size_t k = 1; k + 1ULL < fv.size(); ++k) {
                const int b = static_cast<int>(outBoxControlVertIds.size());
                const int tri[4] = {fv[0], fv[k], fv[k + 1ULL], fv[k + 1ULL]};
                for (int m = 0; m < 4; ++m) {
                    outBoxControlVertIds.push_back(tri[m]);
                    bm.sampleBaseFace.push_back(bf);
                    bm.sampleUvs.emplace_back(0.5, 0.5);
                }
                bm.quadIndices.push_back({b, b + 1, b + 2, b + 3});
                bm.displayQuadBaseFace.push_back(bf);
            }
        }
    }
    const size_t nBoxVerts = outBoxControlVertIds.size();
    bm.positions.resize(nBoxVerts);
    bm.normals.resize(nBoxVerts);
    bm.draftAnglesDeg.assign(nBoxVerts, 0.0);
    bm.draftBands.assign(nBoxVerts, DraftBand::SafeGreen);
}

void updateFastTessBoxMeshInPlace(const std::vector<Eigen::Vector3d>& controlVertices,
                                  const std::vector<int>& boxControlVertIds,
                                  FastTessMesh& boxMesh) noexcept
{
    const Eigen::Vector3d* cvPtr = controlVertices.data();
    Eigen::Vector3d* outPos = boxMesh.positions.data();
    Eigen::Vector3d* outNrm = boxMesh.normals.data();

    const size_t nQ = boxMesh.quadIndices.size();
    for (size_t q = 0; q < nQ; ++q) {
        const auto& qi = boxMesh.quadIndices[q];
        const Eigen::Vector3d& p0 = cvPtr[boxControlVertIds[static_cast<size_t>(qi[0])]];
        const Eigen::Vector3d& p1 = cvPtr[boxControlVertIds[static_cast<size_t>(qi[1])]];
        const Eigen::Vector3d& p2 = cvPtr[boxControlVertIds[static_cast<size_t>(qi[2])]];
        const Eigen::Vector3d& p3 = cvPtr[boxControlVertIds[static_cast<size_t>(qi[3])]];

        outPos[qi[0]] = p0;
        outPos[qi[1]] = p1;
        outPos[qi[2]] = p2;
        outPos[qi[3]] = p3;

        const Eigen::Vector3d n = (p2 - p0).cross(p3 - p1);
        const double l2 = n.squaredNorm();
        const Eigen::Vector3d nUnit = (l2 > 1e-24)
            ? Eigen::Vector3d(n / std::sqrt(l2))
            : Eigen::Vector3d::Zero();
        outNrm[qi[0]] = nUnit;
        outNrm[qi[1]] = nUnit;
        outNrm[qi[2]] = nUnit;
        outNrm[qi[3]] = nUnit;
    }
}

DraftAnalysisResult computeFastTessDraftAngles(FastTessMesh& target,
                                               const Eigen::Vector3d& pullDirection,
                                               double minDraftAngleDeg)
{
    DraftAnalysisResult res;
    if (!pullDirection.allFinite() || !std::isfinite(minDraftAngleDeg) || minDraftAngleDeg < 0.0) {
        return res;
    }
    const double dirLen = pullDirection.norm();
    if (dirLen <= 1e-12) return res;
    const Eigen::Vector3d pullUnit = pullDirection / dirLen;

    const auto t0 = std::chrono::steady_clock::now();
    const size_t nV = target.normals.size();
    if (nV == 0ULL) return res;

    double minAng = std::numeric_limits<double>::infinity();
    double maxAng = -std::numeric_limits<double>::infinity();

    for (size_t i = 0; i < nV; ++i) {
        const Eigen::Vector3d& n = target.normals[i];
        const double nl = n.norm();
        double deg = 0.0;
        if (nl > 1e-12) {
            const double sinVal = std::clamp((n.dot(pullUnit)) / nl, -1.0, 1.0);
            deg = std::asin(sinVal) * kRadToDeg;
        }
        target.draftAnglesDeg[i] = deg;
        minAng = std::min(minAng, deg);
        maxAng = std::max(maxAng, deg);

        if (deg < 0.0) {
            target.draftBands[i] = DraftBand::UndercutRed;
            res.undercutRedCount++;
        } else if (deg < minDraftAngleDeg) {
            target.draftBands[i] = DraftBand::MarginalYellow;
            res.marginalYellowCount++;
        } else {
            target.draftBands[i] = DraftBand::SafeGreen;
            res.safeGreenCount++;
        }
    }

    double totalArea = 0.0, undercutArea = 0.0;
    for (const auto& qi : target.quadIndices) {
        const auto& p0 = target.positions[static_cast<size_t>(qi[0])];
        const auto& p1 = target.positions[static_cast<size_t>(qi[1])];
        const auto& p2 = target.positions[static_cast<size_t>(qi[2])];
        const auto& p3 = target.positions[static_cast<size_t>(qi[3])];
        const double area = 0.5 * (p2 - p0).cross(p3 - p1).norm();
        totalArea += area;
        int redCorners = 0;
        for (int k = 0; k < 4; ++k) {
            if (target.draftBands[static_cast<size_t>(qi[static_cast<size_t>(k)])] == DraftBand::UndercutRed) {
                redCorners++;
            }
        }
        undercutArea += area * (static_cast<double>(redCorners) * 0.25);
    }

    res.ok = true;
    res.minDraftAngleDeg = std::isfinite(minAng) ? minAng : 0.0;
    res.maxDraftAngleDeg = std::isfinite(maxAng) ? maxAng : 0.0;
    res.undercutAreaRatio = (totalArea > 1e-12) ? (undercutArea / totalArea) : 0.0;
    res.warnDraftUndercut = (res.undercutRedCount > 0ULL);
    if (res.warnDraftUndercut) res.diagnosticCode = "WARN_DRAFT_UNDERCUT";
    res.evalTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore::Detail
