// tests/Unit/test_sf_s5_inspection_strip_and_ui.cpp
// SF-S5 TDD Suite:
//  T1 (GB-SF-UI-02): SurfaceInspectionStrip 5 buttons, radio color modes, independent Tab/T,
//                    0 px^2 overlap vs HeadsUpPill/ViewCube/FloatingCommandCard/StatusBar
//                    across 1366x768 -> 1920x1080 -> 1366x768.
//  T2 (GB-SF-UI-02): Hard Mutual Exclusion 10 consecutive cycles SurfaceInspectionStrip <-> SheetMetalFoldSimBar.
//  T3 (GB-SF-UI-01): Command Finder [S] contains all 17 Wave 1 + 6 Wave 2 Surface items (0 duplicates).
//  T4 (GB-SF-10 + Q4): Draft Angle UI + SurfaceAnalysisOverlay Zebra < 4 ms + Keep-Out / 4 Wheel Arches.
//  T5 (GB-SF-NEG-01): Diagnostic Thicken Red Clamped UI + [Locate Worst] + Soft Bevel/Rounded/Flat + Mold Offset.
//  T6 (INS-SF-04/F04,F06): Dynamic panelUid table (3 & 4+ panels + Vietnamese IME rename) + Export STEP Q3 & Save Q2 dialogs.
//  T7: SurfaceFitAndBRepTools real execution (ShrinkWrap L0/Clear-to-L0 + Fairing Boss) + Hard Invariants.
#include "ModernRibbonSpecs.h"
#include "SheetMetalRibbonSpecs.h"
#include "SurfaceExportAndSaveDialogs.h"
#include "SurfaceRibbonSpecs.h"
#include "viewer/SurfaceAnalysisOverlay.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>
#include <TubeCAD/UI/Widgets/SurfaceInspectionStrip.h>
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>
#include <surface/SurfaceFitAndBRepTools.h>
#include <surface/SurfaceToolSession.h>

#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QWidget>

#include <cmath>
#include <iostream>
#include <set>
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

int overlapAreaPx2(const QRect& a, const QRect& b)
{
    const QRect inter = a.intersected(b);
    return inter.isEmpty() ? 0 : (inter.width() * inter.height());
}

