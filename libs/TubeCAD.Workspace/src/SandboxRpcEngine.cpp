// libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp
// Layer 2 Headless JSON-RPC 2.0 / MCP-Compatible Sandbox Server (AD-03, ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include "SandboxRpcCadTools.h"
#include "SandboxRpcSurfaceTools.h"
#include "SandboxRpcWebP4Bridge.h"

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/ContractComplianceVerifier.h>
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

#include <Standard_Failure.hxx>

#include <cstdio>
#include <exception>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace TubeCAD::Workspace {

namespace {

constexpr int kRpcParseError = -32700;
constexpr int kRpcInvalidRequest = -32600;
constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

VerifyOptions parseVerifyOptions(const QJsonObject& vo)
{
    return ContractComplianceVerifier::parseVerifyOptionsJson(vo);
}

} // namespace

SandboxRpcServer::SandboxRpcServer() = default;
SandboxRpcServer::~SandboxRpcServer() = default;

bool SandboxRpcServer::loadWorkspaceFile(const QString& projectPath, QString* errorOut)
{
    m_stagedPreview.reset();
    m_undoStack.clear(); m_redoStack.clear(); m_stlStreams.clear();
    return m_workspace.loadFromFile(projectPath, errorOut);
}

bool SandboxRpcServer::attachSharedScan(const QString& mappingName, double* outAttachMs, QString* errorOut)
{
    const auto res = Scan::ScanSharedMemoryClient::attachReadOnly(mappingName.toStdString());
    if (!res.valid) {
        if (errorOut) *errorOut = QString::fromStdString(res.errorMessage);
        return false;
    }
    m_attachedShmName = mappingName;
    m_lastShmAttachMs = res.attachTimeMs;
    m_workspace.setRawScanResources(res.mesh, res.bvh);
    if (outAttachMs) *outAttachMs = res.attachTimeMs;
    return true;
}

