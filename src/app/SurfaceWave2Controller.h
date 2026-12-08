// src/app/SurfaceWave2Controller.h
// Layer 4 Surface / Sub-D Wave 2 Companion Coordinator (ZERO lines into SurfaceWorkflowController.cpp == 550
// and ZERO lines into the 5 locked shell files):
//  - Orchestrates SF-02 (Torus/Cone/DrawOnPlane), SF-10 (Align Geom), SF-22 (Deformers/Quadize + Live Preview),
//    SF-24 (Multi-Res Local-Frame LOD L0/L1/L2), SF-28 (G2 Curvature Match & SubD3DCurveFeature -> Sweep),
//    and SF-31 (Power Shell 5.0 & Dimension-Driven Sub-D).
//  - Uses Dependency-Inverted SurfaceWave2HostHooks so both TubeCAD.exe and standalone CTest execute real logic.
#pragma once

#include "SubDAsyncConvertWorker.h"
#include "SurfaceSubDModelingCards.h"
#include "SurfaceWave2Cards.h"
#include "SurfaceWorkflowCards.h"
#include "viewer/SubDCageOverlay.h"
#include "viewer/Surface3DCurveOverlay.h"
#include "viewer/SurfaceAnalysisOverlay.h"

#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>

#include <QObject>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class QUndoStack;
class VTKViewerWidget;

namespace TubeCAD::App { struct SurfaceToolSession; }
namespace TubeCAD::Model { class PartDocument; }
namespace TubeCAD::UI { class ModernHeaderBar; }

namespace TubeCAD::AppShell {

struct SurfaceWave2HostHooks {
    std::shared_ptr<TubeCAD::App::SurfaceToolSession> session;
    QPointer<TubeCAD::Model::PartDocument> partDoc;
    QPointer<QUndoStack> undoStack;
    QPointer<SurfaceSubDModelingCards> modelingCards;
    QPointer<SurfaceWorkflowCards> workflowCards;
    QPointer<TubeCAD::UI::SurfaceDiagnosticThickenCard> thickenCard;
    SubDCageOverlay* cageOverlay = nullptr;
    SurfaceAnalysisOverlay* analysisOverlay = nullptr;

    std::function<bool()> isInSubDEditMode;
    std::function<bool()> enterSubDEditMode;
    std::function<void()> syncOverlayTopology;
    std::function<void()> syncTriadToSelection;
    std::function<void()> syncHeaderAndStatus;
    std::function<void()> onCageEdited;
    std::function<void()> hideSiblingCards;
    std::function<void()> openShrinkWrapCard;
    std::function<void()> dismissGhost;
    std::function<void()> hideFoldSim;
    std::function<void()> refreshPartViews;
    std::function<void(const QString&)> setPromptText;
    std::function<bool(const TubeCAD::SurfaceBRep::BRepConversionResult&, const QString&)> commitConvertedResult;
};

class SurfaceWave2Controller final : public QObject {
    Q_OBJECT

public:
    explicit SurfaceWave2Controller(
        SurfaceWave2HostHooks hooks,
        VTKViewerWidget* vtkWidget = nullptr,
        QObject* parent = nullptr);
    ~SurfaceWave2Controller() override;

    void setViewportHost(QWidget* host);
    void setHeaderBar(TubeCAD::UI::ModernHeaderBar* header);
    void connectSiblingCards();

    bool handleCommand(const QString& cmdId, bool checked = false);
    void onSubDModeChanged(bool active);
    void onHostCageEdited();
    void onBoxSmoothToggled();
    void syncThickenCardPowerShellUi();
    void onSheetMetalFoldSimVisibilityChanged(bool visible);
    void syncDocumentCurvesToOverlay();
    void applyTheme(bool darkSky);
    void handleViewportResized();

