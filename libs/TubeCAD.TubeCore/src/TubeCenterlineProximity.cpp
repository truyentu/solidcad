// libs/TubeCAD.TubeCore/src/TubeCenterlineProximity.cpp
#include "TubeNotchRadialMath.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore::detail {

namespace {

constexpr double kRadToDeg = 180.0 / M_PI;

Eigen::Vector3d evalPrimitivePoint(const CenterlinePrimitive& prim, double tNorm) noexcept
{
    const double t = std::clamp(tNorm, 0.0, 1.0);
    if (!prim.isArc) {
        return prim.pStart + t * (prim.pEnd - prim.pStart);
    }
    const double ang = t * prim.sweepRad;
    const Eigen::Vector3d perp = prim.arcNormal.cross(prim.startRadial);
    return prim.arcCenter + prim.radiusMm * (prim.startRadial * std::cos(ang) + perp * std::sin(ang));
}

Eigen::Vector3d evalPrimitiveTangent(const CenterlinePrimitive& prim, double tNorm) noexcept
{
    if (!prim.isArc) return prim.dir;
    const double ang = std::clamp(tNorm, 0.0, 1.0) * prim.sweepRad;
    const Eigen::Vector3d perp = prim.arcNormal.cross(prim.startRadial);
    const Eigen::Vector3d tan = -prim.startRadial * std::sin(ang) + perp * std::cos(ang);
    const double n = tan.norm();
    return (n > 1e-12) ? (tan / n) : prim.dir;
}

struct ClosestPair {
    double dist = std::numeric_limits<double>::infinity();
    double tA = 0.0;
    double tB = 0.0;
    Eigen::Vector3d ptA = Eigen::Vector3d::Zero();
    Eigen::Vector3d ptB = Eigen::Vector3d::Zero();
};

ClosestPair closestSegmentSegment(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                                  const Eigen::Vector3d& q0, const Eigen::Vector3d& q1) noexcept
{
    const Eigen::Vector3d u = p1 - p0;
    const Eigen::Vector3d v = q1 - q0;
    const Eigen::Vector3d w = p0 - q0;
    const double a = u.dot(u);
    const double b = u.dot(v);
    const double c = v.dot(v);
    const double d = u.dot(w);
    const double e = v.dot(w);
    const double denom = a * c - b * b;

    double sN = 0.0, sD = denom;
    double tN = 0.0, tD = denom;

    if (denom < 1e-12) {
        sN = 0.0; sD = 1.0; tN = e; tD = c;
    } else {
        sN = (b * e - c * d);
        tN = (a * e - b * d);
        if (sN < 0.0) { sN = 0.0; tN = e; tD = c; }
        else if (sN > sD) { sN = sD; tN = e + b; tD = c; }
    }

    if (tN < 0.0) {
        tN = 0.0;
        if (-d < 0.0) { sN = 0.0; }
        else if (-d > a) { sN = sD; }
        else { sN = -d; sD = a; }
    } else if (tN > tD) {
        tN = tD;
        if ((-d + b) < 0.0) { sN = 0.0; }
        else if ((-d + b) > a) { sN = sD; }
        else { sN = (-d + b); sD = a; }
    }

    const double sc = (std::abs(sN) < 1e-12 || std::abs(sD) < 1e-12) ? 0.0 : std::clamp(sN / sD, 0.0, 1.0);
    const double tc = (std::abs(tN) < 1e-12 || std::abs(tD) < 1e-12) ? 0.0 : std::clamp(tN / tD, 0.0, 1.0);

    ClosestPair res;
    res.tA = sc;
    res.tB = tc;
    res.ptA = p0 + sc * u;
    res.ptB = q0 + tc * v;
    res.dist = (res.ptA - res.ptB).norm();
    return res;
}

double closestParamOnSegment(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                             const Eigen::Vector3d& pt) noexcept
{
    const Eigen::Vector3d d = p1 - p0;
    const double len2 = d.squaredNorm();
    if (len2 <= 1e-12) return 0.0;
    return std::clamp((pt - p0).dot(d) / len2, 0.0, 1.0);
}

ClosestPair closestPrimitives(const CenterlinePrimitive& a, const CenterlinePrimitive& b) noexcept
{
    if (!a.isArc && !b.isArc) {
        return closestSegmentSegment(a.pStart, a.pEnd, b.pStart, b.pEnd);
    }

    auto evalPair = [&](double ta, double tb) {
        ClosestPair cp;
        cp.tA = std::clamp(ta, 0.0, 1.0);
        cp.tB = std::clamp(tb, 0.0, 1.0);
        cp.ptA = evalPrimitivePoint(a, cp.tA);
        cp.ptB = evalPrimitivePoint(b, cp.tB);
        cp.dist = (cp.ptA - cp.ptB).norm();
        return cp;
    };

    ClosestPair best;
    if (!a.isArc && b.isArc) {
        constexpr int kSteps = 64;
        for (int i = 0; i <= kSteps; ++i) {
            const double tb = static_cast<double>(i) / kSteps;
            const Eigen::Vector3d pb = evalPrimitivePoint(b, tb);
            const ClosestPair cand = evalPair(closestParamOnSegment(a.pStart, a.pEnd, pb), tb);
            if (cand.dist < best.dist) best = cand;
        }
        double lo = std::max(0.0, best.tB - 1.0 / kSteps);
        double hi = std::min(1.0, best.tB + 1.0 / kSteps);
        for (int iter = 0; iter < 32; ++iter) {
            const double m1 = lo + (hi - lo) / 3.0;
            const double m2 = hi - (hi - lo) / 3.0;
            const double d1 = evalPair(closestParamOnSegment(a.pStart, a.pEnd, evalPrimitivePoint(b, m1)), m1).dist;
            const double d2 = evalPair(closestParamOnSegment(a.pStart, a.pEnd, evalPrimitivePoint(b, m2)), m2).dist;
            if (d1 < d2) hi = m2; else lo = m1;
        }
        const double tbOpt = 0.5 * (lo + hi);
        return evalPair(closestParamOnSegment(a.pStart, a.pEnd, evalPrimitivePoint(b, tbOpt)), tbOpt);
    }

    if (a.isArc && !b.isArc) {
        ClosestPair swapped = closestPrimitives(b, a);
        std::swap(swapped.tA, swapped.tB);
        std::swap(swapped.ptA, swapped.ptB);
        return swapped;
    }

    constexpr int kGrid = 32;
    for (int i = 0; i <= kGrid; ++i) {
        const double ta = static_cast<double>(i) / kGrid;
        for (int j = 0; j <= kGrid; ++j) {
            const ClosestPair cand = evalPair(ta, static_cast<double>(j) / kGrid);
            if (cand.dist < best.dist) best = cand;
        }
    }
    double step = 1.0 / kGrid;
    for (int iter = 0; iter < 24; ++iter) {
        bool improved = false;
        for (int da = -1; da <= 1; ++da) {
            for (int db = -1; db <= 1; ++db) {
                if (da == 0 && db == 0) continue;
                const ClosestPair cand = evalPair(best.tA + da * step, best.tB + db * step);
                if (cand.dist + 1e-12 < best.dist) {
                    best = cand;
                    improved = true;
                }
            }
        }
        if (!improved) step *= 0.5;
    }
    return best;
}

} // namespace

