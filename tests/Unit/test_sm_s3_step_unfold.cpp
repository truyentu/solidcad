// tests/Unit/test_sm_s3_step_unfold.cpp
// SM-S3 Headless TDD Suite: GB-SM-12 (Geometry-First Recognize & Unfold Neutral STEP 4-Flange Box
// 140x80x40 T=2.0 R=2.0 -> Blank 212.922x152.922 +/- 0.020 mm + Faces to Exclude + Closed Box Rip)
// & GB-SM-NEG-06 (Non-Uniform Thickness 2.0 vs 4.5 mm / Solid Block -> ERR_NON_UNIFORM_THICKNESS).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <QDir>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

void expectNear(double actual, double expected, double tol, const char* msg) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
        std::cerr << "[FAIL] " << msg << ": actual=" << actual
                  << ", expected=" << expected << ", tol=" << tol << "\n";
        std::exit(1);
    }
}

TopoDS_Shape buildFourFlangeNeutralBox(const ShopRuleSpec& rule) {
    SheetMetalPart p;
    p.id = 1;
    p.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {140.0, 0.0}, {140.0, 80.0}, {0.0, 80.0}}};
    SheetOpRecord op;
    op.id = 1; op.kind = SheetOpKind::BaseFlange; op.baseFlange = bf;
    p.operations.push_back(op);
    QString err;
    expect(p.rebuild(&err), "Build 140x80 base for STEP fixture");

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {0, 1, 2, 3}; // All 4 edges
    ef.angleDeg = 90.0;
    ef.lengthMm = 40.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.autoMiter = true;
    ef.miterGapMm = 0.50;
    const EdgeFlangeResult r = EdgeFlangeBuilder::apply(p, ef, nullptr, 2);
    expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "Build 4-flange 140x80x40 box for STEP");
    return r.foldedShape;
}

void testGbSm12NeutralStepFourFlangeBoxAndFacesToExclude() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    const TopoDS_Shape boxShape = buildFourFlangeNeutralBox(rule);

    // Export to real neutral STEP file on temp path and reload (zero feature history!)
    const QString stepPath = QDir::temp().filePath(QStringLiteral("tubecad_gb_sm_12_box.step"));
    QString ioErr;
    const TopoDS_Shape neutralStepShape = BendGraphUnfolder::exportAndReloadStepRoundTrip(boxShape, stepPath, &ioErr);
    expect(!neutralStepShape.IsNull(), "Neutral STEP export+reload roundtrip must succeed");

    StepUnfoldOptions opts;
    opts.fallbackRule = rule; // K=0.42
    const StepUnfoldResult res = BendGraphUnfolder::recognizeAndUnfoldStepFile(stepPath, opts);
    if (!res.valid) std::cerr << "StepUnfold err: " << res.errorCode.toStdString() << " | " << res.errorMessage.toStdString() << "\n";
    expect(res.valid, "GB-SM-12 Recognize & Unfold STEP must succeed");
    expectNear(res.detectedThicknessMm, 2.000, 0.005, "GB-SM-12 detected thickness = 2.000 +/- 0.005 mm");
    expect(res.planarWallPairCount == 5, "GB-SM-12 must detect 5 planar wall pairs (1 base + 4 flanges)");
    expect(res.cylindricalBendCount == 4, "GB-SM-12 must detect 4 cylindrical bends");
    expectNear(res.blankLengthMm, 212.922, 0.020, "GB-SM-12 Blank Length = 212.922 +/- 0.020 mm");
    expectNear(res.blankWidthMm, 152.922, 0.020, "GB-SM-12 Blank Width = 152.922 +/- 0.020 mm");

    // Variant 2: Add an embossed boss on top of base plate & pass its faces in excludedFaceIndices!
    TopoDS_Shape boss = BRepPrimAPI_MakeBox(gp_Pnt(60.0, 30.0, 2.0), 20.0, 20.0, 3.0).Shape();
    BRepAlgoAPI_Fuse fuser(neutralStepShape, boss);
    fuser.Build();
    expect(fuser.IsDone() && !fuser.Shape().IsNull(), "Boss fused onto STEP box");
    const TopoDS_Shape embossedBox = fuser.Shape();

    // Collect face indices belonging to boss top/sides (zMax > 2.05 inside [59..81] x [29..51])
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(embossedBox, TopAbs_FACE, faceMap);
    StepUnfoldOptions exclOpts = opts;
    for (int fi = 1; fi <= faceMap.Extent(); ++fi) {
        Bnd_Box fb;
        BRepBndLib::AddOptimal(faceMap(fi), fb, Standard_True, Standard_False);
        double bx0, by0, bz0, bx1, by1, bz1;
        fb.Get(bx0, by0, bz0, bx1, by1, bz1);
        if (bx0 >= 59.5 && bx1 <= 80.5 && by0 >= 29.5 && by1 <= 50.5 && bz1 > 2.05) {
            exclOpts.excludedFaceIndices.push_back(fi);
        }
    }
    expect(!exclOpts.excludedFaceIndices.empty(), "Boss faces identified for Faces to Exclude");
    const StepUnfoldResult exclRes = BendGraphUnfolder::recognizeAndUnfoldShape(embossedBox, exclOpts);
    expect(exclRes.valid, "GB-SM-12 Faces to Exclude ignores embossed boss and unfolds cleanly");
    expectNear(exclRes.detectedThicknessMm, 2.000, 0.005, "GB-SM-12 excluded-boss thickness = 2.000 mm");
    expectNear(exclRes.blankLengthMm, 212.922, 0.020, "GB-SM-12 excluded-boss Blank L = 212.922 mm");
    expectNear(exclRes.blankWidthMm, 152.922, 0.020, "GB-SM-12 excluded-boss Blank W = 152.922 mm");

    // Variant 3: Convert Solid closed box -> proposes 4 optimal Rip seams + Blank 212.922 x 152.922
    const StepUnfoldResult convertRes = BendGraphUnfolder::convertSolidToSheetMetal(
        BRepPrimAPI_MakeBox(140.0, 80.0, 40.0).Shape(), 2.0, 2.0, opts);
    expect(convertRes.valid && convertRes.proposedRipCount == 4,
           "GB-SM-12 Convert Solid closed box proposes 4 optimal Rip seams");
    expectNear(convertRes.blankLengthMm, 212.922, 0.020, "Convert Solid box Blank Length = 212.922 mm");
    expectNear(convertRes.blankWidthMm, 152.922, 0.020, "Convert Solid box Blank Width = 152.922 mm");

    std::cout << "[PASS] GB-SM-12 Recognize & Unfold Neutral STEP (T=2.000, 5 walls, 4 bends, Blank 212.922x152.922)\n";
}

