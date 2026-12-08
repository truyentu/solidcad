// src/app/SubDAsyncConvertWorker.cpp
#include "SubDAsyncConvertWorker.h"

#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>

#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace TubeCAD::AppShell {

// ============================================================================
// SubDAsyncConvertWorker (INS-SF-04/F02 — CoW + generationId + DiagnosticFallback)
// ============================================================================

SubDAsyncConvertWorker::SubDAsyncConvertWorker(QObject* parent)
    : QObject(parent)
{
    m_thread = std::thread(&SubDAsyncConvertWorker::workerLoop, this);
}

SubDAsyncConvertWorker::~SubDAsyncConvertWorker()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_shutdown.store(true);
        m_hasPending = false;
        m_generationId.fetch_add(1);
    }
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

void SubDAsyncConvertWorker::setCustomConvertExecutor(ConvertExecutorFn fn)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_customExecutor = std::move(fn);
}

uint64_t SubDAsyncConvertWorker::startConvert(const SubDAsyncConvertRequest& req)
{
    uint64_t displacedGen = 0;
    const uint64_t newGen = m_generationId.fetch_add(1) + 1;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_hasPending) {
            displacedGen = m_pendingGenId;
        }
        m_pendingGenId = newGen;
        m_pendingReq = req;
        m_hasPending = true;
    }
    if (displacedGen > 0) {
        emitCancelledQueued(displacedGen);
    }
    m_cv.notify_one();
    return newGen;
}

void SubDAsyncConvertWorker::cancelCurrent()
{
    uint64_t cancelledGen = 0;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        const uint64_t prev = m_generationId.fetch_add(1);
        if (m_hasPending) {
            cancelledGen = m_pendingGenId;
            m_hasPending = false;
        } else if (m_busy) {
            cancelledGen = prev;
        }
    }
    if (cancelledGen > 0) {
        emitCancelledQueued(cancelledGen);
    }
    m_cv.notify_all();
}

void SubDAsyncConvertWorker::notifyCageEdited()
{
    cancelCurrent();
}

bool SubDAsyncConvertWorker::isRunning() const noexcept
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_busy || m_hasPending;
}

bool SubDAsyncConvertWorker::waitForIdleBeforeSave(int timeoutMs)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    const bool ok = m_idleCv.wait_for(
        lk, std::chrono::milliseconds(std::max(10, timeoutMs)),
        [this]() { return !m_busy && !m_hasPending; });
    lk.unlock();
    if (QCoreApplication::instance()) {
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
    }
    return ok;
}

void SubDAsyncConvertWorker::emitProgressQueued(uint64_t genId, const QString& stageText, int pct)
{
    QPointer<SubDAsyncConvertWorker> self(this);
    QMetaObject::invokeMethod(this, [self, genId, stageText, pct]() {
        if (!self || genId != self->m_generationId.load()) return;
        emit self->progressChanged(genId, stageText, pct);
    }, Qt::QueuedConnection);
}

void SubDAsyncConvertWorker::emitCancelledQueued(uint64_t genId)
{
    if (genId == 0) return;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_emittedCancelledGens.insert(genId).second) return;
        if (m_emittedCancelledGens.size() > 512ULL) {
            const uint64_t cutoff = (genId > 256ULL) ? (genId - 256ULL) : 0ULL;
            for (auto it = m_emittedCancelledGens.begin(); it != m_emittedCancelledGens.end(); ) {
                if (*it < cutoff) it = m_emittedCancelledGens.erase(it);
                else ++it;
            }
        }
    }
    QPointer<SubDAsyncConvertWorker> self(this);
    QMetaObject::invokeMethod(this, [self, genId]() {
        if (!self) return;
        emit self->convertCancelled(genId, QStringLiteral("INFO_CONVERT_CANCELLED"));
    }, Qt::QueuedConnection);
}

void SubDAsyncConvertWorker::workerLoop()
{
    for (;;) {
        uint64_t jobGen = 0;
        SubDAsyncConvertRequest jobReq;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait(lk, [this]() { return m_shutdown.load() || m_hasPending; });
            if (m_shutdown.load()) break;
            jobGen = m_pendingGenId;
            jobReq = std::move(m_pendingReq);
            m_hasPending = false;
            m_busy = true;
        }

        runSingleJob(jobGen, jobReq);

        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_busy = false;
            if (!m_hasPending) m_idleCv.notify_all();
        }
    }
}

