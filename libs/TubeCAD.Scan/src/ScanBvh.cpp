// libs/TubeCAD.Scan/src/ScanBvh.cpp
// Pure C++17 12-Bin SAH BVH builder (iterative + parallel top-level subtrees).

#include <TubeCAD/Scan/ScanBvh.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <queue>
#include <thread>
#include <utility>

namespace TubeCAD::Scan {

namespace {

constexpr uint32_t kLeafSize = 16U;
constexpr uint32_t kMaxDepth = 64U;
constexpr int kNumBins = 12;
constexpr size_t kParallelBuildThreshold = 200000ULL;
constexpr uint32_t kMinParallelSubtree = 32768U;
constexpr uint32_t kThreeAxisThreshold = 512U;

struct Aabb3f {
    float bmin[3];
    float bmax[3];

    static Aabb3f empty() noexcept
    {
        constexpr float inf = std::numeric_limits<float>::infinity();
        return {{inf, inf, inf}, {-inf, -inf, -inf}};
    }

    void expand(const Aabb3f& o) noexcept
    {
        if (o.bmin[0] < bmin[0]) bmin[0] = o.bmin[0]; if (o.bmax[0] > bmax[0]) bmax[0] = o.bmax[0];
        if (o.bmin[1] < bmin[1]) bmin[1] = o.bmin[1]; if (o.bmax[1] > bmax[1]) bmax[1] = o.bmax[1];
        if (o.bmin[2] < bmin[2]) bmin[2] = o.bmin[2]; if (o.bmax[2] > bmax[2]) bmax[2] = o.bmax[2];
    }

    void expandPoint(float x, float y, float z) noexcept
    {
        if (x < bmin[0]) bmin[0] = x; if (x > bmax[0]) bmax[0] = x;
        if (y < bmin[1]) bmin[1] = y; if (y > bmax[1]) bmax[1] = y;
        if (z < bmin[2]) bmin[2] = z; if (z > bmax[2]) bmax[2] = z;
    }

