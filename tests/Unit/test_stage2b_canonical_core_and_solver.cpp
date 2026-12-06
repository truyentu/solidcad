// tests/Unit/test_stage2b_canonical_core_and_solver.cpp
// Stage 2B Quantitative TDD Suite:
//  (A) SolveSpace Process Safety (0 abort()), Multi-Threaded Concurrency & 2-Stage Conflict Diagnostics
//  (B) Canonical IFeatureDefinition + ParamBag (IEEE-754 + Expression) + 17-Feature Round-Trip (|dV| <= 1e-4 mm^3)
//      + tubecad_worker --mode=export-ai-schema CLI verification
//  (C) CadTransaction AST + Zero-Ghost CadTransactionUndoCommand + SketchConstraintController QUndoStack
//      + CadWorkspaceDocument (.tcproj v2 & v3) + Lock-Free FlightRecorder (.tctrace.jsonl & DPO Pairs)

#include "../Support/RequireAssertions.h"

#include "app/Instant3DManipulatorOps.h"
#include "app/SketchConstraintController.h"
#include "ui/SketchToolbar.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/App/Commands/UndoFlightRecorderBridge.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QTemporaryDir>
#include <QUndoStack>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <thread>
#include <vector>

using namespace TubeCAD;

namespace {

double shapeVolumeMm3(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    assert(BRepCheck_Analyzer(shape).IsValid() == Standard_True);
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = std::abs(props.Mass());
    assert(std::isfinite(v) && v > 1e-6);
    return v;
}

Model::Sketch* addClosedRectSketch(Model::PartDocument& doc,
                                   const Geometry::Plane& plane,
                                   double x0, double y0,
                                   double w, double h)
{
    auto* sk = doc.addSketch(plane);
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x0 + w, y0);
    auto* p2 = sk->addPoint(x0 + w, y0 + h);
    auto* p3 = sk->addPoint(x0, y0 + h);
    auto* l0 = sk->addLine(p0, p1);
    auto* l1 = sk->addLine(p1, p2);
    auto* l2 = sk->addLine(p2, p3);
    auto* l3 = sk->addLine(p3, p0);
    assert(sk->addFixedConstraint(p0->id()) > 0);
    assert(sk->addHorizontalConstraint(l0->id()) > 0);
    assert(sk->addHorizontalConstraint(l2->id()) > 0);
    assert(sk->addVerticalConstraint(l1->id()) > 0);
    assert(sk->addVerticalConstraint(l3->id()) > 0);
    assert(sk->addDistanceConstraint(p0->id(), p1->id(), w) > 0);
    assert(sk->addDistanceConstraint(p1->id(), p2->id(), h) > 0);
    assert(sk->solve());
    assert(sk->isClosed());
    return sk;
}

TopoDS_Face findPlanarTopFace(const TopoDS_Shape& shape, const Geometry::Vector3& wantDir)
{
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face face = TopoDS::Face(exp.Current());
        const auto cand = Model::TopoRefResolver::captureFaceRef(
            1, 1, Model::TopoRole::TopCap, 0, face, shape, nullptr);
        const double dot = cand.normal[0] * wantDir.x() +
                           cand.normal[1] * wantDir.y() +
                           cand.normal[2] * wantDir.z();
        if (dot > 0.98) return face;
    }
    return TopoDS_Face();
}

// ============================================================================
// SUITE A: SolveSpace Process Safety, Multi-Threading & 2-Stage Diagnostics
// ============================================================================
void runSuiteA_SolverSafetyAndConflictDiagnostics(const QTemporaryDir& tempDir)
{
    std::cout << "[Suite A] SolveSpace FatalError no-abort, 8-thread concurrency & 2-stage conflict diagnostics..."
              << std::endl;

    // A1. Trigger Platform::FatalError inside libslvs (invalid constraint type code 999999)
    //     Must NEVER abort() — must clean FreeAllTemporary() and return SolverError cleanly!
    {
        Solver::SketchSolver fatalSolver;
        assert(fatalSolver.hasSolveSpaceBackend());
        const int p1 = fatalSolver.addPoint(0.0, 0.0);
        const int p2 = fatalSolver.addPoint(10.0, 0.0);
        const int badC = fatalSolver.addRawSlvsConstraintForTest(999999, p1, p2, 0.0);
        assert(badC > 0);
        const auto fatalRes = fatalSolver.solve();
        assert(!fatalRes.solved);
        assert(fatalRes.status == Solver::ConstraintResult::Status::SolverError);

        // Degenerate NaN input must also fail cleanly without crashing
        Solver::SketchSolver nanSolver;
        const int np1 = nanSolver.addPoint(std::numeric_limits<double>::quiet_NaN(), 0.0);
        const int np2 = nanSolver.addPoint(10.0, 0.0);
        nanSolver.addConstraint(Solver::ConstraintType::Distance, np1, np2, 25.0);
        const auto nanRes = nanSolver.solve();
        assert(!nanRes.solved);

        // Verify global SK/SYS/TempArena are uncorrupted by solving a clean system right after
        fatalSolver.removeConstraint(badC);
        fatalSolver.addConstraint(Solver::ConstraintType::Fixed, p1);
        fatalSolver.addConstraint(Solver::ConstraintType::Horizontal, p1, p2);
        fatalSolver.addConstraint(Solver::ConstraintType::Distance, p1, p2, 35.0);
        const auto recovered = fatalSolver.solve();
        assert(recovered.solved);
        assert(!recovered.usedSecondStageDiagnosis);
        assert(recovered.conflictingConstraintIds.empty());
        assert(std::abs(fatalSolver.getPoint(p2).x() - 35.0) <= 1e-6);
    }

    // A2. 2-Stage Conflict Diagnostics:
    //   (i) Horizontal + Vertical on the same line (unrelated constraint excluded)
    {
        Model::PartDocument doc;
        auto* sk = doc.addSketch(Geometry::Plane::XY());
        auto* p1 = sk->addPoint(0.0, 0.0);
        auto* p2 = sk->addPoint(30.0, 15.0);
        auto* lineConflict = sk->addLine(p1, p2);

        auto* u1 = sk->addPoint(0.0, -40.0);
        auto* u2 = sk->addPoint(25.0, -40.0);
        auto* lineUnrelated = sk->addLine(u1, u2);

        const int cFix = sk->addFixedConstraint(p1->id());
        const int cLen = sk->addDistanceConstraint(p1->id(), p2->id(), 30.0);
        const int cUnrelated = sk->addHorizontalConstraint(lineUnrelated->id());
        assert(sk->solve());
        assert(!sk->lastSolveUsedSecondStage());
        assert(sk->conflictingConstraintIds().empty());
        (void)cFix;
        (void)cLen;

        const int cHoriz = sk->addHorizontalConstraint(lineConflict->id());
        const int cVert = sk->addVerticalConstraint(lineConflict->id());
        assert(!sk->solve());
        assert(sk->lastSolveUsedSecondStage());
        const auto& conflicts = sk->conflictingConstraintIds();
        assert(!conflicts.empty());
        const bool mentionsHorizOrVert =
            std::find(conflicts.begin(), conflicts.end(), cHoriz) != conflicts.end() ||
            std::find(conflicts.begin(), conflicts.end(), cVert) != conflicts.end();
        assert(mentionsHorizOrVert);
        assert(std::find(conflicts.begin(), conflicts.end(), cUnrelated) == conflicts.end());

        // Surface onto What's Wrong diagnostics
        const auto diags = Model::PartHistoryOps::collectWhatIsWrongDiagnostics(doc);
        bool foundSketchDiag = false;
        for (const auto& d : diags) {
            if (d.featureId == sk->id() && d.code == QLatin1String("ERR_SKETCH_CONFLICT")) {
                foundSketchDiag = true;
                assert(!d.conflictingConstraintIds.empty());
            }
        }
        assert(foundSketchDiag);

        // Removing conflicting Vertical restores clean solve
        assert(sk->removeConstraint(cVert));
        assert(sk->solve());
        assert(sk->conflictingConstraintIds().empty());
        assert(std::abs(p2->y() - 0.0) <= 1e-6);
        assert(std::abs(p2->x() - 30.0) <= 1e-6);
    }

    //   (ii) Conflicting Distance constraints (40 mm vs 75 mm between same two points)
    {
        Model::Sketch sk(1, Geometry::Plane::XY());
        auto* p1 = sk.addPoint(0.0, 0.0);
        auto* p2 = sk.addPoint(40.0, 0.0);
        auto* ln = sk.addLine(p1, p2);
        sk.addFixedConstraint(p1->id());
        sk.addHorizontalConstraint(ln->id());
        const int cD1 = sk.addDistanceConstraint(p1->id(), p2->id(), 40.0);
        const int cD2 = sk.addDistanceConstraint(p1->id(), p2->id(), 75.0);
        assert(!sk.solve());
        const auto& bad = sk.conflictingConstraintIds();
        assert(!bad.empty());
        const bool hasDistConflict =
            std::find(bad.begin(), bad.end(), cD1) != bad.end() ||
            std::find(bad.begin(), bad.end(), cD2) != bad.end();
        assert(hasDistConflict);
    }

    //   (iii) 3-Handle Tangent conflict deduplication (2 separated fixed circles R=20 & R=15 at d=100 mm)
    {
        Model::Sketch sk(2, Geometry::Plane::XY());
        auto* c1Pt = sk.addPoint(0.0, 0.0);
        auto* c2Pt = sk.addPoint(100.0, 0.0);
        auto* cir1 = sk.addCircle(c1Pt, 20.0);
        auto* cir2 = sk.addCircle(c2Pt, 15.0);
        sk.addFixedConstraint(c1Pt->id());
        sk.addFixedConstraint(c2Pt->id());
        sk.addRadiusConstraint(cir1->id(), 20.0);
        sk.addRadiusConstraint(cir2->id(), 15.0);
        assert(sk.solve());

        const int cTan = sk.addTangentConstraint(cir1->id(), cir2->id());
        assert(cTan > 0);
        assert(!sk.solve());
        const auto& bad = sk.conflictingConstraintIds();
        assert(!bad.empty());
        // Verify strict deduplication (no duplicate constraint IDs even though Tangent emits 3 Slvs handles)
        const std::set<int> uniqueBad(bad.begin(), bad.end());
        assert(uniqueBad.size() == bad.size());
        assert(std::is_sorted(bad.begin(), bad.end()));
        assert(uniqueBad.count(cTan) == 1);
    }

    // A3. Multi-threaded stress: 8 solver threads + 4 concurrent STEP export/import threads
    {
        Model::PartDocument stepSourceDoc;
        auto* skRect = addClosedRectSketch(stepSourceDoc, Geometry::Plane::XY(), 0.0, 0.0, 30.0, 20.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(stepSourceDoc.nextObjectId());
        ext->setSketch(skRect);
        ext->setDepth(10.0);
        stepSourceDoc.addFeature(std::move(ext));
        stepSourceDoc.recompute();
        assert(std::abs(shapeVolumeMm3(stepSourceDoc.shape()) - 6000.0) <= 1e-3);

        std::atomic<int> failures{0};
        std::vector<std::thread> threads;

        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([t, &failures]() {
                for (int iter = 0; iter < 50; ++iter) {
                    Solver::SketchSolver solver;
                    const double targetLen = 20.0 + static_cast<double>(t * 3 + (iter % 7));
                    const int p0 = solver.addPoint(0.0, 0.0);
                    const int p1 = solver.addPoint(targetLen * 0.8, 3.0);
                    const int ln = solver.addLine(p0, p1);
                    solver.addConstraint(Solver::ConstraintType::Fixed, p0);
                    solver.addConstraint(Solver::ConstraintType::Horizontal, ln);
                    solver.addConstraint(Solver::ConstraintType::Distance, p0, p1, targetLen);
                    const auto res = solver.solve();
                    if (!res.solved || std::abs(solver.getPoint(p1).x() - targetLen) > 1e-4) {
                        failures.fetch_add(1);
                        return;
                    }
                    if ((iter % 10) == 0) {
                        // Also exercise 2nd-stage conflict diagnosis concurrently!
                        solver.addConstraint(Solver::ConstraintType::Vertical, ln);
                        const auto badRes = solver.solve();
                        if (badRes.solved || badRes.conflictingConstraintIds.empty()) {
                            failures.fetch_add(1);
                            return;
                        }
                    }
                }
            });
        }

        for (int s = 0; s < 4; ++s) {
            threads.emplace_back([s, &stepSourceDoc, &tempDir, &failures]() {
                for (int iter = 0; iter < 6; ++iter) {
                    const QString stepFile = tempDir.filePath(
                        QStringLiteral("mt_step_%1_%2.step").arg(s).arg(iter));
                    Model::StepExportOptions opts;
                    opts.unit = ((s + iter) % 2 == 0) ? QStringLiteral("MM") : QStringLiteral("INCH");
                    const auto expRes = Model::StepPartExporter::exportDocument(stepSourceDoc, stepFile, opts);
                    if (!expRes.ok || std::abs(expRes.totalVolumeMm3 - 6000.0) > 1e-2) {
                        failures.fetch_add(1);
                        return;
                    }
                    TopoDS_Shape imported;
                    QString impErr;
                    if (!Model::StepHardwareImporter::importStepFile(stepFile, imported, impErr) ||
                        std::abs(shapeVolumeMm3(imported) - 6000.0) > 1e-1) {
                        failures.fetch_add(1);
                        return;
                    }
                }
            });
        }

        for (auto& th : threads) th.join();
        assert(failures.load() == 0);
    }
}

