// src/app/SurfaceWorkflowController.cpp
#include "SurfaceWorkflowController.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "ProjectPersistenceController.h"
#include "SheetMetalTriViewController.h"
#include "SolidToolController.h"
#include "SurfaceSubDController.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceFitAndBRepTools.h>
#include <surface/SurfaceToolSession.h>

#include <QElapsedTimer>
#include <QSignalBlocker>
#include <QUndoStack>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

QString computeSessionRecipeSha256(const TubeCAD::App::SurfaceToolSession& sess)
{
    TubeCAD::Model::SubDSurfaceFeature tmpHasher(0);
    tmpHasher.setCage(sess.activeCage);
    tmpHasher.setSymmetryPlane(sess.liveSymmetryActive ? sess.symmetrySpec : std::nullopt);
    tmpHasher.setThickenEnabled(sess.thickenEnabled);
    tmpHasher.setThickenOptions(sess.thickenOptions);
    tmpHasher.setConvertOptions(sess.convertOptions);
    tmpHasher.setKeepOpenShell(sess.keepOpenShell);
    return tmpHasher.computeCageSha256();
}

SubDCore::SignedDeviationMap computeLocalDeviationFallback(
    const SubDCore::SubDCage& current,
    const SubDCore::SubDCage& refCage,
    const std::shared_ptr<const Scan::ScanBvh>& scanBvh)
{
    SubDCore::SignedDeviationMap map;
    const size_t n = current.vertexCount();
    map.perSampleSignedMm.assign(n, 0.0);
    map.samplePositions = current.vertices();
    if (n == 0) return map;
    double sumSq = 0.0;
    std::vector<double> absVals;
    absVals.reserve(n);
    const bool useBvh = (scanBvh && !scanBvh->empty());
    for (size_t i = 0; i < n; ++i) {
        double d = 0.0;
        if (useBvh) {
            Scan::ClosestPointHit hit;
            if (scanBvh->closestPoint(current.vertices()[i], hit, 50.0)) {
                const double sgn = ((current.vertices()[i] - hit.position).dot(hit.normal) >= 0.0) ? 1.0 : -1.0;
                d = sgn * hit.distance;
            }
        } else if (i < refCage.vertexCount()) {
            const Eigen::Vector3d diff = current.vertices()[i] - refCage.vertices()[i];
            d = (diff.z() >= 0.0 ? 1.0 : -1.0) * diff.norm();
        }
        map.perSampleSignedMm[i] = d;
        const double ad = std::abs(d);
        absVals.push_back(ad);
        sumSq += ad * ad;
        map.maxMm = std::max(map.maxMm, ad);
        map.minSignedMm = std::min(map.minSignedMm, d);
        map.maxSignedMm = std::max(map.maxSignedMm, d);
    }
    map.rmsMm = std::sqrt(sumSq / static_cast<double>(n));
    std::sort(absVals.begin(), absVals.end());
    map.p95Mm = absVals[static_cast<size_t>(0.95 * static_cast<double>(absVals.size() - 1))];
    map.validSampleCount = static_cast<int>(n);
    return map;
}

} // namespace

SurfaceWorkflowController::SurfaceWorkflowController(
    SurfaceSubDController* subDCtrl,
    FusionShellController* shell,
    VTKViewerWidget* vtkWidget,
    TubeCAD::Model::PartDocument* partDoc,
    QUndoStack* undoStack,
    QObject* parent)
    : QObject(parent)
    , m_subDCtrl(subDCtrl)
    , m_shell(shell)
    , m_vtkWidget(vtkWidget)
    , m_partDoc(partDoc)
    , m_undoStack(undoStack)
    , m_analysisOverlay(std::make_unique<SurfaceAnalysisOverlay>(vtkWidget))
    , m_asyncWorker(std::make_unique<SubDAsyncConvertWorker>(this))
    , m_trimSplitWorker(std::make_unique<SurfaceTrimSplitWorker>(this))
{
    wireWorkerSignals();
}

