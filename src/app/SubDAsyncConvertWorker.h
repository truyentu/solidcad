// src/app/SubDAsyncConvertWorker.h
// Layer 4 Background Workers for INS-SF-04/F02 (AsyncBRepConvert) & INS-SF-04/F03..F04 (Tier-4 Trim/Split P5):
//  - SubDAsyncConvertWorker: Copy-on-Write SubDCage + monotonic std::atomic<uint64_t> generationId,
//    4-stage progress reporting to ModernHeaderBar, instant cancellation (INFO_CONVERT_CANCELLED),
//    DiagnosticFallback (ERR_BREP_CONVERT_INVALID + invalidFaceIndices), and waitForIdleBeforeSave().
//  - SurfaceTrimSplitWorker: Tier-4 background worker for Solid > 50 faces or Shell > 200 faces (P5)
//    with < 50 ms fast 2D/mesh strip preview and cancellation.
#pragma once

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <Eigen/Core>
#include <QObject>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_set>
#include <vector>

namespace TubeCAD::AppShell {

struct SubDAsyncConvertRequest {
    SubDCore::SubDCage cage; // Copy-on-Write snapshot
    std::optional<SubDCore::SymmetryPlaneSpec> symmetrySpec;
    bool thickenEnabled = false;
    SubDCore::ThickenOptions thickenOptions;
    SurfaceBRep::BRepConversionOptions convertOptions;
    bool keepOpenShell = false;
    TubeCAD::Model::SubDWave2ExtState wave2Ext;
    QString sourceCageSha256;
};

class SubDAsyncConvertWorker final : public QObject {
    Q_OBJECT

public:
    using ConvertExecutorFn = std::function<SurfaceBRep::BRepConversionResult(
        const SubDAsyncConvertRequest& req,
        const std::function<bool()>& isCancelledFn)>;

    explicit SubDAsyncConvertWorker(QObject* parent = nullptr);
    ~SubDAsyncConvertWorker() override;

    uint64_t startConvert(const SubDAsyncConvertRequest& req);
    void cancelCurrent();
    void notifyCageEdited();
    bool waitForIdleBeforeSave(int timeoutMs = 15000);

    bool isRunning() const noexcept;
    uint64_t currentGenerationId() const noexcept { return m_generationId.load(); }

    // Optional deterministic executor injection for unit tests (GB-SF-NEG-03 DiagnosticFallback)
    void setCustomConvertExecutor(ConvertExecutorFn fn);

signals:
    void progressChanged(uint64_t generationId, const QString& stageText, int percent);
    void convertFinished(uint64_t generationId,
                         const TubeCAD::SurfaceBRep::BRepConversionResult& result,
                         const QString& sourceCageSha256);
    void convertFailedDiagnostic(uint64_t generationId,
                                 const QString& diagnosticCode,
                                 const std::vector<int>& invalidFaceIndices,
                                 const QString& errorMessage);
    void convertCancelled(uint64_t generationId, const QString& diagnosticCode);

private:
    void workerLoop();
    void runSingleJob(uint64_t genId, const SubDAsyncConvertRequest& req);
    void emitProgressQueued(uint64_t genId, const QString& stageText, int pct);
    void emitCancelledQueued(uint64_t genId);

    std::atomic<uint64_t> m_generationId{0};
    std::atomic<bool> m_shutdown{false};
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::condition_variable m_idleCv;
    bool m_busy = false;
    bool m_hasPending = false;
    uint64_t m_pendingGenId = 0;
    std::unordered_set<uint64_t> m_emittedCancelledGens;
    SubDAsyncConvertRequest m_pendingReq;
    ConvertExecutorFn m_customExecutor;
    std::thread m_thread;
};

class SurfaceTrimSplitWorker final : public QObject {
    Q_OBJECT

public:
    explicit SurfaceTrimSplitWorker(QObject* parent = nullptr);
    ~SurfaceTrimSplitWorker() override;

    // P5 empirical threshold: push to Tier-4 background worker for Solid > 50f or Shell > 200f
    static bool shouldRunAsync(int faceCount, bool isSolid) noexcept
    {
        return isSolid ? (faceCount > 50) : (faceCount > 200);
    }

    // Fast < 50 ms 2D/mesh strip preview during Sketch drag (zero OCCT Boolean on UI thread)
    static std::vector<std::vector<Eigen::Vector3d>> buildFastSplitStripPreview(
        const SurfaceBRep::ProjectionPlaneFrame& plane,
        const std::vector<SurfaceBRep::SketchCurve2D>& curves,
        double panelGapMm = 4.0);

    uint64_t startTrim(const TopoDS_Shape& targetShape, const SurfaceBRep::TrimBySketchOptions& opts);
    uint64_t startSplit(const TopoDS_Shape& targetShape, const SurfaceBRep::SplitPanelsOptions& opts);
    void cancelCurrent();
    bool waitForIdle(int timeoutMs = 30000);
    bool isRunning() const noexcept;
    uint64_t currentGenerationId() const noexcept { return m_generationId.load(); }

signals:
    void progressChanged(uint64_t generationId, const QString& stageText, int percent);
    void trimFinished(uint64_t generationId, const TubeCAD::SurfaceBRep::TrimBySketchResult& result);
    void splitFinished(uint64_t generationId, const TubeCAD::SurfaceBRep::SplitPanelsResult& result);
    void jobCancelled(uint64_t generationId, const QString& diagnosticCode);

private:
    struct PendingJob {
        bool isSplit = false;
        uint64_t genId = 0;
        TopoDS_Shape shape;
        SurfaceBRep::TrimBySketchOptions trimOpts;
        SurfaceBRep::SplitPanelsOptions splitOpts;
    };

    void workerLoop();
    void emitProgressQueued(uint64_t genId, const QString& text, int pct);
    void emitCancelledQueued(uint64_t genId);

    std::atomic<uint64_t> m_generationId{0};
    std::atomic<bool> m_shutdown{false};
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::condition_variable m_idleCv;
    bool m_busy = false;
    bool m_hasPending = false;
    std::unordered_set<uint64_t> m_emittedCancelledGens;
    PendingJob m_pending;
    std::thread m_thread;
};

} // namespace TubeCAD::AppShell
