// libs/TubeCAD.Scan/src/ScanBvhQueries.cpp
// Pure C++17 + Eigen3 thread-safe spatial query methods for ScanBvh.

#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::Scan {

namespace {

inline bool aabbOverlapsBox(const float bmin[3], const float bmax[3], const BoundingBox3f& box) noexcept
{
    return bmin[0] <= box.max[0] && bmax[0] >= box.min[0] &&
           bmin[1] <= box.max[1] && bmax[1] >= box.min[1] &&
           bmin[2] <= box.max[2] && bmax[2] >= box.min[2];
}

inline bool intersectAabbRange(const float bmin[3], const float bmax[3],
                               const double o[3], const double d[3], const double invD[3],
                               double tMin, double tMax, double& outNear, double& outFar) noexcept
{
    double t0 = tMin;
    double t1 = tMax;
    for (int a = 0; a < 3; ++a) {
        if (std::abs(d[a]) < 1e-15) {
            if (o[a] < static_cast<double>(bmin[a]) - 1e-9 ||
                o[a] > static_cast<double>(bmax[a]) + 1e-9) {
                return false;
            }
        } else {
            double lo = (static_cast<double>(bmin[a]) - o[a]) * invD[a];
            double hi = (static_cast<double>(bmax[a]) - o[a]) * invD[a];
            if (lo > hi) std::swap(lo, hi);
            if (lo > t0) t0 = lo;
            if (hi < t1) t1 = hi;
            if (t1 < t0) return false;
        }
    }
    outNear = t0;
    outFar = t1;
    return true;
}

inline double aabbPointDistSq(const float bmin[3], const float bmax[3], const Eigen::Vector3d& p) noexcept
{
    double distSq = 0.0;
    for (int a = 0; a < 3; ++a) {
        const double v = p[a];
        const double lo = static_cast<double>(bmin[a]);
        const double hi = static_cast<double>(bmax[a]);
        if (v < lo) { const double d = lo - v; distSq += d * d; }
        else if (v > hi) { const double d = v - hi; distSq += d * d; }
    }
    return distSq;
}

inline Eigen::Vector3d loadVertex(const float* verts, uint32_t triIdx, int corner) noexcept
{
    const float* p = verts + static_cast<size_t>(triIdx) * 9ULL + static_cast<size_t>(corner) * 3ULL;
    return Eigen::Vector3d(static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2]));
}

inline Eigen::Vector3d loadNormal(const float* normals, uint32_t triIdx) noexcept
{
    const float* n = normals + static_cast<size_t>(triIdx) * 3ULL;
    return Eigen::Vector3d(static_cast<double>(n[0]), static_cast<double>(n[1]), static_cast<double>(n[2]));
}

// Exact point-to-triangle closest point (Ericson, Real-Time Collision Detection §5.1.5).
Eigen::Vector3d closestPointOnTriangle(const Eigen::Vector3d& p,
                                       const Eigen::Vector3d& a,
                                       const Eigen::Vector3d& b,
                                       const Eigen::Vector3d& c) noexcept
{
    const Eigen::Vector3d ab = b - a;
    const Eigen::Vector3d ac = c - a;
    const Eigen::Vector3d ap = p - a;
    const double d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0.0 && d2 <= 0.0) return a;

    const Eigen::Vector3d bp = p - b;
    const double d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0.0 && d4 <= d3) return b;

    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        const double denom = d1 - d3;
        return a + ((std::abs(denom) > 1e-30) ? (d1 / denom) : 0.0) * ab;
    }

    const Eigen::Vector3d cp = p - c;
    const double d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) return c;

    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double denom = d2 - d6;
        return a + ((std::abs(denom) > 1e-30) ? (d2 / denom) : 0.0) * ac;
    }

    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        const double denom = (d4 - d3) + (d5 - d6);
        return b + ((std::abs(denom) > 1e-30) ? ((d4 - d3) / denom) : 0.0) * (c - b);
    }

    const double sum = va + vb + vc;
    if (std::abs(sum) <= 1e-30) return a;
    const double invSum = 1.0 / sum;
    return a + ab * (vb * invSum) + ac * (vc * invSum);
}

