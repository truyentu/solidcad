// libs/TubeCAD.Workspace/src/FlightRecorder.cpp
// Lock-Free Bounded MPMC Ring Buffer -> Async/Sync JSONL Writer & DPO Pair Extractor (AD-05, Layer 2).
#include <TubeCAD/Workspace/FlightRecorder.h>
#include "FlightRecorderInternal.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <condition_variable>
#include <mutex>
#include <thread>

namespace TubeCAD::Workspace {

// ============================================================================
// DragSessionCoalescer
// ============================================================================

void DragSessionCoalescer::beginFeatureDrag(int featureId, const QString& label, const Model::ParamBag& initialParams)
{
    m_active = true;
    m_isSketch = false;
    m_targetId = featureId;
    m_frameCount = 0;
    m_label = label;
    m_startBag = initialParams;
    m_latestBag = initialParams;
}

void DragSessionCoalescer::updateFeatureDrag(const Model::ParamBag& liveParams)
{
    if (!m_active || m_isSketch) return;
    m_latestBag = liveParams;
    ++m_frameCount;
}

std::optional<Model::CadTransaction> DragSessionCoalescer::finishFeatureDrag(Model::CadActorKind actor)
{
    if (!m_active || m_isSketch || m_targetId <= 0 || m_frameCount <= 0) {
        cancel();
        return std::nullopt;
    }
    const QByteArray a = QJsonDocument(m_startBag.toJson()).toJson(QJsonDocument::Compact);
    const QByteArray b = QJsonDocument(m_latestBag.toJson()).toJson(QJsonDocument::Compact);
    if (a == b) {
        cancel();
        return std::nullopt;
    }

    Model::CadTransaction tx;
    tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    tx.actor = actor;
    tx.intentSummary = m_label;
    tx.dragCoalesced = true;
    tx.ops.push_back(Model::UpdateFeatureParamsOp{m_targetId, m_startBag, m_latestBag});
    cancel();
    return tx;
}

void DragSessionCoalescer::beginSketchDrag(int sketchId, const QString& label, const Model::SketchStateSnapshot& initialSnap)
{
    m_active = true;
    m_isSketch = true;
    m_targetId = sketchId;
    m_frameCount = 0;
    m_label = label;
    m_startSketch = initialSnap;
    m_latestSketch = initialSnap;
}

void DragSessionCoalescer::updateSketchDrag(const Model::SketchStateSnapshot& liveSnap)
{
    if (!m_active || !m_isSketch) return;
    m_latestSketch = liveSnap;
    ++m_frameCount;
}

std::optional<Model::CadTransaction> DragSessionCoalescer::finishSketchDrag()
{
    if (!m_active || !m_isSketch || m_targetId <= 0 || m_frameCount <= 0) {
        cancel();
        return std::nullopt;
    }
    const QByteArray a = QJsonDocument(m_startSketch.toJson()).toJson(QJsonDocument::Compact);
    const QByteArray b = QJsonDocument(m_latestSketch.toJson()).toJson(QJsonDocument::Compact);
    if (a == b) {
        cancel();
        return std::nullopt;
    }

    Model::CadTransaction tx;
    tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    tx.actor = Model::CadActorKind::SketchInteractive;
    tx.intentSummary = m_label;
    tx.dragCoalesced = true;
    Model::PatchSketchOp patch;
    patch.sketchId = m_targetId;
    patch.summary = m_label;
    patch.beforeSnapshot = m_startSketch;
    patch.afterSnapshot = m_latestSketch;
    tx.ops.push_back(std::move(patch));
    cancel();
    return tx;
}

void DragSessionCoalescer::cancel() noexcept
{
    m_active = false;
    m_isSketch = false;
    m_targetId = -1;
    m_frameCount = 0;
    m_label.clear();
    m_startBag.clear();
    m_latestBag.clear();
}

// ============================================================================
// FlightRecorder::Impl (Background Thread OR Synchronous Wasm/Single-Thread)
// ============================================================================

struct FlightRecorder::Impl {
    QString filePath;
    bool useBackgroundThread = true;
    std::atomic<bool> enabled{true};
    std::atomic<bool> stopRequested{false};
    std::atomic<std::uint64_t> pendingItems{0};
    std::atomic<std::uint64_t> enqueuedItems{0};
    std::atomic<std::uint64_t> writtenItems{0};
    std::atomic<std::uint64_t> dpoPairs{0};
    std::atomic<std::uint64_t> droppedItems{0};
    std::atomic<std::uint64_t> flushRequestEpoch{0};
    std::atomic<std::uint64_t> flushCompletedEpoch{0};

    detail::LockFreeJsonlRing ring;
    std::mutex wakeMutex;
    std::condition_variable wakeCv;
    std::condition_variable flushCv;
    std::thread writerThread;
    QFile syncFile;

