// tests/Unit/test_c2_s1_domain_and_resolver.cpp
// C2-S1 TDD Verification: Layer 2 Solid 3D v2, Tube DomainOps v2, BRepHandleResolverV2Ops & Parametric Replay.
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include <QJsonObject>

#include <cmath>
#include <iostream>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::TubeCore;
using namespace TubeCAD::Workspace;

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

double solidVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.Mass();
}

CreateSketchOp makeRectSketchOp(int symId, const QString& name, const Geometry::Plane& plane,
                                double x0, double y0, double x1, double y1)
{
    CreateSketchOp op;
    op.sketchId = symId;
    op.name = name;
    op.plane = plane;
    auto& s = op.initialSnapshot;
    s.points = {{1, x0, y0, false}, {2, x1, y0, false}, {3, x1, y1, false}, {4, x0, y1, false}};
    s.lines = {{5, 1, 2, false}, {6, 2, 3, false}, {7, 3, 4, false}, {8, 4, 1, false}};
    s.nextEntityId = 9;
    return op;
}

CreateSketchOp makeCircleSketchOp(int symId, const QString& name, const Geometry::Plane& plane,
                                  double cx, double cy, double r)
{
    CreateSketchOp op;
    op.sketchId = symId;
    op.name = name;
    op.plane = plane;
    auto& s = op.initialSnapshot;
    s.points = {{1, cx, cy, false}};
    s.circles = {{2, 1, r, false}};
    s.nextEntityId = 3;
    return op;
}

CreateSketchOp makePolylineSketchOp(int symId, const QString& name, const Geometry::Plane& plane,
                                    const std::vector<std::pair<double, double>>& pts)
{
    CreateSketchOp op;
    op.sketchId = symId;
    op.name = name;
    op.plane = plane;
    auto& s = op.initialSnapshot;
    int nid = 1;
    std::vector<int> pids;
    for (const auto& [x, y] : pts) {
        s.points.push_back({nid, x, y, false});
        pids.push_back(nid++);
    }
    for (std::size_t i = 0; i + 1 < pids.size(); ++i) {
        s.lines.push_back({nid++, pids[i], pids[i + 1], false});
    }
    s.nextEntityId = nid;
    return op;
}

ParamValue makeBodyHandleRef(const QString& h)
{
    ParamValue pv = ParamValue::fromObjectRef(-1);
    pv.stringVal = h;
    return pv;
}

bool resolveAndExec(CadWorkspaceDocument& ws, CadTransaction& tx, ExecutedCadTransaction& out, QString& err)
{
    err.clear();
    if (!BRepTopologyExtractor::resolveTransactionHandles(tx, ws, &err)) return false;
    auto ctx = ws.makeContext();
    return CadTransactionExecutor::execute(tx, ctx, out, &err);
}

QString findFace(const BRepTopologyReport& topo, const QString& bodyHandle,
                 const QString& surfType, double targetNz, bool checkZ)
{
    for (const auto& ent : topo.entities) {
        if (!bodyHandle.isEmpty() && ent.handle != bodyHandle) continue;
        for (const auto& f : ent.faces) {
            if (f.surfType.compare(surfType, Qt::CaseInsensitive) != 0) continue;
            if (!checkZ || std::abs(f.normalOrAxis.z() - targetNz) < 0.25) return f.id;
        }
    }
    return {};
}

void testRegistryAndMixedObjectIdList()
{
    check(FeatureRegistry::instance().allDefinitions().size() == 17, "FeatureRegistry size locked at 17");

    ParamBag bag;
    ParamValue pv;
    pv.kind = ParamKind::ObjectIdList;
    pv.intList = {-101, 0, -102, 0};
    pv.stringList = {QString(), QStringLiteral("B2"), QString(), QStringLiteral("B3")};
    bag.set(QStringLiteral("sectionSketchIds"), pv);

    ParamBag roundtrip;
    QString err;
    check(ParamBag::fromJson(bag.toJson(), roundtrip, &err), "Mixed ObjectIdList fromJson succeeds");
    const auto* rt = roundtrip.find(QStringLiteral("sectionSketchIds"));
    check(rt != nullptr && rt->intList.size() == 4 && rt->stringList.size() == 4, "Mixed list length preserved");
    if (rt && rt->intList.size() == 4 && rt->stringList.size() == 4) {
        check(rt->intList[0] == -101 && rt->stringList[0].isEmpty(), "Mixed list idx 0 preserved");
        check(rt->intList[1] == 0 && rt->stringList[1] == QLatin1String("B2"), "Mixed list idx 1 preserved");
        check(rt->intList[2] == -102 && rt->stringList[2].isEmpty(), "Mixed list idx 2 preserved");
        check(rt->intList[3] == 0 && rt->stringList[3] == QLatin1String("B3"), "Mixed list idx 3 preserved");
    }
}

