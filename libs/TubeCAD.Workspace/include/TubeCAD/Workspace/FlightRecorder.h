// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/FlightRecorder.h
// Layer 2 Lock-Free Ring Buffer -> Async Background JSONL FlightRecorder & DPO Pair Extractor (AD-05).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::Workspace {

struct FlightTraceRecordInfo {
    QString txId;
    QString stateHashBefore;
    QString stateHashAfter;
    Model::CadTransaction transaction;
    bool rebuildValid = true;
    int activeBodyCount = 0;
    QString selectionSummary;
};

/**
 * @brief Coalesces high-frequency 60 FPS mouseMove drags (Instant3D / 2D Sketch)
 *        into a single atomic CadTransaction emitted ONLY upon mouseRelease.
 */
class DragSessionCoalescer {
public:
    DragSessionCoalescer() = default;

    void beginFeatureDrag(int featureId, const QString& label, const Model::ParamBag& initialParams);
    void updateFeatureDrag(const Model::ParamBag& liveParams);
    std::optional<Model::CadTransaction> finishFeatureDrag(Model::CadActorKind actor = Model::CadActorKind::Instant3D);

    void beginSketchDrag(int sketchId, const QString& label, const Model::SketchStateSnapshot& initialSnap);
    void updateSketchDrag(const Model::SketchStateSnapshot& liveSnap);
    std::optional<Model::CadTransaction> finishSketchDrag();

    void cancel() noexcept;
    bool isActive() const noexcept { return m_active; }
    int updateFrameCount() const noexcept { return m_frameCount; }

private:
    bool m_active = false;
    bool m_isSketch = false;
    int m_targetId = -1;
    int m_frameCount = 0;
    QString m_label;
    Model::ParamBag m_startBag;
    Model::ParamBag m_latestBag;
    Model::SketchStateSnapshot m_startSketch;
    Model::SketchStateSnapshot m_latestSketch;
};

/**
 * @brief Lock-free bounded MPMC ring buffer + background JSONL writer for local .tctrace.jsonl.
 *
 * - 100% local disk storage (debug_output/traces/*.tctrace.jsonl); zero network I/O.
 * - Wait-free / lock-free enqueue on UI thread (0 mutexes on record path -> 0 ms UI stall).
 * - Automatically detects and writes DPO preference pairs (Rejected, Chosen) when:
 *   1) User commits τ_rejected -> Undoes τ_rejected -> Commits τ_chosen from same context, OR
 *   2) User commits CreateFeatureOp τ_rejected -> Immediately edits that created feature's params.
 */
class FlightRecorder {
public:
    static constexpr bool defaultUseBackgroundThread() noexcept
    {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        return false;
#else
        return true;
#endif
    }

    explicit FlightRecorder(const QString& traceFilePath = QString(),
                            bool enabled = true,
                            bool useBackgroundThread = defaultUseBackgroundThread());
    ~FlightRecorder();

    FlightRecorder(const FlightRecorder&) = delete;
    FlightRecorder& operator=(const FlightRecorder&) = delete;

    void setEnabled(bool enabled) noexcept;
    bool isEnabled() const noexcept;
    bool usesBackgroundThread() const noexcept;

    QString traceFilePath() const;
    std::uint64_t enqueuedCount() const noexcept;
    std::uint64_t writtenCount() const noexcept;
    std::uint64_t dpoPairCount() const noexcept;
    std::uint64_t droppedCount() const noexcept;

    void recordWorkspaceBaseline(const QJsonObject& workspaceProjectJson, const QString& stateHash);
    void recordTransactionCommitted(const FlightTraceRecordInfo& info);
    void recordTransactionUndone(const Model::CadTransaction& tx,
                                 const QString& stateHashBeforeTx,
                                 const QString& stateHashAfterUndo);
    void recordTransactionRedone(const Model::CadTransaction& tx,
                                 const QString& stateHashAfterRedo);
    void recordGhostProposalRejected(const Model::CadTransaction& rejectedTx,
                                     const QString& contextStateHash);
    void recordShopVerifiedMilestone(const QString& stateHash, const QString& exportKind);

    // Blocks caller ONLY when explicitly requested (e.g. unit tests or clean app exit)
    void flush();

    static QString defaultSessionTracePath(const QString& baseDir = QStringLiteral("debug_output/traces"));

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Workspace