QJsonObject SandboxRpcServer::dispatchMethod(const QString& method,
                                             const QJsonObject& params,
                                             int* outRpcErrorCode,
                                             QString* outErrorMsg)
{
    if (outRpcErrorCode) *outRpcErrorCode = 0;
    if (outErrorMsg) outErrorMsg->clear();
    m_currentAppErrorCode.clear();
    if (!checkMethodHostFsGuard(method, params, &m_currentAppErrorCode, outErrorMsg)) {
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        return {};
    }

    bool sketchOrCatHandled = false;
    QJsonObject sketchOrCatOut = dispatchSketchAndCatalogMethod(
        method, params, &sketchOrCatHandled, outRpcErrorCode, outErrorMsg);
    if (sketchOrCatHandled) return sketchOrCatOut;

    // Session & Shared-Memory management
    if (method == QLatin1String("sandbox.shutdown")) {
        m_shutdownRequested = true;
        return QJsonObject{{QStringLiteral("shutdown"), true}};
    }
    if (method == QLatin1String("scan.attach_shared_memory")) {
        const QString shmName = params.value(QStringLiteral("sharedMemoryName")).toString(
            params.value(QStringLiteral("mappingName")).toString());
        double attachMs = 0.0;
        QString err;
        if (!attachSharedScan(shmName, &attachMs, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        return QJsonObject{
            {QStringLiteral("attached"), true},
            {QStringLiteral("sharedMemoryName"), shmName},
            {QStringLiteral("attachTimeMs"), attachMs},
            {QStringLiteral("triangleCount"), static_cast<qint64>(m_workspace.rawScanMesh()->triangleCount())},
            {QStringLiteral("contentDigest64"), QString::number(m_workspace.rawScanMesh()->contentDigest64(), 16)}
        };
    }
    if (method == QLatin1String("workspace.load")) {
        m_stagedPreview.reset();
        m_undoStack.clear(); m_redoStack.clear(); m_stlStreams.clear();
        m_attachedShmName.clear();
        m_workspace.scanRef() = {};
        m_workspace.setRawScanResources(nullptr, nullptr);
        QString err;
        bool ok = false;
        if (params.contains(QStringLiteral("projectJson"))) {
            QJsonObject projObj = params.value(QStringLiteral("projectJson")).toObject();
            if (!sanitizeProjectJsonForHostFs(projObj, &m_currentAppErrorCode, &err)) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
                if (outErrorMsg) *outErrorMsg = err;
                return {};
            }
            ok = m_workspace.deserializeFromJson(projObj, QString(), &err);
        } else if (params.contains(QStringLiteral("projectPath"))) {
            ok = loadWorkspaceFile(resolveHostPath(params.value(QStringLiteral("projectPath")).toString()), &err);
        } else {
            ok = m_workspace.deserializeFromJson(CadWorkspaceDocument{}.serializeToJson(), QString(), &err);
        }
        if (ok && params.contains(QStringLiteral("stlFilePath"))) {
            const QString stlPath = resolveHostPath(params.value(QStringLiteral("stlFilePath")).toString());
            std::string sErr;
            auto mesh = Scan::ImmutableRawMesh::loadFromFile(stlPath.toStdString(), &sErr);
            auto bvh = mesh ? Scan::ScanBvh::build(mesh) : nullptr;
            if (!mesh || !bvh) {
                ok = false;
                err = QString::fromStdString(sErr.empty() ? "Failed to load stlFilePath" : sErr);
            } else {
                m_workspace.scanRef().filePath = stlPath;
                m_workspace.scanRef().originalTriangles = static_cast<qint64>(mesh->triangleCount());
                m_workspace.setRawScanResources(std::move(mesh), std::move(bvh));
            }
        }
        if (params.contains(QStringLiteral("sharedMemoryName"))) {
            ok = ok && attachSharedScan(params.value(QStringLiteral("sharedMemoryName")).toString(), nullptr, &err);
        }
        if (!ok) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        QJsonObject res{
            {QStringLiteral("loaded"), true},
            {QStringLiteral("stateHash"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
            {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())}
        };
        maybeAttachSceneTcms(res, params, false, nullptr);
        return res;
    }

    // === Primitive 1: workspace.capture_snapshot ===
    if (method == QLatin1String("workspace.capture_snapshot")) {
        SnapshotCaptureOptions copts;
        copts.detailLevel = snapshotDetailLevelFromString(
            params.value(QStringLiteral("detailLevel")).toString(QStringLiteral("Standard")));
        copts.orthoQuadSheetPngPath = resolveHostPath(params.value(QStringLiteral("orthoQuadSheetPngPath")).toString(
            params.value(QStringLiteral("renderOrthoPngPath")).toString()));
        copts.hlrHiddenLineSvgPath = resolveHostPath(params.value(QStringLiteral("hlrHiddenLineSvgPath")).toString(
            params.value(QStringLiteral("exportHlrSvgPath")).toString()));
        copts.stlClearanceOverlayPngPath = resolveHostPath(params.value(QStringLiteral("stlClearanceOverlayPngPath")).toString());
        copts.includeOrthoQuadPngBase64 = params.value(QStringLiteral("includeOrthoQuadPngBase64")).toBool(false);
        copts.includeHlrSvg = params.value(QStringLiteral("includeHlrSvg")).toBool(false);
        for (const QJsonValue& sv : params.value(QStringLiteral("activeUserSelection")).toArray()) {
            const QJsonObject so = sv.toObject();
            const QString handle = so.value(QStringLiteral("handle")).toString().trimmed();
            if (handle.isEmpty()) continue;
            ActiveSelectionHint hint;
            hint.handle = handle;
            hint.category = so.value(QStringLiteral("category")).toString(QStringLiteral("Unknown"));
            const QJsonArray pt = so.value(QStringLiteral("pickedPointWorld")).toArray();
            if (pt.size() == 3) {
                hint.pickedPointWorld = Eigen::Vector3d(pt[0].toDouble(), pt[1].toDouble(), pt[2].toDouble());
            }
            copts.activeUserSelection.push_back(std::move(hint));
        }
        if (params.value(QStringLiteral("roiBoxMm")).isObject()) {
            const QJsonObject rb = params.value(QStringLiteral("roiBoxMm")).toObject();
            const QJsonArray mn = rb.value(QStringLiteral("min")).toArray();
            const QJsonArray mx = rb.value(QStringLiteral("max")).toArray();
            if (mn.size() == 3 && mx.size() == 3) {
                copts.hasRoiBox = true;
                copts.roiMinMm = Eigen::Vector3d(mn[0].toDouble(), mn[1].toDouble(), mn[2].toDouble());
                copts.roiMaxMm = Eigen::Vector3d(mx[0].toDouble(), mx[1].toDouble(), mx[2].toDouble());
            }
        }
        const QJsonArray fhArr = params.contains(QStringLiteral("focusHandles"))
            ? params.value(QStringLiteral("focusHandles")).toArray()
            : params.value(QStringLiteral("roiFocusHandles")).toArray();
        for (const QJsonValue& v : fhArr) {
            const QString h = v.toString().trimmed();
            if (!h.isEmpty()) copts.focusHandles.append(h);
        }
        if (params.contains(QStringLiteral("roiPaddingRatio"))) {
            copts.roiPaddingRatio = params.value(QStringLiteral("roiPaddingRatio")).toDouble(0.20);
        }
        if (params.contains(QStringLiteral("maxLabelsPerTile"))) {
            copts.maxLabelsPerTile = params.value(QStringLiteral("maxLabelsPerTile")).toInt(16);
        }
        return CadContextSnapshotBuilder::capture(m_workspace, copts).toJson();
    }

    // === Primitive 2: scan.query_analytic ===
    if (method == QLatin1String("scan.query_analytic")) {
        if (params.contains(QStringLiteral("sharedMemoryName")) &&
            params.value(QStringLiteral("sharedMemoryName")).toString() != m_attachedShmName) {
            QString attachErr;
            if (!attachSharedScan(params.value(QStringLiteral("sharedMemoryName")).toString(), nullptr, &attachErr)) {
                if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
                if (outErrorMsg) *outErrorMsg = attachErr;
                return {};
            }
        }
        return ScanAnalyticQueryEngine::executeJson(m_workspace, params).toJson();
    }

    // === Primitive 3: sandbox.verify_candidate ===
    if (method == QLatin1String("sandbox.verify_candidate")) {
        VerifyOptions vopts = parseVerifyOptions(params.value(QStringLiteral("verifyOptions")).toObject());
        vopts.visualOutputDir = resolveHostPath(vopts.visualOutputDir);
        if (!params.contains(QStringLiteral("transaction"))) {
            return VerifierLoop::evaluateWorkspace(m_workspace, vopts).toJson();
        }
        Model::CadTransaction tx;
        QString parseErr;
        if (!Model::CadTransaction::fromJson(params.value(QStringLiteral("transaction")).toObject(), tx, &parseErr)) {
            SandboxVerifyReport badRep;
            badRep.rewardTotal = -10.0;
            badRep.diagnostics.push_back({QStringLiteral("ERROR"), QStringLiteral("ERR_TX_SCHEMA"), QStringLiteral("CandidateTx"), parseErr, {}});
            return badRep.toJson();
        }
        if (!checkTransactionHostFsGuard(tx, &m_currentAppErrorCode, outErrorMsg)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            return {};
        }
        resolveTransactionHostPaths(tx);
        return VerifierLoop::verifyCandidateTransaction(m_workspace, tx, vopts).toJson();
    }

    // === Primitive 4: workspace.stage_or_commit ===
    if (method == QLatin1String("workspace.stage_or_commit")) {
        Model::CadTransaction tx;
        QString err;
        if (!Model::CadTransaction::fromJson(params.value(QStringLiteral("transaction")).toObject(), tx, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        if (!checkTransactionHostFsGuard(tx, &m_currentAppErrorCode, outErrorMsg)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            return {};
        }
        resolveTransactionHostPaths(tx);

        // Resolve "B1.F1" / "B1.E5" labels to lossless TopoRef v2 BEFORE preview or commit!
        if (!BRepTopologyExtractor::resolveTransactionHandles(tx, m_workspace, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }

        const QString modeStr = params.value(QStringLiteral("stageMode")).toString(QStringLiteral("CommitUndoable"));
        const bool isGhost = (modeStr.compare(QLatin1String("GhostPreview"), Qt::CaseInsensitive) == 0);
        VerifyOptions vopts = parseVerifyOptions(params.value(QStringLiteral("verifyOptions")).toObject());
        vopts.visualOutputDir = resolveHostPath(vopts.visualOutputDir);

        if (isGhost) {
            m_stagedPreview = m_workspace.forkForSinglePreview();
            if (!m_stagedPreview->executeTransaction(tx, nullptr, &err)) {
                m_stagedPreview.reset();
                if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
                if (outErrorMsg) *outErrorMsg = err;
                return {};
            }
            const auto vrep = VerifierLoop::evaluateWorkspace(*m_stagedPreview, vopts);
            const auto topo = BRepTopologyExtractor::extract(*m_stagedPreview);
            QJsonObject res{
                {QStringLiteral("staged"), true},
                {QStringLiteral("committed"), false},
                {QStringLiteral("stateHashCommitted"), m_workspace.computeWorkspaceStateHash()},
                {QStringLiteral("stateHashPreview"), m_stagedPreview->computeWorkspaceStateHash()},
                {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
                {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())},
                {QStringLiteral("resolvedTransaction"), tx.toJson()},
                {QStringLiteral("verifyReport"), vrep.toJson()},
                {QStringLiteral("brepWingedGraph"), topo.toJson(1)}
            };
            maybeAttachSceneTcms(res, params, false, nullptr);
            return res;
        }

        m_stagedPreview.reset();
        const QString hashBefore = m_workspace.computeWorkspaceStateHash();
        Model::ExecutedCadTransaction execTx;
        if (!m_workspace.executeTransaction(tx, &execTx, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        QJsonArray createdIds;
        for (int fid : execTx.createdFeatureIds()) createdIds.append(fid);
        m_undoStack.push_back(std::move(execTx));
        m_redoStack.clear();

        QJsonObject res{
            {QStringLiteral("staged"), false},
            {QStringLiteral("committed"), true},
            {QStringLiteral("stateHashBefore"), hashBefore},
            {QStringLiteral("stateHashAfter"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
            {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())},
            {QStringLiteral("createdFeatureIds"), createdIds},
            {QStringLiteral("resolvedTransaction"), tx.toJson()}
        };
        if (!params.value(QStringLiteral("skipVerify")).toBool(false)) {
            res[QStringLiteral("verifyReport")] = VerifierLoop::evaluateWorkspace(m_workspace, vopts).toJson();
            res[QStringLiteral("brepWingedGraph")] = BRepTopologyExtractor::extract(m_workspace).toJson(1);
        }
        maybeAttachSceneTcms(res, params, false, nullptr);
        return res;
    }

    if (method == QLatin1String("workspace.undo")) {
        if (m_undoStack.empty()) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("Undo stack is empty.");
            return {};
        }
        m_stagedPreview.reset();
        QString err;
        auto exec = std::move(m_undoStack.back());
        m_undoStack.pop_back();
        if (!m_workspace.undoExecutedTransaction(exec, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        m_redoStack.push_back(std::move(exec));
        QJsonObject res{
            {QStringLiteral("undone"), true},
            {QStringLiteral("stateHash"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
            {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())}
        };
        maybeAttachSceneTcms(res, params, false, nullptr);
        return res;
    }

    if (method == QLatin1String("workspace.redo")) {
        if (m_redoStack.empty()) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("Redo stack is empty.");
            return {};
        }
        m_stagedPreview.reset();
        QString err;
        auto exec = std::move(m_redoStack.back());
        m_redoStack.pop_back();
        if (!m_workspace.redoExecutedTransaction(exec, &err)) {
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        m_undoStack.push_back(std::move(exec));
        QJsonObject res{
            {QStringLiteral("redone"), true},
            {QStringLiteral("stateHash"), m_workspace.computeWorkspaceStateHash()},
            {QStringLiteral("undoDepth"), static_cast<int>(m_undoStack.size())},
            {QStringLiteral("redoDepth"), static_cast<int>(m_redoStack.size())}
        };
        maybeAttachSceneTcms(res, params, false, nullptr);
        return res;
    }

    auto validateFn = [this](const QString& p, QString* e) { return validateHostPathAccess(p, e); };
    auto resolveFn = [this](const QString& p) { return resolveHostPath(p); };
    bool cadToolHandled = false;
    if (method == QLatin1String("cad.sheet_fold_sim") || method == QLatin1String("cad.surface_get_cage")) {
        return detail::dispatchSandboxWebP4Rpc(m_workspace, method, params, m_currentRpcRequestId, &m_pendingBinaryAttachment, outRpcErrorCode, &m_currentAppErrorCode, outErrorMsg);
    }
    if (method.startsWith(QLatin1String("cad.surface_"))) {
        QJsonObject surfOut = detail::dispatchSandboxSurfaceToolRpc(
            m_workspace, method, params, m_hostFsRestricted, validateFn, resolveFn,
            m_currentRpcRequestId, &m_pendingBinaryAttachment, &cadToolHandled, outRpcErrorCode, &m_currentAppErrorCode, outErrorMsg);
        if (cadToolHandled) return surfOut;
    }
    QJsonObject cadToolOut = detail::dispatchSandboxCadToolRpc(
        m_workspace, method, params, m_hostFsRestricted, validateFn, resolveFn,
        m_currentRpcRequestId, &m_pendingBinaryAttachment, &cadToolHandled, outRpcErrorCode, &m_currentAppErrorCode, outErrorMsg);
    if (cadToolHandled) return cadToolOut;

    return dispatchWebMethod(method, params, outRpcErrorCode, outErrorMsg);
}

QJsonObject SandboxRpcServer::handleJsonRpcRequest(const QJsonObject& request)
{
    m_pendingBinaryAttachment.clear();
    const QJsonValue idVal = request.value(QStringLiteral("id"));
    m_currentRpcRequestId = idVal.isDouble()
        ? static_cast<std::uint64_t>(std::max<qint64>(0, idVal.toInteger(0)))
        : (idVal.isString() ? idVal.toString().toULongLong() : 0ULL);
    const QString method = request.value(QStringLiteral("method")).toString();
    if (method.isEmpty()) {
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), idVal},
            {QStringLiteral("error"), QJsonObject{
                {QStringLiteral("code"), kRpcInvalidRequest},
                {QStringLiteral("message"), QStringLiteral("Missing JSON-RPC method.")}
            }}
        };
    }

    int errCode = 0;
    QString errMsg;
    QJsonObject result;
    try {
        result = dispatchMethod(method, request.value(QStringLiteral("params")).toObject(), &errCode, &errMsg);
    } catch (const Standard_Failure& ex) {
        errCode = kRpcApplicationError;
        errMsg = QStringLiteral("OCCT exception in '%1': %2").arg(method, QLatin1String(ex.GetMessageString()));
    } catch (const std::exception& ex) {
        errCode = kRpcApplicationError;
        errMsg = QStringLiteral("C++ exception in '%1': %2").arg(method, QString::fromLocal8Bit(ex.what()));
    } catch (...) {
        errCode = kRpcApplicationError;
        errMsg = QStringLiteral("Unknown native exception in '%1'.").arg(method);
    }

    if (!request.contains(QStringLiteral("id"))) {
        return {}; // JSON-RPC 2.0 notification requires no response
    }
    if (errCode != 0) {
        m_pendingBinaryAttachment.clear();
        QJsonObject errObj{
            {QStringLiteral("code"), errCode},
            {QStringLiteral("message"), errMsg}
        };
        if (!m_currentAppErrorCode.isEmpty()) {
            errObj[QStringLiteral("data")] = QJsonObject{{QStringLiteral("errorCode"), m_currentAppErrorCode}};
        }
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), idVal},
            {QStringLiteral("error"), errObj}
        };
    }
    return QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), idVal},
        {QStringLiteral("result"), result}
    };
}

QByteArray SandboxRpcServer::handleRawJsonLine(const QByteArray& rawLine, bool* outShouldExit)
{
    const QByteArray trimmed = rawLine.trimmed();
    if (trimmed.isEmpty()) return {};

    QJsonParseError parseErr;
    const QJsonDocument jdoc = QJsonDocument::fromJson(trimmed, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !jdoc.isObject()) {
        const QJsonObject errResp{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), QJsonValue::Null},
            {QStringLiteral("error"), QJsonObject{
                {QStringLiteral("code"), kRpcParseError},
                {QStringLiteral("message"), parseErr.errorString()}
            }}
        };
        return QJsonDocument(errResp).toJson(QJsonDocument::Compact) + '\n';
    }

    const QJsonObject resp = handleJsonRpcRequest(jdoc.object());
    if (outShouldExit) *outShouldExit = m_shutdownRequested;
    if (resp.isEmpty()) return {};
    return QJsonDocument(resp).toJson(QJsonDocument::Compact) + '\n';
}