    float halfArea() const noexcept
    {
        const float dx = bmax[0] - bmin[0], dy = bmax[1] - bmin[1], dz = bmax[2] - bmin[2];
        if (dx < 0.0f || dy < 0.0f || dz < 0.0f) return 0.0f;
        return dx * dy + dy * dz + dz * dx;
    }
};

struct TriPrim {
    Aabb3f box;
    float cx, cy, cz;
    uint32_t triIdx;
};

struct SahBin {
    Aabb3f box = Aabb3f::empty();
    uint32_t count = 0;
};

struct BuildTask {
    uint32_t nodeIdx = 0;
    uint32_t first = 0;
    uint32_t count = 0;
    uint32_t depth = 0;
    Aabb3f geomBox = Aabb3f::empty();
    Aabb3f centBox = Aabb3f::empty();
    bool operator<(const BuildTask& rhs) const noexcept { return count < rhs.count; }
};

inline float primCentroidAxis(const TriPrim& p, int axis) noexcept
{
    return (axis == 0) ? p.cx : ((axis == 1) ? p.cy : p.cz);
}

void evalAxisSah(const SahBin bins[kNumBins], int axis,
                 float& bestCost, int& bestAxis, int& bestSplit) noexcept
{
    float leftArea[kNumBins - 1];
    uint32_t leftCount[kNumBins - 1];
    Aabb3f lBox = Aabb3f::empty();
    uint32_t lCnt = 0;
    for (int s = 0; s < kNumBins - 1; ++s) {
        lCnt += bins[s].count;
        if (bins[s].count > 0U) lBox.expand(bins[s].box);
        leftCount[s] = lCnt;
        leftArea[s] = lBox.halfArea();
    }
    Aabb3f rBox = Aabb3f::empty();
    uint32_t rCnt = 0;
    for (int s = kNumBins - 2; s >= 0; --s) {
        rCnt += bins[s + 1].count;
        if (bins[s + 1].count > 0U) rBox.expand(bins[s + 1].box);
        if (leftCount[s] == 0U || rCnt == 0U) continue;
        const float cost = static_cast<float>(leftCount[s]) * leftArea[s] +
                           static_cast<float>(rCnt) * rBox.halfArea();
        if (cost < bestCost) {
            bestCost = cost;
            bestAxis = axis;
            bestSplit = s;
        }
    }
}

bool splitRangeSah(std::vector<TriPrim>& prims,
                   uint32_t first,
                   uint32_t count,
                   uint32_t depth,
                   const Aabb3f& geomBox,
                   const Aabb3f& centBox,
                   BvhNode& outNode,
                   uint32_t& outMid,
                   Aabb3f& outLeftGeom,
                   Aabb3f& outLeftCent,
                   Aabb3f& outRightGeom,
                   Aabb3f& outRightCent) noexcept
{
    for (int a = 0; a < 3; ++a) {
        outNode.boundsMin[a] = geomBox.bmin[a];
        outNode.boundsMax[a] = geomBox.bmax[a];
    }
    if (count <= kLeafSize || depth >= kMaxDepth) {
        outNode.leftFirst = first;
        outNode.triCount = count;
        return false;
    }

    const uint32_t end = first + count;
    int bestAxis = -1;
    int bestSplit = -1;
    float bestCost = std::numeric_limits<float>::infinity();
    float scale[3] = {0.0f, 0.0f, 0.0f};

    if (count <= kThreeAxisThreshold) {
        SahBin bins[3][kNumBins];
        bool active[3] = {false, false, false};
        for (int a = 0; a < 3; ++a) {
            const float ext = centBox.bmax[a] - centBox.bmin[a];
            if (std::isfinite(ext) && ext > 1e-7f) {
                active[a] = true;
                scale[a] = static_cast<float>(kNumBins) / ext;
            }
        }
        if (active[0] || active[1] || active[2]) {
            for (uint32_t i = first; i < end; ++i) {
                const TriPrim& p = prims[i];
                for (int a = 0; a < 3; ++a) {
                    if (!active[a]) continue;
                    const float rb = (primCentroidAxis(p, a) - centBox.bmin[a]) * scale[a];
                    const int b = std::isfinite(rb) ? std::clamp(static_cast<int>(rb), 0, kNumBins - 1) : 0;
                    bins[a][b].count += 1U;
                    bins[a][b].box.expand(p.box);
                }
            }
            for (int a = 0; a < 3; ++a) {
                if (active[a]) evalAxisSah(bins[a], a, bestCost, bestAxis, bestSplit);
            }
        }
    } else {
        int axis = 0;
        float ext = centBox.bmax[0] - centBox.bmin[0];
        const float ey = centBox.bmax[1] - centBox.bmin[1];
        const float ez = centBox.bmax[2] - centBox.bmin[2];
        if (ey > ext) { ext = ey; axis = 1; }
        if (ez > ext) { ext = ez; axis = 2; }
        if (std::isfinite(ext) && ext > 1e-7f) {
            scale[axis] = static_cast<float>(kNumBins) / ext;
            const float axisMin = centBox.bmin[axis];
            const float axisScale = scale[axis];
            SahBin bins[kNumBins];
            for (uint32_t i = first; i < end; ++i) {
                const TriPrim& p = prims[i];
                const float rb = (primCentroidAxis(p, axis) - axisMin) * axisScale;
                const int b = std::isfinite(rb) ? std::clamp(static_cast<int>(rb), 0, kNumBins - 1) : 0;
                bins[b].count += 1U;
                bins[b].box.expand(p.box);
            }
            evalAxisSah(bins, axis, bestCost, bestAxis, bestSplit);
        }
    }

    outLeftGeom = Aabb3f::empty();
    outLeftCent = Aabb3f::empty();
    outRightGeom = Aabb3f::empty();
    outRightCent = Aabb3f::empty();

    uint32_t mid = first;
    if (bestAxis >= 0) {
        const float axisMin = centBox.bmin[bestAxis];
        const float axisScale = scale[bestAxis];
        uint32_t i = first;
        uint32_t j = end;
        while (i < j) {
            const TriPrim& p = prims[i];
            const float rb = (primCentroidAxis(p, bestAxis) - axisMin) * axisScale;
            const int b = std::isfinite(rb) ? std::clamp(static_cast<int>(rb), 0, kNumBins - 1) : 0;
            if (b <= bestSplit) {
                outLeftGeom.expand(p.box);
                outLeftCent.expandPoint(p.cx, p.cy, p.cz);
                ++i;
            } else {
                --j;
                outRightGeom.expand(p.box);
                outRightCent.expandPoint(p.cx, p.cy, p.cz);
                std::swap(prims[i], prims[j]);
            }
        }
        mid = i;
    }

    if (mid == first || mid == end) {
        mid = first + (count / 2U);
        outLeftGeom = Aabb3f::empty();
        outLeftCent = Aabb3f::empty();
        outRightGeom = Aabb3f::empty();
        outRightCent = Aabb3f::empty();
        for (uint32_t i = first; i < mid; ++i) {
            outLeftGeom.expand(prims[i].box);
            outLeftCent.expandPoint(prims[i].cx, prims[i].cy, prims[i].cz);
        }
        for (uint32_t i = mid; i < end; ++i) {
            outRightGeom.expand(prims[i].box);
            outRightCent.expandPoint(prims[i].cx, prims[i].cy, prims[i].cz);
        }
    }

    outNode.triCount = 0U;
    outMid = mid;
    return true;
}

void buildSubtreeIterative(std::vector<TriPrim>& prims,
                           const BuildTask& root,
                           std::vector<BvhNode>& outNodes)
{
    outNodes.clear();
    outNodes.reserve(std::max<size_t>(2ULL, static_cast<size_t>(root.count) / 6ULL + 16ULL));
    outNodes.emplace_back();

    BuildTask stack[kMaxDepth + 8U];
    int sp = 0;
    stack[sp++] = BuildTask{0U, root.first, root.count, root.depth, root.geomBox, root.centBox};

    while (sp > 0) {
        const BuildTask task = stack[--sp];
        uint32_t mid = 0;
        BvhNode built;
        Aabb3f lG, lC, rG, rC;
        if (!splitRangeSah(prims, task.first, task.count, task.depth, task.geomBox, task.centBox,
                           built, mid, lG, lC, rG, rC)) {
            outNodes[task.nodeIdx] = built;
            continue;
        }
        const uint32_t leftIdx = static_cast<uint32_t>(outNodes.size());
        built.leftFirst = leftIdx;
        outNodes[task.nodeIdx] = built;
        outNodes.emplace_back();
        outNodes.emplace_back();

        const uint32_t lCnt = mid - task.first;
        const uint32_t rCnt = (task.first + task.count) - mid;
        if (lCnt >= rCnt) {
            stack[sp++] = BuildTask{leftIdx, task.first, lCnt, task.depth + 1U, lG, lC};
            stack[sp++] = BuildTask{leftIdx + 1U, mid, rCnt, task.depth + 1U, rG, rC};
        } else {
            stack[sp++] = BuildTask{leftIdx + 1U, mid, rCnt, task.depth + 1U, rG, rC};
            stack[sp++] = BuildTask{leftIdx, task.first, lCnt, task.depth + 1U, lG, lC};
        }
    }
}

} // namespace

ScanBvh::ScanBvh(std::shared_ptr<const ImmutableRawMesh> mesh,
                 std::vector<BvhNode> nodes,
                 std::vector<uint32_t> triIndices,
                 double buildTimeMs,
                 unsigned buildThreadCount) noexcept
    : m_mesh(std::move(mesh))
    , m_nodes(std::move(nodes))
    , m_triIndices(std::move(triIndices))
    , m_buildTimeMs(buildTimeMs)
    , m_buildThreadCount(buildThreadCount)
{
}

ScanBvh::ScanBvh(std::shared_ptr<const ImmutableRawMesh> mesh,
                 const BvhNode* mappedNodes,
                 size_t nodeCount,
                 const uint32_t* mappedTriIndices,
                 size_t triIndexCount,
                 double buildTimeMs,
                 std::shared_ptr<const void> mappingKeepAlive) noexcept
    : m_mesh(std::move(mesh))
    , m_mappedNodes(mappedNodes)
    , m_mappedNodeCount(nodeCount)
    , m_mappedTriIndices(mappedTriIndices)
    , m_mappedTriCount(triIndexCount)
    , m_mappingKeepAlive(std::move(mappingKeepAlive))
    , m_buildTimeMs(buildTimeMs)
{
}

std::shared_ptr<const ScanBvh> ScanBvh::fromMappedReadOnlyView(
    std::shared_ptr<const ImmutableRawMesh> mesh,
    const BvhNode* mappedNodes,
    size_t nodeCount,
    const uint32_t* mappedTriIndices,
    size_t triIndexCount,
    double buildTimeMs,
    std::shared_ptr<const void> mappingKeepAlive)
{
    if (!mesh || mesh->empty() || !mappedNodes || nodeCount == 0ULL ||
        !mappedTriIndices || triIndexCount != mesh->triangleCount()) {
        return nullptr;
    }
    return std::shared_ptr<const ScanBvh>(new ScanBvh(
        std::move(mesh),
        mappedNodes,
        nodeCount,
        mappedTriIndices,
        triIndexCount,
        buildTimeMs,
        std::move(mappingKeepAlive)));
}

std::shared_ptr<const ScanBvh> ScanBvh::build(std::shared_ptr<const ImmutableRawMesh> mesh)
{
    return build(std::move(mesh), ScanBvhBuildOptions{});
}

std::shared_ptr<const ScanBvh> ScanBvh::build(std::shared_ptr<const ImmutableRawMesh> mesh,
                                              const ScanBvhBuildOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    if (!mesh || mesh->empty() ||
        mesh->triangleCount() > static_cast<uint64_t>((std::numeric_limits<uint32_t>::max() / 2U) - 16U)) {
        return std::shared_ptr<const ScanBvh>(new ScanBvh(std::move(mesh), {}, {}, 0.0, 1U));
    }

    const uint32_t triCount = static_cast<uint32_t>(mesh->triangleCount());
    const float* verts = mesh->vertexData();
    std::vector<TriPrim> prims(triCount);

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    (void)opts;
    const unsigned numThreads = 1U;
#else
    unsigned numThreads = 1U;
    if (!opts.forceSingleThread) {
        if (opts.requestedThreads > 0U) {
            numThreads = std::clamp(opts.requestedThreads, 1U, 16U);
        } else if (triCount >= kParallelBuildThreshold) {
            const unsigned hw = std::thread::hardware_concurrency();
            numThreads = std::clamp(hw == 0U ? 4U : hw, 1U, 16U);
        }
    }
#endif

    std::vector<Aabb3f> chunkGeom(numThreads, Aabb3f::empty());
    std::vector<Aabb3f> chunkCent(numThreads, Aabb3f::empty());

    auto fillChunk = [&](unsigned tid, uint32_t begin, uint32_t end) {
        Aabb3f gBox = Aabb3f::empty();
        Aabb3f cBox = Aabb3f::empty();
        for (uint32_t t = begin; t < end; ++t) {
            const float* v = verts + static_cast<size_t>(t) * 9ULL;
            TriPrim& p = prims[t];
            p.box.bmin[0] = std::min(v[0], std::min(v[3], v[6]));
            p.box.bmin[1] = std::min(v[1], std::min(v[4], v[7]));
            p.box.bmin[2] = std::min(v[2], std::min(v[5], v[8]));
            p.box.bmax[0] = std::max(v[0], std::max(v[3], v[6]));
            p.box.bmax[1] = std::max(v[1], std::max(v[4], v[7]));
            p.box.bmax[2] = std::max(v[2], std::max(v[5], v[8]));
            p.cx = 0.5f * (p.box.bmin[0] + p.box.bmax[0]);
            p.cy = 0.5f * (p.box.bmin[1] + p.box.bmax[1]);
            p.cz = 0.5f * (p.box.bmin[2] + p.box.bmax[2]);
            p.triIdx = t;
            gBox.expand(p.box);
            cBox.expandPoint(p.cx, p.cy, p.cz);
        }
        chunkGeom[tid] = gBox;
        chunkCent[tid] = cBox;
    };

    if (numThreads > 1U) {
        std::vector<std::thread> workers;
        workers.reserve(numThreads);
        const uint64_t triCount64 = static_cast<uint64_t>(triCount);
        const uint64_t chunk = (triCount64 + static_cast<uint64_t>(numThreads) - 1ULL) / static_cast<uint64_t>(numThreads);
        for (unsigned i = 0; i < numThreads; ++i) {
            const uint64_t b = std::min(triCount64, static_cast<uint64_t>(i) * chunk);
            const uint64_t e = std::min(triCount64, b + chunk);
            if (b < e) workers.emplace_back(fillChunk, i, static_cast<uint32_t>(b), static_cast<uint32_t>(e));
        }
        for (auto& w : workers) w.join();
    } else {
        fillChunk(0U, 0U, triCount);
    }

    Aabb3f rootGeom = Aabb3f::empty();
    Aabb3f rootCent = Aabb3f::empty();
    for (unsigned i = 0; i < numThreads; ++i) {
        rootGeom.expand(chunkGeom[i]);
        rootCent.expand(chunkCent[i]);
    }

    std::vector<BvhNode> nodes;
    const BuildTask rootTask{0U, 0U, triCount, 0U, rootGeom, rootCent};

    if (numThreads == 1U) {
        buildSubtreeIterative(prims, rootTask, nodes);
    } else {
        nodes.emplace_back();
        std::priority_queue<BuildTask> frontier;
        frontier.push(rootTask);
        const size_t targetTasks = static_cast<size_t>(numThreads) * 2ULL;
        const uint32_t minSubtree = (opts.requestedThreads > 1U)
            ? std::min<uint32_t>(kMinParallelSubtree, std::max<uint32_t>(kLeafSize * 2U, triCount / (numThreads * 2U)))
            : kMinParallelSubtree;

        while (!frontier.empty() && frontier.size() < targetTasks &&
               frontier.top().count >= minSubtree) {
            const BuildTask top = frontier.top();
            frontier.pop();
            uint32_t mid = 0;
            BvhNode built;
            Aabb3f lG, lC, rG, rC;
            if (!splitRangeSah(prims, top.first, top.count, top.depth, top.geomBox, top.centBox,
                               built, mid, lG, lC, rG, rC)) {
                nodes[top.nodeIdx] = built;
                continue;
            }
            const uint32_t leftIdx = static_cast<uint32_t>(nodes.size());
            built.leftFirst = leftIdx;
            nodes[top.nodeIdx] = built;
            nodes.emplace_back();
            nodes.emplace_back();
            frontier.push(BuildTask{leftIdx, top.first, mid - top.first, top.depth + 1U, lG, lC});
            frontier.push(BuildTask{leftIdx + 1U, mid, (top.first + top.count) - mid, top.depth + 1U, rG, rC});
        }

        std::vector<BuildTask> tasks;
        tasks.reserve(frontier.size());
        while (!frontier.empty()) { tasks.push_back(frontier.top()); frontier.pop(); }

        std::vector<std::vector<BvhNode>> subTrees(tasks.size());
        std::atomic<size_t> nextTask{0};
        std::vector<std::thread> workers;
        workers.reserve(numThreads);
        for (unsigned w = 0; w < numThreads; ++w) {
            workers.emplace_back([&]() {
                while (true) {
                    const size_t idx = nextTask.fetch_add(1, std::memory_order_relaxed);
                    if (idx >= tasks.size()) break;
                    buildSubtreeIterative(prims, tasks[idx], subTrees[idx]);
                }
            });
        }
        for (auto& w : workers) w.join();

        size_t totalNodes = nodes.size();
        for (const auto& sub : subTrees) if (sub.size() > 1ULL) totalNodes += (sub.size() - 1ULL);
        nodes.reserve(totalNodes);

        for (size_t i = 0; i < tasks.size(); ++i) {
            const auto& sub = subTrees[i];
            if (sub.empty()) continue;
            if (sub.size() == 1ULL) { nodes[tasks[i].nodeIdx] = sub[0]; continue; }
            const uint32_t delta = static_cast<uint32_t>(nodes.size()) - 1U;
            BvhNode rootCopy = sub[0];
            if (!rootCopy.isLeaf()) rootCopy.leftFirst += delta;
            nodes[tasks[i].nodeIdx] = rootCopy;
            for (size_t k = 1; k < sub.size(); ++k) {
                BvhNode n = sub[k];
                if (!n.isLeaf()) n.leftFirst += delta;
                nodes.push_back(n);
            }
        }
    }

    std::vector<uint32_t> triIndices(triCount);
    for (uint32_t i = 0; i < triCount; ++i) triIndices[i] = prims[i].triIdx;

    const double buildMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return std::shared_ptr<const ScanBvh>(
        new ScanBvh(std::move(mesh), std::move(nodes), std::move(triIndices), buildMs, numThreads));
}

} // namespace TubeCAD::Scan
