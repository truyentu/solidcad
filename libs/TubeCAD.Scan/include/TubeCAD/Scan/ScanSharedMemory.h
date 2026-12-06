// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanSharedMemory.h
// Layer 1 Zero-Copy OS Read-Only Shared Memory for ImmutableRawMesh + ScanBvh (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <cstdint>
#include <memory>
#include <string>

namespace TubeCAD::Scan {

/**
 * @brief Host-side publisher keeping an OS named shared-memory section alive for worker processes.
 */
class ScanSharedMemoryPublisher {
public:
    ~ScanSharedMemoryPublisher();

    ScanSharedMemoryPublisher(const ScanSharedMemoryPublisher&) = delete;
    ScanSharedMemoryPublisher& operator=(const ScanSharedMemoryPublisher&) = delete;

    static std::shared_ptr<ScanSharedMemoryPublisher> publish(
        const std::string& mappingName,
        const ImmutableRawMesh& mesh,
        const ScanBvh& bvh,
        std::string* errorOut = nullptr);

    const std::string& mappingName() const noexcept { return m_mappingName; }
    uint64_t mappedByteSize() const noexcept { return m_mappedBytes; }
    uint64_t contentDigest64() const noexcept { return m_contentDigest64; }

private:
    ScanSharedMemoryPublisher(std::string mappingName,
                              void* osHandle,
                              void* mappedBase,
                              uint64_t mappedBytes,
                              uint64_t digest) noexcept;

    std::string m_mappingName;
    void* m_osHandle = nullptr;
    void* m_mappedBase = nullptr;
    uint64_t m_mappedBytes = 0;
    uint64_t m_contentDigest64 = 0;
};

struct ScanSharedAttachResult {
    bool valid = false;
    std::string errorMessage;
    std::shared_ptr<const ImmutableRawMesh> mesh;
    std::shared_ptr<const ScanBvh> bvh;
    uint64_t mappedByteSize = 0;
    double attachTimeMs = 0.0;
};

/**
 * @brief Worker-side read-only client attaching to ImmutableRawMesh + ScanBvh in < 1 ms with 0 RAM copy.
 */
class ScanSharedMemoryClient {
public:
    static ScanSharedAttachResult attachReadOnly(const std::string& mappingName);
};

} // namespace TubeCAD::Scan
