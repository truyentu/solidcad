// src/app/SurfaceWorkflowController.h
// Layer 4 INS-SF-03 & INS-SF-04 Coordinator:
//  - SurfaceInspectionStrip (5 buttons, radio Heatmap/Zebra/Draft, Tab/T, Mutual Exclusion <-> SheetMetalFoldSimBar)
//  - SurfaceAnalysisOverlay (Heatmap, Zebra, Draft, Keep-Out Glow [K], 4 Wheel Arches, Clamped Red, Open Endpoints)
//  - Keep-Out + 4 Wheel Arch Envelopes, Shrink Wrap L0/L1, Diagnostic Thicken + [Locate Worst]
//  - SubDAsyncConvertWorker (4-stage progress, Cancel, DiagnosticFallback, waitForIdleBeforeSave)
//  - SurfaceTrimSplitWorker (Tier-4 P5), Overbuild & Trim, Split Panels dynamic panelUid table, Hero #17 Fairing Boss.
#pragma once

#include "SubDAsyncConvertWorker.h"
#include "SurfaceWorkflowCards.h"
#include "viewer/SurfaceAnalysisOverlay.h"

#include <TubeCAD/UI/Widgets/SurfaceInspectionStrip.h>
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

class FusionShellController;
class ParametricHistoryController;
class ProjectPersistenceController;
class QUndoStack;
class SolidToolController;
class VTKViewerWidget;

namespace TubeCAD::Model { class IFeature; class PartDocument; class Sketch; }
namespace TubeCAD::UI {
class DualZoneSidebarPanel;
class EngineeringStatusBarV2;
class ModernHeaderBar;
}

namespace TubeCAD::AppShell {

class SheetMetalTriViewController;
class SurfaceSubDController;

class SurfaceWorkflowController final : public QObject {
    Q_OBJECT

public:
    SurfaceWorkflowController(
        SurfaceSubDController* subDCtrl,
        FusionShellController* shell,
        VTKViewerWidget* vtkWidget,
        TubeCAD::Model::PartDocument* partDoc,
        QUndoStack* undoStack,
        QObject* parent = nullptr);
    ~SurfaceWorkflowController() override;

    void setViewportHost(QWidget* host);
    void setHeaderBar(TubeCAD::UI::ModernHeaderBar* header);
    void setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar);
    void setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar);
    void setSolidToolController(SolidToolController* ctrl);
    void setHistoryController(ParametricHistoryController* ctrl);
    void setSheetMetalTriViewController(SheetMetalTriViewController* ctrl);
    void setPersistenceController(ProjectPersistenceController* ctrl);

    void applyTheme(bool darkSky);
    void handleViewportResized();

    // Dispatched from SurfaceSubDController / Ribbon / Hotkeys
    bool handleCommand(const QString& cmdId, bool checked = false);
    bool handleShortcut(int qtKey);
    void onSubDModeChanged(bool active);
    void onCageEditedNotifyWorker();
    void onSidebarKeepOutToggled(const QString& entityId, bool keepOut);
    void onSheetMetalFoldSimVisibilityChanged(bool visible);
    void syncBoxSmoothIndicator(bool smoothLimit);
    void hideAllWorkflowCards();
    bool hasVisibleWorkflowCard() const noexcept;

    // Async Finish B-Rep & Pre-Save synchronization
    bool startAsyncFinishConvert();
    void cancelActiveAsyncWorkers();
    bool waitForIdleBeforeSave(int timeoutMs = 15000);

    // Inspection accessors (UI & tests)
    TubeCAD::UI::SurfaceInspectionStrip* inspectionStrip() const noexcept { return m_inspectionStrip.data(); }
    TubeCAD::UI::SurfacePanelSplitCard* splitPanelCard() const noexcept { return m_splitCard.data(); }
    TubeCAD::UI::SurfaceDiagnosticThickenCard* thickenCard() const noexcept { return m_thickenCard.data(); }
    SurfaceWorkflowCards* workflowCards() const noexcept { return m_workflowCards.get(); }
    SurfaceAnalysisOverlay* analysisOverlay() const noexcept { return m_analysisOverlay.get(); }
    SubDAsyncConvertWorker* asyncConvertWorker() const noexcept { return m_asyncWorker.get(); }
    SurfaceTrimSplitWorker* trimSplitWorker() const noexcept { return m_trimSplitWorker.get(); }

signals:
    void statusMessage(const QString& message);