void SubDAsyncConvertWorker::runSingleJob(uint64_t genId, const SubDAsyncConvertRequest& req)
{
    auto isCancelled = [this, genId]() -> bool {
        return m_shutdown.load() || (m_generationId.load() != genId);
    };

    if (isCancelled()) {
        emitCancelledQueued(genId);
        return;
    }

    // Stage 1/4: Validate topology, self-intersection, Symmetry & Thicken
    emitProgressQueued(genId, QStringLiteral("1/4 Subdiv & Validate"), 15);

    ConvertExecutorFn customExec;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        customExec = m_customExecutor;
    }

    SurfaceBRep::BRepConversionResult conv;
    if (customExec) {
        emitProgressQueued(genId, QStringLiteral("2/4 Direct C2 Packing & EV G1"), 45);
        if (isCancelled()) { emitCancelledQueued(genId); return; }
        conv = customExec(req, isCancelled);
        emitProgressQueued(genId, QStringLiteral("3/4 Sewing & Provenance"), 80);
    } else {
        SubDCore::CageTopologyStats stats;
        std::string topoErr;
        if (req.cage.empty() || !req.cage.validate(stats, &topoErr)) {
            QPointer<SubDAsyncConvertWorker> self(this);
            const QString errMsg = QString::fromStdString(topoErr.empty() ? std::string("Invalid Sub-D cage.") : topoErr);
            QMetaObject::invokeMethod(this, [self, genId, errMsg]() {
                if (!self || genId != self->m_generationId.load()) return;
                emit self->convertFailedDiagnostic(genId, QStringLiteral("ERR_SUBD_SELF_INTERSECT"), {}, errMsg);
            }, Qt::QueuedConnection);
            return;
        }

        const auto selfInt = SubDCore::SubDTopologyOps::checkSelfIntersection(req.cage);
        if (isCancelled()) { emitCancelledQueued(genId); return; }
        if (!selfInt.ok) {
            QPointer<SubDAsyncConvertWorker> self(this);
            const QString code = QString::fromStdString(selfInt.diagnosticCode.empty()
                                                            ? std::string("ERR_SUBD_SELF_INTERSECT")
                                                            : selfInt.diagnosticCode);
            const QString msg = QString::fromStdString(selfInt.errorMessage);
            const auto badFaces = selfInt.invalidFaceIndices;
            QMetaObject::invokeMethod(this, [self, genId, code, badFaces, msg]() {
                if (!self || genId != self->m_generationId.load()) return;
                emit self->convertFailedDiagnostic(genId, code, badFaces, msg);
            }, Qt::QueuedConnection);
            return;
        }

        auto emitDiagFail = [&](const QString& code, const std::vector<int>& badFaces, const QString& msg) {
            QPointer<SubDAsyncConvertWorker> self(this);
            QMetaObject::invokeMethod(this, [self, genId, code, badFaces, msg]() {
                if (!self || genId != self->m_generationId.load()) return;
                emit self->convertFailedDiagnostic(genId, code, badFaces, msg);
            }, Qt::QueuedConnection);
        };

        SubDCore::SubDCage evalCage = req.cage;
        if (req.wave2Ext.dimensionsEnabled && !req.wave2Ext.dimensionConstraints.empty()) {
            auto dOpts = req.wave2Ext.dimensionSolveOptions;
            if (!dOpts.useSymmetryPlane && req.symmetrySpec.has_value()) { dOpts.useSymmetryPlane = true; dOpts.symmetryPlane = *req.symmetrySpec; }
            const auto dr = SubDCore::SubDDimensionSolver::solve(evalCage, req.wave2Ext.dimensionConstraints, dOpts);
            if (isCancelled()) { emitCancelledQueued(genId); return; }
            if (!dr.ok) { emitDiagFail(QString::fromStdString(dr.diagnosticCode.empty() ? "ERR_SUBD_DIM_OVERCONSTRAINED" : dr.diagnosticCode), {}, QString::fromStdString(dr.errorMessage)); return; }
            evalCage = dr.solvedCage;
        }
        if (req.wave2Ext.multiResLod.has_value() && req.wave2Ext.multiResLod->activeEditLevel > 0) {
            auto lodCopy = *req.wave2Ext.multiResLod; lodCopy.baseCage = evalCage;
            const auto lr = SubDCore::SubDMultiResLod::reconstructLevel(lodCopy, lodCopy.activeEditLevel);
            if (isCancelled()) { emitCancelledQueued(genId); return; }
            if (!lr.ok) { emitDiagFail(QString::fromStdString(lr.diagnosticCode.empty() ? "ERR_LOD_FACE_BUDGET_EXCEEDED" : lr.diagnosticCode), {}, QString::fromStdString(lr.errorMessage)); return; }
            evalCage = lr.cage;
        }
        if (req.symmetrySpec.has_value()) {
            const auto symRes = SubDCore::SubDSymmetryOps::applyLiveSymmetry(evalCage, *req.symmetrySpec);
            if (isCancelled()) { emitCancelledQueued(genId); return; }
            if (symRes.ok) evalCage = symRes.symmetricCage;
        }
        if (!req.keepOpenShell && req.wave2Ext.powerShellEnabled && req.wave2Ext.powerShellOptions.has_value()) {
            const auto psr = SubDCore::SubDPowerShellOps::shell(evalCage, *req.wave2Ext.powerShellOptions);
            if (isCancelled()) { emitCancelledQueued(genId); return; }
            if (!psr.thicken.ok) { emitDiagFail(QString::fromStdString(psr.thicken.diagnosticCode.empty() ? "ERR_BREP_CONVERT_INVALID" : psr.thicken.diagnosticCode), {}, QString::fromStdString(psr.thicken.errorMessage)); return; }
            evalCage = psr.thicken.closedCage;
        } else if (req.thickenEnabled && !req.keepOpenShell) {
            SubDCore::CageTopologyStats evalStats;
            evalCage.validate(evalStats);
            if (evalStats.isOpenManifold) {
                const auto thRes = SubDCore::SubDCageThickener::thicken(evalCage, req.thickenOptions);
                if (isCancelled()) { emitCancelledQueued(genId); return; }
                if (thRes.ok) evalCage = thRes.closedCage;
            }
        }

        // Stage 2/4: Direct C2 Boehm Packing & EV G1 Refinement
        emitProgressQueued(genId, QStringLiteral("2/4 Direct C2 Packing & EV G1"), 45);
        if (isCancelled()) { emitCancelledQueued(genId); return; }

        SurfaceBRep::BRepConversionOptions convOpts = req.convertOptions;
        if (req.keepOpenShell) convOpts.makeSolidIfClosed = false;

        SurfaceBRep::OcctPatchBridge bridge;
        conv = bridge.convert(evalCage, convOpts);
        emitProgressQueued(genId, QStringLiteral("3/4 Sewing & Provenance"), 80);
    }

    if (isCancelled()) {
        emitCancelledQueued(genId);
        return;
    }

    // Stage 4/4: BRepCheck & DiagnosticFallback gate
    emitProgressQueued(genId, QStringLiteral("4/4 BRepCheck"), 100);
    if (isCancelled()) {
        emitCancelledQueued(genId);
        return;
    }

    QPointer<SubDAsyncConvertWorker> self(this);
    if (!conv.ok || conv.shape.IsNull() || !conv.isBRepValid) {
        const QString code = QString::fromStdString(conv.diagnosticCode.empty()
                                                        ? std::string("ERR_BREP_CONVERT_INVALID")
                                                        : conv.diagnosticCode);
        const QString errMsg = QString::fromStdString(conv.errorMessage);
        const auto badFaces = conv.invalidFaceIndices;
        QMetaObject::invokeMethod(this, [self, genId, code, badFaces, errMsg]() {
            if (!self) return;
            if (genId != self->m_generationId.load()) {
                self->emitCancelledQueued(genId);
                return;
            }
            emit self->convertFailedDiagnostic(genId, code, badFaces, errMsg);
        }, Qt::QueuedConnection);
        return;
    }

    const QString sha = req.sourceCageSha256;
    QMetaObject::invokeMethod(this, [self, genId, conv, sha]() {
        if (!self) return;
        if (genId != self->m_generationId.load()) {
            self->emitCancelledQueued(genId);
            return;
        }
        emit self->convertFinished(genId, conv, sha);
    }, Qt::QueuedConnection);
}