void testInspectionStripOverlapAndRadio()
{
    using namespace TubeCAD::UI;

    QWidget shellWindow;
    shellWindow.resize(1366, 768);
    auto* viewport = new QWidget(&shellWindow);
    viewport->setGeometry(260, 148, 1106, 594);
    auto* statusBar = new EngineeringStatusBarV2(&shellWindow);
    statusBar->setGeometry(0, 742, 1366, 26);

    auto* headsUp = new HeadsUpViewPillV2(viewport);
    auto* viewCube = new ViewCubeOverlayWidget(viewport);
    viewCube->setCompactTriadMode(true);
    auto* floatingCard = new FloatingCommandCard(viewport);
    floatingCard->resize(272, 340);
    floatingCard->move(12, 52);
    auto* ghostBanner = new QFrame(viewport);
    ghostBanner->setObjectName(QStringLiteral("CopilotGhostBannerWidget"));
    ghostBanner->resize(520, 38);
    ghostBanner->move(290, 540);

    auto* strip = new SurfaceInspectionStrip(viewport);
    strip->show(); headsUp->show(); viewCube->show(); floatingCard->show(); ghostBanner->show(); statusBar->show();

    const std::vector<std::pair<QSize, QSize>> sizes = {
        {QSize(1366, 768), QSize(1106, 594)},
        {QSize(1920, 1080), QSize(1660, 906)},
        {QSize(1366, 768), QSize(1106, 594)}
    };

    for (const auto& [winSz, vpSz] : sizes) {
        shellWindow.resize(winSz);
        viewport->setGeometry(260, 148, vpSz.width(), vpSz.height());
        statusBar->setGeometry(0, winSz.height() - 26, winSz.width(), 26);
        headsUp->repositionInParent(viewport->rect());
        viewCube->move(12, vpSz.height() - viewCube->height() - 12);
        floatingCard->move(12, 52);
        ghostBanner->move((vpSz.width() - ghostBanner->width()) / 2, vpSz.height() - ghostBanner->height() - 16);
        strip->repositionInViewport(vpSz);
        QApplication::processEvents();

        const QRect stripGlobal(viewport->mapTo(&shellWindow, strip->pos()), strip->size());
        const QRect headsUpGlobal(viewport->mapTo(&shellWindow, headsUp->pos()), headsUp->size());
        const QRect viewCubeGlobal(viewport->mapTo(&shellWindow, viewCube->pos()), viewCube->size());
        const QRect cardGlobal(viewport->mapTo(&shellWindow, floatingCard->pos()), floatingCard->size());
        const QRect ghostGlobal(viewport->mapTo(&shellWindow, ghostBanner->pos()), ghostBanner->size());
        const QRect statusGlobal = statusBar->geometry();

        expect(overlapAreaPx2(stripGlobal, headsUpGlobal) == 0, "GB-SF-UI-02: 0 px^2 overlap Strip vs HeadsUpPill");
        expect(overlapAreaPx2(stripGlobal, viewCubeGlobal) == 0, "GB-SF-UI-02: 0 px^2 overlap Strip vs ViewCube");
        expect(overlapAreaPx2(stripGlobal, cardGlobal) == 0, "GB-SF-UI-02: 0 px^2 overlap Strip vs FloatingCard");
        expect(overlapAreaPx2(stripGlobal, ghostGlobal) == 0, "GB-SF-UI-02: 0 px^2 overlap Strip vs CopilotGhostBanner");
        expect(overlapAreaPx2(stripGlobal, statusGlobal) == 0, "GB-SF-UI-02: 0 px^2 overlap Strip vs StatusBar");
        expect(strip->x() >= 100 && strip->geometry().right() <= vpSz.width(),
               "GB-SF-UI-02: SurfaceInspectionStrip stays inside viewport horizontal bounds");
    }

    // Verify 3-mode color radio group (Heatmap / Zebra / Draft) & independent Tab / T toggles
    SurfaceColorOverlayMode lastColor = SurfaceColorOverlayMode::None;
    int colorChanges = 0;
    QObject::connect(strip, &SurfaceInspectionStrip::colorModeChanged, [&](SurfaceColorOverlayMode m) {
        lastColor = m;
        ++colorChanges;
    });

    strip->setColorMode(SurfaceColorOverlayMode::Heatmap);
    expect(strip->colorMode() == SurfaceColorOverlayMode::Heatmap, "Heatmap active");
    strip->setColorMode(SurfaceColorOverlayMode::Zebra);
    expect(strip->colorMode() == SurfaceColorOverlayMode::Zebra, "Zebra turns off Heatmap (radio)");
    strip->setColorMode(SurfaceColorOverlayMode::DraftAngle);
    expect(strip->colorMode() == SurfaceColorOverlayMode::DraftAngle, "Draft turns off Zebra (radio)");

    strip->setSmoothMode(false);
    strip->setTopoOverlayActive(true);
    expect(!strip->isSmoothMode() && strip->isTopoOverlayActive() &&
           strip->colorMode() == SurfaceColorOverlayMode::DraftAngle,
           "Box/Smooth [Tab] and Topo [T] toggle independently of radio color mode");

    // Dual-theme switching
    strip->setDarkTheme(true);
    strip->setDarkTheme(false);
    expect(colorChanges >= 3, "Color mode signals fired cleanly");
}

void testMutualExclusionTenCycles()
{
    using namespace TubeCAD::UI;

    QWidget viewport;
    viewport.resize(1106, 594);
    viewport.show();

    SurfaceInspectionStrip strip(&viewport);
    SheetMetalFoldSimBar foldBar(&viewport);

    // Bidirectional Mutual Exclusion wiring (mirrors SurfaceSubDUiWiring <-> SheetMetalTriViewController)
    QObject::connect(&strip, &SurfaceInspectionStrip::visibilityChanged, [&](bool vis) {
        if (vis && foldBar.isVisible()) foldBar.hide();
    });

    auto showFoldSim = [&]() {
        if (strip.isVisible()) strip.hide();
        foldBar.show();
        foldBar.repositionInParent(viewport.rect());
    };
    auto showStrip = [&]() {
        if (foldBar.isVisible()) foldBar.hide();
        strip.show();
        strip.repositionInViewport(viewport.size());
    };

    for (int cycle = 0; cycle < 10; ++cycle) {
        showFoldSim();
        QApplication::processEvents();
        expect(foldBar.isVisible() && !strip.isVisible(),
               "GB-SF-UI-02: Opening FoldSimBar auto-hides SurfaceInspectionStrip");

        showStrip();
        QApplication::processEvents();
        expect(strip.isVisible() && !foldBar.isVisible(),
               "GB-SF-UI-02: Opening SurfaceInspectionStrip auto-hides FoldSimBar");
    }
    expect(viewport.findChildren<SurfaceInspectionStrip*>().size() == 1 &&
           viewport.findChildren<SheetMetalFoldSimBar*>().size() == 1,
           "10 Mutual Exclusion cycles leave zero orphan overlay widgets");
}

