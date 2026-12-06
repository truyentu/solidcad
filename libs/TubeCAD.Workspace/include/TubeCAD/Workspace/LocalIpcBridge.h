// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/LocalIpcBridge.h
// Layer 2 NamedPipe (QLocalServer) MCP JSON-RPC Bridge & ScanSharedMemory Gating for TubeCAD.exe (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class QLocalServer;
class QLocalSocket;

namespace TubeCAD::Workspace {

enum class CopilotLevel : int {
    L0_Offline = 0,
    L1_SilentAssist = 1,
    L2_GhostAutoComplete = 2,
    L3_GoalAgent = 3
};

QString copilotLevelDisplayName(CopilotLevel level);

struct GhostProposal {
    Model::CadTransaction resolvedTx;
    SandboxVerifyReport verifyReport;
    TopoDS_Shape previewShape;
    bool isCutPreview = false;
    QString contextStateHash;
    QString previewStateHash;
};

#ifndef __EMSCRIPTEN__

/**
 * @brief Local NamedPipe JSON-RPC 2.0 / MCP bridge hosted inside TubeCAD.exe.
 *
 * Strictly gated by CopilotLevel:
 * - L0_Offline (default) & L1_SilentAssist: 0 open pipes, 0 sockets, 0 ScanSharedMemory mappings.
 * - L2_GhostAutoComplete & L3_GoalAgent: serves the 4 canonical primitives over Content-Length
 *   framing and publishes Read-Only Zero-Copy ScanSharedMemory for the active STL scan.
 */
class LocalIpcBridge : public QObject {
    Q_OBJECT

public:
    using StageGhostCallback = std::function<bool(const GhostProposal&, QString*)>;
    using CommitUndoableCallback = std::function<bool(const Model::CadTransaction&, QString*)>;

    explicit LocalIpcBridge(CadWorkspaceDocument* workspaceDoc, QObject* parent = nullptr);
    ~LocalIpcBridge() override;

    CopilotLevel level() const noexcept { return m_level; }
    void setLevel(CopilotLevel level);

    bool isListening() const noexcept;
    QString serverName() const { return m_serverName; }
    QString sharedMemoryName() const { return m_shmName; }

    // Synchronize Read-Only ScanSharedMemory when STL scan is loaded/cleared
    void syncScanSharedMemory();

    // Contextual ROI & Selection injected into workspace.capture_snapshot
    void setActiveUserSelection(std::vector<ActiveSelectionHint> selection);
    const std::vector<ActiveSelectionHint>& activeUserSelection() const noexcept { return m_activeSelection; }

    void setLastMeasureResult(const QJsonObject& measureJson) { m_lastMeasureResult = measureJson; }
    const QJsonObject& lastMeasureResult() const noexcept { return m_lastMeasureResult; }

    void setRoiBoxMm(bool active, const Eigen::Vector3d& minMm, const Eigen::Vector3d& maxMm);
    void clearRoiBoxMm() noexcept { m_hasRoiBox = false; }
    bool hasRoiBoxMm() const noexcept { return m_hasRoiBox; }

    void setStageGhostCallback(StageGhostCallback cb) { m_stageGhostCb = std::move(cb); }
    void setCommitUndoableCallback(CommitUndoableCallback cb) { m_commitUndoableCb = std::move(cb); }

    // Direct in-process staging helper (used by both IPC GhostPreview & L2 Contextual Auto-Complete)
    bool buildAndStageGhostProposal(const Model::CadTransaction& candidateTx,
                                    const VerifyOptions& verifyOpts,
                                    GhostProposal* outProposal = nullptr,
                                    QString* errorOut = nullptr);

signals:
    void levelChanged(TubeCAD::Workspace::CopilotLevel newLevel);
    void ipcActivity(const QString& method);

private:
    void startListeningIfNeeded();
    void stopListeningAndReleaseShm();
    void onNewConnection();
    void onSocketReadyRead(QLocalSocket* sock);
    void onSocketDisconnected(QLocalSocket* sock);

    QJsonObject handleRpcEnvelope(const QJsonObject& reqObj);
    QJsonObject dispatchMethod(const QString& method,
                               const QJsonObject& params,
                               int* outErrorCode,
                               QString* outErrorMsg);

    CadWorkspaceDocument* m_workspace = nullptr;
    CopilotLevel m_level = CopilotLevel::L0_Offline;
    QLocalServer* m_server = nullptr;
    QString m_serverName;
    QHash<QLocalSocket*, QByteArray> m_clientBuffers;

    std::shared_ptr<Scan::ScanSharedMemoryPublisher> m_shmPublisher;
    QString m_shmName;
    std::uint64_t m_publishedScanDigest = 0;

    std::vector<ActiveSelectionHint> m_activeSelection;
    QJsonObject m_lastMeasureResult;
    bool m_hasRoiBox = false;
    Eigen::Vector3d m_roiMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_roiMaxMm = Eigen::Vector3d::Zero();

    StageGhostCallback m_stageGhostCb;
    CommitUndoableCallback m_commitUndoableCb;
};

#endif // __EMSCRIPTEN__

} // namespace TubeCAD::Workspace
