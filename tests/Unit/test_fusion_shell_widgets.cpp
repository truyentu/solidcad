// tests/Unit/test_fusion_shell_widgets.cpp
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>

#include "Shell/FusionSvgRenderer.h"

#include <QApplication>
#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QSizePolicy>
#include <QSlider>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUndoCommand>
#include <QWidget>

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD::App;
using namespace TubeCAD::UI;

bool approxEqual(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

class StubInteractiveTool : public IInteractiveTool {
public:
    explicit StubInteractiveTool(CommandDescriptor desc) : m_desc(std::move(desc)) {}
    CommandDescriptor descriptor() const override { return m_desc; }
    PropertySchema propertySchema() const override { return {}; }
    void onActivate(ToolContext&) override {}
    void onEntityPicked(const PickHit&) override {}
    void onPropertyChanged(const QString&, const PropertyValue&) override {}
    ValidationSummary validate() const override { return ValidationSummary::ok(); }
    bool isReadyToPreview() const override { return true; }
    std::unique_ptr<QUndoCommand> commit() override { return std::make_unique<QUndoCommand>(m_desc.label); }
    void onCancel() override {}

private:
    CommandDescriptor m_desc;
};

int countNonTransparentPixels(const QPixmap& pm) {
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    int painted = 0;
    for (int y = 0; y < img.height(); ++y) {
        const auto* scan = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(scan[x]) > 0) ++painted;
        }
    }
    return painted;
}

void testThemesAndIcons(QApplication& app) {
    ThemeManager tm;
    assert(tm.currentTheme() == FusionTheme::PhotoBoothLight);

    const QString lightQss = tm.stylesheetFor(FusionTheme::PhotoBoothLight);
    const QString darkQss = tm.stylesheetFor(FusionTheme::DarkSky);
    assert(lightQss.size() > 500 && lightQss.contains(QStringLiteral("#2D2D2D")));
    assert(darkQss.size() > 500 && darkQss.contains(QStringLiteral("#191E26")));
    assert(lightQss.contains(QStringLiteral("#FloatingCommandCardTitle")) && lightQss.contains(QStringLiteral("#0F172A")));
    assert(darkQss.contains(QStringLiteral("#FloatingCommandCardTitle")) && darkQss.contains(QStringLiteral("#F8FAFC")));
    assert(darkQss.contains(QStringLiteral("#262D37")) && darkQss.contains(QStringLiteral("bannerSeverity=\"info\"")));
    assert(lightQss.contains(QStringLiteral("segmentedToggle=\"true\"")) && lightQss.contains(QStringLiteral("#F8FAFC")));
    assert(darkQss.contains(QStringLiteral("segmentedToggle=\"true\"")) && darkQss.contains(QStringLiteral("#2B323C")));
    assert(lightQss != darkQss);

    QWidget root;
    std::vector<FusionTheme> observed;
    QObject::connect(&tm, &ThemeManager::themeChanged, [&](FusionTheme t) { observed.push_back(t); });

    assert(!tm.applyTheme(nullptr, FusionTheme::DarkSky));
    assert(tm.applyTheme(&root, FusionTheme::PhotoBoothLight) && observed.empty() && root.styleSheet().size() > 500);

    tm.toggleTheme(&root);
    assert(tm.currentTheme() == FusionTheme::DarkSky && observed.size() == 1 && observed[0] == FusionTheme::DarkSky);
    tm.toggleTheme(&root);
    assert(tm.currentTheme() == FusionTheme::PhotoBoothLight && observed.size() == 2 && observed[1] == FusionTheme::PhotoBoothLight);

    assert(tm.applyThemeToApp(&app, FusionTheme::DarkSky) && tm.currentTheme() == FusionTheme::DarkSky);
    assert(tm.applyThemeToApp(&app, FusionTheme::PhotoBoothLight));
    app.setStyleSheet(QString());

    const QStringList expectedIcons = {
        QStringLiteral("import_stl"), QStringLiteral("import_step"), QStringLiteral("crop_box"),
        QStringLiteral("align_321"), QStringLiteral("fit_plane"), QStringLiteral("fit_cylinder"),
        QStringLiteral("live_slice"), QStringLiteral("sketch_new"), QStringLiteral("sketch_finish"),
        QStringLiteral("extrude"), QStringLiteral("cut_extrude"), QStringLiteral("revolve"),
        QStringLiteral("fillet"), QStringLiteral("chamfer"), QStringLiteral("tube_route"),
        QStringLiteral("tube_notch"), QStringLiteral("measure"), QStringLiteral("export_pack"),
        QStringLiteral("theme_toggle")
    };
    assert(ThemeManager::availableFusionIconNames().size() == 19);
    for (const QString& iconName : expectedIcons) {
        const QIcon icon = ThemeManager::fusionIcon(iconName, 24);
        assert(!icon.isNull());
        const QPixmap pm = icon.pixmap(24, 24);
        assert(!pm.isNull() && pm.size() == QSize(24, 24) && countNonTransparentPixels(pm) > 12);
    }

    // Validate full QRC path and fallback icon behavior.
    const QPixmap byQrc = ThemeManager::fusionIcon(QStringLiteral(":/icons/fusion/extrude.svg"), 24).pixmap(24, 24);
    assert(!byQrc.isNull() && byQrc.size() == QSize(24, 24));
    const QPixmap fallback = ThemeManager::fusionIcon(QStringLiteral("unknown_custom_icon"), 24).pixmap(24, 24);
    assert(!fallback.isNull() && fallback.size() == QSize(24, 24));
}