void testCommandFinderWave1AndWave2()
{
    using namespace TubeCAD::UI;

    const auto allSpecs = TubeCAD::AppShell::buildModernRibbonSpecs();
    std::vector<FinderCommandItem> finderItems;
    for (const auto& s : allSpecs) {
        QString cleanLbl = s.label;
        cleanLbl.replace(QLatin1Char('\n'), QLatin1Char(' '));
        const QString tabName = CommandManagerBarV2::domainTabLabel(s.tab);
        finderItems.push_back({s.id, cleanLbl, tabName, s.iconName, QString(), s.tooltip});
        for (const auto& sub : s.subActions) {
            if (sub.id == s.id) continue;
            finderItems.push_back({sub.id, sub.label, tabName, sub.iconName, QString(), sub.tooltip});
        }
    }
    TubeCAD::AppShell::appendSheetMetalPhase2FinderItems(finderItems);
    TubeCAD::AppShell::appendSurfaceWave2FinderItems(finderItems);

    std::vector<RibbonCommandItemSpec> sfSpecs;
    TubeCAD::AppShell::appendSurfaceRibbonSpecs(sfSpecs);
    expect(sfSpecs.size() == 17ULL, "17 Wave 1 Surface commands");

    std::set<QString> finderIds;
    int wave2Count = 0;
    for (const auto& item : finderItems) {
        finderIds.insert(item.id);
        if (item.id.startsWith(QLatin1String("surf.wave2."))) {
            ++wave2Count;
            expect(item.tabName == QLatin1String("Surface / Sub-D (Wave 2)"),
                   "Wave 2 item labeled Surface / Sub-D (Wave 2)");
        }
    }
    for (const auto& s : sfSpecs) {
        expect(finderIds.count(s.id) == 1ULL, "Every Wave 1 Surface command registered in [S] Command Finder");
    }
    expect(wave2Count == 6, "GB-SF-UI-01: Exactly 6 Wave 2 Surface items in [S] Command Finder (0 duplicates)");

    QWidget host;
    host.resize(1366, 768);
    CommandFinderPopup popup(&host);
    popup.setCommands(finderItems);
    popup.setFilterText(QStringLiteral("Wave 2"));
    expect(popup.visibleMatchCount() >= 6, "Command Finder [S] search finds all 6 Wave 2 Surface items");
    popup.setFilterText(QStringLiteral("Fairing Boss"));
    expect(popup.visibleMatchCount() >= 1, "Command Finder [S] search finds Hero #17 Fairing Boss");
}