inline bool passesFilter(uint32_t triIdx, const float* normals, const QueryFilter* filter,
                         bool checkFacing, const Eigen::Vector3d& vToCam) noexcept
{
    if (!filter) return true;
    if (filter->hiddenFlags && triIdx < filter->hiddenFlags->size() && (*filter->hiddenFlags)[triIdx] != 0U) {
        return false;
    }
    if (checkFacing && loadNormal(normals, triIdx).dot(vToCam) <= filter->minFacingCos) {
        return false;
    }
    return true;
}

inline bool triOverlapsBox(const float* verts, uint32_t triIdx, const BoundingBox3f& box) noexcept
{
    const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
    const float tmin[3] = { std::min({v[0], v[3], v[6]}), std::min({v[1], v[4], v[7]}), std::min({v[2], v[5], v[8]}) };
    const float tmax[3] = { std::max({v[0], v[3], v[6]}), std::max({v[1], v[4], v[7]}), std::max({v[2], v[5], v[8]}) };
    return aabbOverlapsBox(tmin, tmax, box);
}

inline bool resolveViewDir(const QueryFilter* filter, Eigen::Vector3d& outDir) noexcept
{
    if (filter && filter->frontFacingOnly &&
        filter->viewToCameraDir.allFinite() && filter->viewToCameraDir.squaredNorm() > 1e-24) {
        outDir = filter->viewToCameraDir.normalized();
        return true;
    }
    outDir = Eigen::Vector3d::Zero();
    return false;
}

} // namespace

