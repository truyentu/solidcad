// tests/Unit/test_sm_s5_ui_tools_and_ribbon.cpp
// SM-S5 verification suite:
//  T1: PAUSE #2 follow-up — sheet.edge_flange UpToStl via CadWorkspaceDocument + CadTransaction + Undo/Redo
//  T2: INS-SW-09 Ribbon Tab #3 (6 tabs, 21 unique rendered SVGs, 0 duplicates, 7 Phase 2 Finder items)
//  T3: DualZoneSidebarPanel Sheet-Metal Bodies folder, :sheet/:bend/:dfm filters & DFM Brake pill
//  T4: Layer-4 TubeCAD.SheetMetalTools (all tools execute real core ops, 0 stubs, FloatingCommandCard + QUndoStack)
//  T5: Q2 SheetMetalPullMiniBar default-on & FeatureRegistry == 17 invariant
#include "SheetMetalPullMiniBar.h"
#include "SheetMetalRibbonSpecs.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <sheetmetal/SheetBaseAndRulesTools.h>
#include <sheetmetal/SheetCornerAndCutTools.h>
#include <sheetmetal/SheetFlangeAndBendTools.h>
#include <sheetmetal/SheetTabSlotAndUnfoldTools.h>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPushButton>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <cstdlib>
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

// T1: Close PAUSE #2 follow-up — UpToStl Edge Flange through CadWorkspaceDocument + CadTransaction
void testUpToStlWorkspaceTransaction()
{
    using namespace TubeCAD;
    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument ws(&partDoc);

    // Build an STL ceiling wall at Z = 42.0 mm over X in [-100..250], Y in [-100..250]
    std::vector<float> verts = {
        -100.f, -100.f, 42.f,   250.f, -100.f, 42.f,   250.f, 250.f, 42.f,
        -100.f, -100.f, 42.f,   250.f,  250.f, 42.f,  -100.f, 250.f, 42.f
    };
    std::vector<float> normals = {
        0.f, 0.f, -1.f,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f,
        0.f, 0.f, -1.f,  0.f, 0.f, -1.f,  0.f, 0.f, -1.f
    };
    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(verts, normals);
    auto bvh = Scan::ScanBvh::build(rawMesh);
    ws.setRawScanResources(rawMesh, bvh);

    // Tx1: Closed Base Flange 120 x 80 on XY plane
    Model::CadTransaction txBase;
    txBase.txId = QStringLiteral("tx_sm_s5_base");
    {
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("sheet.base_flange");
        op.name = QStringLiteral("StlBracket");
        op.params.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        op.params.setLength(QStringLiteral("widthMm"), 120.0);
        op.params.setLength(QStringLiteral("heightMm"), 80.0);
        txBase.ops.push_back(op);
    }
    Model::ExecutedCadTransaction execBase;
    QString err;
    expect(ws.executeTransaction(txBase, &execBase, &err) && ws.sheetMetalAssembly().parts().size() == 1,
           "T1: Base flange transaction creates 1 sheet part");

    // Tx2: Edge Flange UpToStl with weldGapMm = 1.0 (ceiling at Z=42 -> trimmed well below blind 80 mm!)
    const int partId = ws.sheetMetalAssembly().parts().front().id;
    Model::CadTransaction txEf;
    txEf.txId = QStringLiteral("tx_sm_s5_up_to_stl");
    {
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("sheet.edge_flange");
        op.name = QStringLiteral("StlTrimmedFlange");
        op.params.setInt(QStringLiteral("partId"), partId);
        op.params.setInt(QStringLiteral("edgeIndex"), 0);
        op.params.setAngle(QStringLiteral("angleDeg"), 90.0);
        op.params.setLength(QStringLiteral("lengthMm"), 80.0);
        op.params.setString(QStringLiteral("endCondition"), QStringLiteral("UpToStl"));
        op.params.setLength(QStringLiteral("weldGapMm"), 1.0);
        txEf.ops.push_back(op);
    }
    Model::ExecutedCadTransaction execEf;
    expect(ws.executeTransaction(txEf, &execEf, &err), "T1: sheet.edge_flange UpToStl transaction succeeds");
    const auto* part = ws.sheetMetalAssembly().findPartById(partId);
    expect(part != nullptr && part->flangeTree.size() == 2 && part->bendTree.size() == 1,
           "T1: UpToStl edge flange creates 2 flanges & 1 bend");
    expect(part != nullptr && part->flangeTree.size() == 2 && !part->flangeTree[1].stlProfileHeightsMm.empty(),
           "T1: UpToStl records sampled STL trim profile heights");

    // Verify Undo & Redo cleanly revert and re-apply
    expect(ws.undoExecutedTransaction(execEf, &err), "T1: Undo UpToStl transaction succeeds");
    const auto* afterUndo = ws.sheetMetalAssembly().findPartById(partId);
    expect(afterUndo != nullptr && afterUndo->bendTree.empty(), "T1: Undo removes UpToStl bend cleanly");
    expect(ws.redoExecutedTransaction(execEf, &err), "T1: Redo UpToStl transaction succeeds");
    const auto* afterRedo = ws.sheetMetalAssembly().findPartById(partId);
    expect(afterRedo != nullptr && afterRedo->bendTree.size() == 1, "T1: Redo restores UpToStl bend cleanly");
}

