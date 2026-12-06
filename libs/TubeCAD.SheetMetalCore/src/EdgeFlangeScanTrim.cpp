// libs/TubeCAD.SheetMetalCore/src/EdgeFlangeScanTrim.cpp
// Layer 2 Edge Flange Up-to-STL BVH ray-grid sampler + Weld Gap trim (GB-SM-13, ZERO VTK/QtGui).
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

bool EdgeFlangeBuilder::sampleStlEdgeProfile(const Geometry::Plane& basePlane,
                                             const Geometry::Point3& edgeStartWorld,
                                             const Geometry::Point3& edgeEndWorld,
                                             const Geometry::Vector3& flangeDirWorld,
                                             const Geometry::Vector3& thicknessNormalWorld,
                                             double thicknessMm,
                                             double weldGapMm,
                                             double bendOffsetAlongDirMm,
                                             const EdgeFlangeScanTarget& target,
                                             std::vector<double>& outHeightsAlongDirMm,
                                             double& outMinClearanceMm,
                                             double& outMaxClearanceMm,
                                             QString* errorOut) {
    (void)basePlane;
    outHeightsAlongDirMm.clear();
    outMinClearanceMm = 0.0;
    outMaxClearanceMm = 0.0;

    if (!target.isValid()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_STL_TARGET_INVALID");
        return false;
    }
    if (!std::isfinite(weldGapMm) || weldGapMm < 0.0) {
        if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_WELD_GAP");
        return false;
    }

    const Eigen::Vector3d pStart(edgeStartWorld.x(), edgeStartWorld.y(), edgeStartWorld.z());
    const Eigen::Vector3d pEnd(edgeEndWorld.x(), edgeEndWorld.y(), edgeEndWorld.z());
    const Eigen::Vector3d fDir = Eigen::Vector3d(flangeDirWorld.x(), flangeDirWorld.y(), flangeDirWorld.z()).normalized();
    const Eigen::Vector3d tNorm = Eigen::Vector3d(thicknessNormalWorld.x(), thicknessNormalWorld.y(), thicknessNormalWorld.z()).normalized();

    constexpr int kWidthSamples = 25;
    constexpr int kThickSamples = 3;
    std::vector<double> rawHits(kWidthSamples, std::numeric_limits<double>::quiet_NaN());
    int validStations = 0;

    for (int iu = 0; iu < kWidthSamples; ++iu) {
        const double frac = static_cast<double>(iu) / static_cast<double>(kWidthSamples - 1);
        const Eigen::Vector3d basePt = pStart + frac * (pEnd - pStart);
        double minHitDist = std::numeric_limits<double>::infinity();
        bool stationHit = false;

        for (int it = 0; it < kThickSamples; ++it) {
            const double tFrac = static_cast<double>(it) / static_cast<double>(kThickSamples - 1);
            const Eigen::Vector3d rayOriginW = basePt + (tFrac * thicknessMm) * tNorm;
            const Eigen::Vector3d rayEndW = rayOriginW + fDir;
            const Eigen::Vector3d rayOriginRaw = target.transform.worldToRaw(rayOriginW);
            const Eigen::Vector3d rayDirRaw = (target.transform.worldToRaw(rayEndW) - rayOriginRaw).normalized();

            Scan::RayHit hit;
            if (target.bvh->raycast(rayOriginRaw, rayDirRaw, hit)) {
                const Eigen::Vector3d hitWorld = target.transform.rawToWorld(hit.position);
                const double distAlongDir = (hitWorld - rayOriginW).dot(fDir);
                if (std::isfinite(distAlongDir) && distAlongDir > bendOffsetAlongDirMm + weldGapMm + 0.5) {
                    minHitDist = std::min(minHitDist, distAlongDir);
                    stationHit = true;
                }
            }
        }
        if (stationHit) {
            rawHits[static_cast<size_t>(iu)] = minHitDist;
            ++validStations;
        }
    }

    if (validStations < 2) {
        if (errorOut) *errorOut = QStringLiteral("ERR_STL_NO_INTERSECTION");
        return false;
    }

    // Interpolate any sparse missed edge stations linearly from nearest valid neighbors
    for (int iu = 0; iu < kWidthSamples; ++iu) {
        if (std::isfinite(rawHits[static_cast<size_t>(iu)])) continue;
        int left = iu - 1;
        while (left >= 0 && !std::isfinite(rawHits[static_cast<size_t>(left)])) --left;
        int right = iu + 1;
        while (right < kWidthSamples && !std::isfinite(rawHits[static_cast<size_t>(right)])) ++right;
        if (left >= 0 && right < kWidthSamples) {
            const double alpha = static_cast<double>(iu - left) / static_cast<double>(right - left);
            rawHits[static_cast<size_t>(iu)] = (1.0 - alpha) * rawHits[static_cast<size_t>(left)] +
                                               alpha * rawHits[static_cast<size_t>(right)];
        } else if (left >= 0) {
            rawHits[static_cast<size_t>(iu)] = rawHits[static_cast<size_t>(left)];
        } else if (right < kWidthSamples) {
            rawHits[static_cast<size_t>(iu)] = rawHits[static_cast<size_t>(right)];
        }
    }

    // Compute exact trimmed heights (above bend tangent) and verify Euclidean clearance against BVH
    outHeightsAlongDirMm.resize(kWidthSamples);
    double minClr = std::numeric_limits<double>::infinity();
    double maxClr = -std::numeric_limits<double>::infinity();

    for (int iu = 0; iu < kWidthSamples; ++iu) {
        const double frac = static_cast<double>(iu) / static_cast<double>(kWidthSamples - 1);
        const Eigen::Vector3d basePt = pStart + frac * (pEnd - pStart);
        const double hitTotal = rawHits[static_cast<size_t>(iu)];

        // Account for surface slope cosine so true 3D Euclidean distance equals weldGapMm (not just ray-axis delta!)
        double slopeTan = 0.0;
        const double edgeLen = (pEnd - pStart).norm();
        const double stepU = edgeLen / static_cast<double>(kWidthSamples - 1);
        if (stepU > 1e-6) {
            if (iu > 0 && iu + 1 < kWidthSamples) {
                slopeTan = (rawHits[static_cast<size_t>(iu + 1)] - rawHits[static_cast<size_t>(iu - 1)]) / (2.0 * stepU);
            } else if (iu + 1 < kWidthSamples) {
                slopeTan = (rawHits[static_cast<size_t>(iu + 1)] - rawHits[static_cast<size_t>(iu)]) / stepU;
            } else if (iu > 0) {
                slopeTan = (rawHits[static_cast<size_t>(iu)] - rawHits[static_cast<size_t>(iu - 1)]) / stepU;
            }
        }
        const double secSlope = std::sqrt(1.0 + slopeTan * slopeTan);
        const double trimTotal = hitTotal - weldGapMm * secSlope;
        const double straightHeight = trimTotal - bendOffsetAlongDirMm;
        if (straightHeight <= 0.2) {
            if (errorOut) *errorOut = QStringLiteral("ERR_STL_TOO_CLOSE_FOR_BEND");
            return false;
        }
        outHeightsAlongDirMm[static_cast<size_t>(iu)] = straightHeight;

        // Measure actual Euclidean closest point from trimmed top edge across thickness to STL BVH
        double stationMinDist = std::numeric_limits<double>::infinity();
        for (int it = 0; it < kThickSamples; ++it) {
            const double tFrac = static_cast<double>(it) / static_cast<double>(kThickSamples - 1);
            const Eigen::Vector3d topPtW = basePt + (tFrac * thicknessMm) * tNorm + trimTotal * fDir;
            const Eigen::Vector3d topPtRaw = target.transform.worldToRaw(topPtW);
            Scan::ClosestPointHit cp;
            if (target.bvh->closestPoint(topPtRaw, cp)) {
                const Eigen::Vector3d cpWorld = target.transform.rawToWorld(cp.position);
                stationMinDist = std::min(stationMinDist, (cpWorld - topPtW).norm());
            }
        }
        if (std::isfinite(stationMinDist)) {
            minClr = std::min(minClr, stationMinDist);
            maxClr = std::max(maxClr, stationMinDist);
        }
    }

    outMinClearanceMm = std::isfinite(minClr) ? minClr : weldGapMm;
    outMaxClearanceMm = std::isfinite(maxClr) ? maxClr : weldGapMm;
    return true;
}

} // namespace TubeCAD::SheetMetalCore
