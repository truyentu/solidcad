// libs/TubeCAD.Workspace/src/LocalIpcBridge.cpp
// Layer 2 NamedPipe (QLocalServer) MCP JSON-RPC Bridge & ScanSharedMemory Gating (ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/Workspace/LocalIpcBridge.h>
#include "LocalIpcCadTools.h"

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>

#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Mat.hxx>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUuid>

#include <algorithm>
#include <exception>
#include <utility>

namespace TubeCAD::Workspace {

namespace {

constexpr int kRpcParseError = -32700;
constexpr int kRpcInvalidRequest = -32600;
constexpr int kRpcMethodNotFound = -32601;
constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcAppError = -32000;

QByteArray encodeMcpFrame(const QJsonObject& obj)
{
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    return QByteArray("Content-Length: ") + QByteArray::number(payload.size()) + "\r\n\r\n" + payload;
}

struct ShapeDeltaSig { double vol = 0.0, igx = 0.0, igy = 0.0; gp_Pnt com; int faces = 0; };

ShapeDeltaSig shapeDeltaSig(const TopoDS_Shape& s)
{
    if (s.IsNull()) return {};
    GProp_GProps vp; BRepGProp::VolumeProperties(s, vp);
    TopTools_IndexedMapOfShape fm; TopExp::MapShapes(s, TopAbs_FACE, fm);
    const double m = std::abs(vp.Mass()), invM = 1.0 / std::max(1.0, m);
    const gp_Mat inr = vp.MatrixOfInertia();
    return {m, inr(1, 1) * invM, inr(2, 2) * invM, vp.CentreOfMass(), fm.Extent()};
}

bool shapeSigDiffers(const ShapeDeltaSig& a, const ShapeDeltaSig& b)
{
    return std::abs(a.vol - b.vol) > 1e-3 || a.faces != b.faces || a.com.Distance(b.com) > 1e-3 ||
           std::abs(a.igx - b.igx) > 1e-2 || std::abs(a.igy - b.igy) > 1e-2;
}

TopoDS_Shape buildForkedPreviewDeltaShape(const CadWorkspaceDocument& baseWs,
                                          const CadWorkspaceDocument& previewWs,
                                          const Model::CadTransaction& tx,
                                          bool& outIsCut)
{
    outIsCut = false;
    for (const auto& op : tx.ops) {
        if (const auto* cf = std::get_if<Model::CreateFeatureOp>(&op)) {
            if (cf->typeId.contains(QLatin1String("cut")) || cf->typeId.contains(QLatin1String("hole")) ||
                cf->typeId.contains(QLatin1String("shell"))) outIsCut = true;
        }
    }

    BRep_Builder builder; TopoDS_Compound comp; builder.MakeCompound(comp);
    int added = 0;
    QHash<int, ShapeDeltaSig> baseSigs;
    for (const auto& b : baseWs.partDocument().bodyRegistry().activeBodies())
        baseSigs.insert(b.bodyId, shapeDeltaSig(b.shape));
    for (const auto& b : previewWs.partDocument().bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        const auto it = baseSigs.find(b.bodyId);
        if (it == baseSigs.end() || shapeSigDiffers(shapeDeltaSig(b.shape), *it)) {
            builder.Add(comp, b.shape); ++added;
        }
    }

    for (const auto& tm : previewWs.tubeAssembly().members()) {
        if (tm.activeShape().IsNull()) continue;
        const auto* origTm = baseWs.tubeAssembly().member(tm.id);
        if (!origTm || tm.hasNotch != origTm->hasNotch ||
            shapeSigDiffers(shapeDeltaSig(tm.activeShape()), shapeDeltaSig(origTm->activeShape()))) {
            builder.Add(comp, tm.activeShape()); ++added;
        }
    }
    for (const auto& sp : previewWs.sheetMetalAssembly().parts()) {
        if (sp.foldedShape.IsNull()) continue;
        const auto* origSp = baseWs.sheetMetalAssembly().findPartById(sp.id);
        if (!origSp || shapeSigDiffers(shapeDeltaSig(sp.foldedShape), shapeDeltaSig(origSp->foldedShape))) { builder.Add(comp, sp.foldedShape); ++added; }
    }
    if (added == 0) {
        for (const auto& b : previewWs.partDocument().bodyRegistry().activeBodies()) if (!b.shape.IsNull()) { builder.Add(comp, b.shape); ++added; }
        for (const auto& tm : previewWs.tubeAssembly().members()) if (!tm.activeShape().IsNull()) { builder.Add(comp, tm.activeShape()); ++added; }
        for (const auto& sp : previewWs.sheetMetalAssembly().parts()) if (!sp.foldedShape.IsNull()) { builder.Add(comp, sp.foldedShape); ++added; }
    }
    return (added > 0) ? TopoDS_Shape(comp) : TopoDS_Shape();
}

} // namespace

QString copilotLevelDisplayName(CopilotLevel level)
{
    switch (level) {
        case CopilotLevel::L0_Offline:           return QStringLiteral("L0 Offline");
        case CopilotLevel::L1_SilentAssist:      return QStringLiteral("L1 Assist");
        case CopilotLevel::L2_GhostAutoComplete: return QStringLiteral("L2 Ghost");
        case CopilotLevel::L3_GoalAgent:         return QStringLiteral("L3 Agent");
    }
    return QStringLiteral("L0 Offline");
}

LocalIpcBridge::LocalIpcBridge(CadWorkspaceDocument* workspaceDoc, QObject* parent)
    : QObject(parent), m_workspace(workspaceDoc), m_server(new QLocalServer(this))
{
    connect(m_server, &QLocalServer::newConnection, this, &LocalIpcBridge::onNewConnection);
}

LocalIpcBridge::~LocalIpcBridge() { stopListeningAndReleaseShm(); }
bool LocalIpcBridge::isListening() const noexcept { return m_server && m_server->isListening(); }

void LocalIpcBridge::setLevel(CopilotLevel level)
{
    if (m_level == level) return;
    m_level = level;
    if (m_level == CopilotLevel::L0_Offline || m_level == CopilotLevel::L1_SilentAssist) {
        stopListeningAndReleaseShm();
    } else {
        startListeningIfNeeded();
        syncScanSharedMemory();
    }
    emit levelChanged(m_level);
}

void LocalIpcBridge::startListeningIfNeeded()
{
    if (!m_server || m_server->isListening()) return;
    const QString uid8 = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    const QString candidate = QStringLiteral("tubecad-copilot-%1-%2")
        .arg(QCoreApplication::applicationPid())
        .arg(uid8);
    QLocalServer::removeServer(candidate);
    if (m_server->listen(candidate)) {
        m_serverName = m_server->serverName();
    }
}

void LocalIpcBridge::stopListeningAndReleaseShm()
{
    const auto sockets = m_clientBuffers.keys();
    for (QLocalSocket* sock : sockets) {
        if (sock) {
            sock->disconnect(this);
            sock->disconnectFromServer();
            sock->close();
            sock->deleteLater();
        }
    }
    m_clientBuffers.clear();

    if (m_server && m_server->isListening()) {
        const QString oldName = m_serverName;
        m_server->close();
        if (!oldName.isEmpty()) QLocalServer::removeServer(oldName);
    }
    m_serverName.clear();

    m_shmPublisher.reset();
    m_shmName.clear();
    m_publishedScanDigest = 0;
}

void LocalIpcBridge::syncScanSharedMemory()
{
    if (m_level == CopilotLevel::L0_Offline || m_level == CopilotLevel::L1_SilentAssist || !m_workspace) {
        m_shmPublisher.reset();
        m_shmName.clear();
        m_publishedScanDigest = 0;
        return;
    }

    const auto mesh = m_workspace->rawScanMesh();
    const auto bvh = m_workspace->scanBvh();
    if (!mesh || mesh->empty() || !bvh || bvh->empty()) {
        m_shmPublisher.reset();
        m_shmName.clear();
        m_publishedScanDigest = 0;
        return;
    }

    const std::uint64_t digest = mesh->contentDigest64();
    if (m_shmPublisher && m_publishedScanDigest == digest) {
        return;
    }

    m_shmPublisher.reset();
    m_shmName.clear();
    const QString mapName = QStringLiteral("Local\\TubeCAD_LiveScan_%1_%2")
        .arg(QCoreApplication::applicationPid())
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));

    std::string err;
    if (auto pub = Scan::ScanSharedMemoryPublisher::publish(mapName.toStdString(), *mesh, *bvh, &err); pub) {
        m_shmName = mapName;
        m_publishedScanDigest = digest;
        m_shmPublisher = std::move(pub);
    }
}