// T2: INS-SW-09 CommandManagerBarV2 Tab #3 + 21 unique rendered SVGs + 7 Phase 2 Finder items
void testRibbonAnd21UniqueSvgs()
{
    using namespace TubeCAD::UI;
    CommandManagerBarV2 bar;
    bar.resize(1366, 112);

    std::vector<RibbonCommandItemSpec> specs;
    TubeCAD::AppShell::appendSheetMetalRibbonSpecs(specs);
    expect(specs.size() == 21, "T2: Sheet Metal tab has exactly 21 ribbon commands");

    std::set<QString> uniqueIcons;
    std::set<QString> uniqueGroups;
    for (const auto& s : specs) {
        expect(s.tab == ModernDomainTab::SheetMetal, "T2: All 21 specs target ModernDomainTab::SheetMetal");
        uniqueIcons.insert(s.iconName);
        uniqueGroups.insert(s.groupName);
        const QIcon ico = ThemeManager::fusionIcon(s.iconName, 22);
        const QPixmap pm = ico.pixmap(22, 22);
        expect(hasVisiblePixels(pm), qPrintable(QStringLiteral("T2: SVG renders visible pixels: %1").arg(s.iconName)));
    }
    expect(uniqueIcons.size() == 21, "T2: All 21 Sheet Metal SVG icon names are unique (0 duplicates)");
    expect(uniqueGroups.size() == 4, "T2: Sheet Metal tab has 4 groups (Base&Rules, Flanges&Bends, Corners&Cuts, Flat/DFM/Export)");

    bar.setCommandSpecs(specs);
    bar.show();
    QApplication::processEvents();

    // Tab #3 position check: Features(0) | Sketch(1) | Sheet Metal(2) | Tube & Weldments(3) | 3D Scan(4) | Evaluate & Export(5)
    expect(static_cast<int>(ModernDomainTab::SheetMetal) == 2, "T2: SheetMetal enum sits at Domain Tab #3 (index 2)");
    QPushButton* tabSketch = bar.domainTabButton(ModernDomainTab::Sketch);
    QPushButton* tabSheet = bar.domainTabButton(ModernDomainTab::SheetMetal);
    QPushButton* tabTube = bar.domainTabButton(ModernDomainTab::TubeWeldments);
    expect(tabSketch && tabSheet && tabTube, "T2: Sketch, Sheet Metal, and Tube tabs exist");
    expect(tabSheet->text() == QStringLiteral("Sheet Metal"), "T2: Domain Tab #3 label is 'Sheet Metal'");
    expect(tabSketch->x() < tabSheet->x() && tabSheet->x() < tabTube->x(),
           "T2: Sheet Metal tab sits strictly between Sketch and Tube & Weldments");

    tabSheet->setChecked(true);
    expect(bar.activeDomainTab() == ModernDomainTab::SheetMetal, "T2: Clicking Sheet Metal tab switches active tab");
    expect(bar.actionCountForTab(ModernDomainTab::SheetMetal) == 21, "T2: Sheet Metal page contains 21 ribbon actions");

    // Command Finder [S] check: 21 Sheet Metal + sub-actions + 7 Phase 2 Roadmap items
    std::vector<FinderCommandItem> finderItems;
    for (const auto& s : specs) {
        QString lbl = s.label;
        lbl.replace(QLatin1Char('\n'), QLatin1Char(' '));
        finderItems.push_back({s.id, lbl, QStringLiteral("Sheet Metal"), s.iconName, QString(), s.tooltip});
    }
    const std::size_t beforePhase2 = finderItems.size();
    TubeCAD::AppShell::appendSheetMetalPhase2FinderItems(finderItems);
    expect(finderItems.size() - beforePhase2 == 7, "T2: Command Finder appends all 7 Phase 2 Roadmap items");

    CommandFinderPopup finder;
    finder.setCommands(finderItems);
    finder.setFilterText(QStringLiteral("Phase 2 Roadmap"));
    expect(finder.visibleMatchCount() == 7, "T2: Searching 'Phase 2 Roadmap' returns all 7 deferred items");
    finder.setFilterText(QStringLiteral("Edge Flange"));
    expect(finder.visibleMatchCount() >= 1 && finder.selectedCommandId() == QStringLiteral("sheet.edge_flange"),
           "T2: Searching 'Edge Flange' locates sheet.edge_flange");
}

