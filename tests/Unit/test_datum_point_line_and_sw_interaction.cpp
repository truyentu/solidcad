// tests/Unit/test_datum_point_line_and_sw_interaction.cpp
// Headless TDD verification for DatumPointTool, DatumLineTool, SceneBrowserPanel hover/dblclick/select,
// and SolidWorksGestureClassifier mouse navigation contracts.

#include "../Support/RequireAssertions.h"

#include "app/PlaneContextToolbar.h"
#include "viewer/SolidWorksViewportInteraction.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <scan/ScanConstructPlaneTool.h>
#include <scan/ScanDatumPointLineTools.h>
#include <sketch/SketchFabTools.h>
#include <solid/ExtrudeCutTool.h>

#include <QApplication>
#include <QPushButton>
#include <QTreeWidget>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD::App;
using namespace TubeCAD::UI;

namespace {

void testDatumPointToolAndUndo()
{
    auto state = std::make_shared<ScanSessionState>();
    struct Rec { int id; QString name; Eigen::Vector3d pos; };
    std::vector<Rec> created;
    int nextId = 1;
    state->onDatumPointAdded = [&](const QString& name, const Eigen::Vector3d& p) -> int {
        const int id = nextId++;
        created.push_back({id, name, p});
        return id;
    };
    state->onDatumPointRemoved = [&](int id) {
        created.erase(std::remove_if(created.begin(), created.end(),
            [id](const Rec& r) { return r.id == id; }), created.end());
    };

    int previewChangeCount = 0;
    state->onDatumDraftPreviewChanged = [&]() { ++previewChangeCount; };

    CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<DatumPointTool>(state); });
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.point")));
    assert(state->datumDraftPreview.empty());
    assert(!coord.requestCommit()); // Cannot commit before pick or manual XYZ

    // Surface pick mode -> live 3D draft preview lights up immediately before OK
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 12.5, -34.25, 88.0, QString()});
    assert(previewChangeCount >= 1);
    assert(state->datumDraftPreview.points.size() == 1ULL);
    assert(state->datumDraftPreview.points[0].isResult);
    assert((state->datumDraftPreview.points[0].position - Eigen::Vector3d(12.5, -34.25, 88.0)).norm() < 1e-6);

    assert(coord.requestCommit());
    assert(state->datumDraftPreview.empty());
    assert(created.size() == 1ULL);
    assert(std::abs(created[0].pos.x() - 12.5) < 1e-6);
    assert(std::abs(created[0].pos.y() + 34.25) < 1e-6);
    assert(std::abs(created[0].pos.z() - 88.0) < 1e-6);

    undo.undo();
    assert(created.empty());
    undo.redo();
    assert(created.size() == 1ULL);

    // Midpoint (2-Pt) mode -> shows P1 immediately, then P1 + P2 + connector + Midpoint
    assert(coord.activateTool(QStringLiteral("datum.point")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 1);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 10.0, 20.0, 30.0, QString()});
    assert(state->datumDraftPreview.points.size() == 1ULL);
    assert(!state->datumDraftPreview.points[0].isResult);
    assert(!coord.requestCommit()); // Need 2nd point
    coord.handleEntityPicked({kScanMeshSelectionMask, 1, -1, 30.0, 60.0, 90.0, QString()});
    assert(state->datumDraftPreview.points.size() == 3ULL);
    assert(state->datumDraftPreview.segments.size() == 1ULL);
    assert(state->datumDraftPreview.segments[0].isConstruction);
    assert(coord.requestCommit());
    assert(state->datumDraftPreview.empty());
    assert(created.size() == 2ULL);
    assert(std::abs(created[1].pos.x() - 20.0) < 1e-6);
    assert(std::abs(created[1].pos.y() - 40.0) < 1e-6);
    assert(std::abs(created[1].pos.z() - 60.0) < 1e-6);

    // Cancel clears draft preview cleanly
    assert(coord.activateTool(QStringLiteral("datum.point")));
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 5.0, 6.0, 7.0, QString()});
    assert(!state->datumDraftPreview.empty());
    coord.handleEscape();
    assert(state->datumDraftPreview.empty());

    std::cout << "  [PASS] DatumPointTool (Surface + Midpoint + Live 3D Draft Preview + Undo/Redo)\n";
}

