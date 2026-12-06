// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/SandboxRpcEngine.h
// Layer 2 Headless JSON-RPC 2.0 / MCP Sandbox Server & Deterministic FlightRecorder Trace Replay Engine (AD-03/AD-05, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/Scan/StlStreamIngestor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace TubeCAD::Workspace {

enum class StageCommitMode {
    GhostPreview,
    CommitUndoable
};

struct TcexHeaderV1 {
    char magic[4] = {'T', 'C', 'E', 'X'};
    std::uint16_t version = 1U;
    std::uint16_t formatEnum = 1U; // 1 = STEP, 2 = DXF, 3 = ZIP
    std::uint64_t rpcRequestId = 0ULL;
};
static_assert(sizeof(TcexHeaderV1) == 16, "TcexHeaderV1 must be 16 bytes");

struct TcsbHeaderV1 {
    char magic[4] = {'T', 'C', 'S', 'B'};
    std::uint32_t streamId = 0U;
    std::uint64_t rpcRequestId = 0ULL;
    std::uint64_t chunkIndex = 0ULL;
};
static_assert(sizeof(TcsbHeaderV1) == 24, "TcsbHeaderV1 must be 24 bytes");

struct TraceReplayReport {
    bool success = false;
    QString errorMessage;
    int totalRecords = 0;
    int replayedCommits = 0;
    int replayedUndos = 0;
    int replayedRedos = 0;
    int dpoPairsObserved = 0;
    int shopVerifiedMilestones = 0;
    int hashMatches = 0;
    int hashMismatches = 0;
    double finalVolumeMm3 = 0.0;
    double finalRewardTotal = -10.0;
    QStringList orthoPngPaths;
    QStringList hlrSvgPaths;
    QStringList brepJsonPaths;

    QJsonObject toJson() const;
};

class SandboxRpcServer {
public:
    SandboxRpcServer();
    ~SandboxRpcServer();

    SandboxRpcServer(const SandboxRpcServer&) = delete;
    SandboxRpcServer& operator=(const SandboxRpcServer&) = delete;

    CadWorkspaceDocument& workspace() noexcept { return m_workspace; }
    const CadWorkspaceDocument& workspace() const noexcept { return m_workspace; }
    const CadWorkspaceDocument* stagedPreview() const noexcept { return m_stagedPreview.get(); }

    void setHostFilesystemRestricted(bool restricted, const QString& allowedWorkspaceRoot = QString());
    bool isHostFilesystemRestricted() const noexcept { return m_hostFsRestricted; }
    bool isShutdownRequested() const noexcept { return m_shutdownRequested; }

    bool loadWorkspaceFile(const QString& projectPath, QString* errorOut = nullptr);
    bool attachSharedScan(const QString& mappingName, double* outAttachMs = nullptr, QString* errorOut = nullptr);

    QJsonObject handleJsonRpcRequest(const QJsonObject& request);
    QJsonObject handleBinaryFrame(const QByteArray& binaryFrame);
    QByteArray takePendingBinaryAttachment() noexcept;
    QByteArray handleRawJsonLine(const QByteArray& rawLine, bool* outShouldExit = nullptr);

    // Runs stdio JSON-RPC 2.0 / MCP loop (supports both newline-delimited JSON and Content-Length framing)
    int runStdioLoop();

private:
    struct ActiveStlStream {
        Scan::StlStreamIngestor ingestor;
        QString fileName;
        explicit ActiveStlStream(const Scan::StlStreamOptions& opts) : ingestor(opts) {}
    };

    QJsonObject dispatchMethod(const QString& method, const QJsonObject& params, int* outRpcErrorCode, QString* outErrorMsg);
    QJsonObject dispatchSketchAndCatalogMethod(const QString& method, const QJsonObject& params, bool* outHandled, int* outRpcErrorCode, QString* outErrorMsg);
    QJsonObject dispatchWebMethod(const QString& method, const QJsonObject& params, int* outRpcErrorCode, QString* outErrorMsg);
    QString resolveHostPath(const QString& requestedPath) const;
    bool validateHostPathAccess(const QString& requestedPath, QString* outErrorMsg) const;
    bool checkMethodHostFsGuard(const QString& method, const QJsonObject& params, QString* outErrorCode, QString* outErrorMsg) const;
    bool sanitizeProjectJsonForHostFs(QJsonObject& ioProjectJson, QString* outErrorCode, QString* outErrorMsg) const;
    bool checkTransactionHostFsGuard(const Model::CadTransaction& tx, QString* outErrorCode, QString* outErrorMsg) const;
    void resolveTransactionHostPaths(Model::CadTransaction& tx) const;
    bool maybeAttachSceneTcms(QJsonObject& ioResult, const QJsonObject& params, bool forceAttach, QString* outErrorMsg);

    CadWorkspaceDocument m_workspace;
    std::unique_ptr<CadWorkspaceDocument> m_stagedPreview;
    std::vector<Model::ExecutedCadTransaction> m_undoStack;
    std::vector<Model::ExecutedCadTransaction> m_redoStack;
    QString m_attachedShmName;
    double m_lastShmAttachMs = 0.0;
    bool m_shutdownRequested = false;

    bool m_hostFsRestricted = false;
    QString m_allowedWorkspaceRoot;
    std::uint64_t m_currentRpcRequestId = 0ULL;
    QString m_currentAppErrorCode;
    QByteArray m_pendingBinaryAttachment;
    std::map<std::uint32_t, std::unique_ptr<ActiveStlStream>> m_stlStreams;
    std::uint32_t m_nextStlStreamId = 1U;
};

class TraceReplayRunner {
public:
    static TraceReplayReport replayTraceFile(
        const QString& traceJsonlPath,
        const QString& outputDir,
        const QString& baselineProjectPath = QString());
};

} // namespace TubeCAD::Workspace