bool ScanBvh::raycast(const Eigen::Vector3d& origin,
                      const Eigen::Vector3d& dir,
                      RayHit& outHit,
                      const QueryFilter* filter) const
{
    if (empty() || !origin.allFinite() || !dir.allFinite()) return false;
    const double dirLen = dir.norm();
    if (!std::isfinite(dirLen) || dirLen <= 1e-18) return false;
    const Eigen::Vector3d normDir = dir / dirLen;
    if (!normDir.allFinite()) return false;

    const double o[3] = {origin.x(), origin.y(), origin.z()};
    const double d[3] = {normDir.x(), normDir.y(), normDir.z()};
    const double invD[3] = {
        std::abs(d[0]) >= 1e-15 ? (1.0 / d[0]) : 0.0,
        std::abs(d[1]) >= 1e-15 ? (1.0 / d[1]) : 0.0,
        std::abs(d[2]) >= 1e-15 ? (1.0 / d[2]) : 0.0
    };

    double tMin = 1e-9;
    double bestT = std::numeric_limits<double>::infinity();
    const BoundingBox3f* crop = (filter && filter->cropBox && filter->cropBox->valid) ? filter->cropBox : nullptr;
    if (crop) {
        double cNear = 0.0, cFar = 0.0;
        if (!intersectAabbRange(crop->min, crop->max, o, d, invD, tMin, bestT, cNear, cFar)) return false;
        tMin = std::max(tMin, cNear);
        bestT = std::min(bestT, cFar + 1e-9);
    }

    const BvhNode* nodes = nodesData();
    const uint32_t* triIndices = triIndicesData();
    double rootNear = 0.0, rootFar = 0.0;
    if (!intersectAabbRange(nodes[0].boundsMin, nodes[0].boundsMax, o, d, invD, tMin, bestT, rootNear, rootFar)) {
        return false;
    }

    const bool checkFacing = (filter != nullptr && filter->frontFacingOnly);
    Eigen::Vector3d vToCam = Eigen::Vector3d::Zero();
    if (checkFacing) {
        if (!resolveViewDir(filter, vToCam)) vToCam = -normDir;
    }

    const float* verts = m_mesh->vertexData();
    const float* normals = m_mesh->faceNormalData();
    bool hitAny = false;
    uint32_t stackIdx[128];
    double stackNear[128];
    int sp = 0;
    uint32_t nodeIdx = 0;

    while (true) {
        const BvhNode& node = nodes[nodeIdx];
        if (node.isLeaf()) {
            const uint32_t end = node.leftFirst + node.triCount;
            for (uint32_t i = node.leftFirst; i < end; ++i) {
                const uint32_t triIdx = triIndices[i];
                if (!passesFilter(triIdx, normals, filter, checkFacing, vToCam)) continue;

                const Eigen::Vector3d v0 = loadVertex(verts, triIdx, 0);
                const Eigen::Vector3d e1 = loadVertex(verts, triIdx, 1) - v0;
                const Eigen::Vector3d e2 = loadVertex(verts, triIdx, 2) - v0;
                const Eigen::Vector3d pvec = normDir.cross(e2);
                const double det = e1.dot(pvec);
                const double areaScale = e1.cross(e2).norm();
                if (std::abs(det) <= std::max(1e-24, areaScale * 1e-12)) continue;

                const double invDet = 1.0 / det;
                const Eigen::Vector3d tvec = origin - v0;
                const double u = tvec.dot(pvec) * invDet;
                if (!(u >= -1e-9 && u <= 1.0 + 1e-9)) continue;

                const Eigen::Vector3d qvec = tvec.cross(e1);
                const double v = normDir.dot(qvec) * invDet;
                if (!(v >= -1e-9 && (u + v) <= 1.0 + 1e-9)) continue;

                const double t = e2.dot(qvec) * invDet;
                if (!(t >= tMin && t < bestT)) continue;

                bestT = t;
                hitAny = true;
                outHit.triangleIndex = triIdx;
                outHit.t = t / dirLen;
                outHit.u = std::clamp(u, 0.0, 1.0);
                outHit.v = std::clamp(v, 0.0, 1.0);
                outHit.position = origin + normDir * t;
                Eigen::Vector3d n = loadNormal(normals, triIdx);
                if (n.squaredNorm() <= 1e-24) {
                    const Eigen::Vector3d geoN = e1.cross(e2);
                    const double nLen = geoN.norm();
                    if (nLen > 1e-24) n = geoN / nLen;
                    else n.setZero();
                }
                outHit.normal = n;
            }
            while (sp > 0 && stackNear[sp - 1] > bestT) --sp;
            if (sp == 0) break;
            nodeIdx = stackIdx[--sp];
            continue;
        }

        const uint32_t l = node.leftFirst, r = l + 1U;
        double nL = 0.0, fL = 0.0, nR = 0.0, fR = 0.0;
        const bool hitL = (!crop || aabbOverlapsBox(nodes[l].boundsMin, nodes[l].boundsMax, *crop)) &&
            intersectAabbRange(nodes[l].boundsMin, nodes[l].boundsMax, o, d, invD, tMin, bestT, nL, fL);
        const bool hitR = (!crop || aabbOverlapsBox(nodes[r].boundsMin, nodes[r].boundsMax, *crop)) &&
            intersectAabbRange(nodes[r].boundsMin, nodes[r].boundsMax, o, d, invD, tMin, bestT, nR, fR);

        if (hitL && hitR) {
            if (nL <= nR) { stackIdx[sp] = r; stackNear[sp++] = nR; nodeIdx = l; }
            else { stackIdx[sp] = l; stackNear[sp++] = nL; nodeIdx = r; }
        } else if (hitL) { nodeIdx = l; }
        else if (hitR) { nodeIdx = r; }
        else {
            while (sp > 0 && stackNear[sp - 1] > bestT) --sp;
            if (sp == 0) break;
            nodeIdx = stackIdx[--sp];
        }
    }
    return hitAny;
}