void LocalIpcBridge::setActiveUserSelection(std::vector<ActiveSelectionHint> selection)
{
    m_activeSelection = std::move(selection);
}

void LocalIpcBridge::setRoiBoxMm(bool active, const Eigen::Vector3d& minMm, const Eigen::Vector3d& maxMm)
{
    m_hasRoiBox = active;
    m_roiMinMm = minMm;
    m_roiMaxMm = maxMm;
}

bool LocalIpcBridge::buildAndStageGhostProposal(const Model::CadTransaction& candidateTx,
                                                const VerifyOptions& verifyOpts,
                                                GhostProposal* outProposal,
                                                QString* errorOut)
{
    if (!m_workspace) {
        if (errorOut) *errorOut = QStringLiteral("ERR_NO_WORKSPACE");
        return false;
    }

    Model::CadTransaction resolved = candidateTx;
    if (!BRepTopologyExtractor::resolveTransactionHandles(resolved, *m_workspace, errorOut)) {
        return false;
    }

    auto forked = m_workspace->forkForSinglePreview();
    if (!forked->executeTransaction(resolved, nullptr, errorOut)) {
        return false;
    }

    const auto ctx = m_workspace->makeContext();
    GhostProposal prop;
    prop.resolvedTx = std::move(resolved);
    prop.verifyReport = VerifierLoop::evaluateWorkspace(*forked, verifyOpts);
    prop.previewShape = buildForkedPreviewDeltaShape(*m_workspace, *forked, prop.resolvedTx, prop.isCutPreview);
    prop.contextStateHash = Model::CadTransactionExecutor::computeDocumentStateHash(m_workspace->partDocument())
                          + (ctx.domainExecutor ? ctx.domainExecutor->computeExtraDomainHash() : QString());
    prop.previewStateHash = forked->computeWorkspaceStateHash();

    if (outProposal) *outProposal = prop;
    if (m_stageGhostCb) {
        return m_stageGhostCb(prop, errorOut);
    }
    return true;
}

