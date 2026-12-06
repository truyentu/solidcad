// tests/Unit/test_command_registry_and_fsm.cpp
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/OnCanvasMiniBar.h>
#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QUndoStack>
#include <QWidget>

#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace TubeCAD::App;
using namespace TubeCAD::Viewer;
using namespace TubeCAD::UI;

bool approxEqual(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

struct MockMetrics {
    int modelValue = 0;
    int activateCount = 0;
    int commitCount = 0;
    int cancelCount = 0;
    bool failValidation = false;
    bool failCommit = false;
};

struct MockConfig {
    bool repeat = false;
    int requiredPicks = 2;
    int slot0Min = 1;
    bool slot0AutoAdvance = true;
    uint32_t slot1Mask = selectionMaskBit(SelectionCategory::BRepFace);
    std::function<void()> onCancelHook;
    ToolContext* savedCtx = nullptr;
};

class IncrementUndoCommand : public QUndoCommand {
public:
    IncrementUndoCommand(int& target, const QString& text) : QUndoCommand(text), m_target(target) {}
    void redo() override { ++m_target; }
    void undo() override { --m_target; }
private:
    int& m_target;
};

class MockTwoPickTool : public IInteractiveTool {
public:
    MockTwoPickTool(CommandDescriptor desc, MockMetrics& metrics, MockConfig cfg = {})
        : m_desc(std::move(desc)), m_metrics(metrics), m_cfg(std::move(cfg)) {}

    CommandDescriptor descriptor() const override { return m_desc; }
    PropertySchema propertySchema() const override {
        PropertySchema schema;
        schema.addField(PickSlotField{QStringLiteral("target"), QStringLiteral("Target Tube"),
            selectionMaskBit(SelectionCategory::TubeBody), m_cfg.slot0Min, m_cfg.slot0Min, m_cfg.slot0AutoAdvance});
        schema.addField(PickSlotField{QStringLiteral("cutter"), QStringLiteral("Cutter Face"),
            m_cfg.slot1Mask, 1, 1, true});
        schema.addField(NumericExprField{QStringLiteral("gap"), QStringLiteral("Gap"),
            QStringLiteral("mm"), 0.0, 50.0, 0.5, 0.0});
        return schema;
    }
    void onActivate(ToolContext& ctx) override {
        ++m_metrics.activateCount;
        m_picks = 0;
        if (m_cfg.savedCtx) *m_cfg.savedCtx = ctx;
        if (ctx.setPromptText) ctx.setPromptText(QStringLiteral("Pick target entity"));
    }
    void onEntityPicked(const PickHit&) override { ++m_picks; }
    void onPropertyChanged(const QString&, const PropertyValue&) override {}
    ValidationSummary validate() const override {
        return m_metrics.failValidation
            ? ValidationSummary::error(QStringLiteral("E_GEOM"), QStringLiteral("Invalid intersection"))
            : ValidationSummary::ok();
    }
    bool isReadyToPreview() const override { return m_picks >= m_cfg.requiredPicks; }
    std::unique_ptr<QUndoCommand> commit() override {
        ++m_metrics.commitCount;
        if (m_metrics.failCommit) {
            return nullptr;
        }
        return std::make_unique<IncrementUndoCommand>(m_metrics.modelValue, m_desc.label);
    }
    void onCancel() override {
        ++m_metrics.cancelCount;
        if (m_cfg.onCancelHook) m_cfg.onCancelHook();
    }
    bool continuousRepeat() const override { return m_cfg.repeat; }

private:
    CommandDescriptor m_desc;
    MockMetrics& m_metrics;
    MockConfig m_cfg;
    int m_picks = 0;
};

void pickPair(InteractionCoordinator& c) {
    c.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::TubeBody), 10, 0});
    c.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::BRepFace), 20, 1});
}

