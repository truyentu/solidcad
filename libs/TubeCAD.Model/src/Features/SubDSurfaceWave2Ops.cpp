// libs/TubeCAD.Model/src/Features/SubDSurfaceWave2Ops.cpp
// Internal Layer 2 helpers for SubDSurfaceFeature Wave 2 pipeline & deterministic cageSha256 hashing.
#include "SubDSurfaceWave2Ops.h"

#include <QByteArrayView>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

void hashU64(QCryptographicHash& h, uint64_t v)
{
    unsigned char buf[8];
    for (int i = 0; i < 8; ++i) buf[i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFFULL);
    h.addData(QByteArrayView(reinterpret_cast<const char*>(buf), 8));
}

void hashI32(QCryptographicHash& h, int32_t v)
{
    hashU64(h, static_cast<uint64_t>(static_cast<uint32_t>(v)));
}

void hashDbl(QCryptographicHash& h, double v)
{
    if (v == 0.0) v = 0.0;
    uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    hashU64(h, bits);
}

void hashBool(QCryptographicHash& h, bool v)
{
    const char b = v ? 1 : 0;
    h.addData(QByteArrayView(&b, 1));
}

void hashVec3(QCryptographicHash& h, const Eigen::Vector3d& v)
{
    hashDbl(h, v.x());
    hashDbl(h, v.y());
    hashDbl(h, v.z());
}

void hashThickenOpts(QCryptographicHash& h, const SubDCore::ThickenOptions& t)
{
    hashDbl(h, t.thicknessMm);
    hashBool(h, t.inward);
    hashDbl(h, t.maxEvenFactor);
    hashBool(h, t.enableTukeyFilter);
    hashBool(h, t.enableSelfIntersectionGuard);
    hashBool(h, t.flatRim);
    hashDbl(h, t.rimCreaseSharpness);
    hashI32(h, static_cast<int32_t>(t.rimProfile));
    hashDbl(h, t.moldClearanceOffsetMm);
    hashDbl(h, t.clampWarnRatio);
}

void hashSymSpec(QCryptographicHash& h, const SubDCore::SymmetryPlaneSpec& sp)
{
    hashVec3(h, sp.origin);
    hashVec3(h, sp.normal);
    hashI32(h, static_cast<int32_t>(sp.mode));
    hashDbl(h, sp.weldToleranceMm);
    hashBool(h, sp.lockG1Tangent);
    hashBool(h, sp.softClampCenterline);
}

} // namespace

