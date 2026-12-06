// libs/TubeCAD.Workspace/src/VerifierLoopDfmHardening.cpp
// Layer 2 P0-3 DFM hardening: Universal DIN 3124 Bolt-Hole, Adaptive 2-Pass STL Clearance & Class-A TIG 360 (ZERO VTK/QtGui).
#include "VerifierLoopDfmHardening.h"
#include "ContractBRepExtractors.h"
#include "VerifierLoopInternal.h"

#include <TubeCAD/Workspace/ContractComplianceVerifier.h>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_set>

namespace TubeCAD::Workspace::detail {

namespace {

struct VoxelKey3 {
    int64_t x, y, z;
    bool operator==(const VoxelKey3& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct VoxelKey3Hash {
    std::size_t operator()(const VoxelKey3& k) const noexcept
    {
        return static_cast<std::size_t>((static_cast<uint64_t>(k.x) * 73856093ULL) ^
                                        (static_cast<uint64_t>(k.y) * 19349663ULL) ^
                                        (static_cast<uint64_t>(k.z) * 83492791ULL));
    }
};

struct WorldTri {
    Eigen::Vector3d v0, v1, v2;
};

Scan::QueryFilter makeStlFilter(const TubeCore::StlClearanceContext& ctx)
{
    Scan::QueryFilter f;
    f.frontFacingOnly = false;
    if (ctx.cropBox.has_value() && ctx.cropBox->valid) f.cropBox = &(*ctx.cropBox);
    if (ctx.hiddenFlags && !ctx.hiddenFlags->empty()) f.hiddenFlags = ctx.hiddenFlags.get();
    return f;
}

bool segmentHitsStl(const Eigen::Vector3d& wA,
                    const Eigen::Vector3d& wB,
                    const TubeCore::StlClearanceContext& stlCtx,
                    const Scan::QueryFilter& filter)
{
    const double worldLen = (wB - wA).norm();
    if (!std::isfinite(worldLen) || worldLen <= 1e-4) return false;
    const Eigen::Vector3d rawA = stlCtx.transform.worldToRaw(wA);
    const Eigen::Vector3d rawB = stlCtx.transform.worldToRaw(wB);
    const Eigen::Vector3d deltaRaw = rawB - rawA;
    const double segLenRaw = deltaRaw.norm();
    if (!std::isfinite(segLenRaw) || segLenRaw <= 1e-6) return false;
    const Eigen::Vector3d rawDir = deltaRaw / segLenRaw;
    const double epsRaw = std::max(1e-6, std::min(0.01, 0.05 * worldLen) * (segLenRaw / worldLen));
    if (segLenRaw <= 2.0 * epsRaw) return false;

    Scan::RayHit hit;
    if (!stlCtx.bvh->raycast(rawA + epsRaw * rawDir, rawDir, hit, &filter)) return false;
    return (hit.t + epsRaw) < (segLenRaw - epsRaw);
}

bool pointStrictlyInsideClosedStl(const Eigen::Vector3d& wPt,
                                  const Eigen::Vector3d& closestWorldPt,
                                  const TubeCore::StlClearanceContext& stlCtx,
                                  const Scan::QueryFilter& filter)
{
    auto probeDir = [&](const Eigen::Vector3d& dirW, int& outExitVotes) -> bool {
        Eigen::Vector3d rawO, rawD;
        if (!stlCtx.transform.worldRayToRaw(wPt, dirW, rawO, rawD)) return false;
        Scan::RayHit hit;
        if (!stlCtx.bvh->raycast(rawO, rawD, hit, &filter)) return false;
        Eigen::Vector3d triN = hit.normal;
        if (triN.squaredNorm() < 1e-9 && stlCtx.rawMesh->faceNormalData() &&
            hit.triangleIndex < stlCtx.rawMesh->triangleCount()) {
            const float* np = stlCtx.rawMesh->faceNormalData() + static_cast<std::size_t>(hit.triangleIndex) * 3ULL;
            triN = Eigen::Vector3d(np[0], np[1], np[2]);
        }
        const double nd = triN.dot(rawD);
        if (nd < -0.02) return false;
        if (nd > 0.02) ++outExitVotes;
        return true;
    };

    // Fast 1-ray rejection straight toward nearest STL point: outside points hit a front face immediately.
    const Eigen::Vector3d toNear = closestWorldPt - wPt;
    if (toNear.norm() > 1e-5) {
        int dummy = 0;
        if (!probeDir(toNear.normalized(), dummy)) return false;
    }

    static const std::array<Eigen::Vector3d, 6> kDirs = {
        Eigen::Vector3d::UnitX(), -Eigen::Vector3d::UnitX(),
        Eigen::Vector3d::UnitY(), -Eigen::Vector3d::UnitY(),
        Eigen::Vector3d::UnitZ(), -Eigen::Vector3d::UnitZ()
    };
    int backFaceVotes = 0;
    for (const Eigen::Vector3d& dirW : kDirs) {
        if (!probeDir(dirW, backFaceVotes)) return false;
    }
    return backFaceVotes >= 5;
}

double computeWorldToRawMaxScale(const Scan::ScanTransform& xf) noexcept
{
    Eigen::Matrix4d inv;
    if (!xf.tryInverseWorldMatrix(inv)) return 1.0;
    const double s = inv.block<3, 3>(0, 0).colwise().norm().maxCoeff();
    return (std::isfinite(s) && s > 1e-12) ? s : 1.0;
}

bool bboxNearStlBvh(const Bnd_Box& worldBox,
                    double padWorldMm,
                    double rawPerWorldScale,
                    const TubeCore::StlClearanceContext& stlCtx,
                    const Scan::QueryFilter& filter)
{
    if (worldBox.IsVoid()) return false;
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    worldBox.Get(x0, y0, z0, x1, y1, z1);
    const Eigen::Vector3d wCenter(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
    const double wHalfDiag = 0.5 * Eigen::Vector3d(x1 - x0, y1 - y0, z1 - z0).norm();
    const double rawSearch = (wHalfDiag + padWorldMm) * rawPerWorldScale;
    Scan::ClosestPointHit hit;
    return stlCtx.bvh->closestPoint(stlCtx.transform.worldToRaw(wCenter), hit, rawSearch, &filter);
}

const Model::MetricBoltSpec* matchMetricBoltM5ToM16(double holeDiaMm)
{
    const Model::MetricBoltSpec* best = nullptr;
    double bestDiff = 0.40001;
    for (const auto& spec : Model::metricBoltCatalog()) {
        if (spec.nominalDiaMm < 4.9 || spec.nominalDiaMm > 16.1) continue;
        const double dClear = std::abs(holeDiaMm - spec.clearanceDiaMm);
        const double dNom = std::abs(holeDiaMm - spec.nominalDiaMm);
        const double d = std::min(dClear, dNom);
        if (d <= bestDiff) {
            bestDiff = d;
            best = &spec;
        }
    }
    return best;
}

std::vector<double> computeCoveredSpansForBody(const std::vector<InwardCylindricalBore>& bores,
                                               const std::vector<CheckedBoltHoleEntry>& checked)
{
    std::vector<double> spans(checked.size(), 0.0);
    for (std::size_t idx = 0; idx < checked.size(); ++idx) {
        const auto& c = checked[idx];
        const Eigen::Vector3d inAxis = -c.outwardAxisWorld.normalized();
        if (!c.throughAll && c.coveredDepthMm > 0.0) {
            spans[idx] = c.coveredDepthMm + 1.5;
            continue;
        }
        // For throughAll HoleWizard features, walk contiguous coaxial bore segments starting at entryPoint
        // (covers Simple + Counterbore + Countersink on the target flange without swallowing unrelated flanges).
        std::vector<std::pair<double, double>> intervals;
        for (const auto& b : bores) {
            if (std::abs(b.axisDir.dot(inAxis)) < 0.98 ||
                distPointToAxisLine(b.originMm, c.entryPointWorld, inAxis) > 1.0) {
                continue;
            }
            const double p0 = (b.originMm - 0.5 * b.axialSpanMm * b.axisDir - c.entryPointWorld).dot(inAxis);
            const double p1 = (b.originMm + 0.5 * b.axialSpanMm * b.axisDir - c.entryPointWorld).dot(inAxis);
            intervals.emplace_back(std::min(p0, p1), std::max(p0, p1));
        }
        std::sort(intervals.begin(), intervals.end());
        const double startMaxLo = std::max(2.0, c.headRecessDepthMm + 2.0);
        double reach = 0.0;
        bool started = false;
        for (const auto& [lo, hi] : intervals) {
            if (!started) {
                if (lo <= startMaxLo && hi >= -1.0) {
                    started = true;
                    reach = std::max(reach, hi);
                }
            } else if (lo <= reach + 2.0) {
                reach = std::max(reach, hi);
            }
        }
        spans[idx] = started ? (reach + 1.5) : 0.0;
    }
    return spans;
}

bool isBoreCoveredByHoleWizard(const InwardCylindricalBore& bore,
                               const std::vector<CheckedBoltHoleEntry>& checked,
                               const std::vector<double>& coveredSpans)
{
    for (std::size_t idx = 0; idx < checked.size(); ++idx) {
        if (coveredSpans[idx] <= 0.0) continue;
        const auto& c = checked[idx];
        const Eigen::Vector3d inAxis = -c.outwardAxisWorld.normalized();
        if (std::abs(bore.axisDir.dot(inAxis)) < 0.98 ||
            distPointToAxisLine(bore.originMm, c.entryPointWorld, inAxis) > 1.0) {
            continue;
        }
        const double p0 = (bore.originMm - 0.5 * bore.axialSpanMm * bore.axisDir - c.entryPointWorld).dot(inAxis);
        const double p1 = (bore.originMm + 0.5 * bore.axialSpanMm * bore.axisDir - c.entryPointWorld).dot(inAxis);
        const double lo = std::min(p0, p1);
        const double hi = std::max(p0, p1);
        if (lo >= -1.5 && hi <= coveredSpans[idx]) {
            return true;
        }
    }
    return false;
}

bool isPointInsideSolid(const TopoDS_Shape& shape, const Eigen::Vector3d& pt)
{
    try {
        BRepClass3d_SolidClassifier cls(shape, gp_Pnt(pt.x(), pt.y(), pt.z()), 1e-4);
        return cls.State() == TopAbs_IN;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

int effectiveMaxTigBlockedPoints(const TubeCore::TubeFrameMember& branch,
                                 const TubeCore::TubeFrameMember& header,
                                 const VerifyOptions& opts,
                                 bool* outIsClassA)
{
    if (outIsClassA) *outIsClassA = false;
    QStringList keywords = opts.classATigRoleKeywords;
    int maxClassA = opts.maxAllowedClassATigBlockedPoints;
    int maxClassB = opts.maxAllowedTigBlockedPoints;

    if (!opts.contractJson.isEmpty()) {
        for (const QString& kw : ContractComplianceVerifier::extractClassATigKeywords(opts.contractJson)) {
            if (!keywords.contains(kw, Qt::CaseInsensitive)) keywords.append(kw);
        }
        const QJsonObject dfm = opts.contractJson.value(QStringLiteral("tierA_HardGates")).toObject()
            .value(QStringLiteral("shopFloorFabricationDfm")).toObject();
        if (dfm.contains(QStringLiteral("maxTigBlockedPointsClassA"))) {
            maxClassA = dfm.value(QStringLiteral("maxTigBlockedPointsClassA")).toInt(0);
        }
        if (dfm.contains(QStringLiteral("maxTigBlockedPointsClassB"))) {
            maxClassB = dfm.value(QStringLiteral("maxTigBlockedPointsClassB")).toInt(maxClassB);
        }
    }

    if (keywords.isEmpty()) return maxClassB;

    const QString bNorm = normalizeContractId(branch.name());
    const QString hNorm = normalizeContractId(header.name());
    for (const QString& kw : keywords) {
        const QString kNorm = normalizeContractId(kw);
        if (kNorm.isEmpty()) continue;
        if (bNorm.contains(kNorm) || hNorm.contains(kNorm)) {
            if (outIsClassA) *outIsClassA = true;
            return std::max(0, maxClassA);
        }
    }
    return maxClassB;
}

double evaluateAdaptiveStlClearance(const std::vector<TopoDS_Shape>& allCandidateShapes,
                                    const TubeCore::StlClearanceContext& stlCtx,
                                    const VerifyOptions& opts,
                                    SandboxVerifyReport& rep)
{
    double effMinClr = opts.minRequiredStlClearanceMm;
    double effFineStep = opts.adaptiveStlFineStepMm;
    if (!opts.contractJson.isEmpty()) {
        const QJsonObject sp = opts.contractJson.value(QStringLiteral("tierA_HardGates")).toObject()
            .value(QStringLiteral("spatialAndKinematicClearance")).toObject();
        if (sp.value(QStringLiteral("minStaticClearanceToOemMm")).isDouble()) {
            effMinClr = std::max(effMinClr, sp.value(QStringLiteral("minStaticClearanceToOemMm")).toDouble(effMinClr));
        }
        if (sp.value(QStringLiteral("adaptiveStlSampleStepMm")).isDouble()) {
            effFineStep = std::min(effFineStep, sp.value(QStringLiteral("adaptiveStlSampleStepMm")).toDouble(effFineStep));
        }
    }

    const double tightThresh = std::max(5.0, effMinClr);
    const auto coarse = TubeCore::StlCollisionClearanceMap::evaluate(
        allCandidateShapes, stlCtx, opts.stlSampleStepMm, tightThresh);
    if (!coarse.valid) return 0.0;

    double minClr = coarse.minClearanceMm;
    int totalCollisions = coarse.collisionCount;

    // Pass 2: Adaptive fine pass (<= 2.0 mm) with exact O(log N) BVH sphere-culling & 4-way triangle subdivision.
    const double fineStep = std::clamp(effFineStep, 0.5, 2.0);
    const double nearThresh = std::max(opts.adaptiveStlThresholdMm, effMinClr + 6.0);
    const double rawScale = computeWorldToRawMaxScale(stlCtx.transform);
    const double rawNearRadius = (nearThresh + 2.0) * rawScale;
    const Scan::QueryFilter filter = makeStlFilter(stlCtx);
    const double invCell = 1.0 / std::max(0.4, 0.5 * fineStep);

    struct SubTri { Eigen::Vector3d v0, v1, v2; int depth; };
    std::vector<SubTri> work;
    work.reserve(64);

    for (const TopoDS_Shape& shape : allCandidateShapes) {
        if (shape.IsNull()) continue;
        try {
            Bnd_Box shapeBox;
            BRepBndLib::Add(shape, shapeBox);
            if (!bboxNearStlBvh(shapeBox, nearThresh + 1.0, rawScale, stlCtx, filter)) continue;

            BRepBuilderAPI_Copy copier(shape, Standard_True);
            if (!copier.IsDone() || copier.Shape().IsNull()) continue;
            TopoDS_Shape working = copier.Shape();
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
            constexpr Standard_Boolean kMeshParallel = Standard_False;
#else
            constexpr Standard_Boolean kMeshParallel = Standard_True;
#endif
            BRepMesh_IncrementalMesh mesher(working, 0.20, Standard_False, 0.5, kMeshParallel);
            if (!mesher.IsDone()) continue;

            for (TopExp_Explorer fExp(working, TopAbs_FACE); fExp.More(); fExp.Next()) {
                const TopoDS_Face face = TopoDS::Face(fExp.Current());
                Bnd_Box fBox;
                BRepBndLib::Add(face, fBox);
                if (!bboxNearStlBvh(fBox, nearThresh + 1.0, rawScale, stlCtx, filter)) continue;

                TopLoc_Location loc;
                const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
                if (tri.IsNull()) continue;
                const gp_Trsf trsf = loc.Transformation();
                const bool rev = (face.Orientation() == TopAbs_REVERSED);

                std::unordered_set<VoxelKey3, VoxelKey3Hash> seenPts;
                auto evalPt = [&](const Eigen::Vector3d& p) {
                    const VoxelKey3 key{
                        static_cast<int64_t>(std::llround(p.x() * invCell)),
                        static_cast<int64_t>(std::llround(p.y() * invCell)),
                        static_cast<int64_t>(std::llround(p.z() * invCell))};
                    if (!seenPts.insert(key).second) return;
                    Scan::ClosestPointHit closest;
                    if (!stlCtx.bvh->closestPoint(stlCtx.transform.worldToRaw(p), closest, rawNearRadius, &filter)) return;
                    const Eigen::Vector3d qWorld = stlCtx.transform.rawToWorld(closest.position);
                    const double uDist = (qWorld - p).norm();
                    if (uDist < nearThresh && pointStrictlyInsideClosedStl(p, qWorld, stlCtx, filter)) {
                        minClr = std::min(minClr, -std::max(0.05, uDist));
                        ++totalCollisions;
                    } else {
                        minClr = std::min(minClr, uDist);
                    }
                };

                const int nbT = tri->NbTriangles();
                for (int t = 1; t <= nbT; ++t) {
                    int i1 = 0, i2 = 0, i3 = 0;
                    tri->Triangle(t).Get(i1, i2, i3);
                    if (rev) std::swap(i2, i3);
                    gp_Pnt g0 = tri->Node(i1), g1 = tri->Node(i2), g2 = tri->Node(i3);
                    g0.Transform(trsf); g1.Transform(trsf); g2.Transform(trsf);
                    const Eigen::Vector3d tv0(g0.X(), g0.Y(), g0.Z());
                    const Eigen::Vector3d tv1(g1.X(), g1.Y(), g1.Z());
                    const Eigen::Vector3d tv2(g2.X(), g2.Y(), g2.Z());
                    if (!tv0.allFinite() || !tv1.allFinite() || !tv2.allFinite()) continue;

                    work.clear();
                    work.push_back({tv0, tv1, tv2, 0});
                    while (!work.empty()) {
                        const SubTri cur = work.back();
                        work.pop_back();
                        const Eigen::Vector3d ctr = (cur.v0 + cur.v1 + cur.v2) / 3.0;
                        const double rTri = std::max({(cur.v0 - ctr).norm(), (cur.v1 - ctr).norm(), (cur.v2 - ctr).norm()});
                        Scan::ClosestPointHit cullHit;
                        if (!stlCtx.bvh->closestPoint(stlCtx.transform.worldToRaw(ctr), cullHit,
                                                      (rTri + nearThresh + 1.0) * rawScale, &filter)) {
                            continue;
                        }
                        if (segmentHitsStl(cur.v0, cur.v1, stlCtx, filter) ||
                            segmentHitsStl(cur.v1, cur.v2, stlCtx, filter) ||
                            segmentHitsStl(cur.v2, cur.v0, stlCtx, filter)) {
                            minClr = std::min(minClr, -0.05);
                            ++totalCollisions;
                        }
                        const double maxEdge = std::max({(cur.v1 - cur.v0).norm(), (cur.v2 - cur.v1).norm(), (cur.v0 - cur.v2).norm()});
                        if (maxEdge > 1.75 * fineStep && cur.depth < 12) {
                            const Eigen::Vector3d m01 = 0.5 * (cur.v0 + cur.v1);
                            const Eigen::Vector3d m12 = 0.5 * (cur.v1 + cur.v2);
                            const Eigen::Vector3d m20 = 0.5 * (cur.v2 + cur.v0);
                            work.push_back({cur.v0, m01, m20, cur.depth + 1});
                            work.push_back({m01, cur.v1, m12, cur.depth + 1});
                            work.push_back({m20, m12, cur.v2, cur.depth + 1});
                            work.push_back({m01, m12, m20, cur.depth + 1});
                        } else {
                            evalPt(cur.v0); evalPt(cur.v1); evalPt(cur.v2); evalPt(ctr);
                        }
                    }
                }
            }
        } catch (const Standard_Failure&) {
        }
    }

    rep.minStlClearanceMm = minClr;
    rep.stlCollisionCount = totalCollisions;
    if (minClr < effMinClr || totalCollisions > 0) {
        appendVerifyDiag(
            rep, QStringLiteral("WARN"), QStringLiteral("DFM_STL_COLLISION"),
            QStringLiteral("ScanClearance"),
            (totalCollisions > 0)
                ? QStringLiteral("CAD geometry collides with STL/keepout (min clearance %1 mm, %2 hits, adaptive step %3 mm).")
                      .arg(minClr, 0, 'f', 2).arg(totalCollisions).arg(fineStep, 0, 'f', 1)
                : QStringLiteral("CAD-to-STL/keepout clearance %1 mm is below required %2 mm (adaptive step %3 mm).")
                      .arg(minClr, 0, 'f', 2).arg(effMinClr, 0, 'f', 2).arg(fineStep, 0, 'f', 1));
        return 0.65;
    }
    return 0.0;
}

double evaluateUniversalCylindricalBoltHoles(
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<CheckedBoltHoleEntry>& alreadyChecked,
    const Model::StlExtrudeTarget* stlWrenchTarget,
    const std::vector<TopoDS_Shape>& wrenchObstacles,
    SandboxVerifyReport& rep,
    const QString& sourcePrefix)
{
    double penalty = 0.0;
    struct CoaxialBoltGroup {
        Eigen::Vector3d refPt = Eigen::Vector3d::Zero();
        Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
        double minProj = 0.0;
        double maxProj = 0.0;
        const Model::MetricBoltSpec* spec = nullptr;
    };

    for (const auto& b : activeBodies) {
        if (b.shape.IsNull()) continue;
        const auto bores = extractInwardCylindricalBores(b.shape);
        if (bores.empty()) continue;

        const std::vector<double> hwSpans = computeCoveredSpansForBody(bores, alreadyChecked);
        std::vector<CoaxialBoltGroup> groups;
        for (const auto& bore : bores) {
            if (isBoreCoveredByHoleWizard(bore, alreadyChecked, hwSpans)) continue;
            const Model::MetricBoltSpec* spec = matchMetricBoltM5ToM16(bore.diameterMm);
            if (!spec) continue;
            const Eigen::Vector3d pLo = bore.originMm - 0.5 * bore.axialSpanMm * bore.axisDir;
            const Eigen::Vector3d pHi = bore.originMm + 0.5 * bore.axialSpanMm * bore.axisDir;

            bool merged = false;
            for (auto& g : groups) {
                if (g.spec == spec &&
                    std::abs(g.axisDir.dot(bore.axisDir)) >= 0.995 &&
                    distPointToAxisLine(bore.originMm, g.refPt, g.axisDir) <= 0.25) {
                    const double sLo = (pLo - g.refPt).dot(g.axisDir);
                    const double sHi = (pHi - g.refPt).dot(g.axisDir);
                    g.minProj = std::min({g.minProj, sLo, sHi});
                    g.maxProj = std::max({g.maxProj, sLo, sHi});
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                CoaxialBoltGroup g;
                g.refPt = bore.originMm;
                g.axisDir = bore.axisDir.normalized();
                g.minProj = -0.5 * bore.axialSpanMm;
                g.maxProj = 0.5 * bore.axialSpanMm;
                g.spec = spec;
                groups.push_back(g);
            }
        }

        for (const auto& g : groups) {
            const double socketRadius = 0.5 * g.spec->din3124SocketOdMm + 2.0;
            const std::array<std::pair<Eigen::Vector3d, Eigen::Vector3d>, 2> ends = {{
                {g.refPt + g.minProj * g.axisDir, -g.axisDir},
                {g.refPt + g.maxProj * g.axisDir,  g.axisDir}
            }};

            int openEnds = 0;
            int blockedEnds = 0;
            bool anyBodyCollision = false;
            QString firstErrMsg;

            for (const auto& [entryPt, outDir] : ends) {
                if (isPointInsideSolid(b.shape, entryPt + 0.5 * outDir)) continue;
                ++openEnds;
                const auto wrep = Model::VirtualWrenchClearanceChecker::check(
                    entryPt, outDir, socketRadius, 50.0, stlWrenchTarget, wrenchObstacles);
                if (!wrep.clear) {
                    ++blockedEnds;
                    if (wrep.bodyCollision) anyBodyCollision = true;
                    if (firstErrMsg.isEmpty()) firstErrMsg = wrep.diagnosticMessage;
                }
            }

            const bool failed = anyBodyCollision || (openEnds > 0 && blockedEnds == openEnds);
            if (failed) {
                ++rep.wrenchCollisionCount;
                penalty += 0.55;
                appendVerifyDiag(
                    rep, QStringLiteral("WARN"), QStringLiteral("DFM_WRENCH_COLLISION"),
                    QStringLiteral("%1%2").arg(sourcePrefix).arg(b.bodyId),
                    QStringLiteral("Universal DIN 3124 (%1) socket blocked on cylindrical bolt hole: %2")
                        .arg(QLatin1String(g.spec->name), firstErrMsg));
            }
        }
    }
    return penalty;
}

} // namespace TubeCAD::Workspace::detail