SurfaceWorkflowController::~SurfaceWorkflowController()
{
    cancelActiveAsyncWorkers();
}

void SurfaceWorkflowController::setViewportHost(QWidget* host)
{
    m_viewportHost = host;
    if (!host) return;

    m_inspectionStrip = new TubeCAD::UI::SurfaceInspectionStrip(host);
    m_inspectionStrip->hide();
    m_inspectionStrip->setDarkTheme(m_darkSky);

    m_splitCard = new TubeCAD::UI::SurfacePanelSplitCard(host);
    m_splitCard->hide();
    m_splitCard->setDarkTheme(m_darkSky);

    m_thickenCard = new TubeCAD::UI::SurfaceDiagnosticThickenCard(host);
    m_thickenCard->hide();
    m_thickenCard->setDarkTheme(m_darkSky);

    m_workflowCards = std::make_unique<SurfaceWorkflowCards>(host, this);
    m_workflowCards->applyTheme(m_darkSky);

    wireCardSignals();
    handleViewportResized();
}

void SurfaceWorkflowController::setHeaderBar(TubeCAD::UI::ModernHeaderBar* header)
{
    m_header = header;
    if (m_header) {
        connect(m_header, &TubeCAD::UI::ModernHeaderBar::subDProgressCancelRequested,
                this, &SurfaceWorkflowController::cancelActiveAsyncWorkers);
    }
}

void SurfaceWorkflowController::setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar) { m_sidebar = sidebar; }
void SurfaceWorkflowController::setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar) { m_statusBar = statusBar; }
void SurfaceWorkflowController::setSolidToolController(SolidToolController* ctrl) { m_solidCtrl = ctrl; }
void SurfaceWorkflowController::setHistoryController(ParametricHistoryController* ctrl) { m_historyCtrl = ctrl; }
void SurfaceWorkflowController::setPersistenceController(ProjectPersistenceController* ctrl) { m_persistCtrl = ctrl; }

void SurfaceWorkflowController::setSheetMetalTriViewController(SheetMetalTriViewController* ctrl)
{
    m_sheetTriView = ctrl;
    if (m_sheetTriView) {
        connect(m_sheetTriView, &SheetMetalTriViewController::foldSimVisibilityChanged,
                this, &SurfaceWorkflowController::onSheetMetalFoldSimVisibilityChanged);
    }
}

void SurfaceWorkflowController::wireWorkerSignals()
{
    connect(m_asyncWorker.get(), &SubDAsyncConvertWorker::progressChanged, this,
            [this](uint64_t, const QString& stage, int pct) {
                if (m_header) m_header->setSubDProgress(true, stage, pct);
            });
    connect(m_asyncWorker.get(), &SubDAsyncConvertWorker::convertFinished,
            this, &SurfaceWorkflowController::onAsyncConvertFinished);
    connect(m_asyncWorker.get(), &SubDAsyncConvertWorker::convertFailedDiagnostic,
            this, &SurfaceWorkflowController::onAsyncConvertDiagnosticFailed);
    connect(m_asyncWorker.get(), &SubDAsyncConvertWorker::convertCancelled, this,
            [this](uint64_t, const QString& code) {
                if (m_header) m_header->setSubDProgress(false);
                updateStatus(QStringLiteral("%1: Async B-Rep conversion cancelled; Sub-D Edit remains active.").arg(code));
            });

    connect(m_trimSplitWorker.get(), &SurfaceTrimSplitWorker::progressChanged, this,
            [this](uint64_t, const QString& stage, int pct) {
                if (m_header) m_header->setSubDProgress(true, stage, pct);
                if (m_workflowCards) m_workflowCards->setTrimWorkerProgress(true, stage, pct);
                if (m_splitCard) m_splitCard->setWorkerProgress(true, stage, pct);
            });
    connect(m_trimSplitWorker.get(), &SurfaceTrimSplitWorker::trimFinished,
            this, &SurfaceWorkflowController::onAsyncTrimFinished);
    connect(m_trimSplitWorker.get(), &SurfaceTrimSplitWorker::splitFinished,
            this, &SurfaceWorkflowController::onAsyncSplitFinished);
    connect(m_trimSplitWorker.get(), &SurfaceTrimSplitWorker::jobCancelled, this,
            [this](uint64_t, const QString& code) {
                if (m_header) m_header->setSubDProgress(false);
                if (m_workflowCards) m_workflowCards->setTrimWorkerProgress(false);
                if (m_splitCard) m_splitCard->setWorkerProgress(false);
                if (m_analysisOverlay) m_analysisOverlay->clearSplitStripPreview();
                updateStatus(QStringLiteral("%1: Background Trim/Split worker cancelled.").arg(code));
            });
}