void testWorkflowRibbonBar() {
    CommandRegistry registry;
    auto reg = [&](const char* id, const char* label, WorkflowTab tab, const char* grp, const char* icon, bool sketch = false) {
        CommandDescriptor d;
        d.id = QString::fromLatin1(id);
        d.label = QString::fromLatin1(label);
        d.tab = tab;
        d.ribbonGroup = QString::fromLatin1(grp);
        d.iconPath = QString::fromLatin1(icon);
        d.requiresSketchMode = sketch;
        assert(registry.registerTool(d, [d]() { return std::make_unique<StubInteractiveTool>(d); }));
    };

    reg("scan.import_stl", "Import STL", WorkflowTab::ScanPrep, "Import", "import_stl");
    reg("datum.fit_plane", "Fit Plane", WorkflowTab::DatumSTL, "Fit", "fit_plane");
    reg("solid.extrude", "Extrude", WorkflowTab::Solid3D, "Create", "extrude");
    reg("tube.route", "Route Tube", WorkflowTab::TubeFrame, "Route", "tube_route");
    reg("inspect.export", "Export Pack", WorkflowTab::InspectExport, "Export", "export_pack");
    reg("sketch.line", "Line", WorkflowTab::Sketch2D, "Draw", "sketch_new", true);

    InteractionCoordinator coordinator(registry);
    WorkflowRibbonBar ribbon;
    ribbon.populateFromRegistry(registry);
    ribbon.addTabAction(WorkflowTab::Solid3D, QStringLiteral("Modify"), QStringLiteral("solid.fillet"),
        QStringLiteral("Fillet"), QStringLiteral("fillet"), QStringLiteral("Fillet edges"), false);
    ribbon.bindCoordinator(&coordinator);
    ribbon.show();

    assert(ribbon.objectName() == QStringLiteral("WorkflowRibbonBar"));
    assert(ribbon.tabButton(WorkflowTab::ScanPrep)->text() == QStringLiteral("1. Scan && Prep"));
    assert(ribbon.tabButton(WorkflowTab::InspectExport)->text() == QStringLiteral("5. Inspect && Export"));
    assert(ribbon.totalActionCount() == 7);
    assert(ribbon.actionCountForTab(WorkflowTab::Solid3D) == 2);
    assert(!ribbon.isSketchTabVisible());
    assert(ribbon.finishSketchButton()->isHidden());

    QString lastCmd;
    bool rebuildOnTrigger = false;
    QObject::connect(&ribbon, &WorkflowRibbonBar::commandTriggered, [&](const QString& id) {
        lastCmd = id;
        if (rebuildOnTrigger) ribbon.populateFromRegistry(registry);
    });

    ribbon.actionButton(QStringLiteral("solid.extrude"))->click();
    assert(lastCmd == QStringLiteral("solid.extrude"));

    // Sketch mode via InteractionCoordinator reveals contextual green [SKETCH 2D] tab & Finish Sketch.
    ribbon.setActiveTab(WorkflowTab::TubeFrame);
    assert(ribbon.activeTab() == WorkflowTab::TubeFrame);

    coordinator.enterSketchMode();
    assert(ribbon.isSketchModeActive() && ribbon.isSketchTabVisible());
    assert(!ribbon.finishSketchButton()->isHidden() && ribbon.activeTab() == WorkflowTab::Sketch2D);

    int finishClicks = 0;
    QObject::connect(&ribbon, &WorkflowRibbonBar::finishSketchRequested, [&]() { ++finishClicks; });
    ribbon.finishSketchButton()->click();
    assert(finishClicks == 1);

    coordinator.exitSketchMode();
    assert(!ribbon.isSketchModeActive() && !ribbon.isSketchTabVisible());
    assert(ribbon.finishSketchButton()->isHidden() && ribbon.activeTab() == WorkflowTab::TubeFrame);

    // Workspace switch & Theme toggle signals.
    WorkspaceMode emittedWorkspace = WorkspaceMode::Design;
    int themeClicks = 0;
    QObject::connect(&ribbon, &WorkflowRibbonBar::workspaceModeChanged, [&](WorkspaceMode m) { emittedWorkspace = m; });
    QObject::connect(&ribbon, &WorkflowRibbonBar::themeToggleRequested, [&]() { ++themeClicks; });
    ribbon.workspaceButton(WorkspaceMode::FabricateCAM)->click();
    assert(emittedWorkspace == WorkspaceMode::FabricateCAM && ribbon.workspaceMode() == WorkspaceMode::FabricateCAM);
    ribbon.themeToggleButton()->click();
    assert(themeClicks == 1);

    // Synchronous rebuild inside commandTriggered slot must not UAF.
    rebuildOnTrigger = true;
    ribbon.actionButton(QStringLiteral("solid.fillet"))->click();
    assert(lastCmd == QStringLiteral("solid.fillet") && ribbon.totalActionCount() == 6);
    QApplication::processEvents();
}