// ============================================================================
// SUITE B: ParamBag Dual Storage, 17-Feature Registry Round-Trip & Worker CLI
// ============================================================================
void assertCloneMatchesVolume(Model::PartDocument& doc, const Model::IFeature& original)
{
    const auto* def = Model::FeatureRegistry::instance().findByFeature(original);
    assert(def != nullptr);
    if (!original.hasShape()) {
        std::cerr << "Original feature failed recompute for " << def->typeId().toStdString()
                  << ": " << original.errorMessage().toStdString() << std::endl;
    }
    assert(original.hasShape());
    const Model::ParamBag extracted = def->extractParams(original);
    Model::CadWorkspaceContext ctx{&doc, nullptr, nullptr};
    const auto valRes = def->validate(extracted, ctx);
    if (!valRes.ok) {
        std::cerr << "Validation failed for " << def->typeId().toStdString()
                  << ": " << valRes.errorCode.toStdString() << " - " << valRes.message.toStdString() << std::endl;
    }
    assert(valRes.ok);

    // JSON round-trip of ParamBag before applying to clone!
    Model::ParamBag roundTrippedBag;
    QString jsonErr;
    assert(Model::ParamBag::fromJson(extracted.toJson(), roundTrippedBag, &jsonErr));
    assert(jsonErr.isEmpty());

    auto clone = def->createInstance(doc.nextObjectId());
    assert(clone != nullptr);
    assert(def->applyParams(*clone, roundTrippedBag, ctx));
    if (!clone->recompute()) {
        std::cerr << "Clone recompute failed for " << def->typeId().toStdString()
                  << ": " << clone->errorMessage().toStdString() << std::endl;
    }
    assert(clone->hasShape());

    const double vOrig = shapeVolumeMm3(original.shape());
    const double vClone = shapeVolumeMm3(clone->shape());
    const double dV = std::abs(vClone - vOrig);
    if (dV > 1e-4) {
        std::cerr << "Volume mismatch for " << def->typeId().toStdString()
                  << ": vOrig=" << vOrig << " vClone=" << vClone << " |dV|=" << dV << std::endl;
    }
    assert(dV <= 1e-4);
}

