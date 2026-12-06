// libs/TubeCAD.TubeCore/src/TubeDfmClearance.cpp
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include "TubeDfmMeshHelpers.h"
#include "TubeNotchRadialMath.h"

#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore {

namespace detail {

bool tigFrustumHitsObstacles(const Eigen::Vector3d& weldPt,
                             const Eigen::Vector3d& dir,
                             const TigTorchSpec& spec,
                             const std::vector<TopoDS_Shape>& obstacles)
{
    if (obstacles.empty()) return false;
    const double L = spec.handleLengthMm - spec.cupStandoffMm;
    const double r0 = 0.5 * spec.cupDiameterMm;
    const double r1 = 0.5 * spec.handleDiameterMm;
    const Eigen::Vector3d p0 = weldPt + spec.cupStandoffMm * dir;
    const Eigen::Vector3d p1 = weldPt + spec.handleLengthMm * dir;
    const double pad = std::max(r0, r1) + 1.0;
    const Eigen::Vector3d fMin = p0.cwiseMin(p1).array() - pad;
    const Eigen::Vector3d fMax = p0.cwiseMax(p1).array() + pad;

    try {
        TopoDS_Shape frustumSolid;
        for (const TopoDS_Shape& obs : obstacles) {
            if (obs.IsNull()) continue;
            Bnd_Box obsBox;
            BRepBndLib::Add(obs, obsBox);
            if (!obsBox.IsVoid()) {
                double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
                obsBox.Get(x0, y0, z0, x1, y1, z1);
                if (x1 < fMin.x() || x0 > fMax.x() || y1 < fMin.y() || y0 > fMax.y() || z1 < fMin.z() || z0 > fMax.z()) continue;
            }
            if (frustumSolid.IsNull()) {
                const gp_Ax2 ax(gp_Pnt(p0.x(), p0.y(), p0.z()), gp_Dir(dir.x(), dir.y(), dir.z()));
                frustumSolid = (std::abs(r1 - r0) < 1e-3)
                    ? BRepPrimAPI_MakeCylinder(ax, r0, L).Shape()
                    : BRepPrimAPI_MakeCone(ax, r0, r1, L).Shape();
                if (frustumSolid.IsNull()) return true;
            }
            BRepExtrema_DistShapeShape ext(frustumSolid, obs);
            if (!ext.IsDone() || ext.NbSolution() <= 0 || !std::isfinite(ext.Value()) || ext.Value() < 0.1) return true;
        }
        return false;
    } catch (const Standard_Failure&) {
        return true;
    }
}

bool tigFrustumHitsMeshObstacle(const Eigen::Vector3d& weldPt,
                                const Eigen::Vector3d& dir,
                                const TigTorchSpec& spec,
                                const DfmShapeMesh& obsMesh)
{
    if (obsMesh.tris.empty()) return false;
    const double L = spec.handleLengthMm - spec.cupStandoffMm;
    const double r0 = 0.5 * spec.cupDiameterMm + 0.12;
    const double r1 = 0.5 * spec.handleDiameterMm + 0.12;
    const Eigen::Vector3d p0 = weldPt + spec.cupStandoffMm * dir;
    const Eigen::Vector3d p1 = weldPt + spec.handleLengthMm * dir;

    Eigen::Vector3d fMin, fMax;
    for (int a = 0; a < 3; ++a) {
        const double perpScale = std::sqrt(std::max(0.0, 1.0 - dir[a] * dir[a]));
        const double e0 = r0 * perpScale + 0.25;
        const double e1 = r1 * perpScale + 0.25;
        fMin[a] = std::min(p0[a] - e0, p1[a] - e1);
        fMax[a] = std::max(p0[a] + e0, p1[a] + e1);
        if (fMax[a] < obsMesh.bboxMin[a] || fMin[a] > obsMesh.bboxMax[a]) return false;
    }

    std::vector<Eigen::Vector3d> poly;
    poly.reserve(6);
    for (const DfmWorldTri& tri : obsMesh.tris) {
        if (std::max({tri.v0.x(), tri.v1.x(), tri.v2.x()}) < fMin.x() ||
            std::min({tri.v0.x(), tri.v1.x(), tri.v2.x()}) > fMax.x() ||
            std::max({tri.v0.y(), tri.v1.y(), tri.v2.y()}) < fMin.y() ||
            std::min({tri.v0.y(), tri.v1.y(), tri.v2.y()}) > fMax.y() ||
            std::max({tri.v0.z(), tri.v1.z(), tri.v2.z()}) < fMin.z() ||
            std::min({tri.v0.z(), tri.v1.z(), tri.v2.z()}) > fMax.z()) {
            continue;
        }
        poly.assign({tri.v0, tri.v1, tri.v2});
        clipPolyHalfSpace(poly, weldPt, dir, spec.cupStandoffMm - 0.12, true);
        clipPolyHalfSpace(poly, weldPt, dir, spec.handleLengthMm + 0.12, false);
        if (poly.size() < 3) continue;

        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            const Eigen::Vector3d& a = poly[0], &b = poly[k], &c = poly[k + 1];
            double hitT = 0.0;
            if (rayIntersectsTri(p0, dir, a, b, c, hitT) && hitT <= L) return true;
            if (edgeViolatesFrustum(a, b, p0, dir, L, r0, r1) ||
                edgeViolatesFrustum(b, c, p0, dir, L, r0, r1) ||
                edgeViolatesFrustum(c, a, p0, dir, L, r0, r1)) {
                return true;
            }
            for (int s = 0; s <= 6; ++s) {
                const double t = static_cast<double>(s) / 6.0;
                const Eigen::Vector3d axisPt = p0 + (t * L) * dir;
                const Eigen::Vector3d q = closestPointOnTri(axisPt, a, b, c);
                const double rHere = r0 + t * (r1 - r0);
                if ((q - axisPt).squaredNorm() < rHere * rHere) return true;
            }
        }
    }

