// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/TcmsFormatV1.h
// Layer 2 Binary Wire Format Structures for TCMS v1 (ZERO VTK, ZERO QtGui/QtWidgets).
#pragma once

#include <cstdint>

namespace TubeCAD::Workspace {

inline constexpr std::uint64_t kMaxTcmsPacketBytes = 268435456ULL; // 256 MiB
inline constexpr std::uint32_t kMaxTcmsSections = 32U;

namespace TcmsFlags {
inline constexpr std::uint32_t HasBrep           = 1U << 0;
inline constexpr std::uint32_t HasBedg           = 1U << 1;
inline constexpr std::uint32_t HasGhost          = 1U << 2;
inline constexpr std::uint32_t HasSk2d           = 1U << 3;
inline constexpr std::uint32_t HasDatm           = 1U << 4;
inline constexpr std::uint32_t HasSlod           = 1U << 5;
inline constexpr std::uint32_t HasClampViolation = 1U << 6;
} // namespace TcmsFlags

struct TcmsHeaderV1 {
    char magic[4] = {'T', 'C', 'M', 'S'};
    std::uint16_t versionMajor = 1U;
    std::uint16_t versionMinor = 0U;
    std::uint32_t flags = 0U;
    std::uint32_t sectionCount = 0U;
    std::uint64_t totalByteLength = 0ULL;
    std::uint64_t rpcRequestId = 0ULL;
    std::uint64_t workspaceStateHash64 = 0ULL;
    float sceneBBoxMinMm[3] = {0.0f, 0.0f, 0.0f};
    float sceneBBoxMaxMm[3] = {0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(TcmsHeaderV1) == 64, "TcmsHeaderV1 must be 64 bytes");

struct TcmsSectionEntry {
    char fourCC[4] = {0, 0, 0, 0};
    std::uint32_t itemCount = 0U;
    std::uint32_t byteOffset = 0U; // Must satisfy byteOffset % 8 == 0
    std::uint32_t byteLength = 0U;
};
static_assert(sizeof(TcmsSectionEntry) == 16, "TcmsSectionEntry must be 16 bytes");

struct TcmsBrepHeader {
    std::uint32_t entityCount = 0U;
    std::uint32_t faceSlotCount = 0U;
    std::uint32_t vertexCount = 0U;
    std::uint32_t triangleCount = 0U;
    float linearDeflectionMm = 0.12f;
    float angularDeflectionRad = 0.20f;
    std::uint32_t reserved[2] = {0U, 0U};
};
static_assert(sizeof(TcmsBrepHeader) == 32, "TcmsBrepHeader must be 32 bytes");

struct TcmsEntityRecord {
    std::uint32_t handleStrId = 0U;
    std::uint32_t nameStrId = 0U;
    std::uint32_t entityFlags = 0U; // bit0=isTubeMember, bit1=hasClampViolation, bit2=isGhost, bit3=isCutGhost, bit4=isSheetMetal
    std::int32_t objectId = 0;
    std::uint32_t firstFaceSlot = 0U;
    std::uint32_t faceSlotCount = 0U;
};
static_assert(sizeof(TcmsEntityRecord) == 24, "TcmsEntityRecord must be 24 bytes");

struct TcmsFaceSlotRecord {
    std::uint32_t handleStrId = 0U;
    std::uint32_t entityIndex = 0U;
    std::uint16_t surfTypeEnum = 0U;
    std::uint16_t topoRoleEnum = 0U;
    std::uint32_t firstTriangle = 0U;
    std::uint32_t triangleCount = 0U;
    std::uint32_t rgba8Color = 0U;
};
static_assert(sizeof(TcmsFaceSlotRecord) == 24, "TcmsFaceSlotRecord must be 24 bytes");

struct TcmsBedgHeader {
    std::uint32_t edgeSlotCount = 0U;
    std::uint32_t segmentCount = 0U;
    std::uint32_t reserved[2] = {0U, 0U};
};
static_assert(sizeof(TcmsBedgHeader) == 16, "TcmsBedgHeader must be 16 bytes");

struct TcmsEdgeSlotRecord {
    std::uint32_t handleStrId = 0U;
    std::uint32_t entityIndex = 0U;
    std::uint16_t curveTypeEnum = 0U;
    std::uint16_t convexityEnum = 0U;
    std::uint32_t firstSegment = 0U;
    std::uint32_t segmentCount = 0U;
    float lengthMm = 0.0f;
    float radiusMm = 0.0f;
    std::uint32_t adjFaceSlot0 = 0xFFFFFFFFU;
    std::uint32_t adjFaceSlot1 = 0xFFFFFFFFU;
    std::uint32_t edgeFlags = 0U; // bit0=isClosed, bit1=isSheetBendUp, bit2=isSheetBendDown, bit3=isSheetEtch; exact 40-byte record
};
static_assert(sizeof(TcmsEdgeSlotRecord) == 40, "TcmsEdgeSlotRecord must be 40 bytes");

struct TcmsGpreHeader {
    std::uint32_t brepByteOffset = 0U;
    std::uint32_t brepByteLength = 0U;
    std::uint32_t bedgByteOffset = 0U;
    std::uint32_t bedgByteLength = 0U;
};
static_assert(sizeof(TcmsGpreHeader) == 16, "TcmsGpreHeader must be 16 bytes");

struct TcmsSk2dHeader {
    std::uint32_t sketchCount = 0U;
    std::uint32_t entityRecordCount = 0U;
    std::uint32_t segmentCount = 0U;
    std::uint32_t pointRecordCount = 0U;
    std::uint32_t profileCount = 0U;
    std::uint32_t profileVertexCount = 0U;
    std::uint32_t profileTriCount = 0U;
    std::uint32_t reserved = 0U;
};
static_assert(sizeof(TcmsSk2dHeader) == 32, "TcmsSk2dHeader must be 32 bytes");

struct TcmsSketchHeader {
    std::int32_t sketchId = 0;
    std::uint32_t nameStrId = 0U;
    std::int32_t dof = 0;
    std::uint32_t statusFlags = 0U;
    float origin[3] = {0.0f, 0.0f, 0.0f};
    float normal[3] = {0.0f, 0.0f, 1.0f};
    float uAxis[3] = {1.0f, 0.0f, 0.0f};
    float vAxis[3] = {0.0f, 1.0f, 0.0f};
};
static_assert(sizeof(TcmsSketchHeader) == 64, "TcmsSketchHeader must be 64 bytes");

struct TcmsSketchEntityRecord {
    std::int32_t sketchId = 0;
    std::int32_t entityId = 0;
    std::uint16_t kind = 0U;
    std::uint16_t flags = 0U;
    std::uint32_t firstSegment = 0U;
    std::uint32_t segmentCount = 0U;
    std::uint32_t rgba8Color = 0U;
};
static_assert(sizeof(TcmsSketchEntityRecord) == 24, "TcmsSketchEntityRecord must be 24 bytes");

struct TcmsSketchPointRecord {
    std::int32_t sketchId = 0;
    std::int32_t pointEntityId = 0;
    float worldPos[3] = {0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(TcmsSketchPointRecord) == 20, "TcmsSketchPointRecord must be 20 bytes");

struct TcmsSketchProfileRecord {
    std::int32_t sketchId = 0;
    std::int32_t profileIndex = 0;
    std::uint32_t firstTri = 0U;
    std::uint32_t triCount = 0U;
};
static_assert(sizeof(TcmsSketchProfileRecord) == 16, "TcmsSketchProfileRecord must be 16 bytes");

struct TcmsDatmHeader {
    std::uint32_t planeCount = 0U;
    std::uint32_t datumPointCount = 0U;
    std::uint32_t datumAxisCount = 0U;
    std::uint32_t liveSectionLoopCount = 0U;
    std::uint32_t liveSectionSegCount = 0U;
};
static_assert(sizeof(TcmsDatmHeader) == 20, "TcmsDatmHeader must be 20 bytes");

struct TcmsPlaneRecord {
    std::int32_t planeId = 0;
    std::uint32_t nameStrId = 0U;
    std::uint32_t flags = 0U;
    float halfExtentMm = 100.0f;
    float origin[3] = {0.0f, 0.0f, 0.0f};
    float normal[3] = {0.0f, 0.0f, 1.0f};
    float uAxis[3] = {1.0f, 0.0f, 0.0f};
    float vAxis[3] = {0.0f, 1.0f, 0.0f};
};
static_assert(sizeof(TcmsPlaneRecord) == 64, "TcmsPlaneRecord must be 64 bytes");

struct TcmsDatumPointRecord {
    std::uint32_t nameStrId = 0U;
    std::uint32_t visible = 1U;
    float pos[3] = {0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(TcmsDatumPointRecord) == 20, "TcmsDatumPointRecord must be 20 bytes");

struct TcmsDatumAxisRecord {
    std::uint32_t nameStrId = 0U;
    std::uint32_t visible = 1U;
    float p1[3] = {0.0f, 0.0f, 0.0f};
    float p2[3] = {0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(TcmsDatumAxisRecord) == 32, "TcmsDatumAxisRecord must be 32 bytes");

struct TcmsSlodHeader {
    std::uint64_t sourceTriangleCount = 0ULL;
    std::uint64_t contentDigest64 = 0ULL;
    std::uint32_t lodVertexCount = 0U;
    std::uint32_t lodTriangleCount = 0U;
    float cellSizeMm = 0.0f;
    std::uint32_t wasDecimated = 0U;
    float scanTransformColMajor4x4[16] = {};
};
static_assert(sizeof(TcmsSlodHeader) == 96, "TcmsSlodHeader must be 96 bytes");

} // namespace TubeCAD::Workspace