void LocalIpcBridge::onNewConnection()
{
    if (!m_server) return;
    while (QLocalSocket* sock = m_server->nextPendingConnection()) {
        if (m_level == CopilotLevel::L0_Offline || m_level == CopilotLevel::L1_SilentAssist) {
            sock->close();
            sock->deleteLater();
            continue;
        }
        m_clientBuffers.insert(sock, QByteArray());
        connect(sock, &QLocalSocket::readyRead, this, [this, sock]() { onSocketReadyRead(sock); });
        connect(sock, &QLocalSocket::disconnected, this, [this, sock]() { onSocketDisconnected(sock); });
    }
}

void LocalIpcBridge::onSocketDisconnected(QLocalSocket* sock)
{
    m_clientBuffers.remove(sock);
    if (sock) sock->deleteLater();
}

void LocalIpcBridge::onSocketReadyRead(QLocalSocket* sock)
{
    if (!sock || !m_clientBuffers.contains(sock)) return;
    QByteArray& buf = m_clientBuffers[sock];
    buf.append(sock->readAll());

    while (true) {
        const int sep = buf.indexOf("\r\n\r\n");
        if (sep < 0) break;

        const QByteArray hdrBlock = buf.left(sep);
        int contentLen = -1;
        for (const QByteArray& line : hdrBlock.split('\n')) {
            const QByteArray trimmed = line.trimmed();
            if (trimmed.toLower().startsWith("content-length:")) {
                contentLen = trimmed.mid(15).trimmed().toInt();
            }
        }
        if (contentLen <= 0 || contentLen > 64 * 1024 * 1024) {
            buf.clear();
            break;
        }
        if (buf.size() < sep + 4 + contentLen) break;

        const QByteArray jsonBytes = buf.mid(sep + 4, contentLen);
        buf.remove(0, sep + 4 + contentLen);

        QJsonParseError perr;
        const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            const QJsonObject errResp{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), QJsonValue::Null},
                {QStringLiteral("error"), QJsonObject{{QStringLiteral("code"), kRpcParseError}, {QStringLiteral("message"), perr.errorString()}}}
            };
            sock->write(encodeMcpFrame(errResp));
            sock->flush();
            continue;
        }

        const QJsonObject reqObj = doc.object();
        const QJsonObject respObj = handleRpcEnvelope(reqObj);
        if (!respObj.isEmpty()) {
            sock->write(encodeMcpFrame(respObj));
            sock->flush();
        }
    }
}