int SandboxRpcServer::runStdioLoop()
{
#ifndef __EMSCRIPTEN__
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    constexpr qint64 kMaxFrameBytes = 64LL * 1024LL * 1024LL;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;

        // Support both MCP Content-Length framing and newline-delimited JSON-RPC 2.0
        bool framed = false;
        QByteArray jsonBytes;
        const QByteArray rawHdr = QByteArray::fromStdString(line);
        if (rawHdr.startsWith("Content-Length:") || rawHdr.toLower().startsWith("content-length:")) {
            framed = true;
            bool lenOk = false;
            const qint64 contentLen = rawHdr.mid(15).trimmed().toLongLong(&lenOk);
            std::string hdrLine;
            while (std::getline(std::cin, hdrLine)) {
                if (!hdrLine.empty() && hdrLine.back() == '\r') hdrLine.pop_back();
                if (hdrLine.empty()) break;
            }
            if (!lenOk || contentLen <= 0 || contentLen > kMaxFrameBytes) {
                continue;
            }
            jsonBytes.resize(static_cast<qsizetype>(contentLen));
            std::cin.read(jsonBytes.data(), static_cast<std::streamsize>(contentLen));
            if (std::cin.gcount() != static_cast<std::streamsize>(contentLen)) break;
        } else {
            jsonBytes = rawHdr;
        }

        bool shouldExit = false;
        const QByteArray respLine = handleRawJsonLine(jsonBytes, &shouldExit);
        if (!respLine.isEmpty()) {
            if (framed) {
                const QByteArray body = respLine.trimmed();
                std::cout << "Content-Length: " << body.size() << "\r\n\r\n";
                std::cout.write(body.constData(), body.size());
            } else {
                std::cout.write(respLine.constData(), respLine.size());
            }
            std::cout.flush();
        }
        if (shouldExit) break;
    }
#endif
    return 0;
}

} // namespace TubeCAD::Workspace