// ============================================================================
// SurfaceTrimSplitWorker (Tier-4 Background Worker — P5 Threshold)
// ============================================================================

SurfaceTrimSplitWorker::SurfaceTrimSplitWorker(QObject* parent)
    : QObject(parent)
{
    m_thread = std::thread(&SurfaceTrimSplitWorker::workerLoop, this);
}

SurfaceTrimSplitWorker::~SurfaceTrimSplitWorker()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_shutdown.store(true);
        m_hasPending = false;
        m_generationId.fetch_add(1);
    }
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

std::vector<std::vector<Eigen::Vector3d>> SurfaceTrimSplitWorker::buildFastSplitStripPreview(
    const SurfaceBRep::ProjectionPlaneFrame& plane,
    const std::vector<SurfaceBRep::SketchCurve2D>& curves,
    double panelGapMm)
{
    std::vector<std::vector<Eigen::Vector3d>> out;
    if (!plane.isValid()) return out;
    const double halfGap = 0.5 * std::max(0.0, panelGapMm);
    for (const auto& c : curves) {
        if (c.points.size() < 2) continue;
        std::vector<Eigen::Vector3d> leftSide;
        std::vector<Eigen::Vector3d> rightSide;
        leftSide.reserve(c.points.size());
        rightSide.reserve(c.points.size());
        for (size_t i = 0; i < c.points.size(); ++i) {
            const Eigen::Vector2d& p = c.points[i];
            Eigen::Vector2d t = Eigen::Vector2d::UnitX();
            if (i + 1 < c.points.size()) t = c.points[i + 1] - p;
            else if (i > 0) t = p - c.points[i - 1];
            const double len = t.norm();
            if (len > 1e-9) t /= len;
            const Eigen::Vector2d n(-t.y(), t.x());
            leftSide.push_back(plane.toWorld(p + n * halfGap, 0.0));
            rightSide.push_back(plane.toWorld(p - n * halfGap, 0.0));
        }
        out.push_back(std::move(leftSide));
        if (halfGap > 1e-6) out.push_back(std::move(rightSide));
    }
    return out;
}

