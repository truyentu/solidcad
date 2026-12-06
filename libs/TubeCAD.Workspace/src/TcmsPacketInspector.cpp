// libs/TubeCAD.Workspace/src/TcmsPacketInspector.cpp
// Layer 2 Zero-OOB Binary Validator & O(1) Handle Lookup Inspector for TCMS v1 (ZERO VTK/QtGui).
#include <TubeCAD/Workspace/WebSceneTessellator.h>
#include "WebSceneTessellatorInternal.h"

namespace TubeCAD::Workspace {

namespace {

bool failInspect(QString* outCode, QString* outMsg, const QString& code, const QString& msg)
{
    if (outCode) *outCode = code;
    if (outMsg) *outMsg = msg;
    return false;
}

struct ParsedStrn {
    std::vector<std::uint32_t> offsets;
    const char* utf8Base = nullptr;
    std::uint32_t utf8Len = 0U;

    std::uint32_t count() const noexcept
    {
        return offsets.empty() ? 0U : static_cast<std::uint32_t>(offsets.size() - 1ULL);
    }

    QString get(std::uint32_t id) const
    {
        if (id >= count()) return {};
        const std::uint32_t a = offsets[id];
        const std::uint32_t b = offsets[id + 1U];
        if (b < a || b > utf8Len) return {};
        return QString::fromUtf8(utf8Base + a, static_cast<qsizetype>(b - a));
    }
};

bool parseAndValidateStrn(const std::uint8_t* ptr, std::uint32_t len, ParsedStrn& out)
{
    if (len < 8U) return false;
    std::uint32_t strCount = 0U, utf8Len = 0U;
    std::memcpy(&strCount, ptr, 4);
    std::memcpy(&utf8Len, ptr + 4, 4);
    const std::uint64_t offBytes = (static_cast<std::uint64_t>(strCount) + 1ULL) * 4ULL;
    const std::uint64_t paddedUtf8 = detail::alignUp4(utf8Len);
    if (strCount == 0U || 8ULL + offBytes + paddedUtf8 != static_cast<std::uint64_t>(len)) return false;

    out.offsets.resize(static_cast<std::size_t>(strCount) + 1ULL);
    std::memcpy(out.offsets.data(), ptr + 8, static_cast<std::size_t>(offBytes));
    if (out.offsets[0] != 0U || out.offsets[strCount] != utf8Len) return false;
    for (std::uint32_t i = 0; i < strCount; ++i) {
        if (out.offsets[i] > out.offsets[i + 1U]) return false;
    }
    out.utf8Base = reinterpret_cast<const char*>(ptr + 8ULL + offBytes);
    out.utf8Len = utf8Len;
    return true;
}

bool validateBrepBlock(const std::uint8_t* ptr,
                       std::uint32_t len,
                       bool hasStrn,
                       std::uint32_t strCount,
                       std::uint32_t* outEntityCount = nullptr,
                       std::uint32_t* outFaceSlotCount = nullptr)
{
    if (len < sizeof(TcmsBrepHeader)) return false;
    TcmsBrepHeader bh{};
    std::memcpy(&bh, ptr, sizeof(bh));
    const std::uint64_t entBytes  = static_cast<std::uint64_t>(bh.entityCount) * sizeof(TcmsEntityRecord);
    const std::uint64_t faceBytes = static_cast<std::uint64_t>(bh.faceSlotCount) * sizeof(TcmsFaceSlotRecord);
    const std::uint64_t posBytes  = static_cast<std::uint64_t>(bh.vertexCount) * 12ULL;
    const std::uint64_t normBytes = static_cast<std::uint64_t>(bh.vertexCount) * 12ULL;
    const std::uint64_t idxBytes  = static_cast<std::uint64_t>(bh.triangleCount) * 12ULL;
    const std::uint64_t mapBytes  = static_cast<std::uint64_t>(bh.triangleCount) * 4ULL;
    if (sizeof(TcmsBrepHeader) + entBytes + faceBytes + posBytes + normBytes + idxBytes + mapBytes != len) {
        return false;
    }

    const auto* ents = reinterpret_cast<const TcmsEntityRecord*>(ptr + sizeof(TcmsBrepHeader));
    for (std::uint32_t i = 0; i < bh.entityCount; ++i) {
        if (!hasStrn || ents[i].handleStrId >= strCount || ents[i].nameStrId >= strCount) return false;
        if (static_cast<std::uint64_t>(ents[i].firstFaceSlot) + ents[i].faceSlotCount > bh.faceSlotCount) return false;
    }

    const auto* faces = reinterpret_cast<const TcmsFaceSlotRecord*>(ptr + sizeof(TcmsBrepHeader) + entBytes);
    for (std::uint32_t i = 0; i < bh.faceSlotCount; ++i) {
        if (!hasStrn || faces[i].handleStrId >= strCount) return false;
        if (faces[i].entityIndex >= bh.entityCount) return false;
        if (static_cast<std::uint64_t>(faces[i].firstTriangle) + faces[i].triangleCount > bh.triangleCount) return false;
    }

    const std::uint64_t idxOff = sizeof(TcmsBrepHeader) + entBytes + faceBytes + posBytes + normBytes;
    const auto* indices = reinterpret_cast<const std::uint32_t*>(ptr + idxOff);
    for (std::uint64_t k = 0; k < static_cast<std::uint64_t>(bh.triangleCount) * 3ULL; ++k) {
        if (indices[k] >= bh.vertexCount) return false;
    }

    const auto* triMap = reinterpret_cast<const std::uint32_t*>(ptr + idxOff + idxBytes);
    for (std::uint32_t t = 0; t < bh.triangleCount; ++t) {
        if (triMap[t] >= bh.faceSlotCount) return false;
    }
    if (outEntityCount) *outEntityCount = bh.entityCount;
    if (outFaceSlotCount) *outFaceSlotCount = bh.faceSlotCount;
    return true;
}

bool validateBedgBlock(const std::uint8_t* ptr,
                       std::uint32_t len,
                       bool hasStrn,
                       std::uint32_t strCount,
                       bool hasBrepCounts = false,
                       std::uint32_t brepEntityCount = 0U,
                       std::uint32_t brepFaceSlotCount = 0U)
{
    if (len < sizeof(TcmsBedgHeader)) return false;
    TcmsBedgHeader eh{};
    std::memcpy(&eh, ptr, sizeof(eh));
    const std::uint64_t slotBytes = static_cast<std::uint64_t>(eh.edgeSlotCount) * sizeof(TcmsEdgeSlotRecord);
    const std::uint64_t posBytes  = static_cast<std::uint64_t>(eh.segmentCount) * 24ULL;
    const std::uint64_t mapBytes  = static_cast<std::uint64_t>(eh.segmentCount) * 4ULL;
    if (sizeof(TcmsBedgHeader) + slotBytes + posBytes + mapBytes != len) return false;

    const auto* edgeSlots = reinterpret_cast<const TcmsEdgeSlotRecord*>(ptr + sizeof(TcmsBedgHeader));
    for (std::uint32_t i = 0; i < eh.edgeSlotCount; ++i) {
        if (!hasStrn || edgeSlots[i].handleStrId >= strCount) return false;
        if (static_cast<std::uint64_t>(edgeSlots[i].firstSegment) + edgeSlots[i].segmentCount > eh.segmentCount) return false;
        if (hasBrepCounts) {
            if (edgeSlots[i].entityIndex >= brepEntityCount) return false;
            if (edgeSlots[i].adjFaceSlot0 != 0xFFFFFFFFU && edgeSlots[i].adjFaceSlot0 >= brepFaceSlotCount) return false;
            if (edgeSlots[i].adjFaceSlot1 != 0xFFFFFFFFU && edgeSlots[i].adjFaceSlot1 >= brepFaceSlotCount) return false;
        }
    }
    const auto* segMap = reinterpret_cast<const std::uint32_t*>(ptr + sizeof(TcmsBedgHeader) + slotBytes + posBytes);
    for (std::uint32_t s = 0; s < eh.segmentCount; ++s) {
        if (segMap[s] >= eh.edgeSlotCount) return false;
    }
    return true;
}

const TcmsSectionEntry* locateSectionChecked(const QByteArray& bytes, const char fourCC[4], ParsedStrn* outStrn = nullptr)
{
    if (!TcmsPacketInspector::validatePacket(bytes)) return nullptr;
    TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, bytes.constData(), sizeof(hdr));
    const auto* dir = reinterpret_cast<const TcmsSectionEntry*>(bytes.constData() + sizeof(hdr));
    const TcmsSectionEntry* found = nullptr;
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        if (outStrn && std::memcmp(dir[i].fourCC, "STRN", 4) == 0) {
            parseAndValidateStrn(reinterpret_cast<const std::uint8_t*>(bytes.constData()) + dir[i].byteOffset,
                                 dir[i].byteLength, *outStrn);
        }
        if (std::memcmp(dir[i].fourCC, fourCC, 4) == 0) found = &dir[i];
    }
    return found;
}

} // namespace

