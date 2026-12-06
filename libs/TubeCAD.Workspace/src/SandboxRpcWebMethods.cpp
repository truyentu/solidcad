// libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp
// Layer 2 Web Lite JSON-RPC 2.0 methods, Host-FS Sandbox Guard, TCEX/TCSB/TCMS Binary Framing (ZERO VTK/QtGui).

#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QJsonArray>

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace TubeCAD::Workspace {

namespace {

constexpr int kRpcMethodNotFound = -32601;
constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;
constexpr std::size_t kMaxConcurrentStlStreams = 4ULL;

std::vector<int> parseIntArray(const QJsonValue& val)
{
    std::vector<int> out;
    if (!val.isArray()) return out;
    for (const QJsonValue& item : val.toArray()) {
        if (item.isDouble()) out.push_back(item.toInt());
    }
    return out;
}

QByteArray wrapTcexFrame(std::uint16_t formatEnum, std::uint64_t rpcRequestId, const QByteArray& rawBytes)
{
    TcexHeaderV1 hdr{};
    hdr.version = 1U;
    hdr.formatEnum = formatEnum;
    hdr.rpcRequestId = rpcRequestId;
    QByteArray frame(reinterpret_cast<const char*>(&hdr), static_cast<qsizetype>(sizeof(hdr)));
    frame.append(rawBytes);
    return frame;
}

TessellateSceneOptions parseTessellateOptions(const QJsonObject& params, std::uint64_t rpcRequestId)
{
    TessellateSceneOptions opts;
    opts.linearDeflectionMm = params.value(QStringLiteral("linearDeflectionMm")).toDouble(0.12);
    opts.angularDeflectionRad = params.value(QStringLiteral("angularDeflectionRad")).toDouble(0.20);
    opts.includeCadBRep = params.value(QStringLiteral("includeCadBRep")).toBool(true);
    opts.includeGhostPreview = params.value(QStringLiteral("includeGhostPreview")).toBool(true);
    opts.includeSketches = params.value(QStringLiteral("includeSketches")).toBool(true);
    opts.includeDatums = params.value(QStringLiteral("includeDatums")).toBool(true);
    opts.includeStlLod = params.value(QStringLiteral("includeStlLod")).toBool(false);
    opts.stlTargetMaxTriangles = static_cast<std::uint32_t>(
        std::max(1000, params.value(QStringLiteral("stlTargetMaxTriangles")).toInt(250000)));
    opts.rpcRequestId = rpcRequestId;
    return opts;
}

QJsonObject makeBinaryRpcError(const QJsonValue& idVal, int rpcCode, const QString& errCode, const QString& msg)
{
    return QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), idVal},
        {QStringLiteral("error"), QJsonObject{
            {QStringLiteral("code"), rpcCode},
            {QStringLiteral("message"), msg},
            {QStringLiteral("data"), QJsonObject{{QStringLiteral("errorCode"), errCode}}}
        }}
    };
}

} // namespace

QByteArray SandboxRpcServer::takePendingBinaryAttachment() noexcept
{
    QByteArray out = std::move(m_pendingBinaryAttachment);
    m_pendingBinaryAttachment.clear();
    return out;
}

bool SandboxRpcServer::maybeAttachSceneTcms(QJsonObject& ioResult,
                                            const QJsonObject& params,
                                            bool forceAttach,
                                            QString* outErrorMsg)
{
    if (!forceAttach && !params.value(QStringLiteral("returnSceneTcms")).toBool(false)) {
        return true;
    }
    const TessellateSceneOptions opts = parseTessellateOptions(params, m_currentRpcRequestId);
    const TessellateSceneResult tres = WebSceneTessellator::tessellate(m_workspace, opts, m_stagedPreview.get());
    if (!tres.ok) {
        if (outErrorMsg) *outErrorMsg = tres.errorCode + QStringLiteral(": ") + tres.errorMessage;
        return false;
    }
    m_pendingBinaryAttachment = tres.tcmsBytes;
    const QJsonObject summary{
        {QStringLiteral("rpcRequestId"), static_cast<qint64>(m_currentRpcRequestId)},
        {QStringLiteral("byteLength"), tres.tcmsBytes.size()},
        {QStringLiteral("entityCount"), static_cast<qint64>(tres.entityCount)},
        {QStringLiteral("faceSlotCount"), static_cast<qint64>(tres.faceSlotCount)},
        {QStringLiteral("brepTriangleCount"), static_cast<qint64>(tres.brepTriangleCount)},
        {QStringLiteral("edgeSlotCount"), static_cast<qint64>(tres.edgeSlotCount)},
        {QStringLiteral("brepSegmentCount"), static_cast<qint64>(tres.brepSegmentCount)},
        {QStringLiteral("sketchCount"), static_cast<qint64>(tres.sketchCount)},
        {QStringLiteral("stlLodTriangleCount"), static_cast<qint64>(tres.stlLodTriangleCount)},
        {QStringLiteral("tessellateTimeMs"), tres.tessellateTimeMs}
    };
    ioResult[QStringLiteral("hasBinaryAttachment")] = true;
    ioResult[QStringLiteral("tcmsSummary")] = summary;
    if (forceAttach) {
        for (auto it = summary.begin(); it != summary.end(); ++it) {
            ioResult[it.key()] = it.value();
        }
    }
    return true;
}