std::vector<CenterlinePrimitive> extractCenterlinePrimitives(const TubeFrameMember& member)
{
    std::vector<CenterlinePrimitive> out;
    if (member.kind == TubeMemberKind::CutWeldMember) {
        const Eigen::Vector3d delta = member.cutWeldSpec.endPoint - member.cutWeldSpec.startPoint;
        const double len = delta.norm();
        if (len > 1e-6) {
            CenterlinePrimitive prim;
            prim.index = 0;
            prim.isArc = false;
            prim.pStart = member.cutWeldSpec.startPoint;
            prim.pEnd = member.cutWeldSpec.endPoint;
            prim.dir = delta / len;
            prim.lengthMm = len;
            out.push_back(prim);
        }
        return out;
    }

    for (const BendSegmentGeometry& seg : member.bentValidation.straightSegments) {
        if (seg.lengthMm <= 1e-4) continue;
        CenterlinePrimitive prim;
        prim.index = seg.segmentIndex;
        prim.isArc = false;
        prim.pStart = seg.pStart;
        prim.pEnd = seg.pEnd;
        prim.dir = seg.dir;
        prim.lengthMm = seg.lengthMm;
        out.push_back(prim);
    }
    for (const BendSegmentGeometry& arc : member.bentValidation.bendArcs) {
        if (arc.radiusMm <= 1e-4 || arc.angleDeg <= 1e-4) continue;
        CenterlinePrimitive prim;
        prim.index = arc.segmentIndex;
        prim.isArc = true;
        prim.pStart = arc.pTangentIn;
        prim.pEnd = arc.pTangentOut;
        prim.arcCenter = arc.arcCenter;
        prim.arcNormal = arc.arcNormal;
        prim.radiusMm = arc.radiusMm;
        prim.sweepRad = arc.angleDeg * (M_PI / 180.0);
        prim.lengthMm = arc.lengthMm;
        const Eigen::Vector3d r0 = arc.pTangentIn - arc.arcCenter;
        prim.startRadial = (r0.norm() > 1e-9) ? r0.normalized() : Eigen::Vector3d::UnitX();
        prim.dir = prim.arcNormal.cross(prim.startRadial).normalized();
        out.push_back(prim);
    }
    return out;
}