void testSceneBrowserPanel() {
    SceneBrowserPanel browser;
    assert(browser.objectName() == QStringLiteral("SceneBrowserPanel"));
    assert(browser.categoryCount() == 5);
    assert(browser.treeWidget()->topLevelItemCount() == 5);
    assert(browser.categoryRoot(SceneBrowserPanel::Category::Scans)->text(0) == QStringLiteral("Scans"));
    assert(browser.categoryRoot(SceneBrowserPanel::Category::RollCageTubes)->text(0) == QStringLiteral("Roll Cage Tubes"));

    int visSignals = 0;
    int lockSignals = 0;
    QString lastVisId, lastLockId, lastSelectedId;
    bool lastVisState = true;
    bool lastLockState = false;

    QObject::connect(&browser, &SceneBrowserPanel::itemVisibilityToggled, [&](const QString& id, bool v) {
        ++visSignals; lastVisId = id; lastVisState = v;
    });
    QObject::connect(&browser, &SceneBrowserPanel::itemLockToggled, [&](const QString& id, bool l) {
        ++lockSignals; lastLockId = id; lastLockState = l;
    });
    QObject::connect(&browser, &SceneBrowserPanel::itemSelected, [&](const QString& id) {
        lastSelectedId = id;
    });

    browser.addItem(SceneBrowserPanel::Category::Scans, QStringLiteral("scan_chassis"), QStringLiteral("Chassis.stl"), true, false);
    browser.addItem(SceneBrowserPanel::Category::RollCageTubes, QStringLiteral("tube_main"), QStringLiteral("Main Hoop"), true, false);
    assert(visSignals == 0 && lockSignals == 0);
    assert(browser.itemCount(SceneBrowserPanel::Category::Scans) == 1);
    assert(browser.itemCount(SceneBrowserPanel::Category::RollCageTubes) == 1);

    QTreeWidgetItem* scanItem = browser.findItem(QStringLiteral("scan_chassis"));
    assert(scanItem != nullptr);
    scanItem->setCheckState(1, Qt::Unchecked);
    assert(visSignals == 1 && lastVisId == QStringLiteral("scan_chassis") && !lastVisState);

    scanItem->setCheckState(2, Qt::Checked);
    assert(lockSignals == 1 && lastLockId == QStringLiteral("scan_chassis") && lastLockState);

    browser.treeWidget()->setCurrentItem(scanItem);
    assert(lastSelectedId == QStringLiteral("scan_chassis"));

    browser.setDfmStatusText(QStringLiteral("DFM: Min Clamp Warning"), DiagnosticSeverity::Warning);
    assert(browser.dfmStatusText() == QStringLiteral("DFM: Min Clamp Warning"));

    browser.clearCategory(SceneBrowserPanel::Category::Scans);
    assert(browser.itemCount(SceneBrowserPanel::Category::Scans) == 0);
    assert(browser.findItem(QStringLiteral("scan_chassis")) == nullptr);

    // Regression: re-entrant removeItem() inside itemVisibilityToggled and clearCategory() inside itemSelected.
    browser.addItem(SceneBrowserPanel::Category::Scans, QStringLiteral("reent_vis"), QStringLiteral("VisScan"), true, false);
    browser.addItem(SceneBrowserPanel::Category::Sketches, QStringLiteral("reent_sel"), QStringLiteral("SelSketch"), true, false);
    QObject::connect(&browser, &SceneBrowserPanel::itemVisibilityToggled, [&](const QString& id, bool) {
        if (id == QStringLiteral("reent_vis")) browser.removeItem(id);
    });
    QObject::connect(&browser, &SceneBrowserPanel::itemSelected, [&](const QString& id) {
        if (id == QStringLiteral("reent_sel")) browser.clearCategory(SceneBrowserPanel::Category::Sketches);
    });
    QTreeWidgetItem* visItem = browser.findItem(QStringLiteral("reent_vis"));
    assert(visItem != nullptr);
    visItem->setCheckState(1, Qt::Unchecked);
    assert(browser.findItem(QStringLiteral("reent_vis")) == nullptr);

    QTreeWidgetItem* selItem = browser.findItem(QStringLiteral("reent_sel"));
    assert(selItem != nullptr);
    browser.treeWidget()->setCurrentItem(selItem);
    assert(browser.itemCount(SceneBrowserPanel::Category::Sketches) == 0);
    QApplication::processEvents();
}

