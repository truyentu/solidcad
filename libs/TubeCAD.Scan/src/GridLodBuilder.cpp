// libs/TubeCAD.Scan/src/GridLodBuilder.cpp
// Pure C++17 O(N) spatial-grid vertex clustering LOD builder.

#include <TubeCAD/Scan/GridLodBuilder.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace TubeCAD::Scan {

namespace {

constexpr uint64_t kEmptyKey = ~uint64_t{0};
constexpr uint32_t kMaxGridCoord = 2000000U; // Fits cleanly inside 21 bits (0..2,097,151)

inline uint64_t packCellKey(uint32_t ix, uint32_t iy, uint32_t iz) noexcept
{
    return (static_cast<uint64_t>(ix) << 42) |
           (static_cast<uint64_t>(iy) << 21) |
           static_cast<uint64_t>(iz);
}

inline uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

inline uint32_t quantizeCoord(float v, float minV, double invCellSize) noexcept
{
    const double shifted = (static_cast<double>(v) - static_cast<double>(minV)) * invCellSize;
    if (!std::isfinite(shifted) || shifted <= 0.0) return 0U;
    if (shifted >= static_cast<double>(kMaxGridCoord)) return kMaxGridCoord;
    return static_cast<uint32_t>(shifted);
}

struct CellAccum {
    double sx = 0.0;
    double sy = 0.0;
    double sz = 0.0;
    uint32_t count = 0;
};

class FlatCellTable {
public:
    explicit FlatCellTable(size_t initialExpectedCells)
    {
        size_t cap = 1024;
        const size_t wanted = std::max<size_t>(1024, initialExpectedCells * 2);
        while (cap < wanted) {
            cap <<= 1;
        }
        m_slots.assign(cap, Slot{kEmptyKey, 0U});
        m_mask = cap - 1;
        m_cells.reserve(std::min<size_t>(initialExpectedCells, 1000000));
    }

    uint32_t addPoint(uint64_t key, float x, float y, float z)
    {
        if ((m_cells.size() + 1) * 10 > m_slots.size() * 6) {
            rehash(m_slots.size() * 2);
        }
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
            if (existing == kEmptyKey) {
                const uint32_t idx = static_cast<uint32_t>(m_cells.size());
                m_slots[slot] = Slot{key, idx};
                m_cells.push_back(CellAccum{static_cast<double>(x), static_cast<double>(y), static_cast<double>(z), 1U});
                return idx;
            }
            slot = (slot + 1) & m_mask;
        }
    }

    void addTwoPointsSameKey(uint64_t key, float x0, float y0, float z0, float x1, float y1, float z1)
    {
        const uint32_t idx = addPoint(key, x0, y0, z0);
        CellAccum& acc = m_cells[idx];
        acc.sx += static_cast<double>(x1);
        acc.sy += static_cast<double>(y1);
        acc.sz += static_cast<double>(z1);
        ++acc.count;
    }

    void addThreePointsSameKey(uint64_t key, const float v[9])
    {
        const uint32_t idx = addPoint(key, v[0], v[1], v[2]);
        CellAccum& acc = m_cells[idx];
        acc.sx += static_cast<double>(v[3]) + static_cast<double>(v[6]);
        acc.sy += static_cast<double>(v[4]) + static_cast<double>(v[7]);
        acc.sz += static_cast<double>(v[5]) + static_cast<double>(v[8]);
        acc.count += 2U;
    }

    const std::vector<CellAccum>& cells() const noexcept { return m_cells; }

private:
    struct Slot {
        uint64_t key;
        uint32_t idx;
    };

    void rehash(size_t newCap)
    {
        std::vector<Slot> next(newCap, Slot{kEmptyKey, 0U});
        const size_t nextMask = newCap - 1;
        for (const auto& s : m_slots) {
            if (s.key == kEmptyKey) continue;
            size_t pos = static_cast<size_t>(splitmix64(s.key)) & nextMask;
            while (next[pos].key != kEmptyKey) {
                pos = (pos + 1) & nextMask;
            }
            next[pos] = s;
        }
        m_slots.swap(next);
        m_mask = nextMask;
    }