void ScanBvh::queryBox(const BoundingBox3f& box,
                       std::vector<uint32_t>& outTriangles,
                       const QueryFilter* filter) const
{
    outTriangles.clear();
    if (empty() || !box.valid) return;

    BoundingBox3f eff = box;
    if (filter && filter->cropBox && filter->cropBox->valid) {
        for (int a = 0; a < 3; ++a) {
            eff.min[a] = std::max(eff.min[a], filter->cropBox->min[a]);
            eff.max[a] = std::min(eff.max[a], filter->cropBox->max[a]);
            if (eff.min[a] > eff.max[a]) return;
        }
    }

    const BvhNode* nodes = nodesData();
    const uint32_t* triIndices = triIndicesData();
    Eigen::Vector3d vToCam;
    const bool checkFacing = resolveViewDir(filter, vToCam);
    const float* verts = m_mesh->vertexData();
    const float* normals = m_mesh->faceNormalData();

    uint32_t stack[128];
    int sp = 0;
    if (aabbOverlapsBox(nodes[0].boundsMin, nodes[0].boundsMax, eff)) stack[sp++] = 0U;

    while (sp > 0) {
        const BvhNode& node = nodes[stack[--sp]];
        if (node.isLeaf()) {
            const uint32_t end = node.leftFirst + node.triCount;
            for (uint32_t i = node.leftFirst; i < end; ++i) {
                const uint32_t triIdx = triIndices[i];
                if (passesFilter(triIdx, normals, filter, checkFacing, vToCam) &&
                    triOverlapsBox(verts, triIdx, eff)) {
                    outTriangles.push_back(triIdx);
                }
            }
        } else {
            const uint32_t l = node.leftFirst, r = l + 1U;
            if (aabbOverlapsBox(nodes[r].boundsMin, nodes[r].boundsMax, eff)) stack[sp++] = r;
            if (aabbOverlapsBox(nodes[l].boundsMin, nodes[l].boundsMax, eff)) stack[sp++] = l;
        }
    }
}

void ScanBvh::queryRadius(const Eigen::Vector3d& center,
                          double radius,
                          std::vector<uint32_t>& outTriangles,
                          const QueryFilter* filter) const
{
    outTriangles.clear();
    if (empty() || !center.allFinite() || !std::isfinite(radius) || radius < 0.0) return;

    const BvhNode* nodes = nodesData();
    const uint32_t* triIndices = triIndicesData();
    const double radiusSq = radius * radius;
    const BoundingBox3f* crop = (filter && filter->cropBox && filter->cropBox->valid) ? filter->cropBox : nullptr;
    Eigen::Vector3d vToCam;
    const bool checkFacing = resolveViewDir(filter, vToCam);
    const float* verts = m_mesh->vertexData();
    const float* normals = m_mesh->faceNormalData();

    uint32_t stack[128];
    int sp = 0;
    if ((!crop || aabbOverlapsBox(nodes[0].boundsMin, nodes[0].boundsMax, *crop)) &&
        aabbPointDistSq(nodes[0].boundsMin, nodes[0].boundsMax, center) <= radiusSq) {
        stack[sp++] = 0U;
    }

    while (sp > 0) {
        const BvhNode& node = nodes[stack[--sp]];
        if (node.isLeaf()) {
            const uint32_t end = node.leftFirst + node.triCount;
            for (uint32_t i = node.leftFirst; i < end; ++i) {
                const uint32_t triIdx = triIndices[i];
                if (!passesFilter(triIdx, normals, filter, checkFacing, vToCam)) continue;
                if (crop && !triOverlapsBox(verts, triIdx, *crop)) continue;
                const Eigen::Vector3d q = closestPointOnTriangle(
                    center, loadVertex(verts, triIdx, 0), loadVertex(verts, triIdx, 1), loadVertex(verts, triIdx, 2));
                if ((q - center).squaredNorm() <= radiusSq) outTriangles.push_back(triIdx);
            }
        } else {
            for (int c = 1; c >= 0; --c) {
                const uint32_t child = node.leftFirst + static_cast<uint32_t>(c);
                if ((!crop || aabbOverlapsBox(nodes[child].boundsMin, nodes[child].boundsMax, *crop)) &&
                    aabbPointDistSq(nodes[child].boundsMin, nodes[child].boundsMax, center) <= radiusSq) {
                    stack[sp++] = child;
                }
            }
        }
    }
}

