// tests/Unit/test_web_p0_tcms_tessellator.cpp
// Web-P0 Slice 2 Headless TDD Suite (Positive + Negative Controls):
//  1) 100x60x20 mm Box: BREP = 6 FaceSlots / 12 triangles; BEDG = 12 EdgeSlots / 12 segments (0 diagonal lines)
//  2) Closed Cylinder Ø40x80 mm: BREP = 3 FaceSlots; BEDG = 2 circular EdgeSlots (0 longitudinal seam edges;
//     lookupSegmentSpanForEdge on seam handle returns {0, 0})
//  3) Odd vertex/triangle count + TransformBodyFeature + TopLoc_Location != Identity + shared TShape collision check:
//     crack-free BEDG vertices matching BREP boundary vertices in World mm (<= 1e-5 mm)
//  4) Full scene: B1 (Extrude w/ hole + Fillet R4) + BentTube T1 + Branch T2 w/ 2-Click Laser ID Notch
//     + multi-hole oblique 37° SK2D + DATM + SLOD + GhostPreview GPRE:
//     O(1) triangleIndex/segmentIndex <-> Handle round-trip, area/length <= 0.5%, SK2D |n·(p-origin)-0.05| <= 1e-4 mm,
//     8-byte section & 4-byte sub-array alignment
//  5) Negative Controls: empty workspace valid TCMS v1; mutated magic, truncated tail, misaligned byteOffset=67,
//     out-of-bounds triToFaceSlot & profileIndices rejected 100% by TcmsPacketInspector::validatePacket with ERR_TCMS_*

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeWedge.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <vector>

using namespace TubeCAD;

namespace {

constexpr double kPi = 3.14159265358979323846;

const Workspace::TcmsSectionEntry* findSection(const QByteArray& pkt, const char fourCC[4])
{
    assert(pkt.size() >= static_cast<qsizetype>(sizeof(Workspace::TcmsHeaderV1)));
    Workspace::TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, pkt.constData(), sizeof(hdr));
    const auto* entries = reinterpret_cast<const Workspace::TcmsSectionEntry*>(pkt.constData() + sizeof(hdr));
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        if (std::memcmp(entries[i].fourCC, fourCC, 4) == 0) {
            return &entries[i];
        }
    }
    return nullptr;
}

void verifyTwoTierAlignment(const QByteArray& pkt)
{
    QString errCode, errMsg;
    assert(Workspace::TcmsPacketInspector::validatePacket(pkt, &errCode, &errMsg));
    Workspace::TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, pkt.constData(), sizeof(hdr));
    assert(hdr.totalByteLength == static_cast<std::uint64_t>(pkt.size()));

    const auto* entries = reinterpret_cast<const Workspace::TcmsSectionEntry*>(pkt.constData() + sizeof(hdr));
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        assert((entries[i].byteOffset % 8U) == 0U);
    }
}

void testBoxZeroDiagonalsAndCylinderZeroSeam()
{
    std::cout << "[Web-P0 T2.1] Box (6 faces/12 tris, 12 edges/12 segs, 0 diagonals) & Cylinder (0 seam edge)...\n";

    // Case A: 100 x 60 x 20 mm Box
    {
        Workspace::CadWorkspaceDocument ws;
        Model::PartDocument& part = ws.partDocument();
        Model::Sketch* sk = part.addSketch(Geometry::Plane::XY());
        auto* p0 = sk->addPoint(0.0, 0.0);
        auto* p1 = sk->addPoint(100.0, 0.0);
        auto* p2 = sk->addPoint(100.0, 60.0);
        auto* p3 = sk->addPoint(0.0, 60.0);
        sk->addLine(p0, p1);
        sk->addLine(p1, p2);
        sk->addLine(p2, p3);
        sk->addLine(p3, p0);
        sk->recompute();

        auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
        ext->setSketch(sk);
        ext->setDepth(20.0);
        part.addFeature(std::move(ext));
        part.recompute();

        Workspace::TessellateSceneOptions opts;
        opts.rpcRequestId = 77ULL;
        const auto res = Workspace::WebSceneTessellator::tessellate(ws, opts);
        assert(res.ok);
        verifyTwoTierAlignment(res.tcmsBytes);

        Workspace::TcmsHeaderV1 hdr{};
        std::memcpy(&hdr, res.tcmsBytes.constData(), sizeof(hdr));
        assert(hdr.rpcRequestId == 77ULL);
        assert((hdr.flags & Workspace::TcmsFlags::HasBrep) != 0U);
        assert((hdr.flags & Workspace::TcmsFlags::HasBedg) != 0U);

        assert(res.entityCount == 1U);
        assert(res.faceSlotCount == 6U);
        assert(res.brepTriangleCount == 12U);
        assert(res.edgeSlotCount == 12U);
        assert(res.brepSegmentCount == 12U); // Exact 12 straight edges, ZERO face diagonals!
    }

    // Case B: Closed solid cylinder Ø40 x 80 mm
    {
        Workspace::CadWorkspaceDocument ws;
        Model::PartDocument& part = ws.partDocument();
        Model::Sketch* sk = part.addSketch(Geometry::Plane::XY());
        auto* center = sk->addPoint(0.0, 0.0);
        sk->addCircle(center, 20.0); // R=20 -> Ø40 mm
        sk->recompute();

        auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
        ext->setSketch(sk);
        ext->setDepth(80.0);
        part.addFeature(std::move(ext));
        part.recompute();

        const auto topo = Workspace::BRepTopologyExtractor::extract(ws);
        assert(topo.entities.size() == 1U);
        assert(topo.entities[0].faces.size() == 3U);
        // BRepTopologyExtractor preserves the longitudinal seam edge in BodyWingedGraph::edges (3 edges: 2 circles + 1 seam line)
        QString seamHandle;
        for (const auto& en : topo.entities[0].edges) {
            if (en.curveType == QLatin1String("Line")) seamHandle = en.id;
        }
        assert(!seamHandle.isEmpty());

        const auto res = Workspace::WebSceneTessellator::tessellate(ws);
        assert(res.ok);
        verifyTwoTierAlignment(res.tcmsBytes);

        assert(res.faceSlotCount == 3U);
        assert(res.edgeSlotCount == 2U); // ONLY the 2 end-cap circles — 0 longitudinal seam edges!
        assert(res.brepSegmentCount > 12U);

        const auto seamSpan = Workspace::TcmsPacketInspector::lookupSegmentSpanForEdge(res.tcmsBytes, seamHandle);
        assert(seamSpan.first == 0U && seamSpan.second == 0U);
    }
}