bool TcmsPacketInspector::validatePacket(const QByteArray& bytes, QString* outErrorCode, QString* outErrorMsg)
{
    if (outErrorCode) outErrorCode->clear();
    if (outErrorMsg) outErrorMsg->clear();

    const auto totalSize = static_cast<std::uint64_t>(bytes.size());
    if (totalSize < sizeof(TcmsHeaderV1)) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_TRUNCATED"), QStringLiteral("Packet < 64 bytes."));
    }
    if (totalSize > kMaxTcmsPacketBytes) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_OVERSIZED"), QStringLiteral("Packet > 256 MiB."));
    }

    TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, bytes.constData(), sizeof(hdr));
    if (std::memcmp(hdr.magic, "TCMS", 4) != 0) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_MAGIC"), QStringLiteral("Invalid TCMS magic."));
    }
    if (hdr.versionMajor != 1U) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_UNSUPPORTED_VERSION"), QStringLiteral("Unsupported TCMS major version."));
    }
    if (hdr.totalByteLength != totalSize) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_LENGTH_MISMATCH"), QStringLiteral("Header totalByteLength mismatch."));
    }
    if (hdr.sectionCount > kMaxTcmsSections) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DIRECTORY"), QStringLiteral("Too many sections."));
    }
    const std::uint64_t dirEnd = sizeof(TcmsHeaderV1) + static_cast<std::uint64_t>(hdr.sectionCount) * sizeof(TcmsSectionEntry);
    if (dirEnd > totalSize) {
        return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_TRUNCATED"), QStringLiteral("Truncated section directory."));
    }

    const auto* base = reinterpret_cast<const std::uint8_t*>(bytes.constData());
    const auto* dir = reinterpret_cast<const TcmsSectionEntry*>(base + sizeof(TcmsHeaderV1));

    ParsedStrn strn;
    bool hasStrn = false;
    std::uint32_t seenKnownMask = 0U;
    std::uint64_t prevEnd = dirEnd;
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        if ((dir[i].byteOffset % 8U) != 0U) {
            return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_ALIGNMENT"), QStringLiteral("Section offset not 8-byte aligned."));
        }
        if (dir[i].byteOffset < prevEnd ||
            static_cast<std::uint64_t>(dir[i].byteOffset) + dir[i].byteLength > totalSize) {
            return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_SECTION_BOUNDS"), QStringLiteral("Section out of bounds or overlapping."));
        }
        prevEnd = static_cast<std::uint64_t>(dir[i].byteOffset) + dir[i].byteLength;

        static constexpr const char* kKnownFourCC[7] = {"STRN", "BREP", "BEDG", "GPRE", "SK2D", "DATM", "SLOD"};
        for (int k = 0; k < 7; ++k) {
            if (std::memcmp(dir[i].fourCC, kKnownFourCC[k], 4) == 0) {
                if ((seenKnownMask & (1U << k)) != 0U) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_DUPLICATE_SECTION"), QStringLiteral("Duplicate singleton TCMS section."));
                }
                seenKnownMask |= (1U << k);
            }
        }

        if (std::memcmp(dir[i].fourCC, "STRN", 4) == 0) {
            if (!parseAndValidateStrn(base + dir[i].byteOffset, dir[i].byteLength, strn)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_STRN"), QStringLiteral("Corrupt STRN section."));
            }
            hasStrn = true;
        }
    }

    const std::uint32_t strCount = strn.count();
    bool hasMainBrep = false;
    std::uint32_t mainEntityCount = 0U, mainFaceSlotCount = 0U;
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        if (std::memcmp(dir[i].fourCC, "BREP", 4) == 0) {
            if (!validateBrepBlock(base + dir[i].byteOffset, dir[i].byteLength, hasStrn, strCount, &mainEntityCount, &mainFaceSlotCount)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_BREP"), QStringLiteral("Corrupt BREP section."));
            }
            hasMainBrep = true;
        }
    }

    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        const std::uint8_t* sPtr = base + dir[i].byteOffset;
        const std::uint32_t sLen = dir[i].byteLength;

        if (std::memcmp(dir[i].fourCC, "BREP", 4) == 0) {
            continue; // Validated in pass above
        } else if (std::memcmp(dir[i].fourCC, "BEDG", 4) == 0) {
            if (!validateBedgBlock(sPtr, sLen, hasStrn, strCount, hasMainBrep, mainEntityCount, mainFaceSlotCount)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_BEDG"), QStringLiteral("Corrupt BEDG section."));
            }
        } else if (std::memcmp(dir[i].fourCC, "GPRE", 4) == 0) {
            if (sLen < sizeof(TcmsGpreHeader)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_GPRE"), QStringLiteral("Truncated GPRE header."));
            }
            TcmsGpreHeader gh{};
            std::memcpy(&gh, sPtr, sizeof(gh));
            std::uint32_t gEnts = 0U, gFaces = 0U;
            if ((gh.brepByteOffset % 8U) != 0U || (gh.bedgByteOffset % 8U) != 0U ||
                gh.brepByteOffset < sizeof(TcmsGpreHeader) ||
                static_cast<std::uint64_t>(gh.brepByteOffset) + gh.brepByteLength > gh.bedgByteOffset ||
                static_cast<std::uint64_t>(gh.bedgByteOffset) + gh.bedgByteLength > sLen ||
                !validateBrepBlock(sPtr + gh.brepByteOffset, gh.brepByteLength, hasStrn, strCount, &gEnts, &gFaces) ||
                !validateBedgBlock(sPtr + gh.bedgByteOffset, gh.bedgByteLength, hasStrn, strCount, true, gEnts, gFaces)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_GPRE"), QStringLiteral("Corrupt GPRE subblocks."));
            }
        } else if (std::memcmp(dir[i].fourCC, "SK2D", 4) == 0) {
            if (sLen < sizeof(TcmsSk2dHeader)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("Truncated SK2D header."));
            }
            TcmsSk2dHeader sh{};
            std::memcpy(&sh, sPtr, sizeof(sh));
            const std::uint64_t skHBytes = static_cast<std::uint64_t>(sh.sketchCount) * sizeof(TcmsSketchHeader);
            const std::uint64_t entBytes = static_cast<std::uint64_t>(sh.entityRecordCount) * sizeof(TcmsSketchEntityRecord);
            const std::uint64_t segBytes = static_cast<std::uint64_t>(sh.segmentCount) * 24ULL;
            const std::uint64_t ptBytes  = static_cast<std::uint64_t>(sh.pointRecordCount) * sizeof(TcmsSketchPointRecord);
            const std::uint64_t prfBytes = static_cast<std::uint64_t>(sh.profileCount) * sizeof(TcmsSketchProfileRecord);
            const std::uint64_t pvBytes  = static_cast<std::uint64_t>(sh.profileVertexCount) * 12ULL;
            const std::uint64_t piBytes  = static_cast<std::uint64_t>(sh.profileTriCount) * 12ULL;
            if (sizeof(TcmsSk2dHeader) + skHBytes + entBytes + segBytes + ptBytes + prfBytes + pvBytes + piBytes != sLen) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("SK2D byte size mismatch."));
            }
            const auto* skHdrs = reinterpret_cast<const TcmsSketchHeader*>(sPtr + sizeof(TcmsSk2dHeader));
            for (std::uint32_t s = 0; s < sh.sketchCount; ++s) {
                if (!hasStrn || skHdrs[s].nameStrId >= strCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("SK2D sketch nameStrId out of range."));
                }
            }
            const auto* ents = reinterpret_cast<const TcmsSketchEntityRecord*>(sPtr + sizeof(TcmsSk2dHeader) + skHBytes);
            for (std::uint32_t e = 0; e < sh.entityRecordCount; ++e) {
                if (static_cast<std::uint64_t>(ents[e].firstSegment) + ents[e].segmentCount > sh.segmentCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("SK2D entity segment span out of range."));
                }
            }
            const std::uint64_t prfOff = sizeof(TcmsSk2dHeader) + skHBytes + entBytes + segBytes + ptBytes;
            const auto* prfs = reinterpret_cast<const TcmsSketchProfileRecord*>(sPtr + prfOff);
            for (std::uint32_t p = 0; p < sh.profileCount; ++p) {
                if (static_cast<std::uint64_t>(prfs[p].firstTri) + prfs[p].triCount > sh.profileTriCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("SK2D profile tri span out of range."));
                }
            }
            const auto* pIdx = reinterpret_cast<const std::uint32_t*>(sPtr + prfOff + prfBytes + pvBytes);
            for (std::uint64_t k = 0; k < static_cast<std::uint64_t>(sh.profileTriCount) * 3ULL; ++k) {
                if (pIdx[k] >= sh.profileVertexCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SK2D"), QStringLiteral("SK2D profile index out of range."));
                }
            }
        } else if (std::memcmp(dir[i].fourCC, "DATM", 4) == 0) {
            if (sLen < sizeof(TcmsDatmHeader)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DATM"), QStringLiteral("Truncated DATM header."));
            }
            TcmsDatmHeader dh{};
            std::memcpy(&dh, sPtr, sizeof(dh));
            const std::uint64_t plBytes = static_cast<std::uint64_t>(dh.planeCount) * sizeof(TcmsPlaneRecord);
            const std::uint64_t ptBytes = static_cast<std::uint64_t>(dh.datumPointCount) * sizeof(TcmsDatumPointRecord);
            const std::uint64_t axBytes = static_cast<std::uint64_t>(dh.datumAxisCount) * sizeof(TcmsDatumAxisRecord);
            const std::uint64_t exp = sizeof(TcmsDatmHeader) + plBytes + ptBytes + axBytes
                + static_cast<std::uint64_t>(dh.liveSectionSegCount) * 24ULL;
            if (exp != sLen) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DATM"), QStringLiteral("DATM size mismatch."));
            }
            const auto* pls = reinterpret_cast<const TcmsPlaneRecord*>(sPtr + sizeof(TcmsDatmHeader));
            for (std::uint32_t p = 0; p < dh.planeCount; ++p) {
                if (!hasStrn || pls[p].nameStrId >= strCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DATM"), QStringLiteral("DATM plane nameStrId out of range."));
                }
            }
            const auto* dpts = reinterpret_cast<const TcmsDatumPointRecord*>(sPtr + sizeof(TcmsDatmHeader) + plBytes);
            for (std::uint32_t p = 0; p < dh.datumPointCount; ++p) {
                if (!hasStrn || dpts[p].nameStrId >= strCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DATM"), QStringLiteral("DATM point nameStrId out of range."));
                }
            }
            const auto* daxs = reinterpret_cast<const TcmsDatumAxisRecord*>(sPtr + sizeof(TcmsDatmHeader) + plBytes + ptBytes);
            for (std::uint32_t p = 0; p < dh.datumAxisCount; ++p) {
                if (!hasStrn || daxs[p].nameStrId >= strCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_DATM"), QStringLiteral("DATM axis nameStrId out of range."));
                }
            }
        } else if (std::memcmp(dir[i].fourCC, "SLOD", 4) == 0) {
            if (sLen < sizeof(TcmsSlodHeader)) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SLOD"), QStringLiteral("Truncated SLOD header."));
            }
            TcmsSlodHeader sh{};
            std::memcpy(&sh, sPtr, sizeof(sh));
            const std::uint64_t posB  = static_cast<std::uint64_t>(sh.lodVertexCount) * 12ULL;
            const std::uint64_t normB = static_cast<std::uint64_t>(sh.lodVertexCount) * 12ULL;
            const std::uint64_t idxB  = static_cast<std::uint64_t>(sh.lodTriangleCount) * 12ULL;
            if (sizeof(TcmsSlodHeader) + posB + normB + idxB != sLen) {
                return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SLOD"), QStringLiteral("SLOD size mismatch."));
            }
            const auto* idx = reinterpret_cast<const std::uint32_t*>(sPtr + sizeof(TcmsSlodHeader) + posB + normB);
            for (std::uint64_t k = 0; k < static_cast<std::uint64_t>(sh.lodTriangleCount) * 3ULL; ++k) {
                if (idx[k] >= sh.lodVertexCount) {
                    return failInspect(outErrorCode, outErrorMsg, QStringLiteral("ERR_TCMS_BAD_SLOD"), QStringLiteral("SLOD vertex index out of range."));
                }
            }
        }
    }
    return true;
}