void testCommandRegistry() {
    CommandRegistry registry;
    MockMetrics metrics;
    CommandDescriptor d1{QStringLiteral("scan.import"), QStringLiteral("Import STL"), WorkflowTab::ScanPrep};
    CommandDescriptor d2{QStringLiteral("datum.plane"), QStringLiteral("Fit Plane"), WorkflowTab::DatumSTL};
    CommandDescriptor d3{QStringLiteral("tube.route"), QStringLiteral("Route Tube"), WorkflowTab::TubeFrame};
    CommandDescriptor d4{QStringLiteral("tube.notch"), QStringLiteral("Quick Notch"), WorkflowTab::TubeFrame};

    assert(registry.registerTool([&]() { return std::make_unique<MockTwoPickTool>(d1, metrics); }));
    assert(registry.registerTool(d2, [&]() { return std::make_unique<MockTwoPickTool>(d2, metrics); }));
    assert(registry.registerTool(d3, [&]() { return std::make_unique<MockTwoPickTool>(d3, metrics); }));
    assert(registry.registerTool(d4, [&]() { return std::make_unique<MockTwoPickTool>(d4, metrics); }));

    CommandDescriptor emptyDesc{QString(), QStringLiteral("Empty"), WorkflowTab::Solid3D};
    CommandDescriptor blankDesc{QStringLiteral("   "), QStringLiteral("Blank"), WorkflowTab::Solid3D};
    assert(!registry.registerTool(emptyDesc, [&]() { return std::make_unique<MockTwoPickTool>(emptyDesc, metrics); }));
    assert(!registry.registerTool(blankDesc, [&]() { return std::make_unique<MockTwoPickTool>(blankDesc, metrics); }));
    assert(!registry.registerTool(d1, ToolFactory{}));
    assert(!registry.registerTool(d1, [&]() { return std::make_unique<MockTwoPickTool>(d1, metrics); }));

    assert(registry.commandCount() == 4 && registry.hasCommand(QStringLiteral("tube.notch")));
    assert(!registry.hasCommand(QStringLiteral("nonexistent")));
    assert(registry.createTool(QStringLiteral("tube.route")) != nullptr);
    assert(registry.createTool(QStringLiteral("nonexistent")) == nullptr);

    const auto tubeCmds = registry.commandsForTab(WorkflowTab::TubeFrame);
    assert(tubeCmds.size() == 2 && tubeCmds[0].id == QStringLiteral("tube.route") && tubeCmds[1].id == QStringLiteral("tube.notch"));
    const auto all = registry.allDescriptors();
    assert(all.size() == 4 && all[0].id == QStringLiteral("scan.import") && all[3].id == QStringLiteral("tube.notch"));
}

void testNumericExprParser() {
    const std::vector<std::pair<const char*, double>> mmValid = {
        {"48.3/2 + 1.5", 25.65}, {"2 in", 50.8}, {"(10 + 5) * 2", 30.0},
        {"-3.5 + 10", 6.5}, {"1 in + 5 mm", 30.4}, {"2 * 1.5 in", 76.2},
        {"100 mm / 4", 25.0}
    };
    for (const auto& [expr, expected] : mmValid) {
        const auto v = NumericExprParser::evaluateMm(QString::fromLatin1(expr));
        assert(v.has_value() && approxEqual(*v, expected));
    }

    const std::vector<const char*> mmInvalid = {
        "90 deg", "10 mm + 5 deg", "2 in * 3 in", "10 / 2 mm",
        "10/0", "10 / 0", "abc", "((1+2)", "", "   ", "1e308 * 10"
    };
    for (const char* expr : mmInvalid) {
        assert(!NumericExprParser::evaluateMm(QString::fromLatin1(expr)).has_value());
    }

    auto expectUnit = [](const char* expr, const char* unit, double expected) {
        const auto v = NumericExprParser::evaluateInUnit(QString::fromLatin1(expr), QString::fromLatin1(unit));
        assert(v.has_value() && approxEqual(*v, expected));
    };
    expectUnit("2 in", "in", 2.0);
    expectUnit("25.4 mm", "in", 1.0);
    expectUnit("180 deg", "deg", 180.0);
    expectUnit("3.14159265358979323846 rad", "deg", 180.0);
    expectUnit("50%", "%", 50.0);
    assert(!NumericExprParser::evaluateInUnit(QStringLiteral("2 in"), QStringLiteral("deg")).has_value());
    assert(!NumericExprParser::evaluateInUnit(QStringLiteral("50 mm"), QStringLiteral("%")).has_value());

    const QString deepNest = QString(130, QLatin1Char('(')) + QStringLiteral("1") + QString(130, QLatin1Char(')'));
    assert(!NumericExprParser::evaluateMm(deepNest).has_value());
}