void testDatumLineToolAndValidation()
{
    auto state = std::make_shared<ScanSessionState>();
    struct AxisRec { int id; QString name; Eigen::Vector3d origin, dir; double halfLen; QString kind; };
    std::vector<AxisRec> axes;
    int nextId = 1;
    state->onDatumAxisAdded = [&](const QString& n, const Eigen::Vector3d& o,
                                  const Eigen::Vector3d& d, double r, const QString& k) -> int {
        const int id = nextId++;
        axes.push_back({id, n, o, d, r, k});
        return id;
    };
    state->onDatumAxisRemoved = [&](int id) {
        axes.erase(std::remove_if(axes.begin(), axes.end(),
            [id](const AxisRec& a) { return a.id == id; }), axes.end());
    };

    CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<DatumLineTool>(state); });
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.line_2pt")));
    assert(!coord.requestCommit());

    // Coincident points rejected
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 10.0, 10.0, 10.0, QString()});
    coord.handleEntityPicked({kScanMeshSelectionMask, 1, -1, 10.1, 10.0, 10.0, QString()});
    assert(!coord.requestCommit());

    // Valid 100 mm 3D diagonal line (0,0,0) -> (60,80,0): live preview after P1 AND P2 before OK
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 0.0, 0.0, 0.0, QString()});
    assert(state->datumDraftPreview.points.size() == 1ULL);
    assert(state->datumDraftPreview.segments.empty());
    coord.handleEntityPicked({kScanMeshSelectionMask, 1, -1, 60.0, 80.0, 0.0, QString()});
    assert(state->datumDraftPreview.points.size() == 2ULL);
    assert(state->datumDraftPreview.segments.size() == 1ULL);
    assert(!state->datumDraftPreview.segments[0].isConstruction);
    assert(coord.requestCommit());
    assert(state->datumDraftPreview.empty());
    assert(axes.size() == 1ULL);
    assert(axes[0].kind == QLatin1String("line"));
    assert(std::abs(axes[0].halfLen - 50.0) < 1e-6);
    assert((axes[0].origin - Eigen::Vector3d(30.0, 40.0, 0.0)).norm() < 1e-6);
    assert((axes[0].dir - Eigen::Vector3d(0.6, 0.8, 0.0)).norm() < 1e-6);

    undo.undo();
    assert(axes.empty());
    undo.redo();
    assert(axes.size() == 1ULL);

    std::cout << "  [PASS] DatumLineTool (2-Pt + Degenerate Rejection + Undo/Redo)\n";
}

void testSolidWorksGestureClassifier()
{
    assert(SolidWorksGestureClassifier::classifyMiddleButton(Qt::NoModifier) == SolidWorksMouseGesture::Orbit3D);
    assert(SolidWorksGestureClassifier::classifyMiddleButton(Qt::ControlModifier) == SolidWorksMouseGesture::Pan3D);
    assert(SolidWorksGestureClassifier::classifyMiddleButton(Qt::ShiftModifier) == SolidWorksMouseGesture::DollyZoom3D);
    assert(SolidWorksGestureClassifier::isShortClick(0, 0));
    assert(SolidWorksGestureClassifier::isShortClick(3, 4));   // dist = 5 <= 5
    assert(!SolidWorksGestureClassifier::isShortClick(4, 4));  // dist = 5.66 > 5
    assert(SolidWorksGestureClassifier::isDoubleTap(220, 2, -2, 500));
    assert(!SolidWorksGestureClassifier::isDoubleTap(650, 0, 0, 500));
    assert(!SolidWorksGestureClassifier::isDoubleTap(150, 15, 0, 500));
    std::cout << "  [PASS] SolidWorksGestureClassifier (MMB Orbit / Ctrl+Pan / Shift+Zoom / Click & DoubleTap)\n";
}

void testSceneBrowserSolidWorksSignals()
{
    SceneBrowserPanel panel;
    panel.addItem(SceneBrowserPanel::Category::ReferenceDatums, QStringLiteral("datum_ref_7"), QStringLiteral("Fitted Plane 1"), true, false);
    panel.addItem(SceneBrowserPanel::Category::ReferenceDatums, QStringLiteral("datum_point_1"), QStringLiteral("Datum Point 1"), true, false);

    QString lastSelected, lastDoubleClicked, lastHovered;
    QObject::connect(&panel, &SceneBrowserPanel::itemSelected, [&](const QString& id) { lastSelected = id; });
    QObject::connect(&panel, &SceneBrowserPanel::itemDoubleClicked, [&](const QString& id) { lastDoubleClicked = id; });
    QObject::connect(&panel, &SceneBrowserPanel::itemHovered, [&](const QString& id) { lastHovered = id; });

    QTreeWidgetItem* item = panel.findItem(QStringLiteral("datum_ref_7"));
    assert(item != nullptr);
    panel.treeWidget()->setCurrentItem(item);
    assert(lastSelected == QLatin1String("datum_ref_7"));

    // Programmatic sync must NOT echo back itemSelected
    lastSelected.clear();
    panel.selectItemById(QStringLiteral("datum_point_1"));
    assert(lastSelected.isEmpty());
    assert(panel.treeWidget()->selectedItems().size() == 1);

    emit panel.treeWidget()->itemDoubleClicked(item, 0);
    assert(lastDoubleClicked == QLatin1String("datum_ref_7"));

    emit panel.treeWidget()->itemEntered(item, 0);
    assert(lastHovered == QLatin1String("datum_ref_7"));

    std::cout << "  [PASS] SceneBrowserPanel (itemSelected + selectItemById no-echo + itemDoubleClicked + itemHovered)\n";
}