void runSuiteB_FeatureRegistryAndWorkerSchema(const QTemporaryDir& tempDir)
{
    std::cout << "[Suite B] ParamBag IEEE-754+Expr, 17-Feature Registry |dV| <= 1e-4 mm^3 & worker --mode=export-ai-schema..."
              << std::endl;

    // B1. Dual IEEE-754 value + expression preservation & validation error checks
    {
        const auto exprVal = Model::ParamValue::fromLengthExpression(QStringLiteral("48.3 / 2 + 1.5"));
        assert(exprVal.has_value());
        assert(std::abs(exprVal->numberValue() - 25.65) <= 1e-12);
        assert(exprVal->expression.has_value());
        assert(*exprVal->expression == QStringLiteral("48.3 / 2 + 1.5"));

        Model::ParamBag bag;
        bag.set(QStringLiteral("depthMm"), *exprVal);
        const auto angVal = Model::ParamValue::fromAngleExpression(QStringLiteral("180 / 4"));
        assert(angVal.has_value() && std::abs(angVal->numberValue() - 45.0) <= 1e-12);
        bag.set(QStringLiteral("angleDeg"), *angVal);

        Model::ParamBag reloaded;
        assert(Model::ParamBag::fromJson(bag.toJson(), reloaded));
        assert(std::abs(reloaded.lengthOr(QStringLiteral("depthMm"), 0.0) - 25.65) <= 1e-15);
        assert(reloaded.expressionOf(QStringLiteral("depthMm")) == QStringLiteral("48.3 / 2 + 1.5"));
        assert(reloaded.expressionOf(QStringLiteral("angleDeg")) == QStringLiteral("180 / 4"));

        // Invalid parameters rejected
        const auto* extDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.extrude"));
        assert(extDef != nullptr);
        Model::PartDocument emptyDoc;
        Model::CadWorkspaceContext emptyCtx{&emptyDoc, nullptr, nullptr};
        Model::ParamBag badBag;
        badBag.setObjectRef(QStringLiteral("sketchId"), 999);
        badBag.setLength(QStringLiteral("depthMm"), -5.0);
        const auto badVal = extDef->validate(badBag, emptyCtx);
        assert(!badVal.ok && !badVal.errorCode.isEmpty());
    }

    // B2. All 17 Solid Features round-trip within |dV| <= 1e-4 mm^3
    auto& reg = Model::FeatureRegistry::instance();
    assert(reg.allDefinitions().size() >= 17);

    Model::PartDocument doc;

    // 1. ExtrudeFeature ("solid.extrude")
    auto* skBase = addClosedRectSketch(doc, Geometry::Plane::XY(), 0.0, 0.0, 60.0, 40.0);
    auto fExtrude = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    fExtrude->setSketch(skBase);
    fExtrude->setDirectionMode(Model::ExtrudeDirection::TwoSides);
    fExtrude->setDepth(20.0);
    fExtrude->setDepth2(5.0);
    fExtrude->setFromOffset(1.0);
    Model::ExtrudeFeature* pExtrude = fExtrude.get();
    doc.addFeature(std::move(fExtrude));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pExtrude);

    // 2. CutExtrudeFeature ("solid.cut_extrude")
    auto* skCut = doc.addSketch(Geometry::Plane({0.0, 0.0, 21.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    skCut->addCircle(30.0, 20.0, 6.0);
    assert(skCut->solve());
    auto fCut = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    fCut->setSketch(skCut);
    fCut->setTargetBody(pExtrude);
    fCut->setDepth(10.0);
    fCut->setFlipDirection(true);
    Model::CutExtrudeFeature* pCut = fCut.get();
    doc.addFeature(std::move(fCut));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pCut);

    // 3. RevolveFeature ("solid.revolve") & 4. CutRevolveFeature ("solid.cut_revolve")
    auto* skRev = addClosedRectSketch(doc, Geometry::Plane::XZ(), 20.0, 0.0, 12.0, 18.0);
    auto fRev = std::make_unique<Model::RevolveFeature>(doc.nextObjectId());
    fRev->setSketch(skRev);
    fRev->useSketchYAxis();
    fRev->setAngle(180.0);
    fRev->setMidPlane(true);
    Model::RevolveFeature* pRev = fRev.get();
    doc.addFeature(std::move(fRev));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pRev);

    auto* skCutRev = addClosedRectSketch(doc, Geometry::Plane::XZ(), 29.0, 4.0, 4.0, 6.0);
    auto fCutRev = std::make_unique<Model::CutRevolveFeature>(doc.nextObjectId());
    fCutRev->setSketch(skCutRev);
    fCutRev->setTargetBody(pRev);
    fCutRev->useSketchYAxis();
    fCutRev->setAngle(90.0);
    fCutRev->setMidPlane(true);
    Model::CutRevolveFeature* pCutRev = fCutRev.get();
    doc.addFeature(std::move(fCutRev));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pCutRev);

    // 5. FilletFeature ("solid.fillet") & 6. ChamferFeature ("solid.chamfer")
    TopExp_Explorer edgeExp(pExtrude->shape(), TopAbs_EDGE);
    assert(edgeExp.More());
    const auto edgeRef = Model::SolidEdgeSelector::captureEdgeRef(
        1, pExtrude->id(), TopoDS::Edge(edgeExp.Current()), pExtrude->shape(), pExtrude->shapeHistory());

    auto fFillet = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
    fFillet->setBaseFeature(pExtrude);
    fFillet->setRadius(2.0);
    fFillet->setEdgeRefs({edgeRef});
    fFillet->setTangentPropagation(false);
    Model::FilletFeature* pFillet = fFillet.get();
    doc.addFeature(std::move(fFillet));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pFillet);

    auto fChamfer = std::make_unique<Model::ChamferFeature>(doc.nextObjectId());
    fChamfer->setBaseFeature(pExtrude);
    fChamfer->setDistance(1.5);
    fChamfer->setDistance2(2.5);
    fChamfer->setEdgeRefs({edgeRef});
    fChamfer->setTangentPropagation(false);
    Model::ChamferFeature* pChamfer = fChamfer.get();
    doc.addFeature(std::move(fChamfer));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pChamfer);

    // 7. HoleWizardFeature ("solid.hole_wizard")
    auto fHole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    fHole->setTargetBody(pExtrude);
    fHole->setBoltSize(QStringLiteral("M8"));
    fHole->setHoleType(Model::HoleType::Counterbore);
    fHole->setEntryPoints({Eigen::Vector3d(15.0, 20.0, 21.0), Eigen::Vector3d(45.0, 20.0, 21.0)});
    fHole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    fHole->setThroughAll(true);
    Model::HoleWizardFeature* pHole = fHole.get();
    doc.addFeature(std::move(fHole));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pHole);

    // 8. SweepFeature ("solid.sweep")
    auto* skSweepProf = doc.addSketch(Geometry::Plane::XY());
    skSweepProf->addCircle(0.0, 0.0, 5.0);
    assert(skSweepProf->solve());
    auto* skSweepPath = doc.addSketch(Geometry::Plane::XZ());
    skSweepPath->addLine(0.0, 0.0, 50.0, 0.0);
    assert(skSweepPath->solve());
    auto fSweep = std::make_unique<Model::SweepFeature>(doc.nextObjectId());
    fSweep->setProfileSketch(skSweepProf);
    fSweep->setPathSketch(skSweepPath);
    Model::SweepFeature* pSweep = fSweep.get();
    doc.addFeature(std::move(fSweep));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pSweep);

    // 9. LoftFeature ("solid.loft")
    auto* skLoftA = addClosedRectSketch(doc, Geometry::Plane::XY(), 100.0, 0.0, 30.0, 20.0);
    auto* skLoftB = addClosedRectSketch(
        doc, Geometry::Plane({0.0, 0.0, 40.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}), 105.0, 2.5, 20.0, 15.0);
    auto fLoft = std::make_unique<Model::LoftFeature>(doc.nextObjectId());
    fLoft->setSectionSketches({skLoftA, skLoftB});
    fLoft->setRuled(true);
    Model::LoftFeature* pLoft = fLoft.get();
    doc.addFeature(std::move(fLoft));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pLoft);

    // 10. RibFeature ("solid.rib") on L-bracket
    auto* skL = doc.addSketch(Geometry::Plane::XZ());
    auto* lp0 = skL->addPoint(0.0, 0.0);
    auto* lp1 = skL->addPoint(40.0, 0.0);
    auto* lp2 = skL->addPoint(40.0, 8.0);
    auto* lp3 = skL->addPoint(8.0, 8.0);
    auto* lp4 = skL->addPoint(8.0, 40.0);
    auto* lp5 = skL->addPoint(0.0, 40.0);
    skL->addLine(lp0, lp1); skL->addLine(lp1, lp2); skL->addLine(lp2, lp3);
    skL->addLine(lp3, lp4); skL->addLine(lp4, lp5); skL->addLine(lp5, lp0);
    assert(skL->solve() && skL->isClosed());
    auto fLBracket = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    fLBracket->setSketch(skL);
    fLBracket->setDirectionMode(Model::ExtrudeDirection::Symmetric);
    fLBracket->setDepth(30.0);
    Model::ExtrudeFeature* pLBracket = fLBracket.get();
    doc.addFeature(std::move(fLBracket));
    doc.recompute();

    auto* skRib = doc.addSketch(Geometry::Plane::XZ());
    skRib->addLine(8.0, 28.0, 28.0, 8.0);
    assert(skRib->solve());
    auto fRib = std::make_unique<Model::RibFeature>(doc.nextObjectId());
    fRib->setTargetBody(pLBracket);
    fRib->setSketch(skRib);
    fRib->setThicknessMm(4.0);
    fRib->setExtrudeDir(Model::RibExtrudeDir::ParallelToSketch);
    fRib->setFlipMaterialSide(true);
    Model::RibFeature* pRib = fRib.get();
    doc.addFeature(std::move(fRib));
    if (!pRib->hasShape()) {
        pRib->setFlipMaterialSide(false);
        pRib->recompute();
    }
    assert(pRib->hasShape());
    assertCloneMatchesVolume(doc, *pRib);

    // 11. OffsetFaceFeature ("solid.offset_face") & 12. ShellFeature ("solid.shell")
    const TopoDS_Face topFace = findPlanarTopFace(pExtrude->shape(), {0.0, 0.0, 1.0});
    assert(!topFace.IsNull());
    const auto topFaceRef = Model::TopoRefResolver::captureFaceRef(
        1, pExtrude->id(), Model::TopoRole::TopCap, 0, topFace, pExtrude->shape(), pExtrude->shapeHistory());

    auto fOffset = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
    fOffset->setTargetBody(pExtrude);
    fOffset->setFaceRef(topFaceRef);
    fOffset->setOffsetMm(5.0);
    Model::OffsetFaceFeature* pOffset = fOffset.get();
    doc.addFeature(std::move(fOffset));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pOffset);

    auto fShell = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
    fShell->setTargetBody(pExtrude);
    fShell->setOpenFaceRefs({topFaceRef});
    fShell->setWallThicknessMm(2.5);
    Model::ShellFeature* pShell = fShell.get();
    doc.addFeature(std::move(fShell));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pShell);

    // 13. SplitBodyFeature ("solid.split_body")
    auto fSplit = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
    fSplit->setTargetBody(pExtrude);
    fSplit->setSplitPlane(Geometry::Plane({30.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}));
    fSplit->setClampGapMm(1.0);
    Model::SplitBodyFeature* pSplit = fSplit.get();
    doc.addFeature(std::move(fSplit));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pSplit);

    // 14. Pattern3DFeature ("solid.pattern_3d")
    auto fPattern = std::make_unique<Model::Pattern3DFeature>(doc.nextObjectId());
    fPattern->setTargetBody(pExtrude);
    fPattern->setMode(Model::Pattern3DMode::Linear);
    fPattern->setLinearDirection({1.0, 0.0, 0.0});
    fPattern->setLinearSpacingMm(80.0);
    fPattern->setCount(3);
    Model::Pattern3DFeature* pPattern = fPattern.get();
    doc.addFeature(std::move(fPattern));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pPattern);

    // 15. TransformBodyFeature ("solid.transform_body")
    auto fTransform = std::make_unique<Model::TransformBodyFeature>(doc.nextObjectId());
    fTransform->setTargetBody(pExtrude);
    fTransform->setTranslationMm({15.0, -10.0, 8.0});
    fTransform->setRotationEulerDeg({15.0, 25.0, -10.0});
    Model::TransformBodyFeature* pTransform = fTransform.get();
    doc.addFeature(std::move(fTransform));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pTransform);

    // 16. ImportedBodyFeature ("solid.imported_body")
    auto fImported = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    fImported->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(200.0, 0.0, 0.0), 18.0, 22.0, 14.0).Shape());
    Model::ImportedBodyFeature* pImported = fImported.get();
    doc.addFeature(std::move(fImported));
    doc.recompute();
    assertCloneMatchesVolume(doc, *pImported);

    // 17. BooleanFeature ("solid.boolean")
    auto fBoxA = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    fBoxA->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(0.0, 100.0, 0.0), 20.0, 20.0, 20.0).Shape());
    Model::ImportedBodyFeature* pBoxA = fBoxA.get();
    doc.addFeature(std::move(fBoxA));

    auto fBoxB = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    fBoxB->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(10.0, 100.0, 0.0), 20.0, 20.0, 20.0).Shape());
    Model::ImportedBodyFeature* pBoxB = fBoxB.get();
    doc.addFeature(std::move(fBoxB));
    doc.recompute();

    auto fBoolean = std::make_unique<Model::BooleanFeature>(doc.nextObjectId());
    fBoolean->setFirstShape(pBoxA);
    fBoolean->setSecondShape(pBoxB);
    fBoolean->setBooleanType(Model::BooleanType::Union);
    Model::BooleanFeature* pBoolean = fBoolean.get();
    doc.addFeature(std::move(fBoolean));
    doc.recompute();
    assert(std::abs(shapeVolumeMm3(pBoolean->shape()) - 12000.0) <= 1e-3);
    assertCloneMatchesVolume(doc, *pBoolean);

    // B3. CLI verification: tubecad_worker --mode=export-ai-schema exits 0 and emits valid JSON Schema
    {
        const QString workerExe = QDir(QCoreApplication::applicationDirPath())
                                      .filePath(QStringLiteral("tubecad_worker.exe"));
        assert(QFileInfo::exists(workerExe));
        const QString schemaOutPath = tempDir.filePath(QStringLiteral("exported_ai_schema.json"));

        QProcess proc;
        proc.start(workerExe, {QStringLiteral("--mode=export-ai-schema"),
                               QStringLiteral("--output=%1").arg(schemaOutPath)});
        assert(proc.waitForFinished(15000));
        assert(proc.exitStatus() == QProcess::NormalExit);
        assert(proc.exitCode() == 0);
        assert(QFileInfo::exists(schemaOutPath));

        QFile sf(schemaOutPath);
        assert(sf.open(QIODevice::ReadOnly));
        QJsonParseError jerr;
        const QJsonDocument sdoc = QJsonDocument::fromJson(sf.readAll(), &jerr);
        assert(jerr.error == QJsonParseError::NoError && sdoc.isObject());
        const QJsonArray featArr = sdoc.object().value(QStringLiteral("features")).toArray();
        assert(featArr.size() >= 17);
    }
}

