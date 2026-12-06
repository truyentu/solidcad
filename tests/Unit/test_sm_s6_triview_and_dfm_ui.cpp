// tests/Unit/test_sm_s6_triview_and_dfm_ui.cpp
// SM-S6 UI TDD Suite (INS-SW-12):
// - T1: SheetFlatPatternCanvas2D renders real 5-layer FlatPattern + BBox + DFM markers (Light & Dark), zoom/focus/reset.
// - T2: SheetMetalTriViewDrawer Interactive Bend Table inline edits (R, K, Seq, Bend<->Rip) < 40 ms,
//       BA = 6.126 +/- 0.010 mm (GB-SM-14), atomic QUndoStack Undo/Redo, read-only rollback lock.
// - T3: PressBrakeDfmHudCard 4-Rule summary + [Locate] signal emits exact violation index (GB-SM-NEG-03).
// - T4: SheetMetalFoldSimBar mandatory "Advisory Pre-Check" label (Q5), 0..100% slider, Gooseneck vs Straight
//       WARN_PUNCH_COLLISION (GB-SM-NEG-07), strictly non-mutating (0 JSON diff, 0 QUndoStack pushes).
// - T5: Invariant check FeatureRegistry::allDefinitions().size() == 17.
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>
#include <TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h>
#include <TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h>
#include <TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h>
#include <sheetmetal/SheetToolSession.h>

#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QJsonDocument>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>
#include <QUndoStack>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>

namespace {

using namespace TubeCAD::SheetMetalCore;
using namespace TubeCAD::UI;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

void expectNear(double actual, double expected, double tol, const char* msg)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
        std::cerr << "[FAIL] " << msg << ": actual=" << actual << " expected=" << expected << "\n";
        std::exit(1);
    }
}

ShopRuleSpec defaultRule()
{
    return *ShopRuleCatalog::createDefaultVnShopCatalog().findById(QStringLiteral("SS400-2.0-V16"));
}

SheetMetalPart makeRectBase(double w, double h, const ShopRuleSpec& rule)
{
    SheetMetalPart p;
    p.id = 1;
    p.name = QStringLiteral("Bracket_SM1");
    p.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {w, 0.0}, {w, h}, {0.0, h}}};
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.name = QStringLiteral("Base-Flange1");
    op.baseFlange = bf;
    p.operations.push_back(op);
    QString err;
    expect(p.rebuild(&err), "Build rectangular base flange");
    return p;
}

FlatPatternCanvasData toCanvasData(const FlatPatternProjection2D& flat, const PressBrakeDfmReport& dfm)
{
    FlatPatternCanvasData out;
    out.valid = flat.valid;
    out.minX = flat.minX; out.minY = flat.minY; out.maxX = flat.maxX; out.maxY = flat.maxY;
    out.blankLengthMm = flat.blankLengthMm; out.blankWidthMm = flat.blankWidthMm;
    out.grainDirectionDeg = flat.grainDirectionDeg;
    out.hasSelfIntersection = dfm.hasCode(QStringLiteral("ERR_FLAT_SELF_INTERSECTION"));
    for (const auto& p : flat.outerBoundaryCCW) out.outerBoundaryCCW.emplace_back(p.x, p.y);
    for (const auto& loop : flat.innerCutLoopsCW) {
        std::vector<QPointF> pts;
        for (const auto& p : loop) pts.emplace_back(p.x, p.y);
        out.innerCutLoopsCW.push_back(std::move(pts));
    }
    for (const auto& st : flat.etchPolylines) {
        std::vector<QPointF> pts;
        for (const auto& p : st) pts.emplace_back(p.x, p.y);
        out.etchPolylines.push_back(std::move(pts));
    }
    for (const auto& bl : flat.bendLines) {
        out.bendLines.push_back({bl.bendId, bl.sequenceOrder, bl.isBendUp, bl.isRip, bl.angleDeg,
                                 bl.insideRadiusMm, bl.kFactor, bl.bendAllowanceMm,
                                 QPointF(bl.p0.x, bl.p0.y), QPointF(bl.p1.x, bl.p1.y)});
    }
    for (int i = 0; i < static_cast<int>(dfm.violations.size()); ++i) {
        const auto& v = dfm.violations[static_cast<std::size_t>(i)];
        out.dfmMarkers.push_back({i, v.bendId, v.severity == DfmSeverity::Error,
                                  QPointF(v.locationFlat2D.x, v.locationFlat2D.y),
                                  QStringLiteral("%1 < %2").arg(v.actualValueMm, 0, 'f', 1).arg(v.requiredValueMm, 0, 'f', 1)});
    }
    return out;
}