    std::vector<Slot> m_slots;
    size_t m_mask = 0;
    std::vector<CellAccum> m_cells;
};

double estimateSurfaceArea(const ImmutableRawMesh& raw) noexcept
{
    const uint64_t triCount = raw.triangleCount();
    if (triCount == 0) return 0.0;
    const float* verts = raw.vertexData();
    const uint64_t stride = std::max<uint64_t>(1ULL, triCount / std::min<uint64_t>(triCount, 16384ULL));
    double areaSum = 0.0;
    uint64_t sampled = 0;
    for (uint64_t t = 0; t < triCount; t += stride) {
        const float* v = verts + t * 9ULL;
        const double e1x = double(v[3]) - double(v[0]), e1y = double(v[4]) - double(v[1]), e1z = double(v[5]) - double(v[2]);
        const double e2x = double(v[6]) - double(v[0]), e2y = double(v[7]) - double(v[1]), e2z = double(v[8]) - double(v[2]);
        const double cx = e1y * e2z - e1z * e2y, cy = e1z * e2x - e1x * e2z, cz = e1x * e2y - e1y * e2x;
        areaSum += 0.5 * std::sqrt(cx * cx + cy * cy + cz * cz);
        ++sampled;
    }
    return (sampled > 0) ? (areaSum * (static_cast<double>(triCount) / static_cast<double>(sampled))) : 0.0;
}

inline uint64_t quantizeVertexKey(const float* p, const BoundingBox3f& b, double invCell) noexcept
{
    return packCellKey(quantizeCoord(p[0], b.min[0], invCell),
                       quantizeCoord(p[1], b.min[1], invCell),
                       quantizeCoord(p[2], b.min[2], invCell));
}

void clusterPass(const ImmutableRawMesh& raw, double cellSize, uint32_t expectedTriangles,
                 std::vector<float>& outVertices, std::vector<uint32_t>& outIndices)
{
    const BoundingBox3f& b = raw.bounds();
    const double invCell = 1.0 / cellSize;
    const uint64_t triCount = raw.triangleCount();
    const float* verts = raw.vertexData();

    FlatCellTable table(static_cast<size_t>(std::max<uint32_t>(expectedTriangles / 2U, 1024U)));
    std::vector<uint32_t> rawIndices;
    rawIndices.reserve(static_cast<size_t>(expectedTriangles) * 3ULL);

    for (uint64_t t = 0; t < triCount; ++t) {
        const float* v = verts + t * 9ULL;
        const uint64_t k0 = quantizeVertexKey(v + 0, b, invCell);
        const uint64_t k1 = quantizeVertexKey(v + 3, b, invCell);
        const uint64_t k2 = quantizeVertexKey(v + 6, b, invCell);

        if (k0 == k1 && k1 == k2) { table.addThreePointsSameKey(k0, v); continue; }
        if (k0 == k1) { table.addTwoPointsSameKey(k0, v[0], v[1], v[2], v[3], v[4], v[5]); table.addPoint(k2, v[6], v[7], v[8]); continue; }
        if (k1 == k2) { table.addPoint(k0, v[0], v[1], v[2]); table.addTwoPointsSameKey(k1, v[3], v[4], v[5], v[6], v[7], v[8]); continue; }
        if (k0 == k2) { table.addTwoPointsSameKey(k0, v[0], v[1], v[2], v[6], v[7], v[8]); table.addPoint(k1, v[3], v[4], v[5]); continue; }

        rawIndices.push_back(table.addPoint(k0, v[0], v[1], v[2]));
        rawIndices.push_back(table.addPoint(k1, v[3], v[4], v[5]));
        rawIndices.push_back(table.addPoint(k2, v[6], v[7], v[8]));
    }

    const auto& cells = table.cells();
    constexpr uint32_t kUnused = std::numeric_limits<uint32_t>::max();
    std::vector<uint32_t> remap(cells.size(), kUnused);
    outVertices.clear();
    outVertices.reserve(cells.size() * 3ULL);
    outIndices.resize(rawIndices.size());

    uint32_t nextCompact = 0;
    for (size_t i = 0; i < rawIndices.size(); ++i) {
        const uint32_t oldIdx = rawIndices[i];
        uint32_t mapped = remap[oldIdx];
        if (mapped == kUnused) {
            mapped = nextCompact++;
            remap[oldIdx] = mapped;
            const CellAccum& acc = cells[oldIdx];
            const double invCount = 1.0 / static_cast<double>(acc.count);
            outVertices.push_back(std::clamp(static_cast<float>(acc.sx * invCount), b.min[0], b.max[0]));
            outVertices.push_back(std::clamp(static_cast<float>(acc.sy * invCount), b.min[1], b.max[1]));
            outVertices.push_back(std::clamp(static_cast<float>(acc.sz * invCount), b.min[2], b.max[2]));
        }
        outIndices[i] = mapped;
    }
}