void ScanBvh::queryPlane(const Eigen::Vector3d& planeOrigin,
                         const Eigen::Vector3d& planeNormal,
                         std::vector<uint32_t>& outTriangles,
                         const QueryFilter* filter) const
{
    outTriangles.clear();
    if (empty() || !planeOrigin.allFinite() || !planeNormal.allFinite()) return;
    const double nLen = planeNormal.norm();
    if (!std::isfinite(nLen) || nLen <= 1e-12) return;
    const Eigen::Vector3d n = planeNormal / nLen;
    const Eigen::Vector3d absN = n.cwiseAbs();

    const BvhNode* nodes = nodesData();
    const uint32_t* triIndices = triIndicesData();
    const BoundingBox3f* crop = (filter && filter->cropBox && filter->cropBox->valid) ? filter->cropBox : nullptr;
    Eigen::Vector3d vToCam;
    const bool checkFacing = resolveViewDir(filter, vToCam);
    const float* verts = m_mesh->vertexData();
    const float* normals = m_mesh->faceNormalData();

    auto straddlesPlane = [&](const BvhNode& node) noexcept {
        const Eigen::Vector3d bmin(node.boundsMin[0], node.boundsMin[1], node.boundsMin[2]);
        const Eigen::Vector3d bmax(node.boundsMax[0], node.boundsMax[1], node.boundsMax[2]);
        const double r = (0.5 * (bmax - bmin)).dot(absN);
        const double s = (0.5 * (bmin + bmax) - planeOrigin).dot(n);
        return std::abs(s) <= r + 1e-7;
    };

    uint32_t stack[128];
    int sp = 0;
    if ((!crop || aabbOverlapsBox(nodes[0].boundsMin, nodes[0].boundsMax, *crop)) &&
        straddlesPlane(nodes[0])) {
        stack[sp++] = 0U;
    }

    while (sp > 0) {
        const BvhNode& node = nodes[stack[--sp]];
        if (node.isLeaf()) {
            const uint32_t end = node.leftFirst + node.triCount;
            for (uint32_t i = node.leftFirst; i < end; ++i) {
                const uint32_t triIdx = triIndices[i];
                if (!passesFilter(triIdx, normals, filter, checkFacing, vToCam)) continue;
                if (crop && !triOverlapsBox(verts, triIdx, *crop)) continue;
                const double d0 = (loadVertex(verts, triIdx, 0) - planeOrigin).dot(n);
                const double d1 = (loadVertex(verts, triIdx, 1) - planeOrigin).dot(n);
                const double d2 = (loadVertex(verts, triIdx, 2) - planeOrigin).dot(n);
                if (std::min({d0, d1, d2}) <= 1e-7 && std::max({d0, d1, d2}) >= -1e-7) {
                    outTriangles.push_back(triIdx);
                }
            }
        } else {
            for (int c = 1; c >= 0; --c) {
                const uint32_t child = node.leftFirst + static_cast<uint32_t>(c);
                if ((!crop || aabbOverlapsBox(nodes[child].boundsMin, nodes[child].boundsMax, *crop)) &&
                    straddlesPlane(nodes[child])) {
                    stack[sp++] = child;
                }
            }
        }
    }
}

