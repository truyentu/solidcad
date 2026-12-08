// tests/Unit/test_sf_w2_s4_ui_and_tools.cpp
// Wave 2 W2-S4 TDD Suite (GB-SF-W2-11):
//  T1: Ribbon Tab #7 exact 17 top-level buttons (<= 1050 px / unclipped <= 1366 px),
//      Create ▾ (Torus/Cone/Draw on Plane) & Trim / Split ▾ (Extract 3D Curve) flyouts,
//      [S] Command Finder 6/6 live surf.wave2.* items labeled "Surface / Sub-D (Wave 2)" (0 duplicates, 0 Roadmap stubs).
//  T2: All 5 headless SurfaceWave2Tools (SF-02/10/22/24/31) positive + negative error paths + Local Cage Undo.
//  T3: Surface3DCurveOverlay headless discretization, Light/Dark colors (#06B6D4 / #22D3EE, 2.5 px),
//      sharp corner markers, direct 3D ray picking -> TopoRef for SweepFeature.
//  T4: Card layout 0 px^2 overlap matrix at 1366x768 & 1920x1080 (Photo Booth & Dark Sky):
//      SurfaceDeformCard, SurfaceAlignGeomCard, SurfaceDimensionCard, CAD Match G2, Shrink Wrap L2 LOD,
//      Diagnostic Thicken with BOTH ClampedVertList + EXPANDED Power Shell 5.0 vs *Iso ViewCube,
//      SelectionBreadcrumbBar (auto-shift), CopilotCtrlKPaletteWidget (auto-shift), HeadsUpPill & InspectionStrip.
//  T5: Live SurfaceWave2Controller end-to-end: 6/6 surf.wave2.* + 4/4 flyout sub-actions, G2 Curvature Match
//      (cylinder + 1-ring WARN_G2_UNDERCONSTRAINED_RING), Extract 3D Curve + Undo/Redo, Live Deform Preview,
//      Esc 4-step cascade (closes Wave 2 card without exiting SubDEditMode), SheetMetalFoldSimBar Mutual Exclusion,
//      dismissGhostOnUserAction(), and hard repo invariants (FeatureRegistry == 17, FusionIcons == 19).
#include "ModernRibbonSpecs.h"
#include "SheetMetalRibbonSpecs.h"
#include "SpatialCopilotOverlays.h"
#include "SurfaceRibbonSpecs.h"
#include "SurfaceSubDEventFilter.h"
#include "SurfaceSubDModelingCards.h"
#include "SurfaceWave2Cards.h"
#include "SurfaceWave2Controller.h"
#include "SurfaceWorkflowCards.h"
#include "viewer/SubDCageOverlay.h"
#include "viewer/Surface3DCurveOverlay.h"
#include "viewer/SurfaceAnalysisOverlay.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>
#include <TubeCAD/UI/Widgets/SurfaceInspectionStrip.h>
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>
#include <surface/SurfaceFitAndBRepTools.h>
#include <surface/SurfaceStartAndRoiTools.h>
#include <surface/SurfaceToolSession.h>
#include <surface/SurfaceWave2Tools.h>
#include <solid/SweepLoftTools.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Eigen/Geometry>
#include <GProp_GProps.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QKeyEvent>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QToolButton>
#include <QUndoStack>
#include <QWidget>

#include <cmath>
#include <iostream>
#include <memory>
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

// Synthetic cylindrical face feature for G2 Curvature Match against real OCCT Cylinder
class TestCylinderFeature final : public TubeCAD::Model::IFeature {
public:
    TestCylinderFeature(int id, double radiusMm, double halfLenMm)
        : m_id(id), m_name(QStringLiteral("RefCylinder")), m_r(radiusMm), m_halfLen(halfLenMm) {}
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& n) override { m_name = n; }
    QString typeName() const override { return QStringLiteral("TestCylinder"); }
    std::vector<int> dependencies() const override { return {}; }
    bool recompute() override {
        constexpr double kPi = 3.14159265358979323846;
        Handle(Geom_CylindricalSurface) cylSurf = new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), m_r);
        m_shape = BRepBuilderAPI_MakeFace(cylSurf, -kPi / 6.0, kPi / 6.0, -m_halfLen, m_halfLen, 1e-6).Face();
        m_valid = !m_shape.IsNull();
        m_dirty = false;
        return m_valid;
    }
    bool isDirty() const override { return m_dirty; }
    void setDirty(bool d) override { m_dirty = d; }
    bool isValid() const override { return m_valid; }
    QString errorMessage() const override { return {}; }
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    const TubeCAD::Model::FeatureShapeHistory* shapeHistory() const override { return nullptr; }
    bool isSuppressed() const override { return m_sup; }
    void setSuppressed(bool s) override { m_sup = s; }
private:
    int m_id = 0; QString m_name; double m_r = 80.0; double m_halfLen = 30.0;
    bool m_dirty = true; bool m_valid = false; bool m_sup = false; TopoDS_Shape m_shape;
};

std::shared_ptr<TubeCAD::App::ScanSessionState> makeSyntheticCurvedScanState()
{
    auto st = std::make_shared<TubeCAD::App::ScanSessionState>();
    std::vector<Eigen::Vector3f> verts;
    std::vector<Eigen::Vector3i> tris;
    constexpr int nx = 24, ny = 16;
    for (int j = 0; j <= ny; ++j) {
        const double y = (static_cast<double>(j) / ny - 0.5) * 140.0;
        for (int i = 0; i <= nx; ++i) {
            const double x = (static_cast<double>(i) / nx - 0.5) * 220.0;
            const double z = 6.0 * std::sin(x * 0.035) * std::cos(y * 0.03) + 2.0;
            verts.emplace_back(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
        }
    }
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int v0 = j * (nx + 1) + i;
            tris.emplace_back(v0, v0 + 1, v0 + nx + 2);
            tris.emplace_back(v0, v0 + nx + 2, v0 + nx + 1);
        }
    }
    std::vector<float> flatVerts;
    std::vector<float> flatNormals;
    flatVerts.reserve(tris.size() * 9ULL);
    flatNormals.reserve(tris.size() * 3ULL);
    for (const auto& t : tris) {
        const Eigen::Vector3f& a = verts[static_cast<size_t>(t.x())];
        const Eigen::Vector3f& b = verts[static_cast<size_t>(t.y())];
        const Eigen::Vector3f& c = verts[static_cast<size_t>(t.z())];
        Eigen::Vector3f n = (b - a).cross(c - a);
        const float nLen = n.norm();
        if (nLen > 1e-8f) n /= nLen; else n = Eigen::Vector3f::UnitZ();
        flatVerts.insert(flatVerts.end(), {a.x(), a.y(), a.z(), b.x(), b.y(), b.z(), c.x(), c.y(), c.z()});
        flatNormals.insert(flatNormals.end(), {n.x(), n.y(), n.z()});
    }
    st->rawMesh = TubeCAD::Scan::ImmutableRawMesh::fromTriangleSoup(std::move(flatVerts), std::move(flatNormals));
    st->bvh = TubeCAD::Scan::ScanBvh::build(st->rawMesh);
    return st;
}

void testRibbonFlyoutsAndCommandFinder()
{
    using namespace TubeCAD::UI;

    std::vector<RibbonCommandItemSpec> sfSpecs;
    TubeCAD::AppShell::appendSurfaceRibbonSpecs(sfSpecs);
    expect(sfSpecs.size() == 17ULL, "GB-SF-W2-11: Ribbon Tab #7 strictly preserves 17 top-level buttons");

    bool hasTorus = false, hasCone = false, hasDrawPlane = false, hasExtract3DCurve = false;
    for (const auto& s : sfSpecs) {
        expect(!s.id.startsWith(QLatin1String("surf.wave2.")), "0 surf.wave2.* top-level buttons on Ribbon");
        if (s.id == QLatin1String("surf.create_prim")) {
            for (const auto& sub : s.subActions) {
                if (sub.id == QLatin1String("surf.create_torus")) hasTorus = true;
                if (sub.id == QLatin1String("surf.create_cone")) hasCone = true;
                if (sub.id == QLatin1String("surf.draw_on_plane")) hasDrawPlane = true;
            }
        }
        if (s.id == QLatin1String("surf.trim_split")) {
            for (const auto& sub : s.subActions) {
                if (sub.id == QLatin1String("surf.extract_3d_curve")) hasExtract3DCurve = true;
            }
        }
    }
    expect(hasTorus && hasCone && hasDrawPlane, "Create ▾ flyout contains Torus, Cone, Draw on Plane");
    expect(hasExtract3DCurve, "Trim / Split ▾ flyout contains Extract 3D Curve");

    CommandManagerBarV2 bar;
    bar.setCommandSpecs(sfSpecs);
    bar.resize(1366, 118);
    bar.show();
    bar.setActiveDomainTab(ModernDomainTab::SurfaceSubD);
    QApplication::processEvents();
    expect(bar.actionCountForTab(ModernDomainTab::SurfaceSubD) == 17, "CommandManagerBarV2 renders exact 17 top-level Surface buttons");
    int maxRightX = 0;
    for (const auto& s : sfSpecs) {
        if (QToolButton* b = bar.actionButton(s.id)) {
            const int rx = b->mapTo(&bar, QPoint(0, 0)).x() + b->width();
            if (rx > maxRightX) maxRightX = rx;
        }
    }
    expect(maxRightX > 300 && maxRightX <= 1366, "GB-SF-W2-11: Surface Tab #7 fits cleanly within 1366 px");

    // Verify [S] Command Finder has exact 6 live surf.wave2.* items, 0 duplicates, 0 Roadmap text
    const auto allSpecs = TubeCAD::AppShell::buildModernRibbonSpecs();
    std::vector<FinderCommandItem> finder;
    for (const auto& s : allSpecs) {
        QString lbl = s.label; lbl.replace(QLatin1Char('\n'), QLatin1Char(' '));
        const QString tab = CommandManagerBarV2::domainTabLabel(s.tab);
        finder.push_back({s.id, lbl, tab, s.iconName, QString(), s.tooltip});
        for (const auto& sub : s.subActions) {
            if (sub.id == s.id) continue;
            finder.push_back({sub.id, sub.label, tab, sub.iconName, QString(), sub.tooltip});
        }
    }
    TubeCAD::AppShell::appendSheetMetalPhase2FinderItems(finder);
    TubeCAD::AppShell::appendSurfaceWave2FinderItems(finder);

    std::set<QString> uniqueSurfaceIds;
    int wave2Count = 0;
    bool foundSubTorus = false, foundSubCurve = false;
    for (const auto& it : finder) {
        if (it.id.startsWith(QLatin1String("surf."))) {
            expect(uniqueSurfaceIds.insert(it.id).second, "0 duplicate surf.* IDs in [S] Command Finder");
        }
        if (it.id == QLatin1String("surf.create_torus")) foundSubTorus = true;
        if (it.id == QLatin1String("surf.extract_3d_curve")) foundSubCurve = true;
        if (it.id.startsWith(QLatin1String("surf.wave2."))) {
            ++wave2Count;
            expect(it.tabName == QLatin1String("Surface / Sub-D (Wave 2)"), "Live Wave 2 Finder tabName updated");
            expect(!it.keywords.contains(QLatin1String("Roadmap"), Qt::CaseInsensitive), "Wave 2 Finder keywords live (no Roadmap text)");
        }
    }
    expect(wave2Count == 6 && foundSubTorus && foundSubCurve, "6/6 live surf.wave2.* + flyout sub-actions indexed in [S]");
}

