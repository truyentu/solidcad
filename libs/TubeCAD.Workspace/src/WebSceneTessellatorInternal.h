// libs/TubeCAD.Workspace/src/WebSceneTessellatorInternal.h
// Internal binary packing & overlay helpers for WebSceneTessellator (TCMS v1, Layer 2).
#pragma once

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QByteArray>
#include <QHash>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

namespace TubeCAD::Workspace::detail {

constexpr std::uint64_t alignUp4(std::uint64_t v) noexcept
{
    return (v + 3ULL) & ~std::uint64_t(3ULL);
}

constexpr std::uint64_t alignUp8(std::uint64_t v) noexcept
{
    return (v + 7ULL) & ~std::uint64_t(7ULL);
}

template <typename T>
inline void appendPod(QByteArray& dst, const T& pod)
{
    static_assert(std::is_trivially_copyable_v<T>);
    dst.append(reinterpret_cast<const char*>(&pod), static_cast<qsizetype>(sizeof(T)));
}

template <typename T>
inline void appendPodVector(QByteArray& dst, const std::vector<T>& vec)
{
    static_assert(std::is_trivially_copyable_v<T>);
    if (!vec.empty()) {
        dst.append(reinterpret_cast<const char*>(vec.data()),
                   static_cast<qsizetype>(vec.size() * sizeof(T)));
    }
}

inline void padZeroTo4(QByteArray& dst)
{
    const std::size_t cur = static_cast<std::size_t>(dst.size());
    const std::size_t tgt = alignUp4(cur);
    if (tgt > cur) dst.append(static_cast<qsizetype>(tgt - cur), '\0');
}

inline void padZeroTo8(QByteArray& dst)
{
    const std::size_t cur = static_cast<std::size_t>(dst.size());
    const std::size_t tgt = alignUp8(cur);
    if (tgt > cur) dst.append(static_cast<qsizetype>(tgt - cur), '\0');
}

struct SceneBoundsAccumulator {
    float bmin[3] = {
        std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::infinity()
    };
    float bmax[3] = {
        -std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity()
    };
    bool valid = false;

    void expand(float x, float y, float z) noexcept
    {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;
        bmin[0] = std::min(bmin[0], x); bmax[0] = std::max(bmax[0], x);
        bmin[1] = std::min(bmin[1], y); bmax[1] = std::max(bmax[1], y);
        bmin[2] = std::min(bmin[2], z); bmax[2] = std::max(bmax[2], z);
        valid = true;
    }
};

class StringPoolBuilder {
public:
    StringPoolBuilder()
    {
        // String ID 0 is always ""
        m_strings.push_back(QByteArray());
        m_lookup.insert(QString(), 0U);
    }

    std::uint32_t intern(const QString& s)
    {
        const auto it = m_lookup.constFind(s);
        if (it != m_lookup.cend()) return it.value();
        const auto id = static_cast<std::uint32_t>(m_strings.size());
        m_strings.push_back(s.toUtf8());
        m_lookup.insert(s, id);
        return id;
    }

    std::uint32_t count() const noexcept
    {
        return static_cast<std::uint32_t>(m_strings.size());
    }

    QByteArray encodeSectionPayload() const
    {
        const std::uint32_t strCount = count();
        std::vector<std::uint32_t> offsets(static_cast<std::size_t>(strCount) + 1ULL, 0U);
        std::uint32_t running = 0U;
        for (std::uint32_t i = 0U; i < strCount; ++i) {
            offsets[i] = running;
            running += static_cast<std::uint32_t>(m_strings[i].size());
        }
        offsets[strCount] = running;

        QByteArray out;
        out.reserve(static_cast<qsizetype>(8ULL + offsets.size() * 4ULL + alignUp4(running)));
        appendPod(out, strCount);
        appendPod(out, running);
        appendPodVector(out, offsets);
        for (const QByteArray& utf8 : m_strings) {
            if (!utf8.isEmpty()) out.append(utf8);
        }
        padZeroTo4(out);
        return out;
    }

private:
    std::vector<QByteArray> m_strings;
    QHash<QString, std::uint32_t> m_lookup;
};

struct RawSectionBlock {
    char fourCC[4] = {0, 0, 0, 0};
    std::uint32_t itemCount = 0U;
    QByteArray payload;
};

QByteArray buildSk2dSectionPayload(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   SceneBoundsAccumulator& bounds,
                                   std::uint32_t& outSketchCount,
                                   bool fast2dProfilesOnly = false);

QByteArray buildDatmSectionPayload(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   std::uint32_t& outItemCount);

QByteArray buildSlodSectionPayload(const CadWorkspaceDocument& ws,
                                   std::uint32_t targetMaxTriangles,
                                   SceneBoundsAccumulator& bounds,
                                   std::uint32_t& outLodTriCount);

QByteArray assembleTcmsPacketV1(std::uint32_t headerFlags,
                                std::uint64_t rpcRequestId,
                                const QString& workspaceStateHashHex,
                                const SceneBoundsAccumulator& bounds,
                                const std::vector<RawSectionBlock>& sections);

} // namespace TubeCAD::Workspace::detail