    std::atomic_flag dpoSpin = ATOMIC_FLAG_INIT;
    detail::PendingUndoDpo pendingUndoDpo;
    detail::LastCreatedFeatureDpo lastCreateDpo;

    bool ensureFileOpen(QFile& f) const
    {
        if (f.isOpen()) return true;
        if (filePath.trimmed().isEmpty()) return false;
        const QString dirPath = QFileInfo(filePath).absolutePath();
        if (!dirPath.isEmpty()) QDir().mkpath(dirPath);
        f.setFileName(filePath);
        return f.open(QIODevice::WriteOnly | QIODevice::Append);
    }

    void drainRingToFile(QFile& f)
    {
        QByteArray item;
        bool wroteAny = false;
        while (ring.tryDequeue(item)) {
            if (ensureFileOpen(f)) {
                f.write(item);
                wroteAny = true;
            }
            writtenItems.fetch_add(1, std::memory_order_release);
            pendingItems.fetch_sub(1, std::memory_order_acq_rel);
        }
        if (wroteAny && f.isOpen()) {
            f.flush();
        }
    }

    void enqueueJsonObjectLockFree(const QJsonObject& obj)
    {
        QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        line.append('\n');
        if (!ring.tryEnqueue(std::move(line))) {
            droppedItems.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        enqueuedItems.fetch_add(1, std::memory_order_relaxed);
        const std::uint64_t prevPending = pendingItems.fetch_add(1, std::memory_order_release);
        if (!useBackgroundThread) {
            std::lock_guard<std::mutex> lk(wakeMutex);
            drainRingToFile(syncFile);
        } else if (prevPending == 0) {
            wakeCv.notify_one();
        }
    }

    void writerLoop()
    {
        QFile outFile;
        while (true) {
            drainRingToFile(outFile);

            const std::uint64_t reqEpoch = flushRequestEpoch.load(std::memory_order_acquire);
            if (reqEpoch > flushCompletedEpoch.load(std::memory_order_relaxed) &&
                pendingItems.load(std::memory_order_acquire) == 0) {
                if (outFile.isOpen()) outFile.flush();
                {
                    std::lock_guard<std::mutex> lk(wakeMutex);
                    flushCompletedEpoch.store(reqEpoch, std::memory_order_release);
                }
                flushCv.notify_all();
            }

            if (stopRequested.load(std::memory_order_acquire) &&
                pendingItems.load(std::memory_order_acquire) == 0) {
                break;
            }

            std::unique_lock<std::mutex> lk(wakeMutex);
            wakeCv.wait_for(lk, std::chrono::milliseconds(50), [&]() {
                return stopRequested.load(std::memory_order_acquire) ||
                       pendingItems.load(std::memory_order_acquire) > 0 ||
                       flushRequestEpoch.load(std::memory_order_acquire) > flushCompletedEpoch.load(std::memory_order_relaxed);
            });
        }
        if (outFile.isOpen()) {
            outFile.flush();
            outFile.close();
        }
    }
};

QString FlightRecorder::defaultSessionTracePath(const QString& baseDir)
{
    const QString ts = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    return QDir(baseDir).filePath(QStringLiteral("%1_session.tctrace.jsonl").arg(ts));
}

FlightRecorder::FlightRecorder(const QString& traceFilePath, bool enabled, bool useBackgroundThread)
    : m_impl(std::make_unique<Impl>())
{
    m_impl->filePath = traceFilePath.trimmed().isEmpty() ? defaultSessionTracePath() : traceFilePath;
    m_impl->enabled.store(enabled, std::memory_order_relaxed);
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    (void)useBackgroundThread;
    m_impl->useBackgroundThread = false;
#else
    m_impl->useBackgroundThread = useBackgroundThread;
    if (m_impl->useBackgroundThread) {
        m_impl->writerThread = std::thread([this]() { m_impl->writerLoop(); });
    }
#endif
}

FlightRecorder::~FlightRecorder()
{
    if (m_impl) {
        flush();
        m_impl->stopRequested.store(true, std::memory_order_release);
        m_impl->wakeCv.notify_all();
        if (m_impl->writerThread.joinable()) {
            m_impl->writerThread.join();
        }
        if (m_impl->syncFile.isOpen()) {
            m_impl->syncFile.flush();
            m_impl->syncFile.close();
        }
    }
}

void FlightRecorder::setEnabled(bool enabled) noexcept
{
    m_impl->enabled.store(enabled, std::memory_order_release);
    if (!enabled) {
        detail::ScopedDpoSpin guard(m_impl->dpoSpin);
        m_impl->pendingUndoDpo.valid = false;
        m_impl->lastCreateDpo.valid = false;
    }
}

bool FlightRecorder::isEnabled() const noexcept { return m_impl->enabled.load(std::memory_order_acquire); }
bool FlightRecorder::usesBackgroundThread() const noexcept { return m_impl->useBackgroundThread && m_impl->writerThread.joinable(); }
QString FlightRecorder::traceFilePath() const { return m_impl->filePath; }
std::uint64_t FlightRecorder::enqueuedCount() const noexcept { return m_impl->enqueuedItems.load(std::memory_order_acquire); }
std::uint64_t FlightRecorder::writtenCount() const noexcept { return m_impl->writtenItems.load(std::memory_order_acquire); }
std::uint64_t FlightRecorder::dpoPairCount() const noexcept { return m_impl->dpoPairs.load(std::memory_order_acquire); }
std::uint64_t FlightRecorder::droppedCount() const noexcept { return m_impl->droppedItems.load(std::memory_order_acquire); }

void FlightRecorder::recordWorkspaceBaseline(const QJsonObject& workspaceProjectJson, const QString& stateHash)
{
    if (!isEnabled()) return;
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("workspace_init")},
        {QStringLiteral("timestampMs"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("stateHash"), stateHash},
        {QStringLiteral("workspaceProject"), workspaceProjectJson}
    };
    m_impl->enqueueJsonObjectLockFree(rec);
}

void FlightRecorder::recordTransactionCommitted(const FlightTraceRecordInfo& info)
{
    if (!isEnabled()) return;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("tx_commit")},
        {QStringLiteral("timestampMs"), nowMs},
        {QStringLiteral("txId"), info.txId.isEmpty() ? info.transaction.txId : info.txId},
        {QStringLiteral("stateHashBefore"), info.stateHashBefore},
        {QStringLiteral("stateHashAfter"), info.stateHashAfter},
        {QStringLiteral("dragCoalesced"), info.transaction.dragCoalesced},
        {QStringLiteral("rebuildValid"), info.rebuildValid},
        {QStringLiteral("activeBodyCount"), info.activeBodyCount},
        {QStringLiteral("selectionSummary"), info.selectionSummary},
        {QStringLiteral("transaction"), info.transaction.toJson()}
    };
    m_impl->enqueueJsonObjectLockFree(rec);

    detail::ScopedDpoSpin guard(m_impl->dpoSpin);
    if (m_impl->pendingUndoDpo.valid) {
        const bool sameCtx = m_impl->pendingUndoDpo.contextStateHash.isEmpty() ||
                             info.stateHashBefore.isEmpty() ||
                             (m_impl->pendingUndoDpo.contextStateHash == info.stateHashBefore);
        if (sameCtx && info.rebuildValid) {
            QJsonObject dpo{
                {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
                {QStringLiteral("kind"), QStringLiteral("dpo_pair")},
                {QStringLiteral("trigger"), m_impl->pendingUndoDpo.trigger},
                {QStringLiteral("timestampMs"), nowMs},
                {QStringLiteral("contextStateHash"), info.stateHashBefore},
                {QStringLiteral("rejectedTxId"), m_impl->pendingUndoDpo.rejectedTx.txId},
                {QStringLiteral("chosenTxId"), info.transaction.txId},
                {QStringLiteral("rejected"), m_impl->pendingUndoDpo.rejectedTx.toJson()},
                {QStringLiteral("chosen"), info.transaction.toJson()}
            };
            m_impl->dpoPairs.fetch_add(1, std::memory_order_relaxed);
            m_impl->enqueueJsonObjectLockFree(dpo);
        }
        m_impl->pendingUndoDpo.valid = false;
    }

    for (auto rit = info.transaction.ops.rbegin(); rit != info.transaction.ops.rend(); ++rit) {
        if (const auto* createOp = std::get_if<Model::CreateFeatureOp>(&(*rit))) {
            m_impl->lastCreateDpo = {true, info.stateHashBefore, createOp->featureId,
                                     createOp->typeId, createOp->name, info.transaction};
            return;
        }
    }
    if (info.transaction.ops.size() == 1) {
        if (const auto* updOp = std::get_if<Model::UpdateFeatureParamsOp>(&info.transaction.ops[0])) {
            if (m_impl->lastCreateDpo.valid && m_impl->lastCreateDpo.featureId == updOp->featureId && info.rebuildValid) {
                Model::CadTransaction synthChosen = m_impl->lastCreateDpo.createTx;
                synthChosen.txId = info.transaction.txId;
                for (auto& opItem : synthChosen.ops) {
                    if (auto* cf = std::get_if<Model::CreateFeatureOp>(&opItem); cf && cf->featureId == updOp->featureId) {
                        cf->params = updOp->afterParams;
                    }
                }
                const bool wasGhost = (m_impl->lastCreateDpo.createTx.actor == Model::CadActorKind::AiCoPilot ||
                                       m_impl->lastCreateDpo.createTx.actor == Model::CadActorKind::MacroTubeScript);
                QJsonObject dpo{
                    {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
                    {QStringLiteral("kind"), QStringLiteral("dpo_pair")},
                    {QStringLiteral("trigger"), wasGhost ? QStringLiteral("ghost_rejected_or_tuned") : QStringLiteral("edit_just_created_feature")},
                    {QStringLiteral("timestampMs"), nowMs},
                    {QStringLiteral("contextStateHash"), m_impl->lastCreateDpo.contextStateHash},
                    {QStringLiteral("rejectedTxId"), m_impl->lastCreateDpo.createTx.txId},
                    {QStringLiteral("chosenTxId"), synthChosen.txId},
                    {QStringLiteral("rejected"), m_impl->lastCreateDpo.createTx.toJson()},
                    {QStringLiteral("chosen"), synthChosen.toJson()}
                };
                m_impl->dpoPairs.fetch_add(1, std::memory_order_relaxed);
                m_impl->enqueueJsonObjectLockFree(dpo);
                m_impl->lastCreateDpo.createTx = std::move(synthChosen);
                return;
            }
        }
    }
    m_impl->lastCreateDpo.valid = false;
}

void FlightRecorder::recordTransactionUndone(const Model::CadTransaction& tx,
                                             const QString& stateHashBeforeTx,
                                             const QString& stateHashAfterUndo)
{
    if (!isEnabled()) return;
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("tx_undo")},
        {QStringLiteral("timestampMs"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("txId"), tx.txId},
        {QStringLiteral("stateHashRestored"), stateHashAfterUndo.isEmpty() ? stateHashBeforeTx : stateHashAfterUndo}
    };
    m_impl->enqueueJsonObjectLockFree(rec);
    detail::ScopedDpoSpin guard(m_impl->dpoSpin);
    m_impl->pendingUndoDpo = {true, QStringLiteral("undo_then_recommit"), stateHashBeforeTx, tx};
    m_impl->lastCreateDpo.valid = false;
}