void testAllFiveWave2HeadlessTools()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::SubDCore;

    auto sess = std::make_shared<SurfaceToolSession>();
    sess->beginNewSession(QStringLiteral("Wave2Test"));
    ToolContext ctx;

    // 1. SurfaceTorusConeDrawTool (SF-02) + Negatives
    {
        SurfaceTorusConeDrawTool torusTool(sess, 0);
        torusTool.onActivate(ctx);
        expect(torusTool.commit() != nullptr && sess->activeCage.faceCount() == 160ULL, "SF-02 Torus tool creates 160-quad manifold");
        CageTopologyStats st;
        expect(sess->activeCage.validate(st) && st.nonManifoldEdgeCount == 0 && st.quadRatio == 1.0, "Torus is 100% quad manifold");

        SurfaceTorusConeDrawTool coneTool(sess, 1);
        coneTool.onActivate(ctx);
        expect(coneTool.commit() != nullptr && sess->activeCage.validate(st) && st.quadRatio == 1.0, "SF-02 Cone (pureQuadCap) is 100% quad");

        SurfaceTorusConeDrawTool planeTool(sess, 2);
        planeTool.onActivate(ctx);
        planeTool.onPropertyChanged(QStringLiteral("planeTiltDeg"), 37.0);
        expect(planeTool.commit() != nullptr && sess->activeCage.validate(st) && st.quadRatio == 1.0, "SF-02 Draw on 37 deg Plane is 100% quad");
        bool hasNonZeroZ = false;
        for (const auto& p : sess->activeCage.vertices()) { if (std::abs(p.z()) > 1.0) hasNonZeroZ = true; }
        expect(hasNonZeroZ, "SF-02 Draw on 37 deg Plane respects 3D plane frame (not hardcoded XY Z=0)");

        // Negative: Torus r >= R
        const SubDCage snap = sess->activeCage;
        SurfaceTorusConeDrawTool badTorus(sess, 0);
        badTorus.onActivate(ctx);
        badTorus.onPropertyChanged(QStringLiteral("majorRadiusMm"), 15.0);
        badTorus.onPropertyChanged(QStringLiteral("minorRadiusMm"), 20.0);
        expect(badTorus.commit() == nullptr && badTorus.lastDiagnosticCode() == QLatin1String("ERR_INVALID_TORUS_PARAMS") &&
               sess->activeCage.vertexCount() == snap.vertexCount(),
               "Negative SF-02: invalid Torus returns ERR_INVALID_TORUS_PARAMS with 0 cage mutation");
    }

    // 2. SurfaceAlignGeomTool (SF-10) + Pin protection + Negative
    {
        sess->activeCage = SubDCage::makePlaneGrid(120.0, 80.0, 4, 2);
        sess->activeCage.vertices()[1].y() += 4.5;
        sess->activeCage.vertices()[2].y() -= 3.2;
        sess->activeCage.setVertexPinned(0, true);
        const Eigen::Vector3d pinBefore = sess->activeCage.vertices()[0];
        sess->selectedVertices = {0, 1, 2, 3, 4};

        SurfaceAlignGeomTool colTool(sess, 0);
        colTool.onActivate(ctx);
        colTool.onPropertyChanged(QStringLiteral("useEndpointsLine"), true);
        expect(colTool.commit() != nullptr, "SF-10 Collinear tool commits");
        expect((sess->activeCage.vertices()[0] - pinBefore).norm() < 1e-12, "SF-10 Collinear keeps pinned vertex at 0.000 mm move");

        sess->selectedEdges = {{0, 1}, {1, 2}, {2, 3}};
        SurfaceAlignGeomTool eqTool(sess, 3);
        eqTool.onActivate(ctx);
        eqTool.onPropertyChanged(QStringLiteral("equalLengthMode"), 2);
        eqTool.onPropertyChanged(QStringLiteral("targetLengthMm"), 25.0);
        expect(eqTool.commit() != nullptr, "SF-10 Equal Length TargetMm tool commits");
        const double l0 = (sess->activeCage.vertices()[1] - sess->activeCage.vertices()[0]).norm();
        expect(std::abs(l0 - 25.0) <= 0.02, "SF-10 Equal Length achieves target 25.0 mm");

        SurfaceAlignGeomTool badEq(sess, 3);
        badEq.onActivate(ctx);
        badEq.onPropertyChanged(QStringLiteral("equalLengthMode"), 2);
        badEq.onPropertyChanged(QStringLiteral("targetLengthMm"), 0.0);
        expect(badEq.commit() == nullptr && badEq.lastDiagnosticCode() == QLatin1String("ERR_ALIGN_DEGENERATE_EDGE"),
               "Negative SF-10: zero target length rejected with ERR_ALIGN_DEGENERATE_EDGE");
    }

    // 3. SurfaceDeformQuadizeTool (SF-22) + Live Preview non-mutation + Quadize + Negative
    {
        sess->activeCage = SubDCage::makePlaneGrid(120.0, 60.0, 6, 3);
        const Eigen::Vector3d tipBefore = sess->activeCage.vertices().back();
        SurfaceDeformQuadizeTool bendTool(sess, 0);
        bendTool.onActivate(ctx);
        bendTool.onPropertyChanged(QStringLiteral("angleDeg"), 90.0);
        SubDCage preview;
        expect(bendTool.buildPreviewCage(preview) && preview.vertexCount() == sess->activeCage.vertexCount() &&
               (preview.vertices().back() - tipBefore).norm() > 10.0,
               "SF-22 Bend live preview bends tip without mutating activeCage");
        expect((sess->activeCage.vertices().back() - tipBefore).norm() < 1e-12, "Live preview leaves activeCage untouched");
        expect(bendTool.commit() != nullptr && (sess->activeCage.vertices().back() - tipBefore).norm() > 10.0, "SF-22 Bend commits");

        // Negative Taper <= 0.05
        SurfaceDeformQuadizeTool badTaper(sess, 2);
        badTaper.onActivate(ctx);
        badTaper.onPropertyChanged(QStringLiteral("endScale"), 0.02);
        expect(badTaper.commit() == nullptr && badTaper.lastDiagnosticCode() == QLatin1String("ERR_DEFORM_DEGENERATE_SCALE"),
               "Negative SF-22: degenerate taper returns ERR_DEFORM_DEGENERATE_SCALE");

        // Quadize mixed triangle cage
        SubDCage triCage;
        triCage.vertices() = {{0, 0, 0}, {40, 0, 0}, {40, 40, 0}, {0, 40, 0}, {20, 60, 0}};
        triCage.faces() = {{0, 1, 2}, {0, 2, 3}, {3, 2, 4}};
        sess->activeCage = triCage;
        SurfaceDeformQuadizeTool quadTool(sess, 5);
        quadTool.onActivate(ctx);
        CageTopologyStats qSt;
        expect(quadTool.commit() != nullptr && sess->activeCage.validate(qSt) && qSt.quadRatio == 1.0 && qSt.nonManifoldEdgeCount == 0,
               "SF-22 Quadize tool outputs 100% quad manifold");
    }

    // 4. SurfaceMultiResLodTool (SF-24) + Budget negative
    {
        sess->scanState = makeSyntheticCurvedScanState();
        sess->activeCage = SubDCage::makePlaneGrid(180.0, 110.0, 4, 3);
        const size_t l0Faces = sess->activeCage.faceCount();

        SurfaceMultiResLodTool lodTool(sess);
        lodTool.onActivate(ctx);
        lodTool.onPropertyChanged(QStringLiteral("action"), 0);
        lodTool.onPropertyChanged(QStringLiteral("targetLevel"), 2);
        expect(lodTool.commit() != nullptr && sess->wave2Ext.multiResLod.has_value() &&
               sess->wave2Ext.multiResLod->activeEditLevel == 2 &&
               sess->activeCage.faceCount() == l0Faces &&
               sess->lastLodResult.cage.faceCount() == l0Faces * 16ULL,
               "SF-24 L2 Bake stores Darboux deltas while keeping activeCage at L0 (no double subdivision)");

        lodTool.onPropertyChanged(QStringLiteral("targetLevel"), 3);
        expect(lodTool.commit() == nullptr && lodTool.lastDiagnosticCode() == QLatin1String("ERR_LOD_FACE_BUDGET_EXCEEDED"),
               "Negative SF-24: LOD level 3 rejected with ERR_LOD_FACE_BUDGET_EXCEEDED");

        lodTool.onPropertyChanged(QStringLiteral("action"), 2);
        expect(lodTool.commit() != nullptr && !sess->wave2Ext.multiResLod.has_value(), "SF-24 Clear LOD resets multiResLod");
    }

    // 5. SurfacePowerShellAndDimTool (SF-31) + Overconstrained negative
    {
        sess->activeCage = SubDCage::makeBox(60.0, 60.0, 40.0, 2, 2, 2);
        for (size_t fi = 0; fi < sess->activeCage.faceCount(); ++fi) {
            sess->activeCage.setFaceBoundaryGroup(static_cast<int>(fi), (fi % 2 == 0) ? 0 : 1);
        }
        SurfacePowerShellAndDimTool psTool(sess, 0);
        psTool.onActivate(ctx);
        psTool.onPropertyChanged(QStringLiteral("thicknessMm"), 2.0);
        psTool.onPropertyChanged(QStringLiteral("useVariableThickness"), true);
        psTool.onPropertyChanged(QStringLiteral("secondaryThicknessMm"), 4.0);
        psTool.setOpenFaceIndices({0});
        expect(psTool.commit() != nullptr && sess->wave2Ext.powerShellEnabled &&
               sess->lastPowerShellResult.piercedFaceCount == 1 &&
               sess->lastPowerShellResult.maxOuterSkinDriftMm <= 0.02,
               "SF-31 Power Shell 5.0 commits variable-t + piercing with OuterSkin drift <= 0.02 mm");

        sess->activeCage = SubDCage::makePlaneGrid(100.0, 60.0, 2, 2);
        SubDDimensionConstraint c1;
        c1.id = 1; c1.kind = SubDDimConstraintKind::EdgeLengthMm; c1.vA = 0; c1.vB = 1; c1.targetValue = 35.0;
        SurfacePowerShellAndDimTool dimTool(sess, 1);
        dimTool.onActivate(ctx);
        dimTool.setDimensionConstraints({c1});
        expect(dimTool.commit() != nullptr && sess->lastDimensionResult.maxDistResidualMm <= 0.01,
               "SF-31 Dimension Solver converges <= 0.01 mm");

        // Negative: overconstrained conflicting edge lengths
        const SubDCage snap = sess->activeCage;
        SubDDimensionConstraint c2 = c1; c2.id = 2; c2.targetValue = 80.0;
        dimTool.setDimensionConstraints({c1, c2});
        expect(dimTool.commit() == nullptr && dimTool.lastDiagnosticCode() == QLatin1String("ERR_SUBD_DIM_OVERCONSTRAINED") &&
               !sess->lastDimensionResult.conflictingConstraintIds.empty() &&
               (sess->activeCage.vertices()[1] - snap.vertices()[1]).norm() < 1e-12,
               "Negative SF-31: overconstrained system returns ERR_SUBD_DIM_OVERCONSTRAINED with 0 cage mutation");
    }
}