void testGbSmNeg06RejectNonUniformThicknessAndSolidBlock() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    StepUnfoldOptions opts;
    opts.fallbackRule = rule;

    // Case A: Stepped non-uniform wall (2.0 mm flange joined to 4.5 mm thick wall)
    TopoDS_Shape thinWall = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 80.0, 60.0, 2.0).Shape();
    TopoDS_Shape thickWall = BRepPrimAPI_MakeBox(gp_Pnt(80.0, 0.0, 0.0), 4.5, 60.0, 40.0).Shape();
    BRepAlgoAPI_Fuse fuser(thinWall, thickWall);
    fuser.Build();
    expect(fuser.IsDone() && !fuser.Shape().IsNull(), "Build stepped non-uniform solid");

    const StepUnfoldResult badStep = BendGraphUnfolder::recognizeAndUnfoldShape(fuser.Shape(), opts);
    expect(!badStep.valid, "GB-SM-NEG-06 must reject non-uniform thickness solid");
    expect(badStep.errorCode == QStringLiteral("ERR_NON_UNIFORM_THICKNESS"),
           "GB-SM-NEG-06 must return ERR_NON_UNIFORM_THICKNESS");
    expect(!badStep.violatingFaceIndices.empty(),
           "GB-SM-NEG-06 must list violating faceIndices[]");

    // Case B: Solid cast block (60 x 50 x 40 mm, no thin sheet walls)
    const TopoDS_Shape castBlock = BRepPrimAPI_MakeBox(60.0, 50.0, 40.0).Shape();
    const StepUnfoldResult badBlock = BendGraphUnfolder::recognizeAndUnfoldShape(castBlock, opts);
    expect(!badBlock.valid, "GB-SM-NEG-06 must reject solid cast block");
    expect(badBlock.errorCode == QStringLiteral("ERR_NON_UNIFORM_THICKNESS") ||
           badBlock.errorCode == QStringLiteral("ERR_NO_SHEET_PAIRS"),
           "GB-SM-NEG-06 cast block returns explicit sheet-pair / thickness error");

    std::cout << "[PASS] GB-SM-NEG-06 Non-Uniform Thickness & Solid Block Rejected (ERR_NON_UNIFORM_THICKNESS)\n";
}

} // namespace

int main() {
    testGbSm12NeutralStepFourFlangeBoxAndFacesToExclude();
    testGbSmNeg06RejectNonUniformThicknessAndSolidBlock();
    std::cout << "[ALL PASS] SheetMetalStepUnfoldTest (SM-S3)\n";
    return 0;
}