void appendWave2ExtHash(QCryptographicHash& h, const SubDWave2ExtState& ext)
{
    if (!ext.hasAnyWave2Data()) return;
    h.addData("|TubeCAD.SubDWave2Ext.v1");

    // 1. Dimension constraints & solver options
    hashBool(h, ext.dimensionsEnabled);
    hashU64(h, static_cast<uint64_t>(ext.dimensionConstraints.size()));
    for (const auto& c : ext.dimensionConstraints) {
        hashI32(h, c.id);
        hashI32(h, static_cast<int32_t>(c.kind));
        hashI32(h, c.vA);
        hashI32(h, c.vB);
        hashI32(h, c.vC);
        hashI32(h, c.vD);
        hashU64(h, static_cast<uint64_t>(c.vertexIndices.size()));
        for (int vi : c.vertexIndices) hashI32(h, vi);
        hashVec3(h, c.planeOrigin);
        hashVec3(h, c.planeNormal);
        hashDbl(h, c.targetValue);
        hashDbl(h, c.weight);
    }
    const auto& dso = ext.dimensionSolveOptions;
    hashI32(h, dso.maxIterations);
    hashDbl(h, dso.distTolMm);
    hashDbl(h, dso.angleTolDeg);
    hashDbl(h, dso.wLaplacian);
    hashDbl(h, dso.wAnchor);
    hashDbl(h, dso.lmDamping);
    hashBool(h, dso.respectPinned);
    hashBool(h, dso.useSymmetryPlane);
    if (dso.useSymmetryPlane) hashSymSpec(h, dso.symmetryPlane);

    // 2. Multi-Res Local-Frame LOD hierarchy
    hashBool(h, ext.multiResLod.has_value());
    if (ext.multiResLod.has_value()) {
        const auto& lod = *ext.multiResLod;
        hashI32(h, lod.activeEditLevel);
        std::vector<const SubDCore::MultiResLodLevel*> sortedLevels;
        for (const auto& lvl : lod.levels) sortedLevels.push_back(&lvl);
        std::sort(sortedLevels.begin(), sortedLevels.end(),
                  [](const auto* a, const auto* b) { return a->level < b->level; });
        hashU64(h, static_cast<uint64_t>(sortedLevels.size()));
        for (const auto* lvl : sortedLevels) {
            hashI32(h, lvl->level);
            std::vector<SubDCore::LocalFrameDelta> deltas = lvl->sparseDeltas;
            std::sort(deltas.begin(), deltas.end(),
                      [](const auto& a, const auto& b) { return a.vertexIndex < b.vertexIndex; });
            hashU64(h, static_cast<uint64_t>(deltas.size()));
            for (const auto& d : deltas) {
                hashI32(h, d.vertexIndex);
                hashVec3(h, d.localUvnMm);
            }
        }
    }

    // 3. Power Shell 5.0 options
    hashBool(h, ext.powerShellEnabled);
    hashBool(h, ext.powerShellOptions.has_value());
    if (ext.powerShellOptions.has_value()) {
        const auto& ps = *ext.powerShellOptions;
        hashThickenOpts(h, ps.baseOptions);

        std::vector<std::pair<int, double>> regT(ps.regionThicknessMm.begin(), ps.regionThicknessMm.end());
        std::sort(regT.begin(), regT.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        hashU64(h, static_cast<uint64_t>(regT.size()));
        for (const auto& kv : regT) { hashI32(h, kv.first); hashDbl(h, kv.second); }

        std::vector<std::pair<int, double>> faceT(ps.faceThicknessMm.begin(), ps.faceThicknessMm.end());
        std::sort(faceT.begin(), faceT.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        hashU64(h, static_cast<uint64_t>(faceT.size()));
        for (const auto& kv : faceT) { hashI32(h, kv.first); hashDbl(h, kv.second); }

        std::vector<int> openF = ps.openFaceIndices;
        std::sort(openF.begin(), openF.end());
        hashU64(h, static_cast<uint64_t>(openF.size()));
        for (int fi : openF) hashI32(h, fi);

        hashDbl(h, ps.maxTransitionSlopeMmPerEdge);
        hashBool(h, ps.enableLocalPinchRelief);
        hashI32(h, ps.maxPinchReliefPasses);
    }
}

bool applyWave2PreThickenPipeline(
    const SubDCore::SubDCage& baseCage,
    const SubDWave2ExtState& ext,
    const std::optional<SubDCore::SymmetryPlaneSpec>& symmetryPlane,
    SubDCore::SubDCage& outBaseSolvedCage,
    SubDCore::SubDCage& outSurfaceCage,
    double& outDimMaxDistMm,
    double& outDimMaxAngleDeg,
    QString& outDiagCode,
    QString& outError)
{
    outDimMaxDistMm = 0.0;
    outDimMaxAngleDeg = 0.0;
    outBaseSolvedCage = baseCage;

    // Stage 1: Dimension-Driven Sub-D constraints
    if (ext.dimensionsEnabled && !ext.dimensionConstraints.empty()) {
        SubDCore::SubDDimensionSolveOptions dOpts = ext.dimensionSolveOptions;
        if (!dOpts.useSymmetryPlane && symmetryPlane.has_value()) {
            dOpts.useSymmetryPlane = true;
            dOpts.symmetryPlane = *symmetryPlane;
        }
        const auto dimRes = SubDCore::SubDDimensionSolver::solve(outBaseSolvedCage, ext.dimensionConstraints, dOpts);
        if (!dimRes.ok) {
            outDiagCode = QString::fromStdString(dimRes.diagnosticCode.empty()
                                                     ? std::string("ERR_SUBD_DIM_OVERCONSTRAINED")
                                                     : dimRes.diagnosticCode);
            outError = QString::fromStdString(dimRes.errorMessage);
            return false;
        }
        outBaseSolvedCage = dimRes.solvedCage;
        outDimMaxDistMm = dimRes.maxDistResidualMm;
        outDimMaxAngleDeg = dimRes.maxAngleResidualDeg;
    }

    // Stage 2: Multi-Res Local-Frame LOD reconstruction (L0 -> L1/L2)
    outSurfaceCage = outBaseSolvedCage;
    if (ext.multiResLod.has_value() && ext.multiResLod->activeEditLevel > 0) {
        SubDCore::MultiResLodHierarchy lodCopy = *ext.multiResLod;
        lodCopy.baseCage = outBaseSolvedCage;
        const auto lodRes = SubDCore::SubDMultiResLod::reconstructLevel(lodCopy, lodCopy.activeEditLevel);
        if (!lodRes.ok) {
            outDiagCode = QString::fromStdString(lodRes.diagnosticCode.empty()
                                                     ? std::string("ERR_LOD_FACE_BUDGET_EXCEEDED")
                                                     : lodRes.diagnosticCode);
            outError = QString::fromStdString(lodRes.errorMessage);
            return false;
        }
        outSurfaceCage = lodRes.cage;
    }

    // Stage 3: Live Symmetry
    if (symmetryPlane.has_value()) {
        const auto symRes = SubDCore::SubDSymmetryOps::applyLiveSymmetry(outSurfaceCage, *symmetryPlane);
        if (!symRes.ok) {
            outDiagCode = QStringLiteral("ERR_BREP_CONVERT_INVALID");
            outError = QString::fromStdString(symRes.errorMessage);
            return false;
        }
        outSurfaceCage = symRes.symmetricCage;
    }
    return true;
}

bool applyWave2PowerShell(
    const SubDCore::SubDCage& surfaceCage,
    const SubDCore::PowerShellOptions& psOpts,
    SubDCore::SubDCage& outClosedCage,
    QString& outWarnCode,
    QString& outError)
{
    const auto psRes = SubDCore::SubDPowerShellOps::shell(surfaceCage, psOpts);
    if (!psRes.thicken.ok) {
        outWarnCode = QString::fromStdString(psRes.thicken.diagnosticCode.empty()
                                                 ? std::string("ERR_BREP_CONVERT_INVALID")
                                                 : psRes.thicken.diagnosticCode);
        outError = QString::fromStdString(psRes.thicken.errorMessage);
        return false;
    }
    if (psRes.thicken.warnClamped && !psRes.thicken.diagnosticCode.empty()) {
        outWarnCode = QString::fromStdString(psRes.thicken.diagnosticCode);
    }
    outClosedCage = psRes.thicken.closedCage;
    return true;
}

} // namespace TubeCAD::Model::detail