void testInteractionCoordinatorFsmAndUndo() {
    CommandRegistry registry;
    MockMetrics metrics;
    CommandDescriptor twoPickDesc{QStringLiteral("tool.two_pick"), QStringLiteral("Two Pick"), WorkflowTab::Solid3D};
    CommandDescriptor repeatDesc{QStringLiteral("tool.quick_notch"), QStringLiteral("Quick Notch"), WorkflowTab::TubeFrame};
    CommandDescriptor sketchDesc{QStringLiteral("sketch.line"), QStringLiteral("Line"), WorkflowTab::Sketch2D};
    sketchDesc.requiresSketchMode = true;
    CommandDescriptor min2Desc{QStringLiteral("tool.min2"), QStringLiteral("Min2"), WorkflowTab::Solid3D};
    CommandDescriptor noAdvDesc{QStringLiteral("tool.no_adv"), QStringLiteral("NoAdv"), WorkflowTab::Solid3D};

    assert(registry.registerTool(twoPickDesc, [&]() { return std::make_unique<MockTwoPickTool>(twoPickDesc, metrics); }));
    assert(registry.registerTool(repeatDesc, [&]() {
        MockConfig cfg; cfg.repeat = true;
        return std::make_unique<MockTwoPickTool>(repeatDesc, metrics, cfg);
    }));
    assert(registry.registerTool(sketchDesc, [&]() { return std::make_unique<MockTwoPickTool>(sketchDesc, metrics); }));
    assert(registry.registerTool(min2Desc, [&]() {
        MockConfig cfg; cfg.requiredPicks = 3; cfg.slot0Min = 2; cfg.slot1Mask = 0U;
        return std::make_unique<MockTwoPickTool>(min2Desc, metrics, cfg);
    }));
    assert(registry.registerTool(noAdvDesc, [&]() {
        MockConfig cfg; cfg.slot0AutoAdvance = false;
        return std::make_unique<MockTwoPickTool>(noAdvDesc, metrics, cfg);
    }));

    InteractionCoordinator coordinator(registry);
    int selectionClearedCount = 0;
    std::vector<InteractionState> stateTrace = {coordinator.state()};
    QObject::connect(&coordinator, &InteractionCoordinator::selectionCleared, [&]() { ++selectionClearedCount; });
    QObject::connect(&coordinator, &InteractionCoordinator::stateChanged, [&](InteractionState s) {
        stateTrace.push_back(s);
    });

    // Activate 2-pick tool -> ToolPicking; premature requestCommit() must fail
    assert(coordinator.activateTool(QStringLiteral("tool.two_pick")));
    assert(coordinator.state() == InteractionState::ToolPicking && coordinator.activePickSlotIndex() == 0);
    assert(coordinator.currentSelectionMask() == selectionMaskBit(SelectionCategory::TubeBody));
    assert(!coordinator.requestCommit() && coordinator.state() == InteractionState::ToolPicking);

    // Pick #1 advances to slot 1; Pick #2 -> PreviewReady
    coordinator.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::TubeBody), 10, 0});
    assert(coordinator.activePickSlotIndex() == 1 && coordinator.state() == InteractionState::ToolPicking);
    assert(coordinator.currentSelectionMask() == selectionMaskBit(SelectionCategory::BRepFace));
    coordinator.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::BRepFace), 20, 1});
    assert(coordinator.state() == InteractionState::PreviewReady);

    // Validation failure blocks commit and stays PreviewReady
    metrics.failValidation = true;
    assert(!coordinator.requestCommit() && coordinator.state() == InteractionState::PreviewReady);
    assert(coordinator.lastValidation().hasErrors() && metrics.modelValue == 0);
    metrics.failValidation = false;

    // Failed commit (commit() returns nullptr) must keep tool active and restore PreviewReady!
    metrics.failCommit = true;
    assert(!coordinator.requestCommit());
    assert(coordinator.activeTool() != nullptr && coordinator.state() == InteractionState::PreviewReady);
    assert(!coordinator.canUndo() && metrics.modelValue == 0 && metrics.commitCount == 1);
    metrics.failCommit = false;
    metrics.commitCount = 0;

    // Exact cycle trace: Idle3D -> ToolPicking -> PreviewReady -> Validating -> Committing -> Idle3D
    coordinator.handleEscape();
    stateTrace = {coordinator.state()};
    assert(coordinator.activateTool(QStringLiteral("tool.two_pick")));
    pickPair(coordinator);
    assert(coordinator.requestCommit());
    const std::vector<InteractionState> expectedCycle = {
        InteractionState::Idle3D, InteractionState::ToolPicking, InteractionState::PreviewReady,
        InteractionState::Validating, InteractionState::Committing, InteractionState::Idle3D
    };
    assert(stateTrace == expectedCycle && metrics.modelValue == 1 && metrics.commitCount == 1);
    assert(coordinator.activeTool() == nullptr && coordinator.canUndo() && !coordinator.canRedo());

    // Undo / Redo & Undo cancelling active tool first
    assert(coordinator.undo() && metrics.modelValue == 0 && coordinator.canRedo());
    assert(coordinator.redo() && metrics.modelValue == 1);
    assert(coordinator.activateTool(QStringLiteral("tool.two_pick")));
    const int cancelsBefore = metrics.cancelCount;
    assert(coordinator.undo() && metrics.cancelCount == cancelsBefore + 1 && metrics.modelValue == 0);

    // PickSlot minCount=2 (stays on pick #1, advances on pick #2 with mask 0U) & autoAdvance=false
    assert(coordinator.activateTool(QStringLiteral("tool.min2")));
    coordinator.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::TubeBody), 1, 0});
    assert(coordinator.activePickSlotIndex() == 0);
    coordinator.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::TubeBody), 2, 0});
    assert(coordinator.activePickSlotIndex() == 1 && coordinator.currentSelectionMask() == 0U);
    coordinator.handleEscape();

    assert(coordinator.activateTool(QStringLiteral("tool.no_adv")));
    coordinator.handleEntityPicked(PickHit{selectionMaskBit(SelectionCategory::TubeBody), 1, 0});
    assert(coordinator.activePickSlotIndex() == 0);
    coordinator.handleEscape();

    // ContinuousRepeat & double Escape
    assert(coordinator.activateTool(QStringLiteral("tool.quick_notch")));
    pickPair(coordinator);
    assert(coordinator.requestCommit() && coordinator.state() == InteractionState::ToolPicking);
    assert(coordinator.activeTool() != nullptr && coordinator.pickSlotCounts()[0] == 0);

    const int cancelsBeforeEsc = metrics.cancelCount;
    coordinator.handleEscape();
    assert(metrics.cancelCount == cancelsBeforeEsc + 1 && coordinator.state() == InteractionState::Idle3D && selectionClearedCount == 0);
    coordinator.handleEscape();
    assert(selectionClearedCount == 1);

    // Sketch mode & FabricateCAM workspace transitions
    assert(!coordinator.activateTool(QStringLiteral("sketch.line")));
    coordinator.enterSketchMode();
    assert(coordinator.isInSketchMode() && coordinator.state() == InteractionState::SketchEdit2D);
    assert(coordinator.activateTool(QStringLiteral("sketch.line")));
    coordinator.handleEscape();
    assert(coordinator.state() == InteractionState::SketchEdit2D);
    coordinator.exitSketchMode();
    assert(!coordinator.isInSketchMode() && coordinator.state() == InteractionState::Idle3D);
    coordinator.setWorkspaceMode(WorkspaceMode::FabricateCAM);
    assert(coordinator.state() == InteractionState::FabricateCAM);
    coordinator.setWorkspaceMode(WorkspaceMode::Design);
    assert(coordinator.state() == InteractionState::Idle3D);
}