    // Only closed watertight solids possess a 3D interior volume (open shells/sheets can only hit via surface tris).
    if (!obsMesh.hasClosedSolid || obsMesh.closedSolidTris.empty()) return false;

    for (int a = 0; a < 3; ++a) {
        if (p0[a] <= obsMesh.closedBboxMin[a] + 1e-4 || p0[a] >= obsMesh.closedBboxMax[a] - 1e-4 ||
            p1[a] <= obsMesh.closedBboxMin[a] + 1e-4 || p1[a] >= obsMesh.closedBboxMax[a] - 1e-4) {
            return false;
        }
    }
    const Eigen::Vector3d refAxis = (std::abs(dir.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d perp1 = dir.cross(refAxis).normalized();
    const Eigen::Vector3d perp2 = dir.cross(perp1).normalized();
    const std::array<Eigen::Vector3d, 6> probeDirs = {dir, -dir, perp1, -perp1, perp2, -perp2};
    int outwardExitVotes = 0;
    for (const Eigen::Vector3d& rDir : probeDirs) {
        double nearestT = std::numeric_limits<double>::infinity();
        for (const DfmWorldTri& tri : obsMesh.closedSolidTris) {
            double t = 0.0;
            if (rayIntersectsTri(p0, rDir, tri.v0, tri.v1, tri.v2, t) && t < nearestT) nearestT = t;
        }
        if (!std::isfinite(nearestT)) return false; // Escapes to exterior along any 3D axis
        double minNd = std::numeric_limits<double>::infinity();
        for (const DfmWorldTri& tri : obsMesh.closedSolidTris) {
            double t = 0.0;
            if (rayIntersectsTri(p0, rDir, tri.v0, tri.v1, tri.v2, t) && t <= nearestT + 1e-4) {
                minNd = std::min(minNd, tri.normal.dot(rDir));
            }
        }
        if (minNd < -1e-2) return false; // Hits front-facing wall from exterior / hollow cavity
        if (minNd > 1e-2) ++outwardExitVotes;
    }
    return outwardExitVotes >= 5;
}

} // namespace detail

namespace {

constexpr double kDegToRad = M_PI / 180.0;
constexpr int kMaxClearanceSamples = 4500;

} // namespace

ClearanceMapReport StlCollisionClearanceMap::evaluate(
    const std::vector<TopoDS_Shape>& shapes,
    const StlClearanceContext& stlCtx,
    double sampleStepMm,
    double tightThresholdMm)
{
    ClearanceMapReport report;
    auto fail = [&](const QString& code, const QString& msg) {
        report.valid = false;
        report.errorCode = code;
        report.message = msg;
        return report;
    };

    if (!stlCtx.isValid()) {
        return fail(QStringLiteral("ERR_NO_STL_SCAN"),
                    QStringLiteral("Valid STL mesh, ScanBvh, and ScanTransform are required."));
    }
    if (!std::isfinite(sampleStepMm) || sampleStepMm < 0.25 ||
        !std::isfinite(tightThresholdMm) || tightThresholdMm < 0.0) {
        return fail(QStringLiteral("ERR_INVALID_CLEARANCE_PARAMS"),
                    QStringLiteral("Invalid sample step or tight clearance threshold."));
    }

    std::vector<detail::DfmShapeMesh> shapeMeshes(shapes.size());
    std::vector<std::vector<Eigen::Vector3d>> shapeEdgeHits(shapes.size());
    std::vector<detail::DfmRawSample> allSamples;
    allSamples.reserve(2048);

    const Scan::QueryFilter filter = detail::buildDfmScanFilter(stlCtx);
    for (size_t i = 0; i < shapes.size(); ++i) {
        if (shapes[i].IsNull()) continue;
        if (detail::extractDfmShapeMesh(shapes[i], 0.5, shapeMeshes[i])) {
            detail::sampleDfmShapeTriangles(shapeMeshes[i].tris, static_cast<int>(i), sampleStepMm, allSamples);
            detail::collectDfmShapeEdgeHits(shapeMeshes[i], stlCtx, filter, shapeEdgeHits[i]);
        }
    }
    if (allSamples.empty()) {
        return fail(QStringLiteral("ERR_NO_VALID_SHAPES"),
                    QStringLiteral("No valid B-Rep surfaces to evaluate STL clearance."));
    }

    if (static_cast<int>(allSamples.size()) > kMaxClearanceSamples) {
        std::vector<detail::DfmRawSample> thinned;
        thinned.reserve(kMaxClearanceSamples);
        const double stride = static_cast<double>(allSamples.size()) / static_cast<double>(kMaxClearanceSamples);
        for (int k = 0; k < kMaxClearanceSamples; ++k) {
            const size_t idx = std::min(allSamples.size() - 1, static_cast<size_t>(std::floor(k * stride)));
            thinned.push_back(allSamples[idx]);
        }
        allSamples.swap(thinned);
    }

    std::vector<bool> shapeHasCollision(shapes.size(), false);
    report.samples.reserve(allSamples.size() + 32);

    for (const detail::DfmRawSample& s : allSamples) {
        const Eigen::Vector3d pRaw = stlCtx.transform.worldToRaw(s.pos);
        Scan::ClosestPointHit closest;
        if (!stlCtx.bvh->closestPoint(pRaw, closest, std::numeric_limits<double>::infinity(), &filter)) {
            continue;
        }
        const Eigen::Vector3d qWorld = stlCtx.transform.rawToWorld(closest.position);
        const double unsignedDist = (qWorld - s.pos).norm();
        double signedDist = unsignedDist;

        // Detect penetration via per-shape exact span + edge-confirmed hollow bore depth (no hardcoded limits).
        const size_t shapeIdx = static_cast<size_t>(s.shapeIndex);
        const detail::DfmShapeMesh& mesh = shapeMeshes[shapeIdx];
        const Eigen::Vector3d inwardDir = -s.normal;
        const double rayBias = 0.05;
        const Eigen::Vector3d rayStartWorld = s.pos + rayBias * s.normal;
        Eigen::Vector3d rawO, rawD;
        if (stlCtx.transform.worldRayToRaw(rayStartWorld, inwardDir, rawO, rawD)) {
            Scan::RayHit rHit;
            if (stlCtx.bvh->raycast(rawO, rawD, rHit, &filter)) {
                const Eigen::Vector3d hitWorld = stlCtx.transform.rawToWorld(rHit.position);
                const double tStl = (hitWorld - rayStartWorld).norm() - rayBias;
                if (tStl > 1e-3 && tStl <= mesh.maxSpanMm()) {
                    const detail::DfmWallSpans spans = detail::computeDfmWallSpansMm(mesh, s.pos, inwardDir);
                    bool penetrating = false;
                    if (spans.firstExit > 0.05 && tStl <= 0.55 * spans.firstExit) {
                        penetrating = true;
                    } else if (!shapeEdgeHits[shapeIdx].empty() &&
                               spans.secondExit > spans.firstExit &&
                               tStl <= 0.55 * spans.secondExit) {
                        const double proxSq = spans.secondExit * spans.secondExit;
                        for (const Eigen::Vector3d& eh : shapeEdgeHits[shapeIdx]) {
                            if ((eh - hitWorld).squaredNorm() <= proxSq) {
                                penetrating = true;
                                break;
                            }
                        }
                    }
                    if (penetrating) {
                        signedDist = -std::max(unsignedDist, 0.01);
                    }
                }
            }
        }

        ClearanceSamplePoint sp;
        sp.worldPosition = s.pos;
        sp.worldNormal = s.normal;
        sp.clearanceMm = signedDist;
        sp.shapeIndex = s.shapeIndex;
        if (signedDist < 0.0) {
            sp.severity = ClearanceSeverity::Collision;
            ++report.collisionCount;
            shapeHasCollision[shapeIdx] = true;
        } else if (signedDist <= tightThresholdMm) {
            sp.severity = ClearanceSeverity::Tight;
            ++report.tightCount;
        } else {
            sp.severity = ClearanceSeverity::Safe;
            ++report.safeCount;
        }
        report.minClearanceMm = std::min(report.minClearanceMm, signedDist);
        report.samples.push_back(sp);
    }

    // Direct edge-hit fallback: any confirmed geometric edge crossing MUST register a collision.
    for (size_t i = 0; i < shapes.size(); ++i) {
        if (shapeHasCollision[i] || shapeEdgeHits[i].empty()) continue;
        const auto& hits = shapeEdgeHits[i];
        const size_t stride = std::max<size_t>(1, (hits.size() + 15) / 16);
        for (size_t k = 0; k < hits.size(); k += stride) {
            ClearanceSamplePoint sp;
            sp.worldPosition = hits[k];
            sp.worldNormal = Eigen::Vector3d::UnitZ();
            sp.clearanceMm = -0.05;
            sp.shapeIndex = static_cast<int>(i);
            sp.severity = ClearanceSeverity::Collision;
            ++report.collisionCount;
            report.minClearanceMm = std::min(report.minClearanceMm, sp.clearanceMm);
            report.samples.push_back(sp);
        }
    }

    if (report.samples.empty()) {
        return fail(QStringLiteral("ERR_NO_STL_IN_CROP"),
                    QStringLiteral("No visible STL triangles within active crop box."));
    }

    report.valid = true;
    report.message = (report.collisionCount > 0)
        ? QStringLiteral("COLLISION: min STL clearance %1 mm (%2 colliding, %3 tight, %4 safe).")
              .arg(report.minClearanceMm, 0, 'f', 2).arg(report.collisionCount).arg(report.tightCount).arg(report.safeCount)
        : QStringLiteral("Clear: min STL clearance +%1 mm (%2 tight, %3 safe).")
              .arg(report.minClearanceMm, 0, 'f', 2).arg(report.tightCount).arg(report.safeCount);
    return report;
}

TigClearanceReport TigTorchClearanceChecker::checkJunction(
    const TubeFrameMember& branch,
    const TubeFrameMember& header,
    const StlClearanceContext* stlCtx,
    const std::vector<TopoDS_Shape>& obstacleShapes,
    const TigTorchSpec& spec,
    const Eigen::Vector3d* junctionHint)
{
    TigClearanceReport report;
    auto fail = [&](const QString& code, const QString& msg) {
        report.valid = false;
        report.errorCode = code;
        report.message = msg;
        return report;
    };

    if (!std::isfinite(spec.cupStandoffMm) || spec.cupStandoffMm <= 0.1 ||
        !std::isfinite(spec.cupDiameterMm) || spec.cupDiameterMm <= 1.0 ||
        !std::isfinite(spec.handleLengthMm) || spec.handleLengthMm <= spec.cupStandoffMm + 5.0 ||
        !std::isfinite(spec.handleDiameterMm) || spec.handleDiameterMm <= 1.0 ||
        spec.seamSampleCount < 4) {
        return fail(QStringLiteral("ERR_INVALID_TIG_SPEC"),
                    QStringLiteral("Invalid TIG torch specification parameters."));
    }

    const double maxDist = branch.boundingRadiusMm() + header.boundingRadiusMm() + 5.0;
    const std::vector<CenterlineJunctionInfo> junctions =
        detail::findAllCenterlineJunctions(branch, header, maxDist);
    if (junctions.empty()) {
        return fail(QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"),
                    QStringLiteral("Branch and header do not intersect for TIG torch check."));
    }

    const CenterlineJunctionInfo* chosen = &junctions.front();
    if (junctionHint && junctionHint->allFinite()) {
        double bestDist = std::numeric_limits<double>::infinity();
        for (const CenterlineJunctionInfo& cand : junctions) {
            const double d = (cand.junctionPoint - *junctionHint).norm();
            if (d < bestDist) {
                bestDist = d;
                chosen = &cand;
            }
        }
    }

    const CenterlineJunctionInfo& j = *chosen;
    const detail::BranchCopeFrame frame = detail::buildBranchCopeFrame(branch, j, NotchRequest{});
    const Eigen::Vector3d hHat = (j.tangentB.norm() > 1e-9)
        ? Eigen::Vector3d(j.tangentB.normalized())
        : Eigen::Vector3d::UnitZ();
    const Eigen::Vector3d pH = j.pointOnB;
    const double rH = header.outerRadiusMm();

    const bool hasStl = (stlCtx != nullptr && stlCtx->isValid());
    const Scan::QueryFilter stlFilter = hasStl ? detail::buildDfmScanFilter(*stlCtx) : Scan::QueryFilter{};
    const std::array<double, 4> candidateBetasDeg = {55.0, 65.0, 45.0, 75.0};

    struct PrecomputedObstacle {
        detail::DfmShapeMesh mesh;
        TopoDS_Shape fallbackShape;
        Eigen::Vector3d fallbackMin = Eigen::Vector3d::Zero();
        Eigen::Vector3d fallbackMax = Eigen::Vector3d::Zero();
        bool hasMesh = false;
        bool hasFallbackBox = false;
    };
    std::vector<PrecomputedObstacle> preObstacles;
    preObstacles.reserve(obstacleShapes.size());
    for (const TopoDS_Shape& obs : obstacleShapes) {
        if (obs.IsNull()) continue;
        PrecomputedObstacle po;
        po.hasMesh = detail::extractDfmShapeMesh(obs, 0.20, po.mesh);
        if (!po.hasMesh) {
            po.fallbackShape = obs;
            try {
                Bnd_Box b;
                BRepBndLib::Add(obs, b);
                if (!b.IsVoid()) {
                    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
                    b.Get(x0, y0, z0, x1, y1, z1);
                    po.fallbackMin = Eigen::Vector3d(x0, y0, z0);
                    po.fallbackMax = Eigen::Vector3d(x1, y1, z1);
                    po.hasFallbackBox = true;
                }
            } catch (const Standard_Failure&) {}
        }
        preObstacles.push_back(std::move(po));
    }
    const double fbPad = 0.5 * std::max(spec.cupDiameterMm, spec.handleDiameterMm) + 1.0;
    auto hitsAnyPrecomputedObstacle = [&](const Eigen::Vector3d& wPos, const Eigen::Vector3d& dir) {
        Eigen::Vector3d fMin, fMax;
        bool fBoxReady = false;
        for (const PrecomputedObstacle& po : preObstacles) {
            if (po.hasMesh) {
                if (detail::tigFrustumHitsMeshObstacle(wPos, dir, spec, po.mesh)) return true;
            } else {
                if (po.hasFallbackBox) {
                    if (!fBoxReady) {
                        const Eigen::Vector3d p0 = wPos + spec.cupStandoffMm * dir;
                        const Eigen::Vector3d p1 = wPos + spec.handleLengthMm * dir;
                        fMin = p0.cwiseMin(p1).array() - fbPad;
                        fMax = p0.cwiseMax(p1).array() + fbPad;
                        fBoxReady = true;
                    }
                    if (fMax.x() < po.fallbackMin.x() || fMin.x() > po.fallbackMax.x() ||
                        fMax.y() < po.fallbackMin.y() || fMin.y() > po.fallbackMax.y() ||
                        fMax.z() < po.fallbackMin.z() || fMin.z() > po.fallbackMax.z()) {
                        continue;
                    }
                }
                if (detail::tigFrustumHitsObstacles(wPos, dir, spec, {po.fallbackShape})) return true;
            }
        }
        return false;
    };

    report.totalPoints = spec.seamSampleCount;
    report.points.reserve(static_cast<size_t>(spec.seamSampleCount));

    for (int k = 0; k < spec.seamSampleCount; ++k) {
        const double seamDeg = (360.0 * static_cast<double>(k)) / static_cast<double>(spec.seamSampleCount);
        const double phi = seamDeg * kDegToRad;
        const Eigen::Vector3d rHat = std::cos(phi) * frame.uHat + std::sin(phi) * frame.vHat;

        const double rBranchDir = branch.isBoxSection()
            ? branch.directionalHalfExtentMm(rHat) : frame.rOuter;
        const Eigen::Vector3d rayBase = frame.origin + rBranchDir * rHat;
        const Eigen::Vector3d w0 = rayBase - pH;
        const Eigen::Vector3d aPerp = frame.aHat - frame.aHat.dot(hHat) * hHat;
        const Eigen::Vector3d wPerp = w0 - w0.dot(hHat) * hHat;
        const Eigen::Vector3d nHdrDir = (aPerp.norm() > 1e-9)
            ? Eigen::Vector3d(-aPerp.normalized()) : rHat;
        const double rHdrEff = header.isBoxSection()
            ? header.directionalHalfExtentMm(nHdrDir) : rH;
        const double A = aPerp.squaredNorm();
        const double B = wPerp.dot(aPerp);
        const double C = wPerp.squaredNorm() - rHdrEff * rHdrEff;
        double sWeld = frame.sJunction - rHdrEff;
        if (A > 1e-12) {
            const double disc = B * B - A * C;
            sWeld = (disc >= 0.0) ? ((-B - std::sqrt(disc)) / A) : (-B / A);
        }
        const Eigen::Vector3d weldPos = rayBase + sWeld * frame.aHat;

        TigSeamPointResult pt;
        pt.sampleIndex = k;
        pt.seamAngleDeg = seamDeg;
        pt.weldPosition = weldPos;

        bool anyStlHit = false;
        bool anySolidHit = false;
        for (double betaDeg : candidateBetasDeg) {
            const double betaRad = betaDeg * kDegToRad;
            const Eigen::Vector3d d = (std::sin(betaRad) * rHat + std::cos(betaRad) * (-frame.aHat)).normalized();
            if (hasStl && detail::tigFrustumHitsStl(weldPos, d, spec, *stlCtx, stlFilter)) {
                anyStlHit = true;
                continue;
            }
            if (hitsAnyPrecomputedObstacle(weldPos, d)) {
                anySolidHit = true;
                continue;
            }
            pt.accessible = true;
            pt.bestBetaDeg = betaDeg;
            pt.approachDir = d;
            break;
        }

        if (pt.accessible) {
            ++report.accessibleCount;
        } else {
            ++report.blockedCount;
            pt.approachDir = (std::sin(55.0 * kDegToRad) * rHat + std::cos(55.0 * kDegToRad) * (-frame.aHat)).normalized();
            if (anyStlHit && anySolidHit) pt.blockerReason = QStringLiteral("STL scan + solid obstacle");
            else if (anyStlHit) pt.blockerReason = QStringLiteral("STL scan");
            else pt.blockerReason = QStringLiteral("Solid obstacle");
        }
        report.points.push_back(pt);
    }

    report.valid = true;
    report.allAccessible = (report.blockedCount == 0);
    report.message = report.allAccessible
        ? QStringLiteral("TIG accessible: %1/%2 seam points clear.").arg(report.accessibleCount).arg(report.totalPoints)
        : QStringLiteral("TIG BLOCKED: %1/%2 seam points inaccessible.").arg(report.blockedCount).arg(report.totalPoints);
    return report;
}

} // namespace TubeCAD::TubeCore