void SurfaceWorkflowController::wireCardSignals()
{
    if (m_inspectionStrip) {
        connect(m_inspectionStrip, &TubeCAD::UI::SurfaceInspectionStrip::boxSmoothToggled, this, [this](bool) {
            if (m_subDCtrl) m_subDCtrl->toggleBoxSmoothDisplay();
            refreshActiveColorOverlay();
        });
        connect(m_inspectionStrip, &TubeCAD::UI::SurfaceInspectionStrip::colorModeChanged, this,
                [this](TubeCAD::UI::SurfaceColorOverlayMode) { refreshActiveColorOverlay(); });
        connect(m_inspectionStrip, &TubeCAD::UI::SurfaceInspectionStrip::topoThickenToggled, this, [this](bool on) {
            if (!m_subDCtrl || !m_subDCtrl->session()) return;
            const auto& sess = *m_subDCtrl->session();
            if (on) {
                if (!sess.lastThickenResult.clampedVertexIndices.empty() && m_analysisOverlay) {
                    m_analysisOverlay->setClampedVertices(sess.activeCage, sess.lastThickenResult.clampedVertexIndices);
                }
                m_inspectionStrip->setTopoStats(
                    countExtraordinaryVertices(sess.activeCage),
                    static_cast<int>(sess.lastSelfIntersect.invalidFaceIndices.size()),
                    static_cast<int>(sess.lastThickenResult.clampedVertexIndices.size()));
            } else {
                if (m_analysisOverlay) m_analysisOverlay->clearClampedVertices();
                refreshActiveColorOverlay();
            }
        });
        // Hard Mutual Exclusion: SurfaceInspectionStrip ON -> hide SheetMetalFoldSimBar
        connect(m_inspectionStrip, &TubeCAD::UI::SurfaceInspectionStrip::visibilityChanged, this, [this](bool vis) {
            if (vis && m_sheetTriView && m_sheetTriView->isFoldSimVisible()) {
                m_sheetTriView->toggleFoldSim(false);
            }
        });
    }

    if (m_thickenCard) {
        connect(m_thickenCard, &TubeCAD::UI::SurfaceDiagnosticThickenCard::applyThickenRequested,
                this, &SurfaceWorkflowController::onApplyThicken);
        connect(m_thickenCard, &TubeCAD::UI::SurfaceDiagnosticThickenCard::removeThickenRequested,
                this, &SurfaceWorkflowController::onRemoveThicken);
        connect(m_thickenCard, &TubeCAD::UI::SurfaceDiagnosticThickenCard::locateWorstClampedRequested,
                this, &SurfaceWorkflowController::onLocateWorstClamped);
    }

    if (m_splitCard) {
        connect(m_splitCard, &TubeCAD::UI::SurfacePanelSplitCard::applySplitRequested, this, &SurfaceWorkflowController::onApplySplitPanels);
        connect(m_splitCard, &TubeCAD::UI::SurfacePanelSplitCard::panelSelected, this, &SurfaceWorkflowController::onPanelSelected);
        connect(m_splitCard, &TubeCAD::UI::SurfacePanelSplitCard::panelRenamed, this, &SurfaceWorkflowController::onPanelRenamed);
        connect(m_splitCard, &TubeCAD::UI::SurfacePanelSplitCard::cancelWorkerRequested, this, &SurfaceWorkflowController::cancelActiveAsyncWorkers);
        connect(m_splitCard, &TubeCAD::UI::SurfacePanelSplitCard::exportPanelsStepRequested, this, [this]() {
            if (m_persistCtrl) m_persistCtrl->exportPartStep();
        });
    }

    if (m_workflowCards) {
        const auto* wc = m_workflowCards.get();
        connect(wc, &SurfaceWorkflowCards::keepOutGenerateWheelArchesRequested, this, &SurfaceWorkflowController::onGenerateWheelArches);
        connect(wc, &SurfaceWorkflowCards::keepOutAutoPushOutRequested, this, &SurfaceWorkflowController::onAutoPushOut);
        connect(wc, &SurfaceWorkflowCards::keepOutGlowToggled, this, &SurfaceWorkflowController::onToggleKeepOutGlow);
        connect(wc, &SurfaceWorkflowCards::shrinkWrapRunRequested, this, &SurfaceWorkflowController::onRunShrinkWrap);
        connect(wc, &SurfaceWorkflowCards::shrinkWrapClearToL0Requested, this, &SurfaceWorkflowController::onClearShrinkWrapToL0);
        connect(wc, &SurfaceWorkflowCards::overbuildTrimApplyRequested, this, &SurfaceWorkflowController::onApplyOverbuildTrim);
        connect(wc, &SurfaceWorkflowCards::overbuildTrimCancelWorkerRequested, this, &SurfaceWorkflowController::cancelActiveAsyncWorkers);
        connect(wc, &SurfaceWorkflowCards::fairingBossApplyRequested, this, &SurfaceWorkflowController::onApplyFairingBoss);
    }
}

