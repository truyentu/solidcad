// libs/TubeCAD.Scan/src/ScanFilteredLod.cpp
// Pure C++17 + Eigen3 crop-box & hidden-flag filtered spatial-grid LOD builder.

#include <TubeCAD/Scan/ScanPrepOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Scan {

namespace {

constexpr uint64_t kEmptyCellKey = ~uint64_t{0};
constexpr uint32_t kMaxGridCoord = 2000000U;

inline uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

inline uint64_t packCellKey(uint32_t ix, uint32_t iy, uint32_t iz) noexcept
{
    return (static_cast<uint64_t>(ix) << 42) |
           (static_cast<uint64_t>(iy) << 21) |
           static_cast<uint64_t>(iz);
}

inline uint32_t quantizeGridCoord(float v, float minV, double invCellSize) noexcept
{
    const double shifted = (static_cast<double>(v) - static_cast<double>(minV)) * invCellSize;
    if (!std::isfinite(shifted) || shifted <= 0.0) return 0U;
    if (shifted >= static_cast<double>(kMaxGridCoord)) return kMaxGridCoord;
    return static_cast<uint32_t>(shifted);
}

inline uint64_t quantizeCellKey(const float* p, const BoundingBox3f& b, double invCell) noexcept
{
    return packCellKey(quantizeGridCoord(p[0], b.min[0], invCell),
                       quantizeGridCoord(p[1], b.min[1], invCell),
                       quantizeGridCoord(p[2], b.min[2], invCell));
}

inline bool pointInsideBox(const float p[3], const BoundingBox3f& box) noexcept
{
    return p[0] >= box.min[0] && p[0] <= box.max[0] &&
           p[1] >= box.min[1] && p[1] <= box.max[1] &&
           p[2] >= box.min[2] && p[2] <= box.max[2];
}

inline void expandBoundsTri(BoundingBox3f& box, const float v[9]) noexcept
{
    if (!box.valid) {
        box.min[0] = box.max[0] = v[0];
        box.min[1] = box.max[1] = v[1];
        box.min[2] = box.max[2] = v[2];
        box.valid = true;
    }
    for (int k = 0; k < 3; ++k) {
        const float x = v[k * 3 + 0], y = v[k * 3 + 1], z = v[k * 3 + 2];
        if (x < box.min[0]) box.min[0] = x; if (x > box.max[0]) box.max[0] = x;
        if (y < box.min[1]) box.min[1] = y; if (y > box.max[1]) box.max[1] = y;
        if (z < box.min[2]) box.min[2] = z; if (z > box.max[2]) box.max[2] = z;
    }
}

struct CellAccum {
    double sx = 0.0, sy = 0.0, sz = 0.0;
    uint32_t count = 0;
};

class FilteredCellTable {
public:
    explicit FilteredCellTable(size_t expectedCells)
    {
        size_t cap = 1024;
        const size_t wanted = std::max<size_t>(1024, expectedCells * 2ULL);
        while (cap < wanted) cap <<= 1;
        m_slots.assign(cap, Slot{kEmptyCellKey, 0U});
        m_mask = cap - 1ULL;
        m_cells.reserve(std::min<size_t>(expectedCells, 1000000ULL));
    }

    uint32_t addPoint(uint64_t key, float x, float y, float z)
    {
        if ((m_cells.size() + 1ULL) * 10ULL > m_slots.size() * 6ULL) rehash(m_slots.size() * 2ULL);
        size_t slot = static_cast<size_t>(splitmix64(key)) & m_mask;
        while (true) {
            const uint64_t existing = m_slots[slot].key;
            if (existing == key) {
                const uint32_t idx = m_slots[slot].idx;
                CellAccum& acc = m_cells[idx];
                acc.sx += static_cast<double>(x);
                acc.sy += static_cast<double>(y);
                acc.sz += static_cast<double>(z);
                ++acc.count;
                return idx;
            }
            if (existing == kEmptyCellKey) {
                const uint32_t idx = static_cast<uint32_t>(m_cells.size());
                m_slots[slot] = Slot{key, idx};
                m_cells.push_back(CellAccum{double(x), double(y), double(z), 1U});
                return idx;
            }
            slot = (slot + 1ULL) & m_mask;
        }
    }

    const std::vector<CellAccum>& cells() const noexcept { return m_cells; }

private:
    struct Slot { uint64_t key; uint32_t idx; };

