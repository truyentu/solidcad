// libs/TubeCAD.SubDCore/src/SubDSymmetryOps.cpp
// Layer 1 Live Symmetry engine: ICP/Datum symmetry plane mirror, auto-weld <= 0.5 mm & G1 lock.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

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
constexpr double kRadToDeg = 180.0 / kPi;

double measureCenterlineG1Deg(const SubDCage& cage, const SymmetryPlaneSpec& spec)
{
    const Eigen::Vector3d nSym = SubDSymmetryOps::unitNormal(spec);
    const auto edgeMap = cage.buildEdgeMap();

    OpenSubdivEvaluator eval;
    std::string err;
    if (!eval.initialize(cage, {}, &err)) return 180.0;

    double maxG1Deg = 0.0;
    for (const auto& kv : edgeMap) {
        const auto& inc = kv.second;
        if (inc.incidentFaces.size() != 2ULL) continue;
        const double d0 = std::abs(SubDSymmetryOps::signedDistanceToPlane(
            cage.vertices()[static_cast<size_t>(inc.v0)], spec));
        const double d1 = std::abs(SubDSymmetryOps::signedDistanceToPlane(
            cage.vertices()[static_cast<size_t>(inc.v1)], spec));
        if (d0 > 1e-4 || d1 > 1e-4) continue;

        auto evalFaceOnEdge = [&](int faceIdx, double tParam, Eigen::Vector3d& outN) -> bool {
            const auto& fv = cage.faces()[static_cast<size_t>(faceIdx)];
            if (fv.size() != 4ULL) return false;
            for (int e = 0; e < 4; ++e) {
                const int a = fv[static_cast<size_t>(e)];
                const int b = fv[static_cast<size_t>((e + 1) % 4)];
                const bool fwd = (a == inc.v0 && b == inc.v1);
                const bool rev = (a == inc.v1 && b == inc.v0);
                if (!fwd && !rev) continue;
                const double s = fwd ? tParam : (1.0 - tParam);
                double u = 0.5, v = 0.5;
                if (e == 0) { u = s; v = 1e-4; }
                else if (e == 1) { u = 1.0 - 1e-4; v = s; }
                else if (e == 2) { u = 1.0 - s; v = 1.0 - 1e-4; }
                else { u = 1e-4; v = 1.0 - s; }
                LimitSample ls;
                if (!eval.evaluateBfrFace(faceIdx, u, v, ls, false)) return false;
                if (ls.normal.squaredNorm() < 0.5) return false;
                outN = ls.normal.normalized();
                return true;
            }
            return false;
        };

        for (double t : {0.25, 0.50, 0.75}) {
            Eigen::Vector3d nA, nB;
            if (evalFaceOnEdge(inc.incidentFaces[0], t, nA) &&
                evalFaceOnEdge(inc.incidentFaces[1], t, nB)) {
                const double dotAB = std::clamp(nA.dot(nB), -1.0, 1.0);
                const double angAB = std::acos(dotAB) * kRadToDeg;
                // Also verify normal lies in the symmetry plane (n . nSym == 0 => G1 across mirror!)
                const double outOfPlaneA = std::asin(std::clamp(std::abs(nA.dot(nSym)), 0.0, 1.0)) * kRadToDeg;
                const double outOfPlaneB = std::asin(std::clamp(std::abs(nB.dot(nSym)), 0.0, 1.0)) * kRadToDeg;
                maxG1Deg = std::max({maxG1Deg, angAB, outOfPlaneA, outOfPlaneB});
            }
        }
    }
    return maxG1Deg;
}

} // namespace

Eigen::Vector3d SubDSymmetryOps::unitNormal(const SymmetryPlaneSpec& plane) noexcept
{
    if (!plane.normal.allFinite()) return Eigen::Vector3d::UnitX();
    const double len = plane.normal.norm();
    if (len > 1e-12) return plane.normal / len;
    return Eigen::Vector3d::UnitX();
}