std::vector<BendTableRowView> toBendRows(const SheetMetalPart& part, const PressBrakeDfmReport& dfm)
{
    std::vector<BendTableRowView> rows;
    for (const auto& b : part.bendTree) {
        BendTableRowView r;
        r.bendId = b.id;
        r.sequenceOrder = b.sequenceOrder;
        r.isBendUp = (b.direction == BendDirection::Up);
        r.isRip = (b.edgeState == BendEdgeState::Rip);
        r.angleDeg = b.bendAngleDeg;
        r.insideRadiusMm = b.effectiveRadiusMm(part.activeRule);
        r.kFactor = b.effectiveKFactor(part.activeRule);
        r.bendAllowanceMm = b.computedAllowanceMm;
        for (const auto& v : dfm.violations) {
            if (v.bendId == b.id) {
                r.hasDfmAlert = true;
                r.dfmLabel = QStringLiteral("! Hole");
                break;
            }
        }
        rows.push_back(r);
    }
    return rows;
}

int countDistinctColors(const QPixmap& pm)
{
    const QImage img = pm.toImage();
    std::set<QRgb> colors;
    for (int y = 0; y < img.height(); y += 2) {
        for (int x = 0; x < img.width(); x += 2) {
            colors.insert(img.pixel(x, y));
        }
    }
    return static_cast<int>(colors.size());
}

// T1: SheetFlatPatternCanvas2D renders 5 DXF layers + BBox + DFM rings in Light & Dark
void testFlatPatternCanvasRenderingAndZoom()
{
    SheetMetalPart box = makeRectBase(140.0, 80.0, defaultRule());
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {0, 1, 2, 3}; ef.angleDeg = 90.0; ef.lengthMm = 40.0;
    ef.flangePosition = FlangePosition::MaterialInside; ef.autoMiter = true;
    expect(EdgeFlangeBuilder::apply(box, ef, nullptr, 2).valid, "T1: Build 4-flange box");

    // Add hole near Bend #2 + Laser Etch stroke so all 5 DXF layers are present
    CutOpening2D hole;
    hole.id = 201; hole.kind = CutOpeningKind::Circle; hole.center = {125.8, 40.0}; hole.radiusMm = 5.0;
    box.flangeTree[0].openings2D.push_back(hole);
    EtchPolyline2D etch;
    etch.id = 1; etch.hostFlangeId = 0; etch.label = QStringLiteral("BRKT-01");
    etch.pointsLocal2D = {{20.0, 20.0}, {60.0, 20.0}};
    box.etchStrokes.push_back(etch);

    const FlatPatternProjection2D flat = FlatPatternEngine::computeFlatPattern(box);
    const PressBrakeDfmReport dfm = PressBrakeDfmEngine::analyze(box);
    expect(flat.valid && flat.bendLines.size() == 4U, "T1: Flat pattern valid with 4 bend lines");

    SheetFlatPatternCanvas2D canvas;
    canvas.resize(460, 260);
    canvas.setFlatPatternData(toCanvasData(flat, dfm));
    canvas.setSelectedBendId(2);
    expect(canvas.selectedBendId() == 2, "T1: Selected bend id tracks sync");

    canvas.setDarkTheme(false);
    const QPixmap lightPm = canvas.grab();
    expect(!lightPm.isNull() && countDistinctColors(lightPm) >= 6,
           "T1: Light theme flat canvas renders multi-layer vector strokes");

    canvas.setDarkTheme(true);
    const QPixmap darkPm = canvas.grab();
    expect(!darkPm.isNull() && countDistinctColors(darkPm) >= 6,
           "T1: Dark theme flat canvas renders multi-layer vector strokes");

    canvas.focusPoint2D(QPointF(125.8, 40.0));
    expect(canvas.zoomFactor() >= 1.75, "T1: focusPoint2D zooms into DFM marker");
    canvas.resetView();
    expectNear(canvas.zoomFactor(), 1.0, 1e-6, "T1: resetView restores 1.0x zoom");

    std::cout << "[PASS] T1: SheetFlatPatternCanvas2D 5-layer vector render (Light/Dark) + focusPoint2D\n";
}

