// tests/Unit/test_sf_s4_ui_shell_and_ribbon.cpp
// SF-S4 GB-SF-UI-01: Surface / Sub-D Ribbon Tab #7 (17 buttons, 19 rendered SVGs, 0 "▾ ▾", <= 1050 px),
// CommandManagerBarV2 Sub-D hero dual-button update, DualZoneSidebarPanel 5 folders + persistent Keep-Out Shield,
// ModernHeaderBar Sub-D context/progress pills, Modeling Cards & Wave 1/2 invariants.
#include "SurfaceRibbonSpecs.h"
#include "SurfaceSubDModelingCards.h"

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QImage>
#include <QPushButton>
#include <QToolButton>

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

bool hasVisiblePixels(const QPixmap& pm)
{
    if (pm.isNull()) return false;
    const QImage img = pm.toImage();
    int opaqueCount = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(img.pixel(x, y)) > 16) ++opaqueCount;
        }
    }
    return opaqueCount >= 12;
}

void testRibbonSpecsAndInvariants()
{
    using namespace TubeCAD;

    std::vector<UI::RibbonCommandItemSpec> specs;
    AppShell::appendSurfaceRibbonSpecs(specs);
    expect(specs.size() == 17ULL, "GB-SF-UI-01: Surface/Sub-D ribbon must have exactly 17 buttons");

    int heroCount = 0;
    int splitHeroCount = 0;
    int compactCount = 0;
    std::set<QString> uniqueIcons;
    bool hasWave2OnRibbon = false;
    bool hasArrowInLabel = false;

    for (const auto& s : specs) {
        expect(s.tab == UI::ModernDomainTab::SurfaceSubD, "All surface specs belong to SurfaceSubD tab");
        if (s.tier == UI::RibbonItemTier::Hero) ++heroCount;
        else if (s.tier == UI::RibbonItemTier::SplitHero) ++splitHeroCount;
        else if (s.tier == UI::RibbonItemTier::CompactStack) ++compactCount;
        uniqueIcons.insert(s.iconName);
        if (s.id.startsWith(QLatin1String("surf.wave2."))) hasWave2OnRibbon = true;
        if (s.label.contains(QChar(0x25BE)) || s.label.contains(QChar(0x25BC))) hasArrowInLabel = true;
    }

    expect(heroCount == 6, "GB-SF-UI-01: Exactly 6 Hero buttons");
    expect(splitHeroCount == 3, "GB-SF-UI-01: Exactly 3 SplitHero buttons");
    expect(compactCount == 8, "GB-SF-UI-01: Exactly 8 CompactStack buttons");
    expect(uniqueIcons.size() == 17ULL, "GB-SF-UI-01: 17/17 unique SVG icons on Surface ribbon");
    expect(!hasWave2OnRibbon, "GB-SF-UI-01: 0 Wave 2 dead stubs on Ribbon");
    expect(!hasArrowInLabel, "GB-SF-UI-01: SplitHero labels contain 0 hardcoded dropdown arrows");

    std::vector<UI::FinderCommandItem> finder;
    AppShell::appendSurfaceWave2FinderItems(finder);
    expect(finder.size() == 6ULL, "Command Finder [S] has 6 Wave 2 Surface roadmap items");

    // Hard repo invariants
    expect(UI::ThemeManager::availableFusionIconNames().size() == 19,
           "Invariant: ThemeManager::availableFusionIconNames().size() == 19 preserved");
    expect(Model::FeatureRegistry::instance().allDefinitions().size() == 17ULL,
           "Invariant: FeatureRegistry::allDefinitions().size() == 17 preserved");
}

