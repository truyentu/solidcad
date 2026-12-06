// tests/Unit/test_desktop_ui_v2_shell.cpp
// Headless TDD verification suite for Desktop UI Shell v2.1 (UI2-T1..UI2-T6).

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidget>

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testHeaderIconsQssAndFinder()
{
    using namespace TubeCAD::UI;

    // All 11 new v2.1 vector icons load cleanly while legacy availableFusionIconNames() stays 19
    expect(ThemeManager::availableFusionIconNames().size() == 19,
           "Legacy availableFusionIconNames count must remain 19");
    const QStringList v2Icons = {
        QStringLiteral("menu_hamburger"), QStringLiteral("search"), QStringLiteral("filter"),
        QStringLiteral("eye_on"), QStringLiteral("eye_off"), QStringLiteral("lock_on"),
        QStringLiteral("lock_off"), QStringLiteral("chevron_down"), QStringLiteral("copilot_spark"),
        QStringLiteral("display_style"), QStringLiteral("rebuild")
    };
    for (const QString& iconName : v2Icons) {
        const QIcon ico = ThemeManager::fusionIcon(iconName, 16);
        expect(!ico.pixmap(16, 16).isNull(), qPrintable(QStringLiteral("Icon loads: %1").arg(iconName)));
    }

    ThemeManager themeMgr;
    const QString lightQss = themeMgr.stylesheetFor(FusionTheme::PhotoBoothLight);
    const QString darkQss = themeMgr.stylesheetFor(FusionTheme::DarkSky);
    for (const QString& token : {QStringLiteral("#ModernHeaderBar"), QStringLiteral("#CommandManagerBarV2"),
                                 QStringLiteral("#DualZoneSidebarPanel"), QStringLiteral("#HeadsUpViewPillV2"),
                                 QStringLiteral("#ScanLensPopover"), QStringLiteral("#EngineeringStatusBarV2"),
                                 QStringLiteral("QComboBox::down-arrow")}) {
        expect(lightQss.contains(token), qPrintable(QStringLiteral("Light QSS contains %1").arg(token)));
        expect(darkQss.contains(token), qPrintable(QStringLiteral("Dark QSS contains %1").arg(token)));
    }

    ModernHeaderBar header;
    expect(header.height() == 34 || header.minimumHeight() == 34, "Header bar fixed height is 34px");
    header.setDocumentTitle(QStringLiteral("Bracket_A.tcproj"), true);
    expect(header.documentTitle() == QStringLiteral("Bracket_A.tcproj") && header.isDocumentDirty(),
           "Header tracks document title and dirty flag");
    expect(!header.isSketchContextVisible(), "Header sketch pill hidden outside sketch");
    header.setSketchContext(true, QStringLiteral("Sketch1"), QStringLiteral("Front Plane"));
    expect(header.isSketchContextVisible(), "Header sketch pill visible inside sketch");

    CommandFinderPopup finder;
    finder.setCommands({
        {QStringLiteral("part.extrude"), QStringLiteral("Extruded Boss"), QStringLiteral("Features"),
         QStringLiteral("extrude"), QStringLiteral("E"), QStringLiteral("boss pad")},
        {QStringLiteral("part.fillet"), QStringLiteral("Fillet 3D Edges"), QStringLiteral("Features"),
         QStringLiteral("fillet"), QStringLiteral("F"), QStringLiteral("round edge")}
    });
    finder.setFilterText(QStringLiteral("fillet"));
    expect(finder.visibleMatchCount() == 1, "CommandFinder filters to matching command");
    expect(finder.selectedCommandId() == QStringLiteral("part.fillet"), "CommandFinder selects top match");
}