QString TcmsPacketInspector::lookupFaceHandleByTriangle(const QByteArray& bytes, std::uint32_t triangleIndex)
{
    ParsedStrn strn;
    const TcmsSectionEntry* sec = locateSectionChecked(bytes, "BREP", &strn);
    if (!sec) return {};
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(bytes.constData()) + sec->byteOffset;
    TcmsBrepHeader bh{};
    std::memcpy(&bh, ptr, sizeof(bh));
    if (triangleIndex >= bh.triangleCount) return {};

    const std::size_t faceOff = sizeof(TcmsBrepHeader) + static_cast<std::size_t>(bh.entityCount) * sizeof(TcmsEntityRecord);
    const std::size_t mapOff  = faceOff
                              + static_cast<std::size_t>(bh.faceSlotCount) * sizeof(TcmsFaceSlotRecord)
                              + static_cast<std::size_t>(bh.vertexCount) * 24ULL
                              + static_cast<std::size_t>(bh.triangleCount) * 12ULL;
    const auto* faces = reinterpret_cast<const TcmsFaceSlotRecord*>(ptr + faceOff);
    const auto* triMap = reinterpret_cast<const std::uint32_t*>(ptr + mapOff);
    const std::uint32_t slot = triMap[triangleIndex];
    return (slot < bh.faceSlotCount) ? strn.get(faces[slot].handleStrId) : QString();
}