bool ScanBvh::closestPoint(const Eigen::Vector3d& query,
                           ClosestPointHit& outHit,
                           double maxSearchDist,
                           const QueryFilter* filter) const
{
    if (empty() || !query.allFinite() || std::isnan(maxSearchDist) || maxSearchDist < 0.0) return false;

    const BvhNode* nodes = nodesData();
    const uint32_t* triIndices = triIndicesData();
    double bestDistSq = std::isfinite(maxSearchDist)
        ? (maxSearchDist * maxSearchDist)
        : std::numeric_limits<double>::infinity();
    const BoundingBox3f* crop = (filter && filter->cropBox && filter->cropBox->valid) ? filter->cropBox : nullptr;
    if (crop && !aabbOverlapsBox(nodes[0].boundsMin, nodes[0].boundsMax, *crop)) return false;
    if (aabbPointDistSq(nodes[0].boundsMin, nodes[0].boundsMax, query) > bestDistSq) return false;

    Eigen::Vector3d vToCam;
    const bool checkFacing = resolveViewDir(filter, vToCam);
    const float* verts = m_mesh->vertexData();
    const float* normals = m_mesh->faceNormalData();

    uint32_t stackIdx[128];
    double stackDist[128];
    int sp = 0;
    uint32_t nodeIdx = 0;
    bool found = false;

    while (true) {
        const BvhNode& node = nodes[nodeIdx];
        if (node.isLeaf()) {
            const uint32_t end = node.leftFirst + node.triCount;
            for (uint32_t i = node.leftFirst; i < end; ++i) {
                const uint32_t triIdx = triIndices[i];
                if (!passesFilter(triIdx, normals, filter, checkFacing, vToCam)) continue;
                if (crop && !triOverlapsBox(verts, triIdx, *crop)) continue;

                const Eigen::Vector3d q = closestPointOnTriangle(
                    query, loadVertex(verts, triIdx, 0), loadVertex(verts, triIdx, 1), loadVertex(verts, triIdx, 2));
                if (crop &&
                    (q.x() < static_cast<double>(crop->min[0]) - 1e-9 || q.x() > static_cast<double>(crop->max[0]) + 1e-9 ||
                     q.y() < static_cast<double>(crop->min[1]) - 1e-9 || q.y() > static_cast<double>(crop->max[1]) + 1e-9 ||
                     q.z() < static_cast<double>(crop->min[2]) - 1e-9 || q.z() > static_cast<double>(crop->max[2]) + 1e-9)) {
                    continue;
                }
                const double dSq = (q - query).squaredNorm();
                if (std::isfinite(dSq) && (dSq < bestDistSq || (!found && dSq <= bestDistSq))) {
                    bestDistSq = dSq;
                    found = true;
                    outHit.triangleIndex = triIdx;
                    outHit.distance = std::sqrt(dSq);
                    outHit.position = q;
                    outHit.normal = loadNormal(normals, triIdx);
                }
            }
            while (sp > 0 && stackDist[sp - 1] > bestDistSq) --sp;
            if (sp == 0) break;
            nodeIdx = stackIdx[--sp];
            continue;
        }

        const uint32_t l = node.leftFirst, r = l + 1U;
        const double dL = (!crop || aabbOverlapsBox(nodes[l].boundsMin, nodes[l].boundsMax, *crop))
            ? aabbPointDistSq(nodes[l].boundsMin, nodes[l].boundsMax, query)
            : std::numeric_limits<double>::infinity();
        const double dR = (!crop || aabbOverlapsBox(nodes[r].boundsMin, nodes[r].boundsMax, *crop))
            ? aabbPointDistSq(nodes[r].boundsMin, nodes[r].boundsMax, query)
            : std::numeric_limits<double>::infinity();

        const bool okL = (dL <= bestDistSq), okR = (dR <= bestDistSq);
        if (okL && okR) {
            if (dL <= dR) { stackIdx[sp] = r; stackDist[sp++] = dR; nodeIdx = l; }
            else { stackIdx[sp] = l; stackDist[sp++] = dL; nodeIdx = r; }
        } else if (okL) { nodeIdx = l; }
        else if (okR) { nodeIdx = r; }
        else {
            while (sp > 0 && stackDist[sp - 1] > bestDistSq) --sp;
            if (sp == 0) break;
            nodeIdx = stackIdx[--sp];
        }
    }
    return found;
}

} // namespace TubeCAD::Scan
