// libs/TubeCAD.SubDCore/src/SubDCageThickenerHelpers.cpp
// Private Layer 1 companion helpers for SubDCageThickener: Mold Clearance Offset, RimProfile,
// composite packedGroup preservation, unconditional edgeBoundaryTag & clamped vertex diagnostics.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include "SubDCageThickenerHelpers.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

ResolvedRimConfig resolveRimConfig(const ThickenOptions& opts) noexcept
{
    ResolvedRimConfig cfg;
    if (opts.rimCreaseSharpness >= 0.0) {
        // Explicit legacy direct configuration (100% P1..P4 compatible)
        cfg.flatRim = opts.flatRim;
        cfg.rimCreaseSharpness = std::clamp(opts.rimCreaseSharpness, 0.0, SubDCage::kHardCreaseSharpness);
        return cfg;
    }

    switch (opts.rimProfile) {
    case RimProfile::SoftBevel:
        cfg.flatRim = true;
        cfg.rimCreaseSharpness = 2.5;
        break;
    case RimProfile::Rounded:
        cfg.flatRim = false;
        cfg.rimCreaseSharpness = 0.0;
        break;
    case RimProfile::Flat:
        cfg.flatRim = true;
        cfg.rimCreaseSharpness = SubDCage::kHardCreaseSharpness;
        break;
    }
    return cfg;
}

std::vector<Eigen::Vector3d> computeMoldOffsetBaseVertices(
    const std::vector<Eigen::Vector3d>& origVerts,
    const std::vector<Eigen::Vector3d>& vNormals,
    double moldClearanceOffsetMm)
{
    if (std::abs(moldClearanceOffsetMm) <= 1e-9 || origVerts.size() != vNormals.size()) {
        return origVerts;
    }
    std::vector<Eigen::Vector3d> out(origVerts.size());
    for (size_t i = 0; i < origVerts.size(); ++i) {
        out[i] = origVerts[i] + moldClearanceOffsetMm * vNormals[i];
    }
    return out;
}