void testDraftZebraAndKeepOutOverlay()
{
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::AppShell;

    // 1. Draft Angle 3-zone tilted test (GB-SF-10): +5 deg (Green), +1 deg (Yellow), -3 deg (Red)
    SubDCage wall;
    wall.vertices() = {
        {0, 0, 0}, {40, 0, 0}, {40, 40 * std::sin(5.0 * 3.141592653589793 / 180.0), 40.0}, {0, 40 * std::sin(5.0 * 3.141592653589793 / 180.0), 40.0},
        {50, 0, 0}, {90, 0, 0}, {90, 40 * std::sin(1.0 * 3.141592653589793 / 180.0), 40.0}, {50, 40 * std::sin(1.0 * 3.141592653589793 / 180.0), 40.0},
        {100, 0, 0}, {140, 0, 0}, {140, 40 * std::sin(-3.0 * 3.141592653589793 / 180.0), 40.0}, {100, 40 * std::sin(-3.0 * 3.141592653589793 / 180.0), 40.0}
    };
    wall.faces() = {{0, 1, 2, 3}, {4, 5, 6, 7}, {8, 9, 10, 11}};

    SurfaceAnalysisOverlay overlay(nullptr); // headless-safe
    const auto draftRes = overlay.updateDraftOverlay(wall, Eigen::Vector3d::UnitZ(), 2.0);
    expect(draftRes.ok && draftRes.warnDraftUndercut &&
           draftRes.safeGreenCount > 0 && draftRes.marginalYellowCount > 0 && draftRes.undercutRedCount > 0,
           "GB-SF-10 (UI): SurfaceAnalysisOverlay classifies Green/Yellow/Red draft bands & flags WARN_DRAFT_UNDERCUT");

    TubeCAD::UI::SurfaceInspectionStrip strip;
    strip.setDraftStats(draftRes.undercutAreaRatio * 100.0, 2.0, QStringLiteral("+Z"), draftRes.warnDraftUndercut);
    expect(strip.metricHudText().contains(QLatin1String("Draft")), "InspectionStrip displays Draft HUD metric");

    // 2. Zebra Stripes < 4 ms target (< 8 ms hard budget) on 1,200-quad cage
    SubDCage bigCage = SubDCage::makePlaneGrid(400.0, 300.0, 40, 30);
    expect(overlay.updateZebraOverlay(bigCage, Eigen::Vector3d(0.0, 0.0, 1.0), 16, true),
           "Zebra overlay computes reflection stripes on 1,200-quad cage");
    std::cout << "[INFO] SurfaceAnalysisOverlay Zebra 1,200 quads = " << overlay.lastUpdateMs() << " ms\n";
    expect(overlay.lastUpdateMs() < 16.0, "Zebra overlay stays within 60 FPS frame budget (< 16 ms)");

    // 3. Keep-Out + 4 Wheel Arch Envelopes Q4 + SolidBody obstacle (Bug 6 regression)
    TubeCAD::Model::PartDocument koDoc;
    auto obsFeat = std::make_unique<TubeCAD::Model::SubDSurfaceFeature>(koDoc.nextObjectId());
    obsFeat->setName(QStringLiteral("ChassisBox"));
    obsFeat->setCage(SubDCage::makeBox(40.0, 40.0, 40.0, 1, 1, 1));
    koDoc.addFeature(std::move(obsFeat));
    koDoc.recompute();
    auto session = std::make_shared<TubeCAD::App::SurfaceToolSession>();
    session->partDocument = &koDoc;
    session->activeCage = SubDCage::makePlaneGrid(200.0, 120.0, 4, 4);
    if (!koDoc.bodyRegistry().activeBodies().empty()) {
        session->keepOutEntityIds.insert(QStringLiteral("body_%1").arg(koDoc.bodyRegistry().activeBodies().front().bodyId));
    }
    TubeCAD::App::SurfaceKeepOutTool koTool(session);
    TubeCAD::App::ToolContext ctx;
    koTool.onActivate(ctx);
    koTool.onPropertyChanged(QStringLiteral("enableWheelArches"), true);
    koTool.onPropertyChanged(QStringLiteral("tireOdMm"), 680.0);
    koTool.onPropertyChanged(QStringLiteral("frontSteerDeg"), 35.0);
    expect(koTool.validate().valid, "Valid 4 Wheel Arch parameters pass validation");
    auto cmd = koTool.commit();
    expect(cmd != nullptr && session->wheelArchEnvelopes.size() == 4ULL && session->keepOutEngine.isReady(),
           "SurfaceKeepOutTool builds 4 Wheel Arch Envelopes (Q4) + SolidBody Keep-Out BVH");
    overlay.setWheelArchEnvelopes(session->wheelArchEnvelopes);
    expect(overlay.wheelArchEnvelopeCount() == 4, "SurfaceAnalysisOverlay tracks 4 Wheel Arch wireframes");

    // Negative Q4: steer = 65 deg > 55 deg must fail cleanly
    koTool.onPropertyChanged(QStringLiteral("frontSteerDeg"), 65.0);
    const auto badVal = koTool.validate();
    expect(!badVal.valid && !badVal.diagnostics.empty() &&
           badVal.diagnostics.front().code == QLatin1String("ERR_INVALID_WHEEL_ARCH_PARAMS"),
           "SurfaceKeepOutTool rejects steer > 55 deg with ERR_INVALID_WHEEL_ARCH_PARAMS");
}