uint64_t SurfaceTrimSplitWorker::startTrim(const TopoDS_Shape& targetShape,
                                           const SurfaceBRep::TrimBySketchOptions& opts)
{
    uint64_t displaced = 0;
    const uint64_t gen = m_generationId.fetch_add(1) + 1;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_hasPending) displaced = m_pending.genId;
        m_pending = PendingJob{};
        m_pending.isSplit = false;
        m_pending.genId = gen;
        m_pending.shape = targetShape;
        m_pending.trimOpts = opts;
        m_hasPending = true;
    }
    if (displaced > 0) emitCancelledQueued(displaced);
    m_cv.notify_one();
    return gen;
}

uint64_t SurfaceTrimSplitWorker::startSplit(const TopoDS_Shape& targetShape,
                                            const SurfaceBRep::SplitPanelsOptions& opts)
{
    uint64_t displaced = 0;
    const uint64_t gen = m_generationId.fetch_add(1) + 1;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_hasPending) displaced = m_pending.genId;
        m_pending = PendingJob{};
        m_pending.isSplit = true;
        m_pending.genId = gen;
        m_pending.shape = targetShape;
        m_pending.splitOpts = opts;
        m_hasPending = true;
    }
    if (displaced > 0) emitCancelledQueued(displaced);
    m_cv.notify_one();
    return gen;
}

void SurfaceTrimSplitWorker::cancelCurrent()
{
    uint64_t cancelled = 0;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        const uint64_t prev = m_generationId.fetch_add(1);
        if (m_hasPending) {
            cancelled = m_pending.genId;
            m_hasPending = false;
        } else if (m_busy) {
            cancelled = prev;
        }
    }
    if (cancelled > 0) emitCancelledQueued(cancelled);
    m_cv.notify_all();
}