void SurfaceWorkflowController::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    if (m_inspectionStrip) m_inspectionStrip->setDarkTheme(darkSky);
    if (m_splitCard) m_splitCard->setDarkTheme(darkSky);
    if (m_thickenCard) m_thickenCard->setDarkTheme(darkSky);
    if (m_workflowCards) m_workflowCards->applyTheme(darkSky);
    if (m_analysisOverlay) m_analysisOverlay->setDarkTheme(darkSky);
}

void SurfaceWorkflowController::handleViewportResized()
{
    if (m_viewportHost) {
        const QRect r = m_viewportHost->rect();
        if (m_inspectionStrip) m_inspectionStrip->repositionInViewport(r.size());
        if (m_splitCard && m_splitCard->isVisible()) m_splitCard->repositionInParent(r);
        if (m_thickenCard && m_thickenCard->isVisible()) m_thickenCard->repositionInParent(r);
        if (m_workflowCards) m_workflowCards->repositionInHost();
        if (hasVisibleWorkflowCard()) hideViewportBreadcrumb();
    }
}

void SurfaceWorkflowController::onSheetMetalFoldSimVisibilityChanged(bool visible)
{
    if (!visible) return;
    hideAllWorkflowCards();
    if (m_inspectionStrip && m_inspectionStrip->isVisible()) {
        m_inspectionStrip->hide();
        if (m_analysisOverlay) m_analysisOverlay->clearSurfaceColorOverlay();
    }
}

void SurfaceWorkflowController::syncBoxSmoothIndicator(bool smoothLimit)
{
    if (!m_inspectionStrip) return;
    const QSignalBlocker blk(m_inspectionStrip);
    m_inspectionStrip->setSmoothMode(smoothLimit);
}