void testViewportHudOverlay() {
    QWidget viewport;
    viewport.resize(1280, 720);

    ViewportHudOverlay hud(&viewport);
    assert(hud.objectName() == QStringLiteral("ViewportHudOverlay"));
    assert(approxEqual(hud.stlOpacity(), 1.0));

    double lastOpacity = -1.0;
    bool lockState = false, cropState = false, sliceState = false, clipState = false;
    int measureCount = 0;

    QObject::connect(&hud, &ViewportHudOverlay::stlOpacityChanged, [&](double v) { lastOpacity = v; });
    QObject::connect(&hud, &ViewportHudOverlay::stlLockToggled, [&](bool v) { lockState = v; });
    QObject::connect(&hud, &ViewportHudOverlay::cropBoxToggled, [&](bool v) { cropState = v; });
    QObject::connect(&hud, &ViewportHudOverlay::liveSliceToggled, [&](bool v) { sliceState = v; });
    QObject::connect(&hud, &ViewportHudOverlay::autoClipToggled, [&](bool v) { clipState = v; });
    QObject::connect(&hud, &ViewportHudOverlay::measureClicked, [&]() { ++measureCount; });

    hud.opacitySlider()->setValue(45);
    assert(approxEqual(lastOpacity, 0.45) && approxEqual(hud.stlOpacity(), 0.45));
    assert(hud.opacityReadoutLabel()->text() == QStringLiteral("45%"));

    hud.setStlOpacity(1.5);
    assert(approxEqual(hud.stlOpacity(), 1.0));
    hud.setStlOpacity(-0.2);
    assert(approxEqual(hud.stlOpacity(), 0.0));
    hud.setStlOpacity(0.6);
    hud.setStlOpacity(std::numeric_limits<double>::quiet_NaN());
    hud.setStlOpacity(std::numeric_limits<double>::infinity());
    assert(std::isfinite(hud.stlOpacity()) && approxEqual(hud.stlOpacity(), 0.6));

    hud.lockStlButton()->click();
    hud.cropBoxButton()->click();
    hud.liveSliceButton()->click();
    hud.autoClipButton()->click();
    hud.measureButton()->click();

    assert(lockState && hud.isStlLocked());
    assert(cropState && hud.isCropBoxEnabled());
    assert(sliceState && hud.isLiveSliceEnabled());
    assert(clipState && hud.isAutoClipEnabled());
    assert(measureCount == 1);

    const QRect bounds(0, 0, 1280, 720);
    hud.repositionInParent(bounds);
    assert(bounds.contains(hud.geometry()));
    assert(hud.y() == 10);
    const int expectedCenterX = (1280 - hud.width()) / 2;
    assert(std::abs(hud.x() - expectedCenterX) <= 1);

    const QRect tightBounds(20, 30, 120, 40);
    hud.repositionInParent(tightBounds);
    assert(hud.x() >= tightBounds.left() && hud.y() >= tightBounds.top());
}