void testSolidWorksConstructPlaneModes()
{
    TubeCAD::Model::PartDocument doc;
    auto state = std::make_shared<ScanSessionState>();
    state->partDocument = &doc;

    CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<ConstructPlaneTool>(state); });
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    // 1. SolidWorks Auto (SW) -> Through 3 Points + Live 3D Plane Preview + Flip Normal
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 25.0, QStringLiteral("Datum Point 1")});
    assert(!coord.requestCommit()); // Under Defined (1/3 pts)
    assert(state->datumDraftPreview.points.size() == 1ULL && !state->datumDraftPreview.plane.has_value());
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 60.0, 0.0, 25.0, QStringLiteral("Datum Point 2")});
    assert(!coord.requestCommit()); // Under Defined (2/3 pts)
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 45.0, 25.0, QStringLiteral("Datum Point 3")});
    assert(state->datumDraftPreview.plane.has_value());
    assert(std::abs(state->datumDraftPreview.plane->origin().z() - 25.0) < 1e-6);
    assert(std::abs(state->datumDraftPreview.plane->normal().z() - 1.0) < 1e-6);
    coord.handlePropertyChanged(QStringLiteral("flip"), true);
    assert(std::abs(state->datumDraftPreview.plane->normal().z() + 1.0) < 1e-6);
    assert(coord.requestCommit());
    assert(state->datumDraftPreview.empty());
    assert(doc.referencePlaneByName(QStringLiteral("3-Point Plane 1")) != nullptr);

    // Collinear 3 points rejected
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), int(ConstructPlaneTool::Through3Points));
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 10.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 25.0, 0.0, 0.0, {}});
    assert(!coord.requestCommit());

    // 2. Normal to Line @ Point (Perpendicular)
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("flip"), false);
    auto* cp = dynamic_cast<ConstructPlaneTool*>(coord.activeTool());
    assert(cp != nullptr);
    cp->addLineReference({0.0, 0.0, 0.0}, {0.0, 100.0, 0.0}, QStringLiteral("Datum Line 1"));
    cp->addPointReference({12.0, 40.0, -5.0}, QStringLiteral("Datum Point 1"));
    coord.refreshActiveToolState();
    assert(coord.requestCommit());
    const auto* normPl = doc.referencePlaneByName(QStringLiteral("Normal Plane 1"));
    assert(normPl != nullptr);
    assert(std::abs(normPl->plane.origin().y() - 40.0) < 1e-6);
    assert(std::abs(std::abs(normPl->plane.normal().y()) - 1.0) < 1e-6);

    // 3. Through Line & Off-Line Point (Coincident Slanted Plane)
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), int(ConstructPlaneTool::ThroughLineAndPt));
    cp = dynamic_cast<ConstructPlaneTool*>(coord.activeTool());
    cp->addLineReference({0.0, 0.0, 0.0}, {100.0, 0.0, 0.0}, QStringLiteral("X Axis"));
    cp->addPointReference({50.0, 0.0, 0.0}, QStringLiteral("OnLinePt"));
    coord.refreshActiveToolState();
    assert(!coord.requestCommit()); // Point on line rejected
    cp->addPointReference({50.0, 30.0, 30.0}, QStringLiteral("OffLinePt"));
    coord.refreshActiveToolState();
    assert(coord.requestCommit());
    const auto* thruPl = doc.referencePlaneByName(QStringLiteral("Through Plane 1"));
    assert(thruPl != nullptr);
    const Eigen::Vector3d tO(thruPl->plane.origin().x(), thruPl->plane.origin().y(), thruPl->plane.origin().z());
    const Eigen::Vector3d tN = Eigen::Vector3d(thruPl->plane.normal().x(), thruPl->plane.normal().y(), thruPl->plane.normal().z()).normalized();
    assert(std::abs((Eigen::Vector3d(50.0, 30.0, 30.0) - tO).dot(tN)) < 1e-6);
    assert(std::abs((Eigen::Vector3d(0.0, 0.0, 0.0) - tO).dot(tN)) < 1e-6);

    // 4. Parallel @ Point (Plane + Point)
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handleEntityPicked({kConstructRefPlaneMask, -1, -1, 0.0, 0.0, 0.0, QStringLiteral("Front Plane")}); // XY
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 5.0, -9.0, 77.5, QStringLiteral("Boss Top")});
    assert(coord.requestCommit());
    const auto* parPl = doc.referencePlaneByName(QStringLiteral("Parallel Plane 1"));
    assert(parPl != nullptr && std::abs(parPl->plane.origin().z() - 77.5) < 1e-6);

    // 5. Midplane from 2 picked Reference Planes
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    cp = dynamic_cast<ConstructPlaneTool*>(coord.activeTool());
    cp->addPlaneReference(TubeCAD::Geometry::Plane({0.0, 0.0, 10.0}, {0.0, 0.0, 1.0}), QStringLiteral("P_lo"));
    cp->addPlaneReference(TubeCAD::Geometry::Plane({0.0, 0.0, 90.0}, {0.0, 0.0, 1.0}), QStringLiteral("P_hi"));
    coord.refreshActiveToolState();
    assert(coord.requestCommit());
    const auto* midPl = doc.referencePlaneByName(QStringLiteral("Midplane 1"));
    assert(midPl != nullptr && std::abs(midPl->plane.origin().z() - 50.0) < 1e-6);

    // 6. At Angle around picked Hinge Line
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("angle"), 30.0);
    cp = dynamic_cast<ConstructPlaneTool*>(coord.activeTool());
    cp->addPlaneReference(TubeCAD::Geometry::Plane::XY(), QStringLiteral("XY"));
    cp->addLineReference({50.0, -20.0, 0.0}, {50.0, 20.0, 0.0}, QStringLiteral("HingeY"));
    coord.refreshActiveToolState();
    assert(coord.requestCommit());
    const auto* angPl = doc.referencePlaneByName(QStringLiteral("Angle Plane 1"));
    assert(angPl != nullptr && std::abs(angPl->plane.origin().x() - 50.0) < 1e-6);

    std::cout << "  [PASS] ConstructPlaneTool SolidWorks Modes (3-Pt, Normal Line+Pt, Through Line+Pt, Parallel@Pt, Midplane, Angle, Flip, Live Preview)\n";
}