private:
    void wireWorkerSignals();
    void wireCardSignals();
    void refreshActiveColorOverlay();
    void refreshTopoStatsIfActive();
    void refreshKeepOutEvaluation(bool updateGlowOverlay);
    void rebuildKeepOutObstacles();
    void hideViewportBreadcrumb();
    static int countExtraordinaryVertices(const SubDCore::SubDCage& cage);
    void refreshPartViews();
    void updateStatus(const QString& msg);

    // INS-SF-03 handlers
    void openKeepOutCard();
    void onGenerateWheelArches(const SubDCore::WheelArchParams& params, double minClrMm, bool includeThick);
    void onAutoPushOut(double minClrMm, bool includeThick);
    void onToggleKeepOutGlow(bool enabled);
    void openShrinkWrapCard();
    void onRunShrinkWrap(bool isL1, double smoothFitRatio, double maxSearchMm,
                         bool respectPinFreePull, bool excludeHoles, bool respectSymmetry);
    void onClearShrinkWrapToL0();

    // INS-SF-04 Thicken & Async Finish handlers
    void openThickenCard();
    void onApplyThicken(double thicknessMm, bool inward, int rimProfile, double moldOffsetMm);
    void onRemoveThicken();
    void onLocateWorstClamped(int vertexIndex);
    void onAsyncConvertFinished(uint64_t genId,
                                const TubeCAD::SurfaceBRep::BRepConversionResult& result,
                                const QString& sha256);
    void onAsyncConvertDiagnosticFailed(uint64_t genId,
                                        const QString& code,
                                        const std::vector<int>& invalidFaces,
                                        const QString& msg);

    // INS-SF-04 B-Rep Solid & Multi-Panel handlers (implemented in SurfaceWorkflowBRepOps.cpp)
    TubeCAD::Model::IFeature* findLatestSurfaceTargetFeature() const;
    TubeCAD::Model::Sketch* findLatest2DSketch() const;
    int countShapeFaces(const TopoDS_Shape& shape, bool* outIsSolid = nullptr) const;
    void openOverbuildTrimCard();
    void onApplyOverbuildTrim(int projModeIdx, int trimActionIdx);
    void openSplitPanelsCard();
    void onApplySplitPanels(double gapMm, int cornerJoinStyleIdx);
    void populateSplitPanelCardFromResult(const SurfaceBRep::SplitPanelsResult& res);
    void onPanelSelected(uint64_t panelUid);
    void onPanelRenamed(uint64_t panelUid, const QString& newName);
    void openFairingBossCard();
    void onApplyFairingBoss(double embedMm, double draftDeg);
    void onAsyncTrimFinished(uint64_t genId, const TubeCAD::SurfaceBRep::TrimBySketchResult& res);
    void onAsyncSplitFinished(uint64_t genId, const TubeCAD::SurfaceBRep::SplitPanelsResult& res);

    QPointer<SurfaceSubDController> m_subDCtrl;
    QPointer<FusionShellController> m_shell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QWidget> m_viewportHost;
    QPointer<TubeCAD::Model::PartDocument> m_partDoc;
    QPointer<QUndoStack> m_undoStack;
    QPointer<TubeCAD::UI::ModernHeaderBar> m_header;
    QPointer<TubeCAD::UI::DualZoneSidebarPanel> m_sidebar;
    QPointer<TubeCAD::UI::EngineeringStatusBarV2> m_statusBar;
    QPointer<SolidToolController> m_solidCtrl;
    QPointer<ParametricHistoryController> m_historyCtrl;
    QPointer<SheetMetalTriViewController> m_sheetTriView;
    QPointer<ProjectPersistenceController> m_persistCtrl;

    QPointer<TubeCAD::UI::SurfaceInspectionStrip> m_inspectionStrip;
    QPointer<TubeCAD::UI::SurfacePanelSplitCard> m_splitCard;
    QPointer<TubeCAD::UI::SurfaceDiagnosticThickenCard> m_thickenCard;
    std::unique_ptr<SurfaceWorkflowCards> m_workflowCards;
    std::unique_ptr<SurfaceAnalysisOverlay> m_analysisOverlay;
    std::unique_ptr<SubDAsyncConvertWorker> m_asyncWorker;
    std::unique_ptr<SurfaceTrimSplitWorker> m_trimSplitWorker;

    std::vector<SurfaceBRep::SplitPanelPiece> m_lastSplitPanels;
    QHash<uint64_t, QString> m_panelNames;
    int m_lastSplitFeatureId = -1;
    int m_pendingTrimTargetId = -1;
    int m_pendingTrimSketchId = -1;
    int m_pendingTrimProjMode = 1;
    int m_pendingTrimAction = 0;
    double m_pendingSplitGapMm = 4.0;
    int m_pendingSplitCornerJoin = 0;
    bool m_darkSky = false;
};

} // namespace TubeCAD::AppShell