    // Wave 2-aware Async Finish B-Rep & Pre-Save synchronization (0 lines into SurfaceWorkflowController.cpp)
    bool shouldHandleAsyncFinish() const noexcept;
    bool startAsyncFinishConvert();
    void cancelActiveAsyncWorkers();
    bool waitForIdleBeforeSave(int timeoutMs = 15000);

    void hideAllWave2Cards();
    bool hasVisibleWave2Card() const noexcept;

    // Inspection accessors (UI & TDD tests)
    SurfaceWave2Cards* wave2Cards() const noexcept { return m_cards.get(); }
    Surface3DCurveOverlay* curveOverlay() const noexcept { return m_curveOverlay.get(); }
    SubDAsyncConvertWorker* wave2AsyncWorker() const noexcept { return m_wave2AsyncWorker.get(); }
    QString lastDiagnosticCode() const noexcept { return m_lastDiagCode; }
    QString lastStatusMessage() const noexcept { return m_lastStatus; }
    int lastCreatedCurveFeatureId() const noexcept { return m_lastCurveFeatureId; }

signals:
    void statusMessage(const QString& message);
    void curve3DFeatureCommitted(int featureId);

private:
    void wireWave2CardSignals();
    void wireAsyncWorkerSignals();
    void dismissGhost();
    void prepareOpenWave2Card();
    void hideViewportBreadcrumb();
    void restoreDeformPreviewIfActive();
    void refreshActiveLodOverlayIfPresent();
    void updateStatus(const QString& msg, const QString& diagCode = QString());

    void onWave2AsyncConvertFinished(uint64_t genId,
                                     const TubeCAD::SurfaceBRep::BRepConversionResult& result,
                                     const QString& sha256);
    void onWave2AsyncConvertFailed(uint64_t genId,
                                   const QString& code,
                                   const std::vector<int>& invalidFaces,
                                   const QString& msg);

    void runWave2Primitive(int modeIdx);
    void openDeformCard(int initialModeIdx = 0);
    void openAlignGeomCard(int initialModeIdx = 0);
    void openDimensionCard();
    void openShrinkWrapL2Lod();
    void openCadMatchG2();

    void onDeformPreview(const SurfaceDeformCardParams& params);
    void onDeformApply(const SurfaceDeformCardParams& params);
    void onDeformReset();
    void onAlignGeomApply(int modeIdx, bool useEndpoints, bool uniformSpacing,
                          int equalModeIdx, double targetLenMm, bool respectPinned);
    void onDimensionAdd(int kindIdx, double targetValue);
    void onDimensionRemove(int constraintId);
    void onDimensionSolve();
    void onDimensionClear();
    void onApplyG2CurvatureMatch(bool deleteAndKnit);
    void onExtract3DCurve();
    void onBakeMultiResLod(double smoothFitRatio, double maxSearchMm, bool respectPinFreePull, bool respectSymmetry);
    void onClearMultiResLod();
    void onApplyPowerShell(double baseThickMm, bool inward, int rimProfile, double moldOffsetMm,
                           bool useVarThick, double secondaryThickMm, bool pierceSelectedFaces, bool enableAutoRelief);
    void onRmbWave2Action(const QString& actionKey);

    SurfaceWave2HostHooks m_hooks;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QWidget> m_viewportHost;
    QPointer<TubeCAD::UI::ModernHeaderBar> m_header;

    std::unique_ptr<SurfaceWave2Cards> m_cards;
    std::unique_ptr<Surface3DCurveOverlay> m_curveOverlay;
    std::unique_ptr<SubDAsyncConvertWorker> m_wave2AsyncWorker;

    bool m_darkSky = false;
    bool m_deformPreviewActive = false;
    bool m_reconstructingLod = false;
    bool m_siblingCardsWired = false;
    bool m_lastSyncedPowerShellEnabled = false;
    int m_nextDimConstraintId = 1;
    int m_lastCurveFeatureId = -1;
    QString m_lastDiagCode;
    QString m_lastStatus;
};

} // namespace TubeCAD::AppShell
