// src/app/SheetMetalTriViewController.h
// Coordinates INS-SW-12 Simultaneous Tri-View (3D <-> 2D Flat <-> Interactive Bend Table),
// Live 4-Rule Press-Brake DFM HUD ([Locate]), and non-mutating 0..100% Fold Sim Advisory Bar.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h>
#include <TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h>
#include <TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h>

#include <memory>

class FusionShellController;
class MainWindow;
class QDockWidget;
class QUndoStack;
class VTKViewerWidget;

namespace TubeCAD::UI {
class EngineeringStatusBarV2;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <sheetmetal/SheetToolSession.h>
#endif

namespace TubeCAD::AppShell {

class SheetMetalController;

class SheetMetalTriViewController final : public QObject {
    Q_OBJECT

public:
    SheetMetalTriViewController(
        MainWindow* mainWindow,
        VTKViewerWidget* vtkWidget,
        FusionShellController* shell,
        SheetMetalController* sheetCtrl,
        QUndoStack* undoStack,
        TubeCAD::UI::EngineeringStatusBarV2* statusBar,
        QObject* parent = nullptr);
    ~SheetMetalTriViewController() override;

    void setDarkTheme(bool dark);
    void toggleTriView(bool enabled);
    void toggleFoldSim(bool enabled);
    void showDfmHud(bool visible);
    void refreshAll();
    void handleViewportResized();

    bool isTriViewVisible() const;
    bool isFoldSimVisible() const;
    bool isDfmHudVisible() const;

    TubeCAD::UI::SheetMetalTriViewDrawer* drawer() const noexcept { return m_drawer.data(); }
    TubeCAD::UI::SheetMetalFoldSimBar* foldSimBar() const noexcept { return m_foldBar.data(); }
    TubeCAD::UI::PressBrakeDfmHudCard* dfmHudCard() const noexcept { return m_dfmHud.data(); }

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::UI::FlatPatternCanvasData buildCanvasData(
        const TubeCAD::SheetMetalCore::SheetMetalPart& part,
        const TubeCAD::SheetMetalCore::FlatPatternProjection2D& flat,
        const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm);

    static std::vector<TubeCAD::UI::BendTableRowView> buildBendTableRows(
        const TubeCAD::SheetMetalCore::SheetMetalPart& part,
        const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm);

    static std::vector<TubeCAD::UI::PressBrakeDfmRuleSummary> buildDfmRuleSummaries(
        const TubeCAD::SheetMetalCore::SheetMetalPart& part,
        const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm);
#endif

signals:
    void foldSimVisibilityChanged(bool visible);

private:
    void onBendSelected(int bendId);
    void onBendInlineEdited(const TubeCAD::UI::BendInlineEditRequest& req);
    void onLocateViolation(int violationIndex);
    void onExportBendCsv();
    void updateFoldSimFrame();

    QPointer<MainWindow> m_mw;
    QPointer<VTKViewerWidget> m_vtk;
    QPointer<FusionShellController> m_shell;
    QPointer<SheetMetalController> m_sheetCtrl;
    QPointer<QUndoStack> m_undoStack;
    QPointer<TubeCAD::UI::EngineeringStatusBarV2> m_statusBar;

    QPointer<QDockWidget> m_triViewDock;
    QPointer<TubeCAD::UI::SheetMetalTriViewDrawer> m_drawer;
    QPointer<TubeCAD::UI::SheetMetalFoldSimBar> m_foldBar;
    QPointer<TubeCAD::UI::PressBrakeDfmHudCard> m_dfmHud;

    double m_foldProgressPct = 65.0;
    int m_punchType = 0; // 0 = Gooseneck, 1 = Straight
    int m_selectedBendId = -1;
    bool m_darkTheme = false;
};

} // namespace TubeCAD::AppShell