void testCommandManagerBottomTabsAndSketchHero()
{
    using namespace TubeCAD::UI;

    CommandManagerBarV2 bar;
    bar.resize(1280, 110);
    bar.setCommandSpecs({
        {ModernDomainTab::Features, QStringLiteral("Boss / Base"), RibbonItemTier::Hero,
         QStringLiteral("part.extrude"), QStringLiteral("Extruded\nBoss"), QStringLiteral("extrude"),
         QStringLiteral("Extrude"), false, {}},
        {ModernDomainTab::Features, QStringLiteral("Modify"), RibbonItemTier::SplitHero,
         QStringLiteral("part.fillet"), QStringLiteral("Fillet"), QStringLiteral("fillet"),
         QStringLiteral("Fillet"), false, {
             {QStringLiteral("part.fillet"), QStringLiteral("Fillet 3D"), QStringLiteral("fillet"), QString()},
             {QStringLiteral("part.chamfer"), QStringLiteral("Chamfer 3D"), QStringLiteral("chamfer"), QString()}
         }},
        {ModernDomainTab::Sketch, QStringLiteral("Sketch"), RibbonItemTier::Hero,
         QStringLiteral("sketch.exit_or_new"), QStringLiteral("New\nSketch"), QStringLiteral("sketch_new"),
         QStringLiteral("Sketch"), false, {}},
        {ModernDomainTab::Sketch, QStringLiteral("Entities"), RibbonItemTier::SketchGrid,
         QStringLiteral("sketch.line"), QStringLiteral("Line"), QStringLiteral("sk_line"),
         QStringLiteral("Line"), true, {}},
        {ModernDomainTab::TubeWeldments, QStringLiteral("Tube"), RibbonItemTier::Hero,
         QStringLiteral("tube.bent_tube"), QStringLiteral("Bent\nTube"), QStringLiteral("tube_route"),
         QStringLiteral("Bent Tube"), false, {}}
    });
    bar.show();
    QApplication::processEvents();

    QPushButton* tabFeatures = bar.domainTabButton(ModernDomainTab::Features);
    QPushButton* tabTube = bar.domainTabButton(ModernDomainTab::TubeWeldments);
    QToolButton* extrudeBtn = bar.actionButton(QStringLiteral("part.extrude"));
    expect(tabFeatures != nullptr && tabTube != nullptr && extrudeBtn != nullptr,
           "CommandManager builds domain tabs and hero buttons");
    expect(tabFeatures->mapTo(&bar, QPoint(0, 0)).y() > extrudeBtn->mapTo(&bar, QPoint(0, 0)).y(),
           "Bottom Domain Tabs sit BELOW command strip buttons");

    // Simulate UIA toggle on bottom domain tab
    int tabChangedCount = 0;
    QObject::connect(&bar, &CommandManagerBarV2::domainTabChanged, [&](ModernDomainTab) { ++tabChangedCount; });
    tabTube->setChecked(true);
    expect(bar.activeDomainTab() == ModernDomainTab::TubeWeldments && tabChangedCount == 1,
           "Domain tab switches reliably on QAbstractButton::toggled (mouse + UIA)");

    // Locate & flash switches tab cleanly
    expect(bar.locateAndFlashCommand(QStringLiteral("part.fillet")), "locateAndFlashCommand finds command");
    expect(bar.activeDomainTab() == ModernDomainTab::Features, "locateAndFlashCommand switches to owner tab");

    // Sketch mode swaps Hero #1 New Sketch <-> Exit Sketch
    bar.setSketchModeActive(true);
    QToolButton* sketchHero = bar.actionButton(QStringLiteral("sketch.exit_or_new"));
    expect(bar.activeDomainTab() == ModernDomainTab::Sketch, "Entering Sketch auto-switches to Sketch tab");
    expect(sketchHero && sketchHero->text().contains(QStringLiteral("Exit")),
           "Sketch Hero #1 switches to Exit Sketch when sketch active");
    int finishCount = 0;
    QObject::connect(&bar, &CommandManagerBarV2::finishSketchRequested, [&]() { ++finishCount; });
    sketchHero->click();
    expect(finishCount == 1, "Clicking Exit Sketch emits finishSketchRequested");
}