void testSolidWorksPlaneToSketchTo3DWorkflow()
{
    TubeCAD::Model::PartDocument doc;
    // Create 3-Point Plane at Z = 30
    const TubeCAD::Geometry::Plane pl({10.0, 20.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    const int plId = doc.addReferencePlane(QStringLiteral("3-Point Plane 1"), pl);
    assert(plId > 0);

    // 1. Floating SolidWorks PlaneContextToolbar emits Sketch / Normal To / Slice STL / Hide
    QWidget dummyViewport;
    dummyViewport.resize(800, 600);
    PlaneContextToolbar ctxBar(&dummyViewport);
    ctxBar.showForPlane(plId, QStringLiteral("3-Point Plane 1"));
    assert(ctxBar.activePlaneId() == plId);
    int sketchSigPlane = 0;
    QObject::connect(&ctxBar, &PlaneContextToolbar::sketchRequested, [&](int id) { sketchSigPlane = id; });
    auto* primaryBtn = ctxBar.findChild<QPushButton*>(QStringLiteral("swPrimarySketchBtn"));
    assert(primaryBtn != nullptr);
    primaryBtn->click();
    assert(sketchSigPlane == plId);

    // 2. Enter Sketch on 3-Point Plane & project external 3D Datum Points + piercing Stud Axis
    auto* sk = doc.addSketch(pl);
    assert(sk != nullptr);
    auto skState = std::make_shared<SketchToolState>();
    skState->partDocument = &doc;
    skState->activeSketchId = sk->id();
    skState->externalPointsProvider = []() -> std::vector<ExternalDatumPoint3D> {
        return {{QStringLiteral("Datum Point 1"), {10.0, 20.0, 30.0}},
                {QStringLiteral("Datum Point 2"), {50.0, 20.0, 30.0}}};
    };
    skState->externalAxesProvider = []() -> std::vector<ExternalDatumAxis3D> {
        return {{QStringLiteral("Stud M10"), {25.0, 35.0, 0.0}, {25.0, 35.0, 60.0}}}; // pierces Z=30 at (25, 35, 30)
    };

    CommandRegistry skReg;
    skReg.registerTool([skState]() { return std::make_unique<SketchProject3DTool>(skState); });
    QUndoStack undo;
    InteractionCoordinator skCoord(skReg, &undo);
    skCoord.enterSketchMode();
    assert(skCoord.activateTool(QStringLiteral("sketch.project_3d")));
    skCoord.handlePropertyChanged(QStringLiteral("include_bodies"), false);
    skCoord.handlePropertyChanged(QStringLiteral("include_datums"), true);
    const size_t ptsBefore = sk->points().size();
    assert(skCoord.requestCommit());
    assert(sk->points().size() >= ptsBefore + 3ULL); // 2 Datum Points + 1 Stud pierce point!

    // 3. Draw closed rectangle on Sketch1 -> Boss Extrude live 3D preview shape + Commit -> Face Sketch2 -> auto-inward Cut Extrude!
    auto* skBoss = doc.addSketch(pl);
    auto* p1 = skBoss->addPoint(0.0, 0.0);
    auto* p2 = skBoss->addPoint(40.0, 0.0);
    auto* p3 = skBoss->addPoint(40.0, 30.0);
    auto* p4 = skBoss->addPoint(0.0, 30.0);
    skBoss->addLine(p1, p2); skBoss->addLine(p2, p3); skBoss->addLine(p3, p4); skBoss->addLine(p4, p1);
    skBoss->solve();

    CommandRegistry solidReg;
    solidReg.registerTool([&doc]() { return std::make_unique<ExtrudeCutTool>(&doc, false, nullptr); });
    solidReg.registerTool([&doc]() { return std::make_unique<ExtrudeCutTool>(&doc, true, nullptr); });
    InteractionCoordinator solidCoord(solidReg, &undo);

    assert(solidCoord.activateTool(QStringLiteral("part.extrude")));
    solidCoord.handlePropertyChanged(QStringLiteral("sketchId"), skBoss->id());
    solidCoord.handlePropertyChanged(QStringLiteral("depth"), 20.0);
    auto* extTool = dynamic_cast<ExtrudeCutTool*>(solidCoord.activeTool());
    assert(extTool != nullptr);
    bool isCut = true;
    TopoDS_Shape bossPreview = extTool->buildPreviewShape(isCut);
    assert(!bossPreview.IsNull() && !isCut); // Live 3D Boss preview generated BEFORE OK!
    assert(solidCoord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);

    // Secondary Sketch on top face (Z = 50, outward normal +Z) -> Cut Extrude automatically flips inward (-Z) to cut into Z=[30..50]!
    const TubeCAD::Geometry::Plane topFace({10.0, 20.0, 50.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    auto* skHole = doc.addSketch(topFace);
    auto* cPt = skHole->addPoint(20.0, 15.0);
    skHole->addCircle(cPt, 6.0);
    skHole->solve();

    assert(solidCoord.activateTool(QStringLiteral("part.cut_extrude")));
    solidCoord.handlePropertyChanged(QStringLiteral("sketchId"), skHole->id());
    solidCoord.handlePropertyChanged(QStringLiteral("depth"), 12.0);
    extTool = dynamic_cast<ExtrudeCutTool*>(solidCoord.activeTool());
    TopoDS_Shape cutPreview = extTool->buildPreviewShape(isCut);
    assert(!cutPreview.IsNull() && isCut);
    assert(solidCoord.requestCommit()); // Succeeds on first try thanks to smart inward Cut direction!

    std::cout << "  [PASS] SolidWorks Plane -> ContextToolbar -> Project Datums -> Extrude Live Preview -> Face Sketch -> Auto-Inward Cut\n";
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    std::cout << "[Test] DatumPointLineAndSolidWorksInteractionTest\n";
    testDatumPointToolAndUndo();
    testDatumLineToolAndValidation();
    testSolidWorksGestureClassifier();
    testSceneBrowserSolidWorksSignals();
    testSolidWorksConstructPlaneModes();
    testSolidWorksPlaneToSketchTo3DWorkflow();
    std::cout << "ALL DatumPointLineAndSolidWorksInteractionTest assertions PASSED!\n";
    return 0;
}