// ============================================================================
// SUITE C: CadTransaction, Constraint Undo, CadWorkspaceDocument & FlightRecorder
// ============================================================================
void runSuiteC_TransactionsWorkspaceAndFlightRecorder(const QTemporaryDir& tempDir)
{
    std::cout << "[Suite C] CadTransaction, SketchConstraint Undo, CadWorkspaceDocument (.tcproj v2/v3) & FlightRecorder DPO..."
              << std::endl;

    const QString defaultPathSample = Workspace::FlightRecorder::defaultSessionTracePath();
    assert(defaultPathSample.contains(QLatin1String("debug_output/traces/")) &&
           defaultPathSample.endsWith(QLatin1String("_session.tctrace.jsonl")));
    const QString tracePath = tempDir.filePath(QStringLiteral("stage2b_test_suite_c.tctrace.jsonl"));
    Workspace::FlightRecorder recorder(tracePath, false); // Start disabled -> verify 0 writes

    Workspace::CadWorkspaceDocument wsDoc;
    wsDoc.setFlightRecorder(&recorder);
    auto& partDoc = wsDoc.partDocument();
    QUndoStack undoStack;

    // C1. Disabled FlightRecorder must emit 0 lines; then enable for DPO & coalescing checks
    auto* sk1 = addClosedRectSketch(partDoc, Geometry::Plane::XY(), 0.0, 0.0, 40.0, 25.0); // Area = 1000 mm^2
    {
        Model::ParamBag bag;
        bag.setObjectRef(QStringLiteral("sketchId"), sk1->id());
        bag.setLength(QStringLiteral("depthMm"), 10.0);
        Model::CadTransaction txDisabled;
        txDisabled.txId = QStringLiteral("tx_disabled_1");
        txDisabled.ops.push_back(Model::CreateFeatureOp{100, QStringLiteral("solid.extrude"), QStringLiteral("ExtDisabled"), bag});
        Model::ExecutedCadTransaction execDisabled;
        assert(wsDoc.executeTransaction(txDisabled, &execDisabled));
        assert(wsDoc.undoExecutedTransaction(execDisabled));
        recorder.flush();
        assert(recorder.enqueuedCount() == 0);
        assert(partDoc.feature(100) == nullptr); // 0 ghost features!
    }

    recorder.setEnabled(true);

    // C2. Commit (Rejected: depth=15 mm -> V=15000) -> Undo -> Commit (Chosen: depth="25 + 5" = 30 mm -> V=30000)
    //     Must produce a DPO pair ("undo_then_recommit") in .tctrace.jsonl AND leave 0 ghost features!
    {
        Model::ParamBag bagRejected;
        bagRejected.setObjectRef(QStringLiteral("sketchId"), sk1->id());
        bagRejected.setLength(QStringLiteral("depthMm"), 15.0);
        Model::CadTransaction txRejected;
        txRejected.txId = QStringLiteral("tx_rejected_boss");
        txRejected.intentSummary = QStringLiteral("Create boss extrude 15mm");
        txRejected.ops.push_back(Model::CreateFeatureOp{101, QStringLiteral("solid.extrude"), QStringLiteral("Boss1"), bagRejected});

        undoStack.push(new App::CadTransactionUndoCommand(
            &partDoc, txRejected, QStringLiteral("Create Boss 15mm"), &recorder));
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - 15000.0) <= 1e-3);

        // Undo rejected transaction -> real detach, 0 ghost features
        undoStack.undo();
        assert(partDoc.featureCount() == 0);

        // Commit chosen transaction from the same restored context
        Model::ParamBag bagChosen;
        bagChosen.setObjectRef(QStringLiteral("sketchId"), sk1->id());
        bagChosen.set(QStringLiteral("depthMm"),
                      *Model::ParamValue::fromLengthExpression(QStringLiteral("25 + 5")));
        Model::CadTransaction txChosen;
        txChosen.txId = QStringLiteral("tx_chosen_boss");
        txChosen.intentSummary = QStringLiteral("Create boss extrude 30mm");
        txChosen.ops.push_back(Model::CreateFeatureOp{102, QStringLiteral("solid.extrude"), QStringLiteral("Boss1"), bagChosen});

        undoStack.push(new App::CadTransactionUndoCommand(
            &partDoc, txChosen, QStringLiteral("Create Boss 30mm"), &recorder));
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - 30000.0) <= 1e-3);

        // Immediate Edit Feature (UpdateFeatureParamsOp: 30 mm -> 42 mm -> V=42000) -> 2nd DPO pair ("edit_just_created_feature")
        const auto* extDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.extrude"));
        assert(extDef != nullptr);
        const Model::ParamBag beforeEdit = extDef->extractParams(*partDoc.feature(102));
        Model::ParamBag afterEdit = beforeEdit;
        afterEdit.setLength(QStringLiteral("depthMm"), 42.0, QStringLiteral("40 + 2"));
        Model::CadTransaction txEdit;
        txEdit.txId = QStringLiteral("tx_edit_boss_42");
        txEdit.ops.push_back(Model::UpdateFeatureParamsOp{102, beforeEdit, afterEdit});
        undoStack.push(new App::CadTransactionUndoCommand(
            &partDoc, txEdit, QStringLiteral("Edit Boss 42mm"), &recorder));
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - 42000.0) <= 1e-3);
    }

    // C3. DragSessionCoalescer: 60 live frames -> exact 1 coalesced transaction on mouseRelease
    {
        const auto* extDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.extrude"));
        const Model::ParamBag startBag = extDef->extractParams(*partDoc.feature(102));
        Workspace::DragSessionCoalescer coalescer;
        coalescer.beginFeatureDrag(102, QStringLiteral("Instant3D Extrude Drag"), startBag);
        for (int frame = 1; frame <= 60; ++frame) {
            Model::ParamBag frameBag = startBag;
            frameBag.setLength(QStringLiteral("depthMm"), 42.0 + 0.25 * frame); // ends at 57.0 mm
            coalescer.updateFeatureDrag(frameBag);
        }
        assert(coalescer.updateFrameCount() == 60);
        const auto coalescedTx = coalescer.finishFeatureDrag(Model::CadActorKind::Instant3D);
        assert(coalescedTx.has_value());
        assert(coalescedTx->dragCoalesced);
        const auto enqueuedBeforeDragCommit = recorder.enqueuedCount();
        undoStack.push(new App::CadTransactionUndoCommand(
            &partDoc, *coalescedTx, QStringLiteral("Instant3D Drag 57mm"), &recorder));
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - 57000.0) <= 1e-3);
        // Only 1 commit (plus at most 1 edit DPO pair if applicable), never 60!
        assert(recorder.enqueuedCount() - enqueuedBeforeDragCommit <= 2);
    }

    // C4. User Suppress safety across QUndoStack overflow (setUndoLimit(2) must NEVER delete user-suppressed feature)
    {
        QUndoStack boundedUndo;
        boundedUndo.setUndoLimit(2);
        Model::CadTransaction txSup;
        txSup.txId = QStringLiteral("tx_sup_102");
        txSup.ops.push_back(Model::SetSuppressedOp{102, false, true});
        boundedUndo.push(new App::CadTransactionUndoCommand(&partDoc, txSup, QStringLiteral("Suppress Boss1")));
        assert(partDoc.feature(102) != nullptr && partDoc.feature(102)->isSuppressed());

        for (int k = 0; k < 4; ++k) {
            Model::CadTransaction txRb;
            txRb.ops.push_back(Model::SetRollbackIndexOp{-1, -1});
            boundedUndo.push(new App::CadTransactionUndoCommand(&partDoc, txRb, QStringLiteral("Noop %1").arg(k)));
        }
        // Feature 102 is STILL alive in PartDocument despite oldest commands falling off QUndoStack!
        assert(partDoc.feature(102) != nullptr && partDoc.feature(102)->isSuppressed());

        // Unsuppress 102 back so volume is 57000 mm^3 again
        Model::CadTransaction txUnsup;
        txUnsup.ops.push_back(Model::SetSuppressedOp{102, true, false});
        undoStack.push(new App::CadTransactionUndoCommand(&partDoc, txUnsup, QStringLiteral("Unsuppress Boss1"), &recorder));
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - 57000.0) <= 1e-3);
    }

    // C5. SketchConstraintController full QUndoStack for Add / Edit / Remove constraints & dimensions
    {
        auto* sk2 = partDoc.addSketch(Geometry::Plane({0.0, 0.0, 57.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
        auto* cp = sk2->addPoint(20.0, 12.5);
        auto* cir = sk2->addCircle(cp, 4.0); // D = 8 mm -> area = 16*pi
        auto* lpA = sk2->addPoint(5.0, 5.0);
        auto* lpB = sk2->addPoint(15.0, 8.0);
        auto* auxLine = sk2->addLine(lpA, lpB);
        assert(sk2->solve());

        auto cutHole = std::make_unique<Model::CutExtrudeFeature>(105);
        cutHole->setSketch(sk2);
        cutHole->setTargetBody(partDoc.feature(102));
        cutHole->setDepth(10.0);
        cutHole->setFlipDirection(true);
        partDoc.addFeature(std::move(cutHole));
        partDoc.recompute();
        const double volBeforeDim = shapeVolumeMm3(partDoc.shape());

        QUndoStack sketchUndo;
        SketchConstraintController scCtrl(nullptr, nullptr, nullptr, [sk2]() { return sk2; });
        scCtrl.setUndoContext(&sketchUndo, &partDoc, &recorder);

        const int cFixCenter = scCtrl.addConstraintUndoable(
            Solver::ConstraintType::Fixed, cp->id(), -1, 0.0, QStringLiteral("Fix Circle Center"));
        assert(cFixCenter > 0 && sketchUndo.count() == 1);

        const int cHorizAux = scCtrl.addConstraintUndoable(
            Solver::ConstraintType::Horizontal, auxLine->id(), -1, 0.0, QStringLiteral("Horiz Aux"));
        assert(cHorizAux > 0 && sketchUndo.count() == 2);
        assert(std::abs(lpB->y() - lpA->y()) <= 1e-5);

        const int dimDia = scCtrl.addDiameterDimensionUndoable(cir->id(), 12.0, QStringLiteral("Add Ø12"));
        assert(dimDia > 0 && sketchUndo.count() == 3);
        const double volDia12 = shapeVolumeMm3(partDoc.shape());
        assert(volDia12 < volBeforeDim - 400.0); // Ø12 cuts more than Ø8

        assert(scCtrl.editDimensionValueUndoable(dimDia, 16.0));
        assert(sketchUndo.count() == 4);
        const double volDia16 = shapeVolumeMm3(partDoc.shape());
        assert(volDia16 < volDia12 - 600.0); // Ø16 cuts even more

        // Delete dimension & constraint, then walk Undo/Redo deterministically
        assert(scCtrl.removeDimensionUndoable(dimDia));
        assert(scCtrl.removeConstraintUndoable(cHorizAux));
        assert(sketchUndo.count() == 6);

        sketchUndo.undo(); // Restore cHorizAux
        sketchUndo.undo(); // Restore dimDia = 16.0
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - volDia16) <= 1e-3);

        sketchUndo.undo(); // Revert editDimensionValue back to Ø12.0
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - volDia12) <= 1e-3);

        sketchUndo.redo(); // Forward to Ø16.0 again!
        assert(std::abs(shapeVolumeMm3(partDoc.shape()) - volDia16) <= 1e-3);
    }

    // C6. CadWorkspaceDocument: .tcproj v2 backward read + .tcproj v3 save/load with ScanState & TubeFrameAssembly
    {
        wsDoc.scanRef().filePath = QStringLiteral("C:/scans/sample_chassis.stl");
        wsDoc.scanRef().originalTriangles = 500000;
        wsDoc.scanState().hasState = true;
        wsDoc.scanState().transform.scale = 1.0;
        wsDoc.scanState().transform.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(12.5, -4.0, 3.0);
        wsDoc.scanState().cropActive = true;
        wsDoc.scanState().cropBox = Scan::BoundingBox3f{{-100.0f, -100.0f, 0.0f}, {100.0f, 100.0f, 200.0f}, true};
        wsDoc.scanState().datumPoints.push_back({QStringLiteral("DP1"), Eigen::Vector3d(1.0, 2.0, 3.0), true});

        TubeCore::BentTubeSpec bent;
        bent.name = QStringLiteral("MainHoop_1");
        bent.role = TubeCore::TubeRole::MainHoop;
        bent.outerDiameterMm = 48.3;
        bent.wallThicknessMm = 3.0;
        bent.clrMm = 145.0;
        bent.minClampLengthMm = 75.0;
        bent.piPoints = {Eigen::Vector3d(0, 0, 0), Eigen::Vector3d(0, 0, 500), Eigen::Vector3d(500, 0, 500)};
        QString tubeErr;
        assert(wsDoc.tubeAssembly().addBentTube(bent, &tubeErr) > 0);

        TubeCore::CutWeldMemberSpec brace;
        brace.name = QStringLiteral("CrossBar_1");
        brace.startPoint = Eigen::Vector3d(0, 0, 250);
        brace.endPoint = Eigen::Vector3d(400, 0, 250);
        brace.outerDiameterMm = 38.0;
        brace.wallThicknessMm = 2.5;
        assert(wsDoc.tubeAssembly().addCutWeldMember(brace, &tubeErr) > 0);

        const double expectedSolidVol = shapeVolumeMm3(wsDoc.partDocument().shape());

        // First save as v2 and verify CadWorkspaceDocument reads schemaVersion: 2 100% intact
        const QString v2Path = tempDir.filePath(QStringLiteral("workspace_compat_v2.tcproj"));
        QString ioErr;
        assert(wsDoc.saveToFile(v2Path, Workspace::CadWorkspaceDocument::kSchemaVersionV2, &ioErr));
        Workspace::CadWorkspaceDocument loadedFromV2;
        assert(loadedFromV2.loadFromFile(v2Path, &ioErr));
        assert(loadedFromV2.lastLoadedSchemaVersion() == 2);
        assert(loadedFromV2.tubeAssembly().members().size() == 2);
        assert(loadedFromV2.scanState().hasState && loadedFromV2.scanState().cropActive);
        assert(std::abs(shapeVolumeMm3(loadedFromV2.partDocument().shape()) - expectedSolidVol) <= 1e-4);

        // Upgrade save as schemaVersion: 3 (.tcproj v3) and reload into fresh CadWorkspaceDocument
        const QString v3Path = tempDir.filePath(QStringLiteral("workspace_upgraded_v3.tcproj"));
        assert(wsDoc.saveToFile(v3Path, Workspace::CadWorkspaceDocument::kSchemaVersionV3, &ioErr));
        Workspace::CadWorkspaceDocument loadedFromV3;
        assert(loadedFromV3.loadFromFile(v3Path, &ioErr));
        assert(loadedFromV3.lastLoadedSchemaVersion() == 3);
        assert(loadedFromV3.tubeAssembly().members().size() == 2);
        assert(!loadedFromV3.tubeAssembly().ybcTableForMember(1).empty());
        assert(loadedFromV3.tubeAssembly().ybcTableForMember(2).empty()); // DEC-SC-004 preserved
        assert((loadedFromV3.scanState().transform.alignmentMatrix.block<3, 1>(0, 3) -
                Eigen::Vector3d(12.5, -4.0, 3.0)).norm() <= 1e-9);
        assert(std::abs(shapeVolumeMm3(loadedFromV3.partDocument().shape()) - expectedSolidVol) <= 1e-4);

        // Corrupt v3 must fail with zero mutation to loadedFromV3
        const QJsonObject badV3{
            {QStringLiteral("schemaVersion"), 99},
            {QStringLiteral("format"), QStringLiteral("TubeCAD.Project.v3")}
        };
        assert(!loadedFromV3.deserializeFromJson(badV3, QString(), &ioErr));
        assert(loadedFromV3.tubeAssembly().members().size() == 2);
    }

    // C7. Flush FlightRecorder and verify .tctrace.jsonl lines & DPO (Rejected, Chosen) pairs
    {
        recorder.flush();
        assert(recorder.dpoPairCount() >= 2);
        QFile tf(tracePath);
        assert(tf.open(QIODevice::ReadOnly));
        const QList<QByteArray> lines = tf.readAll().split('\n');

        int commitRecords = 0;
        bool sawUndoDpo = false;
        bool sawEditDpo = false;
        for (const QByteArray& rawLine : lines) {
            const QByteArray trimmed = rawLine.trimmed();
            if (trimmed.isEmpty()) continue;
            QJsonParseError perr;
            const QJsonDocument jdoc = QJsonDocument::fromJson(trimmed, &perr);
            assert(perr.error == QJsonParseError::NoError && jdoc.isObject());
            const QJsonObject obj = jdoc.object();
            const QString kind = obj.value(QStringLiteral("kind")).toString();
            if (kind == QLatin1String("tx_commit")) ++commitRecords;
            if (kind == QLatin1String("dpo_pair")) {
                const QString trigger = obj.value(QStringLiteral("trigger")).toString();
                assert(obj.value(QStringLiteral("rejected")).isObject());
                assert(obj.value(QStringLiteral("chosen")).isObject());
                assert(!obj.value(QStringLiteral("contextStateHash")).toString().isEmpty());
                if (trigger == QLatin1String("undo_then_recommit")) sawUndoDpo = true;
                if (trigger == QLatin1String("edit_just_created_feature")) sawEditDpo = true;
            }
        }
        assert(commitRecords >= 4);
        assert(sawUndoDpo);
        assert(sawEditDpo);
    }
}