double SubDSymmetryOps::signedDistanceToPlane(const Eigen::Vector3d& p,
                                              const SymmetryPlaneSpec& plane) noexcept
{
    return (p - plane.origin).dot(unitNormal(plane));
}

Eigen::Vector3d SubDSymmetryOps::projectOntoPlane(const Eigen::Vector3d& p,
                                                  const SymmetryPlaneSpec& plane) noexcept
{
    const Eigen::Vector3d n = unitNormal(plane);
    return p - (p - plane.origin).dot(n) * n;
}

Eigen::Vector3d SubDSymmetryOps::reflectPoint(const Eigen::Vector3d& p,
                                              const SymmetryPlaneSpec& plane) noexcept
{
    const Eigen::Vector3d n = unitNormal(plane);
    return p - 2.0 * (p - plane.origin).dot(n) * n;
}

Eigen::Vector3d SubDSymmetryOps::clampDragAcrossPlane(const Eigen::Vector3d& oldPos,
                                                      const Eigen::Vector3d& candidatePos,
                                                      const SymmetryPlaneSpec& plane,
                                                      bool isCenterlineVertex,
                                                      bool* outWasClamped) noexcept
{
    if (outWasClamped) *outWasClamped = false;
    if (!plane.softClampCenterline) return candidatePos;

    const double dOld = signedDistanceToPlane(oldPos, plane);
    const double dCand = signedDistanceToPlane(candidatePos, plane);
    if (isCenterlineVertex || std::abs(dOld) <= 1e-6) {
        if (std::abs(dCand) > 1e-12) {
            if (outWasClamped) *outWasClamped = true;
            return projectOntoPlane(candidatePos, plane);
        }
        return candidatePos;
    }

    // Clamp if dragging crosses from one half-space to the opposite half-space
    if ((dOld > 0.0 && dCand < 0.0) || (dOld < 0.0 && dCand > 0.0)) {
        if (outWasClamped) *outWasClamped = true;
        return projectOntoPlane(candidatePos, plane);
    }
    return candidatePos;
}

double SubDSymmetryOps::enforceCenterlineG1(SubDCage& cage, const SymmetryPlaneSpec& spec)
{
    const double tol = std::max(spec.weldToleranceMm, 1e-4);
    const size_t nV = cage.vertexCount();
    auto& V = cage.vertices();

    // 1. Snap centerline vertices within weldToleranceMm strictly onto the symmetry plane
    //    (preserves features > weldTol while catching ShrinkWrap/edit drift cleanly!)
    std::vector<bool> onPlane(nV, false);
    for (size_t i = 0; i < nV; ++i) {
        if (std::abs(signedDistanceToPlane(V[i], spec)) <= tol) {
            V[i] = projectOntoPlane(V[i], spec);
            onPlane[i] = true;
        }
    }

    // 2. Clear any crease along symmetry seam edges so tangent plane across mirror is strictly G1 smooth
    const auto edgeMap = cage.buildEdgeMap();
    for (const auto& kv : edgeMap) {
        const auto& inc = kv.second;
        if (inc.incidentFaces.size() == 2ULL &&
            onPlane[static_cast<size_t>(inc.v0)] &&
            onPlane[static_cast<size_t>(inc.v1)]) {
            cage.clearEdgeCrease(inc.v0, inc.v1);
        }
    }

    // 3. Symmetrize partner pairs across the symmetry plane so mirror tangents are exact
    std::vector<int> posSide, negSide;
    for (size_t i = 0; i < nV; ++i) {
        if (onPlane[i]) continue;
        const double d = signedDistanceToPlane(V[i], spec);
        if (d > 0.0) posSide.push_back(static_cast<int>(i));
        else negSide.push_back(static_cast<int>(i));
    }

    const double pairTol = std::max(tol * 12.0, 6.0);
    const double pairTolSq = pairTol * pairTol;
    std::vector<bool> negMatched(negSide.size(), false);
    for (int vi : posSide) {
        const Eigen::Vector3d refPos = reflectPoint(V[static_cast<size_t>(vi)], spec);
        double bestDistSq = pairTolSq;
        size_t bestIdx = negSide.size();
        for (size_t j = 0; j < negSide.size(); ++j) {
            if (negMatched[j]) continue;
            const double d2 = (V[static_cast<size_t>(negSide[j])] - refPos).squaredNorm();
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                bestIdx = j;
            }
        }
        if (bestIdx < negSide.size()) {
            negMatched[bestIdx] = true;
            const int vj = negSide[bestIdx];
            const Eigen::Vector3d avgPos = 0.5 * (V[static_cast<size_t>(vi)] +
                                                  reflectPoint(V[static_cast<size_t>(vj)], spec));
            V[static_cast<size_t>(vi)] = avgPos;
            V[static_cast<size_t>(vj)] = reflectPoint(avgPos, spec);
        }
    }

    return measureCenterlineG1Deg(cage, spec);
}

