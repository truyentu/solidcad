// src/app/SheetMetalController.h
// Coordinates Domain Tab #3 Sheet Metal tools, SheetMetalOverlay, SheetMetalPullMiniBar (Q2),
// DualZoneSidebarPanel (Sheet-Metal Bodies + Feature Tree + DFM Brake pill), and EngineeringStatusBarV2.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <unordered_set>
#include <vector>

class FusionShellController;
class QUndoStack;
class SheetMetalOverlay;
class VTKViewerWidget;

namespace TubeCAD::Model { class PartDocument; }
namespace TubeCAD::TubeCore { class TubeFrameAssembly; }
namespace TubeCAD::UI {
class DualZoneSidebarPanel;
class EngineeringStatusBarV2;
struct SidebarHistoryEntry;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <scan/ScanToolState.h>
#include <sheetmetal/SheetToolSession.h>
#endif

namespace TubeCAD::AppShell {

class SheetMetalPullMiniBar;
class SheetMetalTriViewController;

class SheetMetalController final : public QObject {
    Q_OBJECT

public:
    explicit SheetMetalController(
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~SheetMetalController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }
    void setPartDocument(TubeCAD::Model::PartDocument* partDocument);
    void setTubeAssembly(TubeCAD::TubeCore::TubeFrameAssembly* tubeAssembly);
    void setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar);
    void setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar);
    void setTriViewController(SheetMetalTriViewController* triViewCtrl);
    SheetMetalTriViewController* triViewController() const noexcept;
    void setDarkTheme(bool dark);
    void setPullMiniBarEnabled(bool enabled);
    bool isPullMiniBarEnabled() const;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState);
    std::shared_ptr<TubeCAD::App::SheetToolSession> session() const { return m_session; }
    SheetMetalOverlay* overlay() const { return m_overlay.get(); }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
    void restoreAssemblyState(const TubeCAD::SheetMetalCore::SheetMetalAssembly& assembly);
    void clearSession();
#endif

    bool activateTool(const QString& commandId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();

    void toggleFlattenPreview(bool enabled);
    void toggleTriViewPreview(bool enabled);
    void handlePhase2RoadmapNotice(const QString& label);
    void onDomainTabActivated(bool isSheetMetalTab);

    void appendSidebarHistoryEntries(std::vector<TubeCAD::UI::SidebarHistoryEntry>& outEntries) const;
    void syncSidebarEntitiesAndDfm(TubeCAD::UI::DualZoneSidebarPanel* sidebar);
    void refreshAssemblyViews();

signals:
    void statusMessage(const QString& message);
    void assemblyUpdated();

private:
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void registerSheetTools();
    void wireSignals();
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void syncLiveMetricBanner();
    void syncCardProperties();
    void syncGhostPreview();
    void syncStatusBarMetrics();
    void hideOwnedCard();

    std::shared_ptr<TubeCAD::App::SheetToolSession> m_session;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
    std::unique_ptr<SheetMetalOverlay> m_overlay;
#endif

    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QUndoStack> m_undoStack;
    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<TubeCAD::UI::DualZoneSidebarPanel> m_sidebar;
    QPointer<TubeCAD::UI::EngineeringStatusBarV2> m_statusBar;
    QPointer<SheetMetalPullMiniBar> m_pullMiniBar;
    QPointer<SheetMetalTriViewController> m_triViewCtrl;

    std::function<void()> m_beforeActivateHook;
    std::unordered_set<int> m_hiddenPartIds;
};

} // namespace TubeCAD::AppShell