    void rehash(size_t newCap)
    {
        std::vector<Slot> next(newCap, Slot{kEmptyCellKey, 0U});
        const size_t nextMask = newCap - 1ULL;
        for (const auto& s : m_slots) {
            if (s.key == kEmptyCellKey) continue;
            size_t pos = static_cast<size_t>(splitmix64(s.key)) & nextMask;
            while (next[pos].key != kEmptyCellKey) pos = (pos + 1ULL) & nextMask;
            next[pos] = s;
        }
        m_slots.swap(next);
        m_mask = nextMask;
    }

    std::vector<Slot> m_slots;
    size_t m_mask = 0;
    std::vector<CellAccum> m_cells;
};

void clusterActiveSubset(const float* rawVerts,
                         const std::vector<uint32_t>& activeTris,
                         const BoundingBox3f& bounds,
                         double cellSize,
                         uint32_t expectedTris,
                         std::vector<float>& outVertices,
                         std::vector<uint32_t>& outIndices)
{
    const double invCell = 1.0 / cellSize;
    FilteredCellTable table(static_cast<size_t>(std::max<uint32_t>(expectedTris / 2U, 1024U)));
    std::vector<uint32_t> rawIndices;
    rawIndices.reserve(static_cast<size_t>(expectedTris) * 3ULL);

    for (uint32_t t : activeTris) {
        const float* v = rawVerts + static_cast<size_t>(t) * 9ULL;
        const uint32_t i0 = table.addPoint(quantizeCellKey(v + 0, bounds, invCell), v[0], v[1], v[2]);
        const uint32_t i1 = table.addPoint(quantizeCellKey(v + 3, bounds, invCell), v[3], v[4], v[5]);
        const uint32_t i2 = table.addPoint(quantizeCellKey(v + 6, bounds, invCell), v[6], v[7], v[8]);
        if (i0 == i1 || i1 == i2 || i0 == i2) continue;
        rawIndices.push_back(i0);
        rawIndices.push_back(i1);
        rawIndices.push_back(i2);
    }

    const auto& cells = table.cells();
    constexpr uint32_t kUnused = std::numeric_limits<uint32_t>::max();
    std::vector<uint32_t> remap(cells.size(), kUnused);
    outVertices.clear();
    outVertices.reserve(cells.size() * 3ULL);
    outIndices.resize(rawIndices.size());

    uint32_t nextIdx = 0;
    for (size_t i = 0; i < rawIndices.size(); ++i) {
        const uint32_t oldIdx = rawIndices[i];
        uint32_t mapped = remap[oldIdx];
        if (mapped == kUnused) {
            mapped = nextIdx++;
            remap[oldIdx] = mapped;
            const CellAccum& acc = cells[oldIdx];
            const double invCount = 1.0 / static_cast<double>(acc.count);
            outVertices.push_back(std::clamp(static_cast<float>(acc.sx * invCount), bounds.min[0], bounds.max[0]));
            outVertices.push_back(std::clamp(static_cast<float>(acc.sy * invCount), bounds.min[1], bounds.max[1]));
            outVertices.push_back(std::clamp(static_cast<float>(acc.sz * invCount), bounds.min[2], bounds.max[2]));
        }
        outIndices[i] = mapped;
    }
}

} // namespace