void testParametricTimelineBar() {
    ParametricTimelineBar bar;
    assert(bar.objectName() == QStringLiteral("ParametricTimelineBar"));
    assert(bar.nodeCount() == 0);

    bar.addNode(QStringLiteral("n1"), QStringLiteral("Align 3-2-1"), QStringLiteral("align_321"), false);
    bar.addNode(QStringLiteral("n2"), QStringLiteral("Extrude Bracket"), QStringLiteral("extrude"), false);
    bar.addNode(QStringLiteral("n3"), QStringLiteral("Quick Notch"), QStringLiteral("tube_notch"), true);
    assert(bar.nodeCount() == 3);

    QToolButton* n2Btn = bar.nodeButton(QStringLiteral("n2"));
    QToolButton* n3Btn = bar.nodeButton(QStringLiteral("n3"));
    assert(n2Btn != nullptr && n2Btn->size() == QSize(28, 28));
    assert(n3Btn != nullptr && n3Btn->property("hasWarning").toBool());

    bar.setPromptText(QStringLiteral("Select target tube to notch"));
    bar.setPolygonStatus(QStringLiteral("248,120 tris"));
    bar.setModeBadge(QStringLiteral("SKETCH 2D"), true);
    assert(bar.promptText() == QStringLiteral("Select target tube to notch"));
    assert(bar.polygonStatus() == QStringLiteral("248,120 tris"));
    assert(bar.modeBadge() == QStringLiteral("SKETCH 2D"));

    // Synchronous clearNodes() inside nodeActivated slot must not UAF!
    QString activatedId;
    QObject::connect(&bar, &ParametricTimelineBar::nodeActivated, [&](const QString& id) {
        activatedId = id;
        bar.clearNodes();
    });
    n2Btn->click();
    assert(activatedId == QStringLiteral("n2") && bar.nodeCount() == 0);
    QApplication::processEvents();
}