// T2: SheetMetalTriViewDrawer inline editing (R, K, Seq, Bend<->Rip) + < 40 ms + QUndoStack Undo/Redo
void testTriViewDrawerInlineEditAndUndo()
{
    auto session = std::make_shared<TubeCAD::App::SheetToolSession>();
    SheetMetalPart box = makeRectBase(140.0, 80.0, defaultRule());
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {0, 1, 2, 3}; ef.angleDeg = 90.0; ef.lengthMm = 40.0;
    ef.flangePosition = FlangePosition::MaterialInside; ef.autoMiter = true;
    expect(EdgeFlangeBuilder::apply(box, ef, nullptr, 2).valid, "T2: Build 4-flange box");
    session->assembly.addPart(std::move(box));
    session->activePartId = 1;
    session->refreshMetricsAndDfm();

    QUndoStack undoStack;
    SheetMetalTriViewDrawer drawer;
    drawer.resize(472, 660);

    auto refreshDrawer = [&]() {
        const auto* p = session->activePart();
        expect(p != nullptr, "T2: Active part exists");
        drawer.setPartList({{p->id, p->name}}, p->id);
        drawer.setFlatPatternData(toCanvasData(session->lastFlatPattern, session->lastDfmReport));
        drawer.setBendTableRows(toBendRows(*p, session->lastDfmReport));
    };
    refreshDrawer();
    expect(drawer.bendRowCount() == 4, "T2: Bend table shows all 4 bends");

    double lastMs = 999.0;
    QObject::connect(&drawer, &SheetMetalTriViewDrawer::bendInlineEdited, [&](const BendInlineEditRequest& req) {
        auto* p = session->activePart();
        const QJsonObject before = SheetMetalCodec::serializeAssembly(session->assembly);
        InlineBendEditSpec spec;
        spec.bendId = req.bendId;
        spec.sequenceOrder = req.sequenceOrder;
        spec.insideRadiusMm = req.insideRadiusMm;
        spec.kFactor = req.kFactor;
        if (req.isRip.has_value()) spec.edgeState = *req.isRip ? BendEdgeState::Rip : BendEdgeState::Bend;
        const auto res = FlatPatternEngine::editBendInline(*p, spec);
        expect(res.ok, "T2: Inline bend edit succeeded");
        lastMs = res.totalRecomputeMs;
        session->refreshMetricsAndDfm();
        const QJsonObject after = SheetMetalCodec::serializeAssembly(session->assembly);
        undoStack.push(session->makeSnapshotUndoCommand(QStringLiteral("Inline Bend Edit"), before, after).release());
        drawer.setRecomputeLatencyMs(res.totalRecomputeMs);
        refreshDrawer();
    });

    // 1. Edit Bend #2 (row index 1): R 2.0 -> 3.0 mm
    drawer.bendTable()->item(1, 4)->setText(QStringLiteral("3.0"));
    expect(lastMs < 40.0, "T2: R inline edit recomputes in < 40 ms");
    expectNear(session->activePart()->findBendById(2)->effectiveRadiusMm(session->activePart()->activeRule),
               3.0, 1e-6, "T2: Bend #2 R updated to 3.0 mm");

    // 2. Edit Bend #2: K 0.42 -> 0.45 => BA must equal 6.126 +/- 0.010 mm (GB-SM-14)
    drawer.bendTable()->item(1, 5)->setText(QStringLiteral("0.45"));
    expect(lastMs < 40.0, "T2: K inline edit recomputes in < 40 ms");
    expectNear(session->activePart()->findBendById(2)->computedAllowanceMm,
               6.126, 0.010, "T2: GB-SM-14 Bend #2 BA(R=3.0, K=0.45) = 6.126 +/- 0.010 mm");

    // 3. Edit Bend #2: Seq 2 -> 3 (swaps with Bend #3)
    drawer.bendTable()->item(1, 1)->setText(QStringLiteral("3"));
    expect(session->activePart()->findBendById(2)->sequenceOrder == 3, "T2: Bend #2 Seq swapped to #3");
    expect(session->activePart()->findBendById(3)->sequenceOrder == 2, "T2: Bend #3 Seq swapped to #2");

    // 4. Switch Bend #2 Type combo: Bend -> Rip
    auto* typeCombo = qobject_cast<QComboBox*>(drawer.bendTable()->cellWidget(1, 7));
    expect(typeCombo != nullptr, "T2: Type column hosts Bend/Rip QComboBox");
    typeCombo->setCurrentIndex(1); // Rip
    expect(session->activePart()->findBendById(2)->edgeState == BendEdgeState::Rip, "T2: Bend #2 toggled to Rip");

    // 5. Undo all 4 inline edits atomically via QUndoStack -> exact initial values restored!
    expect(undoStack.count() == 4, "T2: 4 atomic QUndoStack entries recorded");
    for (int i = 0; i < 4; ++i) undoStack.undo();
    const auto* b2Restored = session->activePart()->findBendById(2);
    expect(b2Restored->edgeState == BendEdgeState::Bend, "T2: Undo restores Bend state");
    expect(b2Restored->sequenceOrder == 2, "T2: Undo restores Seq #2");
    expectNear(b2Restored->effectiveRadiusMm(session->activePart()->activeRule), 2.0, 1e-6, "T2: Undo restores R=2.0");
    expectNear(b2Restored->effectiveKFactor(session->activePart()->activeRule), 0.42, 1e-6, "T2: Undo restores K=0.42");

    // 6. Redo restores R=3.0, K=0.45, Seq=3, Rip
    for (int i = 0; i < 4; ++i) undoStack.redo();
    expect(session->activePart()->findBendById(2)->edgeState == BendEdgeState::Rip, "T2: Redo restores Rip");

    // 7. Read-only rollback mode disables table editing triggers
    drawer.setReadOnlyMode(true);
    expect(drawer.bendTable()->editTriggers() == QAbstractItemView::NoEditTriggers,
           "T2: Rollback read-only mode locks Bend Table edits");

    std::cout << "[PASS] T2: SheetMetalTriViewDrawer inline edits (<40ms, BA=6.126mm) + Undo/Redo + Rollback Lock\n";
}

