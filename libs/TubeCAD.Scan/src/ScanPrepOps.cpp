// libs/TubeCAD.Scan/src/ScanPrepOps.cpp
// Pure C++17 + Eigen3 scan preparation ops (Caliper, Clean Islands, Measure 3D).

#include <TubeCAD/Scan/ScanPrepOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Scan {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kEmptySlotTri = std::numeric_limits<uint32_t>::max();

inline uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

// Iterative Disjoint-Set Union with path halving & union by size (zero recursion).
class DisjointSetUnion {
public:
    explicit DisjointSetUnion(uint32_t count)
        : m_parent(count), m_size(count, 1U)
    {
        for (uint32_t i = 0; i < count; ++i) m_parent[i] = i;
    }

    uint32_t find(uint32_t x) noexcept
    {
        while (m_parent[x] != x) {
            m_parent[x] = m_parent[m_parent[x]];
            x = m_parent[x];
        }
        return x;
    }

    void unite(uint32_t a, uint32_t b) noexcept
    {
        uint32_t ra = find(a);
        uint32_t rb = find(b);
        if (ra == rb) return;
        if (m_size[ra] < m_size[rb]) std::swap(ra, rb);
        m_parent[rb] = ra;
        m_size[ra] += m_size[rb];
    }

    uint32_t parent(uint32_t x) const noexcept { return m_parent[x]; }
    uint32_t size(uint32_t root) const noexcept { return m_size[root]; }

private:
    std::vector<uint32_t> m_parent;
    std::vector<uint32_t> m_size;
};

inline int32_t quantizeWeldCoord(float v, double origin, double invTol) noexcept
{
    const double shifted = (static_cast<double>(v) - origin) * invTol;
    if (!std::isfinite(shifted)) return 0;
    const double rounded = std::floor(shifted + 0.5);
    if (rounded <= -2000000000.0) return -2000000000;
    if (rounded >= 2000000000.0) return 2000000000;
    return static_cast<int32_t>(rounded);
}

inline uint64_t hashQuantVertex(int32_t x, int32_t y, int32_t z) noexcept
{
    uint64_t h = splitmix64(static_cast<uint64_t>(static_cast<uint32_t>(x)));
    h = splitmix64(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(y)) * 0x9e3779b97f4a7c15ULL));
    h = splitmix64(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(z)) * 0xbf58476d1ce4e5b9ULL));
    return h;
}

class QuantizedVertexWeldTable {
public:
    explicit QuantizedVertexWeldTable(size_t expectedUniqueVerts)
    {
        size_t cap = 1024;
        const size_t wanted = std::max<size_t>(1024, expectedUniqueVerts * 2ULL);
        while (cap < wanted) cap <<= 1;
        m_slots.assign(cap, Slot{0, 0, 0, kEmptySlotTri});
        m_mask = cap - 1ULL;
    }

    uint32_t findOrInsert(int32_t x, int32_t y, int32_t z, uint32_t triIdx)
    {
        if ((m_count + 1ULL) * 10ULL > m_slots.size() * 6ULL) {
            rehash(m_slots.size() * 2ULL);
        }
        size_t pos = static_cast<size_t>(hashQuantVertex(x, y, z)) & m_mask;
        while (true) {
            Slot& s = m_slots[pos];
            if (s.tri == kEmptySlotTri) {
                s = Slot{x, y, z, triIdx};
                ++m_count;
                return triIdx;
            }
            if (s.x == x && s.y == y && s.z == z) return s.tri;
            pos = (pos + 1ULL) & m_mask;
        }
    }

private:
    struct Slot {
        int32_t x, y, z;
        uint32_t tri;
    };

    void rehash(size_t newCap)
    {
        std::vector<Slot> next(newCap, Slot{0, 0, 0, kEmptySlotTri});
        const size_t nextMask = newCap - 1ULL;
        for (const auto& s : m_slots) {
            if (s.tri == kEmptySlotTri) continue;
            size_t pos = static_cast<size_t>(hashQuantVertex(s.x, s.y, s.z)) & nextMask;
            while (next[pos].tri != kEmptySlotTri) pos = (pos + 1ULL) & nextMask;
            next[pos] = s;
        }
        m_slots.swap(next);
        m_mask = nextMask;
    }

    std::vector<Slot> m_slots;
    size_t m_mask = 0;
    size_t m_count = 0;
};

} // namespace