void testSvgRendererEdgeCasesAndMainWindowChrome() {
    using TubeCAD::UI::Detail::renderSvgBytesToImage;

    // Malformed XML & empty input must safely return null images.
    assert(renderSvgBytesToImage(QByteArray(), 48).isNull());
    assert(renderSvgBytesToImage(QByteArray("<svg><rect"), 48).isNull());
    assert(renderSvgBytesToImage(QByteArray("<svg viewBox=\"0 0 24 24\"/>"), 48).isNull());

    // Degenerate viewBox falls back to 24x24 without division-by-zero / Inf scaling.
    const QByteArray degenVb(
        "<svg viewBox=\"0 0 1e-320 1e-320\"><rect x=\"4\" y=\"4\" width=\"16\" height=\"16\" fill=\"#0696D7\"/></svg>");
    const QImage degenImg = renderSvgBytesToImage(degenVb, 48);
    assert(!degenImg.isNull() && countNonTransparentPixels(QPixmap::fromImage(degenImg)) > 100);

    // Odd 3-element stroke-dasharray must duplicate cleanly per SVG spec without Qt warning/crash.
    const QByteArray oddDash(
        "<svg viewBox=\"0 0 24 24\"><line x1=\"2\" y1=\"12\" x2=\"22\" y2=\"12\" "
        "stroke=\"#0696D7\" stroke-width=\"2\" stroke-dasharray=\"3 1 2\"/></svg>");
    const QImage oddImg = renderSvgBytesToImage(oddDash, 48);
    assert(!oddImg.isNull() && countNonTransparentPixels(QPixmap::fromImage(oddImg)) > 10);

    // Nested <svg> must not compound root scaling transform.
    const QByteArray nestedSvg(
        "<svg viewBox=\"0 0 24 24\"><svg viewBox=\"0 0 24 24\">"
        "<rect x=\"4\" y=\"4\" width=\"16\" height=\"16\" fill=\"#38AB49\"/></svg></svg>");
    const QImage nestedImg = renderSvgBytesToImage(nestedSvg, 48);
    assert(!nestedImg.isNull() && countNonTransparentPixels(QPixmap::fromImage(nestedImg)) > 100);

    // Full-width top Ribbon + bottom Timeline QToolBar chrome above/below Left Dock on 1366x728.
    QMainWindow mw;
    mw.resize(1366, 728);
    auto* ribbon = new WorkflowRibbonBar(&mw);
    ribbon->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* topBar = new QToolBar(QStringLiteral("FusionTopRibbonBar"), &mw);
    topBar->setMovable(false);
    topBar->setFloatable(false);
    if (QLayout* lay = topBar->layout()) { lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0); }
    topBar->addWidget(ribbon);
    mw.addToolBar(Qt::TopToolBarArea, topBar);

    auto* timeline = new ParametricTimelineBar(&mw);
    timeline->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* botBar = new QToolBar(QStringLiteral("FusionBottomTimelineBar"), &mw);
    botBar->setMovable(false);
    botBar->setFloatable(false);
    if (QLayout* lay = botBar->layout()) { lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0); }
    botBar->addWidget(timeline);
    mw.addToolBar(Qt::BottomToolBarArea, botBar);

    auto* dock = new QDockWidget(QStringLiteral("Scene Browser"), &mw);
    dock->setWidget(new SceneBrowserPanel(dock));
    mw.addDockWidget(Qt::LeftDockWidgetArea, dock);
    mw.setCentralWidget(new QWidget(&mw));
    mw.show();
    QApplication::processEvents();

    assert(ribbon->width() >= mw.width() - 4);
    assert(dock->geometry().top() >= topBar->geometry().bottom());
    assert(timeline->width() >= mw.width() - 4);
    assert(botBar->geometry().bottom() <= mw.height());
}

} // namespace

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QApplication app(argc, argv);

    testThemesAndIcons(app);
    testWorkflowRibbonBar();
    testSceneBrowserPanel();
    testViewportHudOverlay();
    testParametricTimelineBar();
    testSvgRendererEdgeCasesAndMainWindowChrome();

    std::cout << "test_fusion_shell_widgets OK" << std::endl;
    return 0;
}