void testCombineSolidAndTubeAndUpToBody()
{
    CadWorkspaceDocument ws;
    QString err;
    ExecutedCadTransaction exec;

    CadTransaction tx1;
    tx1.ops.push_back(makeRectSketchOp(-101, QStringLiteral("SkPlate"), Geometry::Plane::XY(), 0, -30, 80, 30));
    CreateFeatureOp ext1;
    ext1.featureId = -102;
    ext1.typeId = QStringLiteral("solid.extrude");
    ext1.name = QStringLiteral("Plate");
    ext1.params.setObjectRef(QStringLiteral("sketchId"), -101);
    ext1.params.setLength(QStringLiteral("depthMm"), 20.0);
    ext1.params.setBool(QStringLiteral("midPlane"), true);
    tx1.ops.push_back(ext1);

    WorkspaceDomainOp tubeOp;
    tubeOp.domainTypeId = QStringLiteral("tube.cut_weld_member");
    tubeOp.name = QStringLiteral("PassTube");
    tubeOp.params.setInt(QStringLiteral("symbolicMemberId"), -103);
    tubeOp.params.setVec3(QStringLiteral("startPoint"), {-50, 0, 0});
    tubeOp.params.setVec3(QStringLiteral("endPoint"), {130, 0, 0});
    tubeOp.params.setLength(QStringLiteral("outerDiameterMm"), 24.0);
    tubeOp.params.setLength(QStringLiteral("wallThicknessMm"), 2.5);
    tx1.ops.push_back(tubeOp);

    // Cut Plate (-102) using symbolic tube (-103) in the SAME transaction (E3)
    CreateFeatureOp cutOp;
    cutOp.typeId = QStringLiteral("solid.boolean");
    cutOp.name = QStringLiteral("CopePlateByTube");
    cutOp.params.setObjectRef(QStringLiteral("firstShapeId"), -102);
    cutOp.params.setObjectList(QStringLiteral("externalTubeMemberIds"), {-103});
    cutOp.params.setString(QStringLiteral("booleanType"), QStringLiteral("Cut"));
    cutOp.params.setBool(QStringLiteral("keepToolBodies"), true);
    tx1.ops.push_back(cutOp);

    check(resolveAndExec(ws, tx1, exec, err), "Combine Cut Plate by symbolic tube executes");
    if (!err.isEmpty()) std::cerr << "  CombineTube err: " << err.toStdString() << "\n";
    check(exec.createdTubeMemberIds().size() == 1, "createdTubeMemberIds tracks 1 tube");

    const auto bodies = ws.partDocument().bodyRegistry().activeBodies();
    check(!bodies.empty(), "Active plate body exists after tube cut");
    if (!bodies.empty()) {
        const double vol = solidVolume(bodies.front().shape);
        check(vol > 50000.0 && vol < 95500.0, "Tube cut reduced plate solid volume");
    }

    // Extrude UpToBody targeting existing tube handle "T1"
    CadTransaction tx2;
    Geometry::Plane lowPl(Geometry::Point3(40, 0, -40), Geometry::Vector3(0, 0, 1), Geometry::Vector3(1, 0, 0));
    tx2.ops.push_back(makeCircleSketchOp(-101, QStringLiteral("SkBoss"), lowPl, 0, 0, 6.0));
    CreateFeatureOp extUp;
    extUp.typeId = QStringLiteral("solid.extrude");
    extUp.name = QStringLiteral("BossToTube");
    extUp.params.setObjectRef(QStringLiteral("sketchId"), -101);
    extUp.params.setString(QStringLiteral("endCondition"), QStringLiteral("UpToBody"));
    extUp.params.setString(QStringLiteral("upToBodyHandle"), QStringLiteral("T1"));
    extUp.params.setBool(QStringLiteral("mergeResult"), false);
    tx2.ops.push_back(extUp);

    check(resolveAndExec(ws, tx2, exec, err), "Extrude UpToBody targeting T1 executes");
    if (!err.isEmpty()) std::cerr << "  UpToBody T1 err: " << err.toStdString() << "\n";
    check(ws.partDocument().bodyRegistry().activeBodies().size() >= 2, "BossToTube created second body");
}

