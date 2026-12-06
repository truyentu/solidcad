// libs/TubeCAD.Scan/src/ScanStlParseHelpers.h
// Internal Layer 1 pure C++17 STL binary/ASCII low-level helpers shared by ImmutableRawMesh & StlStreamIngestor.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace TubeCAD::Scan::detail {

constexpr uint64_t kFnv1aOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnv1aPrime = 1099511628211ULL;
constexpr size_t kBinaryHeaderBytes = 84;
constexpr size_t kBinaryRecordBytes = 50;

inline uint64_t fnv1aUpdate(uint64_t hash, const void* data, size_t byteCount) noexcept
{
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < byteCount; ++i) {
        hash ^= static_cast<uint64_t>(bytes[i]);
        hash *= kFnv1aPrime;
    }
    return hash;
}

inline uint32_t readU32LE(const uint8_t* p) noexcept
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline bool areVerticesFinite(const float v[9]) noexcept
{
    for (int i = 0; i < 9; ++i) {
        if (!std::isfinite(v[i])) return false;
    }
    return true;
}

inline void resolveFaceNormal(const float rawNormal[3], const float v[9], float outNormal[3]) noexcept
{
    if (std::isfinite(rawNormal[0]) && std::isfinite(rawNormal[1]) && std::isfinite(rawNormal[2])) {
        const float lenSq = rawNormal[0] * rawNormal[0] + rawNormal[1] * rawNormal[1] + rawNormal[2] * rawNormal[2];
        if (std::isfinite(lenSq) && lenSq > 1e-24f) {
            const float invLen = 1.0f / std::sqrt(lenSq);
            outNormal[0] = rawNormal[0] * invLen;
            outNormal[1] = rawNormal[1] * invLen;
            outNormal[2] = rawNormal[2] * invLen;
            return;
        }
    }
    const float e1x = v[3] - v[0], e1y = v[4] - v[1], e1z = v[5] - v[2];
    const float e2x = v[6] - v[0], e2y = v[7] - v[1], e2z = v[8] - v[2];
    const float cx = e1y * e2z - e1z * e2y;
    const float cy = e1z * e2x - e1x * e2z;
    const float cz = e1x * e2y - e1y * e2x;
    const float lenSq = cx * cx + cy * cy + cz * cz;
    if (std::isfinite(lenSq) && lenSq > 1e-24f) {
        const float invLen = 1.0f / std::sqrt(lenSq);
        outNormal[0] = cx * invLen;
        outNormal[1] = cy * invLen;
        outNormal[2] = cz * invLen;
    } else {
        outNormal[0] = outNormal[1] = outNormal[2] = 0.0f;
    }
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
        if (x < box.min[0]) box.min[0] = x;
        if (x > box.max[0]) box.max[0] = x;
        if (y < box.min[1]) box.min[1] = y;
        if (y > box.max[1]) box.max[1] = y;
        if (z < box.min[2]) box.min[2] = z;
        if (z > box.max[2]) box.max[2] = z;
    }
}

inline bool startsWithWordCI(const char* ptr, const char* word) noexcept
{
    while (*word != '\0') {
        if (std::tolower(static_cast<unsigned char>(*ptr)) != std::tolower(static_cast<unsigned char>(*word))) {
            return false;
        }
        ++ptr;
        ++word;
    }
    return (*ptr == '\0' || std::isspace(static_cast<unsigned char>(*ptr)) != 0);
}

inline const char* skipSpaces(const char* p) noexcept
{
    while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p)) != 0) ++p;
    return p;
}

inline bool parseThreeFloats(const char* p, float out[3]) noexcept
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

} // namespace TubeCAD::Scan::detail
