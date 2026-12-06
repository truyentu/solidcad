// libs/TubeCAD.TubeCore/src/TubeNotchRadialMath.cpp
#include "TubeNotchRadialMath.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRep_Tool.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <GeomFill.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_Surface.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_HArray1OfReal.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore::detail {

namespace {

constexpr int kRadialSampleCount = 128;

gp_Pnt toOcctPnt(const Eigen::Vector3d& v) noexcept
{
    return gp_Pnt(v.x(), v.y(), v.z());
}

Eigen::Vector3d toEigen(const gp_Pnt& p) noexcept
{
    return Eigen::Vector3d(p.X(), p.Y(), p.Z());
}

bool intersectRayFiniteCylinder(
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayDir,
    double sMin,
    const Eigen::Vector3d& cylStart,
    const Eigen::Vector3d& cylAxis,
    double cylLen,
    double cylRadius,
    double& outS) noexcept
{
    const Eigen::Vector3d w = rayOrigin - cylStart;
    const double dDotH = rayDir.dot(cylAxis);
    const double wDotH = w.dot(cylAxis);
    const Eigen::Vector3d dPerp = rayDir - dDotH * cylAxis;
    const Eigen::Vector3d wPerp = w - wDotH * cylAxis;

    double bestS = std::numeric_limits<double>::infinity();
    const double A = dPerp.squaredNorm();
    const double B = wPerp.dot(dPerp);
    const double C = wPerp.squaredNorm() - cylRadius * cylRadius;

    if (A > 1e-12) {
        const double disc = B * B - A * C;
        if (disc >= -1e-12) {
            const double root = std::sqrt(std::max(0.0, disc));
            const double roots[2] = {(-B - root) / A, (-B + root) / A};
            for (double s : roots) {
                if (s < sMin) continue;
                const double z = wDotH + s * dDotH;
                if (z >= -1e-6 && z <= cylLen + 1e-6) {
                    bestS = std::min(bestS, s);
                }
            }
        }
    }

    if (std::abs(dDotH) > 1e-12) {
        const double capZs[2] = {0.0, cylLen};
        for (double capZ : capZs) {
            const double s = (capZ - wDotH) / dDotH;
            if (s < sMin) continue;
            const Eigen::Vector3d pPerp = wPerp + s * dPerp;
            if (pPerp.squaredNorm() <= cylRadius * cylRadius + 1e-6) {
                bestS = std::min(bestS, s);
            }
        }
    }

    if (std::isfinite(bestS)) {
        outS = bestS;
        return true;
    }
    return false;
}

Handle(Geom_BSplineCurve) fitPeriodicRingCurve(
    const BranchCopeFrame& frame,
    const std::vector<double>& sValues,
    double radiusMm)
{
    const int n = static_cast<int>(sValues.size());
    Handle(TColgp_HArray1OfPnt) pts = new TColgp_HArray1OfPnt(1, n);
    Handle(TColStd_HArray1OfReal) params = new TColStd_HArray1OfReal(1, n + 1);
    const double dPhi = (2.0 * M_PI) / static_cast<double>(n);

    for (int k = 0; k < n; ++k) {
        const double phi = static_cast<double>(k) * dPhi;
        const Eigen::Vector3d rVec = std::cos(phi) * frame.uHat + std::sin(phi) * frame.vHat;
        const Eigen::Vector3d pt =
            frame.origin + sValues[static_cast<std::size_t>(k)] * frame.aHat + radiusMm * rVec;
        pts->SetValue(k + 1, toOcctPnt(pt));
        params->SetValue(k + 1, phi);
    }
    params->SetValue(n + 1, 2.0 * M_PI);

    GeomAPI_Interpolate interp(pts, params, Standard_True, 1e-6);
    interp.Perform();
    return interp.IsDone() ? interp.Curve() : Handle(Geom_BSplineCurve)();
}

Handle(Geom_BSplineCurve) fitPartialSectorArcCurve(
    const BranchCopeFrame& frame, const std::vector<double>& sValues,
    int baseIdx, int stepA, int stepB, double radiusMm)
{
    const int n = static_cast<int>(sValues.size());
    const int span = stepB - stepA;
    const double dPhi = (2.0 * M_PI) / static_cast<double>(n);
    const int nPts = (span < 3) ? (span * 2 + 3) : (span + 1);
    Handle(TColgp_HArray1OfPnt) pts = new TColgp_HArray1OfPnt(1, nPts);
    Handle(TColStd_HArray1OfReal) params = new TColStd_HArray1OfReal(1, nPts);
    for (int m = 0; m < nPts; ++m) {
        const double fStep = static_cast<double>(stepA) +
                             (static_cast<double>(span) * static_cast<double>(m)) / static_cast<double>(nPts - 1);
        const int kFloor = static_cast<int>(std::floor(fStep));
        const double alpha = fStep - static_cast<double>(kFloor);
        const int i0 = (baseIdx + kFloor) % n, i1 = (baseIdx + kFloor + 1) % n;
        const double phi = (static_cast<double>(baseIdx) + fStep) * dPhi;
        const Eigen::Vector3d rVec = std::cos(phi) * frame.uHat + std::sin(phi) * frame.vHat;
        const double sVal = (alpha <= 1e-12)
            ? sValues[static_cast<std::size_t>(i0)]
            : ((1.0 - alpha) * sValues[static_cast<std::size_t>(i0)] + alpha * sValues[static_cast<std::size_t>(i1)]);
        pts->SetValue(m + 1, toOcctPnt(frame.origin + sVal * frame.aHat + radiusMm * rVec));
        params->SetValue(m + 1, (static_cast<double>(span) * dPhi * static_cast<double>(m)) / static_cast<double>(nPts - 1));
    }
    GeomAPI_Interpolate interp(pts, params, Standard_False, 1e-6);
    interp.Perform();
    return interp.IsDone() ? interp.Curve() : Handle(Geom_BSplineCurve)();
}

} // namespace