void test3DCurveOverlayAndRayPicking()
{
    using namespace TubeCAD::Model;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::AppShell;

    PartDocument doc;
    auto sf = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    SubDCage cage = SubDCage::makePlaneGrid(100.0, 60.0, 4, 2);
    for (auto& p : cage.vertices()) p.z() = 12.0 * std::cos(p.x() * 0.03);
    cage.setEdgeCrease(0, 1, SubDCage::kHardCreaseSharpness);
    sf->setCage(cage);
    auto* sfPtr = sf.get();
    doc.addFeature(std::move(sf));

    auto cf = std::make_unique<SubD3DCurveFeature>(doc.nextObjectId());
    cf->setSourceFeature(sfPtr);
    cf->setSelectedEdges({{0, 1}, {1, 2}, {2, 3}, {3, 4}});
    auto* cfPtr = cf.get();
    doc.addFeature(std::move(cf));
    doc.recompute();

    expect(cfPtr->isValid() && cfPtr->maxDeviationMm() <= 0.01, "SubD3DCurveFeature computes valid C2 wire <= 0.01 mm");

    Surface3DCurveOverlay overlay(nullptr); // headless-safe
    expect(overlay.upsertCurveFeature(*cfPtr) && overlay.curveCount() == 1ULL && overlay.totalSamplePointCount() >= 8ULL,
           "Surface3DCurveOverlay ingests curved SubD3DCurveFeature headlessly");
    expect(overlay.lineWidthPx() == 2.5f, "Surface3DCurveOverlay line width == 2.5 px");
    const auto lightRgb = overlay.activeLineColorRgb();
    expect(lightRgb[0] == 6 && lightRgb[1] == 182 && lightRgb[2] == 212, "Photo Booth curve color == #06B6D4");
    overlay.setDarkTheme(true);
    const auto darkRgb = overlay.activeLineColorRgb();
    expect(darkRgb[0] == 34 && darkRgb[1] == 211 && darkRgb[2] == 238, "Dark Sky curve color == #22D3EE");

    // Ray pick directly onto boundary curve y = -30, z = 0
    int pickedId = -1;
    std::vector<TopoRef> pickedRefs;
    const bool hit = overlay.pickNearestCurve(Eigen::Vector3d(0.0, -30.0, 50.0), Eigen::Vector3d(0.0, 0.0, -1.0),
                                              5.0, pickedId, &pickedRefs);
    expect(hit && pickedId == cfPtr->id() && !pickedRefs.empty(),
           "Surface3DCurveOverlay direct 3D ray picking returns featureId + TopoRef edges for Sweep");
    int missId = -1;
    expect(!overlay.pickNearestCurve(Eigen::Vector3d(0.0, 90.0, 50.0), Eigen::Vector3d(0.0, 0.0, -1.0), 5.0, missId),
           "Surface3DCurveOverlay ray far from curve cleanly misses");
    overlay.setHighlightedCurve(pickedId);
    expect(overlay.highlightedFeatureId() == pickedId, "Curve highlight tracked");
    overlay.clearAll();
    expect(overlay.curveCount() == 0ULL, "Surface3DCurveOverlay clearAll removes entries");
}

void testZeroOverlapDualThemeCardMatrix()
{
    using namespace TubeCAD::UI;
    using namespace TubeCAD::AppShell;

    QWidget viewport;
    viewport.resize(1106, 564);
    viewport.show();

    auto* headsUp = new HeadsUpViewPillV2(&viewport);
    auto* isoCube = new ViewCubeOverlayWidget(&viewport);
    isoCube->setCompactTriadMode(true);
    auto* strip = new SurfaceInspectionStrip(&viewport);
    auto* crumbs = new SelectionBreadcrumbBar(&viewport);
    auto* ctrlK = new TubeCAD::CopilotCtrlKPaletteWidget(&viewport);
    auto* thicken = new SurfaceDiagnosticThickenCard(&viewport);
    SurfaceWave2Cards w2Cards(&viewport);
    SurfaceSubDModelingCards modCards(&viewport);
    SurfaceWorkflowCards wfCards(&viewport);

    headsUp->show(); isoCube->show(); strip->show(); ctrlK->show();

    // Populate worst-case clamped + expanded Power Shell on Thicken card
    SurfaceThickenDiagView diag;
    diag.thicknessMm = 3.0;
    diag.minThicknessMm = 1.4;
    diag.meanThicknessMm = 2.6;
    diag.warnClamped = true;
    diag.clampedVertexIndices = {1, 2, 3, 4};
    diag.perVertexThicknessMm = {3.0, 1.4, 1.5, 1.6, 1.7};
    thicken->setThickenDiagnostics(diag);
    thicken->setPowerShellExpanded(true);
    expect(thicken->isPowerShellExpanded(), "Diagnostic Thicken Power Shell 5.0 section expands");

    TubeCAD::SubDCore::SubDDimensionConstraint dc;
    dc.id = 1; dc.kind = TubeCAD::SubDCore::SubDDimConstraintKind::EdgeLengthMm; dc.targetValue = 30.0;

    const std::vector<QSize> vpSizes = {QSize(1106, 564), QSize(1660, 906)};
    for (bool dark : {false, true}) {
        w2Cards.applyTheme(dark);
        modCards.applyTheme(dark);
        wfCards.applyTheme(dark);
        thicken->setDarkTheme(dark);
        ctrlK->applyTheme(dark);
        strip->setDarkTheme(dark);

        for (const QSize& sz : vpSizes) {
            viewport.resize(sz);
            headsUp->repositionInParent(viewport.rect());
            isoCube->move(12, sz.height() - isoCube->height() - 12);
            strip->repositionInViewport(sz);

            auto checkCard = [&](QWidget* card, const char* tag) {
                if (!card) { expect(false, tag); return; }
                crumbs->setChain({{QStringLiteral("body"), 1, QStringLiteral("SubD1"), false},
                                  {QStringLiteral("feature"), 2, QStringLiteral("Wave2"), true}});
                ctrlK->repositionInViewport(&viewport);
                QApplication::processEvents();

                expect(overlapAreaPx2(card->geometry(), isoCube->geometry()) == 0, tag);
                expect(overlapAreaPx2(card->geometry(), headsUp->geometry()) == 0, tag);
                expect(overlapAreaPx2(card->geometry(), strip->geometry()) == 0, tag);
                expect(overlapAreaPx2(card->geometry(), crumbs->geometry()) == 0, tag);
                expect(overlapAreaPx2(card->geometry(), ctrlK->geometry()) == 0, tag);
            };

            w2Cards.showDeformCard(0);
            checkCard(w2Cards.deformCard(), "GB-SF-W2-11: 0 px^2 overlap SurfaceDeformCard vs HUD/*Iso/Breadcrumb/CtrlK");
            w2Cards.showAlignGeomCard(3);
            checkCard(w2Cards.alignGeomCard(), "GB-SF-W2-11: 0 px^2 overlap SurfaceAlignGeomCard vs HUD/*Iso/Breadcrumb/CtrlK");
            w2Cards.showDimensionCard({dc});
            checkCard(w2Cards.dimensionCard(), "GB-SF-W2-11: 0 px^2 overlap SurfaceDimensionCard vs HUD/*Iso/Breadcrumb/CtrlK");
            w2Cards.hideAllCards();

            modCards.showCadMatchTab(true, 4, 2);
            checkCard(modCards.flattenPinCard(), "GB-SF-W2-11: 0 px^2 overlap CAD Match G2 card vs HUD/*Iso/Breadcrumb/CtrlK");
            modCards.hideAllCards();

            wfCards.showShrinkWrapCard(false, 0.5, 0.1, 0.2, 0.3, true);
            wfCards.setShrinkWrapLevel(2);
            checkCard(wfCards.shrinkWrapCard(), "GB-SF-W2-11: 0 px^2 overlap Shrink Wrap L2 LOD card vs HUD/*Iso/Breadcrumb/CtrlK");
            wfCards.hideAllCards();

            thicken->repositionInParent(viewport.rect());
            thicken->show();
            checkCard(thicken, "GB-SF-W2-11: 0 px^2 overlap Expanded PowerShell+Clamped Thicken card vs *Iso/Breadcrumb/CtrlK");
            thicken->hide();
        }
    }

    // Dark Sky inactive selection contrast check
    w2Cards.applyTheme(true);
    thicken->setDarkTheme(true);
    expect(w2Cards.dimensionCard() && w2Cards.dimensionCard()->styleSheet().contains(QLatin1String("item:selected:!active")),
           "Dark Sky SurfaceDimensionCard styles inactive selected list items dark");
    expect(thicken->styleSheet().contains(QLatin1String("item:selected:!active")),
           "Dark Sky SurfaceDiagnosticThickenCard styles inactive selected list items dark");
}