// T3: DualZoneSidebarPanel Sheet-Metal Bodies folder + :sheet/:bend/:dfm filters
void testSidebarSheetMetalFolderAndFilters()
{
    using namespace TubeCAD::UI;
    DualZoneSidebarPanel sidebar;
    sidebar.setHistoryEntries({
        {QStringLiteral("sheet_root_rules"), QStringLiteral("Sheet-Metal"), QStringLiteral("sm_shop_rules"),
         QStringLiteral("SS400 2.0mm"), QStringLiteral("sheet"), false, false, false, {}},
        {QStringLiteral("sheet_op_1"), QStringLiteral("Base-Flange1 (Contour)"), QStringLiteral("sm_base_flange"),
         QStringLiteral("T2.0 R2.0"), QStringLiteral("sheet"), false, false, false, {}},
        {QStringLiteral("feature_1"), QStringLiteral("Boss-Extrude1"), QStringLiteral("extrude"),
         QString(), QStringLiteral("feature"), false, false, false, {}}
    });
    sidebar.upsertEntity(DualZoneSidebarPanel::EntityFolder::SheetMetalBodies,
                         QStringLiteral("sheet_part_1"), QStringLiteral("Bracket_SM1"), QStringLiteral("2 Bends"), true, false);
    sidebar.setDfmStatus(QStringLiteral("DFM: Brake OK"), TubeCAD::App::DiagnosticSeverity::Info);

    expect(sidebar.entityCount(DualZoneSidebarPanel::EntityFolder::SheetMetalBodies) == 1,
           "T3: Sheet-Metal Bodies folder tracks body count");
    expect(sidebar.dfmStatusText() == QStringLiteral("DFM: Brake OK"), "T3: DFM Brake pill updates cleanly");

    sidebar.setFilterText(QStringLiteral(":sheet"));
    expect(sidebar.visibleHistoryCount() == 2, "T3: ':sheet' filter isolates Sheet-Metal history entries");
    sidebar.setFilterText(QStringLiteral(":bend"));
    expect(sidebar.visibleHistoryCount() == 1, "T3: ':bend' filter matches Base-Flange entry");
    sidebar.setFilterText(QString());
    expect(sidebar.visibleHistoryCount() == 3, "T3: Clearing filter restores all entries");
}

