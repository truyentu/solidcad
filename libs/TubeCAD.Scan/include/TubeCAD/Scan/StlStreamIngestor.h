// libs/TubeCAD.Scan/include/TubeCAD/Scan/StlStreamIngestor.h
// Layer 1 pure C++17 streaming 16 MiB chunk Binary/ASCII STL ingestor (ZERO VTK/Qt/OCCT, ZERO RAM doubling).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::Scan {

struct StlStreamOptions {
    // Default ceiling: 25M triangles (~1.2 GB RAM) on 32-bit/wasm32; 100M triangles on 64-bit
    uint64_t maxAllowedTriangles = (sizeof(size_t) == 4) ? 25000000ULL : 100000000ULL;
    size_t maxAsciiLineBytes = 65536U;
};

class StlStreamIngestor {
public:
    static constexpr size_t kRecommendedChunkBytes = 16U * 1024U * 1024U; // 16 MiB

    explicit StlStreamIngestor(const StlStreamOptions& opts = {});

    bool begin(uint64_t expectedTotalFileBytes, std::string* errorOut = nullptr);
    bool pushChunk(const uint8_t* data, size_t byteLen, std::string* errorOut = nullptr);
    std::shared_ptr<const ImmutableRawMesh> finish(std::string* errorOut = nullptr);
    void reset() noexcept;

    uint64_t bytesIngested() const noexcept { return m_bytesIngested; }
    uint64_t parsedTriangleCount() const noexcept { return static_cast<uint64_t>(m_vertices.size() / 9ULL); }
    size_t vertexReallocCount() const noexcept { return m_vertexReallocCount; }
    const std::string& lastErrorCode() const noexcept { return m_lastErrorCode; }

    // Read-only audit helpers for TDD zero-copy & zero-allocation negative verification
    const float* reservedVertexDataPtr() const noexcept { return m_vertices.data(); }
    size_t reservedVertexCapacityFloats() const noexcept { return m_vertices.capacity(); }

private:
    enum class State : uint8_t {
        Idle = 0,
        Probing,
        StreamingBinary,
        StreamingAscii,
        Finished,
        Failed
    };

    bool setFailure(const char* code, const std::string& msg, std::string* errorOut);
    bool classifyAndTransitionFromProbe(std::string* errorOut);
    bool consumeBinaryPayload(const uint8_t* ptr, size_t avail, std::string* errorOut);
    void decodeSingleBinaryRecord(const uint8_t rec50[50]) noexcept;
    bool consumeAsciiPayload(const char* ptr, size_t avail, std::string* errorOut);
    bool parseAsciiLine(const char* nulTerminatedLine, std::string* errorOut);

    StlStreamOptions m_opts;
    State m_state = State::Idle;
    uint64_t m_expectedTotalBytes = 0ULL;
    uint64_t m_bytesIngested = 0ULL;

    uint8_t m_probeBuf[512] = {};
    size_t m_probeFilled = 0ULL;
    size_t m_probeTarget = 0ULL;

    uint32_t m_declaredTris = 0U;
    uint64_t m_recordsProcessed = 0ULL;
    uint8_t m_recordRem[50] = {};
    size_t m_remBytes = 0ULL;

    std::string m_asciiLineRem;
    std::string m_asciiLongScratch;
    float m_asciiCurNormal[3] = {0.0f, 0.0f, 0.0f};
    float m_asciiFacetVerts[9] = {};
    int m_asciiVertInFacet = 0;

    std::vector<float> m_vertices;
    std::vector<float> m_faceNormals;
    size_t m_vertexReallocCount = 0ULL;
    BoundingBox3f m_bounds;
    uint64_t m_digest = 0ULL;
    uint64_t m_skippedNonFinite = 0ULL;
    bool m_wasBinary = true;

    std::string m_lastErrorCode;
    std::string m_lastErrorMessage;
};

} // namespace TubeCAD::Scan