CaliperResult computeCaliperScale(const Eigen::Vector3d& pA,
                                  const Eigen::Vector3d& pB,
                                  double realDistanceMm,
                                  const ScanTransform& currentTransform)
{
    CaliperResult res;
    res.updatedTransform = currentTransform;
    if (!pA.allFinite() || !pB.allFinite() || !std::isfinite(realDistanceMm)) {
        res.errorMessage = "Caliper inputs contain non-finite values";
        return res;
    }
    if (!currentTransform.isValid()) {
        res.errorMessage = "Current scan transform is degenerate";
        return res;
    }
    if (realDistanceMm <= 1e-6) {
        res.errorMessage = "Target real distance must exceed 1e-6 mm";
        return res;
    }
    const double rawDist = (pB - pA).norm();
    if (!std::isfinite(rawDist) || rawDist <= 1e-6) {
        res.errorMessage = "Picked caliper points are coincident";
        return res;
    }
    const double scale = realDistanceMm / rawDist;
    if (!std::isfinite(scale) || scale <= 1e-12) {
        res.errorMessage = "Computed caliper scale factor is invalid";
        return res;
    }
    res.rawDistanceMm = rawDist;
    res.scaleFactor = scale;
    if (currentTransform.scale > 1e-12) {
        res.updatedTransform.alignmentMatrix.block<3, 1>(0, 3) *= (scale / currentTransform.scale);
    }
    res.updatedTransform.scale = scale;
    res.ok = true;
    return res;
}