void testCoordinatorReentrancyAndLifetimeSafety() {
    CommandRegistry registry;
    MockMetrics metrics;
    InteractionCoordinator* coordPtr = nullptr;
    ToolContext copiedCtx;

    CommandDescriptor baseDesc{QStringLiteral("re.base"), QStringLiteral("Base"), WorkflowTab::Solid3D};
    CommandDescriptor loopDesc{QStringLiteral("re.cancel_loop"), QStringLiteral("Loop"), WorkflowTab::Solid3D};
    assert(registry.registerTool(baseDesc, [&]() {
        MockConfig cfg; cfg.savedCtx = &copiedCtx;
        return std::make_unique<MockTwoPickTool>(baseDesc, metrics, cfg);
    }));
    assert(registry.registerTool(loopDesc, [&]() {
        MockConfig cfg; cfg.onCancelHook = [&]() { if (coordPtr) coordPtr->handleEscape(); };
        return std::make_unique<MockTwoPickTool>(loopDesc, metrics, cfg);
    }));

    {
        auto externalUndo = std::make_unique<QUndoStack>();
        InteractionCoordinator coord(registry, externalUndo.get());
        coordPtr = &coord;

        // Re-entrant requestCommit() from stateChanged(Validating): zero double-commit
        bool reentrantRet = true;
        auto c1 = QObject::connect(&coord, &InteractionCoordinator::stateChanged, [&](InteractionState s) {
            if (s == InteractionState::Validating) reentrantRet = coord.requestCommit();
        });
        assert(coord.activateTool(QStringLiteral("re.base")));
        pickPair(coord);
        assert(coord.requestCommit() && !reentrantRet && metrics.commitCount == 1);
        QObject::disconnect(c1);

        // Re-entrant cancel from validationChanged: aborts cleanly with zero crash
        auto c2 = QObject::connect(&coord, &InteractionCoordinator::validationChanged, [&](const ValidationSummary&) {
            coord.handleEscape();
        });
        assert(coord.activateTool(QStringLiteral("re.base")));
        pickPair(coord);
        assert(!coord.requestCommit() && metrics.commitCount == 1 && coord.activeTool() == nullptr);
        QObject::disconnect(c2);

        // Tool onCancel() calling handleEscape(): zero recursion, single onCancel()
        const int beforeCancel = metrics.cancelCount;
        assert(coord.activateTool(QStringLiteral("re.cancel_loop")));
        coord.handleEscape();
        assert(metrics.cancelCount == beforeCancel + 1 && coord.activeTool() == nullptr);

        // Re-entrant activateTool during activePickSlotChanged(-1): must preserve new tool & mask
        bool reActivated = false;
        auto c3 = QObject::connect(&coord, &InteractionCoordinator::activePickSlotChanged, [&](int idx) {
            if (idx == -1 && !reActivated) { reActivated = true; coord.activateTool(QStringLiteral("re.base")); }
        });
        assert(coord.activateTool(QStringLiteral("re.cancel_loop")));
        assert(!coord.activateTool(QStringLiteral("re.cancel_loop"))); // yielded to re-entrantly activated re.base
        assert(coord.activeTool() && coord.activeTool()->descriptor().id == QStringLiteral("re.base") && coord.currentSelectionMask() == selectionMaskBit(SelectionCategory::TubeBody));
        QObject::disconnect(c3);
        coord.handleEscape();

        // External QUndoStack destroyed early: QPointer guards prevent UAF
        externalUndo.reset();
        assert(!coord.canUndo() && !coord.canRedo() && !coord.undo() && !coord.redo());
        assert(coord.activateTool(QStringLiteral("re.base")));
        pickPair(coord);
        assert(coord.requestCommit() && metrics.commitCount == 2);
        coordPtr = nullptr;
    }

    // Copied ToolContext invoked after InteractionCoordinator destruction: safe no-op
    copiedCtx.setPromptText(QStringLiteral("post-dtor"));
    copiedCtx.setSelectionMask(0xFFu);
    copiedCtx.setActivePickSlot(0);
    copiedCtx.requestViewportRefresh();
}

