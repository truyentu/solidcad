// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/WebSceneTessellator.h
// Layer 2 Binary TCMS v1 Scene Tessellator & Packet Inspector (ZERO VTK, ZERO QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <utility>

namespace TubeCAD::Workspace {

struct TessellateSceneOptions {
    double linearDeflectionMm = 0.12;
    double angularDeflectionRad = 0.20;
    bool includeCadBRep = true;
    bool includeGhostPreview = true;
    bool includeSketches = true;
    bool includeDatums = true;
    bool includeStlLod = false;
    std::uint32_t stlTargetMaxTriangles = 250000U;
    std::uint64_t rpcRequestId = 0ULL;
};

struct TessellateSceneResult {
    bool ok = false;
    QString errorCode;
    QString errorMessage;
    QByteArray tcmsBytes;
    std::uint32_t entityCount = 0U;
    std::uint32_t faceSlotCount = 0U;
    std::uint32_t brepTriangleCount = 0U;
    std::uint32_t edgeSlotCount = 0U;
    std::uint32_t brepSegmentCount = 0U;
    std::uint32_t sketchCount = 0U;
    std::uint32_t stlLodTriangleCount = 0U;
    double tessellateTimeMs = 0.0;
};

class WebSceneTessellator {
public:
    static TessellateSceneResult tessellate(
        const CadWorkspaceDocument& ws,
        const TessellateSceneOptions& opts = {},
        const CadWorkspaceDocument* stagedGhostPreview = nullptr);

    // Pure Layer-2 2D polygon + multi-hole bridge ear-clipping fallback (0% VTK)
    static bool triangulatePolygonWithHoles2D(
        const std::vector<Eigen::Vector2d>& outerPolygon2D,
        const std::vector<std::vector<Eigen::Vector2d>>& innerPolygons2D,
        std::vector<Eigen::Vector2d>& outVertices2D,
        std::vector<std::uint32_t>& outTriIndices);
};

class TcmsPacketInspector {
public:
    static bool validatePacket(const QByteArray& bytes,
                               QString* outErrorCode = nullptr,
                               QString* outErrorMsg = nullptr);
    static QString lookupFaceHandleByTriangle(const QByteArray& bytes, std::uint32_t triangleIndex);
    static QString lookupEdgeHandleBySegment(const QByteArray& bytes, std::uint32_t segmentIndex);
    static std::pair<std::uint32_t, std::uint32_t> lookupTriangleSpanForFace(
        const QByteArray& bytes, const QString& faceHandle);
    static std::pair<std::uint32_t, std::uint32_t> lookupSegmentSpanForEdge(
        const QByteArray& bytes, const QString& edgeHandle);
};

} // namespace TubeCAD::Workspace