CleanIslandsResult detectIslands(const ImmutableRawMesh& raw,
                                 double minIslandRatio,
                                 uint64_t minIslandTriangles)
{
    const auto t0 = std::chrono::steady_clock::now();
    CleanIslandsResult res;
    if (raw.empty()) {
        res.errorMessage = "Raw mesh is empty";
        return res;
    }
    if (!std::isfinite(minIslandRatio) || minIslandRatio < 0.0) {
        res.errorMessage = "Invalid minIslandRatio";
        return res;
    }
    const uint64_t triCount64 = raw.triangleCount();
    if (triCount64 >= static_cast<uint64_t>(kEmptySlotTri)) {
        res.errorMessage = "Mesh triangle count exceeds 32-bit island indexing capacity";
        return res;
    }

    const uint32_t triCount = static_cast<uint32_t>(triCount64);
    const BoundingBox3f& b = raw.bounds();
    const double maxExt = static_cast<double>(b.maxExtent());
    const double baseTol = (std::isfinite(maxExt) && maxExt > 0.0)
        ? std::clamp(maxExt * 1e-7, 1e-7, 1e-4)
        : 1e-4;
    const double weldTol = (std::isfinite(maxExt) && maxExt > 200000.0)
        ? std::max(baseTol, maxExt / 1e9)
        : baseTol;
    const double invTol = 1.0 / weldTol;
    const double ox = static_cast<double>(b.min[0]);
    const double oy = static_cast<double>(b.min[1]);
    const double oz = static_cast<double>(b.min[2]);

    DisjointSetUnion dsu(triCount);
    QuantizedVertexWeldTable table(static_cast<size_t>(std::max<uint32_t>(triCount / 2U, 512U)));
    const float* verts = raw.vertexData();

    for (uint32_t t = 0; t < triCount; ++t) {
        const float* v = verts + static_cast<size_t>(t) * 9ULL;
        for (int k = 0; k < 3; ++k) {
            const int32_t qx = quantizeWeldCoord(v[k * 3 + 0], ox, invTol);
            const int32_t qy = quantizeWeldCoord(v[k * 3 + 1], oy, invTol);
            const int32_t qz = quantizeWeldCoord(v[k * 3 + 2], oz, invTol);
            const uint32_t ownerTri = table.findOrInsert(qx, qy, qz, t);
            if (ownerTri != t) dsu.unite(t, ownerTri);
        }
    }

    uint32_t largestRoot = 0;
    uint64_t largestSize = 0;
    uint64_t compCount = 0;
    for (uint32_t t = 0; t < triCount; ++t) {
        if (dsu.parent(t) == t) {
            ++compCount;
            const uint64_t sz = static_cast<uint64_t>(dsu.size(t));
            if (sz > largestSize) {
                largestSize = sz;
                largestRoot = t;
            }
        }
    }

    const double ratioThreshold = minIslandRatio * static_cast<double>(largestSize);
    std::vector<uint8_t> rootHidden(triCount, 0U);
    uint64_t hiddenIslands = 0;
    for (uint32_t t = 0; t < triCount; ++t) {
        if (dsu.parent(t) != t) continue;
        const uint64_t sz = static_cast<uint64_t>(dsu.size(t));
        const bool isSmall = (t != largestRoot) && (sz < largestSize) &&
            (static_cast<double>(sz) < ratioThreshold || sz < minIslandTriangles);
        if (isSmall) {
            rootHidden[t] = 1U;
            ++hiddenIslands;
        }
    }

    res.hiddenTriangleFlags.resize(triCount, 0U);
    uint64_t hiddenTris = 0;
    for (uint32_t t = 0; t < triCount; ++t) {
        if (rootHidden[dsu.find(t)] != 0U) {
            res.hiddenTriangleFlags[t] = 1U;
            ++hiddenTris;
        }
    }

    res.ok = true;
    res.componentCount = compCount;
    res.largestComponentTriangles = largestSize;
    res.hiddenIslandCount = hiddenIslands;
    res.hiddenTriangleCount = hiddenTris;
    res.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

MeasureDistanceResult measureDistance(const Eigen::Vector3d& pA, const Eigen::Vector3d& pB)
{
    MeasureDistanceResult res;
    if (!pA.allFinite() || !pB.allFinite()) {
        res.errorMessage = "Distance measurement inputs contain non-finite values";
        return res;
    }
    const Eigen::Vector3d diff = pB - pA;
    res.dx = diff.x();
    res.dy = diff.y();
    res.dz = diff.z();
    res.distance = diff.norm();
    res.ok = std::isfinite(res.distance);
    return res;
}

MeasureAngleResult measureAngle(const Eigen::Vector3d& pA,
                                const Eigen::Vector3d& vertex,
                                const Eigen::Vector3d& pB)
{
    MeasureAngleResult res;
    if (!pA.allFinite() || !vertex.allFinite() || !pB.allFinite()) {
        res.errorMessage = "Angle measurement inputs contain non-finite values";
        return res;
    }
    const Eigen::Vector3d u = pA - vertex;
    const Eigen::Vector3d v = pB - vertex;
    if (u.norm() <= 1e-12 || v.norm() <= 1e-12) {
        res.errorMessage = "Angle arms must be non-zero length";
        return res;
    }
    res.angleRad = std::atan2(u.cross(v).norm(), u.dot(v));
    res.angleDeg = res.angleRad * (180.0 / kPi);
    res.ok = std::isfinite(res.angleDeg);
    return res;
}

MeasureArcResult measureThreePointCircle(const Eigen::Vector3d& pA,
                                         const Eigen::Vector3d& pB,
                                         const Eigen::Vector3d& pC)
{
    MeasureArcResult res;
    if (!pA.allFinite() || !pB.allFinite() || !pC.allFinite()) {
        res.errorMessage = "Three-point circle inputs contain non-finite values";
        return res;
    }
    const Eigen::Vector3d a = pB - pA;
    const Eigen::Vector3d b = pC - pA;
    const double aLen = a.norm(), bLen = b.norm(), cLen = (pC - pB).norm();
    if (aLen <= 1e-9 || bLen <= 1e-9 || cLen <= 1e-9) {
        res.errorMessage = "Three-point circle requires three distinct points";
        return res;
    }
    const Eigen::Vector3d cross = a.cross(b);
    const double crossNorm = cross.norm();
    const double sinTheta = crossNorm / (aLen * bLen);
    if (!std::isfinite(sinTheta) || sinTheta <= 1e-7 || cross.squaredNorm() <= 1e-18) {
        res.errorMessage = "Points are collinear; circle is undefined";
        return res;
    }
    const double denom = 2.0 * cross.squaredNorm();
    const Eigen::Vector3d offset =
        (cross.cross(a) * b.squaredNorm() + b.cross(cross) * a.squaredNorm()) / denom;
    res.center = pA + offset;
    res.radius = offset.norm();
    res.diameter = 2.0 * res.radius;
    res.normal = cross / crossNorm;
    res.ok = res.center.allFinite() && res.normal.allFinite() &&
             std::isfinite(res.radius) && res.radius > 0.0;
    if (!res.ok) res.errorMessage = "Numerical overflow computing circumcircle";
    return res;
}

} // namespace TubeCAD::Scan