double distancePointToHeaderCenterline(
    const Eigen::Vector3d& pt,
    const TubeFrameMember& header,
    double headerExtensionMm) noexcept
{
    if (header.kind == TubeMemberKind::CutWeldMember) {
        const Eigen::Vector3d delta = header.cutWeldSpec.endPoint - header.cutWeldSpec.startPoint;
        const double len = delta.norm();
        if (len <= 1e-9) return std::numeric_limits<double>::infinity();
        const Eigen::Vector3d axis = delta / len;
        const Eigen::Vector3d rel = pt - header.cutWeldSpec.startPoint;
        const double proj = std::clamp(rel.dot(axis), -headerExtensionMm, len + headerExtensionMm);
        return (rel - proj * axis).norm();
    }

    const std::vector<CenterlinePrimitive> prims = extractCenterlinePrimitives(header);
    int firstStraightIdx = std::numeric_limits<int>::max();
    int lastStraightIdx = std::numeric_limits<int>::min();
    for (const CenterlinePrimitive& prim : prims) {
        if (!prim.isArc) {
            firstStraightIdx = std::min(firstStraightIdx, prim.index);
            lastStraightIdx = std::max(lastStraightIdx, prim.index);
        }
    }
    const double ext = std::max(0.0, std::isfinite(headerExtensionMm) ? headerExtensionMm : 0.0);
    double best = std::numeric_limits<double>::infinity();
    for (const CenterlinePrimitive& prim : prims) {
        if (!prim.isArc) {
            Eigen::Vector3d pA = prim.pStart;
            Eigen::Vector3d pB = prim.pEnd;
            if (prim.index == firstStraightIdx && ext > 0.0) {
                pA -= ext * prim.dir;
            }
            if (prim.index == lastStraightIdx && ext > 0.0) {
                pB += ext * prim.dir;
            }
            const double t = closestParamOnSegment(pA, pB, pt);
            best = std::min(best, (pt - (pA + t * (pB - pA))).norm());
        } else {
            const Eigen::Vector3d rel = pt - prim.arcCenter;
            const Eigen::Vector3d inPlane = rel - rel.dot(prim.arcNormal) * prim.arcNormal;
            const double inNorm = inPlane.norm();
            if (inNorm > 1e-9) {
                const Eigen::Vector3d dir = inPlane / inNorm;
                const Eigen::Vector3d perp = prim.arcNormal.cross(prim.startRadial);
                double ang = std::atan2(dir.dot(perp), dir.dot(prim.startRadial));
                if (ang < 0.0) ang += 2.0 * M_PI;
                const double t = std::clamp(ang / std::max(1e-9, prim.sweepRad), 0.0, 1.0);
                best = std::min(best, (pt - evalPrimitivePoint(prim, t)).norm());
            }
            best = std::min(best, (pt - prim.pStart).norm());
            best = std::min(best, (pt - prim.pEnd).norm());
        }
    }
    return best;
}

bool memberHasFreeEndNear(
    const TubeFrameMember& member,
    const Eigen::Vector3d& junctionPoint,
    double radiusMultiplier)
{
    const double threshold = radiusMultiplier * member.outerRadiusMm();
    if (member.kind == TubeMemberKind::CutWeldMember) {
        const double d0 = (junctionPoint - member.cutWeldSpec.startPoint).norm();
        const double d1 = (junctionPoint - member.cutWeldSpec.endPoint).norm();
        return d0 <= threshold || d1 <= threshold;
    }
    if (member.bentSpec.piPoints.size() < 2) return false;
    const double d0 = (junctionPoint - member.bentSpec.piPoints.front()).norm();
    const double d1 = (junctionPoint - member.bentSpec.piPoints.back()).norm();
    return d0 <= threshold || d1 <= threshold;
}