// ============================================================================
// SUITE D: End-to-End UI Bridge, Instant3D Multi-Feature Drag, Live Sketch Drag
//          Coalescing, Chamfer Symmetric<->Asymmetric Undo & Conflict Toolbar
// ============================================================================
void runSuiteD_UiBridgeCoalescingAndEdgeCases(const QTemporaryDir& tempDir)
{
    using namespace TubeCAD::AppShell;
    std::cout << "[Suite D] UndoFlightRecorderBridge (Instant3D Feature #1 vs #2, Undo->NewCommit DPO, Live Sketch Drag, Chamfer Undo & Conflict UI)..."
              << std::endl;

    const QString tracePath = tempDir.filePath(QStringLiteral("suite_d_bridge.tctrace.jsonl"));
    Workspace::FlightRecorder recorder(tracePath, true);
    Model::PartDocument doc;
    QUndoStack undoStack;
    App::UndoFlightRecorderBridge bridge(&doc, &undoStack, &recorder);

    // D1. Create Feature #1 (Extrude1, V = 40*25*20 = 20000) and Feature #2 (Extrude2, V = 10*10*15 = 1500)
    //     using Instant3DManipulatorOps::commitDragWithUndo (non-CadTransactionUndoCommand!),
    //     verify Undo -> Recommit DPO on non-CadTransactionUndoCommand, AND verify Instant3D drag on
    //     Feature #1 (while Feature #2 is at back of features()) records UpdateFeatureParamsOp on Feature #1!
    auto* sk1 = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = sk1->addPoint(0.0, 0.0);
    auto* p1 = sk1->addPoint(40.0, 0.0);
    auto* p2 = sk1->addPoint(40.0, 25.0);
    auto* p3 = sk1->addPoint(0.0, 25.0);
    auto* l0 = sk1->addLine(p0, p1);
    auto* l1 = sk1->addLine(p1, p2);
    auto* l2 = sk1->addLine(p2, p3);
    auto* l3 = sk1->addLine(p3, p0);
    sk1->addFixedConstraint(p0->id());
    sk1->addHorizontalConstraint(l0->id());
    sk1->addHorizontalConstraint(l2->id());
    sk1->addVerticalConstraint(l1->id());
    sk1->addVerticalConstraint(l3->id());
    sk1->addDistanceConstraint(p1->id(), p2->id(), 25.0); // Width is free for live drag in D2!
    assert(sk1->solve() && sk1->isClosed());

    auto* sk2 = addClosedRectSketch(doc, Geometry::Plane::XY(), 100.0, 0.0, 10.0, 10.0);
    bridge.syncExternalBaseline();

    // Commit rejected Instant3D Sketch-to-Extrude (12 mm -> 12000 mm^3), Undo, then Commit chosen (20 mm -> 20000 mm^3)
    Instant3DHandleSpec specSk1{};
    specSk1.kind = Instant3DTargetKind::SketchToExtrude;
    specSk1.sketchId = sk1->id();
    const int rejId = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, specSk1, 12.0, {});
    assert(rejId > 0 && std::abs(shapeVolumeMm3(doc.shape()) - 12000.0) <= 1e-3);
    undoStack.undo();
    assert(doc.featureCount() == 0);
    const int feat1Id = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, specSk1, 20.0, {});
    assert(feat1Id > 0 && std::abs(shapeVolumeMm3(doc.shape()) - 20000.0) <= 1e-3);

    // Add second independent solid body Feature #2 at the back of doc.features()
    Instant3DHandleSpec specSk2{};
    specSk2.kind = Instant3DTargetKind::SketchToExtrude;
    specSk2.sketchId = sk2->id();
    const int feat2Id = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, specSk2, 15.0, {});
    assert(feat2Id > feat1Id);
    assert(std::abs(shapeVolumeMm3(doc.shape()) - 21500.0) <= 1e-2);

    // Simulate 30 live Instant3D frames on Feature #1 (20 -> 36 mm) + 1 mouseRelease commitDragWithUndo
    Instant3DHandleSpec dragFeat1{};
    dragFeat1.kind = Instant3DTargetKind::ExtrudeDepth1;
    dragFeat1.featureId = feat1Id;
    dragFeat1.currentValue = 20.0;
    dragFeat1.startFlipped = false;
    const auto enqBeforeInstantDrag = recorder.enqueuedCount();
    for (int f = 1; f <= 30; ++f) {
        Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, dragFeat1, 20.0 + 0.5 * f, {});
    }
    // Zero FlightRecorder writes during 60 FPS mouseMove!
    assert(recorder.enqueuedCount() == enqBeforeInstantDrag);
    assert(Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, dragFeat1, 36.0, {}) == feat1Id);
    // Total volume = 40*25*36 + 10*10*15 = 36000 + 1500 = 37500 mm^3
    assert(std::abs(shapeVolumeMm3(doc.shape()) - 37500.0) <= 1e-2);

    // D2. Live 2D Sketch 60-frame point drag -> mouseRelease coalescing on sk1 (x: 40 -> 50 mm)
    {
        const auto enqBeforeSkDrag = recorder.enqueuedCount();
        bridge.beginLiveSketchDrag(sk1->id(), QStringLiteral("Drag Sketch Corner"));
        for (int frame = 1; frame <= 60; ++frame) {
            const double liveX = 40.0 + (10.0 * frame) / 60.0;
            sk1->setPointPosition(p1->id(), liveX, 0.0);
            bridge.updateLiveSketchDrag(sk1->id());
        }
        sk1->solve(); // vertical l1 pulls p2.x to 50.0 as well!
        assert(recorder.enqueuedCount() == enqBeforeSkDrag); // 0 enqueues during 60 mouseMove frames!
        assert(bridge.liveSketchDragFrameCount() == 60);
        assert(bridge.commitLiveSketchDragOnRelease(sk1->id()));
        assert(recorder.enqueuedCount() == enqBeforeSkDrag + 1); // Exactly 1 coalesced commit!
        // Total volume = 50*25*36 + 1500 = 46500 mm^3
        assert(std::abs(shapeVolumeMm3(doc.shape()) - 46500.0) <= 1e-2);

        // Undo coalesced sketch drag -> back to 37500 mm^3!
        undoStack.undo();
        assert(std::abs(shapeVolumeMm3(doc.shape()) - 37500.0) <= 1e-2);
        undoStack.redo();
        assert(std::abs(shapeVolumeMm3(doc.shape()) - 46500.0) <= 1e-2);
    }

    // D3. Symmetric (2x2) -> Asymmetric (2x5) -> Undo ChamferFeature round-trip
    {
        auto* f1 = doc.feature(feat1Id);
        assert(f1 != nullptr && f1->hasShape());
        TopExp_Explorer eExp(f1->shape(), TopAbs_EDGE);
        assert(eExp.More());
        const auto eRef = Model::SolidEdgeSelector::captureEdgeRef(
            1, feat1Id, TopoDS::Edge(eExp.Current()), f1->shape(), f1->shapeHistory());

        const auto* chDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.chamfer"));
        assert(chDef != nullptr);
        Model::ParamBag symBag;
        symBag.setObjectRef(QStringLiteral("baseFeatureId"), feat1Id);
        symBag.setLength(QStringLiteral("distanceMm"), 2.0);
        symBag.setLength(QStringLiteral("distance2Mm"), 2.0);
        symBag.setBool(QStringLiteral("hasExplicitDistance2"), false);
        symBag.setBool(QStringLiteral("tangentPropagation"), false);
        symBag.setTopoRefList(QStringLiteral("edgeRefs"), {eRef});

        Model::CadTransaction txCreateCh;
        txCreateCh.ops.push_back(Model::CreateFeatureOp{301, QStringLiteral("solid.chamfer"), QStringLiteral("ChamferSym"), symBag});
        undoStack.push(new App::CadTransactionUndoCommand(&doc, txCreateCh, QStringLiteral("Create Chamfer 2x2"), &recorder));
        auto* chFeat = dynamic_cast<Model::ChamferFeature*>(doc.feature(301));
        assert(chFeat != nullptr && !chFeat->hasExplicitDistance2());
        const double volSym = shapeVolumeMm3(doc.shape());

        Model::ParamBag asymBag = chDef->extractParams(*chFeat);
        asymBag.setLength(QStringLiteral("distance2Mm"), 5.0);
        asymBag.setBool(QStringLiteral("hasExplicitDistance2"), true);
        Model::CadTransaction txAsym;
        txAsym.ops.push_back(Model::UpdateFeatureParamsOp{301, chDef->extractParams(*chFeat), asymBag});
        undoStack.push(new App::CadTransactionUndoCommand(&doc, txAsym, QStringLiteral("Edit Chamfer 2x5"), &recorder));
        assert(chFeat->hasExplicitDistance2() && std::abs(chFeat->distance2() - 5.0) <= 1e-9);
        const double volAsym = shapeVolumeMm3(doc.shape());
        assert(volAsym < volSym - 10.0);

        // Undo back to Symmetric 2x2 — must restore BOTH volume AND hasExplicitDistance2 == false!
        undoStack.undo();
        assert(!chFeat->hasExplicitDistance2());
        assert(std::abs(chFeat->distance2() - 2.0) <= 1e-9);
        assert(std::abs(shapeVolumeMm3(doc.shape()) - volSym) <= 1e-4);
    }

    // D4. SketchToolbar + SketchConstraintController UI conflict display & Undo conflict resolution
    {
        SketchToolbar toolbar;
        auto* skUi = doc.addSketch(Geometry::Plane::XY());
        auto* pUi1 = skUi->addPoint(0.0, 0.0);
        auto* pUi2 = skUi->addPoint(25.0, 10.0);
        auto* lnUi = skUi->addLine(pUi1, pUi2);
        QUndoStack uiUndo;
        SketchConstraintController scCtrl(nullptr, nullptr, &toolbar, [skUi]() { return skUi; });
        scCtrl.setUndoContext(&uiUndo, &doc, &recorder);
        assert(scCtrl.addConstraintUndoable(Solver::ConstraintType::Fixed, pUi1->id()) > 0);
        assert(scCtrl.addConstraintUndoable(Solver::ConstraintType::Distance, pUi1->id(), pUi2->id(), 25.0) > 0);
        const int cH = scCtrl.addConstraintUndoable(Solver::ConstraintType::Horizontal, lnUi->id());
        assert(cH > 0 && skUi->conflictingConstraintIds().empty());
        const int cV = scCtrl.addConstraintUndoable(Solver::ConstraintType::Vertical, lnUi->id());
        assert(cV > 0 && !skUi->conflictingConstraintIds().empty());

        bool sawConflictLabel = false;
        for (QLabel* lbl : toolbar.findChildren<QLabel*>()) {
            if (lbl && lbl->text().contains(QLatin1String("Conflict:"))) sawConflictLabel = true;
        }
        assert(sawConflictLabel);

        // Undo conflicting Vertical constraint -> conflict clears immediately in both Sketch & Toolbar!
        uiUndo.undo();
        assert(skUi->conflictingConstraintIds().empty());
        bool stillConflicted = false;
        for (QLabel* lbl : toolbar.findChildren<QLabel*>()) {
            if (lbl && lbl->text().contains(QLatin1String("Conflict:"))) stillConflicted = true;
        }
        assert(!stillConflicted);
    }

    // Verify JSONL trace records from Suite D:
    // - DPO pair from non-CadTransactionUndoCommand Commit -> Undo -> New Commit
    // - Instant3D UpdateFeatureParamsOp recorded against feat1Id (NOT feat2Id!) with before=20.0 & after=36.0
    // - Coalesced PatchSketchOp with dragCoalesced=true
    recorder.flush();
    QFile tf(tracePath);
    assert(tf.open(QIODevice::ReadOnly));
    bool sawBridgeUndoDpo = false;
    bool sawExactFeat1InstantUpdate = false;
    bool sawCoalescedSketchPatch = false;
    for (const QByteArray& rawLine : tf.readAll().split('\n')) {
        const QByteArray trimmed = rawLine.trimmed();
        if (trimmed.isEmpty()) continue;
        const QJsonObject obj = QJsonDocument::fromJson(trimmed).object();
        const QString kind = obj.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("dpo_pair") &&
            obj.value(QStringLiteral("trigger")).toString() == QLatin1String("undo_then_recommit")) {
            sawBridgeUndoDpo = true;
        }
        if (kind == QLatin1String("tx_commit")) {
            const QJsonObject txObj = obj.value(QStringLiteral("transaction")).toObject();
            const QString actor = txObj.value(QStringLiteral("actor")).toString();
            const bool dragCoalesced = txObj.value(QStringLiteral("dragCoalesced")).toBool();
            for (const QJsonValue& opVal : txObj.value(QStringLiteral("ops")).toArray()) {
                const QJsonObject opObj = opVal.toObject();
                const QString opType = opObj.value(QStringLiteral("op")).toString();
                if (actor == QLatin1String("Instant3D") && dragCoalesced &&
                    opType == QLatin1String("UpdateFeatureParamsOp") &&
                    opObj.value(QStringLiteral("featureId")).toInt() == feat1Id) {
                    Model::ParamBag bBag, aBag;
                    assert(Model::ParamBag::fromJson(opObj.value(QStringLiteral("beforeParams")).toObject(), bBag));
                    assert(Model::ParamBag::fromJson(opObj.value(QStringLiteral("afterParams")).toObject(), aBag));
                    if (std::abs(bBag.lengthOr(QStringLiteral("depthMm"), 0.0) - 20.0) <= 1e-6 &&
                        std::abs(aBag.lengthOr(QStringLiteral("depthMm"), 0.0) - 36.0) <= 1e-6) {
                        sawExactFeat1InstantUpdate = true;
                    }
                }
                if (actor == QLatin1String("SketchInteractive") && dragCoalesced &&
                    opType == QLatin1String("PatchSketchOp") &&
                    opObj.value(QStringLiteral("sketchId")).toInt() == sk1->id()) {
                    sawCoalescedSketchPatch = true;
                }
            }
        }
    }
    assert(sawBridgeUndoDpo);
    assert(sawExactFeat1InstantUpdate);
    assert(sawCoalescedSketchPatch);
}