QString TcmsPacketInspector::lookupEdgeHandleBySegment(const QByteArray& bytes, std::uint32_t segmentIndex)
{
    ParsedStrn strn;
    const TcmsSectionEntry* sec = locateSectionChecked(bytes, "BEDG", &strn);
    if (!sec) return {};
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(bytes.constData()) + sec->byteOffset;
    TcmsBedgHeader eh{};
    std::memcpy(&eh, ptr, sizeof(eh));
    if (segmentIndex >= eh.segmentCount) return {};

    const std::size_t slotOff = sizeof(TcmsBedgHeader);
    const std::size_t mapOff  = slotOff
                              + static_cast<std::size_t>(eh.edgeSlotCount) * sizeof(TcmsEdgeSlotRecord)
                              + static_cast<std::size_t>(eh.segmentCount) * 24ULL;
    const auto* edgeSlots = reinterpret_cast<const TcmsEdgeSlotRecord*>(ptr + slotOff);
    const auto* segMap = reinterpret_cast<const std::uint32_t*>(ptr + mapOff);
    const std::uint32_t slot = segMap[segmentIndex];
    return (slot < eh.edgeSlotCount) ? strn.get(edgeSlots[slot].handleStrId) : QString();
}

std::pair<std::uint32_t, std::uint32_t> TcmsPacketInspector::lookupTriangleSpanForFace(
    const QByteArray& bytes, const QString& faceHandle)
{
    ParsedStrn strn;
    const TcmsSectionEntry* sec = locateSectionChecked(bytes, "BREP", &strn);
    if (!sec || faceHandle.isEmpty()) return {0U, 0U};
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(bytes.constData()) + sec->byteOffset;
    TcmsBrepHeader bh{};
    std::memcpy(&bh, ptr, sizeof(bh));
    const auto* faces = reinterpret_cast<const TcmsFaceSlotRecord*>(
        ptr + sizeof(TcmsBrepHeader) + static_cast<std::size_t>(bh.entityCount) * sizeof(TcmsEntityRecord));
    for (std::uint32_t i = 0; i < bh.faceSlotCount; ++i) {
        if (strn.get(faces[i].handleStrId) == faceHandle) {
            return {faces[i].firstTriangle, faces[i].triangleCount};
        }
    }
    return {0U, 0U};
}

std::pair<std::uint32_t, std::uint32_t> TcmsPacketInspector::lookupSegmentSpanForEdge(
    const QByteArray& bytes, const QString& edgeHandle)
{
    ParsedStrn strn;
    const TcmsSectionEntry* sec = locateSectionChecked(bytes, "BEDG", &strn);
    if (!sec || edgeHandle.isEmpty()) return {0U, 0U};
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(bytes.constData()) + sec->byteOffset;
    TcmsBedgHeader eh{};
    std::memcpy(&eh, ptr, sizeof(eh));
    const auto* edgeSlots = reinterpret_cast<const TcmsEdgeSlotRecord*>(ptr + sizeof(TcmsBedgHeader));
    for (std::uint32_t i = 0; i < eh.edgeSlotCount; ++i) {
        if (strn.get(edgeSlots[i].handleStrId) == edgeHandle) {
            return {edgeSlots[i].firstSegment, edgeSlots[i].segmentCount};
        }
    }
    return {0U, 0U};
}

} // namespace TubeCAD::Workspace