std::vector<CenterlineJunctionInfo> findAllCenterlineJunctions(
    const TubeFrameMember& memberA,
    const TubeFrameMember& memberB,
    double maxDistanceMm)
{
    std::vector<CenterlineJunctionInfo> rawHits;
    const auto primsA = extractCenterlinePrimitives(memberA);
    const auto primsB = extractCenterlinePrimitives(memberB);

    for (const CenterlinePrimitive& pa : primsA) {
        for (const CenterlinePrimitive& pb : primsB) {
            const ClosestPair cp = closestPrimitives(pa, pb);
            if (cp.dist <= maxDistanceMm) {
                CenterlineJunctionInfo info;
                info.distanceMm = cp.dist;
                info.pointOnA = cp.ptA;
                info.pointOnB = cp.ptB;
                info.junctionPoint = 0.5 * (cp.ptA + cp.ptB);
                info.segIndexA = pa.index;
                info.segAIsArc = pa.isArc;
                info.segIndexB = pb.index;
                info.segBIsArc = pb.isArc;
                info.tangentA = evalPrimitiveTangent(pa, cp.tA);
                info.tangentB = evalPrimitiveTangent(pb, cp.tB);
                const double absDot = std::clamp(std::abs(info.tangentA.dot(info.tangentB)), 0.0, 1.0);
                info.intersectionAngleDeg = std::acos(absDot) * kRadToDeg;
                rawHits.push_back(info);
            }
        }
    }

    std::sort(rawHits.begin(), rawHits.end(),
        [](const CenterlineJunctionInfo& x, const CenterlineJunctionInfo& y) {
            return x.distanceMm < y.distanceMm;
        });

    const double clusterRadius = std::max(10.0, 1.5 * std::max(memberA.outerRadiusMm(), memberB.outerRadiusMm()));
    std::vector<CenterlineJunctionInfo> clustered;
    for (const CenterlineJunctionInfo& hit : rawHits) {
        bool duplicate = false;
        for (const CenterlineJunctionInfo& kept : clustered) {
            if ((hit.junctionPoint - kept.junctionPoint).norm() <= clusterRadius) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) clustered.push_back(hit);
    }
    return clustered;
}

BranchCopeFrame buildBranchCopeFrame(
    const TubeFrameMember& branch,
    const CenterlineJunctionInfo& junction,
    const NotchRequest& request)
{
    BranchCopeFrame frame;
    frame.rOuter = branch.outerRadiusMm();
    frame.rInner = branch.innerRadiusMm();

    Eigen::Vector3d segStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d segEnd = Eigen::Vector3d::UnitX();
    if (branch.kind == TubeMemberKind::CutWeldMember) {
        segStart = branch.cutWeldSpec.startPoint;
        segEnd = branch.cutWeldSpec.endPoint;
    } else {
        const auto& straights = branch.bentValidation.straightSegments;
        bool found = false;
        for (const BendSegmentGeometry& seg : straights) {
            if (!junction.segAIsArc && seg.segmentIndex == junction.segIndexA && seg.lengthMm > 1e-4) {
                segStart = seg.pStart;
                segEnd = seg.pEnd;
                found = true;
                break;
            }
        }
        if (!found && !straights.empty()) {
            double bestDist = std::numeric_limits<double>::infinity();
            for (const BendSegmentGeometry& seg : straights) {
                if (seg.lengthMm <= 1e-4) continue;
                const double t = closestParamOnSegment(seg.pStart, seg.pEnd, junction.pointOnA);
                const double d = (junction.pointOnA - (seg.pStart + t * (seg.pEnd - seg.pStart))).norm();
                if (d < bestDist) {
                    bestDist = d;
                    segStart = seg.pStart;
                    segEnd = seg.pEnd;
                }
            }
        }
    }

    const Eigen::Vector3d segDelta = segEnd - segStart;
    const double segLen = std::max(1e-6, segDelta.norm());
    const Eigen::Vector3d segDir = segDelta / segLen;
    const double sJ = (junction.pointOnA - segStart).dot(segDir);

    bool keepStartSide = (sJ >= 0.5 * segLen);
    if (request.hasPickPoint) {
        const double sPick = (request.pickPoint - segStart).dot(segDir);
        if (std::abs(sPick - sJ) > 1e-3) keepStartSide = (sPick < sJ);
    }
    if (request.flipKeepSide) keepStartSide = !keepStartSide;

    if (keepStartSide) {
        frame.origin = segStart;
        frame.endPt = segEnd;
        frame.aHat = segDir;
        frame.sJunction = sJ;
    } else {
        frame.origin = segEnd;
        frame.endPt = segStart;
        frame.aHat = -segDir;
        frame.sJunction = segLen - sJ;
    }
    frame.segLengthMm = segLen;
    frame.junctionPoint = junction.junctionPoint;
    frame.intersectionAngleRad = std::clamp(junction.intersectionAngleDeg * (M_PI / 180.0), 0.1, 0.5 * M_PI);

    Eigen::Vector3d uCand = junction.tangentB - junction.tangentB.dot(frame.aHat) * frame.aHat;
    if (uCand.norm() < 1e-6) {
        const Eigen::Vector3d fallback = (std::abs(frame.aHat.z()) < 0.9)
            ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX();
        uCand = fallback - fallback.dot(frame.aHat) * frame.aHat;
    }
    frame.uHat = uCand.normalized();
    frame.vHat = frame.aHat.cross(frame.uHat).normalized();
    return frame;
}

} // namespace TubeCAD::TubeCore::detail