void testLiveControllerEscMutualExclusionAndInvariants()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::Model;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::UI;
    using namespace TubeCAD::AppShell;

    QWidget host;
    host.resize(1106, 564);
    host.show();

    PartDocument doc;
    QUndoStack undo;
    auto sess = std::make_shared<SurfaceToolSession>();
    sess->partDocument = &doc;
    sess->scanState = makeSyntheticCurvedScanState();

    SurfaceSubDModelingCards modCards(&host);
    SurfaceWorkflowCards wfCards(&host);
    SurfaceDiagnosticThickenCard thickenCard(&host);
    SheetMetalFoldSimBar foldBar(&host);
    SubDCageOverlay cageOverlay(nullptr);
    SurfaceAnalysisOverlay analysisOverlay(nullptr);

    int dismissGhostCount = 0;
    SurfaceWave2HostHooks hooks;
    hooks.session = sess;
    hooks.partDoc = &doc;
    hooks.undoStack = &undo;
    hooks.modelingCards = &modCards;
    hooks.workflowCards = &wfCards;
    hooks.thickenCard = &thickenCard;
    hooks.cageOverlay = &cageOverlay;
    hooks.analysisOverlay = &analysisOverlay;
    hooks.isInSubDEditMode = [sess]() { return sess->inSubDEditMode; };
    hooks.enterSubDEditMode = [sess]() { return sess->beginNewSession(QStringLiteral("SubD_W2")); };
    hooks.syncOverlayTopology = [&]() { cageOverlay.setCage(sess->activeCage); };
    hooks.hideSiblingCards = [&]() { modCards.hideAllCards(); wfCards.hideAllCards(); thickenCard.hide(); };
    hooks.openShrinkWrapCard = [&]() { wfCards.showShrinkWrapCard(false, 0.5, 0.0, 0.0, 0.0, false); };
    hooks.dismissGhost = [&]() { ++dismissGhostCount; };
    hooks.hideFoldSim = [&]() { foldBar.hide(); };

    SurfaceWave2Controller ctrl(hooks, nullptr);
    ctrl.setViewportHost(&host);
    ctrl.connectSiblingCards();

    // 1. All 6/6 live surf.wave2.* commands + flyout sub-actions fire real behavior + dismissGhostOnUserAction()
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.torus_cone")) && sess->inSubDEditMode && sess->activeCage.faceCount() == 160ULL,
           "Live [S] surf.wave2.torus_cone creates Torus & enters Sub-D Edit Mode");
    expect(ctrl.handleCommand(QStringLiteral("surf.create_cone")) && sess->activeCage.faceCount() > 0ULL,
           "Flyout surf.create_cone runs live");
    expect(ctrl.handleCommand(QStringLiteral("surf.draw_on_plane")) && sess->activeCage.faceCount() == 16ULL,
           "Flyout surf.draw_on_plane runs live");
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.align_collinear")) && ctrl.wave2Cards()->alignGeomCard()->isVisible(),
           "Live [S] surf.wave2.align_collinear opens SurfaceAlignGeomCard");
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.curve_deform")) && ctrl.wave2Cards()->deformCard()->isVisible(),
           "Live [S] surf.wave2.curve_deform opens SurfaceDeformCard");
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.bake_lod")) && wfCards.shrinkWrapCard()->isVisible() && wfCards.shrinkWrapLevel() == 2,
           "Live [S] surf.wave2.bake_lod opens Shrink Wrap card pre-selected on L2 LOD");
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.g2_match")) && modCards.flattenPinCard()->isVisible() &&
           modCards.flattenPinTabs()->currentIndex() == 2 && modCards.isCadG2Checked(),
           "Live [S] surf.wave2.g2_match opens CAD Match Tab 3 with G2 Curvature checked");
    expect(ctrl.handleCommand(QStringLiteral("surf.wave2.dimension_subd")) && ctrl.wave2Cards()->dimensionCard()->isVisible(),
           "Live [S] surf.wave2.dimension_subd opens SurfaceDimensionCard");
    expect(dismissGhostCount >= 8, "dismissGhostOnUserAction() invoked on every Wave 2 command");

    // 2. Mutual Exclusion <-> SheetMetalFoldSimBar
    foldBar.show();
    ctrl.onSheetMetalFoldSimVisibilityChanged(true);
    expect(!ctrl.hasVisibleWave2Card(), "Opening FoldSimBar auto-hides Wave 2 cards");
    ctrl.handleCommand(QStringLiteral("surf.wave2.curve_deform"));
    expect(ctrl.hasVisibleWave2Card() && !foldBar.isVisible(), "Opening Wave 2 card auto-hides FoldSimBar");

    // 3. Esc 4-step cascade closes Wave 2 card WITHOUT exiting SubDEditMode
    SurfaceSubDEventFilter evFilter(&host, &host);
    evFilter.setInSubDEditModeCallback([sess]() { return sess->inSubDEditMode; });
    evFilter.setHasActiveSubToolCallback([&]() { return ctrl.hasVisibleWave2Card(); });
    evFilter.setHasSelectionCallback([sess]() { return !sess->selectedVertices.empty(); });
    QObject::connect(&evFilter, &SurfaceSubDEventFilter::escapeCloseSubToolRequested, [&]() { ctrl.hideAllWave2Cards(); });
    QObject::connect(&evFilter, &SurfaceSubDEventFilter::escapeClearSelectionRequested, [&]() { sess->clearSelection(); });
    evFilter.installLifo();
    QKeyEvent escStep2(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&host, &escStep2);
    expect(!ctrl.hasVisibleWave2Card() && sess->inSubDEditMode,
           "Esc Step 2 closes SurfaceDeformCard while keeping SubDEditMode active");
    QKeyEvent escStep4(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&host, &escStep4);
    expect(sess->inSubDEditMode && evFilter.escapeLevel4ConsumedCount() == 1,
           "Esc Step 4 consumes idle Esc and NEVER exits SubDEditMode");
    evFilter.uninstall();

    // 4. G2 Curvature Match via Tab 3 against real OCCT Cylinder (1-ring warns WARN_G2_UNDERCONSTRAINED_RING, 2-ring converges G2)
    auto cyl = std::make_unique<TestCylinderFeature>(doc.nextObjectId(), 80.0, 30.0);
    doc.addFeature(std::move(cyl));
    doc.recompute();
    {
        constexpr double kPi = 3.14159265358979323846;
        const double R = 80.0, uMin = -kPi / 6.0, uMax = kPi / 6.0, zTop = 30.0;
        const int nU = 6;
        SubDCage oneRing;
        for (int j = 0; j <= 1; ++j) {
            const double z = zTop + j * 15.0;
            const double r = R + (j == 0 ? 1.5 : 0.0);
            for (int i = 0; i <= nU; ++i) {
                const double u = uMin + (uMax - uMin) * (static_cast<double>(i) / nU);
                oneRing.addVertex({r * std::cos(u), r * std::sin(u), z});
            }
        }
        for (int i = 0; i < nU; ++i) {
            oneRing.addFace({i, i + 1, (nU + 1) + i + 1, (nU + 1) + i}, 0);
        }
        sess->activeCage = oneRing;
        sess->selectedVertices = {0, 1, 2, 3, 4, 5, 6};
    }
    emit modCards.cadMatchG2ApplyRequested(false);
    expect(sess->lastG2MatchResult.ok && sess->lastG2MatchResult.underconstrainedRing &&
           ctrl.lastDiagnosticCode() == QLatin1String("WARN_G2_UNDERCONSTRAINED_RING"),
           "G2 Match on 1-ring cage cleanly emits WARN_G2_UNDERCONSTRAINED_RING without crash");

    {
        constexpr double kPi = 3.14159265358979323846;
        const double R = 80.0, uMin = -kPi / 6.0, uMax = kPi / 6.0, zTop = 30.0;
        const int nU = 6, nV = 4;
        SubDCage multiRing;
        for (int j = 0; j <= nV; ++j) {
            const double z = zTop + j * 15.0;
            const double r = R + (j == 0 ? 1.5 : (j == 1 ? 0.8 : 0.0));
            for (int i = 0; i <= nU; ++i) {
                const double u = uMin + (uMax - uMin) * (static_cast<double>(i) / nU);
                multiRing.addVertex({r * std::cos(u), r * std::sin(u), z});
            }
        }
        for (int j = 0; j < nV; ++j) {
            for (int i = 0; i < nU; ++i) {
                const int a = j * (nU + 1) + i;
                multiRing.addFace({a, a + 1, a + (nU + 1) + 1, a + (nU + 1)}, 0);
            }
        }
        sess->activeCage = multiRing;
        sess->selectedVertices = {0, 1, 2, 3, 4, 5, 6};
    }
    emit modCards.cadMatchG2ApplyRequested(false);
    expect(sess->lastG2MatchResult.ok && !sess->lastG2MatchResult.underconstrainedRing &&
           sess->lastG2MatchResult.maxG0ErrorMm <= 0.05 && sess->lastG2MatchResult.maxG1AngleDeg <= 0.5 &&
           sess->lastG2MatchResult.meetsG2Tol,
           "G2 Match on multi-ring cage via Tab 3 meets full G0/G1/G2 tolerances");

    // 4b. Live Deform Preview + Reset + Apply, RMB Wave 2 actions, ShrinkWrap L2 LOD + Clear, PowerShell, Dimensions ID uniqueness
    {
        sess->activeCage = SubDCage::makePlaneGrid(120.0, 60.0, 4, 2);
        const Eigen::Vector3d tip0 = sess->activeCage.vertices().back();
        emit modCards.rmbActionTriggered(QStringLiteral("wave2_deform"));
        expect(ctrl.wave2Cards()->deformCard()->isVisible(), "RMB wave2_deform opens SurfaceDeformCard");
        SurfaceDeformCardParams dp; dp.modeIdx = 0; dp.angleDeg = 60.0;
        emit ctrl.wave2Cards()->deformPreviewRequested(dp);
        expect((sess->activeCage.vertices().back() - tip0).norm() < 1e-12, "Deform live preview does not mutate activeCage");
        emit ctrl.wave2Cards()->deformResetRequested();
        expect((sess->activeCage.vertices().back() - tip0).norm() < 1e-12, "Deform reset restores preview cleanly");
        emit ctrl.wave2Cards()->deformApplyRequested(dp);
        expect((sess->activeCage.vertices().back() - tip0).norm() > 5.0, "Deform apply commits bend to activeCage");

        emit modCards.rmbActionTriggered(QStringLiteral("wave2_align_geom"));
        expect(ctrl.wave2Cards()->alignGeomCard()->isVisible(), "RMB wave2_align_geom opens SurfaceAlignGeomCard");

        // Shrink Wrap L2 LOD + Clear to L0 + Topology-reset clears stale LOD
        sess->activeCage = SubDCage::makePlaneGrid(160.0, 100.0, 4, 3);
        emit wfCards.shrinkWrapL2LodRequested(0.5, 40.0, true, true);
        expect(sess->wave2Ext.multiResLod.has_value() && sess->wave2Ext.multiResLod->activeEditLevel == 2,
               "ShrinkWrap L2 LOD signal bakes Darboux hierarchy");
        ctrl.handleCommand(QStringLiteral("surf.create_torus"));
        expect(!sess->wave2Ext.multiResLod.has_value(), "Replacing primitive topology clears stale multiResLod");
        sess->activeCage = SubDCage::makePlaneGrid(160.0, 100.0, 4, 3);
        emit wfCards.shrinkWrapL2LodRequested(0.5, 40.0, true, true);
        emit wfCards.shrinkWrapClearToL0Requested();
        expect(!sess->wave2Ext.multiResLod.has_value(), "ShrinkWrap Clear to L0 signal removes multiResLod");

        // Power Shell 5.0 (negative closed-without-pierce -> ERR_POWERSHELL_NO_OPEN_FACES, then positive with pierced face)
        sess->activeCage = SubDCage::makeBox(60.0, 60.0, 40.0, 2, 2, 2);
        sess->selectedFaces.clear();
        emit thickenCard.applyPowerShellRequested(2.0, true, 0, 0.0, true, 4.0, false, true);
        expect(!sess->wave2Ext.powerShellEnabled && ctrl.lastDiagnosticCode() == QLatin1String("ERR_POWERSHELL_NO_OPEN_FACES"),
               "Negative Power Shell 5.0 on closed box without pierced faces emits ERR_POWERSHELL_NO_OPEN_FACES");
        sess->selectedFaces = {0};
        emit thickenCard.applyPowerShellRequested(2.0, true, 0, 0.0, true, 4.0, true, true);
        expect(sess->wave2Ext.powerShellEnabled && sess->lastPowerShellResult.thicken.ok &&
               sess->lastPowerShellResult.piercedFaceCount == 1,
               "Diagnostic Thicken Power Shell 5.0 signal commits variable-t + piercing + auto-relief");
        emit thickenCard.openSubDDimensionsRequested();
        expect(ctrl.wave2Cards()->dimensionCard()->isVisible(), "Thicken card opens SurfaceDimensionCard");

        // Dimension Add with pre-existing ID=10 avoids ID collision, Solve converges, Clear resets
        sess->activeCage = SubDCage::makePlaneGrid(100.0, 60.0, 2, 2);
        SubDDimensionConstraint existing; existing.id = 10; existing.kind = SubDDimConstraintKind::EdgeLengthMm;
        existing.vA = 0; existing.vB = 1; existing.targetValue = 40.0;
        sess->wave2Ext.dimensionConstraints = {existing};
        sess->selectedVertices = {1, 2};
        emit ctrl.wave2Cards()->dimensionAddRequested(1, 35.0);
        expect(sess->wave2Ext.dimensionConstraints.size() == 2ULL &&
               sess->wave2Ext.dimensionConstraints[1].id > 10,
               "Dimension Add allocates unique ID > existing loaded IDs");
        emit ctrl.wave2Cards()->dimensionSolveRequested();
        expect(sess->lastDimensionResult.ok && sess->lastDimensionResult.maxDistResidualMm <= 0.01,
               "Dimension Solve via card converges <= 0.01 mm");
        emit ctrl.wave2Cards()->dimensionClearRequested();
        expect(sess->wave2Ext.dimensionConstraints.empty() && !sess->wave2Ext.dimensionsEnabled,
               "Dimension Clear resets constraints");
    }

    // 5. Extract 3D Curve -> commits real SubD3DCurveFeature + Surface3DCurveOverlay + Undo/Redo + Rollback sync
    sess->inSubDEditMode = false;
    auto sf = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    sf->setCage(SubDCage::makePlaneGrid(100.0, 60.0, 4, 2));
    doc.addFeature(std::move(sf));
    doc.recompute();
    sess->selectedEdges = {{0, 1}, {1, 2}, {2, 3}, {3, 4}};
    expect(ctrl.handleCommand(QStringLiteral("surf.extract_3d_curve")) && ctrl.lastCreatedCurveFeatureId() > 0 &&
           ctrl.curveOverlay()->curveCount() == 1ULL,
           "Flyout surf.extract_3d_curve commits valid SubD3DCurveFeature & populates Surface3DCurveOverlay");
    doc.setRollbackIndex(0);
    ctrl.syncDocumentCurvesToOverlay();
    expect(ctrl.curveOverlay()->curveCount() == 0ULL, "Timeline rollback hides rolled-back SubD3DCurveFeature from overlay");
    doc.setRollbackIndex(-1);
    ctrl.syncDocumentCurvesToOverlay();
    expect(ctrl.curveOverlay()->curveCount() == 1ULL, "Rolling timeline to end restores SubD3DCurveFeature in overlay");
    undo.undo();
    expect(ctrl.curveOverlay()->curveCount() == 0ULL, "Undo removes SubD3DCurveFeature from document & overlay");
    undo.redo();
    expect(ctrl.curveOverlay()->curveCount() == 1ULL, "Redo restores SubD3DCurveFeature & overlay");

    // 6. Hard repo invariants
    expect(FeatureRegistry::instance().allDefinitions().size() == 17ULL,
           "Invariant: FeatureRegistry::allDefinitions().size() == 17 preserved");
    expect(ThemeManager::availableFusionIconNames().size() == 19,
           "Invariant: ThemeManager::availableFusionIconNames().size() == 19 preserved");
}

