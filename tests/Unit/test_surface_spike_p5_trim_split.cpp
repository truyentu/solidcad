// tests/Unit/test_surface_spike_p5_trim_split.cpp
// Spike Headless P5 ([P5-SPIKE-GATE]): OcctSurfaceTrimSplitOps TDD & PG1 ~3,000-face benchmark.
// Covers GB-SF-09, GB-SF-NEG-05, INS-SF-04/F03, INS-SF-04/F04. Layer 1-2 ONLY (ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct StepBSplineAudit {
    size_t curveQuasiUniform = 0;
    size_t curve6PoleQuasiUniform = 0;
    size_t surfaceQuasiUniform = 0;
};

StepBSplineAudit auditStepQuasiUniformEntities(const std::string& path)
{
    std::ifstream ifs(path, std::ios::binary);
    assert(ifs.is_open());
    StepBSplineAudit audit;
    std::string entity;
    char ch = 0;
    while (ifs.get(ch)) {
        entity.push_back(ch);
        if (ch == ';') {
            if (entity.find(".QUASI_UNIFORM_KNOTS.") != std::string::npos) {
                if (entity.find("B_SPLINE_CURVE_WITH_KNOTS") != std::string::npos) {
                    audit.curveQuasiUniform++;
                    std::string compact;
                    compact.reserve(entity.size());
                    for (char c : entity) {
                        if (c != ' ' && c != '\r' && c != '\n' && c != '\t') compact.push_back(c);
                    }
                    if (compact.find("(4,1,1,4)") != std::string::npos) {
                        audit.curve6PoleQuasiUniform++;
                    }
                } else if (entity.find("B_SPLINE_SURFACE_WITH_KNOTS") != std::string::npos) {
                    audit.surfaceQuasiUniform++;
                }
            }
            entity.clear();
        }
    }
    return audit;
}

void verifyStepFileClean(const TopoDS_Shape& shape, const std::string& stepPath, bool checkVolumeRelErr)
{
    const StepRoundTripResult st = SurfaceBRepOps::exportAndVerifyStepRoundTrip(shape, stepPath);
    const StepBSplineAudit audit = auditStepQuasiUniformEntities(stepPath);
    std::cout << "  [STEP] " << std::filesystem::path(stepPath).filename().string()
              << " bytes=" << st.fileSizeBytes
              << " expValid=" << st.exportedBRepValid
              << " reimpValid=" << st.reimportedBRepValid
              << " relVolErr=" << st.relativeVolumeError
              << " curveQuasi=" << audit.curveQuasiUniform
              << " curve6PoleQuasi=" << audit.curve6PoleQuasiUniform
              << " surfQuasi=" << audit.surfaceQuasiUniform << std::endl;
    assert(st.ok && st.exportedBRepValid && st.reimportedBRepValid);
    assert(st.fileSizeBytes > 0ULL);
    if (checkVolumeRelErr) {
        assert(st.relativeVolumeError < 1e-4);
    }
    // 0 redundant 6-pole EV curves (the Parasolid STEP bug); multi-span IntPatch curves are logged honestly.
    assert(audit.curve6PoleQuasiUniform == 0ULL);
}

TopoDS_Shape loadStepShape(const std::string& path)
{
    assert(std::filesystem::exists(path));
    STEPControl_Reader reader;
    assert(reader.ReadFile(path.c_str()) == IFSelect_RetDone);
    reader.TransferRoots();
    TopoDS_Shape s = reader.OneShape();
    assert(!s.IsNull());
    assert(BRepCheck_Analyzer(s).IsValid() == Standard_True);
    return s;
}

void getShapeBounds(const TopoDS_Shape& shape, Eigen::Vector3d& outMin, Eigen::Vector3d& outMax)
{
    Bnd_Box box;
    BRepBndLib::AddOptimal(shape, box, Standard_True, Standard_False);
    Standard_Real x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    box.Get(x0, y0, z0, x1, y1, z1);
    outMin = {x0, y0, z0};
    outMax = {x1, y1, z1};
}

double minFaceAreaMm2(const TopoDS_Shape& shape)
{
    double minA = std::numeric_limits<double>::infinity();
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        GProp_GProps props;
        BRepGProp::SurfaceProperties(exp.Current(), props);
        minA = std::min(minA, props.Mass());
    }
    return std::isfinite(minA) ? minA : 0.0;
}

SketchCurve2D makeRoundedRect2D(double cx, double cy, double halfW, double halfH, double cornerR, int arcSegs = 6)
{
    SketchCurve2D c;
    c.closed = true;
    const double r = std::min({cornerR, halfW * 0.45, halfH * 0.45});
    struct Corner { double x; double y; double a0; double a1; };
    const Corner corners[4] = {
        {cx + halfW - r, cy - halfH + r, -0.5 * kPi, 0.0},
        {cx + halfW - r, cy + halfH - r,  0.0,       0.5 * kPi},
        {cx - halfW + r, cy + halfH - r,  0.5 * kPi, kPi},
        {cx - halfW + r, cy - halfH + r,  kPi,       1.5 * kPi}
    };
    for (const auto& cr : corners) {
        for (int k = 0; k <= arcSegs; ++k) {
            const double a = cr.a0 + (cr.a1 - cr.a0) * static_cast<double>(k) / static_cast<double>(arcSegs);
            c.points.emplace_back(cr.x + r * std::cos(a), cr.y + r * std::sin(a));
        }
    }
    return c;
}

SketchCurve2D makeSmoothOval2D(double cx, double cy, double rx, double ry, int numPts = 48)
{
    SketchCurve2D c;
    c.closed = true;
    c.points.reserve(static_cast<size_t>(numPts));
    for (int i = 0; i < numPts; ++i) {
        const double a = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(numPts);
        c.points.emplace_back(cx + rx * std::cos(a), cy + ry * std::sin(a));
    }
    return c;
}

struct MasterFixtures {
    SubDCage openCage;
    TopoDS_Shape openShell;
    TopoDS_Shape solid;
};

MasterFixtures buildMaster800x400(double extraCenterBulgeMm)
{
    MasterFixtures fx;
    fx.openCage = SubDCage::makeCurvedOpenPatch(800.0, 400.0, 8, 4, 40.0);
    if (std::abs(extraCenterBulgeMm) > 1e-9) {
        for (auto& v : fx.openCage.vertices()) {
            const double ux = v.x() / 400.0;
            const double uy = v.y() / 200.0;
            const double w = std::max(0.0, std::cos(0.5 * kPi * ux)) * std::max(0.0, std::cos(0.5 * kPi * uy));
            v.z() += extraCenterBulgeMm * w;
        }
    }

    OcctPatchBridge bridge;
    BRepConversionOptions shellOpt;
    shellOpt.packingMode = FacePackingMode::Normal;
    shellOpt.maxIsolationLevel = 2;
    shellOpt.makeSolidIfClosed = false;
    shellOpt.enableBfrG1Refinement = true;
    const BRepConversionResult rShell = bridge.convert(fx.openCage, shellOpt);
    assert(rShell.ok && rShell.isBRepValid && !rShell.isSolid);
    fx.openShell = rShell.shape;

    ThickenOptions tOpts;
    tOpts.thicknessMm = 3.0;
    tOpts.inward = true;
    tOpts.flatRim = true;
    tOpts.rimCreaseSharpness = SubDCage::kHardCreaseSharpness;
    const ThickenResult th = SubDCageThickener::thicken(fx.openCage, tOpts);
    assert(th.ok && th.stats.isClosedManifold);

    BRepConversionOptions solidOpt = shellOpt;
    solidOpt.makeSolidIfClosed = true;
    const BRepConversionResult rSolid = bridge.convert(th.closedCage, solidOpt);
    assert(rSolid.ok && rSolid.isBRepValid && rSolid.isSolid);
    fx.solid = rSolid.shape;
    return fx;
}