void testFilletChamferOffsetMovePatternSweepLoft()
{
    CadWorkspaceDocument ws;
    QString err;
    ExecutedCadTransaction exec;

    CadTransaction initTx;
    initTx.ops.push_back(makeRectSketchOp(-101, QStringLiteral("SkBox"), Geometry::Plane::XY(), 0, 0, 40, 20));
    CreateFeatureOp extBox;
    extBox.typeId = QStringLiteral("solid.extrude");
    extBox.name = QStringLiteral("BoxB1");
    extBox.params.setObjectRef(QStringLiteral("sketchId"), -101);
    extBox.params.setLength(QStringLiteral("depthMm"), 20.0);
    initTx.ops.push_back(extBox);

    initTx.ops.push_back(makeCircleSketchOp(-102, QStringLiteral("SkCyl"), Geometry::Plane::XY(), 100, 10, 10));
    CreateFeatureOp extCyl;
    extCyl.typeId = QStringLiteral("solid.extrude");
    extCyl.name = QStringLiteral("CylB2");
    extCyl.params.setObjectRef(QStringLiteral("sketchId"), -102);
    extCyl.params.setLength(QStringLiteral("depthMm"), 20.0);
    extCyl.params.setBool(QStringLiteral("mergeResult"), false);
    initTx.ops.push_back(extCyl);
    check(resolveAndExec(ws, initTx, exec, err), "Init BoxB1 + CylB2 succeeds");

    const auto topo = BRepTopologyExtractor::extract(ws);
    const QString b1Top = findFace(topo, QStringLiteral("B1"), QStringLiteral("Plane"), 1.0, true);
    const QString b1Bot = findFace(topo, QStringLiteral("B1"), QStringLiteral("Plane"), -1.0, true);
    const QString b2Cyl = findFace(topo, QStringLiteral("B2"), QStringLiteral("Cylinder"), 0.0, false);
    const QString b2Top = findFace(topo, QStringLiteral("B2"), QStringLiteral("Plane"), 1.0, true);
    check(!b1Top.isEmpty() && !b1Bot.isEmpty() && !b2Cyl.isEmpty() && !b2Top.isEmpty(), "Extracted B1/B2 handles");

    // 1. Face Mate negative test on cylindrical face (E9)
    {
        CadTransaction badMate;
        CreateFeatureOp tf;
        tf.typeId = QStringLiteral("solid.transform_body");
        tf.params.set(QStringLiteral("targetBodyId"), makeBodyHandleRef(QStringLiteral("B2")));
        tf.params.set(QStringLiteral("fromFaceRef"), ParamValue::fromTopoHandle(b2Cyl));
        tf.params.set(QStringLiteral("toFaceRef"), ParamValue::fromTopoHandle(b1Top));
        badMate.ops.push_back(tf);
        check(!resolveAndExec(ws, badMate, exec, err), "Non-planar Face Mate rejected");
        check(err.contains(QLatin1String("ERR_FACE_MATE_REQUIRES_PLANAR_FACE")), "Returns ERR_FACE_MATE_REQUIRES_PLANAR_FACE");
    }

    // 2. MoveCopy planar Face Mate + copyCount=2
    {
        auto wsFork = ws.forkForSinglePreview();
        CadTransaction mateTx;
        CreateFeatureOp tf;
        tf.typeId = QStringLiteral("solid.transform_body");
        tf.name = QStringLiteral("FaceMateCopy");
        tf.params.set(QStringLiteral("targetBodyId"), makeBodyHandleRef(QStringLiteral("B2")));
        tf.params.set(QStringLiteral("fromFaceRef"), ParamValue::fromTopoHandle(b2Top));
        tf.params.set(QStringLiteral("toFaceRef"), ParamValue::fromTopoHandle(b1Top));
        tf.params.setBool(QStringLiteral("copyBody"), true);
        tf.params.setInt(QStringLiteral("copyCount"), 2);
        mateTx.ops.push_back(tf);
        check(resolveAndExec(*wsFork, mateTx, exec, err), "Planar FaceMate + Copy executes");
        if (!err.isEmpty()) std::cerr << "  FaceMate err: " << err.toStdString() << "\n";
    }

    // 3. Fillet FaceLoop (infers baseFeatureId!)
    {
        auto wsFork = ws.forkForSinglePreview();
        CadTransaction filTx;
        CreateFeatureOp fil;
        fil.typeId = QStringLiteral("solid.fillet");
        fil.name = QStringLiteral("LoopFillet");
        fil.params.setLength(QStringLiteral("radiusMm"), 1.5);
        fil.params.set(QStringLiteral("faceLoopRefs"), ParamValue::fromTopoHandleList({b1Top}));
        filTx.ops.push_back(fil);
        check(resolveAndExec(*wsFork, filTx, exec, err), "Fillet faceLoopRefs executes");
        if (!err.isEmpty()) std::cerr << "  FaceLoop err: " << err.toStdString() << "\n";
    }

    // 4. Fillet FullRound with radiusMm=0 and NO baseFeatureId (E8)
    {
        QString b1PlusX;
        for (const auto& ent : topo.entities) {
            if (ent.handle != QLatin1String("B1")) continue;
            for (const auto& f : ent.faces) {
                if (f.surfType == QLatin1String("Plane") && f.normalOrAxis.x() > 0.9) b1PlusX = f.id;
            }
        }
        check(!b1PlusX.isEmpty(), "Found B1 +X face for FullRound");
        auto wsFork = ws.forkForSinglePreview();
        CadTransaction frTx;
        CreateFeatureOp fil;
        fil.typeId = QStringLiteral("solid.fillet");
        fil.name = QStringLiteral("FullRoundFillet");
        fil.params.setString(QStringLiteral("filletMode"), QStringLiteral("FullRound"));
        fil.params.setLength(QStringLiteral("radiusMm"), 0.0);
        fil.params.set(QStringLiteral("fullRoundFaceRefs"), ParamValue::fromTopoHandleList({b1Top, b1PlusX, b1Bot}));
        frTx.ops.push_back(fil);
        check(resolveAndExec(*wsFork, frTx, exec, err), "FullRound Fillet with radius=0 executes");
        if (!err.isEmpty()) std::cerr << "  FullRound err: " << err.toStdString() << "\n";
    }

    // 5. Chamfer DistanceAngle (E7)
    {
        auto wsFork = ws.forkForSinglePreview();
        CadTransaction chTx;
        CreateFeatureOp ch;
        ch.typeId = QStringLiteral("solid.chamfer");
        ch.name = QStringLiteral("DistAngleChamfer");
        ch.params.set(QStringLiteral("baseFeatureId"), makeBodyHandleRef(QStringLiteral("B1")));
        ch.params.setString(QStringLiteral("chamferMode"), QStringLiteral("DistanceAngle"));
        ch.params.setLength(QStringLiteral("distance1Mm"), 2.0);
        ch.params.setAngle(QStringLiteral("angleDeg"), 30.0);
        ch.params.setBool(QStringLiteral("chamferAllEdges"), true);
        chTx.ops.push_back(ch);
        check(resolveAndExec(*wsFork, chTx, exec, err), "Chamfer DistanceAngle executes");
        if (!err.isEmpty()) std::cerr << "  Chamfer err: " << err.toStdString() << "\n";
    }

    // 6. OffsetFace radial cylindrical face
    {
        auto wsFork = ws.forkForSinglePreview();
        const double volBefore = solidVolume(wsFork->partDocument().bodyRegistry().activeBodies()[1].shape);
        CadTransaction offTx;
        CreateFeatureOp off;
        off.typeId = QStringLiteral("solid.offset_face");
        off.name = QStringLiteral("RadialOffset");
        off.params.set(QStringLiteral("faceRef"), ParamValue::fromTopoHandle(b2Cyl));
        off.params.setLength(QStringLiteral("offsetMm"), 2.0);
        offTx.ops.push_back(off);
        check(resolveAndExec(*wsFork, offTx, exec, err), "Radial cylindrical OffsetFace executes");
        const double volAfter = solidVolume(wsFork->partDocument().bodyRegistry().activeBodies()[1].shape);
        check(volAfter > volBefore * 1.25, "Radial cylindrical OffsetFace expanded cylinder volume");
    }

    // 7. Pattern3D: Mirror via mirrorFaceRef, Linear Dir2 + skip, Circular via axisTopoRef
    {
        auto wsFork = ws.forkForSinglePreview();
        CadTransaction mirTx;
        CreateFeatureOp p;
        p.typeId = QStringLiteral("solid.pattern_3d");
        p.name = QStringLiteral("MirrorByFace");
        p.params.set(QStringLiteral("targetBodyId"), makeBodyHandleRef(QStringLiteral("B2")));
        p.params.setString(QStringLiteral("mode"), QStringLiteral("Mirror"));
        p.params.set(QStringLiteral("mirrorFaceRef"), ParamValue::fromTopoHandle(b1Top));
        p.params.setBool(QStringLiteral("fuseWithParent"), false);
        mirTx.ops.push_back(p);
        check(resolveAndExec(*wsFork, mirTx, exec, err), "Mirror3D via mirrorFaceRef executes");

        auto wsFork2 = ws.forkForSinglePreview();
        CadTransaction linTx;
        CreateFeatureOp p2;
        p2.typeId = QStringLiteral("solid.pattern_3d");
        p2.name = QStringLiteral("GridPatternSkip");
        p2.params.set(QStringLiteral("targetBodyId"), makeBodyHandleRef(QStringLiteral("B2")));
        p2.params.setString(QStringLiteral("mode"), QStringLiteral("Linear"));
        p2.params.setVec3(QStringLiteral("linearDirection"), {1, 0, 0});
        p2.params.setLength(QStringLiteral("linearSpacingMm"), 30.0);
        p2.params.setInt(QStringLiteral("count"), 2);
        p2.params.setBool(QStringLiteral("dir2Enabled"), true);
        p2.params.setVec3(QStringLiteral("linearDirection2"), {0, 1, 0});
        p2.params.setLength(QStringLiteral("linearSpacing2Mm"), 30.0);
        p2.params.setInt(QStringLiteral("count2"), 2);
        p2.params.setObjectList(QStringLiteral("skippedIndices"), {3});
        p2.params.setBool(QStringLiteral("fuseWithParent"), false);
        linTx.ops.push_back(p2);
        check(resolveAndExec(*wsFork2, linTx, exec, err), "Linear Dir2 Pattern3D with skip executes");

        auto wsFork3 = ws.forkForSinglePreview();
        CadTransaction cirTx;
        CreateFeatureOp p3;
        p3.typeId = QStringLiteral("solid.pattern_3d");
        p3.name = QStringLiteral("CircByAxisRef");
        p3.params.set(QStringLiteral("targetBodyId"), makeBodyHandleRef(QStringLiteral("B1")));
        p3.params.setString(QStringLiteral("mode"), QStringLiteral("Circular"));
        p3.params.set(QStringLiteral("axisTopoRef"), ParamValue::fromTopoHandle(b2Cyl));
        p3.params.setInt(QStringLiteral("count"), 3);
        p3.params.setAngle(QStringLiteral("totalAngleDeg"), 360.0);
        p3.params.setBool(QStringLiteral("fuseWithParent"), false);
        cirTx.ops.push_back(p3);
        check(resolveAndExec(*wsFork3, cirTx, exec, err), "Circular Pattern3D via axisTopoRef executes");
    }

    // 8. Sweep CircularProfile & 3-Section Loft with NormalToProfile
    {
        CadWorkspaceDocument wsSL;
        CadTransaction swTx;
        swTx.ops.push_back(makePolylineSketchOp(-101, QStringLiteral("SweepPath"), Geometry::Plane::XY(), {{0, 0}, {80, 0}}));
        CreateFeatureOp sw;
        sw.typeId = QStringLiteral("solid.sweep");
        sw.name = QStringLiteral("CircSweep");
        sw.params.setString(QStringLiteral("profileMode"), QStringLiteral("CircularProfile"));
        sw.params.setObjectRef(QStringLiteral("pathSketchId"), -101);
        sw.params.setLength(QStringLiteral("circularDiameterMm"), 12.0);
        swTx.ops.push_back(sw);
        check(resolveAndExec(wsSL, swTx, exec, err), "Sweep CircularProfile executes");

        CadTransaction loftTx;
        Geometry::Plane p0 = Geometry::Plane::XY();
        Geometry::Plane p1(Geometry::Point3(0, 0, 25), Geometry::Vector3(0, 0, 1), Geometry::Vector3(1, 0, 0));
        Geometry::Plane p2(Geometry::Point3(0, 0, 50), Geometry::Vector3(0, 0, 1), Geometry::Vector3(1, 0, 0));
        loftTx.ops.push_back(makeCircleSketchOp(-201, QStringLiteral("Loft0"), p0, 150, 0, 15));
        loftTx.ops.push_back(makeCircleSketchOp(-202, QStringLiteral("Loft1"), p1, 150, 0, 10));
        loftTx.ops.push_back(makeCircleSketchOp(-203, QStringLiteral("Loft2"), p2, 150, 0, 18));
        CreateFeatureOp lf;
        lf.typeId = QStringLiteral("solid.loft");
        lf.name = QStringLiteral("Loft3Sec");
        lf.params.setObjectList(QStringLiteral("sectionSketchIds"), {-201, -202, -203});
        lf.params.setString(QStringLiteral("startConstraint"), QStringLiteral("NormalToProfile"));
        lf.params.setString(QStringLiteral("endConstraint"), QStringLiteral("NormalToProfile"));
        loftTx.ops.push_back(lf);
        check(resolveAndExec(wsSL, loftTx, exec, err), "3-section Loft with NormalToProfile executes");
    }
}