void testDualZoneSidebar()
{
    using namespace TubeCAD::UI;

    DualZoneSidebarPanel sidebar;
    sidebar.setOriginDatums({
        {QStringLiteral("origin"), QStringLiteral("Origin"), QStringLiteral("align_321"), QString(), QStringLiteral("datum"), false, false, false, {}},
        {QStringLiteral("datum_xy"), QStringLiteral("Front Plane (XY)"), QStringLiteral("construct_plane"), QString(), QStringLiteral("datum"), false, false, false, {}}
    });
    expect(!sidebar.isOriginFolderExpanded(), "Origin & Base Planes folder starts collapsed by default");

    SidebarHistoryEntry feat;
    feat.id = QStringLiteral("feature_1");
    feat.label = QStringLiteral("Boss-Extrude1");
    feat.iconName = QStringLiteral("extrude");
    feat.kindTag = QStringLiteral("feature");
    feat.children.push_back({QStringLiteral("sketch_1"), QStringLiteral("Sketch1"), QStringLiteral("sketch_new"),
                             QStringLiteral("Full"), QStringLiteral("sketch"), false, false, false, {}});

    SidebarHistoryEntry errFeat;
    errFeat.id = QStringLiteral("feature_2");
    errFeat.label = QStringLiteral("Fillet1");
    errFeat.iconName = QStringLiteral("fillet");
    errFeat.kindTag = QStringLiteral("feature");
    errFeat.hasError = true;

    sidebar.setHistoryEntries({feat, errFeat});
    sidebar.setRollbackPosition(-1, 2);
    expect(sidebar.visibleHistoryCount() == 2, "Two top-level history features present");

    sidebar.setFilterText(QStringLiteral(":error"));
    expect(sidebar.visibleHistoryCount() == 1, ":error filter isolates failing feature");
    sidebar.setFilterText(QStringLiteral(":sketch"));
    expect(sidebar.visibleHistoryCount() == 1, ":sketch filter keeps parent of nested sketch visible");
    sidebar.setFilterText(QString());
    expect(sidebar.visibleHistoryCount() == 2, "Clearing filter restores all features");

    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::Scans, QStringLiteral("stl_scan"),
                         QStringLiteral("Frame.stl"), QStringLiteral("250k"), true, false);
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::SolidBodies, QStringLiteral("body_1"),
                         QStringLiteral("Bracket Body"), QStringLiteral("124g"), true, false);
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::TubeCutList, QStringLiteral("tubeframe_1"),
                         QStringLiteral("Main Hoop Ø42"), QStringLiteral("1120mm"), true, false);
    expect(sidebar.entityCount(DualZoneSidebarPanel::EntityFolder::Scans) == 1 &&
           sidebar.entityCount(DualZoneSidebarPanel::EntityFolder::SolidBodies) == 1 &&
           sidebar.entityCount(DualZoneSidebarPanel::EntityFolder::TubeCutList) == 1,
           "All 3 bottom accordion folders populate cleanly");

    sidebar.setDfmStatus(QStringLiteral("DFM: 0 issues"), TubeCAD::App::DiagnosticSeverity::Info);
    expect(sidebar.dfmStatusText() == QStringLiteral("DFM: 0 issues"), "DFM pill updates cleanly");
}