void testP5_1_OverbuildTrimAndFillet(const MasterFixtures& master, const std::string& outDir)
{
    std::cout << "\n[P5-1] Master 800x400 mm Overbuild & Trim (SurfaceShell + Solid) + Fillet R=0.8 mm...\n";
    const ProjectionPlaneFrame xyFrame = ProjectionPlaneFrame::fromOriginUNormal(
        {0.0, 0.0, 60.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});

    // 1A: Closed smooth oval trim on Open SurfaceShell
    {
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        opts.curves = {makeSmoothOval2D(0.0, 0.0, 320.0, 150.0, 48)};
        opts.projectionMode = ProjectionDirectionMode::Bidirectional;
        opts.trimAction = TrimActionMode::KeepSelected;
        opts.fuzzyTolMm = 1e-3;
        const TrimBySketchResult res = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.openShell, opts);
        std::cout << "  Shell Closed-Oval Trim: ok=" << res.ok << " valid=" << res.isBRepValid
                  << " isSolid=" << res.isSolid << " faces=" << res.inputFaceCount << "->" << res.outputFaceCount
                  << " cutEdges=" << res.cutBoundaryEdges.size() << " ms=" << res.elapsedMs
                  << " err=\"" << res.errorMessage << "\"\n";
        assert(res.ok && res.isBRepValid && !res.isSolid);
        assert(BRepCheck_Analyzer(res.resultShape).IsValid() == Standard_True);
        assert(!res.cutBoundaryEdges.empty());
    }

    // 1B: Open through-curve trim on Open SurfaceShell (KeepSelected with 3D pick point)
    {
        SketchCurve2D line;
        line.closed = false;
        line.points = {{-420.0, -30.0}, {420.0, 40.0}};
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        opts.curves = {line};
        opts.projectionMode = ProjectionDirectionMode::Bidirectional;
        opts.trimAction = TrimActionMode::KeepSelected;
        opts.selectionPoints3D = {{0.0, 120.0, 20.0}};
        const TrimBySketchResult res = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.openShell, opts);
        std::cout << "  Shell Open-Curve Trim: ok=" << res.ok << " valid=" << res.isBRepValid
                  << " faces=" << res.outputFaceCount << " kept=" << res.keptPieceCount
                  << " disc=" << res.discardedPieceCount << " ms=" << res.elapsedMs << "\n";
        assert(res.ok && res.isBRepValid && !res.isSolid && res.keptPieceCount == 1);
    }

    // 1C: Closed trim on Thickened Solid (t=3.0 mm) + BRepFilletAPI_MakeFillet R=0.8 mm along new cut edges!
    {
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        // Clean smooth curved trim boundary inside 800x400 master
        opts.curves = {makeSmoothOval2D(0.0, 0.0, 320.0, 150.0, 48)};
        opts.projectionMode = ProjectionDirectionMode::Bidirectional;
        opts.trimAction = TrimActionMode::KeepSelected;
        opts.fuzzyTolMm = 1e-3;
        const TrimBySketchResult trimRes = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::cout << "  Solid Closed-Oval Trim: ok=" << trimRes.ok << " valid=" << trimRes.isBRepValid
                  << " faces=" << trimRes.inputFaceCount << "->" << trimRes.outputFaceCount
                  << " cutEdges=" << trimRes.cutBoundaryEdges.size()
                  << " minFaceArea=" << minFaceAreaMm2(trimRes.resultShape) << " mm2"
                  << " ms=" << trimRes.elapsedMs << "\n";
        assert(trimRes.ok && trimRes.isBRepValid && trimRes.isSolid);
        assert(!trimRes.cutBoundaryEdges.empty());
        assert(minFaceAreaMm2(trimRes.resultShape) >= 0.01);

        // Run OCCT BRepFilletAPI_MakeFillet R = 0.8 mm along ALL newly created trim boundary edges
        BRepFilletAPI_MakeFillet fillet(trimRes.resultShape);
        int added = 0;
        for (const auto& eShape : trimRes.cutBoundaryEdges) {
            fillet.Add(0.8, TopoDS::Edge(eShape));
            added++;
        }
        fillet.Build();
        const bool filletOk = fillet.IsDone() && !fillet.Shape().IsNull() &&
                              (BRepCheck_Analyzer(fillet.Shape()).IsValid() == Standard_True);
        std::cout << "  Solid Trim Cut-Edge Fillet R=0.8mm: edges=" << added
                  << " ok=" << filletOk
                  << " faultyContours=" << fillet.NbFaultyContours()
                  << " faultyVertices=" << fillet.NbFaultyVertices()
                  << " vol=" << SurfaceBRepOps::computeVolumeMm3(fillet.Shape()) << " mm3\n";
        assert(filletOk);
        assert(fillet.NbFaultyContours() == 0);
        verifyStepFileClean(fillet.Shape(), outDir + "/p5_master_800x400_overbuild_trim_fillet.step", true);
    }

    // 1D: Also verify Forward mode + CustomDir oblique projection + RemoveSelected (cutout window) on Solid
    {
        const ProjectionPlaneFrame belowFrame = ProjectionPlaneFrame::fromOriginUNormal(
            {0.0, 0.0, -30.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});
        TrimBySketchOptions opts;
        opts.plane = belowFrame;
        opts.curves = {makeRoundedRect2D(0.0, 0.0, 60.0, 35.0, 8.0, 4)};
        opts.projectionMode = ProjectionDirectionMode::Forward;
        opts.trimAction = TrimActionMode::RemoveSelected;
        const TrimBySketchResult res = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::cout << "  Solid Forward RemoveSelected Cutout: ok=" << res.ok << " valid=" << res.isBRepValid
                  << " ms=" << res.elapsedMs << "\n";
        assert(res.ok && res.isBRepValid);
        assert(SurfaceBRepOps::computeVolumeMm3(res.resultShape) < SurfaceBRepOps::computeVolumeMm3(master.solid) - 1000.0);

        opts.projectionMode = ProjectionDirectionMode::CustomDir;
        opts.customDirection = {0.12, 0.05, 1.0};
        const TrimBySketchResult resObl = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::cout << "  Solid CustomDir Oblique Cutout: ok=" << resObl.ok << " valid=" << resObl.isBRepValid
                  << " ms=" << resObl.elapsedMs << "\n";
        assert(resObl.ok && resObl.isBRepValid);
    }

    // 1E: Open through-curve trim on Solid (BRepAlgoAPI_Splitter on TopoDS_Solid)
    {
        SketchCurve2D diagLine;
        diagLine.closed = false;
        diagLine.points = {{-420.0, -60.0}, {420.0, 60.0}};
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        opts.curves = {diagLine};
        opts.projectionMode = ProjectionDirectionMode::Bidirectional;
        opts.trimAction = TrimActionMode::KeepSelected;
        opts.selectionPoints3D = {{0.0, 120.0, 20.0}};
        const TrimBySketchResult res = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::cout << "  Solid Open-Curve Trim: ok=" << res.ok << " valid=" << res.isBRepValid
                  << " faces=" << res.outputFaceCount << " cutEdges=" << res.cutBoundaryEdges.size()
                  << " ms=" << res.elapsedMs << "\n";
        assert(res.ok && res.isBRepValid && res.isSolid && res.keptPieceCount == 1);
    }
    std::cout << "  [P5-1] PASS\n";
}