RadialCutterBuildResult buildRadialLaserCutFace(
    const BranchCopeFrame& frame,
    const TubeFrameMember& header,
    const TopoDS_Shape& extendedHeaderCutter,
    double cutterRadiusMm,
    double headerExtensionMm)
{
    RadialCutterBuildResult res;
    const bool useAnalytic = (header.kind == TubeMemberKind::CutWeldMember);

    Eigen::Vector3d cylStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d cylAxis = Eigen::Vector3d::UnitZ();
    double cylLen = 0.0;
    if (useAnalytic) {
        const Eigen::Vector3d delta = header.cutWeldSpec.endPoint - header.cutWeldSpec.startPoint;
        const double baseLen = delta.norm();
        cylAxis = delta / std::max(1e-9, baseLen);
        cylStart = header.cutWeldSpec.startPoint - headerExtensionMm * cylAxis;
        cylLen = baseLen + 2.0 * headerExtensionMm;
    }

    IntCurvesFace_ShapeIntersector shapeIntersector;
    if (!useAnalytic) {
        try {
            shapeIntersector.Load(extendedHeaderCutter, 1e-6);
        } catch (const Standard_Failure& ex) {
            res.error = QStringLiteral("Failed to load header cutter intersector: %1").arg(ex.GetMessageString());
            return res;
        }
    }

    const double sinAlpha = std::max(0.10, std::sin(frame.intersectionAngleRad));
    const double localHalfSpan = (cutterRadiusMm + frame.rOuter) / sinAlpha + 10.0;
    const double sRayStart = frame.sJunction - localHalfSpan;
    const double sRayMax = frame.sJunction + localHalfSpan;
    const double maxHitDistFromJunction = localHalfSpan + 20.0;
    const std::array<double, 5> wallRadii = {
        frame.rInner,
        frame.rInner + 0.25 * (frame.rOuter - frame.rInner),
        frame.rInner + 0.50 * (frame.rOuter - frame.rInner),
        frame.rInner + 0.75 * (frame.rOuter - frame.rInner),
        frame.rOuter
    };

    auto evalSafeSAtAngle = [&](double phi, bool& outHit) -> double {
        const Eigen::Vector3d rVec = std::cos(phi) * frame.uHat + std::sin(phi) * frame.vHat;
        double bestS = std::numeric_limits<double>::infinity();
        for (double rho : wallRadii) {
            const Eigen::Vector3d rayBase = frame.origin + rho * rVec;
            double hitS = 0.0;
            if (useAnalytic) {
                if (intersectRayFiniteCylinder(rayBase, frame.aHat, sRayStart, cylStart, cylAxis, cylLen, cutterRadiusMm, hitS)) {
                    bestS = std::min(bestS, hitS);
                }
            } else {
                try {
                    const Eigen::Vector3d p0 = rayBase + sRayStart * frame.aHat;
                    const gp_Lin ray(toOcctPnt(p0), gp_Dir(frame.aHat.x(), frame.aHat.y(), frame.aHat.z()));
                    shapeIntersector.Perform(ray, 0.0, sRayMax - sRayStart);
                    if (shapeIntersector.IsDone() && shapeIntersector.NbPnt() > 0) {
                        double wMinIn = std::numeric_limits<double>::infinity();
                        for (int p = 1; p <= shapeIntersector.NbPnt(); ++p) {
                            const double w = shapeIntersector.WParameter(p);
                            if (w < 0.0) continue;
                            // Reject exit faces (IntCurveSurface_Out) & distant U-bend legs!
                            if (shapeIntersector.Transition(p) == IntCurveSurface_Out) continue;
                            const Eigen::Vector3d hitPt = toEigen(shapeIntersector.Pnt(p));
                            if ((hitPt - frame.junctionPoint).norm() > maxHitDistFromJunction) continue;
                            wMinIn = std::min(wMinIn, w);
                        }
                        if (std::isfinite(wMinIn)) bestS = std::min(bestS, sRayStart + wMinIn);
                    }
                } catch (const Standard_Failure&) {
                    continue;
                }
            }
        }
        outHit = std::isfinite(bestS);
        return outHit ? bestS : std::numeric_limits<double>::quiet_NaN();
    };

    const double dPhi = (2.0 * M_PI) / static_cast<double>(kRadialSampleCount);
    std::vector<double> sExact(static_cast<std::size_t>(kRadialSampleCount), 0.0);
    std::vector<bool> hitMask(static_cast<std::size_t>(kRadialSampleCount), false);
    int hitCount = 0;
    double maxHitS = -std::numeric_limits<double>::infinity();
    for (int k = 0; k < kRadialSampleCount; ++k) {
        bool hit = false;
        const double val = evalSafeSAtAngle(static_cast<double>(k) * dPhi, hit);
        if (hit && std::isfinite(val)) {
            hitMask[static_cast<std::size_t>(k)] = true;
            sExact[static_cast<std::size_t>(k)] = val;
            maxHitS = std::max(maxHitS, val);
            ++hitCount;
        }
    }

    if (hitCount == 0) {
        res.error = QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT");
        return res;
    }

    if (hitCount < kRadialSampleCount) {
        // Partial overlap (branch wider than header or offset branch): smoothly cosine-blend
        // across missing angular gaps up to sCap inside [0, segLengthMm] to sever tube cleanly.
        const double sCap = std::min(maxHitS, frame.segLengthMm - 0.5);
        for (int k = 0; k < kRadialSampleCount; ++k) {
            const std::size_t idx = static_cast<std::size_t>(k);
            if (hitMask[idx]) sExact[idx] = std::min(sExact[idx], sCap);
        }
        int startHit = 0;
        while (startHit < kRadialSampleCount && !hitMask[static_cast<std::size_t>(startHit)]) {
            ++startHit;
        }
        int offset = 0;
        while (offset < kRadialSampleCount) {
            const int idx = (startHit + offset) % kRadialSampleCount;
            if (hitMask[static_cast<std::size_t>(idx)]) {
                ++offset;
                continue;
            }
            const int kLeft = (idx + kRadialSampleCount - 1) % kRadialSampleCount;
            int gapLen = 0;
            while (offset + gapLen < kRadialSampleCount &&
                   !hitMask[static_cast<std::size_t>((startHit + offset + gapLen) % kRadialSampleCount)]) {
                ++gapLen;
            }
            const int kRight = (startHit + offset + gapLen) % kRadialSampleCount;
            const double sLeft = sExact[static_cast<std::size_t>(kLeft)];
            const double sRight = sExact[static_cast<std::size_t>(kRight)];
            for (int m = 1; m <= gapLen; ++m) {
                const double t = static_cast<double>(m) / static_cast<double>(gapLen + 1);
                const double w = 0.5 * (1.0 - std::cos(M_PI * t));
                const double sBase = (1.0 - w) * sLeft + w * sRight;
                const double bump = 0.5 * (1.0 - std::cos(2.0 * M_PI * t));
                const double sBlend = sBase + bump * std::max(0.0, sCap - sBase);
                const int gIdx = (startHit + offset + m - 1) % kRadialSampleCount;
                sExact[static_cast<std::size_t>(gIdx)] = std::min(sCap, sBlend);
            }
            offset += gapLen;
        }
    }

    std::vector<double> sKnots = sExact;
    const double rIn = std::max(0.5, frame.rInner - 2.0);
    const double rOut = frame.rOuter + 5.0;

    try {
        for (int pass = 0; pass < 3; ++pass) {
            const Handle(Geom_BSplineCurve) probe = fitPeriodicRingCurve(frame, sKnots, rIn);
            if (probe.IsNull()) {
                res.error = QStringLiteral("Periodic radial laser spline interpolation failed.");
                return res;
            }
            std::vector<double> deltas(sKnots.size(), 0.0);
            for (int k = 0; k < kRadialSampleCount; ++k) {
                const double uMid = (static_cast<double>(k) + 0.5) * dPhi;
                bool hit = false;
                const double targetS = evalSafeSAtAngle(uMid, hit);
                if (!hit || !std::isfinite(targetS)) continue;
                const double splineS = (toEigen(probe->Value(uMid)) - frame.origin).dot(frame.aHat);
                const double overshoot = splineS - targetS;
                if (overshoot > 0.0) {
                    const double adj = 0.75 * overshoot;
                    const std::size_t k0 = static_cast<std::size_t>(k);
                    const std::size_t k1 = static_cast<std::size_t>((k + 1) % kRadialSampleCount);
                    deltas[k0] = std::max(deltas[k0], adj);
                    deltas[k1] = std::max(deltas[k1], adj);
                }
            }
            for (std::size_t k = 0; k < sKnots.size(); ++k) sKnots[k] -= deltas[k];
        }

        const Handle(Geom_BSplineCurve) checkCurve = fitPeriodicRingCurve(frame, sKnots, rIn);
        if (checkCurve.IsNull()) {
            res.error = QStringLiteral("Final periodic radial laser spline check failed.");
            return res;
        }
        double maxOvershoot = 0.0;
        auto checkAngleOvershoot = [&](double u) {
            bool hit = false;
            const double targetS = evalSafeSAtAngle(u, hit);
            if (!hit || !std::isfinite(targetS)) return;
            const double splineS = (toEigen(checkCurve->Value(u)) - frame.origin).dot(frame.aHat);
            const double overshoot = splineS - targetS;
            if (overshoot <= 0.0) return;
            // Only shift globally for genuine interior header penetration (never grazing miss noise).
            const Eigen::Vector3d rVec = std::cos(u) * frame.uHat + std::sin(u) * frame.vHat;
            double minDistHeader = std::numeric_limits<double>::infinity();
            for (double rho : wallRadii) {
                const Eigen::Vector3d pChk = frame.origin + splineS * frame.aHat + rho * rVec;
                minDistHeader = std::min(minDistHeader, distancePointToHeaderCenterline(pChk, header, headerExtensionMm));
            }
            if (minDistHeader < cutterRadiusMm - 1e-6) {
                maxOvershoot = std::max(maxOvershoot, overshoot);
            }
        };
        const int denseChecks = useAnalytic ? 512 : 256;
        for (int j = 0; j < denseChecks; ++j) {
            checkAngleOvershoot((2.0 * M_PI * static_cast<double>(j)) / static_cast<double>(denseChecks));
        }
        if (hitCount < kRadialSampleCount) {
            // Refine right around hit/miss grazing singularities where ds/dphi is steepest.
            for (int k = 0; k < kRadialSampleCount; ++k) {
                const int kNext = (k + 1) % kRadialSampleCount;
                if (hitMask[static_cast<std::size_t>(k)] == hitMask[static_cast<std::size_t>(kNext)]) continue;
                for (int sub = 1; sub < 16; ++sub) {
                    const double u = (static_cast<double>(k) + static_cast<double>(sub) / 16.0) * dPhi;
                    checkAngleOvershoot(u);
                }
            }
        }
        const double minKnotS = *std::min_element(sKnots.begin(), sKnots.end());
        const double maxSafeShift = std::max(0.0, minKnotS - 0.5);
        const double safetyMargin = (hitCount < kRadialSampleCount) ? 5e-3 : 1e-3;
        const double uniformShift = std::min(maxOvershoot + safetyMargin, maxSafeShift);
        for (double& sVal : sKnots) sVal -= uniformShift;

        BRepBuilderAPI_Sewing sewer(1e-6);
        auto addRuledSectorFace = [&](const Handle(Geom_Curve)& segIn, const Handle(Geom_Curve)& segOut) -> bool {
            if (segIn.IsNull() || segOut.IsNull()) return false;
            const Handle(Geom_Surface) sectorSurf = GeomFill::Surface(segIn, segOut);
            if (sectorSurf.IsNull()) return false;
            BRepBuilderAPI_MakeFace makeFace(sectorSurf, 1e-6);
            if (!makeFace.IsDone() || makeFace.Face().IsNull()) return false;
            sewer.Add(makeFace.Face());
            return true;
        };

        if (hitCount == kRadialSampleCount) {
            const Handle(Geom_BSplineCurve) cIn = fitPeriodicRingCurve(frame, sKnots, rIn);
            const Handle(Geom_BSplineCurve) cOut = fitPeriodicRingCurve(frame, sKnots, rOut);
            if (cIn.IsNull() || cOut.IsNull()) {
                res.error = QStringLiteral("Failed to build inner/outer periodic splines for radial cutter.");
                return res;
            }
            constexpr int kSectorCount = 8;
            const double sectorStep = (2.0 * M_PI) / static_cast<double>(kSectorCount);
            for (int q = 0; q < kSectorCount; ++q) {
                const double u0 = static_cast<double>(q) * sectorStep;
                const double u1 = static_cast<double>(q + 1) * sectorStep;
                if (!addRuledSectorFace(new Geom_TrimmedCurve(cIn, u0, u1), new Geom_TrimmedCurve(cOut, u0, u1))) {
                    res.error = QStringLiteral("GeomFill::Surface failed on radial laser sector.");
                    return res;
                }
            }
        } else {
            // Partial overlap: fit one C2 curve per smooth hit/miss run, then slice into palindromic <=4-step
            // Geom_TrimmedCurve sub-arcs so cylinder pcurves stay <=95 poles with 0 Gibbs ringing.
            int baseIdx = 0;
            while (baseIdx < kRadialSampleCount &&
                   hitMask[static_cast<std::size_t>((baseIdx + kRadialSampleCount - 1) % kRadialSampleCount)] ==
                       hitMask[static_cast<std::size_t>(baseIdx)]) ++baseIdx;
            for (int cur = 0; cur < kRadialSampleCount;) {
                const bool curHit = hitMask[static_cast<std::size_t>((baseIdx + cur) % kRadialSampleCount)];
                int runEnd = cur;
                while (runEnd + 1 < kRadialSampleCount &&
                       hitMask[static_cast<std::size_t>((baseIdx + runEnd + 1) % kRadialSampleCount)] == curHit) ++runEnd;
                const int span = runEnd - cur;
                if (span > 0) {
                    const Handle(Geom_BSplineCurve) sIn = fitPartialSectorArcCurve(frame, sKnots, baseIdx, cur, runEnd, rIn);
                    const Handle(Geom_BSplineCurve) sOut = fitPartialSectorArcCurve(frame, sKnots, baseIdx, cur, runEnd, rOut);
                    int subN = std::max(1, (span + 1) / 2);
                    if ((span & 1) != 0 && (subN & 1) == 0) ++subN;
                    auto splitPos = [&](int q) {
                        return (2 * q <= subN) ? ((q * span) / subN) : (span - (((subN - q) * span) / subN));
                    };
                    for (int q = 0; q < subN; ++q) {
                        const double u0 = static_cast<double>(splitPos(q)) * dPhi;
                        const double u1 = static_cast<double>(splitPos(q + 1)) * dPhi;
                        if (sIn.IsNull() || sOut.IsNull() ||
                            !addRuledSectorFace(new Geom_TrimmedCurve(sIn, u0, u1), new Geom_TrimmedCurve(sOut, u0, u1))) {
                            res.error = QStringLiteral("GeomFill::Surface failed on partial radial laser sector.");
                            return res;
                        }
                    }
                }
                if (!addRuledSectorFace(fitPartialSectorArcCurve(frame, sKnots, baseIdx, runEnd, runEnd + 1, rIn),
                                        fitPartialSectorArcCurve(frame, sKnots, baseIdx, runEnd, runEnd + 1, rOut))) {
                    res.error = QStringLiteral("GeomFill::Surface failed on grazing transition collar.");
                    return res;
                }
                cur = runEnd + 1;
            }
        }
        sewer.Perform();
        const TopoDS_Shape sewnCutter = sewer.SewedShape();
        if (sewnCutter.IsNull()) {
            res.error = QStringLiteral("BRepBuilderAPI_Sewing failed on radial laser sectors.");
            return res;
        }
        double maxErr = 0.0, minS = std::numeric_limits<double>::infinity(), maxS = -minS;
        for (int k = 0; k < kRadialSampleCount; ++k) {
            const std::size_t idx = static_cast<std::size_t>(k);
            maxErr = std::max(maxErr, std::abs(sKnots[idx] - sExact[idx]));
            minS = std::min(minS, sKnots[idx]);
            maxS = std::max(maxS, sKnots[idx]);
        }
        res.ok = true;
        res.cutFace = sewnCutter;
        res.safeAxialSamples = std::move(sExact);
        res.minSafeS = minS;
        res.maxSafeS = maxS;
        res.maxSplineErrorMm = maxErr;
        return res;
    } catch (const Standard_Failure& ex) {
        res.error = QStringLiteral("OCCT radial cutter exception: %1").arg(ex.GetMessageString());
        return res;
    }
}