void FlightRecorder::recordTransactionRedone(const Model::CadTransaction& tx,
                                             const QString& stateHashAfterRedo)
{
    if (!isEnabled()) return;
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("tx_redo")},
        {QStringLiteral("timestampMs"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("txId"), tx.txId},
        {QStringLiteral("stateHashAfter"), stateHashAfterRedo}
    };
    m_impl->enqueueJsonObjectLockFree(rec);
    detail::ScopedDpoSpin guard(m_impl->dpoSpin);
    m_impl->pendingUndoDpo.valid = false;
}

void FlightRecorder::recordGhostProposalRejected(const Model::CadTransaction& rejectedTx,
                                                 const QString& contextStateHash)
{
    if (!isEnabled()) return;
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("ghost_rejected")},
        {QStringLiteral("timestampMs"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("txId"), rejectedTx.txId},
        {QStringLiteral("contextStateHash"), contextStateHash},
        {QStringLiteral("rejected"), rejectedTx.toJson()}
    };
    m_impl->enqueueJsonObjectLockFree(rec);
    detail::ScopedDpoSpin guard(m_impl->dpoSpin);
    m_impl->pendingUndoDpo = {true, QStringLiteral("ghost_rejected_or_tuned"), contextStateHash, rejectedTx};
    m_impl->lastCreateDpo.valid = false;
}