void testP5_2_SplitPanelsTJunctionAndBulgeUidStability(const MasterFixtures& master, const std::string& outDir)
{
    std::cout << "\n[P5-2] Master 800x400 mm Split Panels (T-junction, 3 panels, gap=4.00 mm) + Bulge +10 mm UID stability...\n";
    const ProjectionPlaneFrame xyFrame = ProjectionPlaneFrame::fromOriginUNormal(
        {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});

    SketchCurve2D crossbar;
    crossbar.closed = false;
    crossbar.points = {{-420.0, 0.0}, {420.0, 0.0}};

    SketchCurve2D stem;
    stem.closed = false;
    stem.points = {{0.0, 0.0}, {0.0, 220.0}};

    // 2A: Split on Open SurfaceShell first (verifies BodyKind::SurfaceShell)
    {
        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {crossbar, stem};
        sOpts.panelGapMm = 4.0;
        sOpts.cornerJoinStyle = CornerJoinStyle::Round;
        const SplitPanelsResult sRes = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.openShell, sOpts);
        std::cout << "  Shell T-Split (3 panels): ok=" << sRes.ok << " count=" << sRes.panels.size()
                  << " allValid=" << sRes.allPanelsValid
                  << " gap(min/mean/max)=" << sRes.measuredGapMinMm << "/" << sRes.measuredGapMeanMm
                  << "/" << sRes.measuredGapMaxMm << " mm (pairs=" << sRes.gapMeasurementPairCount
                  << ") ms=" << sRes.elapsedMs << "\n";
        assert(sRes.ok && sRes.allPanelsValid && sRes.panels.size() == 3ULL);
        for (const auto& p : sRes.panels) assert(!p.isSolid && p.isBRepValid);
        assert(sRes.measuredGapMinMm >= 3.95 && sRes.measuredGapMaxMm <= 4.05);
    }

    // 2B: Split on Solid (t = 3.0 mm)
    SplitPanelsOptions opts;
    opts.plane = xyFrame;
    opts.splitCurves = {crossbar, stem};
    opts.panelGapMm = 4.0;
    opts.cornerJoinStyle = CornerJoinStyle::Round;
    opts.fuzzyTolMm = 1e-3;
    const SplitPanelsResult res1 = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
    std::cout << "  Solid T-Split (base): ok=" << res1.ok << " count=" << res1.panels.size()
              << " allValid=" << res1.allPanelsValid << " slivers=" << res1.filteredSliverCount
              << " gap(min/mean/max)=" << std::fixed << std::setprecision(4)
              << res1.measuredGapMinMm << "/" << res1.measuredGapMeanMm << "/" << res1.measuredGapMaxMm
              << " mm (pairs=" << res1.gapMeasurementPairCount << ") ms=" << res1.elapsedMs << "\n";
    assert(res1.ok && res1.allPanelsValid && res1.panels.size() == 3ULL);
    assert(res1.filteredSliverCount == 0);
    assert(res1.gapMeasurementPairCount == 3);
    assert(res1.measuredGapMinMm >= 3.95 && res1.measuredGapMaxMm <= 4.05);

    auto classifyQuadrant = [](const PanelSignature& sig) -> int {
        // 0 = bottom (y < 0.5), 1 = top-left (x < 0.5, y >= 0.5), 2 = top-right (x >= 0.5, y >= 0.5)
        if (sig.normalizedCentroid.y() < 0.48) return 0;
        return (sig.normalizedCentroid.x() < 0.5) ? 1 : 2;
    };

    std::vector<PanelSignature> prevSigs;
    int quadToUidBase[3] = {-1, -1, -1};
    for (const auto& p : res1.panels) {
        assert(p.isSolid && p.isBRepValid);
        assert(BRepCheck_Analyzer(p.shape).IsValid() == Standard_True);
        assert(minFaceAreaMm2(p.shape) >= 0.01);
        const int q = classifyQuadrant(p.signature);
        quadToUidBase[q] = static_cast<int>(p.panelUid);
        prevSigs.push_back(p.signature);
        std::cout << "    Base Panel uid=" << p.panelUid << " quad=" << q
                  << " faces=" << p.faceCount << " area=" << p.surfaceAreaMm2
                  << " vol=" << p.volumeMm3 << " normC=("
                  << p.signature.normalizedCentroid.transpose() << ") seamWalls="
                  << p.seamWallFaces.size() << "\n";
    }
    assert(quadToUidBase[0] > 0 && quadToUidBase[1] > 0 && quadToUidBase[2] > 0);
    verifyStepFileClean(res1.combinedCompound, outDir + "/p5_master_800x400_split_3panels_gap4mm.step", true);

    // 2C: Bulge Master Cage center by +10.0 mm, re-thicken, re-convert, re-split with previousPanels!
    const MasterFixtures bulged = buildMaster800x400(10.0);
    SplitPanelsOptions opts2 = opts;
    opts2.previousPanels = prevSigs;
    const SplitPanelsResult res2 = OcctSurfaceTrimSplitOps::splitPanelsWithGap(bulged.solid, opts2);
    std::cout << "  Solid T-Split (bulged +10 mm): ok=" << res2.ok << " count=" << res2.panels.size()
              << " allValid=" << res2.allPanelsValid
              << " gap(min/mean/max)=" << res2.measuredGapMinMm << "/" << res2.measuredGapMeanMm
              << "/" << res2.measuredGapMaxMm << " mm (pairs=" << res2.gapMeasurementPairCount
              << ") ms=" << res2.elapsedMs << "\n";
    assert(res2.ok && res2.allPanelsValid && res2.panels.size() == 3ULL);
    assert(res2.gapMeasurementPairCount == 3);
    assert(res2.measuredGapMinMm >= 3.95 && res2.measuredGapMaxMm <= 4.05);

    int matchedCount = 0;
    for (const auto& p : res2.panels) {
        assert(p.isSolid && p.isBRepValid);
        assert(BRepCheck_Analyzer(p.shape).IsValid() == Standard_True);
        assert(minFaceAreaMm2(p.shape) >= 0.01);
        const int q = classifyQuadrant(p.signature);
        if (static_cast<int>(p.panelUid) == quadToUidBase[q]) matchedCount++;
        std::cout << "    Bulged Panel uid=" << p.panelUid << " (expected=" << quadToUidBase[q]
                  << ") quad=" << q << " normC=(" << p.signature.normalizedCentroid.transpose() << ")\n";
    }
    assert(matchedCount == 3);
    verifyStepFileClean(res2.combinedCompound, outDir + "/p5_master_800x400_bulged10mm_split_3panels.step", true);

    // 2D: Multi-segment bent polyline (Z-dogleg) with Round vs Miter join + oblique T-snap (0.25 mm shy)
    {
        SketchCurve2D dogleg;
        dogleg.closed = false;
        dogleg.points = {{-420.0, -40.0}, {-60.0, -40.0}, {60.0, 40.0}, {420.0, 40.0}};
        SketchCurve2D obliqueStem;
        obliqueStem.closed = false;
        // Intentionally 0.25 mm shy of crossbar to verify T-snap + oblique angle
        obliqueStem.points = {{120.0, 40.25}, {210.0, 220.0}};

        SplitPanelsOptions dOpts;
        dOpts.plane = xyFrame;
        dOpts.splitCurves = {dogleg, obliqueStem};
        dOpts.panelGapMm = 4.0;
        dOpts.cornerJoinStyle = CornerJoinStyle::Round;
        const SplitPanelsResult dr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, dOpts);
        std::cout << "  Solid Bent-Dogleg + Oblique-T Split (Round): ok=" << dr.ok
                  << " panels=" << dr.panels.size() << " allValid=" << dr.allPanelsValid
                  << " gap(min/mean/max)=" << dr.measuredGapMinMm << "/" << dr.measuredGapMeanMm
                  << "/" << dr.measuredGapMaxMm << " mm (pairs=" << dr.gapMeasurementPairCount
                  << ") ms=" << dr.elapsedMs << " err=\"" << dr.errorMessage << "\"" << std::endl;
        assert(dr.ok && dr.allPanelsValid && dr.panels.size() == 3ULL);
        assert(dr.measuredGapMinMm >= 3.95 && dr.measuredGapMaxMm <= 4.05);
    }
    std::cout << "  [P5-2] PASS (3/3 panelUids 100% preserved after +10 mm bulge)\n";
}