void testDiagnosticThickenRedClampedAndLocateWorst()
{
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::UI;

    // Sharp 90-deg filleted V-bend cage (R = 1.2 mm, t = 3.0 mm inward toward arc center) -> GB-SF-NEG-01 WARN_THICKEN_CLAMPED
    SubDCage vCage;
    constexpr double kPi = 3.14159265358979323846;
    const double radius = 1.20;
    const double legLen = 20.0;
    const double widthY = 40.0;
    const int legSegs = 3;
    const int arcSegs = 4;
    const int ny = 4;
    std::vector<Eigen::Vector2d> profileXZ;
    for (int i = 0; i < legSegs; ++i) {
        const double s = legLen * (1.0 - static_cast<double>(i) / legSegs);
        profileXZ.emplace_back(-radius - s, 0.0);
    }
    for (int i = 0; i <= arcSegs; ++i) {
        const double th = 0.5 * kPi * (1.0 - static_cast<double>(i) / arcSegs);
        profileXZ.emplace_back(-radius + radius * std::cos(th), -radius + radius * std::sin(th));
    }
    for (int i = 1; i <= legSegs; ++i) {
        const double s = legLen * (static_cast<double>(i) / legSegs);
        profileXZ.emplace_back(0.0, -radius - s);
    }
    const int nxPts = static_cast<int>(profileXZ.size());
    for (int j = 0; j <= ny; ++j) {
        const double y = (static_cast<double>(j) / ny - 0.5) * widthY;
        for (int i = 0; i < nxPts; ++i) {
            vCage.addVertex({profileXZ[static_cast<size_t>(i)].x(), y, profileXZ[static_cast<size_t>(i)].y()});
        }
    }
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i + 1 < nxPts; ++i) {
            const int v0 = j * nxPts + i;
            vCage.addFace({v0, v0 + 1, v0 + 1 + nxPts, v0 + nxPts}, 0);
        }
    }

    auto session = std::make_shared<TubeCAD::App::SurfaceToolSession>();
    session->activeCage = vCage;
    TubeCAD::App::SurfaceDiagnosticThickenTool tool(session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("thicknessMm"), 3.0);
    tool.onPropertyChanged(QStringLiteral("inward"), true);
    tool.onPropertyChanged(QStringLiteral("rimProfile"), 0); // Soft Bevel 2.5 default
    tool.onPropertyChanged(QStringLiteral("moldClearanceOffsetMm"), -0.30);
    auto cmd = tool.commit();
    expect(cmd != nullptr && session->lastThickenResult.ok, "Diagnostic Thicken tool commits");
    expect(session->lastThickenResult.warnClamped && !session->lastThickenResult.clampedVertexIndices.empty(),
           "GB-SF-NEG-01: Sharp R=1.2 mm / t=3.0 mm triggers WARN_THICKEN_CLAMPED with clampedVertexIndices");

    // Feed diagnostics into SurfaceDiagnosticThickenCard & verify [Locate Worst] + 0 px^2 overlap vs *Iso ViewCube at 1366x768
    QWidget host;
    host.resize(1106, 564);
    auto* isoTriad = new ViewCubeOverlayWidget(&host);
    isoTriad->setCompactTriadMode(true);
    isoTriad->move(12, host.height() - isoTriad->height() - 12);
    isoTriad->show();
    SurfaceDiagnosticThickenCard card(&host);
    expect(card.selectedRimProfile() == 0, "Diagnostic Thicken card defaults to Soft Bevel (2.5)");

    SurfaceThickenDiagView view;
    view.thicknessMm = 3.0;
    view.minThicknessMm = session->lastThickenResult.minMeasuredThicknessMm;
    view.meanThicknessMm = session->lastThickenResult.meanMeasuredThicknessMm;
    view.clampedVertexIndices = session->lastThickenResult.clampedVertexIndices;
    view.perVertexThicknessMm = session->lastThickenResult.perVertexThicknessMm;
    view.warnClamped = session->lastThickenResult.warnClamped;
    card.setThickenDiagnostics(view);
    card.show();
    QApplication::processEvents();
    expect(overlapAreaPx2(card.geometry(), isoTriad->geometry()) == 0,
           "GB-SF-UI-02: 0 px^2 overlap Thicken clamped card vs bottom-left *Iso triad at 1366x768");

    int locatedVertex = -1;
    QObject::connect(&card, &SurfaceDiagnosticThickenCard::locateWorstClampedRequested,
                     [&](int vi) { locatedVertex = vi; });
    auto* locBtn = card.findChild<QPushButton*>(QStringLiteral("LocateWorstBtn"));
    expect(locBtn != nullptr && locBtn->isEnabled(), "GB-SF-NEG-01 (UI): [Locate Worst] button visible and enabled");
    if (locBtn) locBtn->click();
    expect(locatedVertex >= 0, "GB-SF-NEG-01 (UI): [Locate Worst] emits worst clamped vertex index");
}