void testTransformLocationCrackFreeAndSharedTShapeLookup()
{
    std::cout << "[Web-P0 T2.2] Odd vertex/triangle mesh + TransformBodyFeature + TopLoc_Location != Identity...\n";

    Workspace::CadWorkspaceDocument ws;
    Model::PartDocument& part = ws.partDocument();

    // Create a triangular prism (5 faces: 2 triangles + 3 quads -> 2*1 + 3*2 = 8 tris; or pyramid/wedge with 5 vertices & odd triangles!)
    // A 4-sided pyramid (MakeWedge with ltx=0, zmin=zmax at top -> 5 vertices, 6 triangles; let's add a triangular prism with 1 split or
    // test a triangular prism = 6 vertices, plus a tetrahedron = 4 vertices, 4 triangles; together 4+5 = 9 triangles (ODD!) and 5+... odd vertices!)
    Model::Sketch* triSk = part.addSketch(Geometry::Plane::XY());
    auto* a = triSk->addPoint(0.0, 0.0);
    auto* b = triSk->addPoint(50.0, 0.0);
    auto* c = triSk->addPoint(18.0, 40.0);
    triSk->addLine(a, b);
    triSk->addLine(b, c);
    triSk->addLine(c, a);
    triSk->recompute();

    auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
    ext->setSketch(triSk);
    ext->setDepth(25.0);
    Model::IFeature* basePtr = ext.get();
    part.addFeature(std::move(ext));

    // Apply TransformBodyFeature (translation + Euler rotation)
    auto xform = std::make_unique<Model::TransformBodyFeature>(part.nextObjectId());
    xform->setTargetBody(basePtr);
    xform->setTranslationMm(Geometry::Vector3(120.0, -45.0, 33.0));
    xform->setRotationEulerDeg(Geometry::Vector3(23.0, -41.0, 17.0));
    part.addFeature(std::move(xform));

    // Also add TWO ImportedBodyFeatures sharing the EXACT SAME underlying TopoDS_TShape, one with explicit non-identity TopLoc_Location!
    const TopoDS_Shape rawBox = BRepPrimAPI_MakeBox(30.0, 25.0, 15.0).Shape();
    gp_Trsf locTrsf;
    locTrsf.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), 0.55);
    locTrsf.SetTranslationPart(gp_Vec(-90.0, 75.0, 18.0));
    const TopoDS_Shape locatedBox = rawBox.Moved(TopLoc_Location(locTrsf));
    assert(!locatedBox.Location().IsIdentity());
    assert(locatedBox.TShape() == rawBox.TShape());

    auto imp1 = std::make_unique<Model::ImportedBodyFeature>(part.nextObjectId());
    imp1->setName(QStringLiteral("SharedTShapeOrigin"));
    imp1->setImportedShape(rawBox);
    part.addFeature(std::move(imp1));

    auto imp2 = std::make_unique<Model::ImportedBodyFeature>(part.nextObjectId());
    imp2->setName(QStringLiteral("SharedTShapeLocated"));
    imp2->setImportedShape(locatedBox);
    part.addFeature(std::move(imp2));

    // Also add a second identical-location copy to verify per-entity EntityShapeLookup never collides on IsSame!
    auto imp3 = std::make_unique<Model::ImportedBodyFeature>(part.nextObjectId());
    imp3->setName(QStringLiteral("SharedTShapeSameLocCopy"));
    imp3->setImportedShape(locatedBox);
    part.addFeature(std::move(imp3));

    part.recompute();
    assert(part.bodyRegistry().activeCount() == 4);

    const auto res = Workspace::WebSceneTessellator::tessellate(ws);
    assert(res.ok);
    verifyTwoTierAlignment(res.tcmsBytes);
    assert(res.entityCount == 4U);

    // Extract BREP vertex positions & BEDG segment endpoints and verify EVERY BEDG endpoint lies within <= 1e-5 mm of a BREP vertex!
    const auto* brepSec = findSection(res.tcmsBytes, "BREP");
    const auto* bedgSec = findSection(res.tcmsBytes, "BEDG");
    assert(brepSec && bedgSec);

    const std::uint8_t* brepPtr = reinterpret_cast<const std::uint8_t*>(res.tcmsBytes.constData()) + brepSec->byteOffset;
    Workspace::TcmsBrepHeader bh{};
    std::memcpy(&bh, brepPtr, sizeof(bh));
    const std::size_t posOff = sizeof(Workspace::TcmsBrepHeader)
                             + static_cast<std::size_t>(bh.entityCount) * sizeof(Workspace::TcmsEntityRecord)
                             + static_cast<std::size_t>(bh.faceSlotCount) * sizeof(Workspace::TcmsFaceSlotRecord);
    assert(((brepSec->byteOffset + posOff) % 4U) == 0U);
    const float* brepPos = reinterpret_cast<const float*>(brepPtr + posOff);

    const std::uint8_t* bedgPtr = reinterpret_cast<const std::uint8_t*>(res.tcmsBytes.constData()) + bedgSec->byteOffset;
    Workspace::TcmsBedgHeader eh{};
    std::memcpy(&eh, bedgPtr, sizeof(eh));
    const std::size_t segPosOff = sizeof(Workspace::TcmsBedgHeader)
                                + static_cast<std::size_t>(eh.edgeSlotCount) * sizeof(Workspace::TcmsEdgeSlotRecord);
    assert(((bedgSec->byteOffset + segPosOff) % 4U) == 0U);
    const float* segPos = reinterpret_cast<const float*>(bedgPtr + segPosOff);

    auto minDistToBrepVert = [&](float x, float y, float z) -> double {
        double bestSq = 1e30;
        for (std::uint32_t v = 0; v < bh.vertexCount; ++v) {
            const double dx = static_cast<double>(x) - static_cast<double>(brepPos[v * 3U + 0U]);
            const double dy = static_cast<double>(y) - static_cast<double>(brepPos[v * 3U + 1U]);
            const double dz = static_cast<double>(z) - static_cast<double>(brepPos[v * 3U + 2U]);
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bestSq) bestSq = d2;
            if (bestSq == 0.0) break;
        }
        return std::sqrt(bestSq);
    };

    for (std::uint32_t s = 0; s < eh.segmentCount; ++s) {
        const float* p = segPos + static_cast<std::size_t>(s) * 6U;
        assert(minDistToBrepVert(p[0], p[1], p[2]) <= 1e-5);
        assert(minDistToBrepVert(p[3], p[4], p[5]) <= 1e-5);
    }

    // Verify B3 and B4 (same TShape & same TopLoc_Location) still get distinct handles B3.F* vs B4.F*!
    bool sawB3Face = false, sawB4Face = false;
    for (std::uint32_t t = 0; t < bh.triangleCount; ++t) {
        const QString h = Workspace::TcmsPacketInspector::lookupFaceHandleByTriangle(res.tcmsBytes, t);
        if (h.startsWith(QLatin1String("B3.F"))) sawB3Face = true;
        if (h.startsWith(QLatin1String("B4.F"))) sawB4Face = true;
    }
    assert(sawB3Face && sawB4Face);
}