void runPg1Experiment(const std::string& label,
                      const std::string& stepInPath,
                      const std::string& outTrimStep,
                      const std::string& outSplitStep,
                      size_t exactExpectedPanels)
{
    std::cout << "\n[P5-3 " << label << "] Loading " << stepInPath << "...\n";
    const TopoDS_Shape fairing = loadStepShape(stepInPath);
    const int inFaces = SurfaceBRepOps::countFaces(fairing);
    Eigen::Vector3d bbMin, bbMax;
    getShapeBounds(fairing, bbMin, bbMax);
    std::cout << "  Loaded: faces=" << inFaces << " vol=" << SurfaceBRepOps::computeVolumeMm3(fairing)
              << " mm3 minFaceAreaIn=" << minFaceAreaMm2(fairing) << " mm2"
              << " bboxMin=(" << bbMin.transpose() << ") bboxMax=(" << bbMax.transpose() << ")\n";

    const Eigen::Vector2d center((bbMin.x() + bbMax.x()) * 0.5, (bbMin.y() + bbMax.y()) * 0.5);
    const double spanX = bbMax.x() - bbMin.x();
    const double spanY = bbMax.y() - bbMin.y();
    const ProjectionPlaneFrame xyFrame = ProjectionPlaneFrame::fromOriginUNormal(
        {0.0, 0.0, 0.5 * (bbMin.z() + bbMax.z())}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});

    // 3A: Overbuild & Trim cleanly inside PG1 fairing footprint
    TrimBySketchOptions tOpts;
    tOpts.plane = xyFrame;
    // Smooth oval inset ~75% of fairing extent so it trims off ragged scan borders cleanly
    tOpts.curves = {makeSmoothOval2D(center.x(), center.y(), spanX * 0.36, spanY * 0.36, 48)};
    tOpts.projectionMode = ProjectionDirectionMode::Bidirectional;
    tOpts.trimAction = TrimActionMode::KeepSelected;
    tOpts.fuzzyTolMm = 1e-3;

    const TrimBySketchResult trimRes = OcctSurfaceTrimSplitOps::trimByProjectedSketch(fairing, tOpts);
    std::cout << "  [" << label << " Overbuild & Trim] ok=" << trimRes.ok
              << " valid=" << trimRes.isBRepValid << " faces=" << trimRes.inputFaceCount
              << "->" << trimRes.outputFaceCount << " cutEdges=" << trimRes.cutBoundaryEdges.size()
              << " slivers=" << trimRes.filteredSliverCount
              << " minFaceArea=" << minFaceAreaMm2(trimRes.resultShape) << " mm2"
              << " ms=" << trimRes.elapsedMs << " err=\"" << trimRes.errorMessage << "\"\n";
    assert(trimRes.ok && trimRes.isBRepValid && trimRes.isSolid);
    assert(BRepCheck_Analyzer(trimRes.resultShape).IsValid() == Standard_True);
    if (!outTrimStep.empty()) {
        verifyStepFileClean(trimRes.resultShape, outTrimStep, true);
    }

    // Also probe Fillet R = 0.8 mm and R = 0.5 mm along new PG1 trim boundary edges (honest diagnostic!)
    for (double probeR : {0.8, 0.5}) {
        const auto tf0 = std::chrono::steady_clock::now();
        try {
            BRepFilletAPI_MakeFillet pf(trimRes.resultShape);
            int nAdd = 0;
            for (const auto& es : trimRes.cutBoundaryEdges) {
                pf.Add(probeR, TopoDS::Edge(es));
                nAdd++;
            }
            pf.Build();
            const bool isDone = (pf.IsDone() == Standard_True);
            const bool nonNull = isDone && !pf.Shape().IsNull();
            const bool brepOk = nonNull && (BRepCheck_Analyzer(pf.Shape()).IsValid() == Standard_True);
            const double fMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - tf0).count();
            std::cout << "  [" << label << " Trim-Edge Fillet R=" << probeR << "mm Probe] edges=" << nAdd
                      << " isDone=" << isDone << " valid=" << brepOk
                      << " faultyContours=" << pf.NbFaultyContours()
                      << " faultyVertices=" << pf.NbFaultyVertices()
                      << " ms=" << fMs << std::endl;
        } catch (const Standard_Failure& ex) {
            std::cout << "  [" << label << " Trim-Edge Fillet R=" << probeR << "mm Probe] OCCT exception: "
                      << (ex.GetMessageString() ? ex.GetMessageString() : "unknown") << std::endl;
        }
    }

    // 3B: Split Panels + Gap 4.00 mm with T-junction on real PG1 fairing
    SketchCurve2D crossbar;
    crossbar.closed = false;
    crossbar.points = {{bbMin.x() - 25.0, center.y()}, {bbMax.x() + 25.0, center.y()}};

    SketchCurve2D stem;
    stem.closed = false;
    stem.points = {{center.x(), center.y()}, {center.x(), bbMax.y() + 25.0}};

    SplitPanelsOptions sOpts;
    sOpts.plane = xyFrame;
    sOpts.splitCurves = {crossbar, stem};
    sOpts.panelGapMm = 4.0;
    sOpts.cornerJoinStyle = CornerJoinStyle::Round;
    sOpts.fuzzyTolMm = 1e-3;

    const SplitPanelsResult sRes = OcctSurfaceTrimSplitOps::splitPanelsWithGap(fairing, sOpts);
    std::cout << "  [" << label << " Split Panels T-Junction gap=4mm] ok=" << sRes.ok
              << " panels=" << sRes.panels.size() << " allValid=" << sRes.allPanelsValid
              << " slivers=" << sRes.filteredSliverCount
              << " gap(min/mean/max)=" << sRes.measuredGapMinMm << "/" << sRes.measuredGapMeanMm
              << "/" << sRes.measuredGapMaxMm << " mm (pairs=" << sRes.gapMeasurementPairCount
              << ") ms=" << sRes.elapsedMs << " err=\"" << sRes.errorMessage << "\"" << std::endl;
    for (const auto& p : sRes.panels) {
        std::cout << "    PG1 Panel uid=" << p.panelUid << " faces=" << p.faceCount
                  << " area=" << p.surfaceAreaMm2 << " mm2 vol=" << p.volumeMm3
                  << " mm3 normC=(" << p.signature.normalizedCentroid.transpose()
                  << ") seamWalls=" << p.seamWallFaces.size() << std::endl;
    }
    assert(sRes.ok && sRes.allPanelsValid);
    if (exactExpectedPanels > 0ULL) {
        assert(sRes.panels.size() == exactExpectedPanels);
    } else {
        assert(sRes.panels.size() >= 3ULL);
    }
    assert(sRes.gapMeasurementPairCount >= 2);
    assert(sRes.measuredGapMinMm >= 3.95 && sRes.measuredGapMaxMm <= 4.05);
    for (const auto& p : sRes.panels) {
        assert(p.isSolid && p.isBRepValid);
        assert(BRepCheck_Analyzer(p.shape).IsValid() == Standard_True);
    }
    if (!outSplitStep.empty()) {
        verifyStepFileClean(sRes.combinedCompound, outSplitStep, true);
    }
}