SymmetryResult SubDSymmetryOps::applyLiveSymmetry(const SubDCage& inputCage,
                                                  const SymmetryPlaneSpec& spec)
{
    SymmetryResult res;
    CageTopologyStats inStats{};
    if (!inputCage.validate(inStats, &res.errorMessage)) return res;
    if (!spec.origin.allFinite() || !spec.normal.allFinite() || spec.normal.norm() <= 1e-12) {
        res.errorMessage = "SubDSymmetryOps: invalid symmetry plane specification.";
        return res;
    }
    if (!std::isfinite(spec.weldToleranceMm) || spec.weldToleranceMm < 0.0) {
        res.errorMessage = "SubDSymmetryOps: weldToleranceMm must be finite and >= 0.";
        return res;
    }

    const size_t nInV = inputCage.vertexCount();
    const double weldTol = spec.weldToleranceMm;

    if (spec.mode == SymmetryMode::InternalSymmetry) {
        SubDCage sym = inputCage;
        double maxRes = 0.0;
        for (size_t i = 0; i < nInV; ++i) {
            const double d = std::abs(signedDistanceToPlane(sym.vertices()[i], spec));
            if (d <= weldTol) {
                if (d > 1e-9) res.weldedVertexCount++;
                sym.vertices()[i] = projectOntoPlane(sym.vertices()[i], spec);
                res.centerlineVertexIndices.push_back(static_cast<int>(i));
                maxRes = std::max(maxRes, std::abs(signedDistanceToPlane(sym.vertices()[i], spec)));
            }
        }
        res.maxCenterlineResidualMm = maxRes;
        if (spec.lockG1Tangent) {
            res.maxCenterlineG1Deg = enforceCenterlineG1(sym, spec);
        } else {
            res.maxCenterlineG1Deg = measureCenterlineG1Deg(sym, spec);
        }
        if (res.weldedVertexCount > 0) {
            res.warnSymmetryWelded = true;
            res.diagnosticCode = "WARN_SYMMETRY_WELDED";
            res.message = "WARN_SYMMETRY_WELDED (" + std::to_string(res.weldedVertexCount) + " verts)";
        }
        res.ok = sym.validate(res.stats, &res.errorMessage);
        if (res.ok) res.symmetricCage = std::move(sym);
        return res;
    }

    // MirrorDuplicate mode:
    // 1) Identify centerline vertices within |d| <= weldTol and snap ONLY those to exact d = 0.
    //    Vertices with |d| > weldTol are NEVER snapped (anti-false-positive guarantee!).
    SubDCage out;
    std::vector<int> mirrorVertMap(nInV, -1);
    std::vector<bool> isCenterVert(nInV, false);
    double maxResidual = 0.0;

    for (size_t i = 0; i < nInV; ++i) {
        Eigen::Vector3d p = inputCage.vertices()[i];
        const double d = std::abs(signedDistanceToPlane(p, spec));
        if (d <= weldTol) {
            if (d > 1e-9) res.weldedVertexCount++;
            p = projectOntoPlane(p, spec);
            isCenterVert[i] = true;
            const int vid = out.addVertex(p);
            mirrorVertMap[i] = vid; // Shared welded vertex on symmetry seam
            res.centerlineVertexIndices.push_back(vid);
            maxResidual = std::max(maxResidual, std::abs(signedDistanceToPlane(p, spec)));
        } else {
            out.addVertex(p);
        }
    }

    // 2) Create reflected mirror vertices for all non-centerline vertices
    for (size_t i = 0; i < nInV; ++i) {
        if (isCenterVert[i]) continue;
        const Eigen::Vector3d pRef = reflectPoint(out.vertices()[i], spec);
        mirrorVertMap[i] = out.addVertex(pRef);
    }

    // 3) Copy original faces and mirrored faces (skip degenerate septum faces lying wholly on plane)
    for (size_t fi = 0; fi < inputCage.faceCount(); ++fi) {
        const auto& fv = inputCage.faces()[fi];
        bool allOnPlane = !fv.empty();
        for (int vi : fv) {
            if (!isCenterVert[static_cast<size_t>(vi)]) { allOnPlane = false; break; }
        }
        if (allOnPlane) continue;

        const int grp = inputCage.faceBoundaryGroup(static_cast<int>(fi));
        out.addFace(fv, grp);

        std::vector<int> mfv(fv.size());
        for (size_t k = 0; k < fv.size(); ++k) {
            mfv[fv.size() - 1 - k] = mirrorVertMap[static_cast<size_t>(fv[k])];
        }
        out.addFace(mfv, grp);
    }

    // 4) Mirror edge creases, boundary tags, and vertex Pin/FreePull zones (bounds-guarded)
    const int nInVInt = static_cast<int>(nInV);
    for (const auto& kv : inputCage.edgeCreases()) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        if (a < 0 || b < 0 || a >= nInVInt || b >= nInVInt) continue;
        const bool bothCenter = isCenterVert[static_cast<size_t>(a)] && isCenterVert[static_cast<size_t>(b)];
        if (spec.lockG1Tangent && bothCenter) continue;
        out.setEdgeCrease(a, b, kv.second);
        out.setEdgeCrease(mirrorVertMap[static_cast<size_t>(a)], mirrorVertMap[static_cast<size_t>(b)], kv.second);
    }
    for (const auto& kv : inputCage.edgeBoundaryTags()) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        if (a < 0 || b < 0 || a >= nInVInt || b >= nInVInt) continue;
        out.setEdgeBoundaryTag(a, b, kv.second);
        out.setEdgeBoundaryTag(mirrorVertMap[static_cast<size_t>(a)], mirrorVertMap[static_cast<size_t>(b)], kv.second);
    }
    for (int pv : inputCage.pinnedVertices()) {
        out.setVertexPinned(pv, true);
        out.setVertexPinned(mirrorVertMap[static_cast<size_t>(pv)], true);
    }
    for (int fp : inputCage.freePullVertices()) {
        out.setVertexFreePull(fp, true);
        out.setVertexFreePull(mirrorVertMap[static_cast<size_t>(fp)], true);
    }

    res.maxCenterlineResidualMm = maxResidual;
    if (res.weldedVertexCount > 0) {
        res.warnSymmetryWelded = true;
        res.diagnosticCode = "WARN_SYMMETRY_WELDED";
        res.message = "WARN_SYMMETRY_WELDED (" + std::to_string(res.weldedVertexCount) + " verts)";
    }

    if (!out.validate(res.stats, &res.errorMessage)) return res;

    if (spec.lockG1Tangent) {
        res.maxCenterlineG1Deg = enforceCenterlineG1(out, spec);
    } else {
        res.maxCenterlineG1Deg = measureCenterlineG1Deg(out, spec);
    }
    res.ok = true;
    res.symmetricCage = std::move(out);
    return res;
}

SubDCage SubDSymmetryOps::disableSymmetryKeepBothHalves(const SubDCage& symmetricCage)
{
    return symmetricCage;
}

} // namespace TubeCAD::SubDCore