void testSelectionArbitrator() {
    SelectionArbitrator arb;
    arb.setSelectionMask(kAllCategories);
    arb.setStlLocked(false);
    arb.setSnapRadiusPx(10.0);

    const std::vector<PickCandidate> competing = {
        {SelectionCategory::ScanMeshTriangle, 50, 0, 0.5, 1.0, 0, 0, 0, QStringLiteral("stl")},
        {SelectionCategory::BRepFace,         40, 0, 1.5, 2.0, 0, 0, 0, QStringLiteral("face")},
        {SelectionCategory::BRepEdge,         30, 0, 3.0, 3.0, 0, 0, 0, QStringLiteral("edge")},
        {SelectionCategory::Vertex,           20, 0, 5.0, 4.0, 0, 0, 0, QStringLiteral("vtx")},
        {SelectionCategory::GizmoHandle,      10, 0, 9.5, 5.0, 0, 0, 0, QStringLiteral("gizmo")},
    };

    // Exact 5-element Select-Other priority order: 1, 2, 3, 4, 5
    const auto all5 = arb.selectOtherCandidates(competing);
    assert(all5.size() == 5);
    const SelectionCategory expectedOrder[5] = {
        SelectionCategory::GizmoHandle, SelectionCategory::Vertex, SelectionCategory::BRepEdge,
        SelectionCategory::BRepFace, SelectionCategory::ScanMeshTriangle
    };
    uint32_t mask = kAllCategories;
    for (int i = 0; i < 5; ++i) {
        assert(SelectionArbitrator::priorityTier(all5[static_cast<std::size_t>(i)].category) == i + 1);
        assert(all5[static_cast<std::size_t>(i)].category == expectedOrder[i]);
        arb.setSelectionMask(mask);
        assert(arb.resolveBest(competing)->category == expectedOrder[i]);
        mask &= ~selectionMaskBit(expectedOrder[i]);
    }

    // STL lock + symmetric operator|(SelectionCategory, uint32_t)
    arb.setSelectionMask(selectionMaskBit(SelectionCategory::ScanMeshTriangle));
    arb.setStlLocked(true);
    assert(!arb.resolveBest(competing).has_value());
    arb.setSelectionMask(SelectionCategory::ScanMeshTriangle | selectionMaskBit(SelectionCategory::BRepFace));
    assert(arb.resolveBest(competing)->category == SelectionCategory::BRepFace);

    // NaN/Inf/negative rejection, snap radius & deterministic tie-breaking
    arb.setSelectionMask(kAllCategories);
    arb.setStlLocked(false);
    const double qnan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<PickCandidate> edgeCases = {
        {SelectionCategory::GizmoHandle, 91, 0, qnan,  1.0,  0, 0, 0, QStringLiteral("nan")},
        {SelectionCategory::GizmoHandle, 92, 0, inf,   1.0,  0, 0, 0, QStringLiteral("inf")},
        {SelectionCategory::GizmoHandle, 93, 0, -0.5,  1.0,  0, 0, 0, QStringLiteral("neg")},
        {SelectionCategory::GizmoHandle, 94, 0, 1.0,   qnan, 0, 0, 0, QStringLiteral("nan_depth")},
        {SelectionCategory::GizmoHandle, 1,  0, 10.01, 1.0,  0, 0, 0, QStringLiteral("outside")},
        {SelectionCategory::BRepEdge,    2,  0, 10.00, 2.0,  0, 0, 0, QStringLiteral("boundary")},
        {SelectionCategory::BRepEdge,    3,  0, 4.00,  5.0,  0, 0, 0, QStringLiteral("edge_far")},
        {SelectionCategory::BRepEdge,    4,  0, 4.00,  2.0,  0, 0, 0, QStringLiteral("edge_b")},
        {SelectionCategory::BRepEdge,    1,  0, 4.00,  2.0,  0, 0, 0, QStringLiteral("edge_a")},
    };
    const auto sorted = arb.selectOtherCandidates(edgeCases);
    assert(sorted.size() == 4 && sorted[0].entityId == 1 && sorted[1].entityId == 4 && sorted[2].entityId == 3 && sorted[3].entityId == 2);
}