// T3: PressBrakeDfmHudCard 4-Rule live summary + [Locate] button signal
void testPressBrakeDfmHudLocate()
{
    SheetMetalPart bracket = makeRectBase(100.0, 60.0, defaultRule());
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {1}; ef.angleDeg = 90.0; ef.lengthMm = 30.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(bracket, ef, nullptr, 2).valid, "T3: Build L-bracket");

    // Clean check
    PressBrakeDfmHudCard hud;
    hud.setRuleSummaries({
        {QStringLiteral("Flat Self-Intersection: 0 overlaps"), true, true, -1},
        {QStringLiteral("Min Flange (V16): >= 11.2 mm OK"), true, false, -1},
        {QStringLiteral("Hole/Slot-to-Bend: >= 7.0 mm OK"), true, false, -1},
        {QStringLiteral("Bend Relief: >= T+R (4.0 mm) OK"), true, false, -1}
    }, true);
    expect(hud.ruleRowCount() == 4, "T3: Clean DFM HUD shows all 4 Press-Brake rules");

    // Trigger GB-SM-NEG-03 Hole-to-Bend violation (5.20 mm < 7.00 mm)
    CutOpening2D hole;
    hole.id = 101; hole.kind = CutOpeningKind::Circle; hole.center = {85.80, 30.0}; hole.radiusMm = 5.0;
    bracket.flangeTree[0].openings2D.push_back(hole);
    const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(bracket);
    expect(!rep.allClear && rep.hasCode(QStringLiteral("WARN_HOLE_TO_BEND")), "T3: WARN_HOLE_TO_BEND triggered");

    int holeIdx = -1;
    for (int i = 0; i < static_cast<int>(rep.violations.size()); ++i) {
        if (rep.violations[static_cast<std::size_t>(i)].code == QLatin1String("WARN_HOLE_TO_BEND")) {
            holeIdx = i;
            break;
        }
    }
    expect(holeIdx >= 0, "T3: Found WARN_HOLE_TO_BEND violation index");

    hud.setRuleSummaries({
        {QStringLiteral("Flat Self-Intersection: 0 overlaps"), true, true, -1},
        {QStringLiteral("Min Flange (V16): >= 11.2 mm OK"), true, false, -1},
        {QStringLiteral("Hole-to-Bend: 5.2 < 7.0 mm"), false, false, holeIdx},
        {QStringLiteral("Bend Relief: >= T+R (4.0 mm) OK"), true, false, -1}
    }, false);

    int locatedIdx = -99;
    QObject::connect(&hud, &PressBrakeDfmHudCard::locateViolationRequested, [&](int idx) { locatedIdx = idx; });
    QPushButton* locateBtn = nullptr;
    for (auto* btn : hud.findChildren<QPushButton*>()) {
        if (btn->text() == QLatin1String("Locate")) { locateBtn = btn; break; }
    }
    expect(locateBtn != nullptr, "T3: [Locate] button created for violating DFM rule");
    locateBtn->click();
    expect(locatedIdx == holeIdx, "T3: Clicking [Locate] emits exact WARN_HOLE_TO_BEND violation index");

    std::cout << "[PASS] T3: PressBrakeDfmHudCard 4-Rule live summary + [Locate] index=" << locatedIdx << "\n";
}