QJsonObject SandboxRpcServer::handleBinaryFrame(const QByteArray& binaryFrame)
{
    m_pendingBinaryAttachment.clear();
    if (binaryFrame.size() < static_cast<qsizetype>(sizeof(TcsbHeaderV1))) {
        return makeBinaryRpcError(QJsonValue::Null, kRpcInvalidParams,
                                  QStringLiteral("ERR_TCSB_TRUNCATED"),
                                  QStringLiteral("ERR_TCSB_TRUNCATED: Binary TCSB frame < 24 bytes."));
    }

    TcsbHeaderV1 hdr{};
    std::memcpy(&hdr, binaryFrame.constData(), sizeof(hdr));
    const qint64 respId = static_cast<qint64>(hdr.rpcRequestId);
    if (std::memcmp(hdr.magic, "TCSB", 4) != 0) {
        return makeBinaryRpcError(respId, kRpcInvalidParams,
                                  QStringLiteral("ERR_TCSB_BAD_MAGIC"),
                                  QStringLiteral("ERR_TCSB_BAD_MAGIC: Expected 'TCSB' FourCC."));
    }

    auto it = m_stlStreams.find(hdr.streamId);
    if (it == m_stlStreams.end() || !it->second) {
        return makeBinaryRpcError(respId, kRpcInvalidParams,
                                  QStringLiteral("ERR_STL_STREAM_NOT_FOUND"),
                                  QStringLiteral("ERR_STL_STREAM_NOT_FOUND: Unknown streamId."));
    }

    const auto* chunkPtr = reinterpret_cast<const std::uint8_t*>(binaryFrame.constData() + sizeof(TcsbHeaderV1));
    const std::size_t chunkLen = static_cast<std::size_t>(binaryFrame.size()) - sizeof(TcsbHeaderV1);
    std::string err;
    if (!it->second->ingestor.pushChunk(chunkPtr, chunkLen, &err)) {
        const QString code = QString::fromStdString(it->second->ingestor.lastErrorCode());
        m_stlStreams.erase(it);
        return makeBinaryRpcError(respId, kRpcApplicationError, code,
                                  code + QStringLiteral(": ") + QString::fromStdString(err));
    }

    return QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), respId},
        {QStringLiteral("result"), QJsonObject{
            {QStringLiteral("streamId"), static_cast<qint64>(hdr.streamId)},
            {QStringLiteral("chunkIndex"), static_cast<qint64>(hdr.chunkIndex)},
            {QStringLiteral("bytesIngested"), static_cast<qint64>(it->second->ingestor.bytesIngested())},
            {QStringLiteral("parsedTriangles"), static_cast<qint64>(it->second->ingestor.parsedTriangleCount())}
        }}
    };
}