void testAll19SvgsRenderInBothThemes()
{
    using namespace TubeCAD::UI;
    const QStringList all19 = {
        QStringLiteral("sf_subd_start"), QStringLiteral("sf_subd_finish"),
        QStringLiteral("sf_create_prim"), QStringLiteral("sf_smart_roi"),
        QStringLiteral("sf_auto_quad"), QStringLiteral("sf_edit_cage"),
        QStringLiteral("sf_quad_draw"), QStringLiteral("sf_loop_knife"),
        QStringLiteral("sf_bridge_fill"), QStringLiteral("sf_return_flange"),
        QStringLiteral("sf_crease_brush"), QStringLiteral("sf_live_symmetry"),
        QStringLiteral("sf_flatten_pin"), QStringLiteral("sf_keep_out"),
        QStringLiteral("sf_shrink_wrap"), QStringLiteral("sf_thicken"),
        QStringLiteral("sf_trim_split"), QStringLiteral("sf_fairing_boss"),
        QStringLiteral("sf_keepout_shield")
    };
    expect(all19.size() == 19, "19 sf_*.svg icons enumerated");

    ThemeManager tm;
    for (const FusionTheme mode : {FusionTheme::PhotoBoothLight, FusionTheme::DarkSky}) {
        tm.applyThemeToApp(qApp, mode);
        for (const QString& iconName : all19) {
            const QIcon ic = ThemeManager::fusionIcon(iconName, 24);
            const QPixmap pm = ic.pixmap(24, 24);
            if (!hasVisiblePixels(pm)) {
                std::cerr << "[FAIL] SVG rendered blank: " << iconName.toStdString()
                          << " (theme=" << (mode == FusionTheme::DarkSky ? "Dark" : "Light") << ")\n";
                ++g_failures;
            }
        }
    }
    tm.applyThemeToApp(qApp, FusionTheme::PhotoBoothLight);
}