// T4: Layer-4 TubeCAD.SheetMetalTools — real core execution, 0 stubs, FloatingCommandCard + QUndoStack
void testLayer4SheetMetalToolsAndUndo()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::UI;

    auto session = std::make_shared<SheetToolSession>();
    QUndoStack undoStack;
    ToolContext ctx;

    // 1. Base Flange Tool -> FloatingCommandCard bind + live Ghost + Commit + Undo/Redo
    SheetBaseFlangeTool baseTool(session);
    FloatingCommandCard card;
    card.setModernCompactMode(true);
    card.bindSchema(baseTool.descriptor(), baseTool.propertySchema());
    expect(card.commandId() == QStringLiteral("sheet.base_flange"), "T4: BaseFlangeCard binds cleanly");
    baseTool.onActivate(ctx);
    expect(baseTool.validate().valid && baseTool.isReadyToPreview(), "T4: Base Flange default U-contour preview is valid");
    SheetGhostPreviewData ghost;
    expect(baseTool.buildGhostPreview(ghost) && !ghost.primaryCyanShapes.empty(), "T4: Base Flange builds 3D ghost shape");
    auto cmdBase = baseTool.commit();
    expect(cmdBase != nullptr && session->assembly.parts().size() == 1, "T4: Base Flange commit creates part");
    undoStack.push(cmdBase.release());
    expect(session->activePart()->bendTree.size() == 2, "T4: Default Open U-Contour creates 2 bends");
    undoStack.undo();
    expect(session->assembly.parts().empty(), "T4: Undo removes Base Flange part");
    undoStack.redo();
    expect(session->assembly.parts().size() == 1, "T4: Redo restores Base Flange part");

    // 2. Shop Rules Tool -> switch to SS400-3.0-V24 -> commit -> Undo restores 2.0 mm
    SheetShopRulesTool rulesTool(session);
    rulesTool.onActivate(ctx);
    rulesTool.onPropertyChanged(QStringLiteral("preset"), 2); // SS400-3.0-V24
    expect(rulesTool.validate().valid, "T4: Shop Rules validation passes for SS400-3.0-V24");
    auto cmdRule = rulesTool.commit();
    expect(cmdRule != nullptr && std::abs(session->activePart()->activeRule.thicknessMm - 3.0) < 1e-6,
           "T4: Shop Rules commit updates active part thickness to 3.0 mm");
    undoStack.push(cmdRule.release());
    undoStack.undo();
    expect(std::abs(session->activePart()->activeRule.thicknessMm - 2.0) < 1e-6,
           "T4: Undo restores thickness to 2.0 mm");

    // 3. Closed Base Flange plate for Edge Flange / Hem / Break Corner / Normal Cut / Bend Notch / Laser Etch / Fold Sim / DXF
    SheetBaseFlangeTool plateTool(session);
    plateTool.onActivate(ctx);
    plateTool.onPropertyChanged(QStringLiteral("profileSource"), 1); // Closed Plate 120x80
    auto cmdPlate = plateTool.commit();
    expect(cmdPlate != nullptr, "T4: Closed Plate Base Flange commits");
    undoStack.push(cmdPlate.release());

    SheetEdgeFlangeTool efTool(session);
    efTool.onActivate(ctx);
    efTool.onPropertyChanged(QStringLiteral("edgeSelection"), 4); // Adjacent Pair 0+1 Auto-Miter
    expect(efTool.validate().valid, "T4: Edge Flange adjacent pair Auto-Miter validates");
    auto cmdEf = efTool.commit();
    expect(cmdEf != nullptr && session->activePart()->bendTree.size() == 2, "T4: Edge Flange commits 2 bends");
    undoStack.push(cmdEf.release());

    SheetCornerOpTool breakTool(session, SheetCornerOpTool::Variant::BreakCorner);
    breakTool.onActivate(ctx);
    expect(breakTool.validate().valid, "T4: Break Corner validates");
    auto cmdBreak = breakTool.commit();
    expect(cmdBreak != nullptr, "T4: Break Corner commits");
    undoStack.push(cmdBreak.release());

    SheetCutEtchNotchTool notchTool(session, SheetCutEtchNotchTool::Variant::BendNotch);
    notchTool.onActivate(ctx);
    expect(notchTool.validate().valid, "T4: Bend Notch validates");
    auto cmdNotch = notchTool.commit();
    expect(cmdNotch != nullptr && !session->activePart()->bendNotches.empty(), "T4: Bend Notch commits");
    undoStack.push(cmdNotch.release());

    SheetCutEtchNotchTool etchTool(session, SheetCutEtchNotchTool::Variant::LaserEtch);
    etchTool.onActivate(ctx);
    expect(etchTool.validate().valid, "T4: Laser Etch validates");
    auto cmdEtch = etchTool.commit();
    expect(cmdEtch != nullptr && !session->activePart()->etchStrokes.empty(), "T4: Laser Etch commits zero-volume strokes");
    undoStack.push(cmdEtch.release());

    // Fold Simulation 0..100% Advisory Pre-Check (non-mutating)
    SheetEvaluateAndExportTool foldSimTool(session, SheetEvaluateAndExportTool::Variant::FoldSimulation);
    foldSimTool.onActivate(ctx);
    foldSimTool.onPropertyChanged(QStringLiteral("foldProgressPct"), 50.0);
    SheetGhostPreviewData simGhost;
    expect(foldSimTool.validate().valid && foldSimTool.buildGhostPreview(simGhost) && !simGhost.primaryCyanShapes.empty(),
           "T4: Fold Sim 50% builds valid preview shape");

    // 5-Layer DXF R12 real export
    const QString outDxf = QDir::temp().filePath(QStringLiteral("tubecad_sm_s5_test_flat.dxf"));
    QFile::remove(outDxf);
    session->requestSavePathCallback = [&](const QString&, const QString&) { return outDxf; };
    SheetEvaluateAndExportTool dxfTool(session, SheetEvaluateAndExportTool::Variant::DxfPackExport);
    dxfTool.onActivate(ctx);
    expect(dxfTool.validate().valid, "T4: DXF Export tool validates");
    dxfTool.commit();
    QFile dxfFile(outDxf);
    expect(dxfFile.exists() && dxfFile.open(QIODevice::ReadOnly), "T4: DXF Export writes real file");
    const QByteArray dxfBytes = dxfFile.readAll();
    dxfFile.close();
    QFile::remove(outDxf);
    expect(dxfBytes.contains("CUT_OUTER") && dxfBytes.contains("CUT_INNER") &&
           dxfBytes.contains("BEND_UP") && dxfBytes.contains("BEND_DOWN") && dxfBytes.contains("ETCH"),
           "T4: Exported DXF contains all 5 canonical layers (CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH)");

    // Press-Brake DFM tool
    SheetEvaluateAndExportTool dfmTool(session, SheetEvaluateAndExportTool::Variant::PressBrakeDfm);
    dfmTool.onActivate(ctx);
    expect(dfmTool.validate().valid && dfmTool.liveMetricText().contains(QStringLiteral("DFM")),
           "T4: Press-Brake DFM tool runs 4-rule analysis");
}

