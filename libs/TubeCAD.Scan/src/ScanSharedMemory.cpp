// libs/TubeCAD.Scan/src/ScanSharedMemory.cpp
// Layer 1 Zero-Copy OS Read-Only Shared Memory for ImmutableRawMesh + ScanBvh (ZERO VTK/Qt/OCCT).
#include <TubeCAD/Scan/ScanSharedMemory.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <chrono>
#include <cstring>
#include <limits>

namespace TubeCAD::Scan {

namespace {

#ifdef _WIN32
constexpr uint64_t kScanShmMagic = 0x314D48534E414354ULL; // "TCANSHM1"
constexpr uint32_t kScanShmVersion = 1U;
constexpr uint32_t kFlagWasBinary = 1U << 0;
constexpr uint32_t kFlagBoundsValid = 1U << 1;

struct alignas(64) ScanShmHeaderV1 {
    uint64_t magic = kScanShmMagic;
    uint32_t version = kScanShmVersion;
    uint32_t flags = 0U;
    uint64_t totalByteSize = 0ULL;
    uint64_t contentDigest64 = 0ULL;
    uint64_t fileSizeBytes = 0ULL;
    uint64_t skippedNonFinite = 0ULL;
    float boundsMin[3] = {0.0f, 0.0f, 0.0f};
    float boundsMax[3] = {0.0f, 0.0f, 0.0f};
    uint64_t triangleCount = 0ULL;
    uint64_t bvhNodeCount = 0ULL;
    uint64_t bvhTriIndexCount = 0ULL;
    double bvhBuildTimeMs = 0.0;
    uint64_t verticesOffsetBytes = 0ULL;
    uint64_t normalsOffsetBytes = 0ULL;
    uint64_t bvhNodesOffsetBytes = 0ULL;
    uint64_t bvhTriIndicesOffsetBytes = 0ULL;
};

constexpr uint64_t alignUp64(uint64_t v) noexcept
{
    return (v + 63ULL) & ~63ULL;
}

std::string normalizeMappingName(const std::string& rawName)
{
    if (rawName.empty()) return {};
    if (rawName.rfind("Local\\", 0) == 0 || rawName.rfind("Global\\", 0) == 0) {
        return rawName;
    }
    return "Local\\" + rawName;
}

std::wstring utf8ToWide(const std::string& str)
{
    if (str.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), out.data(), n);
    return out;
}

struct WinReadOnlyMappingGuard {
    HANDLE hMap = nullptr;
    const void* viewBase = nullptr;

    ~WinReadOnlyMappingGuard()
    {
        if (viewBase) {
            UnmapViewOfFile(viewBase);
            viewBase = nullptr;
        }
        if (hMap) {
            CloseHandle(hMap);
            hMap = nullptr;
        }
    }
};
#endif

} // namespace

ScanSharedMemoryPublisher::ScanSharedMemoryPublisher(std::string mappingName,
                                                     void* osHandle,
                                                     void* mappedBase,
                                                     uint64_t mappedBytes,
                                                     uint64_t digest) noexcept
    : m_mappingName(std::move(mappingName))
    , m_osHandle(osHandle)
    , m_mappedBase(mappedBase)
    , m_mappedBytes(mappedBytes)
    , m_contentDigest64(digest)
{
}

ScanSharedMemoryPublisher::~ScanSharedMemoryPublisher()
{
#ifdef _WIN32
    if (m_mappedBase) {
        UnmapViewOfFile(m_mappedBase);
        m_mappedBase = nullptr;
    }
    if (m_osHandle) {
        CloseHandle(static_cast<HANDLE>(m_osHandle));
        m_osHandle = nullptr;
    }
#else
    (void)m_mappedBase;
    (void)m_osHandle;
#endif
}