void testFullCompositeSceneBidirectionalMapsAndSk2d()
{
    std::cout << "[Web-P0 T2.3] Composite B1(Hole+Fillet) + T1(BentTube) + T2(ID Notch) + 37° Multi-Hole SK2D + SLOD + GPRE...\n";

    Workspace::CadWorkspaceDocument ws;
    Model::PartDocument& part = ws.partDocument();

    // 1. Solid Body B1: 90 x 60 x 16 mm bracket with Ø14 mm hole + R4 Fillet on 1 edge
    Model::Sketch* baseSk = part.addSketch(Geometry::Plane::XY());
    auto* p0 = baseSk->addPoint(0.0, 0.0);
    auto* p1 = baseSk->addPoint(90.0, 0.0);
    auto* p2 = baseSk->addPoint(90.0, 60.0);
    auto* p3 = baseSk->addPoint(0.0, 60.0);
    baseSk->addLine(p0, p1);
    baseSk->addLine(p1, p2);
    baseSk->addLine(p2, p3);
    baseSk->addLine(p3, p0);
    auto* hc = baseSk->addPoint(45.0, 30.0);
    baseSk->addCircle(hc, 7.0);
    baseSk->recompute();

    auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
    ext->setSketch(baseSk);
    ext->setDepth(16.0);
    Model::IFeature* extPtr = ext.get();
    part.addFeature(std::move(ext));
    part.recompute();

    TopTools_IndexedMapOfShape extEdges;
    TopExp::MapShapes(extPtr->shape(), TopAbs_EDGE, extEdges);
    assert(extEdges.Extent() > 0);
    TopoDS_Edge chosenLineEdge;
    for (int i = 1; i <= extEdges.Extent(); ++i) {
        const TopoDS_Edge cand = TopoDS::Edge(extEdges(i));
        if (!cand.IsNull()) {
            chosenLineEdge = cand;
            break;
        }
    }
    auto fil = std::make_unique<Model::FilletFeature>(part.nextObjectId());
    fil->setBaseFeature(extPtr);
    fil->setRadius(4.0);
    fil->addEdge(chosenLineEdge);
    part.addFeature(std::move(fil));
    part.recompute();

    // 2. Unconsumed oblique 37° Sketch with multi-hole profile (outer rectangle + 2 inner circular holes)
    const double tiltRad = 37.0 * kPi / 180.0;
    const Geometry::Plane obliquePlane(
        Geometry::Point3(25.0, -80.0, 45.0),
        Geometry::Vector3(std::sin(tiltRad), -0.25 * std::cos(tiltRad), std::cos(tiltRad)),
        Geometry::Vector3(std::cos(tiltRad), 0.0, -std::sin(tiltRad)));
    Model::Sketch* obSk = part.addSketch(obliquePlane);
    obSk->setName(QStringLiteral("ObliqueMultiHoleSketch"));
    auto* sp0 = obSk->addPoint(-30.0, -20.0);
    auto* sp1 = obSk->addPoint(30.0, -20.0);
    auto* sp2 = obSk->addPoint(30.0, 20.0);
    auto* sp3 = obSk->addPoint(-30.0, 20.0);
    obSk->addLine(sp0, sp1);
    obSk->addLine(sp1, sp2);
    obSk->addLine(sp2, sp3);
    obSk->addLine(sp3, sp0);
    obSk->addCircle(obSk->addPoint(-12.0, 0.0), 5.0);
    obSk->addCircle(obSk->addPoint(12.0, 0.0), 5.0);
    obSk->recompute();
    assert(obSk->closedProfiles().size() == 1ULL);
    assert(obSk->closedProfiles()[0].innerHoleLoops.size() == 2ULL); // 1 outer w/ 2 holes

    // 3. BentTube T1 + CutWeldMember T2 notched with 2-Click Laser InnerDiameter Cope
    TubeCore::BentTubeSpec bentSpec;
    bentSpec.name = QStringLiteral("MainBentHeader");
    bentSpec.role = TubeCore::TubeRole::MainHoop;
    bentSpec.piPoints = {
        Eigen::Vector3d(0.0, 150.0, 0.0),
        Eigen::Vector3d(300.0, 150.0, 0.0),
        Eigen::Vector3d(300.0, 150.0, 250.0)
    };
    bentSpec.outerDiameterMm = 42.4;
    bentSpec.wallThicknessMm = 2.6;
    bentSpec.clrMm = 95.0;
    bentSpec.minClampLengthMm = 65.0;
    const int t1Id = ws.tubeAssembly().addBentTube(bentSpec);
    assert(t1Id == 1);

    TubeCore::CutWeldMemberSpec brSpec;
    brSpec.name = QStringLiteral("NotchedBranch");
    brSpec.role = TubeCore::TubeRole::CrossBar;
    brSpec.startPoint = Eigen::Vector3d(120.0, 150.0, 0.0);
    brSpec.endPoint = Eigen::Vector3d(120.0, 320.0, 0.0);
    brSpec.outerDiameterMm = 33.7;
    brSpec.wallThicknessMm = 2.3;
    const int t2Id = ws.tubeAssembly().addCutWeldMember(brSpec);
    assert(t2Id == 2);

    TubeCore::NotchRequest nreq;
    nreq.branchId = t2Id;
    nreq.headerId = t1Id;
    nreq.type = TubeCore::NotchType::Cope;
    nreq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
    const auto nres = TubeCore::TubeNotchEngine::applyNotch(ws.tubeAssembly(), nreq);
    assert(nres.success);
    assert(ws.tubeAssembly().setNotchedShape(t2Id, nres.notchedShape, &nres.shapeHistory));

    // 4. Synthetic STL Scan + Datum Point + Datum Axis for SLOD & DATM
    std::vector<float> stlVerts = {
        0.0f, 0.0f, -10.0f,  60.0f, 0.0f, -10.0f,  60.0f, 60.0f, -10.0f,
        0.0f, 0.0f, -10.0f,  60.0f, 60.0f, -10.0f,  0.0f, 60.0f, -10.0f
    };
    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(stlVerts), {});
    auto bvh = Scan::ScanBvh::build(rawMesh);
    ws.setRawScanResources(rawMesh, bvh);
    ws.scanState().datumPoints.push_back({QStringLiteral("DP1"), Eigen::Vector3d(10.0, 20.0, 30.0), true});
    ws.scanState().datumAxes.push_back({QStringLiteral("DA1"), Eigen::Vector3d(0.0, 0.0, 0.0), Eigen::Vector3d(0.0, 0.0, 100.0), true});

    // 5. Fork GhostPreview adding a new strut T3 to test GPRE section too
    auto ghostDoc = ws.forkForSinglePreview();
    TubeCore::CutWeldMemberSpec ghostStrut = brSpec;
    ghostStrut.name = QStringLiteral("GhostStrut");
    ghostStrut.startPoint = Eigen::Vector3d(40.0, 150.0, 60.0);
    ghostStrut.endPoint = Eigen::Vector3d(40.0, 280.0, 60.0);
    ghostDoc->tubeAssembly().addCutWeldMember(ghostStrut);

    Workspace::TessellateSceneOptions opts;
    opts.linearDeflectionMm = 0.08;
    opts.angularDeflectionRad = 0.12;
    opts.includeStlLod = true;
    opts.includeGhostPreview = true;
    opts.rpcRequestId = 4242ULL;

    const auto res = Workspace::WebSceneTessellator::tessellate(ws, opts, ghostDoc.get());
    assert(res.ok);
    verifyTwoTierAlignment(res.tcmsBytes);
    assert(res.stlLodTriangleCount == 2U);
    assert(findSection(res.tcmsBytes, "GPRE") != nullptr);
    assert(findSection(res.tcmsBytes, "SLOD") != nullptr);
    assert(findSection(res.tcmsBytes, "DATM") != nullptr);

    const auto topo = Workspace::BRepTopologyExtractor::extract(ws);
    std::map<QString, const Workspace::BRepFaceNode*> faceMap;
    std::map<QString, const Workspace::BRepEdgeNode*> edgeMap;
    for (const auto& ent : topo.entities) {
        for (const auto& fn : ent.faces) faceMap[fn.id] = &fn;
        for (const auto& en : ent.edges) edgeMap[en.id] = &en;
    }

    // Verify O(1) triangleIndex <-> Face Handle & triangle area sum <= 0.5%
    const auto* brepSec = findSection(res.tcmsBytes, "BREP");
    assert(brepSec != nullptr);
    const std::uint8_t* brepPtr = reinterpret_cast<const std::uint8_t*>(res.tcmsBytes.constData()) + brepSec->byteOffset;
    Workspace::TcmsBrepHeader bh{};
    std::memcpy(&bh, brepPtr, sizeof(bh));
    const std::size_t posOff = sizeof(Workspace::TcmsBrepHeader)
                             + static_cast<std::size_t>(bh.entityCount) * sizeof(Workspace::TcmsEntityRecord)
                             + static_cast<std::size_t>(bh.faceSlotCount) * sizeof(Workspace::TcmsFaceSlotRecord);
    const std::size_t normOff = posOff + static_cast<std::size_t>(bh.vertexCount) * 3ULL * sizeof(float);
    const std::size_t idxOff  = normOff + static_cast<std::size_t>(bh.vertexCount) * 3ULL * sizeof(float);
    const std::size_t mapOff  = idxOff + static_cast<std::size_t>(bh.triangleCount) * 3ULL * sizeof(std::uint32_t);
    assert((posOff % 4U) == 0U && (normOff % 4U) == 0U && (idxOff % 4U) == 0U && (mapOff % 4U) == 0U);

    const float* brepPos = reinterpret_cast<const float*>(brepPtr + posOff);
    const std::uint32_t* brepIdx = reinterpret_cast<const std::uint32_t*>(brepPtr + idxOff);

    std::map<QString, double> meshAreaByFace;
    for (std::uint32_t t = 0; t < bh.triangleCount; ++t) {
        const QString fh = Workspace::TcmsPacketInspector::lookupFaceHandleByTriangle(res.tcmsBytes, t);
        assert(!fh.isEmpty() && faceMap.count(fh) == 1ULL);
        const auto span = Workspace::TcmsPacketInspector::lookupTriangleSpanForFace(res.tcmsBytes, fh);
        assert(t >= span.first && t < span.first + span.second);

        const std::uint32_t i0 = brepIdx[t * 3U + 0U];
        const std::uint32_t i1 = brepIdx[t * 3U + 1U];
        const std::uint32_t i2 = brepIdx[t * 3U + 2U];
        const Eigen::Vector3d v0(brepPos[i0 * 3U + 0U], brepPos[i0 * 3U + 1U], brepPos[i0 * 3U + 2U]);
        const Eigen::Vector3d v1(brepPos[i1 * 3U + 0U], brepPos[i1 * 3U + 1U], brepPos[i1 * 3U + 2U]);
        const Eigen::Vector3d v2(brepPos[i2 * 3U + 0U], brepPos[i2 * 3U + 1U], brepPos[i2 * 3U + 2U]);
        meshAreaByFace[fh] += 0.5 * (v1 - v0).cross(v2 - v0).norm();
    }

    for (const auto& [fh, node] : faceMap) {
        const double triArea = meshAreaByFace[fh];
        const double relErr = std::abs(triArea - node->areaMm2) / std::max(1e-6, node->areaMm2);
        if (node->surfType == QLatin1String("Plane") && node->innerLoops == 0) {
            // Pure planar faces without curved inner holes match within <= 1e-4 mm^2 (or fillet boundary chord <= 0.5%)
            assert(relErr <= 0.005);
        } else {
            assert(relErr <= 0.005);
        }
    }

    // Verify O(1) segmentIndex <-> Edge Handle (including T2 notch cut boundary!) & polyline length <= 0.5%
    const auto* bedgSec = findSection(res.tcmsBytes, "BEDG");
    assert(bedgSec != nullptr);
    const std::uint8_t* bedgPtr = reinterpret_cast<const std::uint8_t*>(res.tcmsBytes.constData()) + bedgSec->byteOffset;
    Workspace::TcmsBedgHeader eh{};
    std::memcpy(&eh, bedgPtr, sizeof(eh));
    const std::size_t segPosOff = sizeof(Workspace::TcmsBedgHeader)
                                + static_cast<std::size_t>(eh.edgeSlotCount) * sizeof(Workspace::TcmsEdgeSlotRecord);
    const float* segPos = reinterpret_cast<const float*>(bedgPtr + segPosOff);

    std::map<QString, double> polyLenByEdge;
    bool sawT2Edge = false;
    for (std::uint32_t s = 0; s < eh.segmentCount; ++s) {
        const QString ehId = Workspace::TcmsPacketInspector::lookupEdgeHandleBySegment(res.tcmsBytes, s);
        assert(!ehId.isEmpty() && edgeMap.count(ehId) == 1ULL);
        if (ehId.startsWith(QLatin1String("T2.E"))) sawT2Edge = true;
        const auto span = Workspace::TcmsPacketInspector::lookupSegmentSpanForEdge(res.tcmsBytes, ehId);
        assert(s >= span.first && s < span.first + span.second);

        const float* p = segPos + static_cast<std::size_t>(s) * 6U;
        const Eigen::Vector3d a(p[0], p[1], p[2]);
        const Eigen::Vector3d b(p[3], p[4], p[5]);
        polyLenByEdge[ehId] += (b - a).norm();
    }
    assert(sawT2Edge);
    for (const auto& [ehId, polyLen] : polyLenByEdge) {
        const double exactLen = edgeMap.at(ehId)->lengthMm;
        const double relErr = std::abs(polyLen - exactLen) / std::max(1e-6, exactLen);
        assert(relErr <= 0.005);
    }

    // Decode SK2D via profileVertexCount & profileTriCount and verify oblique 37° plane projection!
    const auto* skSec = findSection(res.tcmsBytes, "SK2D");
    assert(skSec != nullptr);
    const std::uint8_t* skPtr = reinterpret_cast<const std::uint8_t*>(res.tcmsBytes.constData()) + skSec->byteOffset;
    Workspace::TcmsSk2dHeader sh{};
    std::memcpy(&sh, skPtr, sizeof(sh));
    assert(sh.sketchCount >= 2U);
    assert(sh.profileCount >= 2U);
    assert(sh.profileVertexCount >= 12U && sh.profileTriCount >= 8U);

    const auto* skHdrs = reinterpret_cast<const Workspace::TcmsSketchHeader*>(skPtr + sizeof(Workspace::TcmsSk2dHeader));
    const std::size_t entRecOff = sizeof(Workspace::TcmsSk2dHeader) + static_cast<std::size_t>(sh.sketchCount) * sizeof(Workspace::TcmsSketchHeader);
    const auto* skEnts = reinterpret_cast<const Workspace::TcmsSketchEntityRecord*>(skPtr + entRecOff);
    const std::size_t skSegOff  = entRecOff + static_cast<std::size_t>(sh.entityRecordCount) * sizeof(Workspace::TcmsSketchEntityRecord);
    const float* skSegPos       = reinterpret_cast<const float*>(skPtr + skSegOff);
    const std::size_t skPtOff   = skSegOff + static_cast<std::size_t>(sh.segmentCount) * 6ULL * sizeof(float);
    const std::size_t skProfOff = skPtOff + static_cast<std::size_t>(sh.pointRecordCount) * sizeof(Workspace::TcmsSketchPointRecord);
    const auto* skProfs = reinterpret_cast<const Workspace::TcmsSketchProfileRecord*>(skPtr + skProfOff);
    const std::size_t profVertOff = skProfOff + static_cast<std::size_t>(sh.profileCount) * sizeof(Workspace::TcmsSketchProfileRecord);
    const std::size_t profIdxOff  = profVertOff + static_cast<std::size_t>(sh.profileVertexCount) * 3ULL * sizeof(float);
    assert((skSegOff % 4U) == 0U && (profVertOff % 4U) == 0U && (profIdxOff % 4U) == 0U);

    const float* profVerts = reinterpret_cast<const float*>(skPtr + profVertOff);
    const std::uint32_t* profIdx = reinterpret_cast<const std::uint32_t*>(skPtr + profIdxOff);

    const Eigen::Vector3d obOrig(obSk->plane().origin().x(), obSk->plane().origin().y(), obSk->plane().origin().z());
    const Eigen::Vector3d obNorm = Eigen::Vector3d(
        obSk->plane().normal().x(), obSk->plane().normal().y(), obSk->plane().normal().z()).normalized();

    bool checkedObliqueSegs = false;
    for (std::uint32_t e = 0; e < sh.entityRecordCount; ++e) {
        if (skEnts[e].sketchId != obSk->id()) continue;
        for (std::uint32_t s = 0; s < skEnts[e].segmentCount; ++s) {
            const float* sp = skSegPos + static_cast<std::size_t>(skEnts[e].firstSegment + s) * 6U;
            const Eigen::Vector3d pa(sp[0], sp[1], sp[2]);
            const Eigen::Vector3d pb(sp[3], sp[4], sp[5]);
            assert(std::abs(obNorm.dot(pa - obOrig)) <= 1e-4);
            assert(std::abs(obNorm.dot(pb - obOrig)) <= 1e-4);
            assert(std::abs(pa.z()) > 1.0); // Proves NOT flattened to Z = 0!
            checkedObliqueSegs = true;
        }
    }
    assert(checkedObliqueSegs);

    bool checkedObliqueProfs = false;
    double obliqueTriAreaSum = 0.0;
    for (std::uint32_t p = 0; p < sh.profileCount; ++p) {
        if (skProfs[p].sketchId != obSk->id()) continue;
        for (std::uint32_t t = 0; t < skProfs[p].triCount; ++t) {
            Eigen::Vector3d triP[3];
            for (std::uint32_t c = 0; c < 3U; ++c) {
                const std::uint32_t vi = profIdx[(skProfs[p].firstTri + t) * 3U + c];
                assert(vi < sh.profileVertexCount);
                triP[c] = Eigen::Vector3d(profVerts[vi * 3U + 0U], profVerts[vi * 3U + 1U], profVerts[vi * 3U + 2U]);
                assert(std::abs(obNorm.dot(triP[c] - obOrig) - 0.05) <= 1e-4);
                checkedObliqueProfs = true;
            }
            obliqueTriAreaSum += 0.5 * (triP[1] - triP[0]).cross(triP[2] - triP[0]).norm();
        }
    }
    assert(checkedObliqueProfs);
    // Multi-hole net area = 60*40 - 2 * pi * 5^2 = 2400 - 157.0796 = 2242.92 mm^2 (proves both holes subtracted!)
    const double expectedNetArea = 60.0 * 40.0 - 2.0 * kPi * 25.0;
    assert(std::abs(obliqueTriAreaSum - expectedNetArea) <= 5.0);
    (void)skHdrs;
}