QJsonObject SandboxRpcServer::dispatchWebMethod(const QString& method,
                                                const QJsonObject& params,
                                                int* outRpcErrorCode,
                                                QString* outErrorMsg)
{
    if (method == QLatin1String("workspace.tessellate_scene")) {
        if (params.value(QStringLiteral("clearStagedGhost")).toBool(false)) {
            m_stagedPreview.reset();
        }
        QJsonObject out{{QStringLiteral("ok"), true}};
        if (!maybeAttachSceneTcms(out, params, /*forceAttach=*/true, outErrorMsg)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            return {};
        }
        return out;
    }

    if (method == QLatin1String("workspace.serialize")) {
        int schemaVer = params.value(QStringLiteral("schemaVersion")).toInt(CadWorkspaceDocument::kSchemaVersionV3);
        if (schemaVer != CadWorkspaceDocument::kSchemaVersionV2 && schemaVer != CadWorkspaceDocument::kSchemaVersionV3) {
            schemaVer = CadWorkspaceDocument::kSchemaVersionV3;
        }
        return QJsonObject{
            {QStringLiteral("schemaVersion"), schemaVer},
            {QStringLiteral("stateHash"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("projectJson"), m_workspace.serializeToJson(schemaVer)}
        };
    }

    if (method == QLatin1String("workspace.export_step_bytes")) {
        Model::StepExportOptions sopts;
        sopts.unit = params.value(QStringLiteral("unit")).toString(QStringLiteral("MM"));
        const std::vector<int> selBodies = parseIntArray(params.value(QStringLiteral("selectedBodyIds")));
        const std::vector<int> selTubes  = parseIntArray(params.value(QStringLiteral("selectedTubeIds")));
        const bool includeSolids = params.value(QStringLiteral("includeSolidBodies")).toBool(true);
        const bool includeTubes  = params.value(QStringLiteral("includeTubeMembers")).toBool(true);

        std::vector<TopoDS_Shape> shapes;
        if (includeSolids) {
            for (const auto& body : m_workspace.partDocument().bodyRegistry().activeBodies()) {
                if (!selBodies.empty() &&
                    std::find(selBodies.begin(), selBodies.end(), body.bodyId) == selBodies.end()) {
                    continue;
                }
                if (!body.shape.IsNull()) shapes.push_back(body.shape);
            }
        }
        if (includeTubes) {
            const auto& hid = m_workspace.hiddenTubeMemberIds();
            for (const auto& tm : m_workspace.tubeAssembly().members()) {
                if (!selTubes.empty()) {
                    if (std::find(selTubes.begin(), selTubes.end(), tm.id) == selTubes.end()) continue;
                } else if (std::find(hid.begin(), hid.end(), tm.id) != hid.end()) {
                    continue;
                }
                if (!tm.activeShape().IsNull()) shapes.push_back(tm.activeShape());
            }
        }
        if (params.value(QStringLiteral("includeSheetMetal")).toBool(true)) {
            for (const auto& sp : m_workspace.sheetMetalAssembly().parts()) {
                if (!sp.foldedShape.IsNull()) shapes.push_back(sp.foldedShape);
            }
        }

        const auto sres = Model::StepPartExporter::exportShapesToBytes(shapes, sopts);
        if (!sres.ok) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = sres.errorMessage;
            return {};
        }

        const QString enc = params.value(QStringLiteral("encoding")).toString(QStringLiteral("binary")).toLower();
        QJsonObject out{
            {QStringLiteral("ok"), true},
            {QStringLiteral("encoding"), enc},
            {QStringLiteral("exportedBodyCount"), sres.exportedBodyCount},
            {QStringLiteral("totalVolumeMm3"), sres.totalVolumeMm3},
            {QStringLiteral("byteLength"), sres.stepBytes.size()}
        };
        if (enc == QLatin1String("base64")) {
            out[QStringLiteral("hasBinaryAttachment")] = false;
            out[QStringLiteral("stepBase64")] = QString::fromLatin1(sres.stepBytes.toBase64());
        } else {
            m_pendingBinaryAttachment = wrapTcexFrame(1U, m_currentRpcRequestId, sres.stepBytes);
            out[QStringLiteral("hasBinaryAttachment")] = true;
            out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(m_currentRpcRequestId);
        }
        return out;
    }

    if (method == QLatin1String("workspace.export_dxf_bytes")) {
        Model::FlatPlateDxfReport drep;
        if (params.contains(QStringLiteral("bodyId"))) {
            const int targetBodyId = params.value(QStringLiteral("bodyId")).toInt(-1);
            TopoDS_Shape found;
            for (const auto& b : m_workspace.partDocument().bodyRegistry().activeBodies()) {
                if (b.bodyId == targetBodyId) { found = b.shape; break; }
            }
            if (found.IsNull()) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
                if (outErrorMsg) *outErrorMsg = QStringLiteral("Active solid bodyId %1 not found.").arg(targetBodyId);
                return {};
            }
            drep = Model::FlatPlateDxfExporter::exportShapeToDxfBytes(found);
        } else {
            drep = Model::FlatPlateDxfExporter::exportPartToDxfBytes(
                m_workspace.partDocument(), params.value(QStringLiteral("featureIdFilter")).toInt(-1));
        }

        if (!drep.success) {
            m_currentAppErrorCode = drep.errorCode;
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = drep.errorCode + QStringLiteral(": ") + drep.errorMessage;
            return {};
        }

        const QString enc = params.value(QStringLiteral("encoding")).toString(QStringLiteral("binary")).toLower();
        QJsonObject out{
            {QStringLiteral("ok"), true},
            {QStringLiteral("encoding"), enc},
            {QStringLiteral("thicknessMm"), drep.thicknessMm},
            {QStringLiteral("outerEntityCount"), drep.outerEntityCount},
            {QStringLiteral("holeLoopCount"), drep.holeLoopCount},
            {QStringLiteral("totalEntityCount"), drep.totalEntityCount},
            {QStringLiteral("byteLength"), drep.dxfBytes.size()}
        };
        if (enc == QLatin1String("base64")) {
            out[QStringLiteral("hasBinaryAttachment")] = false;
            out[QStringLiteral("dxfBase64")] = QString::fromLatin1(drep.dxfBytes.toBase64());
        } else {
            m_pendingBinaryAttachment = wrapTcexFrame(2U, m_currentRpcRequestId, drep.dxfBytes);
            out[QStringLiteral("hasBinaryAttachment")] = true;
            out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(m_currentRpcRequestId);
        }
        return out;
    }

    if (method == QLatin1String("workspace.export_ybc_json")) {
        const std::vector<int> filterIds = parseIntArray(params.value(QStringLiteral("tubeIds")));
        const auto& hid = m_workspace.hiddenTubeMemberIds();
        std::vector<const TubeCore::TubeFrameMember*> sorted;
        for (const auto& tm : m_workspace.tubeAssembly().members()) {
            if (!filterIds.empty()) {
                if (std::find(filterIds.begin(), filterIds.end(), tm.id) == filterIds.end()) continue;
            } else if (std::find(hid.begin(), hid.end(), tm.id) != hid.end()) {
                continue;
            }
            sorted.push_back(&tm);
        }
        std::sort(sorted.begin(), sorted.end(),
                  [](const TubeCore::TubeFrameMember* a, const TubeCore::TubeFrameMember* b) { return a->id < b->id; });

        QJsonArray membersArr;
        for (const auto* tm : sorted) {
            QJsonArray ybcArr;
            double devLen = 0.0;
            if (tm->kind == TubeCore::TubeMemberKind::BentTube) {
                devLen = tm->bentValidation.totalDevelopedLengthMm;
                for (const auto& row : tm->bentValidation.ybcTable) {
                    ybcArr.append(QJsonObject{
                        {QStringLiteral("bendIndex"), row.bendIndex},
                        {QStringLiteral("feedY_mm"), row.feedY_mm},
                        {QStringLiteral("rotateB_deg"), row.rotateB_deg},
                        {QStringLiteral("bendC_deg"), row.bendC_deg},
                        {QStringLiteral("clr_mm"), row.clr_mm}
                    });
                }
            }
            membersArr.append(QJsonObject{
                {QStringLiteral("id"), tm->id},
                {QStringLiteral("handle"), QStringLiteral("T%1").arg(tm->id)},
                {QStringLiteral("name"), tm->name()},
                {QStringLiteral("kind"), tm->kind == TubeCore::TubeMemberKind::BentTube
                    ? QStringLiteral("BentTube") : QStringLiteral("CutWeldMember")},
                {QStringLiteral("outerDiameterMm"), tm->outerDiameterMm()},
                {QStringLiteral("wallThicknessMm"), tm->wallThicknessMm()},
                {QStringLiteral("totalDevelopedLengthMm"), devLen},
                {QStringLiteral("ybcTable"), ybcArr} // Guaranteed empty for CutWeldMember per DEC-SC-004
            });
        }
        return QJsonObject{{QStringLiteral("members"), membersArr}};
    }

    if (method == QLatin1String("scan.stream_begin")) {
        const qint64 totalBytesSigned = params.value(QStringLiteral("totalFileBytes")).toInteger(0);
        if (totalBytesSigned <= 0) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("totalFileBytes must be > 0.");
            return {};
        }
        if (m_stlStreams.size() >= kMaxConcurrentStlStreams) {
            m_stlStreams.erase(m_stlStreams.begin());
        }
        Scan::StlStreamOptions sopts;
        if (params.contains(QStringLiteral("maxAllowedTriangles"))) {
            sopts.maxAllowedTriangles = static_cast<std::uint64_t>(
                std::max<qint64>(1, params.value(QStringLiteral("maxAllowedTriangles")).toInteger(25000000)));
        }
        auto session = std::make_unique<ActiveStlStream>(sopts);
        session->fileName = params.value(QStringLiteral("fileName")).toString(QStringLiteral("streamed_scan.stl"));
        std::string sErr;
        if (!session->ingestor.begin(static_cast<std::uint64_t>(totalBytesSigned), &sErr)) {
            m_currentAppErrorCode = QString::fromStdString(session->ingestor.lastErrorCode());
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QString::fromStdString(sErr);
            return {};
        }
        const std::uint32_t sid = m_nextStlStreamId++;
        m_stlStreams[sid] = std::move(session);
        return QJsonObject{
            {QStringLiteral("streamId"), static_cast<qint64>(sid)},
            {QStringLiteral("recommendedChunkBytes"), static_cast<qint64>(Scan::StlStreamIngestor::kRecommendedChunkBytes)}
        };
    }

    if (method == QLatin1String("scan.stream_chunk")) {
        const auto sid = static_cast<std::uint32_t>(params.value(QStringLiteral("streamId")).toInt(0));
        auto it = m_stlStreams.find(sid);
        if (it == m_stlStreams.end() || !it->second) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_STL_STREAM_NOT_FOUND: Invalid streamId.");
            return {};
        }
        const QByteArray raw = QByteArray::fromBase64(params.value(QStringLiteral("dataBase64")).toString().toLatin1());
        std::string sErr;
        if (!it->second->ingestor.pushChunk(
                reinterpret_cast<const std::uint8_t*>(raw.constData()),
                static_cast<std::size_t>(raw.size()),
                &sErr)) {
            m_currentAppErrorCode = QString::fromStdString(it->second->ingestor.lastErrorCode());
            m_stlStreams.erase(it);
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = m_currentAppErrorCode + QStringLiteral(": ") + QString::fromStdString(sErr);
            return {};
        }
        return QJsonObject{
            {QStringLiteral("streamId"), static_cast<qint64>(sid)},
            {QStringLiteral("chunkIndex"), params.value(QStringLiteral("chunkIndex")).toInteger(0)},
            {QStringLiteral("bytesIngested"), static_cast<qint64>(it->second->ingestor.bytesIngested())},
            {QStringLiteral("parsedTriangles"), static_cast<qint64>(it->second->ingestor.parsedTriangleCount())}
        };
    }

    if (method == QLatin1String("scan.stream_finish")) {
        const auto sid = static_cast<std::uint32_t>(params.value(QStringLiteral("streamId")).toInt(0));
        auto it = m_stlStreams.find(sid);
        if (it == m_stlStreams.end() || !it->second) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_STL_STREAM_NOT_FOUND: Invalid streamId.");
            return {};
        }
        std::unique_ptr<ActiveStlStream> sess = std::move(it->second);
        m_stlStreams.erase(it);

        std::string sErr;
        const std::size_t reallocs = sess->ingestor.vertexReallocCount();
        auto mesh = sess->ingestor.finish(&sErr);
        if (!mesh) {
            m_currentAppErrorCode = QString::fromStdString(sess->ingestor.lastErrorCode());
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = m_currentAppErrorCode + QStringLiteral(": ") + QString::fromStdString(sErr);
            return {};
        }

        // Release any previous scan mesh + BVH BEFORE building the replacement ScanBvh so old & new BVHs
        // never coexist in wasm32 linear memory when replacing a 366 MB scan directly without workspace.load!
        m_attachedShmName.clear();
        m_workspace.setRawScanResources(nullptr, nullptr);

        const bool buildBvh = params.value(QStringLiteral("buildBvh")).toBool(true);
        auto bvh = buildBvh ? Scan::ScanBvh::build(mesh) : nullptr;
        m_workspace.scanRef().filePath = sess->fileName;
        m_workspace.scanRef().originalTriangles = static_cast<qint64>(mesh->triangleCount());
        // Automatically invokes PartDocument::rebindUpToStlTargets() + recompute()
        m_workspace.setRawScanResources(mesh, bvh);

        QJsonObject out{
            {QStringLiteral("finished"), true},
            {QStringLiteral("streamId"), static_cast<qint64>(sid)},
            {QStringLiteral("triangleCount"), static_cast<qint64>(mesh->triangleCount())},
            {QStringLiteral("contentDigest64"), QString::number(mesh->contentDigest64(), 16)},
            {QStringLiteral("vertexReallocCount"), static_cast<qint64>(reallocs)},
            {QStringLiteral("bvhBuilt"), bvh != nullptr},
            {QStringLiteral("stateHash"), m_workspace.computeWorkspaceStateHash()}
        };
        if (params.value(QStringLiteral("returnStlLodTcms")).toBool(true)) {
            QJsonObject tParams = params;
            tParams[QStringLiteral("includeStlLod")] = true;
            if (!maybeAttachSceneTcms(out, tParams, /*forceAttach=*/true, outErrorMsg)) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
                return {};
            }
        }
        return out;
    }

    if (outRpcErrorCode) *outRpcErrorCode = kRpcMethodNotFound;
    if (outErrorMsg) *outErrorMsg = QStringLiteral("Unknown RPC method: '%1'").arg(method);
    return {};
}

} // namespace TubeCAD::Workspace