void SurfaceWorkflowController::onSubDModeChanged(bool active)
{
    if (active) {
        if (m_sheetTriView && m_sheetTriView->isFoldSimVisible()) {
            m_sheetTriView->toggleFoldSim(false);
        }
        if (m_inspectionStrip) {
            if (m_subDCtrl && m_subDCtrl->overlay()) {
                syncBoxSmoothIndicator(
                    m_subDCtrl->overlay()->displayMode() == SubDCore::FastTessDisplayMode::SmoothLimit);
            }
            m_inspectionStrip->show();
            handleViewportResized();
        }
    } else {
        if (m_inspectionStrip) {
            m_inspectionStrip->setColorMode(TubeCAD::UI::SurfaceColorOverlayMode::None);
            m_inspectionStrip->setTopoOverlayActive(false);
            m_inspectionStrip->hide();
        }
        if (m_thickenCard) m_thickenCard->hide();
        if (m_workflowCards) {
            if (m_workflowCards->keepOutCard()) m_workflowCards->keepOutCard()->hide();
            if (m_workflowCards->shrinkWrapCard()) m_workflowCards->shrinkWrapCard()->hide();
        }
        if (m_analysisOverlay) {
            m_analysisOverlay->clearSurfaceColorOverlay();
            m_analysisOverlay->clearClampedVertices();
            m_analysisOverlay->clearDiagnosticErrorFaces();
            m_analysisOverlay->clearWheelArchEnvelopes();
        }
    }
}

void SurfaceWorkflowController::onCageEditedNotifyWorker()
{
    if (m_asyncWorker && m_asyncWorker->isRunning()) m_asyncWorker->notifyCageEdited();
    if (m_inspectionStrip && m_inspectionStrip->isVisible() &&
        m_inspectionStrip->colorMode() != TubeCAD::UI::SurfaceColorOverlayMode::None) {
        refreshActiveColorOverlay();
    }
    refreshTopoStatsIfActive();
}

bool SurfaceWorkflowController::handleCommand(const QString& cmdId, bool /*checked*/)
{
    if (cmdId == QLatin1String("surf.keep_out")) { openKeepOutCard(); return true; }
    if (cmdId == QLatin1String("surf.shrink_wrap")) { openShrinkWrapCard(); return true; }
    if (cmdId == QLatin1String("surf.thicken")) { openThickenCard(); return true; }
    if (cmdId == QLatin1String("surf.trim_split") || cmdId == QLatin1String("surf.overbuild_trim")) {
        openOverbuildTrimCard();
        return true;
    }
    if (cmdId == QLatin1String("surf.split_panels")) { openSplitPanelsCard(); return true; }
    if (cmdId == QLatin1String("surf.fairing_boss")) { openFairingBossCard(); return true; }
    return false;
}

bool SurfaceWorkflowController::handleShortcut(int qtKey)
{
    if (!m_subDCtrl || !m_subDCtrl->isInSubDEditMode()) return false;
    if (qtKey == Qt::Key_H && m_inspectionStrip) {
        const auto next = (m_inspectionStrip->colorMode() == TubeCAD::UI::SurfaceColorOverlayMode::Heatmap)
            ? TubeCAD::UI::SurfaceColorOverlayMode::None
            : TubeCAD::UI::SurfaceColorOverlayMode::Heatmap;
        m_inspectionStrip->setColorMode(next);
        return true;
    }
    if (qtKey == Qt::Key_Z && m_inspectionStrip) {
        const auto next = (m_inspectionStrip->colorMode() == TubeCAD::UI::SurfaceColorOverlayMode::Zebra)
            ? TubeCAD::UI::SurfaceColorOverlayMode::None
            : TubeCAD::UI::SurfaceColorOverlayMode::Zebra;
        m_inspectionStrip->setColorMode(next);
        return true;
    }
    if (qtKey == Qt::Key_T && m_inspectionStrip) {
        m_inspectionStrip->setTopoOverlayActive(!m_inspectionStrip->isTopoOverlayActive());
        return true;
    }
    if (qtKey == Qt::Key_K) {
        const bool nextGlow = m_subDCtrl->session() ? !m_subDCtrl->session()->keepOutGlowActive : true;
        onToggleKeepOutGlow(nextGlow);
        return true;
    }
    return false;
}