void testP5_4_NegativeRedTeamTests(const MasterFixtures& master)
{
    std::cout << "\n[P5-4] Negative / Red-Team Tests (GB-SF-NEG-05)...\n";
    const ProjectionPlaneFrame xyFrame = ProjectionPlaneFrame::fromOriginUNormal(
        {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});
    const double origVol = SurfaceBRepOps::computeVolumeMm3(master.solid);
    const int origFaces = SurfaceBRepOps::countFaces(master.solid);

    // 4A: 60% width dangling curve (BOTH endpoints floating inside 800x400 Master)
    {
        SketchCurve2D shortBoth;
        shortBoth.closed = false;
        shortBoth.points = {{-240.0, 0.0}, {240.0, 0.0}}; // 60% of 800 mm

        TrimBySketchOptions tOpts;
        tOpts.plane = xyFrame;
        tOpts.curves = {shortBoth};
        const TrimBySketchResult tr = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, tOpts);
        assert(!tr.ok && tr.errorCode == "ERR_SPLIT_CURVE_INCOMPLETE");
        assert(tr.openEndpointLocations3D.size() == 2ULL);
        assert((xyFrame.projectToPlane(tr.openEndpointLocations3D[0]) - Eigen::Vector2d(-240.0, 0.0)).norm() <= 0.5);
        assert((xyFrame.projectToPlane(tr.openEndpointLocations3D[1]) - Eigen::Vector2d(240.0, 0.0)).norm() <= 0.5);

        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {shortBoth};
        sOpts.panelGapMm = 4.0;
        const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
        assert(!sr.ok && sr.errorCode == "ERR_SPLIT_CURVE_INCOMPLETE");
        assert(sr.openEndpointLocations3D.size() == 2ULL);
        assert((xyFrame.projectToPlane(sr.openEndpointLocations3D[0]) - Eigen::Vector2d(-240.0, 0.0)).norm() <= 0.5);
        assert((xyFrame.projectToPlane(sr.openEndpointLocations3D[1]) - Eigen::Vector2d(240.0, 0.0)).norm() <= 0.5);
        std::cout << "  4A Both-ends-dangling 60% curve blocked: code=" << sr.errorCode
                  << " p0=(" << sr.openEndpointLocations3D[0].transpose() << ")"
                  << " p1=(" << sr.openEndpointLocations3D[1].transpose() << ")\n";
    }

    // 4B: 1 endpoint outside (-410), 1 endpoint dangling inside (+80)
    {
        SketchCurve2D oneDangling;
        oneDangling.closed = false;
        oneDangling.points = {{-410.0, 0.0}, {80.0, 0.0}};

        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {oneDangling};
        sOpts.panelGapMm = 4.0;
        const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
        assert(!sr.ok && sr.errorCode == "ERR_SPLIT_CURVE_INCOMPLETE");
        assert(sr.openEndpointLocations3D.size() == 1ULL);
        assert((xyFrame.projectToPlane(sr.openEndpointLocations3D[0]) - Eigen::Vector2d(80.0, 0.0)).norm() <= 0.5);
        std::cout << "  4B One-end-dangling curve blocked: code=" << sr.errorCode
                  << " p=(" << sr.openEndpointLocations3D[0].transpose() << ")\n";
    }

    // 4C: T-junction where crossbar is complete but stem stops dangling inside shell at (0, +120)
    {
        SketchCurve2D crossbar;
        crossbar.points = {{-420.0, 0.0}, {420.0, 0.0}};
        SketchCurve2D shortStem;
        shortStem.points = {{0.0, 0.0}, {0.0, 120.0}};

        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {crossbar, shortStem};
        sOpts.panelGapMm = 4.0;
        const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
        assert(!sr.ok && sr.errorCode == "ERR_SPLIT_CURVE_INCOMPLETE");
        assert(sr.openEndpointLocations3D.size() == 1ULL);
        assert((xyFrame.projectToPlane(sr.openEndpointLocations3D[0]) - Eigen::Vector2d(0.0, 120.0)).norm() <= 0.5);
        std::cout << "  4C Dangling T-stem blocked: code=" << sr.errorCode
                  << " p=(" << sr.openEndpointLocations3D[0].transpose() << ")\n";
    }

    // 4D: Invalid panelGapMm values (0.0, -2.0, NaN, +Inf, 250.0, and gap >= 0.5 * narrow panel extent)
    {
        SketchCurve2D fullLine;
        fullLine.points = {{-410.0, 0.0}, {410.0, 0.0}};
        const double badGaps[] = {
            0.0, -2.0, std::numeric_limits<double>::quiet_NaN(),
            std::numeric_limits<double>::infinity(), 250.0
        };
        for (double g : badGaps) {
            SplitPanelsOptions sOpts;
            sOpts.plane = xyFrame;
            sOpts.splitCurves = {fullLine};
            sOpts.panelGapMm = g;
            const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
            assert(!sr.ok && !sr.errorCode.empty());
            std::cout << "  4D Bad gap=" << g << " blocked: code=" << sr.errorCode << "\n";
        }

        // Gap = 15.0 mm (within [0.5, 20]) on a split curve placed 15 mm from edge -> strip too narrow (< 2*gap)
        SketchCurve2D edgeLine;
        edgeLine.points = {{-410.0, 185.0}, {410.0, 185.0}};
        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {edgeLine};
        sOpts.panelGapMm = 15.0;
        const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
        assert(!sr.ok && sr.errorCode == "ERR_GAP_TOO_LARGE");
        std::cout << "  4D Narrow panel gap=15mm blocked: code=" << sr.errorCode << "\n";
    }

    // Verify 0 mutation on master.solid after all negative calls
    assert(SurfaceBRepOps::countFaces(master.solid) == origFaces);
    assert(std::abs(SurfaceBRepOps::computeVolumeMm3(master.solid) - origVol) < 1e-9);

    // 4E: Positive control — extend the exact same curve +5 mm past boundaries with gap = 4.0 mm -> PASS!
    {
        SketchCurve2D extended;
        extended.closed = false;
        extended.points = {{-405.0, 0.0}, {405.0, 0.0}};
        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {extended};
        sOpts.panelGapMm = 4.0;
        const SplitPanelsResult sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, sOpts);
        std::cout << "  4E Positive control (+5 mm past border, gap=4.0 mm): ok=" << sr.ok
                  << " panels=" << sr.panels.size() << " gap(min/mean/max)="
                  << sr.measuredGapMinMm << "/" << sr.measuredGapMeanMm << "/" << sr.measuredGapMaxMm << "\n";
        assert(sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL);
        assert(sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05);
    }

    // 4F: Hungarian panelUid matcher edge cases (add panel, remove panel, shuffled order)
    {
        const std::vector<PanelSignature> prev = {
            {10, {0.2, 0.2, 0.5}, 0.30, 300.0, 900.0},
            {20, {0.8, 0.2, 0.5}, 0.35, 350.0, 1050.0},
            {30, {0.5, 0.8, 0.5}, 0.35, 350.0, 1050.0}
        };
        // Shuffled + slightly shifted + 1 brand new panel
        const std::vector<PanelSignature> nextAdded = {
            {0, {0.51, 0.79, 0.52}, 0.25, 250.0, 750.0}, // matches 30
            {0, {0.21, 0.22, 0.49}, 0.25, 250.0, 750.0}, // matches 10
            {0, {0.50, 0.50, 0.50}, 0.25, 250.0, 750.0}, // new panel -> 31
            {0, {0.79, 0.19, 0.51}, 0.25, 250.0, 750.0}  // matches 20
        };
        const auto uidsAdd = OcctSurfaceTrimSplitOps::matchPanelUids(prev, nextAdded, 1);
        assert(uidsAdd.size() == 4ULL);
        assert(uidsAdd[0] == 30ULL && uidsAdd[1] == 10ULL && uidsAdd[2] == 31ULL && uidsAdd[3] == 20ULL);

        // Removing 1 panel preserves the remaining 2 UIDs
        const std::vector<PanelSignature> nextRemoved = {
            {0, {0.81, 0.21, 0.50}, 0.50, 350.0, 1050.0}, // matches 20
            {0, {0.19, 0.21, 0.50}, 0.50, 300.0, 900.0}   // matches 10
        };
        const auto uidsRem = OcctSurfaceTrimSplitOps::matchPanelUids(prev, nextRemoved, 1);
        assert(uidsRem.size() == 2ULL && uidsRem[0] == 20ULL && uidsRem[1] == 10ULL);
        std::cout << "  4F Hungarian panelUid add/remove/shuffle PASS\n";
    }
    std::cout << "  [P5-4] PASS\n";
}