void testCompactFloatingCommandCard()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::UI;

    QWidget host;
    host.resize(1100, 640);
    FloatingCommandCard card(&host);
    card.setModernCompactMode(true);
    expect(card.isModernCompactMode(), "Compact mode flag set");
    expect(card.maximumWidth() <= 252, "Compact FloatingCommandCard max width <= 252px");

    // 1. Gusset schema: checkbox & escape + progressive disclosure
    CommandDescriptor gusDesc;
    gusDesc.id = QStringLiteral("tube.corner_gusset");
    gusDesc.label = QStringLiteral("Corner Gusset");
    PropertySchema gusSchema;
    gusSchema.addField(CheckboxField{QStringLiteral("addTabAndSlot"), QStringLiteral("Tab & Slot (Tube A)"), false});
    gusSchema.addField(NumericExprField{QStringLiteral("tabWidthMm"), QStringLiteral("Tab Width"), QStringLiteral("mm"), 6.0, 100.0, 2.0, 14.0});
    gusSchema.addField(NumericExprField{QStringLiteral("tabClearanceMm"), QStringLiteral("Tab Clearance"), QStringLiteral("mm"), 0.0, 0.5, 0.05, 0.15});
    gusSchema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Gusset"), DiagnosticSeverity::Error, QStringLiteral("Need 2 tubes")});
    card.bindSchema(gusDesc, gusSchema);
    card.show();

    auto* tabCheck = qobject_cast<QCheckBox*>(card.fieldWidget(QStringLiteral("addTabAndSlot")));
    expect(tabCheck && tabCheck->text() == QStringLiteral("Tab && Slot (Tube A)"),
           "Checkbox escapes literal '&' to '&&' to avoid Qt mnemonic underline bug");
    expect(card.fieldRow(QStringLiteral("tabWidthMm"))->isHidden(),
           "Progressive disclosure hides Tab Width when Tab & Slot is unchecked");
    tabCheck->setChecked(true);
    expect(!card.fieldRow(QStringLiteral("tabWidthMm"))->isHidden(),
           "Checking Tab & Slot reveals Tab Width row");

    // Friendly validation strips [ERR_...] prefix and suppresses duplicate live metric banner
    card.setValidationSummary(ValidationSummary::error(QStringLiteral("ERR_NO_BODY"), QStringLiteral("[NO_BODY] Add a 3D solid body first.")));
    auto* valLbl = card.findChild<QLabel*>(QStringLiteral("FloatingCommandCardValidation"));
    expect(valLbl && !valLbl->text().contains(QStringLiteral("[NO_BODY]")) && !valLbl->text().contains(QStringLiteral("[ERR_NO_BODY]")),
           "Compact validation strips machine error code prefixes");
    expect(!card.isCommitEnabled(), "Commit disabled when validation fails");

    // Collapse hides scroll area & emits signal
    int collapseSignals = 0;
    QObject::connect(&card, &FloatingCommandCard::collapsedChanged, [&](bool) { ++collapseSignals; });
    card.setCollapsed(true);
    expect(card.isCollapsed() && collapseSignals == 1, "Collapse toggles state and emits signal");
    card.setCollapsed(false);

    // 2. Fillet schema: contextual Selection Intent visible on B-Rep edges + Selection Chips
    CommandDescriptor filDesc;
    filDesc.id = QStringLiteral("part.fillet");
    filDesc.label = QStringLiteral("Fillet");
    PropertySchema filSchema;
    filSchema.addField(PickSlotField{QStringLiteral("edges"), QStringLiteral("Click 3D Solid Edges"), 1u << 7, 1, 32, false});
    card.bindSchema(filDesc, filSchema);
    expect(card.isSelectionIntentVisible(), "Selection Intent visible on B-Rep Edge pick slot");

    int removedChip = -1;
    QObject::connect(&card, &FloatingCommandCard::selectionChipRemoved, [&](int, int idx) { removedChip = idx; });
    card.setSelectionChips(0, {QStringLiteral("Edge #1"), QStringLiteral("Edge #2")});
    auto* chip1 = card.findChild<QToolButton*>(QStringLiteral("selectionChip_0_1"));
    expect(chip1 != nullptr, "Selection chip created for picked edge");
    if (chip1) chip1->click();
    expect(removedChip == 1, "Clicking selection chip emits selectionChipRemoved");

    // 3. Scan schema: contextual Selection Intent MUST stay hidden on ScanMesh pick slots
    CommandDescriptor scanDesc;
    scanDesc.id = QStringLiteral("datum.fit_plane");
    scanDesc.label = QStringLiteral("Fit Plane");
    PropertySchema scanSchema;
    scanSchema.addField(PickSlotField{QStringLiteral("pick_region"), QStringLiteral("Click Surface"), 1u << 13, 1, 12, false});
    card.bindSchema(scanDesc, scanSchema);
    expect(!card.isSelectionIntentVisible(), "Selection Intent hidden on ScanMesh pick slot");
}