QJsonObject LocalIpcBridge::handleRpcEnvelope(const QJsonObject& reqObj)
{
    const QString method = reqObj.value(QStringLiteral("method")).toString();
    const bool isNotification = !reqObj.contains(QStringLiteral("id"));
    const QJsonValue idVal = reqObj.value(QStringLiteral("id"));
    if (method.isEmpty()) {
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), idVal},
            {QStringLiteral("error"), QJsonObject{{QStringLiteral("code"), kRpcInvalidRequest}, {QStringLiteral("message"), QStringLiteral("Missing method")}}}
        };
    }

    emit ipcActivity(method);
    int errCode = 0;
    QString errMsg;
    QJsonObject result;
    try {
        result = dispatchMethod(method, reqObj.value(QStringLiteral("params")).toObject(), &errCode, &errMsg);
    } catch (const Standard_Failure& ex) {
        errCode = kRpcAppError; errMsg = QStringLiteral("OCCT exception in '%1': %2").arg(method, QLatin1String(ex.GetMessageString()));
    } catch (const std::exception& ex) {
        errCode = kRpcAppError; errMsg = QStringLiteral("C++ exception in '%1': %2").arg(method, QString::fromLocal8Bit(ex.what()));
    } catch (...) {
        errCode = kRpcAppError; errMsg = QStringLiteral("Unknown native exception in '%1'.").arg(method);
    }
    if (isNotification) return {};

    if (errCode != 0) {
        return QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), idVal},
            {QStringLiteral("error"), QJsonObject{{QStringLiteral("code"), errCode}, {QStringLiteral("message"), errMsg}}}
        };
    }
    return QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), idVal},
        {QStringLiteral("result"), result}
    };
}