void assembleThickenedCageAndDiagnostics(
    const SubDCage& openCage,
    const std::unordered_map<uint64_t, CageEdgeIncidence>& edgeMap,
    const std::vector<bool>& isBdy,
    const std::vector<Eigen::Vector3d>& baseVerts,
    const std::vector<Eigen::Vector3d>& vNormals,
    const std::vector<Eigen::Vector3d>& offsets,
    const std::vector<double>& alpha,
    const ThickenOptions& opts,
    const ResolvedRimConfig& rimCfg,
    SubDCage& closed,
    ThickenResult& res)
{
    const size_t nV = baseVerts.size();
    const int nBase = static_cast<int>(nV);
    closed.clear();

    // 1. Add base skin vertices (already mold-offset: V_base = V + m * n_hat)
    for (size_t i = 0; i < nV; ++i) {
        closed.addVertex(baseVerts[i]);
    }

    // 2. Add opposite skin vertices offset from V_base, measuring exact per-vertex local wall thickness
    const double warnThresh = std::clamp(opts.clampWarnRatio, 0.1, 0.99) * opts.thicknessMm;
    res.perVertexThicknessMm.resize(nV, 0.0);
    res.clampedVertexIndices.clear();

    double minT = std::numeric_limits<double>::infinity();
    double maxT = 0.0;
    double sumT = 0.0;

    for (size_t i = 0; i < nV; ++i) {
        const Eigen::Vector3d d = alpha[i] * offsets[i];
        closed.addVertex(baseVerts[i] + d);
        const double projT = std::abs(d.dot(vNormals[i]));
        res.perVertexThicknessMm[i] = projT;
        minT = std::min(minT, projT);
        maxT = std::max(maxT, projT);
        sumT += projT;
        if (projT < warnThresh) {
            res.clampedVertexIndices.push_back(static_cast<int>(i));
        }
    }

    res.clampedVertexCount = static_cast<int>(res.clampedVertexIndices.size());
    res.warnClamped = !res.clampedVertexIndices.empty();
    res.diagnosticCode = res.warnClamped ? "WARN_THICKEN_CLAMPED" : "";
    res.minMeasuredThicknessMm = std::isfinite(minT) ? minT : 0.0;
    res.maxMeasuredThicknessMm = maxT;
    res.meanMeasuredThicknessMm = (nV > 0ULL) ? (sumT / static_cast<double>(nV)) : 0.0;

    // 3. Emit outer & inner skin faces preserving composite packedGroup = (skinLayer << 16) | (userRegion & 0xFFFF)
    for (size_t fi = 0; fi < openCage.faceCount(); ++fi) {
        const auto& f = openCage.faces()[fi];
        const int userReg = SubDCage::unpackUserRegion(openCage.faceBoundaryGroup(static_cast<int>(fi)));
        const int outerPacked = SubDCage::packFaceGroup(SubDCage::kSkinOuter, userReg);
        const int innerPacked = SubDCage::packFaceGroup(SubDCage::kSkinInner, userReg);

        std::vector<int> revOuter(f.rbegin(), f.rend());
        std::vector<int> fwdInner(f.size()), revInner(f.size());
        for (size_t k = 0; k < f.size(); ++k) {
            fwdInner[k] = f[k] + nBase;
            revInner[k] = f[f.size() - 1ULL - k] + nBase;
        }
        if (opts.inward) {
            closed.addFace(f, outerPacked);
            closed.addFace(revInner, innerPacked);
        } else {
            closed.addFace(revOuter, innerPacked);
            closed.addFace(fwdInner, outerPacked);
        }
    }

    // 4. Propagate creases & explicit user edgeBoundaryTags onto both skins
    std::vector<bool> bdyVertHasInteriorCrease(nV, false);
    for (const auto& kv : openCage.edgeCreases()) {
        if (kv.second <= 0.0) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        closed.setEdgeCrease(a, b, kv.second);
        closed.setEdgeCrease(a + nBase, b + nBase, kv.second);
        const auto eIt = edgeMap.find(kv.first);
        if (kv.second >= SubDCage::kHardCreaseSharpness - 1e-6 &&
            eIt != edgeMap.end() && eIt->second.incidentFaces.size() == 2ULL) {
            if (isBdy[static_cast<size_t>(a)]) bdyVertHasInteriorCrease[static_cast<size_t>(a)] = true;
            if (isBdy[static_cast<size_t>(b)]) bdyVertHasInteriorCrease[static_cast<size_t>(b)] = true;
        }
    }
    for (const auto& kv : openCage.edgeBoundaryTags()) {
        if (kv.second == 0) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        closed.setEdgeBoundaryTag(a, b, kv.second);
        closed.setEdgeBoundaryTag(a + nBase, b + nBase, kv.second);
    }

    // 5. Optional 2-ring mid vertices when Rounded rim (!flatRim)
    std::vector<int> midVertId(nV, -1);
    if (!rimCfg.flatRim) {
        for (size_t i = 0; i < nV; ++i) {
            if (!isBdy[i]) continue;
            midVertId[i] = closed.addVertex(baseVerts[i] + 0.5 * alpha[i] * offsets[i]);
        }
    }

    if (rimCfg.rimCreaseSharpness > 0.0) {
        for (size_t i = 0; i < nV; ++i) {
            if (!bdyVertHasInteriorCrease[i]) continue;
            const int vi = static_cast<int>(i);
            if (rimCfg.flatRim) {
                closed.setEdgeCrease(vi, vi + nBase, rimCfg.rimCreaseSharpness);
            } else if (midVertId[i] >= 0) {
                closed.setEdgeCrease(vi, midVertId[i], rimCfg.rimCreaseSharpness);
                closed.setEdgeCrease(midVertId[i], vi + nBase, rimCfg.rimCreaseSharpness);
            }
        }
    }

    // 6. Emit rim quads with composite kSkinRim tag + UNCONDITIONAL edgeBoundaryTag (even when rimCrease == 0!)
    for (size_t fi = 0; fi < openCage.faceCount(); ++fi) {
        const auto& f = openCage.faces()[fi];
        const int userReg = SubDCage::unpackUserRegion(openCage.faceBoundaryGroup(static_cast<int>(fi)));
        const int rimPacked = SubDCage::packFaceGroup(SubDCage::kSkinRim, userReg);
        const size_t fn = f.size();
        for (size_t k = 0; k < fn; ++k) {
            const int u = f[k];
            const int v = f[(k + 1ULL) % fn];
            const auto it = edgeMap.find(SubDCage::makeEdgeKey(u, v));
            if (it == edgeMap.end() || it->second.incidentFaces.size() != 1ULL) continue;

            if (rimCfg.flatRim) {
                if (opts.inward) closed.addFace({v, u, u + nBase, v + nBase}, rimPacked);
                else closed.addFace({u, v, v + nBase, u + nBase}, rimPacked);
            } else {
                const int um = midVertId[static_cast<size_t>(u)];
                const int vm = midVertId[static_cast<size_t>(v)];
                if (opts.inward) {
                    closed.addFace({v, u, um, vm}, rimPacked);
                    closed.addFace({vm, um, u + nBase, v + nBase}, rimPacked);
                } else {
                    closed.addFace({u, v, vm, um}, rimPacked);
                    closed.addFace({um, vm, v + nBase, u + nBase}, rimPacked);
                }
            }

            // Always assign rim boundary tags regardless of rimCreaseSharpness (preserves Outer/Inner/Rim TopoRef!)
            closed.setEdgeBoundaryTag(u, v, opts.inward ? SubDCage::kSkinOuter : SubDCage::kSkinInner);
            closed.setEdgeBoundaryTag(u + nBase, v + nBase, opts.inward ? SubDCage::kSkinInner : SubDCage::kSkinOuter);
            if (rimCfg.rimCreaseSharpness > 0.0) {
                closed.setEdgeCrease(u, v, rimCfg.rimCreaseSharpness);
                closed.setEdgeCrease(u + nBase, v + nBase, rimCfg.rimCreaseSharpness);
            }
        }
    }
}

} // namespace TubeCAD::SubDCore::Detail
