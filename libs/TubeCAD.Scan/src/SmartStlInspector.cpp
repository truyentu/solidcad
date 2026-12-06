// libs/TubeCAD.Scan/src/SmartStlInspector.cpp
// Pure C++17 fast streaming STL bounds & unit heuristic inspector.

#include <TubeCAD/Scan/SmartStlInspector.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace TubeCAD::Scan {

namespace {

constexpr size_t kBinaryHeaderBytes = 84;
constexpr size_t kBinaryRecordBytes = 50;
constexpr size_t kChunkTriangles = 65536;

inline uint32_t readU32LE(const uint8_t* p) noexcept
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

inline bool areVerticesFinite(const float v[9]) noexcept
{
    for (int i = 0; i < 9; ++i) {
        if (!std::isfinite(v[i])) return false;
    }
    return true;
}

inline void expandBounds(BoundingBox3f& box, const float v[9]) noexcept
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

const char* skipSpaces(const char* p) noexcept
{
    while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p)) != 0) ++p;
    return p;
}

bool startsWithWordCI(const char* ptr, const char* word) noexcept
{
    while (*word != '\0') {
        if (std::tolower(static_cast<unsigned char>(*ptr)) !=
            std::tolower(static_cast<unsigned char>(*word))) return false;
        ++ptr; ++word;
    }
    return (*ptr == '\0' || std::isspace(static_cast<unsigned char>(*ptr)) != 0);
}

bool parseThreeFloats(const char* p, float out[3]) noexcept
{
    char* end = nullptr;
    for (int i = 0; i < 3; ++i) {
        p = skipSpaces(p);
        if (*p == '\0') return false;
        out[i] = std::strtof(p, &end);
        if (end == p) return false;
        p = end;
    }
    return true;
}

void classifySuggestedUnit(StlInspectSummary& summary)
{
    const double maxExt = static_cast<double>(summary.bounds.maxExtent());
    if (!std::isfinite(maxExt) || maxExt <= 0.0) {
        summary.suggestedUnit = "mm"; summary.suggestedScaleToMm = 1.0;
    } else if (maxExt < 3.0) {
        summary.suggestedUnit = "m"; summary.suggestedScaleToMm = 1000.0;
    } else if (maxExt < 80.0) {
        summary.suggestedUnit = "inch"; summary.suggestedScaleToMm = 25.4;
    } else {
        summary.suggestedUnit = "mm"; summary.suggestedScaleToMm = 1.0;
    }
}

} // namespace

StlInspectSummary inspectStlFile(const std::string& path)
{
    StlInspectSummary summary;
    if (path.empty()) { summary.errorMessage = "Empty STL file path"; return summary; }

    std::ifstream in(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    if (!in.is_open()) { summary.errorMessage = "Unable to open STL file: " + path; return summary; }

    const std::streamoff endPos = in.tellg();
    if (endPos <= 0) { summary.errorMessage = "STL file is empty: " + path; return summary; }
    summary.fileSizeBytes = static_cast<uint64_t>(endPos);
    in.seekg(0, std::ios::beg);

    uint32_t declaredTris = 0;
    if (summary.fileSizeBytes >= kBinaryHeaderBytes) {
        uint8_t header[kBinaryHeaderBytes];
        in.read(reinterpret_cast<char*>(header), kBinaryHeaderBytes);
        if (in.gcount() == static_cast<std::streamsize>(kBinaryHeaderBytes)) {
            declaredTris = readU32LE(header + 80);
            const uint64_t expectedSize = static_cast<uint64_t>(kBinaryHeaderBytes) +
                static_cast<uint64_t>(kBinaryRecordBytes) * static_cast<uint64_t>(declaredTris);
            if (expectedSize == summary.fileSizeBytes) summary.isBinary = true;
        }
    }

    if (summary.isBinary) {
        if (declaredTris == 0U) { summary.errorMessage = "Binary STL contains 0 triangles"; return summary; }
        std::vector<uint8_t> chunk(std::min<size_t>(declaredTris, kChunkTriangles) * kBinaryRecordBytes);
        size_t remaining = declaredTris;
        while (remaining > 0) {
            const size_t batch = std::min(remaining, kChunkTriangles);
            const size_t bytesToRead = batch * kBinaryRecordBytes;
            in.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(bytesToRead));
            if (static_cast<size_t>(in.gcount()) != bytesToRead) {
                summary.errorMessage = "Unexpected EOF while inspecting binary STL";
                return summary;
            }
            const uint8_t* ptr = chunk.data();
            for (size_t i = 0; i < batch; ++i, ptr += kBinaryRecordBytes) {
                float triV[9];
                std::memcpy(triV, ptr + 12, sizeof(triV));
                if (areVerticesFinite(triV)) { expandBounds(summary.bounds, triV); ++summary.triangleCount; }
            }
            remaining -= batch;
        }
    } else {
        const size_t probeLen = static_cast<size_t>(std::min<uint64_t>(summary.fileSizeBytes, 512ULL));
        uint8_t probe[512];
        in.clear();
        in.seekg(0, std::ios::beg);
        in.read(reinterpret_cast<char*>(probe), static_cast<std::streamsize>(probeLen));
        const size_t got = static_cast<size_t>(in.gcount());
        if (got > 0 && std::memchr(probe, 0, got) != nullptr) {
            summary.errorMessage = "Truncated or corrupt binary STL: NUL byte found with invalid binary size";
            return summary;
        }

        in.clear();
        in.seekg(0, std::ios::beg);
        std::string line;
        float facetVerts[9] = {};
        int vertInFacet = 0;
        while (std::getline(in, line)) {
            const char* p = skipSpaces(line.c_str());
            if (*p == '\0') continue;
            if (startsWithWordCI(p, "facet") || startsWithWordCI(p, "endfacet")) {
                vertInFacet = 0;
            } else if (startsWithWordCI(p, "vertex") && vertInFacet < 3) {
                float xyz[3];
                if (parseThreeFloats(p + 6, xyz)) {
                    std::memcpy(facetVerts + vertInFacet * 3, xyz, 3 * sizeof(float));
                    if (++vertInFacet == 3) {
                        if (areVerticesFinite(facetVerts)) { expandBounds(summary.bounds, facetVerts); ++summary.triangleCount; }
                        vertInFacet = 0;
                    }
                }
            }
        }
    }

    if (summary.triangleCount == 0 || !summary.bounds.valid) {
        summary.errorMessage = "STL contains no finite triangles";
        return summary;
    }

    classifySuggestedUnit(summary);
    summary.ok = true;
    return summary;
}

} // namespace TubeCAD::Scan