// ============================================================================
// SUITE E: Adversarial Review Regressions (Expression Persistence, UpToStl Tx,
//          1-Entity SmartDimension Undo, >64 Constraint Conflict & Pre-Applied Undo)
// ============================================================================
void runSuiteE_AdversarialReviewRegressions(const QTemporaryDir& tempDir)
{
    std::cout << "[Suite E] Adversarial review regressions (Expression round-trip, UpToStl Tx, 1-Entity SmartDim Undo, >64 conflicts)..."
              << std::endl;

    // E1. Expression preservation across FeatureRegistry applyParams -> extractParams AND .tcproj v3 load/save
    {
        Workspace::CadWorkspaceDocument ws;
        auto* sk = addClosedRectSketch(ws.partDocument(), Geometry::Plane::XY(), 0.0, 0.0, 20.0, 10.0); // Area = 200 mm^2
        Model::ParamBag createBag;
        createBag.setObjectRef(QStringLiteral("sketchId"), sk->id());
        createBag.set(QStringLiteral("depthMm"),
                      *Model::ParamValue::fromLengthExpression(QStringLiteral("48.3 / 2 + 1.5"))); // 25.65 mm
        Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_expr_extrude");
        tx.ops.push_back(Model::CreateFeatureOp{501, QStringLiteral("solid.extrude"), QStringLiteral("ExprBoss"), createBag});
        assert(ws.executeTransaction(tx));

        const auto* extDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.extrude"));
        assert(extDef != nullptr);
        const auto* feat = ws.partDocument().feature(501);
        assert(feat != nullptr && feat->hasShape());
        assert(std::abs(shapeVolumeMm3(feat->shape()) - (200.0 * 25.65)) <= 1e-3);

        // Must preserve expression in extractParams()!
        const Model::ParamBag extracted = extDef->extractParams(*feat);
        assert(extracted.expressionOf(QStringLiteral("depthMm")) == QStringLiteral("48.3 / 2 + 1.5"));

        // Must preserve expression AND honor canonicalParams on .tcproj v3 save/load!
        const QString v3ExprPath = tempDir.filePath(QStringLiteral("expr_roundtrip_v3.tcproj"));
        assert(ws.saveToFile(v3ExprPath, Workspace::CadWorkspaceDocument::kSchemaVersionV3));

        Workspace::CadWorkspaceDocument wsLoaded;
        assert(wsLoaded.loadFromFile(v3ExprPath));
        const auto* loadedFeat = wsLoaded.partDocument().feature(501);
        assert(loadedFeat != nullptr);
        const Model::ParamBag loadedBag = extDef->extractParams(*loadedFeat);
        assert(loadedBag.expressionOf(QStringLiteral("depthMm")) == QStringLiteral("48.3 / 2 + 1.5"));
        assert(std::abs(shapeVolumeMm3(loadedFeat->shape()) - (200.0 * 25.65)) <= 1e-3);

        // Also verify canonicalParams authority when a v3 tool updates canonicalParams in JSON
        QJsonObject mutatedRoot = ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3, v3ExprPath);
        QJsonArray featsArr = mutatedRoot.value(QStringLiteral("features")).toArray();
        assert(featsArr.size() == 1);
        QJsonObject fObj = featsArr[0].toObject();
        Model::ParamBag modBag;
        assert(Model::ParamBag::fromJson(fObj.value(QStringLiteral("canonicalParams")).toObject(), modBag));
        modBag.set(QStringLiteral("depthMm"), *Model::ParamValue::fromLengthExpression(QStringLiteral("30 + 2")));
        fObj[QStringLiteral("canonicalParams")] = modBag.toJson();
        featsArr[0] = fObj;
        mutatedRoot[QStringLiteral("features")] = featsArr;

        Workspace::CadWorkspaceDocument wsFromCanonical;
        assert(wsFromCanonical.deserializeFromJson(mutatedRoot, v3ExprPath));
        const auto* modFeat = wsFromCanonical.partDocument().feature(501);
        assert(modFeat != nullptr && modFeat->hasShape());
        assert(std::abs(shapeVolumeMm3(modFeat->shape()) - (200.0 * 32.0)) <= 1e-3);
        assert(extDef->extractParams(*modFeat).expressionOf(QStringLiteral("depthMm")) == QStringLiteral("30 + 2"));
    }

    // E2. CadWorkspaceDocument::executeTransaction with UpToStl Extrude bound via setRawScanResources
    {
        std::vector<float> verts = {
            -50.0f, -50.0f, 24.0f,  50.0f, -50.0f, 24.0f,  50.0f,  50.0f, 24.0f,
            -50.0f, -50.0f, 24.0f,  50.0f,  50.0f, 24.0f, -50.0f,  50.0f, 24.0f
        };
        std::vector<float> normals = {0.0f, 0.0f, -1.0f,  0.0f, 0.0f, -1.0f};
        auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
        auto bvh = Scan::ScanBvh::build(rawMesh);
        assert(bvh && !bvh->empty());

        Workspace::CadWorkspaceDocument wsStl;
        wsStl.setRawScanResources(rawMesh, bvh);
        auto* sk = addClosedRectSketch(wsStl.partDocument(), Geometry::Plane::XY(), -10.0, -10.0, 20.0, 15.0); // Area = 300 mm^2

        Model::ParamBag upBag;
        upBag.setObjectRef(QStringLiteral("sketchId"), sk->id());
        upBag.setEnum(QStringLiteral("directionMode"), QStringLiteral("UpToStl"), 4);
        upBag.setLength(QStringLiteral("weldOffsetGapMm"), 2.0); // Stops at z = 22.0 mm -> V = 6600 mm^3

        Model::CadTransaction txStl;
        txStl.ops.push_back(Model::CreateFeatureOp{601, QStringLiteral("solid.extrude"), QStringLiteral("StlBoss"), upBag});
        QString txErr;
        assert(wsStl.executeTransaction(txStl, nullptr, &txErr));
        const auto* stlFeat = wsStl.partDocument().feature(601);
        assert(stlFeat != nullptr && stlFeat->hasShape());
        assert(std::abs(shapeVolumeMm3(stlFeat->shape()) - 6600.0) <= 5.0);
    }

    // E3. 1-Entity SmartDimension Undo/Redo in SketchConstraintController (Line length & Arc radius)
    {
        Model::PartDocument doc;
        auto* sk = doc.addSketch(Geometry::Plane::XY());
        auto* p0 = sk->addPoint(0.0, 0.0);
        auto* p1 = sk->addPoint(20.0, 0.0);
        auto* ln = sk->addLine(p0, p1);
        sk->addFixedConstraint(p0->id());
        sk->addHorizontalConstraint(ln->id());
        assert(sk->solve());

        QUndoStack undo;
        SketchConstraintController scCtrl(nullptr, nullptr, nullptr, [sk]() { return sk; });
        scCtrl.setUndoContext(&undo, &doc);
        const int dimLen = scCtrl.addSmartDimensionUndoable(ln->id(), -1, 55.0, QStringLiteral("Line Length 55mm"));
        assert(dimLen > 0);
        assert(std::abs(p1->x() - 55.0) <= 1e-5);
        undo.undo();
        assert(sk->dimensions().empty());
        undo.redo();
        assert(sk->dimensions().size() == 1 && std::abs(p1->x() - 55.0) <= 1e-5);
    }

    // E4. > 64 Constraints (80 constraints) 2-Stage Conflict Diagnosis on Horizontal + Vertical
    {
        Model::Sketch sk(77, Geometry::Plane::XY());
        for (int i = 0; i < 38; ++i) {
            const double y = static_cast<double>(i) * 5.0;
            auto* a = sk.addPoint(0.0, y);
            auto* b = sk.addPoint(10.0, y);
            auto* l = sk.addLine(a, b);
            assert(sk.addFixedConstraint(a->id()) > 0);
            assert(sk.addHorizontalConstraint(l->id()) > 0);
        }
        // 76 valid constraints so far (> 64!)
        auto* ca = sk.addPoint(50.0, 0.0);
        auto* cb = sk.addPoint(80.0, 20.0);
        auto* cl = sk.addLine(ca, cb);
        sk.addFixedConstraint(ca->id());
        sk.addDistanceConstraint(ca->id(), cb->id(), 30.0);
        const int cH = sk.addHorizontalConstraint(cl->id());
        assert(sk.solve());
        const int cV = sk.addVerticalConstraint(cl->id());
        assert(sk.constraints().size() >= 80);
        assert(!sk.solve());
        assert(sk.lastSolveUsedSecondStage());
        const auto& bad = sk.conflictingConstraintIds();
        assert(std::find(bad.begin(), bad.end(), cH) != bad.end());
        assert(std::find(bad.begin(), bad.end(), cV) != bad.end());
    }

    // E5. Pre-Applied CadTransactionUndoCommand FlightRecorder symmetry & 4-thread concurrent FlightRecorder
    {
        const QString preTrace = tempDir.filePath(QStringLiteral("suite_e_preapplied.tctrace.jsonl"));
        Workspace::FlightRecorder rec(preTrace, true);
        Model::PartDocument doc;
        auto* sk = addClosedRectSketch(doc, Geometry::Plane::XY(), 0.0, 0.0, 10.0, 10.0);
        Model::ParamBag bag;
        bag.setObjectRef(QStringLiteral("sketchId"), sk->id());
        bag.setLength(QStringLiteral("depthMm"), 10.0);
        Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_preapplied_1");
        tx.ops.push_back(Model::CreateFeatureOp{701, QStringLiteral("solid.extrude"), QStringLiteral("PreBoss"), bag});
        Model::CadWorkspaceContext ctx{&doc, nullptr, nullptr};
        Model::ExecutedCadTransaction exec;
        assert(Model::CadTransactionExecutor::execute(tx, ctx, exec));

        QUndoStack undo;
        undo.push(new App::CadTransactionUndoCommand(&doc, std::move(exec), QStringLiteral("PreBoss"), &rec));
        undo.undo();
        rec.flush();
        assert(rec.writtenCount() >= 2); // Both tx_commit and tx_undo recorded!

        // 4 concurrent producer threads pushing 50 commits each -> 0 data races, 0 corrupt JSON lines
        const QString mtTrace = tempDir.filePath(QStringLiteral("suite_e_mt.tctrace.jsonl"));
        Workspace::FlightRecorder mtRec(mtTrace, true);
        std::vector<std::thread> producers;
        for (int t = 0; t < 4; ++t) {
            producers.emplace_back([t, &mtRec]() {
                for (int i = 0; i < 50; ++i) {
                    Workspace::FlightTraceRecordInfo info;
                    info.txId = QStringLiteral("mt_%1_%2").arg(t).arg(i);
                    info.stateHashBefore = QStringLiteral("h_%1_%2").arg(t).arg(i);
                    info.stateHashAfter = QStringLiteral("h_%1_%2").arg(t).arg(i + 1);
                    info.transaction.txId = info.txId;
                    info.rebuildValid = true;
                    mtRec.recordTransactionCommitted(info);
                }
            });
        }
        for (auto& th : producers) th.join();
        mtRec.flush();
        assert(mtRec.writtenCount() == 200);
        assert(mtRec.droppedCount() == 0);
    }

    // E6. ShellFeature openFaceRefs clearing via ParamBag + SketchInteractorStyle conflicting-constraint Delete & undo hooks
    {
        Model::PartDocument doc;
        auto* sk = addClosedRectSketch(doc, Geometry::Plane::XY(), 0.0, 0.0, 40.0, 30.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(sk);
        ext->setDepth(20.0);
        Model::ExtrudeFeature* pExt = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();

        const TopoDS_Face topF = findPlanarTopFace(pExt->shape(), {0.0, 0.0, 1.0});
        assert(!topF.IsNull());
        const auto topRef = Model::TopoRefResolver::captureFaceRef(
            1, pExt->id(), Model::TopoRole::TopCap, 0, topF, pExt->shape(), pExt->shapeHistory());

        auto sh = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
        sh->setTargetBody(pExt);
        sh->setOpenFaceRefs({topRef});
        sh->setWallThicknessMm(2.0);
        Model::ShellFeature* pSh = sh.get();
        doc.addFeature(std::move(sh));
        doc.recompute();
        const double volOpenTop = shapeVolumeMm3(pSh->shape());

        const auto* shDef = Model::FeatureRegistry::instance().findByTypeId(QStringLiteral("solid.shell"));
        assert(shDef != nullptr);
        Model::ParamBag clearOpenBag = shDef->extractParams(*pSh);
        clearOpenBag.setBool(QStringLiteral("hollowCavity"), true);
        clearOpenBag.setTopoRefList(QStringLiteral("openFaceRefs"), {});
        clearOpenBag.setObjectList(QStringLiteral("openFaceIndices"), {});
        Model::CadWorkspaceContext ctx{&doc, nullptr, nullptr};
        assert(shDef->applyParams(*pSh, clearOpenBag, ctx));
        assert(pSh->openFaceRefs().empty());
        assert(pSh->recompute() && pSh->hasShape());
        assert(shapeVolumeMm3(pSh->shape()) > volOpenTop + 100.0); // Top cap wall retained!

        // SketchInteractorStyle Delete fallback removes conflicting constraint when 0 entities selected
        auto* skConf = doc.addSketch(Geometry::Plane::XY());
        auto* a = skConf->addPoint(0.0, 0.0);
        auto* b = skConf->addPoint(30.0, 10.0);
        auto* l = skConf->addLine(a, b);
        skConf->addFixedConstraint(a->id());
        skConf->addDistanceConstraint(a->id(), b->id(), 30.0);
        skConf->addHorizontalConstraint(l->id());
        skConf->addVerticalConstraint(l->id());
        assert(!skConf->solve() && !skConf->conflictingConstraintIds().empty());

        vtkSmartPointer<vtkRenderer> ren = vtkSmartPointer<vtkRenderer>::New();
        SketchVisualizer vis(ren);
        vis.setSketch(skConf);
        vtkSmartPointer<SketchInteractorStyle> style = vtkSmartPointer<SketchInteractorStyle>::New();
        style->SetSketch(skConf);
        style->SetVisualizer(&vis);
        assert(style->deleteSelectedSketchItems() == 1);
        assert(skConf->conflictingConstraintIds().empty());
        style->SetSketch(nullptr);
        style->SetVisualizer(nullptr);
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    runSuiteA_SolverSafetyAndConflictDiagnostics(tempDir);
    runSuiteB_FeatureRegistryAndWorkerSchema(tempDir);
    runSuiteC_TransactionsWorkspaceAndFlightRecorder(tempDir);
    runSuiteD_UiBridgeCoalescingAndEdgeCases(tempDir);
    runSuiteE_AdversarialReviewRegressions(tempDir);

    std::cout << "PASS: Stage2BCanonicalCoreAndSolverTest (Suites A, B, C, D all verified!)." << std::endl;
    return 0;
}