void testFloatingCommandCardAndMiniBar() {
    CommandDescriptor desc{QStringLiteral("solid.extrude"), QStringLiteral("Extrude"), WorkflowTab::Solid3D};
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("profile"), QStringLiteral("Profile"), 1u, 1, 1, true});
    schema.addField(PickSlotField{QStringLiteral("target"), QStringLiteral("Up-To Target"), 2u, 1, 1, true});
    schema.addField(NumericExprField{QStringLiteral("distance"), QStringLiteral("Distance"), QStringLiteral("mm"), -500.0, 500.0, 1.0, 10.0});
    schema.addField(NumericExprField{QStringLiteral("len_in"), QStringLiteral("Length"), QStringLiteral("in"), 0.0, 10.0, 0.25, 1.0});
    schema.addField(SegmentedToggleField{QStringLiteral("op"), QStringLiteral("Operation"), {QStringLiteral("New"), QStringLiteral("Join"), QStringLiteral("Cut")}, 0});
    schema.addField(CheckboxField{QStringLiteral("sym"), QStringLiteral("Symmetric"), false});
    schema.addField(SliderField{QStringLiteral("deg_slider"), QStringLiteral("Fixed"), 50.0, 50.0, 50.0});
    schema.addField(LiveMetricBanner{QStringLiteral("rms"), QStringLiteral("Status"), DiagnosticSeverity::Info, QStringLiteral("Ready")});

    FloatingCommandCard card;
    card.bindSchema(desc, schema);
    assert(card.fieldWidgetCount() == 8 && card.activePickSlot() == 0 && card.isCommitEnabled());
    card.setActivePickSlot(1);
    card.setPickSlotCount(0, 1);
    assert(qobject_cast<QPushButton*>(card.fieldWidget(QStringLiteral("profile")))->text() == QStringLiteral("1 selected"));

    card.setLiveMetric(QStringLiteral("rms"), QStringLiteral("0.12 mm"), DiagnosticSeverity::Info);
    assert(qobject_cast<QLabel*>(card.fieldWidget(QStringLiteral("rms")))->text() == QStringLiteral("Status: 0.12 mm"));

    auto* degSlider = qobject_cast<QSlider*>(card.fieldWidget(QStringLiteral("deg_slider")));
    assert(degSlider != nullptr && !degSlider->isEnabled());

    QString lastKey;
    QVariant lastVal;
    int propCount = 0;
    bool clearOnProp = false;
    QObject::connect(&card, &FloatingCommandCard::propertyChanged, [&](const QString& k, const QVariant& v) {
        lastKey = k; lastVal = v; ++propCount;
        if (clearOnProp) card.clearCard();
    });

    emit degSlider->valueChanged(500);
    assert(propCount == 1 && approxEqual(lastVal.toDouble(), 50.0));

    // Dynamic slider range update (Batch 06 LiveSection XY/XZ/YZ switch)
    card.setSliderRange(QStringLiteral("deg_slider"), -100.0, 900.0, 400.0);
    assert(degSlider->isEnabled() && propCount == 1);
    degSlider->setValue(1000);
    assert(propCount == 2 && lastKey == QStringLiteral("deg_slider") && approxEqual(lastVal.toDouble(), 900.0));
    card.setSliderRange(QStringLiteral("deg_slider"), 0.0, 200.0, 50.0);
    assert(propCount == 2);
    degSlider->setValue(500);
    assert(propCount == 3 && approxEqual(lastVal.toDouble(), 100.0));

    auto* distEdit = qobject_cast<QLineEdit*>(card.fieldWidget(QStringLiteral("distance")));
    distEdit->setText(QStringLiteral("48.3/2 + 1.5"));
    emit distEdit->editingFinished();
    assert(propCount == 4 && lastKey == QStringLiteral("distance") && approxEqual(lastVal.toDouble(), 25.65));

    distEdit->setText(QStringLiteral("10/0"));
    emit distEdit->editingFinished();
    assert(propCount == 4 && distEdit->property("invalidExpr").toBool() && !card.isCommitEnabled());

    distEdit->setText(QStringLiteral("90 deg"));
    emit distEdit->editingFinished();
    assert(propCount == 4 && distEdit->property("invalidExpr").toBool() && !card.isCommitEnabled());

    distEdit->setText(QStringLiteral("2 in"));
    emit distEdit->editingFinished();
    assert(propCount == 5 && approxEqual(lastVal.toDouble(), 50.8) && card.isCommitEnabled());

    auto* inEdit = qobject_cast<QLineEdit*>(card.fieldWidget(QStringLiteral("len_in")));
    inEdit->setText(QStringLiteral("2 in"));
    emit inEdit->editingFinished();
    assert(propCount == 6 && approxEqual(lastVal.toDouble(), 2.0));

    qobject_cast<QCheckBox*>(card.fieldWidget(QStringLiteral("sym")))->setChecked(true);
    assert(propCount == 7 && lastKey == QStringLiteral("sym") && lastVal.toBool());

    card.setValidationSummary(ValidationSummary::error(QStringLiteral("E1"), QStringLiteral("Bad profile")));
    assert(!card.isCommitEnabled());
    card.setValidationSummary(ValidationSummary::ok());
    assert(card.isCommitEnabled());

    // Synchronous clearCard() inside propertyChanged slot: zero UAF
    clearOnProp = true;
    distEdit->setText(QStringLiteral("15"));
    emit distEdit->editingFinished();
    assert(card.fieldWidgetCount() == 0 && card.activePickSlot() == -1);
    QApplication::processEvents();

    // Regression (Computer Use #2): hot-switching bindSchema() while card is already visible
    // must show every newly added field widget, style segmented toggles, and size crisp '×' close button.
    FloatingCommandCard hotCard;
    CommandDescriptor extrudeDesc{QStringLiteral("part.extrude"), QStringLiteral("Extrude"), WorkflowTab::Solid3D};
    PropertySchema extrudeSchema;
    extrudeSchema.addField(SegmentedToggleField{QStringLiteral("op"), QStringLiteral("Operation"), {QStringLiteral("Boss"), QStringLiteral("Cut")}, 0});
    extrudeSchema.addField(NumericExprField{QStringLiteral("depth"), QStringLiteral("Depth"), QStringLiteral("mm"), 0.001, 10000.0, 1.0, 20.0});
    extrudeSchema.addField(CheckboxField{QStringLiteral("sym"), QStringLiteral("Symmetric"), false});
    extrudeSchema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Preview"), DiagnosticSeverity::Info, QStringLiteral("Ready")});

    hotCard.bindSchema(extrudeDesc, extrudeSchema);
    hotCard.show();
    QApplication::processEvents();

    bool foundCloseButton = false;
    for (QPushButton* btn : hotCard.findChildren<QPushButton*>()) {
        if (btn->text() == QStringLiteral("\u00D7")) {
            assert(btn->size() == QSize(24, 24));
            foundCloseButton = true;
        }
    }
    assert(foundCloseButton);

    auto* opContainer = hotCard.fieldWidget(QStringLiteral("op"));
    assert(opContainer != nullptr);
    const auto segButtons = opContainer->findChildren<QPushButton*>();
    assert(segButtons.size() == 2 && segButtons[0]->isChecked());
    assert(segButtons[0]->property("segmentedToggle").toBool() && segButtons[0]->styleSheet().isEmpty());

    CommandDescriptor filletDesc{QStringLiteral("part.fillet"), QStringLiteral("Fillet"), WorkflowTab::Solid3D};
    PropertySchema filletSchema;
    filletSchema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Mode"), {QStringLiteral("Fillet"), QStringLiteral("Chamfer")}, 0});
    filletSchema.addField(NumericExprField{QStringLiteral("size"), QStringLiteral("Radius"), QStringLiteral("mm"), 0.001, 1000.0, 0.5, 2.0});
    filletSchema.addField(CheckboxField{QStringLiteral("allEdges"), QStringLiteral("All Solid Edges"), true});
    filletSchema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Preview"), DiagnosticSeverity::Info, QStringLiteral("Fillet R2.00")});

    hotCard.bindSchema(filletDesc, filletSchema);
    QApplication::processEvents();
    assert(hotCard.isVisible());
    for (const QString& key : {QStringLiteral("mode"), QStringLiteral("size"), QStringLiteral("allEdges"), QStringLiteral("status")}) {
        QWidget* w = hotCard.fieldWidget(key);
        assert(w != nullptr && !w->isHidden() && w->isVisible());
        for (QWidget* sub : w->findChildren<QWidget*>()) {
            assert(!sub->isHidden() && sub->isVisible());
        }
    }

    // Regression (Computer Use #7): QComboBox for >4 options or >28 total chars + QScrollArea with pinned footer
    CommandDescriptor holeDesc{QStringLiteral("part.hole_wizard"), QStringLiteral("Hole Wizard"), WorkflowTab::Solid3D};
    PropertySchema holeSchema;
    holeSchema.addField(SegmentedToggleField{QStringLiteral("boltSize"), QStringLiteral("Bolt Size"),
        {QStringLiteral("M5"), QStringLiteral("M6"), QStringLiteral("M8"), QStringLiteral("M10"),
         QStringLiteral("M12"), QStringLiteral("M14"), QStringLiteral("M16"), QStringLiteral("M20")}, 3});
    holeSchema.addField(SegmentedToggleField{QStringLiteral("holeType"), QStringLiteral("Hole Type"),
        {QStringLiteral("Simple"), QStringLiteral("Counterbore"), QStringLiteral("Countersink"), QStringLiteral("Tapped")}, 1});
    holeSchema.addField(SegmentedToggleField{QStringLiteral("op"), QStringLiteral("Op"),
        {QStringLiteral("Boss"), QStringLiteral("Cut")}, 0});
    holeSchema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Wrench"), DiagnosticSeverity::Info, QStringLiteral("CLEAR")});

    hotCard.bindSchema(holeDesc, holeSchema);
    QApplication::processEvents();
    auto* boltCombo = qobject_cast<QComboBox*>(hotCard.fieldWidget(QStringLiteral("boltSize")));
    auto* typeCombo = qobject_cast<QComboBox*>(hotCard.fieldWidget(QStringLiteral("holeType")));
    auto* compactOp = hotCard.fieldWidget(QStringLiteral("op"));
    assert(boltCombo != nullptr && boltCombo->currentIndex() == 3 && boltCombo->currentText() == QStringLiteral("M10"));
    assert(typeCombo != nullptr && typeCombo->currentIndex() == 1 && typeCombo->currentText() == QStringLiteral("Counterbore"));
    assert(compactOp != nullptr && qobject_cast<QComboBox*>(compactOp) == nullptr && compactOp->findChildren<QPushButton*>().size() == 2);
    assert(hotCard.findChild<QScrollArea*>() != nullptr);

    QString comboKey;
    int comboIdx = -1;
    auto comboConn = QObject::connect(&hotCard, &FloatingCommandCard::propertyChanged, [&](const QString& k, const QVariant& v) {
        comboKey = k; comboIdx = v.toInt();
    });
    boltCombo->setCurrentIndex(4);
    assert(comboKey == QStringLiteral("boltSize") && comboIdx == 4);
    hotCard.syncPropertyValue(QStringLiteral("boltSize"), 2);
    assert(boltCombo->currentIndex() == 2);
    hotCard.syncPropertyValue(QStringLiteral("boltSize"), QStringLiteral("M16"));
    assert(boltCombo->currentIndex() == 6);
    QObject::disconnect(comboConn);

    // OnCanvasMiniBar: 24 px cursor offset, clamping & sync setActions() inside slot
    QWidget viewportHost;
    viewportHost.resize(800, 600);
    OnCanvasMiniBar miniBar(&viewportHost);
    miniBar.setActions({
        {QStringLiteral("flip"), QStringLiteral("Flip"), QStringLiteral("Flip keep side"), false, false},
        {QStringLiteral("laser"), QStringLiteral("Laser OD"), QStringLiteral("Toggle OD"), true, false}
    });
    const QRect bounds(0, 0, 800, 600);
    miniBar.showNear(QPoint(100, 120), bounds);
    assert(miniBar.pos() == QPoint(124, 144));
    miniBar.showNear(QPoint(795, 595), bounds);
    assert(bounds.contains(miniBar.geometry()));
    const QRect offsetBounds(10, 20, 800, 600);
    miniBar.showNear(QPoint(-50, -30), offsetBounds);
    assert(offsetBounds.contains(miniBar.geometry()));

    bool reentrantTriggered = false;
    QObject::connect(&miniBar, &OnCanvasMiniBar::actionTriggered, [&](const QString& id, bool) {
        if (id == QStringLiteral("laser")) {
            reentrantTriggered = true;
            miniBar.setActions({{QStringLiteral("done"), QStringLiteral("Done"), {}, false, false}});
        }
    });
    miniBar.actionButton(QStringLiteral("laser"))->click();
    assert(reentrantTriggered && miniBar.actionCount() == 1);
    QApplication::processEvents();
}

} // namespace

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testCommandRegistry();
    testNumericExprParser();
    testInteractionCoordinatorFsmAndUndo();
    testCoordinatorReentrancyAndLifetimeSafety();
    testSelectionArbitrator();
    testFloatingCommandCardAndMiniBar();

    std::cout << "test_command_registry_and_fsm OK" << std::endl;
    return 0;
}