void testP5_5_AdversarialAudit(const MasterFixtures& master)
{
    std::cout << "\n[P5-5] Adversarial Audit & Edge-Case Stress Suite...\n";
    int failures = 0;
    auto check = [&](const char* name, bool cond, const std::string& detail = {}) {
        std::cout << "  [AUDIT] " << name << ": " << (cond ? "PASS" : "FAIL");
        if (!detail.empty()) std::cout << " | " << detail;
        std::cout << std::endl;
        if (!cond) failures++;
    };

    const ProjectionPlaneFrame xyFrame = ProjectionPlaneFrame::fromOriginUNormal(
        {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0});

    // A: CustomDir oblique 30-deg projection in splitPanelsWithGap -> true 3D gap MUST be 4.00 +/- 0.05 mm!
    {
        SketchCurve2D line;
        line.points = {{-420.0, 0.0}, {420.0, 0.0}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {line};
        opts.projectionMode = ProjectionDirectionMode::CustomDir;
        opts.customDirection = {0.0, std::sin(kPi / 6.0), std::cos(kPi / 6.0)}; // 30 deg tilt in YZ
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " panels=" << sr.panels.size()
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMeanMm << "/" << sr.measuredGapMaxMm
            << " pairs=" << sr.gapMeasurementPairCount << " err=\"" << sr.errorMessage << "\"";
        check("A1_ObliqueCustomDir30deg_SolidGap4mm",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL &&
              sr.gapMeasurementPairCount == 1 &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());

        const auto srShell = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.openShell, opts);
        std::ostringstream ossS;
        ossS << "ok=" << srShell.ok << " panels=" << srShell.panels.size()
             << " gap=" << srShell.measuredGapMinMm << "/" << srShell.measuredGapMaxMm
             << " pairs=" << srShell.gapMeasurementPairCount;
        check("A2_ObliqueCustomDir30deg_ShellGap4mm",
              srShell.ok && srShell.allPanelsValid && srShell.panels.size() == 2ULL &&
              srShell.gapMeasurementPairCount == 1 &&
              srShell.measuredGapMinMm >= 3.95 && srShell.measuredGapMaxMm <= 4.05,
              ossS.str());
    }

    // B: Two near-parallel split curves (3.0 mm apart < gap 4.0 mm) -> middle panel vanishes!
    {
        SketchCurve2D c1, c2;
        c1.points = {{-420.0, -1.5}, {420.0, -1.5}};
        c2.points = {{-420.0, +1.5}, {420.0, +1.5}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {c1, c2};
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " panels=" << sr.panels.size()
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " pairs=" << sr.gapMeasurementPairCount;
        check("B_NearParallelVanishedMiddlePanel_Blocked",
              !sr.ok && sr.errorCode == "ERR_GAP_TOO_LARGE",
              oss.str());
    }

    // C: Split curve 1.5 mm from outer border (gap = 4.0 mm) -> outer strip panel completely vanishes!
    {
        SketchCurve2D mid, nearEdge;
        mid.points = {{-420.0, 0.0}, {420.0, 0.0}};
        nearEdge.points = {{-420.0, 198.5}, {420.0, 198.5}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {mid, nearEdge};
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " panels=" << sr.panels.size();
        check("C_BorderSwallowedVanishedPanel_Blocked",
              !sr.ok && sr.errorCode == "ERR_GAP_TOO_LARGE",
              oss.str());
    }

    // D1: End-to-end L-junction of 2 multi-segment curves with CornerJoinStyle::Miter (must NOT leave a gap!)
    {
        SketchCurve2D arm1, arm2;
        arm1.points = {{-420.0, 0.0}, {-150.0, 0.0}, {0.0, 0.0}};
        arm2.points = {{0.0, 0.0}, {0.0, 100.0}, {0.0, 220.0}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {arm1, arm2};
        opts.panelGapMm = 4.0;
        opts.cornerJoinStyle = CornerJoinStyle::Miter;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " panels=" << sr.panels.size()
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " err=\"" << sr.errorMessage << "\"";
        check("D1_EndToEndLJunction_MultiSeg_Miter",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());
    }

    // D2: End-to-end L-junction of 2 straight curves with CornerJoinStyle::Round -> outer corner must be rounded, NOT notched!
    {
        SketchCurve2D arm1, arm2;
        arm1.points = {{-420.0, 0.0}, {0.0, 0.0}};
        arm2.points = {{0.0, 0.0}, {0.0, 220.0}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {arm1, arm2};
        opts.panelGapMm = 4.0;
        opts.cornerJoinStyle = CornerJoinStyle::Round;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        // Check that no panel occupies the round-corner disk at (1.0, -1.0) which is sqrt(2) < 2.0 mm from corner (0,0)
        bool cornerMaterialRemoved = false;
        if (sr.ok && sr.panels.size() == 2ULL) {
            // In a flat-capped notch bug, the bottom-right panel still contains (1.0, -1.0)!
            // With proper Round join (radius 2.0 mm around (0,0)), (1.0, -1.0) has r = 1.414 < 2.0 so it MUST be cut out!
            double minDistToCornerTestPt = 1e9;
            for (const auto& p : sr.panels) {
                for (TopExp_Explorer eExp(p.shape, TopAbs_EDGE); eExp.More(); eExp.Next()) {
                    BRepAdaptor_Curve ac(TopoDS::Edge(eExp.Current()));
                    const double f = ac.FirstParameter(), l = ac.LastParameter();
                    for (int s = 0; s <= 16; ++s) {
                        const gp_Pnt gp = ac.Value(f + (l - f) * s / 16.0);
                        const double d = std::hypot(gp.X() - 0.0, gp.Y() - 0.0);
                        minDistToCornerTestPt = std::min(minDistToCornerTestPt, d);
                    }
                }
            }
            // Distance from (0,0) to ANY point of either panel MUST be >= halfW - tol (~1.95 mm)!
            cornerMaterialRemoved = (minDistToCornerTestPt >= 1.95);
            std::ostringstream oss;
            oss << "ok=" << sr.ok << " panels=" << sr.panels.size()
                << " minDistFromCornerToPanels=" << minDistToCornerTestPt << " mm (expected >= 1.95)";
            check("D2_EndToEndLJunction_RoundOuterCornerNoNotch", cornerMaterialRemoved, oss.str());
        } else {
            check("D2_EndToEndLJunction_RoundOuterCornerNoNotch", false, "split failed: " + sr.errorMessage);
        }
    }

    // E: Dense curved T-stem (segment length 1.0 mm < halfW = 2.0 mm) meeting crossbar
    {
        SketchCurve2D crossbar, denseStem;
        crossbar.points = {{-420.0, 0.0}, {420.0, 0.0}};
        for (int i = 0; i <= 220; ++i) {
            const double t = static_cast<double>(i) / 220.0;
            denseStem.points.emplace_back(25.0 * std::sin(kPi * t), 220.0 * t);
        }
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {crossbar, denseStem};
        opts.panelGapMm = 4.0;
        opts.cornerJoinStyle = CornerJoinStyle::Round;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " panels=" << sr.panels.size() << " allValid=" << sr.allPanelsValid
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " err=\"" << sr.errorMessage << "\"";
        check("E_DenseCurvedTStem_SegLen1mm_Split",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 3ULL &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());
    }

    // F1 & F2 & F3: Polygon / Chord-cut circle / Rounded-rect geometric fidelity in trimByProjectedSketch!
    {
        const TopoDS_Shape flatBox = BRepPrimAPI_MakeBox(gp_Pnt(-200.0, -200.0, 0.0), 400.0, 400.0, 4.0).Shape();

        // F1: Regular 12-gon (R=100) -> exact area = 3*R^2 = 30000 mm^2 -> exact vol = 120000 mm^3!
        // Circle of R=100 would have vol = pi*100^2*4 = 125663.7 mm^3 (+4.7% wrong!)
        SketchCurve2D dodecagon;
        dodecagon.closed = true;
        for (int i = 0; i < 12; ++i) {
            const double a = 2.0 * kPi * i / 12.0;
            dodecagon.points.emplace_back(100.0 * std::cos(a), 100.0 * std::sin(a));
        }
        TrimBySketchOptions tOpts;
        tOpts.plane = xyFrame;
        tOpts.curves = {dodecagon};
        tOpts.trimAction = TrimActionMode::KeepSelected;
        const auto tr1 = OcctSurfaceTrimSplitOps::trimByProjectedSketch(flatBox, tOpts);
        const double vol1 = tr1.ok ? SurfaceBRepOps::computeVolumeMm3(tr1.resultShape) : 0.0;
        const double expectedVol1 = 3.0 * 100.0 * 100.0 * 4.0; // 120000 mm^3
        std::ostringstream oss1;
        oss1 << "ok=" << tr1.ok << " vol=" << vol1 << " expected=" << expectedVol1
             << " relErr=" << std::abs(vol1 - expectedVol1) / expectedVol1;
        check("F1_Regular12Gon_NotCorruptedToCircle",
              tr1.ok && std::abs(vol1 - expectedVol1) / expectedVol1 < 0.002,
              oss1.str());

        // F2: 270-deg chord-cut circle (30 pts on arc [0, 3pi/2], straight closing chord from (0,-100) to (100,0))
        // Exact area = 0.75 * pi * R^2 + 0.5 * R^2 = 28561.94 mm^2 -> vol = 114247.8 mm^3
        // Full circle would be 125663.7 mm^3 (+10% wrong!)
        SketchCurve2D chordCircle;
        chordCircle.closed = true;
        for (int i = 0; i <= 30; ++i) {
            const double a = 1.5 * kPi * i / 30.0;
            chordCircle.points.emplace_back(100.0 * std::cos(a), 100.0 * std::sin(a));
        }
        tOpts.curves = {chordCircle};
        const auto tr2 = OcctSurfaceTrimSplitOps::trimByProjectedSketch(flatBox, tOpts);
        const double vol2 = tr2.ok ? SurfaceBRepOps::computeVolumeMm3(tr2.resultShape) : 0.0;
        const double expectedVol2 = (0.75 * kPi * 100.0 * 100.0 + 0.5 * 100.0 * 100.0) * 4.0;
        std::ostringstream oss2;
        oss2 << "ok=" << tr2.ok << " vol=" << vol2 << " expected=" << expectedVol2
             << " relErr=" << std::abs(vol2 - expectedVol2) / expectedVol2;
        check("F2_ChordCutCircle_NotCorruptedToFullCircle",
              tr2.ok && std::abs(vol2 - expectedVol2) / expectedVol2 < 0.005,
              oss2.str());

        // F3: Rounded rectangle (120x70, R=8, arcSegs=4) -> straight sides must stay within 0.05 mm of y=+-35!
        tOpts.curves = {makeRoundedRect2D(0.0, 0.0, 60.0, 35.0, 8.0, 4)};
        const auto tr3 = OcctSurfaceTrimSplitOps::trimByProjectedSketch(flatBox, tOpts);
        Eigen::Vector3d bmin, bmax;
        if (tr3.ok) getShapeBounds(tr3.resultShape, bmin, bmax);
        const double yOvershoot = tr3.ok ? std::max(std::abs(bmax.y() - 35.0), std::abs(bmin.y() + 35.0)) : 999.0;
        std::ostringstream oss3;
        oss3 << "ok=" << tr3.ok << " yBounds=[" << bmin.y() << ", " << bmax.y() << "] overshoot=" << yOvershoot << " mm";
        check("F3_RoundedRect_NoSplineRingingOvershoot",
              tr3.ok && yOvershoot < 0.05,
              oss3.str());

        // G: Forward mode with sketch plane COPLANAR with bottom face z=0 of flatBox
        TrimBySketchOptions gOpts;
        gOpts.plane = xyFrame; // z = 0, coplanar with flatBox bottom!
        gOpts.curves = {makeSmoothOval2D(0.0, 0.0, 40.0, 40.0, 48)};
        gOpts.projectionMode = ProjectionDirectionMode::Forward;
        gOpts.trimAction = TrimActionMode::RemoveSelected;
        const auto trg = OcctSurfaceTrimSplitOps::trimByProjectedSketch(flatBox, gOpts);
        const double volG = trg.ok ? SurfaceBRepOps::computeVolumeMm3(trg.resultShape) : 0.0;
        const double expectedVolG = (400.0 * 400.0 - kPi * 40.0 * 40.0) * 4.0;
        std::ostringstream ossG;
        ossG << "ok=" << trg.ok << " valid=" << trg.isBRepValid << " vol=" << volG << " exp=" << expectedVolG;
        check("G_ForwardMode_CoplanarBottomFace_CleanCut",
              trg.ok && trg.isBRepValid && std::abs(volG - expectedVolG) / expectedVolG < 0.002,
              ossG.str());
    }

    // H1: Closed loop completely enclosing targetShape -> should NOT falsely report discarded=1 with 0 cut edges!
    {
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        opts.curves = {makeRoundedRect2D(0.0, 0.0, 500.0, 300.0, 20.0, 4)};
        opts.trimAction = TrimActionMode::KeepSelected;
        const auto tr = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << tr.ok << " code=" << tr.errorCode << " cutEdges=" << tr.cutBoundaryEdges.size()
            << " disc=" << tr.discardedPieceCount;
        check("H1_EnclosingLoop_NoCut_ReportedProperly",
              !tr.ok && tr.errorCode == "ERR_NO_INTERSECTION",
              oss.str());
    }

    // H2: Two disjoint closed loops with selectionPoints3D picking ONLY left loop
    {
        TrimBySketchOptions opts;
        opts.plane = xyFrame;
        opts.curves = {
            makeSmoothOval2D(-180.0, 0.0, 80.0, 80.0, 48),
            makeSmoothOval2D(+180.0, 0.0, 80.0, 80.0, 48)
        };
        opts.trimAction = TrimActionMode::KeepSelected;
        opts.selectionPoints3D = {{-180.0, 0.0, 30.0}};
        const auto tr = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << tr.ok << " keptPieces=" << tr.keptPieceCount << " disc=" << tr.discardedPieceCount;
        check("H2_TwoDisjointLoops_PickOnlyOneLoop",
              tr.ok && tr.isBRepValid && tr.keptPieceCount == 1,
              oss.str());

        opts.trimAction = TrimActionMode::RemoveSelected;
        const auto trRem = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.solid, opts);
        const double volOrig = SurfaceBRepOps::computeVolumeMm3(master.solid);
        const double volRem = trRem.ok ? SurfaceBRepOps::computeVolumeMm3(trRem.resultShape) : 0.0;
        const double removed = volOrig - volRem;
        // 1 circle of R=80, t=3 -> removed ~ pi*80^2*3 ~ 60,319 mm^3 (2 circles would be ~120,637 mm^3!)
        std::ostringstream ossR;
        ossR << "ok=" << trRem.ok << " removedVol=" << removed << " mm3 (expected ~60000 for 1 loop, NOT ~120000)";
        check("H3_TwoDisjointLoops_RemoveOnlyOneLoop",
              trRem.ok && trRem.isBRepValid && removed > 45000.0 && removed < 85000.0,
              ossR.str());
    }

    // I1: Arbitrary 3D tilted plane (45 deg around X + 20 deg around Y)
    {
        const Eigen::Vector3d nTilt = Eigen::Vector3d(0.25, -0.55, 0.80).normalized();
        const ProjectionPlaneFrame tiltFrame = ProjectionPlaneFrame::fromOriginUNormal(
            {10.0, -15.0, 25.0}, {1.0, 0.2, 0.0}, nTilt);
        SketchCurve2D line;
        line.points = {{-500.0, 0.0}, {500.0, 0.0}};
        SplitPanelsOptions opts;
        opts.plane = tiltFrame;
        opts.splitCurves = {line};
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " panels=" << sr.panels.size() << " allValid=" << sr.allPanelsValid
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " err=\"" << sr.errorMessage << "\"";
        check("I1_Arbitrary3DTiltedPlane_SplitGap4mm",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());
    }

    // I2: Acute 15-deg X-junction (2 crossing curves -> 4 panels, gap 4.0 mm)
    {
        const double ang = 15.0 * kPi / 180.0;
        SketchCurve2D c1, c2;
        c1.points = {{-420.0, 0.0}, {420.0, 0.0}};
        c2.points = {{-420.0 * std::cos(ang), -420.0 * std::sin(ang)},
                     { 420.0 * std::cos(ang),  420.0 * std::sin(ang)}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {c1, c2};
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " panels=" << sr.panels.size() << " allValid=" << sr.allPanelsValid
            << " slivers=" << sr.filteredSliverCount
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " err=\"" << sr.errorMessage << "\"";
        check("I2_Acute15DegXJunction_4Panels_Gap4mm",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 4ULL &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());
    }

    // I3: Closed circle hatch split in splitPanelsWithGap (R=80 mm, gap=4.0 mm -> 2 panels)
    {
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {makeSmoothOval2D(0.0, 0.0, 80.0, 80.0, 48)};
        opts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " panels=" << sr.panels.size() << " allValid=" << sr.allPanelsValid
            << " gap=" << sr.measuredGapMinMm << "/" << sr.measuredGapMaxMm << " pairs=" << sr.gapMeasurementPairCount;
        check("I3_ClosedCircleHatchSplit_2Panels_Gap4mm",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL &&
              sr.gapMeasurementPairCount >= 1 &&
              sr.measuredGapMinMm >= 3.95 && sr.measuredGapMaxMm <= 4.05,
              oss.str());
    }

    // I4: Shell with interior circular hole (R=30 mm); curve stops INSIDE hole -> MUST block ERR_SPLIT_CURVE_INCOMPLETE!
    {
        TrimBySketchOptions holeOpts;
        holeOpts.plane = xyFrame;
        holeOpts.curves = {makeSmoothOval2D(0.0, 0.0, 30.0, 30.0, 48)};
        holeOpts.trimAction = TrimActionMode::RemoveSelected;
        const auto holedShell = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.openShell, holeOpts);
        assert(holedShell.ok && holedShell.isBRepValid);

        SketchCurve2D stopInHole;
        stopInHole.points = {{-420.0, 0.0}, {0.0, 0.0}}; // ends in center of interior hole!
        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {stopInHole};
        sOpts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(holedShell.resultShape, sOpts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " openEnds=" << sr.openEndpointLocations3D.size();
        check("I4_EndpointTrappedInInteriorHole_Blocked",
              !sr.ok && sr.errorCode == "ERR_SPLIT_CURVE_INCOMPLETE" && sr.openEndpointLocations3D.size() == 1ULL,
              oss.str());
    }

    // I5: Deep narrow angled open bay (22.5 deg, opening < 3 deg wide -> misses all cardinal/15-deg/45-deg rays) -> valid exterior endpoint!
    {
        TrimBySketchOptions slotOpts;
        slotOpts.plane = xyFrame;
        slotOpts.trimAction = TrimActionMode::RemoveSelected;
        SketchCurve2D angledSlot;
        angledSlot.closed = true;
        const double sAng = 22.5 * kPi / 180.0; // midway between 15 and 30 deg (and between 0 and 45 deg)!
        const Eigen::Vector2d dir(std::cos(sAng), std::sin(sAng));
        const Eigen::Vector2d perp(-dir.y(), dir.x());
        const Eigen::Vector2d base(-80.0, -80.0);
        // Must extend past x=+400 / y=+200 so the slot genuinely opens to the exterior!
        const Eigen::Vector2d tip = base + 750.0 * dir;
        angledSlot.points = {base - 12.0 * perp, base + 12.0 * perp, tip + 12.0 * perp, tip - 12.0 * perp};
        slotOpts.curves = {angledSlot};
        const auto angledUShell = OcctSurfaceTrimSplitOps::trimByProjectedSketch(master.openShell, slotOpts);
        assert(angledUShell.ok && angledUShell.isBRepValid);

        // Curve starts at base + 15*dir (well inside the open angled bay, 15 mm from bay bottom, NOT an interior hole!)
        // and exits bottom at (-80, -220), cutting cleanly across the bottom wall!
        const Eigen::Vector2d epInBay = base + 15.0 * dir;
        SketchCurve2D bayCut;
        bayCut.points = {epInBay, {epInBay.x(), -220.0}};
        SplitPanelsOptions sOpts;
        sOpts.plane = xyFrame;
        sOpts.splitCurves = {bayCut};
        sOpts.panelGapMm = 4.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(angledUShell.resultShape, sOpts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " panels=" << sr.panels.size();
        check("I5_ConcaveOpenAngledBay_NotFalsePositiveHole",
              sr.ok && sr.allPanelsValid && sr.panels.size() == 2ULL,
              oss.str());
    }

    // I6: Diagonal 45-deg narrow strip panel (true width = 6 mm < 2 * gap = 16 mm) -> MUST block ERR_GAP_TOO_LARGE!
    {
        const double d = 7.0 * std::sqrt(2.0); // perpendicular separation = 14.0 mm, gap = 8.0 -> remaining strip = 6.0 mm < 16 mm!
        SketchCurve2D c1, c2;
        c1.points = {{-300.0, -300.0}, {300.0, 300.0}};
        c2.points = {{-300.0 + d, -300.0}, {300.0 + d, 300.0}};
        SplitPanelsOptions opts;
        opts.plane = xyFrame;
        opts.splitCurves = {c1, c2};
        opts.panelGapMm = 8.0;
        const auto sr = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream oss;
        oss << "ok=" << sr.ok << " code=" << sr.errorCode << " panels=" << sr.panels.size();
        check("I6_DiagonalNarrowStrip_GapTooLargeBlocked",
              !sr.ok && sr.errorCode == "ERR_GAP_TOO_LARGE",
              oss.str());

        // I6b: Surviving 6 mm wide 45-deg diagonal strip (perp sep = 14 mm, gap = 8 mm -> width 6 mm < 2*gap = 16 mm!)
        // Axis-aligned UV bbox is ~280x280 mm, so ONLY oriented calipers width catches it!
        const double dSurv = 14.0 * std::sqrt(2.0);
        c2.points = {{-300.0 + dSurv, -300.0}, {300.0 + dSurv, 300.0}};
        opts.splitCurves = {c1, c2};
        const auto srSurv = OcctSurfaceTrimSplitOps::splitPanelsWithGap(master.solid, opts);
        std::ostringstream ossSurv;
        ossSurv << "ok=" << srSurv.ok << " code=" << srSurv.errorCode << " panels=" << srSurv.panels.size();
        check("I6b_DiagonalSurvivingNarrowStrip_CalipersBlocked",
              !srSurv.ok && srSurv.errorCode == "ERR_GAP_TOO_LARGE",
              ossSurv.str());
    }

    // J: matchPanelUids NaN safety (no infinite loop!) & deterministic spatial ordering of multiple new panels
    {
        const double qnan = std::numeric_limits<double>::quiet_NaN();
        const std::vector<PanelSignature> badPrev = {{1, {qnan, 0.5, 0.5}, 0.5, 100.0, 300.0}};
        const std::vector<PanelSignature> goodNew = {
            {0, {0.2, 0.5, 0.5}, 0.5, 100.0, 300.0},
            {0, {0.8, 0.5, 0.5}, 0.5, 100.0, 300.0}
        };
        const auto uidsNan = OcctSurfaceTrimSplitOps::matchPanelUids(badPrev, goodNew, 10);
        check("J1_HungarianNaNSafeNoHang",
              uidsNan.size() == 2ULL && uidsNan[0] != 0ULL && uidsNan[1] != 0ULL && uidsNan[0] != uidsNan[1]);

        const std::vector<PanelSignature> prev1 = {{10, {0.1, 0.5, 0.5}, 0.3, 100.0, 300.0}};
        const std::vector<PanelSignature> orderA = {
            {0, {0.1, 0.5, 0.5}, 0.3, 100.0, 300.0},
            {0, {0.4, 0.5, 0.5}, 0.35, 100.0, 300.0}, // left new
            {0, {0.9, 0.5, 0.5}, 0.35, 100.0, 300.0}  // right new
        };
        const std::vector<PanelSignature> orderB = {
            orderA[0],
            orderA[2], // reversed!
            orderA[1]
        };
        const auto ua = OcctSurfaceTrimSplitOps::matchPanelUids(prev1, orderA, 1);
        const auto ub = OcctSurfaceTrimSplitOps::matchPanelUids(prev1, orderB, 1);
        // Same physical panel (0.4, 0.5, 0.5) MUST receive the same UID regardless of input order!
        std::ostringstream ossJ;
        ossJ << "orderA=(" << ua[0] << "," << ua[1] << "," << ua[2] << ") orderB=(" << ub[0] << "," << ub[1] << "," << ub[2] << ")";
        check("J2_UnmatchedNewPanels_DeterministicSpatialOrder",
              ua[1] == ub[2] && ua[2] == ub[1] && ua[0] == 10ULL && ub[0] == 10ULL,
              ossJ.str());
    }

    std::cout << "  [P5-5] Total audit failures = " << failures << std::endl;
    assert(failures == 0);
}

} // namespace

int main(int argc, char** argv)
{
    bool skipPg1 = false;
    bool auditOnly = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--fast") skipPg1 = true;
        if (arg == "--audit-only") auditOnly = true;
    }

    const std::string outDir = std::string(REPO_ROOT_DIR) + "/debug_output/surface-poc-p5";
    std::filesystem::create_directories(outDir);

    const MasterFixtures master = buildMaster800x400(0.0);
    if (auditOnly) {
        testP5_5_AdversarialAudit(master);
        return 0;
    }

    testP5_1_OverbuildTrimAndFillet(master, outDir);
    testP5_2_SplitPanelsTJunctionAndBulgeUidStability(master, outDir);

    if (!skipPg1) {
        const std::string pg1Dir = std::string(REPO_ROOT_DIR) + "/debug_output/surface-poc";
        runPg1Experiment(
            "PG1 ROI A (~3,080 faces)",
            pg1Dir + "/poc_pg1_fairing.step",
            outDir + "/p5_pg1_overbuild_trim.step",
            outDir + "/p5_pg1_split_3panels_gap4mm.step",
            3ULL);

        runPg1Experiment(
            "PG1 ROI B (~2,580 faces)",
            pg1Dir + "/poc_pg1_fairing_roiB.step",
            outDir + "/p5_pg1_roiB_overbuild_trim.step",
            outDir + "/p5_pg1_roiB_split_panels_gap4mm.step",
            0ULL);
    }

    testP5_4_NegativeRedTeamTests(master);
    testP5_5_AdversarialAudit(master);

    std::cout << "\nALL SurfaceTrimSplitP5Test CHECKS PASSED!\n";
    return 0;
}