void SurfaceWorkflowController::onSidebarKeepOutToggled(const QString& entityId, bool keepOut)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto& sess = *m_subDCtrl->session();
    if (keepOut) {
        sess.keepOutEntityIds.insert(entityId);
    } else {
        sess.keepOutEntityIds.remove(entityId);
    }
    sess.keepOutRefs.clear();
    int syntheticId = 1;
    for (const QString& id : sess.keepOutEntityIds) {
        sess.keepOutRefs.push_back({syntheticId++, id, sess.keepOutOptions.minClearanceMm, true});
    }
    rebuildKeepOutObstacles();
    refreshKeepOutEvaluation(sess.keepOutGlowActive);
    const QStringList ids = sess.keepOutEntityIds.values();
    if (m_workflowCards && m_workflowCards->keepOutCard() && m_workflowCards->keepOutCard()->isVisible()) {
        m_workflowCards->updateKeepOutStatus(ids, sess.lastKeepOutResult.minEffectiveClearanceMm,
                                             static_cast<int>(sess.lastKeepOutResult.violatingVertices.size()));
    }
    updateStatus(QStringLiteral("Keep-Out Shield [%1]: %2 (%3 active obstacles)")
                     .arg(entityId, keepOut ? QStringLiteral("ON") : QStringLiteral("OFF"))
                     .arg(ids.size()));
}

void SurfaceWorkflowController::refreshActiveColorOverlay()
{
    if (!m_inspectionStrip || !m_analysisOverlay || !m_subDCtrl || !m_subDCtrl->session()) return;
    const auto& sess = *m_subDCtrl->session();
    const auto mode = m_inspectionStrip->colorMode();

    if (mode == TubeCAD::UI::SurfaceColorOverlayMode::None) {
        if (!sess.keepOutGlowActive) m_analysisOverlay->clearSurfaceColorOverlay();
        m_inspectionStrip->clearMetric();
        return;
    }
    if (sess.activeCage.empty()) return;

    if (mode == TubeCAD::UI::SurfaceColorOverlayMode::Heatmap) {
        SubDCore::SignedDeviationMap devMap;
        if (!sess.lastShrinkWrapResult.deviationMap.perSampleSignedMm.empty()) {
            devMap = sess.lastShrinkWrapResult.deviationMap;
        } else {
            devMap = computeLocalDeviationFallback(
                sess.activeCage, sess.sessionStartCage, sess.scanState ? sess.scanState->bvh : nullptr);
        }
        m_analysisOverlay->updateHeatmapOverlay(sess.activeCage, devMap, 0.50);
        m_inspectionStrip->setHeatmapStats(devMap.rmsMm, devMap.p95Mm, devMap.maxMm, 0.50);
        handleViewportResized();
    } else if (mode == TubeCAD::UI::SurfaceColorOverlayMode::Zebra) {
        m_analysisOverlay->updateZebraOverlay(sess.activeCage, Eigen::Vector3d(0.0, 0.0, 1.0), 16, true);
        m_inspectionStrip->setCustomMetric(
            QStringLiteral("Zebra [Z] · %1 ms").arg(m_analysisOverlay->lastUpdateMs(), 0, 'f', 1), 0);
        handleViewportResized();
    } else if (mode == TubeCAD::UI::SurfaceColorOverlayMode::DraftAngle) {
        const auto res = m_analysisOverlay->updateDraftOverlay(sess.activeCage, Eigen::Vector3d::UnitZ(), 2.0);
        m_inspectionStrip->setDraftStats(res.undercutAreaRatio * 100.0, 2.0, QStringLiteral("+Z"), res.warnDraftUndercut);
        handleViewportResized();
    }
}

bool SurfaceWorkflowController::hasVisibleWorkflowCard() const noexcept
{
    return (m_workflowCards && m_workflowCards->hasVisibleCard()) || (m_splitCard && m_splitCard->isVisible()) ||
           (m_thickenCard && m_thickenCard->isVisible()) ||
           (m_subDCtrl && m_subDCtrl->modelingCards() && m_subDCtrl->modelingCards()->hasVisibleCard());
}

void SurfaceWorkflowController::hideAllWorkflowCards()
{
    if (m_subDCtrl && m_subDCtrl->modelingCards()) m_subDCtrl->modelingCards()->hideAllCards();
    if (m_workflowCards) m_workflowCards->hideAllCards();
    if (m_splitCard) m_splitCard->hide();
    if (m_thickenCard) m_thickenCard->hide();
}