DisplayLodMesh buildFilteredLod(const ImmutableRawMesh& raw,
                                const ScanBvh* bvh,
                                const BoundingBox3f* cropBox,
                                const std::vector<uint8_t>* hiddenFlags,
                                uint32_t targetMaxTriangles)
{
    const auto t0 = std::chrono::steady_clock::now();
    const bool hasCrop = (cropBox != nullptr && cropBox->valid);
    const bool hasHidden = (hiddenFlags != nullptr && !hiddenFlags->empty());
    if (!hasCrop && !hasHidden) return GridLodBuilder::build(raw, targetMaxTriangles);

    DisplayLodMesh lod;
    lod.sourceTriangleCount = raw.triangleCount();
    if (raw.empty()) return lod;

    const float* rawVerts = raw.vertexData();
    const uint64_t totalTris = raw.triangleCount();
    std::vector<uint32_t> candidates;
    const bool useBvh = (hasCrop && bvh != nullptr && !bvh->empty() && bvh->mesh().get() == &raw);
    if (useBvh) {
        QueryFilter f;
        f.hiddenFlags = hiddenFlags;
        bvh->queryBox(*cropBox, candidates, &f);
    }

    std::vector<uint32_t> activeTris;
    activeTris.reserve(useBvh ? candidates.size() : static_cast<size_t>(std::min<uint64_t>(totalTris, 1000000ULL)));
    BoundingBox3f activeBounds;

    auto tryAccept = [&](uint32_t t) {
        if (hasHidden && t < hiddenFlags->size() && (*hiddenFlags)[t] != 0U) return;
        const float* v = rawVerts + static_cast<size_t>(t) * 9ULL;
        if (hasCrop && (!pointInsideBox(v + 0, *cropBox) ||
                        !pointInsideBox(v + 3, *cropBox) ||
                        !pointInsideBox(v + 6, *cropBox))) {
            return;
        }
        expandBoundsTri(activeBounds, v);
        activeTris.push_back(t);
    };

    if (useBvh) { for (uint32_t t : candidates) tryAccept(t); }
    else { for (uint64_t t = 0; t < totalTris; ++t) tryAccept(static_cast<uint32_t>(t)); }

    lod.bounds = activeBounds;
    if (activeTris.empty()) {
        lod.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return lod;
    }

    const uint32_t budget = std::max<uint32_t>(targetMaxTriangles, 64U);
    if (activeTris.size() <= static_cast<size_t>(budget)) {
        lod.vertices.reserve(activeTris.size() * 9ULL);
        lod.indices.reserve(activeTris.size() * 3ULL);
        uint32_t vIdx = 0;
        for (uint32_t t : activeTris) {
            const float* v = rawVerts + static_cast<size_t>(t) * 9ULL;
            lod.vertices.insert(lod.vertices.end(), v, v + 9);
            lod.indices.push_back(vIdx++);
            lod.indices.push_back(vIdx++);
            lod.indices.push_back(vIdx++);
        }
        lod.lodTriangleCount = activeTris.size();
        lod.wasDecimated = false;
        lod.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return lod;
    }

    const size_t stride = std::max<size_t>(1ULL, activeTris.size() / std::min<size_t>(activeTris.size(), 16384ULL));
    double areaSum = 0.0;
    size_t sampled = 0;
    for (size_t i = 0; i < activeTris.size(); i += stride) {
        const float* v = rawVerts + static_cast<size_t>(activeTris[i]) * 9ULL;
        const Eigen::Vector3d e1(double(v[3]) - double(v[0]), double(v[4]) - double(v[1]), double(v[5]) - double(v[2]));
        const Eigen::Vector3d e2(double(v[6]) - double(v[0]), double(v[7]) - double(v[1]), double(v[8]) - double(v[2]));
        areaSum += 0.5 * e1.cross(e2).norm();
        ++sampled;
    }
    const double area = (sampled > 0) ? (areaSum * static_cast<double>(activeTris.size()) / static_cast<double>(sampled)) : 0.0;
    const double maxExt = std::max<double>(static_cast<double>(activeBounds.maxExtent()), 1e-6);
    const double minCell = maxExt / static_cast<double>(kMaxGridCoord);
    double cellSize = (area > 1e-12)
        ? std::sqrt((2.0 * area) / (0.85 * static_cast<double>(budget)))
        : (maxExt / std::sqrt(static_cast<double>(budget)));
    cellSize = std::max(cellSize, minCell);

    for (int attempt = 0; attempt < 3; ++attempt) {
        clusterActiveSubset(rawVerts, activeTris, activeBounds, cellSize, budget, lod.vertices, lod.indices);
        const uint64_t emitted = lod.indices.size() / 3ULL;
        if (emitted > 0 && emitted <= static_cast<uint64_t>(budget)) break;
        if (emitted > static_cast<uint64_t>(budget)) {
            cellSize = std::max(cellSize * std::sqrt(static_cast<double>(emitted) / (0.80 * static_cast<double>(budget))), minCell);
        } else if (cellSize > minCell * 2.0) {
            cellSize = std::max(cellSize * 0.5, minCell);
        } else {
            break;
        }
    }

    const uint64_t finalTris = lod.indices.size() / 3ULL;
    if (finalTris == 0ULL || finalTris > static_cast<uint64_t>(budget)) {
        const size_t step = std::max<size_t>(1ULL, (activeTris.size() + budget - 1ULL) / budget);
        lod.vertices.clear();
        lod.indices.clear();
        uint32_t vIdx = 0;
        for (size_t i = 0; i < activeTris.size(); i += step) {
            const float* v = rawVerts + static_cast<size_t>(activeTris[i]) * 9ULL;
            lod.vertices.insert(lod.vertices.end(), v, v + 9);
            lod.indices.push_back(vIdx++);
            lod.indices.push_back(vIdx++);
            lod.indices.push_back(vIdx++);
        }
    }

    lod.lodTriangleCount = lod.indices.size() / 3ULL;
    lod.cellSizeMm = static_cast<float>(cellSize);
    lod.wasDecimated = true;
    lod.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return lod;
}

} // namespace TubeCAD::Scan