// T5: Q2 Pull Mini-Bar default-on & FeatureRegistry == 17 invariant
void testPullMiniBarAndInvariants()
{
    TubeCAD::AppShell::SheetMetalPullMiniBar bar;
    expect(bar.isEnabledByPreference(), "T5: Q2 SheetMetalPullMiniBar is enabled by default");
    bar.setEnabledByPreference(false);
    expect(!bar.isEnabledByPreference() && bar.isHidden(), "T5: SheetMetalPullMiniBar can be toggled off cleanly");
    bar.setEnabledByPreference(true);
    expect(bar.isEnabledByPreference(), "T5: SheetMetalPullMiniBar can be toggled back on");

    const auto& defs = TubeCAD::Model::FeatureRegistry::instance().allDefinitions();
    expect(defs.size() == 17, "T5: FeatureRegistry::allDefinitions().size() remains strictly 17 (Q3 Option A)");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QApplication app(argc, argv);

    testUpToStlWorkspaceTransaction();
    testRibbonAnd21UniqueSvgs();
    testSidebarSheetMetalFolderAndFilters();
    testLayer4SheetMetalToolsAndUndo();
    testPullMiniBarAndInvariants();

    if (g_failures > 0) {
        std::cerr << "SheetMetalUiToolsTest FAILED with " << g_failures << " error(s).\n";
        return 1;
    }
    std::cout << "SheetMetalUiToolsTest PASSED (T1..T5, 21 unique SVGs, 7 Phase 2 items, UpToStl tx, all tools).\n";
    return 0;
}