bool SurfaceWorkflowController::startAsyncFinishConvert()
{
    if (!m_subDCtrl || !m_subDCtrl->isInSubDEditMode() || !m_subDCtrl->session()) return false;
    const auto& sess = *m_subDCtrl->session();
    SubDAsyncConvertRequest req;
    req.cage = sess.activeCage; // Copy-on-Write snapshot
    req.symmetrySpec = sess.liveSymmetryActive ? sess.symmetrySpec : std::nullopt;
    req.thickenEnabled = sess.thickenEnabled;
    req.thickenOptions = sess.thickenOptions;
    req.convertOptions = sess.convertOptions;
    req.keepOpenShell = sess.keepOpenShell;
    req.sourceCageSha256 = computeSessionRecipeSha256(sess);

    if (m_header) m_header->setSubDProgress(true, QStringLiteral("Converting Sub-D -> B-Rep..."), 10);
    m_asyncWorker->startConvert(req);
    return true;
}

void SurfaceWorkflowController::onAsyncConvertFinished(
    uint64_t genId,
    const TubeCAD::SurfaceBRep::BRepConversionResult& result,
    const QString& sha256)
{
    if (!m_asyncWorker || genId != m_asyncWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    if (m_analysisOverlay) m_analysisOverlay->clearDiagnosticErrorFaces();
    if (!m_subDCtrl || !m_subDCtrl->isInSubDEditMode() || !m_subDCtrl->session()) return;
    if (computeSessionRecipeSha256(*m_subDCtrl->session()) != sha256) return;
    m_subDCtrl->commitConvertedResultFromWorker(result, sha256);
}

void SurfaceWorkflowController::onAsyncConvertDiagnosticFailed(
    uint64_t genId,
    const QString& code,
    const std::vector<int>& invalidFaces,
    const QString& msg)
{
    if (!m_asyncWorker || genId != m_asyncWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    // DiagnosticFallback (GB-SF-NEG-03): highlight invalid faces in red and STAY in SubDEditIdle
    if (m_subDCtrl && m_subDCtrl->session()) {
        if (m_subDCtrl->overlay()) {
            m_subDCtrl->overlay()->setInvalidFaceIndices(invalidFaces);
            m_subDCtrl->overlay()->updateControlPositions(m_subDCtrl->session()->activeCage);
        }
        if (m_analysisOverlay) {
            m_analysisOverlay->setDiagnosticErrorFaces(m_subDCtrl->session()->activeCage, invalidFaces);
        }
    }
    updateStatus(QStringLiteral("%1 (%2 invalid face(s)) — DiagnosticFallback kept Sub-D Edit active: %3")
                     .arg(code).arg(invalidFaces.size()).arg(msg));
}

void SurfaceWorkflowController::cancelActiveAsyncWorkers()
{
    if (m_asyncWorker) m_asyncWorker->cancelCurrent();
    if (m_trimSplitWorker) m_trimSplitWorker->cancelCurrent();
    if (m_header) m_header->setSubDProgress(false);
}

bool SurfaceWorkflowController::waitForIdleBeforeSave(int timeoutMs)
{
    bool ok = true;
    if (m_asyncWorker) ok = m_asyncWorker->waitForIdleBeforeSave(timeoutMs) && ok;
    if (m_trimSplitWorker) ok = m_trimSplitWorker->waitForIdle(timeoutMs) && ok;
    return ok;
}

void SurfaceWorkflowController::refreshPartViews()
{
    if (m_solidCtrl) m_solidCtrl->forceRefreshViews();
    if (m_historyCtrl) m_historyCtrl->syncTreeAndTimelineState();
    if (m_shell) emit m_shell->sceneBrowserDataChanged();
    if (hasVisibleWorkflowCard()) hideViewportBreadcrumb();
}

void SurfaceWorkflowController::updateStatus(const QString& msg)
{
    if (m_shell) m_shell->setPromptText(msg);
    emit statusMessage(msg);
}

} // namespace TubeCAD::AppShell