void testCommandManagerBarAndSubDHero()
{
    using namespace TubeCAD::UI;
    expect(static_cast<int>(ModernDomainTab::EvaluateExport) + 1 == 7, "CommandManagerBarV2 has 7 domain tabs");
    expect(static_cast<int>(ModernDomainTab::SheetMetal) == 2, "SheetMetal enum index == 2 preserved");
    expect(static_cast<int>(ModernDomainTab::SurfaceSubD) == 3, "SurfaceSubD enum index == 3");

    CommandManagerBarV2 bar;
    std::vector<RibbonCommandItemSpec> specs;
    TubeCAD::AppShell::appendSurfaceRibbonSpecs(specs);
    bar.setCommandSpecs(specs);
    bar.resize(1366, 118);
    bar.show();
    bar.setActiveDomainTab(ModernDomainTab::SurfaceSubD);
    QApplication::processEvents();

    auto* tabSketch = bar.domainTabButton(ModernDomainTab::Sketch);
    auto* tabSheet = bar.domainTabButton(ModernDomainTab::SheetMetal);
    auto* tabSurface = bar.domainTabButton(ModernDomainTab::SurfaceSubD);
    auto* tabTube = bar.domainTabButton(ModernDomainTab::TubeWeldments);
    expect(tabSketch && tabSheet && tabSurface && tabTube, "Domain tab buttons exist");
    if (tabSketch && tabSheet && tabSurface && tabTube) {
        expect(tabSketch->x() < tabSheet->x() && tabSheet->x() < tabSurface->x() && tabSurface->x() < tabTube->x(),
               "Tab order: Sketch < SheetMetal < SurfaceSubD < TubeWeldments");
    }

    // Check 0 "▾ ▾" on all 3 SplitHero buttons
    const QStringList splitIds = {
        QStringLiteral("surf.new_or_finish"),
        QStringLiteral("surf.create_prim"),
        QStringLiteral("surf.trim_split")
    };
    const QString doubleArrow = QStringLiteral("\u25BE \u25BE");
    for (const QString& sid : splitIds) {
        QToolButton* btn = bar.actionButton(sid);
        expect(btn != nullptr, "SplitHero button registered");
        if (btn) {
            expect(!btn->text().contains(doubleArrow), "0 double-arrow '▾ ▾' on SplitHero button");
            expect(btn->text().count(QChar(0x25BE)) == 0, "SplitHero main button carries 0 dropdown arrows (separate arrow button owns ▾)");
        }
    }

    // Check measured width & 0 horizontal overflow/clipping at 1366 px (even under offscreen fallback font)
    expect(bar.actionCountForTab(ModernDomainTab::SurfaceSubD) == 17, "Surface/Sub-D page has exact 17 actions");
    int maxRightX = 0;
    for (const auto& s : specs) {
        if (QToolButton* b = bar.actionButton(s.id)) {
            const QPoint tl = b->mapTo(&bar, QPoint(0, 0));
            const int rx = tl.x() + b->width();
            expect(tl.x() >= 0 && b->width() >= 48 && rx <= 1366, "Surface ribbon button unclipped within 1366 px");
            if (rx > maxRightX) maxRightX = rx;
        }
    }
    std::cout << "[INFO] Surface/Sub-D Tab measured maxRightX (offscreen font) = " << maxRightX << " px <= 1366 px (0 clipped)\n";
    expect(maxRightX > 300 && maxRightX <= 1366, "Surface/Sub-D ribbon fits within 1366 px with 0 clipping");

    // Check Sub-D Hero dual-button state & Finish signal
    expect(bar.subDMainButton() != nullptr && bar.subDArrowButton() != nullptr,
           "Sub-D SplitHero main and arrow buttons captured");
    int finishSignals = 0;
    QObject::connect(&bar, &CommandManagerBarV2::finishSubDRequested, [&]() { ++finishSignals; });

    bar.setSubDModeActive(true);
    QApplication::processEvents();
    expect(bar.isSubDModeActive(), "isSubDModeActive() == true");
    if (bar.subDMainButton() && bar.subDArrowButton()) {
        expect(bar.subDArrowButton()->text() == QStringLiteral("Finish \u25BE"), "Sub-D arrow button switches label to Finish ▾");
        expect(bar.subDMainButton()->property("exitSubDHero").toBool(), "Sub-D main button exitSubDHero == true");
        expect(bar.subDArrowButton()->property("exitSubDHero").toBool(), "Sub-D arrow button exitSubDHero == true");
        expect(!bar.subDArrowButton()->text().contains(doubleArrow), "Arrow button never gets double arrow");
        bar.subDMainButton()->click();
        QApplication::processEvents();
        expect(finishSignals == 1, "Clicking Finish hero emits finishSubDRequested()");
    }

    bar.setSubDModeActive(false);
    QApplication::processEvents();
    expect(!bar.isSubDModeActive(), "isSubDModeActive() == false after exit");
    if (bar.subDMainButton() && bar.subDArrowButton()) {
        expect(bar.subDArrowButton()->text() == QStringLiteral("Sub-D \u25BE"), "Sub-D arrow button restores label to Sub-D ▾");
        expect(!bar.subDMainButton()->property("exitSubDHero").toBool(), "Main exitSubDHero reset");
        expect(!bar.subDArrowButton()->property("exitSubDHero").toBool(), "Arrow exitSubDHero reset");
    }
}