std::shared_ptr<ScanSharedMemoryPublisher> ScanSharedMemoryPublisher::publish(
    const std::string& mappingName,
    const ImmutableRawMesh& mesh,
    const ScanBvh& bvh,
    std::string* errorOut)
{
    if (errorOut) errorOut->clear();
    if (mappingName.empty()) {
        if (errorOut) *errorOut = "Shared memory mappingName is empty.";
        return nullptr;
    }
    if (mesh.empty() || bvh.empty() || bvh.triangleCount() != mesh.triangleCount()) {
        if (errorOut) *errorOut = "Mesh or ScanBvh is empty or mismatched.";
        return nullptr;
    }

#ifdef _WIN32
    const uint64_t triCount = mesh.triangleCount();
    const uint64_t vertBytes = triCount * 9ULL * sizeof(float);
    const uint64_t normBytes = triCount * 3ULL * sizeof(float);
    const uint64_t nodeCount = bvh.nodeCount();
    const uint64_t nodeBytes = nodeCount * sizeof(BvhNode);
    const uint64_t idxCount = bvh.triangleCount();
    const uint64_t idxBytes = idxCount * sizeof(uint32_t);

    const uint64_t offVerts = alignUp64(sizeof(ScanShmHeaderV1));
    const uint64_t offNorms = alignUp64(offVerts + vertBytes);
    const uint64_t offNodes = alignUp64(offNorms + normBytes);
    const uint64_t offIdx = alignUp64(offNodes + nodeBytes);
    const uint64_t totalBytes = alignUp64(offIdx + idxBytes);

    const std::string normName = normalizeMappingName(mappingName);
    const std::wstring wideName = utf8ToWide(normName);
    const DWORD sizeHigh = static_cast<DWORD>(totalBytes >> 32U);
    const DWORD sizeLow = static_cast<DWORD>(totalBytes & 0xFFFFFFFFULL);

    HANDLE hMap = CreateFileMappingW(
        INVALID_HANDLE_VALUE,
        nullptr,
        PAGE_READWRITE,
        sizeHigh,
        sizeLow,
        wideName.c_str());
    if (!hMap) {
        if (errorOut) *errorOut = "CreateFileMappingW failed (error " + std::to_string(GetLastError()) + ").";
        return nullptr;
    }

    void* writeView = MapViewOfFile(hMap, FILE_MAP_WRITE, 0, 0, static_cast<SIZE_T>(totalBytes));
    if (!writeView) {
        const DWORD err = GetLastError();
        CloseHandle(hMap);
        if (errorOut) *errorOut = "MapViewOfFile(WRITE) failed (error " + std::to_string(err) + ").";
        return nullptr;
    }

    std::memset(writeView, 0, sizeof(ScanShmHeaderV1));
    auto* hdr = static_cast<ScanShmHeaderV1*>(writeView);
    hdr->magic = kScanShmMagic;
    hdr->version = kScanShmVersion;
    hdr->flags = (mesh.wasBinary() ? kFlagWasBinary : 0U) |
                 (mesh.bounds().valid ? kFlagBoundsValid : 0U);
    hdr->totalByteSize = totalBytes;
    hdr->contentDigest64 = mesh.contentDigest64();
    hdr->fileSizeBytes = mesh.fileSizeBytes();
    hdr->skippedNonFinite = mesh.skippedNonFiniteTriangles();
    for (int k = 0; k < 3; ++k) {
        hdr->boundsMin[k] = mesh.bounds().min[k];
        hdr->boundsMax[k] = mesh.bounds().max[k];
    }
    hdr->triangleCount = triCount;
    hdr->bvhNodeCount = nodeCount;
    hdr->bvhTriIndexCount = idxCount;
    hdr->bvhBuildTimeMs = bvh.buildTimeMs();
    hdr->verticesOffsetBytes = offVerts;
    hdr->normalsOffsetBytes = offNorms;
    hdr->bvhNodesOffsetBytes = offNodes;
    hdr->bvhTriIndicesOffsetBytes = offIdx;

    auto* baseBytes = static_cast<uint8_t*>(writeView);
    std::memcpy(baseBytes + offVerts, mesh.vertexData(), static_cast<size_t>(vertBytes));
    std::memcpy(baseBytes + offNorms, mesh.faceNormalData(), static_cast<size_t>(normBytes));
    std::memcpy(baseBytes + offNodes, bvh.nodesData(), static_cast<size_t>(nodeBytes));
    std::memcpy(baseBytes + offIdx, bvh.triIndicesData(), static_cast<size_t>(idxBytes));

    // Unmap writable view immediately so no writable mapping remains; hMap keeps section alive in physical RAM!
    UnmapViewOfFile(writeView);

    return std::shared_ptr<ScanSharedMemoryPublisher>(
        new ScanSharedMemoryPublisher(mappingName, hMap, nullptr, totalBytes, mesh.contentDigest64()));
#else
    (void)mappingName;
    (void)mesh;
    (void)bvh;
    if (errorOut) *errorOut = "OS shared memory unavailable on non-Win32/Wasm; use StlStreamIngestor.";
    return nullptr;
#endif
}