void testWave2DeepIntegrationAndRegressions()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::Model;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::UI;
    using namespace TubeCAD::AppShell;

    // R1. Dark Sky SurfaceDiagnosticThickenCard QScrollArea viewport has ZERO bright/white background leak
    {
        QWidget vp;
        vp.resize(1106, 564);
        vp.show();
        SurfaceDiagnosticThickenCard card(&vp);
        card.setDarkTheme(true);
        card.setPowerShellExpanded(true);
        card.repositionInParent(vp.rect());
        card.show();
        QApplication::processEvents();

        auto* scroll = card.findChild<QScrollArea*>(QStringLiteral("ThickenScrollArea"));
        expect(scroll != nullptr && scroll->viewport() != nullptr && !scroll->viewport()->autoFillBackground(),
               "R1: ThickenScrollArea viewport disables bright system autoFillBackground");
        if (scroll && scroll->viewport()) {
            const QImage img = card.grab().toImage();
            const QPoint vpCenter = scroll->viewport()->mapTo(&card, QPoint(scroll->viewport()->width() / 2, scroll->viewport()->height() / 2));
            const QColor c = img.pixelColor(std::clamp(vpCenter.x(), 4, img.width() - 5),
                                            std::clamp(vpCenter.y(), 4, img.height() - 5));
            const QColor marginC = img.pixelColor(scroll->x() + 2, scroll->y() + 2);
            expect(marginC.red() < 65 && marginC.green() < 75 && marginC.blue() < 90,
                   "R1: Dark Sky ThickenScrollArea renders seamless dark background (0 white/gray leak)");
            expect(c.red() < 120 || c.blue() > 80, "R1: Dark Sky ThickenScrollArea center is dark-themed");
        }
    }

    // R2. Real Wave 2 Async Finish (L2 LOD + Power Shell 5.0), SHA-256 Cache Hit, Edit Round-Trip,
    //     L0 Drag + [Tab] at L2 LOD, Clear-to-L0 Preservation, Thicken Remove/Apply PowerShell Clearing,
    //     Selected-Edges G2 Match, Stale-Edge 3D Curve Guard & SweepTool Direct Curve Pick
    {
        QWidget host;
        host.resize(1106, 564);
        host.show();

        PartDocument doc;
        QUndoStack undo;
        auto sess = std::make_shared<SurfaceToolSession>();
        sess->partDocument = &doc;
        sess->scanState = makeSyntheticCurvedScanState();

        SurfaceSubDModelingCards modCards(&host);
        SurfaceWorkflowCards wfCards(&host);
        SurfaceDiagnosticThickenCard thickenCard(&host);
        SubDCageOverlay cageOverlay(nullptr);
        SurfaceAnalysisOverlay analysisOverlay(nullptr);

        int lastCommittedFeatId = -1;
        SurfaceWave2HostHooks hooks;
        hooks.session = sess;
        hooks.partDoc = &doc;
        hooks.undoStack = &undo;
        hooks.modelingCards = &modCards;
        hooks.workflowCards = &wfCards;
        hooks.thickenCard = &thickenCard;
        hooks.cageOverlay = &cageOverlay;
        hooks.analysisOverlay = &analysisOverlay;
        hooks.isInSubDEditMode = [sess]() { return sess->inSubDEditMode; };
        hooks.enterSubDEditMode = [sess]() { return sess->beginNewSession(QStringLiteral("SubD_W2_Async")); };
        hooks.syncOverlayTopology = [&]() { cageOverlay.setCage(sess->activeCage); };
        hooks.hideSiblingCards = [&]() { modCards.hideAllCards(); wfCards.hideAllCards(); thickenCard.hide(); };
        hooks.openShrinkWrapCard = [&]() { wfCards.showShrinkWrapCard(false, 0.5, 0.0, 0.0, 0.0, false); };
        hooks.commitConvertedResult = [&](const TubeCAD::SurfaceBRep::BRepConversionResult& res, const QString& sha) {
            const int newId = doc.nextObjectId();
            auto feat = std::make_unique<SubDSurfaceFeature>(newId);
            feat->setName(sess->activeSubDName);
            feat->setCage(sess->activeCage);
            feat->setThickenEnabled(sess->thickenEnabled);
            feat->setThickenOptions(sess->thickenOptions);
            feat->setConvertOptions(sess->convertOptions);
            feat->setKeepOpenShell(sess->keepOpenShell);
            feat->setWave2Ext(sess->wave2Ext);
            if (!res.shape.IsNull() && sha == feat->computeCageSha256()) {
                feat->setCachedBrep(res.shape, res.faceProvenance, sha, res.isSolid);
            }
            doc.addFeature(std::move(feat));
            doc.recompute();
            lastCommittedFeatId = newId;
            sess->inSubDEditMode = false;
            return true;
        };

        SurfaceWave2Controller ctrl(hooks, nullptr);
        ctrl.setViewportHost(&host);
        ctrl.connectSiblingCards();

        // R2a: L2 LOD -> Drag L0 vertex -> Live L2 update -> [Tab] Box/Smooth -> Async Finish -> Edit -> Clear L0
        sess->activeCage = SubDCage::makePlaneGrid(140.0, 90.0, 2, 2);
        sess->beginNewSession(QStringLiteral("SubD_LOD_Async"));
        emit wfCards.shrinkWrapL2LodRequested(0.5, 40.0, true, true);
        expect(sess->wave2Ext.multiResLod.has_value() && !sess->preShrinkWrapL0Cage.has_value(),
               "R2a: Multi-Res L2 LOD does NOT hijack Wave 1 preShrinkWrapL0Cage");

        // Drag L0 vertex +15 mm and trigger onHostCageEdited -> L2 overlay updates & [Tab] works cleanly
        const Eigen::Vector3d l0Before = sess->activeCage.vertices()[0];
        sess->activeCage.vertices()[0].z() += 15.0;
        ctrl.onHostCageEdited();
        expect(sess->lastLodResult.ok && sess->lastLodResult.cage.faceCount() == 64ULL,
               "R2a: Editing L0 vertex live-reconstructs L2 Darboux LOD overlay");
        expect(cageOverlay.setDisplayMode(FastTessDisplayMode::BoxCage, sess->activeCage),
               "R2a: [Tab] Box/Smooth toggle succeeds even when overlay holds L2 cage");
        ctrl.onBoxSmoothToggled();
        expect(cageOverlay.setDisplayMode(FastTessDisplayMode::SmoothLimit, sess->activeCage),
               "R2a: [Tab] Smooth Limit toggle succeeds after L2 re-sync");

        // Async Finish with L2 LOD -> SHA-256 matches & recompute hits cache!
        expect(ctrl.shouldHandleAsyncFinish() && ctrl.startAsyncFinishConvert(),
               "R2a: Wave 2 async finish intercepts L2 LOD session");
        expect(ctrl.waitForIdleBeforeSave(15000), "R2a: Wave 2 async worker finishes cleanly");
        QApplication::processEvents();
        auto* lodFeat = dynamic_cast<SubDSurfaceFeature*>(doc.feature(lastCommittedFeatId));
        expect(lodFeat != nullptr && lodFeat->isValid() && lodFeat->lastRecomputeUsedCache() &&
               lodFeat->wave2Ext().multiResLod.has_value(),
               "R2a: L2 LOD async finish commits valid SubDSurfaceFeature with matching SHA-256 cache hit");

        // Edit Feature -> L2 restored -> Clear to L0 keeps L0 +15 mm edit intact!
        expect(sess->beginEditExistingFeature(lastCommittedFeatId), "R2a: Edit existing L2 LOD feature succeeds");
        ctrl.onSubDModeChanged(true);
        expect(sess->lastLodResult.ok && sess->lastLodResult.cage.faceCount() == 64ULL,
               "R2a: Entering Edit Mode on L2 LOD feature immediately reconstructs L2 overlay");
        emit wfCards.shrinkWrapClearToL0Requested();
        expect(!sess->wave2Ext.multiResLod.has_value() &&
               std::abs(sess->activeCage.vertices()[0].z() - (l0Before.z() + 15.0)) < 1e-9,
               "R2a: Clear to L0 clears LOD without wiping L0 vertex edits");

        // R2b: Power Shell 5.0 closed box with pierced face -> Async Finish produces hollow shell (vol < full box)
        sess->activeCage = SubDCage::makeBox(60.0, 60.0, 40.0, 2, 2, 2);
        sess->beginNewSession(QStringLiteral("SubD_PowerShell_Async"));
        for (size_t fi = 0; fi < sess->activeCage.faceCount(); ++fi) {
            sess->activeCage.setFaceBoundaryGroup(static_cast<int>(fi), (fi % 2 == 0) ? 0 : 1);
        }
        sess->selectedFaces = {0};
        emit thickenCard.applyPowerShellRequested(2.0, true, 0, 0.0, true, 4.0, true, true);
        expect(sess->wave2Ext.powerShellEnabled && ctrl.shouldHandleAsyncFinish(),
               "R2b: Power Shell 5.0 activates Wave 2 async finish");
        lastCommittedFeatId = -1;
        expect(ctrl.startAsyncFinishConvert() && ctrl.waitForIdleBeforeSave(15000),
               "R2b: Power Shell 5.0 async convert finishes");
        QApplication::processEvents();
        auto* psFeat = dynamic_cast<SubDSurfaceFeature*>(doc.feature(lastCommittedFeatId));
        double psVol = 0.0;
        if (psFeat && !psFeat->shape().IsNull()) {
            GProp_GProps props;
            BRepGProp::VolumeProperties(psFeat->shape(), props);
            psVol = std::abs(props.Mass());
        }
        expect(psFeat != nullptr && psFeat->isValid() && psFeat->lastRecomputeUsedCache() &&
               psVol > 1000.0 && psVol < 100000.0,
               "R2b: Power Shell async finish builds hollow variable-t pierced solid (cache hit, vol < un-pierced box)");

        // Edit Feature -> syncThickenCardPowerShellUi restores expanded Power Shell section; Remove clears wave2Ext!
        expect(sess->beginEditExistingFeature(lastCommittedFeatId), "R2b: Edit existing Power Shell feature");
        thickenCard.setPowerShellExpanded(false);
        ctrl.onSubDModeChanged(true);
        expect(thickenCard.isPowerShellExpanded(), "R2b: Edit Feature restores Power Shell section on Diagnostic Thicken card");
        {
            ToolContext tctx;
            SurfaceDiagnosticThickenTool remTool(sess);
            remTool.onActivate(tctx);
            remTool.onPropertyChanged(QStringLiteral("removeThicken"), true);
            expect(remTool.commit() != nullptr && !sess->thickenEnabled && !sess->wave2Ext.powerShellEnabled &&
                   !sess->wave2Ext.powerShellOptions.has_value(),
                   "R2b: Remove Thicken clears BOTH Wave 1 thickenEnabled AND Wave 2 powerShellEnabled");
        }

        // R2c: Topology replacement (Wave 1 Create Primitive & Wave 2 Torus) clears stale powerShellEnabled
        sess->activeCage = SubDCage::makeBox(60.0, 60.0, 40.0, 2, 2, 2);
        sess->selectedFaces = {0};
        emit thickenCard.applyPowerShellRequested(2.0, true, 0, 0.0, false, 4.0, true, true);
        expect(sess->wave2Ext.powerShellEnabled, "R2c: Power Shell enabled before topology reset");
        ctrl.handleCommand(QStringLiteral("surf.create_torus"));
        expect(!sess->wave2Ext.powerShellEnabled && !sess->wave2Ext.powerShellOptions.has_value(),
               "R2c: Wave 2 Create Torus clears stale Power Shell state");
        sess->activeCage = SubDCage::makeBox(60.0, 60.0, 40.0, 2, 2, 2);
        sess->selectedFaces = {0};
        emit thickenCard.applyPowerShellRequested(2.0, true, 0, 0.0, false, 4.0, true, true);
        {
            ToolContext tctx;
            SurfaceCreatePrimitiveTool w1Plane(sess, 0);
            w1Plane.onActivate(tctx);
            expect(w1Plane.commit() != nullptr && !sess->wave2Ext.powerShellEnabled && !sess->wave2Ext.multiResLod.has_value(),
                   "R2c: Wave 1 Create Primitive clears stale Wave 2 topology-bound state");
        }

        // R2d: G2 Curvature Match via selectedEdges ONLY (empty selectedVertices) matches ONLY selected border
        auto cyl = std::make_unique<TestCylinderFeature>(doc.nextObjectId(), 80.0, 30.0);
        doc.addFeature(std::move(cyl));
        doc.recompute();
        {
            constexpr double kPi = 3.14159265358979323846;
            const double R = 80.0, uMin = -kPi / 6.0, uMax = kPi / 6.0, zTop = 30.0;
            const int nU = 6, nV = 4;
            SubDCage multiRing;
            for (int j = 0; j <= nV; ++j) {
                const double z = zTop + j * 15.0;
                const double r = R + (j == 0 ? 1.5 : (j == 1 ? 0.8 : 0.0));
                for (int i = 0; i <= nU; ++i) {
                    const double u = uMin + (uMax - uMin) * (static_cast<double>(i) / nU);
                    multiRing.addVertex({r * std::cos(u), r * std::sin(u), z});
                }
            }
            for (int j = 0; j < nV; ++j) {
                for (int i = 0; i < nU; ++i) {
                    const int a = j * (nU + 1) + i;
                    multiRing.addFace({a, a + 1, a + (nU + 1) + 1, a + (nU + 1)}, 0);
                }
            }
            sess->activeCage = multiRing;
            sess->selectedVertices.clear();
            sess->selectedEdges = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}};
            const Eigen::Vector3d farBefore = sess->activeCage.vertices().back();
            emit modCards.cadMatchG2ApplyRequested(false);
            expect(sess->lastG2MatchResult.ok && sess->lastG2MatchResult.maxG0ErrorMm <= 0.05 &&
                   sess->lastG2MatchResult.meetsG2Tol &&
                   (sess->activeCage.vertices().back() - farBefore).norm() < 1.0,
                   "R2d: G2 Match respects selectedEdges-only border selection without collapsing far edge");
        }

        // R2e: Extract 3D Curve ignores stale out-of-bounds selectedEdges & feeds SweepTool directly (Ray Pick + Entity Pick)
        sess->inSubDEditMode = false;
        auto sfCurveSrc = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
        sfCurveSrc->setCage(SubDCage::makePlaneGrid(100.0, 60.0, 4, 2));
        doc.addFeature(std::move(sfCurveSrc));
        doc.recompute();
        sess->selectedEdges = {{999, 1000}}; // stale out-of-bounds edges from old cage
        expect(ctrl.handleCommand(QStringLiteral("surf.extract_3d_curve")) && ctrl.lastCreatedCurveFeatureId() > 0,
               "R2e: Extract 3D Curve safely ignores stale out-of-bounds selectedEdges & falls back to border");

        const int curveId = ctrl.lastCreatedCurveFeatureId();
        int pickedId = -1;
        std::vector<TopoRef> pickedRefs;
        const bool rayHit = ctrl.curveOverlay()->pickNearestCurve(
            Eigen::Vector3d(0.0, -30.0, 50.0), Eigen::Vector3d(0.0, 0.0, -1.0), 12.0, pickedId, &pickedRefs);
        expect(rayHit && pickedId == curveId && !pickedRefs.empty(),
               "R2e: Surface3DCurveOverlay ray-picks committed SubD3DCurveFeature for Sweep");

        // SweepTool Circular Profile Ø8 mm via picked 3D edge path + onEntityPicked(SubD3DCurveFeature)
        SweepTool sweepA(&doc);
        ToolContext sctx;
        sweepA.onActivate(sctx);
        sweepA.onPropertyChanged(QStringLiteral("profileMode"), 1); // Circular Profile
        sweepA.onPropertyChanged(QStringLiteral("circularDiameterMm"), 8.0);
        sweepA.setPicked3DEdgePath(pickedRefs, pickedId);
        expect(sweepA.validate().valid && sweepA.commit() != nullptr,
               "R2e: SweepTool commits valid Circular Ø8 mm pipe along ray-picked SubD3DCurveFeature");

        SweepTool sweepB(&doc);
        sweepB.onActivate(sctx);
        sweepB.onPropertyChanged(QStringLiteral("profileMode"), 1);
        sweepB.onPropertyChanged(QStringLiteral("circularDiameterMm"), 8.0);
        sweepB.onEntityPicked({0U, curveId, -1, 0.0, 0.0, 0.0, QString()});
        expect(sweepB.validate().valid && sweepB.commit() != nullptr,
               "R2e: SweepTool::onEntityPicked binds SubD3DCurveFeature directly as 3D path");
    }

    // R3 (W2-S6 Cold Live Audit Regressions — BUG-W2-1..BUG-W2-7):
    {
        QWidget vp;
        vp.resize(1106, 564);
        vp.show();

        // BUG-W2-1: Escaped '&&' in Align Geom Respect Pin & Live Symmetry checkbox
        SurfaceWave2Cards w2(&vp);
        w2.showAlignGeomCard(0);
        auto* pinChk = w2.alignGeomCard()->findChild<QCheckBox*>(QStringLiteral("AlignRespectPinChk"));
        expect(pinChk != nullptr && pinChk->text().contains(QLatin1String("&&")),
               "W2-S6 BUG-W2-1: AlignRespectPinChk escapes '&&' (0 mnemonic underline leak)");

        // BUG-W2-2: Esc closes SurfaceDeformCard even when focus sits on closed QComboBox inside card
        w2.showDeformCard(4);
        auto* defCombo = w2.deformCard()->findChild<QComboBox*>(QStringLiteral("DeformModeCombo"));
        expect(defCombo != nullptr, "W2-S6 BUG-W2-2: DeformModeCombo present");
        if (defCombo) {
            defCombo->setFocus();
            QApplication::processEvents();
            bool inSubD = true;
            SurfaceSubDEventFilter ev(&vp, &vp);
            ev.setInSubDEditModeCallback([&]() { return inSubD; });
            ev.setHasActiveSubToolCallback([&]() { return w2.hasVisibleCard(); });
            QObject::connect(&ev, &SurfaceSubDEventFilter::escapeCloseSubToolRequested, [&]() { w2.hideAllCards(); });
            ev.installLifo();
            QKeyEvent escKey(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(defCombo, &escKey);
            expect(!w2.hasVisibleCard() && inSubD,
                   "W2-S6 BUG-W2-2: Esc closes Wave 2 card when closed QComboBox holds focus without exiting SubDEditMode");
            ev.uninstall();
        }

        // BUG-W2-3: Toggle exclusivity on ShrinkWrap L0/L1/L2 & DiagnosticThicken direction/rim buttons
        SurfaceWorkflowCards wf(&vp);
        wf.showShrinkWrapCard(false, 0.5, 0.0, 0.0, 0.0, false);
        auto* l2Btn = wf.shrinkWrapCard()->findChild<QPushButton*>(QStringLiteral("ShrinkWrapL2Btn"));
        expect(l2Btn != nullptr, "W2-S6 BUG-W2-3: ShrinkWrapL2Btn present");
        if (l2Btn) {
            l2Btn->toggle(); // simulates UIA LegacyIAccessible.DoDefaultAction / keyboard toggle
            int checkedLevels = 0;
            for (QPushButton* b : wf.shrinkWrapCard()->findChildren<QPushButton*>()) {
                if (b->isCheckable() && b->isChecked()) ++checkedLevels;
            }
            expect(wf.shrinkWrapLevel() == 2 && checkedLevels == 1,
                   "W2-S6 BUG-W2-3: Toggling L2 LOD strictly enforces single checked level & sets m_swLevel=2");
        }

        // BUG-W2-4 & BUG-W2-7: Zero right-edge clipping in ThickenScrollArea & CAD Match Tab 3
        SurfaceDiagnosticThickenCard thicken(&vp);
        SurfaceThickenDiagView d;
        d.thicknessMm = 2.5; d.minThicknessMm = 0.25; d.meanThicknessMm = 2.28;
        d.warnClamped = true; d.clampedVertexIndices = {1, 2, 3, 4}; d.perVertexThicknessMm = {2.5, 0.25, 0.5, 0.6, 0.7};
        thicken.setThickenDiagnostics(d);
        thicken.setPowerShellExpanded(true);
        thicken.repositionInParent(vp.rect());
        thicken.show();
        QApplication::processEvents();
        auto* sc = thicken.findChild<QScrollArea*>(QStringLiteral("ThickenScrollArea"));
        auto* reliefChk = thicken.findChild<QCheckBox*>(QStringLiteral("PowerShellReliefChk"));
        expect(sc != nullptr && reliefChk != nullptr &&
               thicken.width() >= 304 &&
               sc->viewport()->width() >= 270 &&
               reliefChk->text().size() <= 34 &&
               !reliefChk->toolTip().isEmpty(),
               "W2-S6 BUG-W2-4: PowerShellReliefChk compact label + widened ThickenScrollArea viewport prevent scrollbar clipping");

        SurfaceSubDModelingCards mod(&vp);
        mod.showCadMatchTab(true, 0, 0);
        QApplication::processEvents();
        auto* g2Chk = mod.flattenPinCard()->findChild<QCheckBox*>(QStringLiteral("CadMatchG2Chk"));
        expect(g2Chk != nullptr &&
               mod.flattenPinCard()->width() >= 300 &&
               mod.flattenPinTabs()->width() >= 276 &&
               g2Chk->text().size() <= 30 &&
               !g2Chk->toolTip().isEmpty(),
               "W2-S6 BUG-W2-7: CAD Match G2 checkbox compact label + widened card prevent right-edge clipping");
    }

    // R4 (W2-S6 Skeptical Review Cold Audit Regressions — BUG-W2-8..BUG-W2-12):
    {
        // BUG-W2-8: Escaped '&&' in [S] Command Finder surf.wave2.g2_match label (0 mnemonic underline leak)
        std::vector<FinderCommandItem> w2Finder;
        TubeCAD::AppShell::appendSurfaceWave2FinderItems(w2Finder);
        bool g2FinderOk = false;
        for (const auto& it : w2Finder) {
            if (it.id == QLatin1String("surf.wave2.g2_match")) {
                g2FinderOk = it.label.contains(QLatin1String("&&")) &&
                             !it.label.contains(QStringLiteral(" & "));
            }
        }
        expect(g2FinderOk, "W2-S6 BUG-W2-8: [S] Command Finder surf.wave2.g2_match escapes '&&' (0 mnemonic underline)");

        // BUG-W2-9a/b: Opening SurfaceDiagnosticThickenCard AFTER Ctrl+K auto-shifts Ctrl+K (0 px^2 overlap at 1366x768 & 1024x640!)
        QWidget vp;
        vp.resize(1106, 564);
        vp.show();
        auto* ctrlK = new TubeCAD::CopilotCtrlKPaletteWidget(&vp);
        ctrlK->show();
        ctrlK->repositionInViewport(&vp);
        QApplication::processEvents();

        auto* thicken = new SurfaceDiagnosticThickenCard(&vp);
        thicken->repositionInParent(vp.rect());
        thicken->show();
        QApplication::processEvents();
        expect(overlapAreaPx2(thicken->geometry(), ctrlK->geometry()) == 0,
               "W2-S6 BUG-W2-9a: Opening Thicken card AFTER Ctrl+K auto-shifts Ctrl+K with 0 px^2 overlap at 1366x768");

        // Narrow viewport (1024x640 -> ~764x440 viewport) still maintains 0 px^2 overlap!
        vp.resize(764, 440);
        thicken->repositionInParent(vp.rect());
        ctrlK->repositionInViewport(&vp);
        QApplication::processEvents();
        expect(overlapAreaPx2(thicken->geometry(), ctrlK->geometry()) == 0 &&
               ctrlK->geometry().right() <= vp.width(),
               "W2-S6 BUG-W2-9b: Narrow 1024x640 viewport shrinks & shifts Ctrl+K cleanly right of Thicken (0 px^2 overlap)");

        // BUG-W2-10: Esc passes through SurfaceSubDEventFilter when CopilotCtrlKPaletteWidget is visible
        {
            bool inSubD = true;
            bool subToolClosed = false;
            SurfaceSubDEventFilter ev(&vp, &vp);
            ev.setInSubDEditModeCallback([&]() { return inSubD; });
            ev.setHasActiveSubToolCallback([&]() { return thicken->isVisible(); });
            QObject::connect(&ev, &SurfaceSubDEventFilter::escapeCloseSubToolRequested, [&]() { subToolClosed = true; });
            ev.installLifo();
            QKeyEvent escKey(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(&vp, &escKey);
            expect(!subToolClosed && ev.escapeLevel4ConsumedCount() == 0,
                   "W2-S6 BUG-W2-10: Esc passes through to close visible CopilotCtrlKPaletteWidget first in SubDEditMode");
            ctrlK->hide();
            QApplication::processEvents();
            QKeyEvent escKey2(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(&vp, &escKey2);
            expect(subToolClosed && inSubD,
                   "W2-S6 BUG-W2-10: Once Ctrl+K is hidden, Esc closes Surface card while keeping SubDEditMode");
            ev.uninstall();
        }

        // BUG-W2-11a/b: Power Shell Apply button stays cleanly visible inside ThickenScrollArea AFTER WARN_THICKEN_CLAMPED + collapses on disable
        vp.resize(1106, 564);
        thicken->repositionInParent(vp.rect());
        thicken->setPowerShellExpanded(true);
        SurfaceThickenDiagView clampDiag;
        clampDiag.thicknessMm = 2.5; clampDiag.minThicknessMm = 0.25; clampDiag.meanThicknessMm = 2.28;
        clampDiag.warnClamped = true; clampDiag.clampedVertexIndices = {1, 2, 3, 4};
        clampDiag.perVertexThicknessMm = {2.5, 0.25, 0.5, 0.6, 0.7};
        thicken->setThickenDiagnostics(clampDiag);
        thicken->setPowerShellSummary(QStringLiteral("Power Shell 5.0 OK: t=2.50 mm"), true);
        QApplication::processEvents();
        auto* sc = thicken->findChild<QScrollArea*>(QStringLiteral("ThickenScrollArea"));
        auto* psApplyBtn = thicken->findChild<QPushButton*>(QStringLiteral("ApplyPowerShellBtn"));
        expect(sc != nullptr && psApplyBtn != nullptr, "W2-S6 BUG-W2-11a: ApplyPowerShellBtn present");
        if (sc && psApplyBtn) {
            const QRect btnInVp = QRect(psApplyBtn->mapTo(sc->viewport(), QPoint(0, 0)), psApplyBtn->size());
            expect(btnInVp.top() >= 0 && btnInVp.bottom() <= sc->viewport()->height(),
                   "W2-S6 BUG-W2-11a: ApplyPowerShellBtn stays 100% visible inside scroll viewport after WARN_THICKEN_CLAMPED");
        }
        thicken->setPowerShellConfig(false, false, 4.0, false, true, false);
        expect(!thicken->isPowerShellExpanded(),
               "W2-S6 BUG-W2-11b: setPowerShellConfig(enabled=false) collapses stale expanded Power Shell section");

        // BUG-W2-12a/b: GUI Variable-t Region #1 produces real dual thickness on untagged cage + Local Undo restores wave2Ext!
        auto sess = std::make_shared<SurfaceToolSession>();
        sess->activeCage = SubDCage::makePlaneGrid(120.0, 80.0, 4, 2);
        sess->beginNewSession(QStringLiteral("SubD_VarT_Undo"));
        ToolContext tctx;
        SurfacePowerShellAndDimTool psTool(sess, 0);
        psTool.onActivate(tctx);
        psTool.onPropertyChanged(QStringLiteral("thicknessMm"), 2.0);
        psTool.onPropertyChanged(QStringLiteral("useVariableThickness"), true);
        psTool.onPropertyChanged(QStringLiteral("secondaryThicknessMm"), 4.0);
        expect(psTool.commit() != nullptr && sess->wave2Ext.powerShellEnabled &&
               sess->wave2Ext.powerShellOptions.has_value() &&
               !sess->wave2Ext.powerShellOptions->faceThicknessMm.empty() &&
               (sess->lastPowerShellResult.thicken.maxMeasuredThicknessMm - sess->lastPowerShellResult.thicken.minMeasuredThicknessMm) > 0.8,
               "W2-S6 BUG-W2-12a: GUI Variable-t Region #1 applies real dual thickness on untagged cages");
        expect(sess->localUndo() && !sess->wave2Ext.powerShellEnabled && !sess->thickenEnabled,
               "W2-S6 BUG-W2-12b: Local Undo restores wave2Ext.powerShellEnabled=false & thickenEnabled=false");
        expect(sess->localRedo() && sess->wave2Ext.powerShellEnabled && sess->thickenEnabled,
               "W2-S6 BUG-W2-12b: Local Redo restores wave2Ext.powerShellEnabled=true & thickenEnabled=true");

        // Local Undo also restores wave2Ext.dimensionsEnabled after Dimension Solve!
        SubDDimensionConstraint c1;
        c1.id = 1; c1.kind = SubDDimConstraintKind::EdgeLengthMm; c1.vA = 0; c1.vB = 1; c1.targetValue = 35.0;
        SurfacePowerShellAndDimTool dimTool(sess, 1);
        dimTool.onActivate(tctx);
        dimTool.setDimensionConstraints({c1});
        expect(dimTool.commit() != nullptr && sess->wave2Ext.dimensionsEnabled,
               "W2-S6 BUG-W2-12b: Dimension Solve sets wave2Ext.dimensionsEnabled=true");
        expect(sess->localUndo() && !sess->wave2Ext.dimensionsEnabled,
               "W2-S6 BUG-W2-12b: Local Undo reverts wave2Ext.dimensionsEnabled=false so Finish won't re-solve undone dims");
    }
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testRibbonFlyoutsAndCommandFinder();
    testAllFiveWave2HeadlessTools();
    test3DCurveOverlayAndRayPicking();
    testZeroOverlapDualThemeCardMatrix();
    testLiveControllerEscMutualExclusionAndInvariants();
    testWave2DeepIntegrationAndRegressions();

    if (g_failures == 0) {
        std::cout << "[PASS] SurfaceWave2UiAndToolsTest (GB-SF-W2-11: 17 Ribbon, 6/6 [S], 5 Tools, 3D Curve Overlay, 0 px^2 Overlap, Esc/FoldSim/Ghost)\n";
        return 0;
    }
    std::cerr << "[FAIL] SurfaceWave2UiAndToolsTest: " << g_failures << " failure(s)\n";
    return 1;
}