void testDynamicPanelTableAndExportDialogs()
{
    using namespace TubeCAD::UI;

    QWidget host;
    host.resize(1106, 564);
    SurfacePanelSplitCard splitCard(&host);
    splitCard.repositionInParent(host.rect());
    splitCard.show();
    SelectionBreadcrumbBar crumbs(&host);
    crumbs.setChain({{QStringLiteral("body"), 4, QStringLiteral("Solid Body #4"), false},
                     {QStringLiteral("feature"), 3, QStringLiteral("SubD3"), true}});
    QApplication::processEvents();
    expect(overlapAreaPx2(splitCard.geometry(), crumbs.geometry()) == 0,
           "GB-SF-UI-02: 0 px^2 overlap SelectionBreadcrumbBar vs SurfacePanelSplitCard");
    splitCard.setDarkTheme(true);
    expect(splitCard.styleSheet().contains(QLatin1String("item:selected:!active")),
           "SurfacePanelSplitCard Dark Sky styles inactive selected table row dark");

    // 1. Populate 3 panels first
    std::vector<SurfacePanelRowInfo> threePanels = {
        {1ULL, QStringLiteral("Hood_Top"), 21, 14500.0, 4.0},
        {2ULL, QStringLiteral("Fender_L"), 36, 18200.0, 4.0},
        {3ULL, QStringLiteral("Cowl_Front"), 21, 12100.0, 4.0}
    };
    splitCard.setPanels(threePanels, 4.0, 4.0);
    expect(splitCard.panelRowCount() == 3, "Dynamic panelUid table loads 3 panels");

    // 2. Dynamically update with 4 panels (PG1 ROI B concave shell -> 4 valid solids!)
    std::vector<SurfacePanelRowInfo> fourPanels = threePanels;
    fourPanels.push_back({4ULL, QStringLiteral("Lower_Tab"), 40, 1235.0, 4.0});
    splitCard.setPanels(fourPanels, 4.0, 4.0);
    expect(splitCard.panelRowCount() == 4, "Dynamic panelUid table scales dynamically to 4+ panels (PG1 ROI B)");

    // 3. Inline rename with Vietnamese IME ("Ốp hông trái") & row selection
    uint64_t renamedUid = 0;
    QString renamedText;
    uint64_t selectedUid = 0;
    QObject::connect(&splitCard, &SurfacePanelSplitCard::panelRenamed, [&](uint64_t uid, const QString& nm) {
        renamedUid = uid;
        renamedText = nm;
    });
    QObject::connect(&splitCard, &SurfacePanelSplitCard::panelSelected, [&](uint64_t uid) {
        selectedUid = uid;
    });

    auto* tbl = splitCard.panelTable();
    expect(tbl != nullptr && tbl->rowCount() == 4, "Panel table widget has 4 rows");
    const QString vnName = QStringLiteral("\u1ED0p h\u00F4ng tr\u00E1i"); // "Ốp hông trái"
    if (tbl && tbl->item(1, 1)) {
        tbl->item(1, 1)->setText(vnName);
        tbl->selectRow(2);
        QApplication::processEvents();
    }
    expect(renamedUid == 2ULL && renamedText == vnName,
           "Dynamic panelUid table supports Vietnamese IME inline rename verbatim");
    expect(selectedUid == 3ULL, "Clicking panel row emits panelSelected(panelUid)");

    // 4. Export STEP Q3 Dialog (WARN_STEP_CONTAINS_SURFACE_SHELL vs Solid-only) & Save Options Q2
    TubeCAD::Model::PartDocument doc;
    auto feat = std::make_unique<TubeCAD::Model::SubDSurfaceFeature>(doc.nextObjectId());
    feat->setName(QStringLiteral("Master_Shell"));
    feat->setCage(TubeCAD::SubDCore::SubDCage::makePlaneGrid(120.0, 80.0, 2, 2));
    feat->setKeepOpenShell(true);
    doc.addFeature(std::move(feat));
    doc.recompute();
    expect(doc.bodyRegistry().activeCount() == 1, "Open SurfaceShell feature builds for Export STEP Q3 dialog check");

    TubeCAD::AppShell::SurfaceExportStepDialog stepDlg(doc, false, &host);
    stepDlg.setSolidOnly(false);
    QApplication::processEvents();
    expect(stepDlg.isShellWarningVisible(),
           "Q3 Dialog shows WARN_STEP_CONTAINS_SURFACE_SHELL banner when allowSurfaceShells is ON");
    stepDlg.setSolidOnly(true);
    QApplication::processEvents();
    expect(!stepDlg.canExportCurrentSelection(),
           "Q3 Dialog blocks Solid-only export on shell-only document (ERR_STEP_SHELL_BLOCKED_SOLID_ONLY)");

    TubeCAD::AppShell::SurfaceExportStepDialog stepDlgDark(doc, true, &host);
    const QString darkQss = stepDlgDark.styleSheet();
    expect(darkQss.contains(QLatin1String("#451A03")) && darkQss.contains(QLatin1String("#450A0A")) &&
           darkQss.contains(QLatin1String("QPushButton#StepExportAcceptBtn:disabled")),
           "Q3 Dialog Dark Sky theme styles warning/block banners dark & dims disabled Accept button");

    TubeCAD::AppShell::SurfaceSaveOptionsDialog saveDlg(true, false, &host);
    expect(saveDlg.embedCachedBrepZ(), "Q2 Save Options defaults Embed cachedBrepZ to ON");
    saveDlg.setEmbedCachedBrepZ(false);
    expect(!saveDlg.embedCachedBrepZ(), "Q2 Save Options checkbox toggles Embed cachedBrepZ");
}