void FlightRecorder::recordShopVerifiedMilestone(const QString& stateHash, const QString& exportKind)
{
    if (!isEnabled()) return;
    QJsonObject rec{
        {QStringLiteral("schema"), QStringLiteral("tubecad.flight_trace.v1")},
        {QStringLiteral("kind"), QStringLiteral("GOLD_SHOP_VERIFIED")},
        {QStringLiteral("timestampMs"), QDateTime::currentMSecsSinceEpoch()},
        {QStringLiteral("stateHash"), stateHash},
        {QStringLiteral("exportKind"), exportKind}
    };
    m_impl->enqueueJsonObjectLockFree(rec);
}

void FlightRecorder::flush()
{
    if (!m_impl->useBackgroundThread || !m_impl->writerThread.joinable()) {
        std::lock_guard<std::mutex> lk(m_impl->wakeMutex);
        m_impl->drainRingToFile(m_impl->syncFile);
        if (m_impl->syncFile.isOpen()) m_impl->syncFile.flush();
        return;
    }
    std::unique_lock<std::mutex> lk(m_impl->wakeMutex);
    const std::uint64_t targetEpoch = m_impl->flushRequestEpoch.fetch_add(1, std::memory_order_acq_rel) + 1;
    m_impl->wakeCv.notify_one();
    m_impl->flushCv.wait(lk, [&]() {
        return m_impl->flushCompletedEpoch.load(std::memory_order_acquire) >= targetEpoch &&
               m_impl->pendingItems.load(std::memory_order_acquire) == 0;
    });
}

} // namespace TubeCAD::Workspace
