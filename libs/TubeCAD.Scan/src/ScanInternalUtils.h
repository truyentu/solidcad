// libs/TubeCAD.Scan/src/ScanInternalUtils.h
// Private Layer-1 shared math, normal & quantized-welding helpers for TubeCAD.Scan (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace TubeCAD::Scan::detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMadScale = 1.4826;
constexpr uint32_t kEmptySlotId = std::numeric_limits<uint32_t>::max();

inline uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

inline double computeWeldTolerance(const BoundingBox3f& bounds, double minTol = 1e-7, double maxTol = 1e-4) noexcept
{
    const double maxExt = static_cast<double>(bounds.maxExtent());
    const double baseTol = (std::isfinite(maxExt) && maxExt > 0.0)
        ? std::clamp(maxExt * 1e-7, minTol, maxTol)
        : maxTol;
    return (std::isfinite(maxExt) && maxExt > 200000.0) ? std::max(baseTol, maxExt / 1e9) : baseTol;
}

inline int32_t quantizeCoord(double v, double origin, double invTol) noexcept
{
    const double shifted = (v - origin) * invTol;
    if (!std::isfinite(shifted)) return 0;
    const double rounded = std::floor(shifted + 0.5);
    if (rounded <= -2000000000.0) return -2000000000;
    if (rounded >= 2000000000.0) return 2000000000;
    return static_cast<int32_t>(rounded);
}

inline uint64_t hashQuant3(int32_t x, int32_t y, int32_t z) noexcept
{
    uint64_t h = splitmix64(static_cast<uint64_t>(static_cast<uint32_t>(x)));
    h = splitmix64(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(y)) * 0x9e3779b97f4a7c15ULL));
    return splitmix64(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(z)) * 0xbf58476d1ce4e5b9ULL));
}

class QuantizedPointIdTable {
public:
    explicit QuantizedPointIdTable(size_t expectedVerts)
    {
        size_t cap = 256ULL;
        const size_t wanted = std::max<size_t>(256ULL, expectedVerts * 2ULL);
        while (cap < wanted) cap <<= 1ULL;
        m_slots.assign(cap, Slot{0, 0, 0, kEmptySlotId});
        m_mask = cap - 1ULL;
    }

    uint32_t getOrInsert(int32_t x, int32_t y, int32_t z, bool& inserted)
    {
        if ((m_count + 1ULL) * 10ULL > m_slots.size() * 6ULL) rehash(m_slots.size() * 2ULL);
        size_t pos = static_cast<size_t>(hashQuant3(x, y, z)) & m_mask;
        while (true) {
            Slot& s = m_slots[pos];
            if (s.id == kEmptySlotId) {
                const uint32_t newId = static_cast<uint32_t>(m_count++);
                s = Slot{x, y, z, newId};
                inserted = true;
                return newId;
            }
            if (s.x == x && s.y == y && s.z == z) { inserted = false; return s.id; }
            pos = (pos + 1ULL) & m_mask;
        }
    }

private:
    struct Slot { int32_t x, y, z; uint32_t id; };

    void rehash(size_t newCap)
    {
        std::vector<Slot> next(newCap, Slot{0, 0, 0, kEmptySlotId});
        const size_t nextMask = newCap - 1ULL;
        for (const auto& s : m_slots) {
            if (s.id == kEmptySlotId) continue;
            size_t pos = static_cast<size_t>(hashQuant3(s.x, s.y, s.z)) & nextMask;
            while (next[pos].id != kEmptySlotId) pos = (pos + 1ULL) & nextMask;
            next[pos] = s;
        }
        m_slots.swap(next);
        m_mask = nextMask;
    }

    std::vector<Slot> m_slots;
    size_t m_mask = 0ULL;
    size_t m_count = 0ULL;
};

inline Eigen::Vector3d loadTriCentroid(const float* verts, uint32_t triIdx) noexcept
{
    const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
    return Eigen::Vector3d((double(v[0]) + double(v[3]) + double(v[6])) / 3.0,
                           (double(v[1]) + double(v[4]) + double(v[7])) / 3.0,
                           (double(v[2]) + double(v[5]) + double(v[8])) / 3.0);
}

inline Eigen::Vector3d loadUnitFaceNormal(const float* verts, const float* normals, uint32_t triIdx) noexcept
{
    const float* n = normals + static_cast<size_t>(triIdx) * 3ULL;
    Eigen::Vector3d nv(static_cast<double>(n[0]), static_cast<double>(n[1]), static_cast<double>(n[2]));
    const double len = nv.norm();
    if (std::isfinite(len) && len > 1e-12) return nv / len;
    const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
    const Eigen::Vector3d e1(double(v[3]) - v[0], double(v[4]) - v[1], double(v[5]) - v[2]);
    const Eigen::Vector3d e2(double(v[6]) - v[0], double(v[7]) - v[1], double(v[8]) - v[2]);
    const Eigen::Vector3d g = e1.cross(e2);
    const double gLen = g.norm();
    return (std::isfinite(gLen) && gLen > 1e-18) ? Eigen::Vector3d(g / gLen) : Eigen::Vector3d::Zero();
}

inline void buildOrthonormalFrame(const Eigen::Vector3d& unitAxis,
                                  Eigen::Vector3d& outU,
                                  Eigen::Vector3d& outV) noexcept
{
    const Eigen::Vector3d ref = (std::abs(unitAxis.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX();
    outU = ref.cross(unitAxis).normalized();
    outV = unitAxis.cross(outU).normalized();
}

inline double computeMedian(std::vector<double> values)
{
    if (values.empty()) return 0.0;
    const size_t mid = values.size() / 2ULL;
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid), values.end());
    double med = values[mid];
    if ((values.size() % 2ULL) == 0ULL) {
        med = 0.5 * (med + *std::max_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid)));
    }
    return med;
}

} // namespace TubeCAD::Scan::detail