QJsonObject LocalIpcBridge::dispatchMethod(const QString& method,
                                           const QJsonObject& params,
                                           int* outErrorCode,
                                           QString* outErrorMsg)
{
    if (outErrorCode) *outErrorCode = 0;
    if (outErrorMsg) outErrorMsg->clear();

    if (method == QLatin1String("initialize")) {
        return QJsonObject{
            {QStringLiteral("protocolVersion"), QStringLiteral("2024-11-05")},
            {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
            {QStringLiteral("serverInfo"), QJsonObject{
                {QStringLiteral("name"), QStringLiteral("tubecad-live-ipc-bridge")},
                {QStringLiteral("version"), QStringLiteral("1.0.0")},
                {QStringLiteral("sharedMemoryName"), m_shmName}
            }}
        };
    }
    if (method == QLatin1String("notifications/initialized") || method == QLatin1String("ping")) {
        return QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("sharedMemoryName"), m_shmName}};
    }
    if (method == QLatin1String("tools/list")) return detail::buildLocalIpcToolsList();
    if (method == QLatin1String("tools/call")) {
        const QString toolName = params.value(QStringLiteral("name")).toString();
        const QJsonObject toolArgs = params.value(QStringLiteral("arguments")).toObject();
        int subCode = 0;
        QString subErr;
        const QJsonObject inner = dispatchMethod(toolName, toolArgs, &subCode, &subErr);
        return QJsonObject{
            {QStringLiteral("isError"), subCode != 0},
            {QStringLiteral("structuredContent"), inner},
            {QStringLiteral("content"), QJsonArray{QJsonObject{
                {QStringLiteral("type"), QStringLiteral("text")},
                {QStringLiteral("text"), subCode == 0 ? QString::fromUtf8(QJsonDocument(inner).toJson(QJsonDocument::Compact)) : subErr}
            }}}
        };
    }

    if (!m_workspace) {
        if (outErrorCode) *outErrorCode = kRpcAppError;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_NO_WORKSPACE");
        return {};
    }

    // 1) workspace.capture_snapshot
    if (method == QLatin1String("workspace.capture_snapshot")) {
        SnapshotCaptureOptions copts;
        copts.detailLevel = snapshotDetailLevelFromString(
            params.value(QStringLiteral("detailLevel")).toString(QStringLiteral("Standard")));
        copts.orthoQuadSheetPngPath = params.value(QStringLiteral("orthoQuadSheetPngPath")).toString();
        copts.hlrHiddenLineSvgPath = params.value(QStringLiteral("hlrHiddenLineSvgPath")).toString();
        copts.activeUserSelection = m_activeSelection;
        copts.lastMeasureResult = m_lastMeasureResult;
        if (m_hasRoiBox) {
            copts.hasRoiBox = true;
            copts.roiMinMm = m_roiMinMm;
            copts.roiMaxMm = m_roiMaxMm;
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
        for (const QJsonValue& v : params.value(QStringLiteral("focusHandles")).toArray()) {
            const QString h = v.toString().trimmed();
            if (!h.isEmpty()) copts.focusHandles.append(h);
        }
        QJsonObject snapJson = CadContextSnapshotBuilder::capture(*m_workspace, copts).toJson();
        if (!m_shmName.isEmpty()) {
            QJsonObject gs = snapJson.value(QStringLiteral("globalAndScan")).toObject();
            gs[QStringLiteral("sharedMemoryName")] = m_shmName;
            snapJson[QStringLiteral("globalAndScan")] = gs;
        }
        if (params.value(QStringLiteral("includeProjectJson")).toBool(false)) {
            snapJson[QStringLiteral("projectJson")] = m_workspace->serializeToJson();
        }
        return snapJson;
    }

    // 2) scan.query_analytic
    if (method == QLatin1String("scan.query_analytic")) {
        return ScanAnalyticQueryEngine::executeJson(*m_workspace, params).toJson();
    }

    // 3) sandbox.verify_candidate
    if (method == QLatin1String("sandbox.verify_candidate")) {
        const VerifyOptions vopts = detail::parseLocalIpcVerifyOptsJson(params.value(QStringLiteral("verifyOptions")).toObject());
        if (!params.contains(QStringLiteral("transaction"))) {
            return VerifierLoop::evaluateWorkspace(*m_workspace, vopts).toJson();
        }
        Model::CadTransaction tx;
        QString parseErr;
        if (!Model::CadTransaction::fromJson(params.value(QStringLiteral("transaction")).toObject(), tx, &parseErr)) {
            SandboxVerifyReport bad;
            bad.rewardTotal = -10.0;
            bad.diagnostics.push_back({QStringLiteral("ERROR"), QStringLiteral("ERR_TX_SCHEMA"), QStringLiteral("CandidateTx"), parseErr, {}});
            return bad.toJson();
        }
        return VerifierLoop::verifyCandidateTransaction(*m_workspace, tx, vopts).toJson();
    }

    // 4) workspace.stage_or_commit (GhostPreview | CommitUndoable)
    if (method == QLatin1String("workspace.stage_or_commit")) {
        Model::CadTransaction tx;
        QString err;
        if (!Model::CadTransaction::fromJson(params.value(QStringLiteral("transaction")).toObject(), tx, &err)) {
            if (outErrorCode) *outErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }

        const QString stageMode = params.value(QStringLiteral("stageMode")).toString(QStringLiteral("GhostPreview"));
        const VerifyOptions vopts = detail::parseLocalIpcVerifyOptsJson(params.value(QStringLiteral("verifyOptions")).toObject());
        if (stageMode.compare(QLatin1String("GhostPreview"), Qt::CaseInsensitive) == 0) {
            GhostProposal prop;
            if (!buildAndStageGhostProposal(tx, vopts, &prop, &err)) {
                if (outErrorCode) *outErrorCode = kRpcAppError;
                if (outErrorMsg) *outErrorMsg = err;
                return {};
            }
            return QJsonObject{
                {QStringLiteral("staged"), true},
                {QStringLiteral("committed"), false},
                {QStringLiteral("stateHashCommitted"), m_workspace->computeWorkspaceStateHash()},
                {QStringLiteral("stateHashPreview"), prop.previewStateHash},
                {QStringLiteral("resolvedTransaction"), prop.resolvedTx.toJson()},
                {QStringLiteral("verifyReport"), prop.verifyReport.toJson()}
            };
        }

        if (!BRepTopologyExtractor::resolveTransactionHandles(tx, *m_workspace, &err)) {
            if (outErrorCode) *outErrorCode = kRpcAppError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        const QString hashBefore = m_workspace->computeWorkspaceStateHash();
        Model::ExecutedCadTransaction exec;
        const bool committedOk = m_commitUndoableCb ? m_commitUndoableCb(tx, &err)
                                                    : m_workspace->executeTransaction(tx, &exec, &err);
        if (!committedOk) {
            if (outErrorCode) *outErrorCode = kRpcAppError;
            if (outErrorMsg) *outErrorMsg = err;
            return {};
        }
        return QJsonObject{
            {QStringLiteral("staged"), false}, {QStringLiteral("committed"), true},
            {QStringLiteral("stateHashBefore"), hashBefore},
            {QStringLiteral("stateHashAfter"), m_workspace->computeWorkspaceStateHash()},
            {QStringLiteral("resolvedTransaction"), tx.toJson()}
        };
    }

    bool cadToolHandled = false;
    const QJsonObject cadToolOut = detail::dispatchLocalIpcCadTool(
        *m_workspace, method, params, &cadToolHandled, outErrorCode, outErrorMsg);
    if (cadToolHandled) return cadToolOut;

    if (outErrorCode) *outErrorCode = kRpcMethodNotFound;
    if (outErrorMsg) *outErrorMsg = QStringLiteral("Unknown IPC method '%1'").arg(method);
    return {};
}

} // namespace TubeCAD::Workspace