void testTubeV2OpsAndParametricReplay()
{
    CadWorkspaceDocument ws;
    QString err;
    ExecutedCadTransaction exec;

    CadTransaction rhsTx;
    WorkspaceDomainOp t1;
    t1.domainTypeId = QStringLiteral("tube.cut_weld_member");
    t1.name = QStringLiteral("RhsHeader");
    t1.params.setInt(QStringLiteral("symbolicMemberId"), -101);
    t1.params.setVec3(QStringLiteral("startPoint"), {0, 0, 0});
    t1.params.setVec3(QStringLiteral("endPoint"), {300, 0, 0});
    t1.params.setString(QStringLiteral("sectionProfile"), QStringLiteral("RHS"));
    t1.params.setLength(QStringLiteral("sectionWidthMm"), 60.0);
    t1.params.setLength(QStringLiteral("sectionHeightMm"), 40.0);
    t1.params.setLength(QStringLiteral("wallThicknessMm"), 3.0);
    t1.params.setString(QStringLiteral("alignment"), QStringLiteral("TopFlush"));
    rhsTx.ops.push_back(t1);

    WorkspaceDomainOp t2 = t1;
    t2.name = QStringLiteral("RhsBranch");
    t2.params.setInt(QStringLiteral("symbolicMemberId"), -102);
    t2.params.setVec3(QStringLiteral("startPoint"), {150, 0, 0});
    t2.params.setVec3(QStringLiteral("endPoint"), {150, 260, 0});
    rhsTx.ops.push_back(t2);

    WorkspaceDomainOp nOp;
    nOp.domainTypeId = QStringLiteral("tube.notch");
    nOp.name = QStringLiteral("NotchBranch");
    nOp.params.setObjectRef(QStringLiteral("branchId"), -102);
    nOp.params.setObjectRef(QStringLiteral("headerId"), -101);
    nOp.params.setLength(QStringLiteral("weldGapMm"), 1.0);
    rhsTx.ops.push_back(nOp);

    WorkspaceDomainOp gOp;
    gOp.domainTypeId = QStringLiteral("tube.corner_gusset");
    gOp.name = QStringLiteral("RhsGussetBoth");
    gOp.params.setObjectRef(QStringLiteral("tubeAId"), -101);
    gOp.params.setObjectRef(QStringLiteral("tubeBId"), -102);
    gOp.params.setLength(QStringLiteral("legLengthMm"), 90.0);
    gOp.params.setLength(QStringLiteral("thicknessMm"), 4.0);
    gOp.params.setLength(QStringLiteral("chamferNoseMm"), 12.0);
    gOp.params.setBool(QStringLiteral("applyTabSlot"), true);
    gOp.params.setString(QStringLiteral("tabTargetMode"), QStringLiteral("Both"));
    rhsTx.ops.push_back(gOp);

    WorkspaceDomainOp jOp;
    jOp.domainTypeId = QStringLiteral("tube.welding_jig");
    jOp.name = QStringLiteral("RhsJig");
    jOp.params.setInt(QStringLiteral("symbolicFeatureId"), -104);
    jOp.params.setObjectRef(QStringLiteral("tubeAId"), -101);
    jOp.params.setObjectRef(QStringLiteral("tubeBId"), -102);
    jOp.params.setBool(QStringLiteral("avoidAdjacentSolids"), true);
    rhsTx.ops.push_back(jOp);

    WorkspaceDomainOp cOp;
    cOp.domainTypeId = QStringLiteral("tube.end_cap");
    cOp.name = QStringLiteral("AutoRhsCap");
    cOp.params.setObjectRef(QStringLiteral("tubeId"), -102);
    cOp.params.setString(QStringLiteral("endSelect"), QStringLiteral("Auto"));
    rhsTx.ops.push_back(cOp);

    check(resolveAndExec(ws, rhsTx, exec, err), "RHS + Notch + Gusset(Both) + Jig + EndCap(Auto) executes");
    if (!err.isEmpty()) std::cerr << "  RHS Pipeline err: " << err.toStdString() << "\n";

    const auto* m1 = ws.tubeAssembly().member(1);
    const auto* m2 = ws.tubeAssembly().member(2);
    check(m1 != nullptr && m1->cutWeldSpec.sectionProfile == TubeSectionProfile::RectangularRhs, "T1 is RHS");
    check(m1 != nullptr && std::abs(m1->cutWeldSpec.outerDiameterMm - 40.0) < 0.01, "RHS outerDiameterMm == min(W,H) == 40");
    check(ws.tubeAssembly().notchJoints().size() >= 1, "tube.notch recorded persistent NotchJointSpec");
    check(ws.tubeAssembly().slotCuts().size() == 2, "CornerGusset Both recorded 2 persistent TubeSlotCutSpecs");

    const double volM2Before = m2 ? solidVolume(m2->activeShape()) : 0.0;
    AutoNotchOptions anOpts;
    anOpts.weldGapMm = 1.0;
    AutoNotchReport anRep = AutoNotchSolver::solve(ws.tubeAssembly(), anOpts);
    check(anRep.succeeded >= 1, "AutoNotchSolver replayed RHS notch");
    const double volM2AfterAuto = ws.tubeAssembly().member(2) ? solidVolume(ws.tubeAssembly().member(2)->activeShape()) : 0.0;
    check(std::abs(volM2AfterAuto - volM2Before) < 50.0, "AutoNotchSolver preserved slotCuts (E6)");

    if (m1) {
        auto updatedSpec = m1->cutWeldSpec;
        updatedSpec.endPoint = {320, 0, 0};
        check(ws.tubeAssembly().updateCutWeldMember(1, updatedSpec, &err), "updateCutWeldMember replays NotchJointSpec");
    }

    // Standalone tube.tab_and_slot (plate -> tube T1) keeping FeatureRegistry == 17
    {
        CadWorkspaceDocument wsTS;
        CadTransaction tsTx;
        WorkspaceDomainOp boxTube;
        boxTube.domainTypeId = QStringLiteral("tube.cut_weld_member");
        boxTube.name = QStringLiteral("RecvShs");
        boxTube.params.setInt(QStringLiteral("symbolicMemberId"), -101);
        boxTube.params.setVec3(QStringLiteral("startPoint"), {0, 0, 0});
        boxTube.params.setVec3(QStringLiteral("endPoint"), {200, 0, 0});
        boxTube.params.setString(QStringLiteral("sectionProfile"), QStringLiteral("SHS"));
        boxTube.params.setLength(QStringLiteral("sectionWidthMm"), 40.0);
        boxTube.params.setLength(QStringLiteral("wallThicknessMm"), 3.0);
        tsTx.ops.push_back(boxTube);

        Geometry::Plane plPl(Geometry::Point3(0, 0, 20), Geometry::Vector3(0, 0, 1), Geometry::Vector3(1, 0, 0));
        tsTx.ops.push_back(makeRectSketchOp(-102, QStringLiteral("SkStandPlate"), plPl, 50, -3, 150, 3));
        CreateFeatureOp extP;
        extP.featureId = -103;
        extP.typeId = QStringLiteral("solid.extrude");
        extP.name = QStringLiteral("StandPlate");
        extP.params.setObjectRef(QStringLiteral("sketchId"), -102);
        extP.params.setLength(QStringLiteral("depthMm"), 40.0);
        tsTx.ops.push_back(extP);

        WorkspaceDomainOp tabOp;
        tabOp.domainTypeId = QStringLiteral("tube.tab_and_slot");
        tabOp.name = QStringLiteral("StandaloneTabSlot");
        tabOp.params.setInt(QStringLiteral("symbolicFeatureId"), -104);
        tabOp.params.setObjectRef(QStringLiteral("plateBodyId"), -103);
        tabOp.params.setObjectRef(QStringLiteral("receiverTubeId"), -101);
        tabOp.params.setInt(QStringLiteral("tabCount"), 2);
        tabOp.params.setLength(QStringLiteral("tabWidthMm"), 18.0);
        tabOp.params.setLength(QStringLiteral("tabDepthMm"), 2.8);
        tsTx.ops.push_back(tabOp);

        check(resolveAndExec(wsTS, tsTx, exec, err), "Standalone tube.tab_and_slot executes");
        if (!err.isEmpty()) std::cerr << "  TabAndSlot err: " << err.toStdString() << "\n";
        check(wsTS.tubeAssembly().slotCuts().size() == 1, "Standalone tube.tab_and_slot recorded TubeSlotCutSpec");
        check(FeatureRegistry::instance().allDefinitions().size() == 17, "FeatureRegistry still == 17");
    }

    // tube.sketch_chain (L-shape 2 segments -> Miter -> 2 SHS tubes + NotchJointSpec)
    {
        CadWorkspaceDocument wsSC;
        CadTransaction scTx;
        scTx.ops.push_back(makePolylineSketchOp(-101, QStringLiteral("FrameL"), Geometry::Plane::XY(), {{0, 0}, {200, 0}, {200, 180}}));
        WorkspaceDomainOp chOp;
        chOp.domainTypeId = QStringLiteral("tube.sketch_chain");
        chOp.name = QStringLiteral("ChainMiter");
        chOp.params.setObjectRef(QStringLiteral("sketchId"), -101);
        chOp.params.setString(QStringLiteral("sectionProfile"), QStringLiteral("SHS"));
        chOp.params.setLength(QStringLiteral("sectionWidthMm"), 40.0);
        chOp.params.setLength(QStringLiteral("wallThicknessMm"), 3.0);
        chOp.params.setString(QStringLiteral("jointMode"), QStringLiteral("Miter"));
        scTx.ops.push_back(chOp);

        check(resolveAndExec(wsSC, scTx, exec, err), "tube.sketch_chain Miter executes");
        if (!err.isEmpty()) std::cerr << "  SketchChain err: " << err.toStdString() << "\n";
        check(wsSC.tubeAssembly().members().size() == 2, "tube.sketch_chain created 2 SHS members");
        check(wsSC.tubeAssembly().notchJoints().size() == 1, "tube.sketch_chain recorded 1 Miter NotchJointSpec");
        check(exec.createdTubeMemberIds().size() == 2, "ExecutedCadTransaction reports 2 createdTubeMemberIds");
    }
}

} // namespace

int main()
{
    testRegistryAndMixedObjectIdList();
    testCombineSolidAndTubeAndUpToBody();
    testFilletChamferOffsetMovePatternSweepLoft();
    testTubeV2OpsAndParametricReplay();

    if (g_failures > 0) {
        std::cerr << "[SUMMARY] CopilotV2DomainAndResolverTest FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "[PASS] CopilotV2DomainAndResolverTest (all checks passed)\n";
    return 0;
}