void testHeadsUpPillTriadGizmoAndStatusBar()
{
    using namespace TubeCAD::UI;

    QWidget viewport;
    viewport.resize(1020, 620);

    HeadsUpViewPillV2 pill(&viewport);
    pill.repositionInParent(viewport.rect());
    expect(pill.iconButtonCount() == 6, "HeadsUpViewPillV2 exposes 6 primary controls");
    expect(pill.y() == 10, "HeadsUpViewPillV2 docks top-center at y=10");

    double lastOpacity = 0.0;
    QObject::connect(&pill, &HeadsUpViewPillV2::stlOpacityChanged, [&](double v) { lastOpacity = v; });
    pill.toggleScanLensPopover();
    expect(pill.scanLensPopover() && !pill.scanLensPopover()->isHidden(), "ScanLensPopover opens on toggle");
    pill.setStlOpacity(0.40);
    expect(std::abs(pill.stlOpacity() - 0.40) < 1e-3, "ScanLens opacity syncs cleanly");
    pill.setDarkTheme(true);
    pill.setDarkTheme(false);
    pill.hideScanLensPopover();
    expect(pill.scanLensPopover()->isHidden(), "ScanLensPopover hides cleanly");
    (void)lastOpacity;

    ViewCubeOverlayWidget triad(&viewport);
    triad.setCompactTriadMode(true);
    expect(triad.isCompactTriadMode() && triad.width() <= 80 && triad.height() <= 80,
           "Compact Triad mode shrinks ViewCube to <= 80x80");
    triad.setCompactTriadMode(false);
    expect(!triad.isCompactTriadMode() && triad.width() == 152, "Disabling Compact Triad restores legacy ViewCube");

    // Instant3D safe rect adapts to LEFT-docked FloatingCommandCard
    FloatingCommandCard leftCard(&viewport);
    leftCard.setModernCompactMode(true);
    leftCard.setGeometry(12, 12, 248, 300);
    leftCard.show();
    Instant3DRulerOverlay ruler(&viewport);
    ruler.setGeometry(viewport.rect());
    const QRect safe = ruler.effectiveSafeRect();
    expect(safe.left() >= leftCard.geometry().right() && safe.right() > 900,
           "Instant3DRulerOverlay reserves left margin for left-docked FloatingCommandCard");
    ruler.setDarkTheme(true);
    expect(ruler.isDarkTheme(), "Instant3DRulerOverlay supports dark/light theme sync");

    // Theme-aware popups have zero emoji regressions
    ShortcutBarPopup sbar(&viewport);
    sbar.setDarkTheme(false);
    sbar.setDarkTheme(true);
    ConfirmationCornerWidget corner(&viewport);
    corner.setDarkTheme(false);
    corner.setDarkTheme(true);

    // EngineeringStatusBarV2
    EngineeringStatusBarV2 status;
    expect(status.height() == 26 || status.minimumHeight() == 26, "EngineeringStatusBarV2 fixed height 26px");
    status.setCursorCoords(12.34, -5.6, 100.0, true);
    expect(status.cursorCoordsText().contains(QStringLiteral("12.3")), "Status bar formats cursor XYZ");
    status.setSketchDofState(true, 0, false);
    expect(status.sketchDofText() == QStringLiteral("Fully Defined"), "DOF pill shows Fully Defined at 0 DOF");
    status.setSketchDofState(true, 3, false);
    expect(status.sketchDofText().contains(QStringLiteral("3 DOF")), "DOF pill shows remaining DOF count");
    status.setSketchDofState(false, 0, false);
    expect(status.sketchDofText().isEmpty(), "DOF pill hidden outside sketch");
    status.setInstantMeasureText(QStringLiteral("D 42.0 mm"));
    expect(status.instantMeasureText() == QStringLiteral("D 42.0 mm"), "Instant Measure badge displays readout");
    int selectedFilter = -1;
    QObject::connect(&status, &EngineeringStatusBarV2::selectionFilterChanged, [&](int m) { selectedFilter = m; });
    auto* edgeBtn = status.findChild<QToolButton*>(QStringLiteral("StatusFilter_Edge"));
    expect(edgeBtn != nullptr, "Edge filter pill exists");
    if (edgeBtn) edgeBtn->click();
    expect(selectedFilter == EngineeringStatusBarV2::FilterEdge, "Filter click emits selectionFilterChanged");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QApplication app(argc, argv);

    testHeaderIconsQssAndFinder();
    testCommandManagerBottomTabsAndSketchHero();
    testDualZoneSidebar();
    testCompactFloatingCommandCard();
    testHeadsUpPillTriadGizmoAndStatusBar();

    if (g_failures == 0) {
        std::cout << "[PASS] DesktopUiV2ShellTest (UI2-T1..UI2-T6) all assertions passed.\n";
        return EXIT_SUCCESS;
    }
    std::cerr << "[SUMMARY] DesktopUiV2ShellTest failures: " << g_failures << "\n";
    return EXIT_FAILURE;
}