bool SurfaceTrimSplitWorker::isRunning() const noexcept
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_busy || m_hasPending;
}

bool SurfaceTrimSplitWorker::waitForIdle(int timeoutMs)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    const bool ok = m_idleCv.wait_for(
        lk, std::chrono::milliseconds(std::max(10, timeoutMs)),
        [this]() { return !m_busy && !m_hasPending; });
    lk.unlock();
    if (QCoreApplication::instance()) {
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 50);
    }
    return ok;
}

void SurfaceTrimSplitWorker::emitProgressQueued(uint64_t genId, const QString& text, int pct)
{
    QPointer<SurfaceTrimSplitWorker> self(this);
    QMetaObject::invokeMethod(this, [self, genId, text, pct]() {
        if (!self || genId != self->m_generationId.load()) return;
        emit self->progressChanged(genId, text, pct);
    }, Qt::QueuedConnection);
}

void SurfaceTrimSplitWorker::emitCancelledQueued(uint64_t genId)
{
    if (genId == 0) return;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_emittedCancelledGens.insert(genId).second) return;
        if (m_emittedCancelledGens.size() > 512ULL) {
            const uint64_t cutoff = (genId > 256ULL) ? (genId - 256ULL) : 0ULL;
            for (auto it = m_emittedCancelledGens.begin(); it != m_emittedCancelledGens.end(); ) {
                if (*it < cutoff) it = m_emittedCancelledGens.erase(it);
                else ++it;
            }
        }
    }
    QPointer<SurfaceTrimSplitWorker> self(this);
    QMetaObject::invokeMethod(this, [self, genId]() {
        if (!self) return;
        emit self->jobCancelled(genId, QStringLiteral("INFO_CONVERT_CANCELLED"));
    }, Qt::QueuedConnection);
}

void SurfaceTrimSplitWorker::workerLoop()
{
    for (;;) {
        PendingJob job;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait(lk, [this]() { return m_shutdown.load() || m_hasPending; });
            if (m_shutdown.load()) break;
            job = std::move(m_pending);
            m_hasPending = false;
            m_busy = true;
        }

        if (m_generationId.load() == job.genId && !m_shutdown.load()) {
            if (job.isSplit) {
                emitProgressQueued(job.genId, QStringLiteral("L4 Worker: Splitting Panels + Gap..."), 35);
                const auto res = SurfaceBRep::OcctSurfaceTrimSplitOps::splitPanelsWithGap(job.shape, job.splitOpts);
                emitProgressQueued(job.genId, QStringLiteral("L4 Worker: Measuring 3D Seam Gaps..."), 95);
                QPointer<SurfaceTrimSplitWorker> self(this);
                QMetaObject::invokeMethod(this, [self, gen = job.genId, res]() {
                    if (!self) return;
                    if (gen != self->m_generationId.load()) {
                        self->emitCancelledQueued(gen);
                        return;
                    }
                    emit self->splitFinished(gen, res);
                }, Qt::QueuedConnection);
            } else {
                emitProgressQueued(job.genId, QStringLiteral("L4 Worker: Overbuild & Trim..."), 45);
                const auto res = SurfaceBRep::OcctSurfaceTrimSplitOps::trimByProjectedSketch(job.shape, job.trimOpts);
                emitProgressQueued(job.genId, QStringLiteral("L4 Worker: Validating B-Rep..."), 95);
                QPointer<SurfaceTrimSplitWorker> self(this);
                QMetaObject::invokeMethod(this, [self, gen = job.genId, res]() {
                    if (!self) return;
                    if (gen != self->m_generationId.load()) {
                        self->emitCancelledQueued(gen);
                        return;
                    }
                    emit self->trimFinished(gen, res);
                }, Qt::QueuedConnection);
            }
        } else {
            emitCancelledQueued(job.genId);
        }

        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_busy = false;
            if (!m_hasPending) m_idleCv.notify_all();
        }
    }
}

} // namespace TubeCAD::AppShell