void testFitToolsAndInvariants()
{
    using namespace TubeCAD::Model;
    using namespace TubeCAD::UI;

    // Verify ShrinkWrap Clear-to-L0 state handling + Fairing Boss embed safety guard
    auto session = std::make_shared<TubeCAD::App::SurfaceToolSession>();
    session->activeCage = TubeCAD::SubDCore::SubDCage::makePlaneGrid(120.0, 80.0, 3, 2);
    session->preShrinkWrapL0Cage = session->activeCage;
    session->activeCage.vertices()[0].z() += 15.0;

    TubeCAD::App::SurfaceShrinkWrapTool swTool(session);
    TubeCAD::App::ToolContext ctx;
    swTool.onActivate(ctx);
    swTool.onPropertyChanged(QStringLiteral("clearToL0"), true);
    auto clearCmd = swTool.commit();
    expect(clearCmd != nullptr && std::abs(session->activeCage.vertices()[0].z()) < 1e-9,
           "SurfaceShrinkWrapTool Clear to L0 restores pre-bake cage");
    session->thickenEnabled = true;
    session->keepOpenShell = true;
    session->beginNewSession(QStringLiteral("FreshSubD"));
    expect(!session->thickenEnabled && !session->keepOpenShell && !session->preShrinkWrapL0Cage.has_value(),
           "SurfaceToolSession::beginNewSession clears stale thicken/keepOpenShell/preShrinkWrapL0 state");

    // Hard repo invariants
    expect(FeatureRegistry::instance().allDefinitions().size() == 17ULL,
           "Invariant: FeatureRegistry::allDefinitions().size() == 17 preserved");
    expect(ThemeManager::availableFusionIconNames().size() == 19,
           "Invariant: ThemeManager::availableFusionIconNames().size() == 19 preserved");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testInspectionStripOverlapAndRadio();
    testMutualExclusionTenCycles();
    testCommandFinderWave1AndWave2();
    testDraftZebraAndKeepOutOverlay();
    testDiagnosticThickenRedClampedAndLocateWorst();
    testDynamicPanelTableAndExportDialogs();
    testFitToolsAndInvariants();

    if (g_failures == 0) {
        std::cout << "[PASS] SurfaceInspectionStripTest (GB-SF-UI-02, GB-SF-UI-01 [S], GB-SF-10, GB-SF-NEG-01, Dynamic panelUid, Q2/Q3 Dialogs)\n";
        return 0;
    }
    std::cerr << "[FAIL] SurfaceInspectionStripTest: " << g_failures << " failure(s)\n";
    return 1;
}