ScanSharedAttachResult ScanSharedMemoryClient::attachReadOnly(const std::string& mappingName)
{
    ScanSharedAttachResult res;
    if (mappingName.empty()) {
        res.errorMessage = "Empty shared memory mappingName.";
        return res;
    }

#ifdef _WIN32
    const auto t0 = std::chrono::steady_clock::now();
    const std::string normName = normalizeMappingName(mappingName);
    const std::wstring wideName = utf8ToWide(normName);

    HANDLE hMap = OpenFileMappingW(FILE_MAP_READ, FALSE, wideName.c_str());
    if (!hMap) {
        res.errorMessage = "OpenFileMappingW(FILE_MAP_READ) failed for '" + normName +
                           "' (error " + std::to_string(GetLastError()) + ").";
        return res;
    }

    const void* roView = MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!roView) {
        const DWORD err = GetLastError();
        CloseHandle(hMap);
        res.errorMessage = "MapViewOfFile(FILE_MAP_READ) failed (error " + std::to_string(err) + ").";
        return res;
    }

    auto guard = std::make_shared<WinReadOnlyMappingGuard>();
    guard->hMap = hMap;
    guard->viewBase = roView;

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(roView, &mbi, sizeof(mbi)) == 0 || mbi.RegionSize < sizeof(ScanShmHeaderV1)) {
        res.errorMessage = "Mapped shared memory region smaller than ScanShmHeaderV1.";
        return res;
    }

    const auto* hdr = static_cast<const ScanShmHeaderV1*>(roView);
    if (hdr->magic != kScanShmMagic || hdr->version != kScanShmVersion) {
        res.errorMessage = "Invalid shared memory magic or version.";
        return res;
    }
    const uint64_t kMaxSafeTris = (std::numeric_limits<uint64_t>::max() / (9ULL * sizeof(float))) - 16ULL;
    const uint64_t kMaxSafeNodes = (std::numeric_limits<uint64_t>::max() / sizeof(BvhNode)) - 16ULL;
    if (hdr->triangleCount == 0ULL ||
        hdr->triangleCount > kMaxSafeTris ||
        hdr->bvhNodeCount == 0ULL || hdr->bvhNodeCount > kMaxSafeNodes ||
        hdr->bvhTriIndexCount != hdr->triangleCount) {
        res.errorMessage = "Corrupt shared memory header dimensions.";
        return res;
    }

    // Walk VirtualQuery across the entire [roView, roView + totalByteSize) span so large (> 512 MB)
    // mappings remain valid even if the OS splits VAD page sub-regions.
    uint64_t verifiedBytes = 0ULL;
    const auto* walkPtr = static_cast<const uint8_t*>(roView);
    while (verifiedBytes < hdr->totalByteSize) {
        MEMORY_BASIC_INFORMATION subMbi{};
        if (VirtualQuery(walkPtr + verifiedBytes, &subMbi, sizeof(subMbi)) == 0 ||
            subMbi.State != MEM_COMMIT || subMbi.RegionSize == 0) {
            res.errorMessage = "Mapped shared memory region smaller than header totalByteSize.";
            return res;
        }
        const uintptr_t queryAddr = reinterpret_cast<uintptr_t>(walkPtr + verifiedBytes);
        const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(subMbi.BaseAddress) + subMbi.RegionSize;
        if (regionEnd <= queryAddr) {
            res.errorMessage = "Invalid VirtualQuery region progression on shared memory.";
            return res;
        }
        verifiedBytes += static_cast<uint64_t>(regionEnd - queryAddr);
    }

    const uint64_t vertFloats = hdr->triangleCount * 9ULL;
    const uint64_t normFloats = hdr->triangleCount * 3ULL;
    const uint64_t vertBytes = vertFloats * sizeof(float);
    const uint64_t normBytes = normFloats * sizeof(float);
    const uint64_t nodeBytes = hdr->bvhNodeCount * sizeof(BvhNode);
    const uint64_t idxBytes = hdr->bvhTriIndexCount * sizeof(uint32_t);

    auto rangeWithin = [](uint64_t off, uint64_t len, uint64_t total, uint64_t align) noexcept {
        return (off % align) == 0ULL && off <= total && len <= (total - off);
    };
    if (!rangeWithin(hdr->verticesOffsetBytes, vertBytes, hdr->totalByteSize, alignof(float)) ||
        !rangeWithin(hdr->normalsOffsetBytes, normBytes, hdr->totalByteSize, alignof(float)) ||
        !rangeWithin(hdr->bvhNodesOffsetBytes, nodeBytes, hdr->totalByteSize, alignof(BvhNode)) ||
        !rangeWithin(hdr->bvhTriIndicesOffsetBytes, idxBytes, hdr->totalByteSize, alignof(uint32_t))) {
        res.errorMessage = "Shared memory buffer offsets exceed region bounds or alignment.";
        return res;
    }

    BoundingBox3f bounds;
    bounds.valid = (hdr->flags & kFlagBoundsValid) != 0U;
    for (int k = 0; k < 3; ++k) {
        bounds.min[k] = hdr->boundsMin[k];
        bounds.max[k] = hdr->boundsMax[k];
    }

    const auto* baseBytes = static_cast<const uint8_t*>(roView);
    const auto* vertsPtr = reinterpret_cast<const float*>(baseBytes + hdr->verticesOffsetBytes);
    const auto* normsPtr = reinterpret_cast<const float*>(baseBytes + hdr->normalsOffsetBytes);
    const auto* nodesPtr = reinterpret_cast<const BvhNode*>(baseBytes + hdr->bvhNodesOffsetBytes);
    const auto* idxPtr = reinterpret_cast<const uint32_t*>(baseBytes + hdr->bvhTriIndicesOffsetBytes);

    auto mesh = ImmutableRawMesh::fromMappedReadOnlyView(
        vertsPtr,
        static_cast<size_t>(vertFloats),
        normsPtr,
        static_cast<size_t>(normFloats),
        bounds,
        hdr->contentDigest64,
        (hdr->flags & kFlagWasBinary) != 0U,
        hdr->fileSizeBytes,
        hdr->skippedNonFinite,
        guard);
    auto bvh = ScanBvh::fromMappedReadOnlyView(
        mesh,
        nodesPtr,
        static_cast<size_t>(hdr->bvhNodeCount),
        idxPtr,
        static_cast<size_t>(hdr->bvhTriIndexCount),
        hdr->bvhBuildTimeMs,
        guard);

    if (!mesh || !bvh) {
        res.errorMessage = "Failed to construct zero-copy ImmutableRawMesh/ScanBvh views.";
        return res;
    }

    res.valid = true;
    res.mesh = std::move(mesh);
    res.bvh = std::move(bvh);
    res.mappedByteSize = hdr->totalByteSize;
    res.attachTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
#else
    res.errorMessage = "OS shared memory unavailable on non-Win32/Wasm; use StlStreamIngestor.";
    return res;
#endif
}

} // namespace TubeCAD::Scan