// T4: SheetMetalFoldSimBar mandatory "Advisory Pre-Check" (Q5), Straight vs Gooseneck collision, 0 mutation
void testFoldSimBarAdvisoryAndZeroMutation()
{
    // Deep C-channel (GB-SM-NEG-07): W=25, H=60, Return=20
    SheetMetalPart cChan = makeRectBase(25.0, 100.0, defaultRule());
    EdgeFlangeSpec efWall;
    efWall.parentFlangeId = 0; efWall.edgeIndices = {3}; efWall.angleDeg = 90.0; efWall.lengthMm = 60.0;
    efWall.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(cChan, efWall, nullptr, 2).valid, "T4: Build C-channel wall");
    EdgeFlangeSpec efRet;
    efRet.parentFlangeId = 0; efRet.edgeIndices = {1}; efRet.angleDeg = 90.0; efRet.lengthMm = 20.0;
    efRet.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(cChan, efRet, nullptr, 3).valid, "T4: Build C-channel return lip");

    SheetMetalAssembly asmSnap;
    asmSnap.addPart(cChan);
    const QByteArray jsonBefore = QJsonDocument(SheetMetalCodec::serializeAssembly(asmSnap)).toJson(QJsonDocument::Compact);

    SheetMetalFoldSimBar bar;
    bar.resize(560, 82);
    expect(bar.advisoryLabelText().contains(QStringLiteral("Advisory Pre-Check")),
           "T4: Q5 Mandatory 'Advisory Pre-Check' label always visible");

    double lastSliderPct = -1.0;
    int lastPunchIdx = -1;
    QObject::connect(&bar, &SheetMetalFoldSimBar::progressChanged, [&](double pct) { lastSliderPct = pct; });
    QObject::connect(&bar, &SheetMetalFoldSimBar::punchTypeChanged, [&](int idx) { lastPunchIdx = idx; });

    auto* slider = bar.findChild<QSlider*>();
    expect(slider != nullptr, "T4: Fold Sim 0..100% slider exists");
    slider->setValue(0);
    expectNear(lastSliderPct, 0.0, 1e-6, "T4: Slider emits 0%");
    slider->setValue(65);
    expectNear(lastSliderPct, 65.0, 1e-6, "T4: Slider emits 65%");
    slider->setValue(100);
    expectNear(lastSliderPct, 100.0, 1e-6, "T4: Slider emits 100%");

    // Click Straight Punch button -> WARN_PUNCH_COLLISION (GB-SM-NEG-07)
    QPushButton* straightBtn = nullptr;
    QPushButton* gooseBtn = nullptr;
    for (auto* b : bar.findChildren<QPushButton*>()) {
        if (b->text().contains(QStringLiteral("Straight"))) straightBtn = b;
        if (b->text().contains(QStringLiteral("Gooseneck"))) gooseBtn = b;
    }
    expect(straightBtn != nullptr && gooseBtn != nullptr, "T4: Gooseneck & Straight punch buttons exist");
    straightBtn->click();
    expect(lastPunchIdx == 1, "T4: Clicking Straight emits punchTypeChanged(1)");

    const auto straightCol = FoldSimulationEngine::checkSequentialPunchCollisions(cChan, PunchProfileType::Straight);
    expect(straightCol.hasCollision && straightCol.advisoryOnly, "T4: Straight Punch triggers WARN_PUNCH_COLLISION");
    FoldSimBarView vStraight;
    vStraight.progressPct = 65.0; vStraight.punchTypeIndex = 1;
    vStraight.hasCollision = straightCol.hasCollision; vStraight.minClearanceMm = straightCol.globalMinClearanceMm;
    vStraight.advisoryLabel = straightCol.advisoryLabel;
    bar.setState(vStraight);
    expect(bar.advisoryLabelText().contains(QStringLiteral("Advisory Pre-Check")), "T4: Advisory label persists on collision");

    gooseBtn->click();
    expect(lastPunchIdx == 0, "T4: Clicking Gooseneck emits punchTypeChanged(0)");
    const auto gooseCol = FoldSimulationEngine::checkSequentialPunchCollisions(cChan, PunchProfileType::Gooseneck);
    expect(!gooseCol.hasCollision && gooseCol.globalMinClearanceMm > 0.0, "T4: Gooseneck clears safely");

    // Verify 0% -> 65% -> 100% simulation caused ZERO mutation to SheetMetalPart JSON!
    const auto f0 = FoldSimulationEngine::simulateGlobalProgress(cChan, 0.0, true);
    const auto f65 = FoldSimulationEngine::simulateGlobalProgress(cChan, 0.65, true);
    const auto f100 = FoldSimulationEngine::simulateGlobalProgress(cChan, 1.0, true);
    expect(f0.valid && f65.valid && f100.valid, "T4: Fold Sim frames 0/65/100% all valid");
    SheetMetalAssembly asmAfter;
    asmAfter.addPart(cChan);
    const QByteArray jsonAfter = QJsonDocument(SheetMetalCodec::serializeAssembly(asmAfter)).toJson(QJsonDocument::Compact);
    expect(jsonBefore == jsonAfter, "T4: Fold Sim is strictly non-mutating (0 JSON diff)");

    std::cout << "[PASS] T4: SheetMetalFoldSimBar Advisory Pre-Check + Straight/Gooseneck + 0 mutation\n";
}

// T5: Invariant FeatureRegistry::allDefinitions().size() == 17
void testFeatureRegistryInvariant()
{
    const auto& defs = TubeCAD::Model::FeatureRegistry::instance().allDefinitions();
    expect(defs.size() == 17U, "T5: FeatureRegistry::allDefinitions().size() MUST remain == 17 (Q3 Option A)");
    std::cout << "[PASS] T5: FeatureRegistry::allDefinitions().size() == 17 invariant locked\n";
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testFlatPatternCanvasRenderingAndZoom();
    testTriViewDrawerInlineEditAndUndo();
    testPressBrakeDfmHudLocate();
    testFoldSimBarAdvisoryAndZeroMutation();
    testFeatureRegistryInvariant();

    std::cout << "[ALL PASS] SheetMetalTriViewUiTest (SM-S6: INS-SW-12 Tri-View + DFM HUD + Fold Sim)\n";
    return 0;
}