void buildStridedFallback(const ImmutableRawMesh& raw,
                          uint32_t targetMaxTriangles,
                          std::vector<float>& outVertices,
                          std::vector<uint32_t>& outIndices)
{
    const uint64_t triCount = raw.triangleCount();
    const uint64_t stride = std::max<uint64_t>(1ULL, (triCount + targetMaxTriangles - 1ULL) / targetMaxTriangles);
    const float* verts = raw.vertexData();

    outVertices.clear();
    outIndices.clear();
    uint32_t vIdx = 0;
    for (uint64_t t = 0; t < triCount; t += stride) {
        const float* v = verts + t * 9ULL;
        outVertices.insert(outVertices.end(), v, v + 9);
        outIndices.push_back(vIdx++);
        outIndices.push_back(vIdx++);
        outIndices.push_back(vIdx++);
    }
}

} // namespace

DisplayLodMesh GridLodBuilder::build(const ImmutableRawMesh& raw, uint32_t targetMaxTriangles)
{
    const auto t0 = std::chrono::steady_clock::now();

    DisplayLodMesh lod;
    lod.bounds = raw.bounds();
    lod.sourceTriangleCount = raw.triangleCount();

    if (raw.empty()) {
        return lod;
    }

    const uint32_t budget = std::max<uint32_t>(targetMaxTriangles, 64U);
    if (raw.triangleCount() <= static_cast<uint64_t>(budget)) {
        lod.vertices.assign(raw.vertexData(), raw.vertexData() + raw.vertexFloatCount());
        const uint32_t vCount = static_cast<uint32_t>(raw.vertexCount());
        lod.indices.resize(vCount);
        for (uint32_t i = 0; i < vCount; ++i) lod.indices[i] = i;
        lod.lodTriangleCount = raw.triangleCount();
        lod.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return lod;
    }

    const double maxExtent = std::max<double>(static_cast<double>(raw.bounds().maxExtent()), 1e-6);
    const double minCellSize = maxExtent / static_cast<double>(kMaxGridCoord);
    const double area = estimateSurfaceArea(raw);
    double cellSize = (area > 1e-12)
        ? std::sqrt((2.0 * area) / (0.85 * static_cast<double>(budget)))
        : (maxExtent / std::sqrt(static_cast<double>(budget)));
    cellSize = std::max(cellSize, minCellSize);

    for (int attempt = 0; attempt < 3; ++attempt) {
        clusterPass(raw, cellSize, budget, lod.vertices, lod.indices);
        const uint64_t emittedTris = lod.indices.size() / 3ULL;
        if (emittedTris > 0 && emittedTris <= static_cast<uint64_t>(budget)) break;
        if (emittedTris > static_cast<uint64_t>(budget)) {
            cellSize = std::max(cellSize * std::sqrt(static_cast<double>(emittedTris) / (0.80 * static_cast<double>(budget))), minCellSize);
        } else if (cellSize > minCellSize * 2.0) {
            cellSize = std::max(cellSize * 0.5, minCellSize);
        } else {
            break;
        }
    }

    const uint64_t finalTris = lod.indices.size() / 3ULL;
    if (finalTris == 0ULL || finalTris > static_cast<uint64_t>(budget)) {
        buildStridedFallback(raw, budget, lod.vertices, lod.indices);
    }
    lod.lodTriangleCount = lod.indices.size() / 3ULL;
    lod.cellSizeMm = static_cast<float>(cellSize);
    lod.wasDecimated = true;
    lod.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return lod;
}

} // namespace TubeCAD::Scan