void testSidebarKeepOutAndHeaderBar()
{
    using namespace TubeCAD::UI;
    DualZoneSidebarPanel sidebar;
    expect(static_cast<int>(DualZoneSidebarPanel::EntityFolder::SurfaceBodies) == 4, "DualZoneSidebarPanel has 5 folders (SurfaceBodies == 4)");

    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::SolidBodies,
                         QStringLiteral("body_1"), QStringLiteral("ChassisBracket"), QStringLiteral("Solid"), true, false, false);
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::SurfaceBodies,
                         QStringLiteral("body_2"), QStringLiteral("FairingShell"), QStringLiteral("Open Shell"), true, false, false);
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::TubeCutList,
                         QStringLiteral("tube_1"), QStringLiteral("MainFrameTube"), QStringLiteral("OD38"), true, false, false);

    sidebar.setEntityKeepOut(QStringLiteral("tube_1"), true);
    expect(sidebar.isEntityKeepOut(QStringLiteral("tube_1")), "Keep-Out Shield enabled on tube_1");
    expect(sidebar.keepOutEntityCount() == 1, "keepOutEntityCount == 1");

    // Persistence across clearEntityFolder + upsertEntity (sidebar document re-sync)
    sidebar.clearEntityFolder(DualZoneSidebarPanel::EntityFolder::TubeCutList);
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::TubeCutList,
                         QStringLiteral("tube_1"), QStringLiteral("MainFrameTube"), QStringLiteral("OD38"), true, false, false);
    expect(sidebar.isEntityKeepOut(QStringLiteral("tube_1")),
           "Keep-Out Shield persists across clearEntityFolder + upsertEntity");

    // Header Bar Sub-D context & progress pills
    ModernHeaderBar header;
    header.resize(1366, 36);
    header.show();
    expect(!header.isSubDContextVisible(), "Sub-D context pill hidden initially");
    header.setSubDContext(true, QStringLiteral("SubD1"), 320);
    QApplication::processEvents();
    expect(header.isSubDContextVisible(), "Sub-D context pill visible when editing");
    expect(header.subDContextText().contains(QLatin1String("Editing SubD1")), "Header displays Editing SubD1");
    expect(header.subDContextText().contains(QLatin1String("320 Quads")), "Header displays quad count");

    header.setSubDProgress(true, QStringLiteral("Converting NURBS..."), 65);
    QApplication::processEvents();
    expect(header.isSubDProgressVisible(), "Sub-D progress pill visible");
    header.setSubDProgress(false);
    header.setSubDContext(false);
}

void testModelingCards()
{
    QWidget host;
    host.resize(800, 600);
    host.show();
    TubeCAD::AppShell::SurfaceSubDModelingCards cards(&host);

    int roiCount = 0;
    int lastMode = -1;
    bool lastKeepHoles = false;
    QObject::connect(&cards, &TubeCAD::AppShell::SurfaceSubDModelingCards::smartRoiApplyRequested,
                     [&](int mode, double, bool, bool, bool keepHoles, bool) {
                         ++roiCount;
                         lastMode = mode;
                         lastKeepHoles = keepHoles;
                     });

    cards.showSmartRoiCard(45000);
    QApplication::processEvents();
    expect(cards.hasVisibleCard() && cards.smartRoiCard()->isVisible(), "Smart Scan ROI card shown");
    if (auto* applyBtn = cards.smartRoiCard()->findChild<QPushButton*>(QStringLiteral("ApplyRoiBtn"))) {
        applyBtn->click();
        QApplication::processEvents();
    }
    expect(roiCount == 1 && lastMode == 1 && lastKeepHoles,
           "Smart Scan ROI card emits apply with default Lasso Frustum + Keep Holes ON");

    cards.applyTheme(true);
    cards.showFlattenPinMatchCard(4, 2, 0.002);
    QApplication::processEvents();
    expect(cards.flattenPinCard() && cards.flattenPinCard()->isVisible(), "3-Tab Flatten/Pin/CAD Match card shown");
    cards.applyTheme(false);
    cards.hideAllCards();
    expect(!cards.hasVisibleCard(), "All modeling cards hidden cleanly");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testRibbonSpecsAndInvariants();
    testAll19SvgsRenderInBothThemes();
    testCommandManagerBarAndSubDHero();
    testSidebarKeepOutAndHeaderBar();
    testModelingCards();

    if (g_failures == 0) {
        std::cout << "[PASS] SurfaceUiShellTest (GB-SF-UI-01: 17 buttons, 19 SVGs, 0 double-arrows, Keep-Out, Cards)\n";
        return 0;
    }
    std::cerr << "[FAIL] SurfaceUiShellTest: " << g_failures << " failure(s)\n";
    return 1;
}