void testEmptyWorkspaceAndCorruptedPacketNegatives()
{
    std::cout << "[Web-P0 T2.4] Empty workspace + corrupted TCMS v1 negative controls...\n";

    // Negative 1: Empty workspace produces valid >= 64B TCMS v1 packet with 0 tris / 0 segs
    Workspace::CadWorkspaceDocument emptyWs;
    const auto emptyRes = Workspace::WebSceneTessellator::tessellate(emptyWs);
    assert(emptyRes.ok);
    assert(emptyRes.tcmsBytes.size() >= 64);
    assert(emptyRes.brepTriangleCount == 0U && emptyRes.brepSegmentCount == 0U);
    verifyTwoTierAlignment(emptyRes.tcmsBytes);

    // Build a small valid box packet to corrupt systematically
    Model::PartDocument& part = emptyWs.partDocument();
    Model::Sketch* sk = part.addSketch(Geometry::Plane::XY());
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(20.0, 0.0);
    auto* p2 = sk->addPoint(20.0, 20.0);
    auto* p3 = sk->addPoint(0.0, 20.0);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    sk->recompute();
    auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(10.0);
    part.addFeature(std::move(ext));
    part.recompute();
    // Keep a second unconsumed sketch so SK2D has closed profile triangles too
    Model::Sketch* sk2 = part.addSketch(Geometry::Plane::XY());
    sk2->addCircle(sk2->addPoint(5.0, 5.0), 4.0);
    sk2->recompute();

    const auto goodRes = Workspace::WebSceneTessellator::tessellate(emptyWs);
    assert(goodRes.ok);
    const QByteArray goodPkt = goodRes.tcmsBytes;

    // Mutation A: Bad magic
    {
        QByteArray bad = goodPkt;
        bad[0] = 'X';
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code.startsWith(QLatin1String("ERR_TCMS_")));
    }

    // Mutation B: Truncated last 5 bytes
    {
        QByteArray bad = goodPkt.left(goodPkt.size() - 5);
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code.startsWith(QLatin1String("ERR_TCMS_")));
    }

    // Mutation C: Misaligned section byteOffset = 67 (not multiple of 8)
    {
        QByteArray bad = goodPkt;
        auto* sec0 = reinterpret_cast<Workspace::TcmsSectionEntry*>(bad.data() + sizeof(Workspace::TcmsHeaderV1));
        sec0->byteOffset = 67U;
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code == QLatin1String("ERR_TCMS_ALIGNMENT"));
    }

    // Mutation D: Out-of-bounds triToFaceSlot >= faceSlotCount
    {
        QByteArray bad = goodPkt;
        const auto* brepSec = findSection(bad, "BREP");
        assert(brepSec != nullptr);
        std::uint8_t* brepPtr = reinterpret_cast<std::uint8_t*>(bad.data()) + brepSec->byteOffset;
        Workspace::TcmsBrepHeader bh{};
        std::memcpy(&bh, brepPtr, sizeof(bh));
        const std::size_t mapOff = sizeof(Workspace::TcmsBrepHeader)
                                 + static_cast<std::size_t>(bh.entityCount) * sizeof(Workspace::TcmsEntityRecord)
                                 + static_cast<std::size_t>(bh.faceSlotCount) * sizeof(Workspace::TcmsFaceSlotRecord)
                                 + static_cast<std::size_t>(bh.vertexCount) * 6ULL * sizeof(float)
                                 + static_cast<std::size_t>(bh.triangleCount) * 3ULL * sizeof(std::uint32_t);
        auto* triMap = reinterpret_cast<std::uint32_t*>(brepPtr + mapOff);
        triMap[0] = bh.faceSlotCount + 5U;
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code == QLatin1String("ERR_TCMS_BAD_BREP"));
    }

    // Mutation E: Out-of-bounds profileIndices >= profileVertexCount
    {
        QByteArray bad = goodPkt;
        const auto* skSec = findSection(bad, "SK2D");
        assert(skSec != nullptr);
        std::uint8_t* skPtr = reinterpret_cast<std::uint8_t*>(bad.data()) + skSec->byteOffset;
        Workspace::TcmsSk2dHeader sh{};
        std::memcpy(&sh, skPtr, sizeof(sh));
        assert(sh.profileTriCount > 0U);
        const std::size_t profIdxOff = sizeof(Workspace::TcmsSk2dHeader)
            + static_cast<std::size_t>(sh.sketchCount) * sizeof(Workspace::TcmsSketchHeader)
            + static_cast<std::size_t>(sh.entityRecordCount) * sizeof(Workspace::TcmsSketchEntityRecord)
            + static_cast<std::size_t>(sh.segmentCount) * 6ULL * sizeof(float)
            + static_cast<std::size_t>(sh.pointRecordCount) * sizeof(Workspace::TcmsSketchPointRecord)
            + static_cast<std::size_t>(sh.profileCount) * sizeof(Workspace::TcmsSketchProfileRecord)
            + static_cast<std::size_t>(sh.profileVertexCount) * 3ULL * sizeof(float);
        auto* pIdx = reinterpret_cast<std::uint32_t*>(skPtr + profIdxOff);
        pIdx[0] = sh.profileVertexCount + 99U;
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code == QLatin1String("ERR_TCMS_BAD_SK2D"));
    }

    // Mutation F: uint32_t overflow probe (byteOffset = 0xFFFFFFF8, byteLength = 64)
    {
        QByteArray bad = goodPkt;
        auto* sec0 = reinterpret_cast<Workspace::TcmsSectionEntry*>(bad.data() + sizeof(Workspace::TcmsHeaderV1));
        sec0->byteOffset = 0xFFFFFFF8U; // 8-byte aligned, wraps 32-bit if added in uint32_t!
        sec0->byteLength = 64U;
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code == QLatin1String("ERR_TCMS_SECTION_BOUNDS"));
    }

    // Mutation G: Missing STRN section (renamed to unknown "STRX") while BREP references non-zero handleStrId
    {
        QByteArray bad = goodPkt;
        auto* sec0 = reinterpret_cast<Workspace::TcmsSectionEntry*>(bad.data() + sizeof(Workspace::TcmsHeaderV1));
        assert(std::memcmp(sec0->fourCC, "STRN", 4) == 0);
        std::memcpy(sec0->fourCC, "STRX", 4);
        QString code;
        assert(!Workspace::TcmsPacketInspector::validatePacket(bad, &code));
        assert(code.startsWith(QLatin1String("ERR_TCMS_")));
    }

    // Mutation H: Out-of-bounds SK2D nameStrId & BEDG entityIndex / adjFaceSlot0
    {
        QByteArray badSkName = goodPkt;
        const auto* skSec = findSection(badSkName, "SK2D");
        assert(skSec != nullptr);
        auto* skHdr0 = reinterpret_cast<Workspace::TcmsSketchHeader*>(
            badSkName.data() + skSec->byteOffset + sizeof(Workspace::TcmsSk2dHeader));
        skHdr0->nameStrId = 999999U;
        QString code1;
        assert(!Workspace::TcmsPacketInspector::validatePacket(badSkName, &code1));
        assert(code1 == QLatin1String("ERR_TCMS_BAD_SK2D"));

        QByteArray badBedgRef = goodPkt;
        const auto* bedgSec = findSection(badBedgRef, "BEDG");
        assert(bedgSec != nullptr);
        auto* edge0 = reinterpret_cast<Workspace::TcmsEdgeSlotRecord*>(
            badBedgRef.data() + bedgSec->byteOffset + sizeof(Workspace::TcmsBedgHeader));
        edge0->adjFaceSlot0 = 999999U;
        QString code2;
        assert(!Workspace::TcmsPacketInspector::validatePacket(badBedgRef, &code2));
        assert(code2 == QLatin1String("ERR_TCMS_BAD_BEDG"));

        // Duplicate singleton FourCC ("BREP" appearing twice) MUST fail with ERR_TCMS_DUPLICATE_SECTION!
        QByteArray dupSec = goodPkt;
        Workspace::TcmsHeaderV1 dh{};
        std::memcpy(&dh, dupSec.constData(), sizeof(dh));
        assert(dh.sectionCount >= 3U);
        auto* dir = reinterpret_cast<Workspace::TcmsSectionEntry*>(dupSec.data() + sizeof(Workspace::TcmsHeaderV1));
        std::memcpy(dir[2].fourCC, dir[1].fourCC, 4); // Duplicate "BREP"
        QString code3;
        assert(!Workspace::TcmsPacketInspector::validatePacket(dupSec, &code3));
        assert(code3 == QLatin1String("ERR_TCMS_DUPLICATE_SECTION"));
    }

    // Positive 5: Centered symmetric cube rotated 45° around COM in GhostPreview MUST emit non-empty GPRE!
    {
        Workspace::CadWorkspaceDocument symWs;
        Model::PartDocument& symPart = symWs.partDocument();
        Model::Sketch* cSk = symPart.addSketch(Geometry::Plane(
            Geometry::Point3(0.0, 0.0, -20.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        auto* cp0 = cSk->addPoint(-20.0, -20.0);
        auto* cp1 = cSk->addPoint(20.0, -20.0);
        auto* cp2 = cSk->addPoint(20.0, 20.0);
        auto* cp3 = cSk->addPoint(-20.0, 20.0);
        cSk->addLine(cp0, cp1);
        cSk->addLine(cp1, cp2);
        cSk->addLine(cp2, cp3);
        cSk->addLine(cp3, cp0);
        cSk->recompute();
        auto cExt = std::make_unique<Model::ExtrudeFeature>(symPart.nextObjectId());
        cExt->setSketch(cSk);
        cExt->setDepth(40.0); // Centered [-20, 20]^3 cube -> COM = (0, 0, 0)
        symPart.addFeature(std::move(cExt));
        symPart.recompute();

        auto rotGhost = symWs.forkForSinglePreview();
        Model::IFeature* ghostBase = rotGhost->partDocument().features().front();
        auto rotFeat = std::make_unique<Model::TransformBodyFeature>(rotGhost->partDocument().nextObjectId());
        rotFeat->setTargetBody(ghostBase);
        rotFeat->setRotationEulerDeg(Geometry::Vector3(0.0, 0.0, 45.0)); // Pure 45° Z rotation around (0,0,0)!
        rotGhost->partDocument().addFeature(std::move(rotFeat));
        rotGhost->partDocument().recompute();

        const auto gRes = Workspace::WebSceneTessellator::tessellate(symWs, {}, rotGhost.get());
        assert(gRes.ok);
        verifyTwoTierAlignment(gRes.tcmsBytes);
        const auto* gpreSec = findSection(gRes.tcmsBytes, "GPRE");
        assert(gpreSec != nullptr && gpreSec->itemCount == 12U); // 12 triangles of rotated ghost cube!
    }

    // Positive 6 + Negative 6: Pure Layer-2 2D multi-hole bridge ear-clipper & self-intersecting bowtie rejection
    {
        const std::vector<Eigen::Vector2d> outerWithDupAndCollinear = {
            {0.0, 0.0}, {30.0, 0.0}, {60.0, 0.0}, {60.0, 40.0}, {0.0, 40.0}, {0.0, 0.0}
        };
        const std::vector<std::vector<Eigen::Vector2d>> twoRectHoles = {
            {{10.0, 10.0}, {22.0, 10.0}, {22.0, 26.0}, {10.0, 26.0}},
            {{36.0, 12.0}, {50.0, 12.0}, {50.0, 28.0}, {36.0, 28.0}}
        };
        std::vector<Eigen::Vector2d> outV;
        std::vector<std::uint32_t> outI;
        assert(Workspace::WebSceneTessellator::triangulatePolygonWithHoles2D(
            outerWithDupAndCollinear, twoRectHoles, outV, outI));
        assert(!outI.empty() && (outI.size() % 3ULL) == 0ULL);
        double areaSum = 0.0;
        for (std::size_t t = 0; t + 2ULL < outI.size(); t += 3ULL) {
            assert(outI[t] < outV.size() && outI[t + 1] < outV.size() && outI[t + 2] < outV.size());
            const auto& a = outV[outI[t]];
            const auto& b = outV[outI[t + 1]];
            const auto& c = outV[outI[t + 2]];
            areaSum += 0.5 * ((b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x()));
        }
        // Expected exact net area = 60*40 - 12*16 - 14*16 = 2400 - 192 - 224 = 1984.0 mm^2
        assert(std::abs(areaSum - 1984.0) <= 1e-6);

        // Self-intersecting bowtie figure-8 polygon MUST return false cleanly with 0 triangles!
        const std::vector<Eigen::Vector2d> bowtie = {{0.0, 0.0}, {20.0, 20.0}, {20.0, 0.0}, {0.0, 20.0}};
        std::vector<Eigen::Vector2d> badV;
        std::vector<std::uint32_t> badI;
        assert(!Workspace::WebSceneTessellator::triangulatePolygonWithHoles2D(bowtie, {}, badV, badI));
        assert(badI.empty());
    }
}

} // namespace

int main()
{
    testBoxZeroDiagonalsAndCylinderZeroSeam();
    testTransformLocationCrackFreeAndSharedTShapeLookup();
    testFullCompositeSceneBidirectionalMapsAndSk2d();
    testEmptyWorkspaceAndCorruptedPacketNegatives();
    std::cout << "All WebP0TcmsSceneTessellatorTest assertions PASSED!\n";
    return 0;
}