NotchVerificationMetrics measureNotchAccuracy(
    const TopoDS_Shape& notchedBranch, const BranchCopeFrame& frame,
    const TubeFrameMember& header, const TopoDS_Shape& /*extendedHeaderCutter*/,
    double cutterRadiusMm, double headerExtensionMm,
    LaserWallMode wallMode, const std::vector<double>& exactSafeS)
{
    NotchVerificationMetrics metrics;
    if (notchedBranch.IsNull()) return metrics;
    const double minCutS = exactSafeS.empty()
        ? (frame.sJunction - 2.0 * (cutterRadiusMm + frame.rOuter) - 10.0)
        : (*std::min_element(exactSafeS.begin(), exactSafeS.end()) - 5.0);
    const int nSamples = static_cast<int>(exactSafeS.size());
    const double dPhi = (nSamples > 0) ? (2.0 * M_PI / static_cast<double>(nSamples)) : 1.0;

    auto evalExactS = [&](double phi) -> double {
        if (nSamples == 0) return frame.sJunction;
        double wrapped = std::fmod(phi, 2.0 * M_PI);
        if (wrapped < 0.0) wrapped += 2.0 * M_PI;
        const double fIdx = wrapped / dPhi;
        const int i0 = static_cast<int>(std::floor(fIdx)) % nSamples;
        const int i1 = (i0 + 1) % nSamples;
        const double alpha = fIdx - std::floor(fIdx);
        return (1.0 - alpha) * exactSafeS[static_cast<std::size_t>(i0)] +
               alpha * exactSafeS[static_cast<std::size_t>(i1)];
    };

    try {
        for (TopExp_Explorer eExp(notchedBranch, TopAbs_EDGE); eExp.More(); eExp.Next()) {
            const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
            if (BRep_Tool::Degenerated(edge)) continue;

            BRepAdaptor_Curve curve(edge);
            const double first = curve.FirstParameter();
            const double last = curve.LastParameter();
            if (!std::isfinite(first) || !std::isfinite(last) || std::abs(last - first) <= 1e-9) continue;

            gp_Pnt pMid;
            gp_Vec d1;
            curve.D1(0.5 * (first + last), pMid, d1);
            if (d1.Magnitude() > 1e-9) {
                const Eigen::Vector3d tanVec(d1.X(), d1.Y(), d1.Z());
                if (std::abs(tanVec.normalized().dot(frame.aHat)) > 0.995) continue;
            }

            constexpr int kEdgeSteps = 24;
            for (int step = 0; step <= kEdgeSteps; ++step) {
                const double u = first + (last - first) * (static_cast<double>(step) / kEdgeSteps);
                const Eigen::Vector3d p = toEigen(curve.Value(u));
                const Eigen::Vector3d rel = p - frame.origin;
                const double s = rel.dot(frame.aHat);
                if (s < std::max(0.5, minCutS)) continue;

                const Eigen::Vector3d radialVec = rel - s * frame.aHat;
                const double rBranch = radialVec.norm();

                if (std::abs(rBranch - frame.rInner) < 0.08) {
                    const double dHeader = distancePointToHeaderCenterline(p, header, headerExtensionMm);
                    metrics.maxInnerPenetrationMm =
                        std::max(metrics.maxInnerPenetrationMm, std::max(0.0, cutterRadiusMm - dHeader));
                }

                if (wallMode == LaserWallMode::InnerDiameter && nSamples > 0 &&
                    (std::abs(rBranch - frame.rInner) < 0.08 || std::abs(rBranch - frame.rOuter) < 0.08)) {
                    const double phi = std::atan2(radialVec.dot(frame.vHat), radialVec.dot(frame.uHat));
                    const double sRef = evalExactS(phi);
                    metrics.maxFitErrorMm = std::max(metrics.maxFitErrorMm, std::abs(s - sRef));
                }
            }
        }
    } catch (const Standard_Failure&) {
        return metrics;
    }

    return metrics;
}

} // namespace TubeCAD::TubeCore::detail
