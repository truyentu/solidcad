// libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp
// Layer 2 B-Rep Face & Crack-Free Edge Tessellator for TCMS v1 (ZERO VTK, ZERO QtGui/QtWidgets).
#include <TubeCAD/Workspace/WebSceneTessellator.h>
#include "SandboxRpcSheetMetalTools.h"
#include "WebSceneSurfaceTessellator.h"
#include "WebSceneTessellatorInternal.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <chrono>

namespace TubeCAD::Workspace {

namespace {

std::uint16_t mapSurfTypeEnum(const QString& st) noexcept
{
    if (st == QLatin1String("Plane"))          return 0U;
    if (st == QLatin1String("Cylinder"))       return 1U;
    if (st == QLatin1String("Cone"))           return 2U;
    if (st == QLatin1String("Sphere"))         return 3U;
    if (st == QLatin1String("Torus"))          return 4U;
    if (st == QLatin1String("BSplineSurface")) return 5U;
    return 6U;
}

std::uint16_t mapCurveTypeEnum(const QString& ct) noexcept
{
    if (ct == QLatin1String("Line"))         return 0U;
    if (ct == QLatin1String("Circle"))       return 1U;
    if (ct == QLatin1String("Ellipse"))      return 2U;
    if (ct == QLatin1String("BSplineCurve")) return 3U;
    return 4U;
}

std::uint16_t mapConvexityEnum(Model::DihedralConvexity cv) noexcept
{
    switch (cv) {
        case Model::DihedralConvexity::Convex:  return 0U;
        case Model::DihedralConvexity::Concave: return 1U;
        case Model::DihedralConvexity::Smooth:  return 2U;
        default:                                return 3U;
    }
}

bool isSeamOnlyEdge(const TopoDS_Edge& edge, const TopTools_ListOfShape& adjacentFaces)
{
    if (adjacentFaces.IsEmpty()) return false;
    const TopoDS_Face firstFace = TopoDS::Face(adjacentFaces.First());
    for (TopTools_ListIteratorOfListOfShape it(adjacentFaces); it.More(); it.Next()) {
        if (!it.Value().IsSame(firstFace)) return false;
    }
    return BRep_Tool::IsClosed(edge, firstFace) == Standard_True;
}

struct EntityTessInput {
    const BodyWingedGraph* graph = nullptr;
    const EntityShapeLookup* lookup = nullptr;
    bool isGhost = false;
    bool isCutGhost = false;
};

struct EncodedBrepAndBedg {
    QByteArray brepPayload;
    QByteArray bedgPayload;
    std::uint32_t entityCount = 0U, faceSlotCount = 0U, vertexCount = 0U, triangleCount = 0U;
    std::uint32_t edgeSlotCount = 0U, segmentCount = 0U;
    bool anyClampViolation = false;
};

bool discretizeCrackFreeWorldEdge(const TopoDS_Edge& edge,
                                  const TopTools_ListOfShape* adjFaces,
                                  double linearDefl,
                                  std::vector<gp_Pnt>& outPts)
{
    outPts.clear();
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return false;
    if (adjFaces && !adjFaces->IsEmpty()) {
        for (TopTools_ListIteratorOfListOfShape it(*adjFaces); it.More(); it.Next()) {
            const TopoDS_Face adjFace = TopoDS::Face(it.Value());
            TopLoc_Location faceLoc;
            const Handle(Poly_Triangulation)& faceTri = BRep_Tool::Triangulation(adjFace, faceLoc);
            if (faceTri.IsNull() || !faceTri->HasGeometry()) continue;
            const Handle(Poly_PolygonOnTriangulation)& poly =
                BRep_Tool::PolygonOnTriangulation(edge, faceTri, faceLoc);
            if (poly.IsNull() || poly->NbNodes() < 2) continue;

            const bool hasLoc = !faceLoc.IsIdentity();
            const gp_Trsf trsf = hasLoc ? faceLoc.Transformation() : gp_Trsf();
            outPts.reserve(static_cast<std::size_t>(poly->NbNodes()));
            for (int k = 1; k <= poly->NbNodes(); ++k) {
                const int nodeIdx = poly->Node(k);
                if (nodeIdx < 1 || nodeIdx > faceTri->NbNodes()) { outPts.clear(); break; }
                const gp_Pnt rawP = faceTri->Node(nodeIdx);
                outPts.push_back(hasLoc ? rawP.Transformed(trsf) : rawP);
            }
            if (outPts.size() >= 2ULL) return true;
        }
    }
    try {
        BRepAdaptor_Curve crv(edge);
        const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
        if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) return false;
        if (crv.GetType() == GeomAbs_Line) {
            outPts.push_back(crv.Value(u0));
            outPts.push_back(crv.Value(u1));
            return true;
        }
        GCPnts_TangentialDeflection disc(crv, 0.06, std::max(0.01, linearDefl), 2);
        if (disc.NbPoints() >= 2) {
            outPts.reserve(static_cast<std::size_t>(disc.NbPoints()));
            for (int k = 1; k <= disc.NbPoints(); ++k) outPts.push_back(disc.Value(k));
            return true;
        }
        for (int k = 0; k <= 24; ++k) {
            outPts.push_back(crv.Value(u0 + (u1 - u0) * (static_cast<double>(k) / 24.0)));
        }
        return true;
    } catch (const Standard_Failure&) {
        outPts.clear();
        return false;
    }
}

EncodedBrepAndBedg encodeBrepAndBedgSubblocks(const std::vector<EntityTessInput>& inputs,
                                              double linearDeflectionMm,
                                              double angularDeflectionRad,
                                              detail::StringPoolBuilder& strPool,
                                              detail::SceneBoundsAccumulator* outBounds,
                                              const CadWorkspaceDocument* overlayWs = nullptr)
{
    EncodedBrepAndBedg out;
    const double linDefl = std::clamp(linearDeflectionMm, 0.005, 5.0);
    const double angDefl = std::clamp(angularDeflectionRad, 0.02, 1.0);

    std::vector<TcmsEntityRecord> entityRecs;
    std::vector<TcmsFaceSlotRecord> faceSlots;
    std::vector<float> positions, normals, segPositions;
    std::vector<std::uint32_t> indices, triToFaceSlot, segToEdgeSlot;
    std::vector<TcmsEdgeSlotRecord> edgeSlots;
    entityRecs.reserve(inputs.size());

    for (const EntityTessInput& in : inputs) {
        if (!in.graph || !in.lookup || in.lookup->shape.IsNull()) continue;
        const TopoDS_Shape& shape = in.lookup->shape;
        double entLinDefl = linDefl, entAngDefl = angDefl;
        detail::adjustSurfaceTessDeflection(overlayWs, *in.graph, entLinDefl, entAngDefl);
        try {
            BRepMesh_IncrementalMesh mesher(shape, entLinDefl, Standard_False, entAngDefl, Standard_False);
            (void)mesher;
        } catch (const Standard_Failure&) {}

        const auto entityIndex = static_cast<std::uint32_t>(entityRecs.size());
        const auto firstFaceSlot = static_cast<std::uint32_t>(faceSlots.size());
        QHash<QString, std::uint32_t> localFaceHandleToSlot;

        const std::uint32_t baseColor = in.isGhost
            ? (in.isCutGhost ? 0xF87171CCU : 0x38BDF8CCU)
            : (in.graph->isSheetMetal ? 0x22D3EEFFU
               : (in.lookup->hasClampViolation ? 0xEF4444FFU : 0x60A5FAFFU));
        if (in.lookup->hasClampViolation) out.anyClampViolation = true;

        const std::size_t faceCount = std::min(in.graph->faces.size(), in.lookup->orderedFaces.size());
        for (std::size_t fIdx = 0; fIdx < faceCount; ++fIdx) {
            const BRepFaceNode& fNode = in.graph->faces[fIdx];
            const TopoDS_Face& face = in.lookup->orderedFaces[fIdx];
            const auto slotIdx = static_cast<std::uint32_t>(faceSlots.size());
            localFaceHandleToSlot.insert(fNode.id, slotIdx);

            TcmsFaceSlotRecord fs{};
            fs.handleStrId = strPool.intern(fNode.id);
            fs.entityIndex = entityIndex;
            fs.surfTypeEnum = mapSurfTypeEnum(fNode.surfType);
            fs.topoRoleEnum = static_cast<std::uint16_t>(fNode.topoRef.role);
            fs.firstTriangle = static_cast<std::uint32_t>(indices.size() / 3ULL);
            fs.rgba8Color = baseColor;

            TopLoc_Location faceLoc;
            const Handle(Poly_Triangulation)& tri = BRep_Tool::Triangulation(face, faceLoc);
            if (!tri.IsNull() && tri->HasGeometry()) {
                const int nbNodes = tri->NbNodes(), nbTris = tri->NbTriangles();
                const auto baseVert = static_cast<std::uint32_t>(positions.size() / 3ULL);
                const bool hasLoc = !faceLoc.IsIdentity();
                const gp_Trsf trsf = hasLoc ? faceLoc.Transformation() : gp_Trsf();
                const bool reversed = (face.Orientation() == TopAbs_REVERSED);

                std::vector<gp_Pnt> worldNodes(static_cast<std::size_t>(nbNodes));
                for (int n = 1; n <= nbNodes; ++n) {
                    const gp_Pnt wp = hasLoc ? tri->Node(n).Transformed(trsf) : tri->Node(n);
                    worldNodes[static_cast<std::size_t>(n - 1)] = wp;
                    const float fx = static_cast<float>(wp.X()), fy = static_cast<float>(wp.Y()), fz = static_cast<float>(wp.Z());
                    positions.insert(positions.end(), {fx, fy, fz});
                    if (outBounds) outBounds->expand(fx, fy, fz);
                }

                std::vector<Eigen::Vector3d> fallbackNormals(static_cast<std::size_t>(nbNodes), Eigen::Vector3d::Zero());
                for (int t = 1; t <= nbTris; ++t) {
                    int n1 = 0, n2 = 0, n3 = 0;
                    tri->Triangle(t).Get(n1, n2, n3);
                    if (n1 < 1 || n1 > nbNodes || n2 < 1 || n2 > nbNodes || n3 < 1 || n3 > nbNodes) continue;
                    if (reversed) std::swap(n2, n3);

                    const gp_Pnt& pa = worldNodes[static_cast<std::size_t>(n1 - 1)];
                    const gp_Pnt& pb = worldNodes[static_cast<std::size_t>(n2 - 1)];
                    const gp_Pnt& pc = worldNodes[static_cast<std::size_t>(n3 - 1)];
                    const Eigen::Vector3d e1(pb.X() - pa.X(), pb.Y() - pa.Y(), pb.Z() - pa.Z());
                    const Eigen::Vector3d e2(pc.X() - pa.X(), pc.Y() - pa.Y(), pc.Z() - pa.Z());
                    const Eigen::Vector3d areaVec(
                        e1.y() * e2.z() - e1.z() * e2.y(),
                        e1.z() * e2.x() - e1.x() * e2.z(),
                        e1.x() * e2.y() - e1.y() * e2.x());
                    fallbackNormals[static_cast<std::size_t>(n1 - 1)] += areaVec;
                    fallbackNormals[static_cast<std::size_t>(n2 - 1)] += areaVec;
                    fallbackNormals[static_cast<std::size_t>(n3 - 1)] += areaVec;

                    indices.insert(indices.end(), {
                        baseVert + static_cast<std::uint32_t>(n1 - 1),
                        baseVert + static_cast<std::uint32_t>(n2 - 1),
                        baseVert + static_cast<std::uint32_t>(n3 - 1)});
                    triToFaceSlot.push_back(slotIdx);
                    ++fs.triangleCount;
                }

                const bool hasUv = (tri->HasUVNodes() == Standard_True);
                BRepGProp_Face propFace(face);
                for (int n = 1; n <= nbNodes; ++n) {
                    Eigen::Vector3d chosenN(0.0, 0.0, 1.0);
                    bool gotAnalytic = false;
                    if (hasUv) {
                        try {
                            const gp_Pnt2d uv = tri->UVNode(n);
                            gp_Pnt pDummy;
                            gp_Vec vNor;
                            propFace.Normal(uv.X(), uv.Y(), pDummy, vNor);
                            if (vNor.SquareMagnitude() > 1e-24) {
                                vNor.Normalize();
                                chosenN = Eigen::Vector3d(vNor.X(), vNor.Y(), vNor.Z());
                                gotAnalytic = std::isfinite(chosenN.x()) && std::isfinite(chosenN.y()) && std::isfinite(chosenN.z());
                            }
                        } catch (const Standard_Failure&) {}
                    }
                    if (!gotAnalytic) {
                        const Eigen::Vector3d& fb = fallbackNormals[static_cast<std::size_t>(n - 1)];
                        if (fb.squaredNorm() > 1e-24) chosenN = fb.normalized();
                    }
                    normals.insert(normals.end(), {
                        static_cast<float>(chosenN.x()), static_cast<float>(chosenN.y()), static_cast<float>(chosenN.z())});
                }
            }
            faceSlots.push_back(fs);
        }

        TcmsEntityRecord er{};
        er.handleStrId = strPool.intern(in.graph->handle);
        er.nameStrId = strPool.intern(in.graph->name);
        er.entityFlags = (in.graph->isTubeMember ? 1U : 0U)
                       | (in.lookup->hasClampViolation ? 2U : 0U)
                       | (in.isGhost ? 4U : 0U)
                       | (in.isCutGhost ? 8U : 0U)
                       | (in.graph->isSheetMetal ? 16U : 0U);
        er.objectId = static_cast<std::int32_t>(in.graph->objectId);
        er.firstFaceSlot = firstFaceSlot;
        er.faceSlotCount = static_cast<std::uint32_t>(faceSlots.size()) - firstFaceSlot;
        entityRecs.push_back(er);

        TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);
        const std::size_t edgeCount = std::min(in.graph->edges.size(), in.lookup->orderedEdges.size());
        std::vector<gp_Pnt> polyPts;
        for (std::size_t edIdx = 0; edIdx < edgeCount; ++edIdx) {
            const BRepEdgeNode& eNode = in.graph->edges[edIdx];
            const TopoDS_Edge& edge = in.lookup->orderedEdges[edIdx];
            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
            const TopTools_ListOfShape* adjList = edgeToFaces.Contains(edge) ? &edgeToFaces.FindFromKey(edge) : nullptr;
            if (adjList && isSeamOnlyEdge(edge, *adjList)) continue;
            if (!discretizeCrackFreeWorldEdge(edge, adjList, linDefl, polyPts) || polyPts.size() < 2ULL) continue;

            const auto edgeSlotIdx = static_cast<std::uint32_t>(edgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(eNode.id);
            es.entityIndex = entityIndex;
            es.curveTypeEnum = mapCurveTypeEnum(eNode.curveType);
            es.convexityEnum = mapConvexityEnum(eNode.convexity);
            es.firstSegment = static_cast<std::uint32_t>(segToEdgeSlot.size());
            es.lengthMm = static_cast<float>(eNode.lengthMm);
            es.radiusMm = static_cast<float>(eNode.radiusMm);
            es.edgeFlags = eNode.isClosed ? 1U : 0U;
            if (eNode.adjacentFaceIds.size() >= 1) {
                const auto it0 = localFaceHandleToSlot.constFind(eNode.adjacentFaceIds[0]);
                if (it0 != localFaceHandleToSlot.cend()) es.adjFaceSlot0 = it0.value();
            }
            if (eNode.adjacentFaceIds.size() >= 2) {
                const auto it1 = localFaceHandleToSlot.constFind(eNode.adjacentFaceIds[1]);
                if (it1 != localFaceHandleToSlot.cend()) es.adjFaceSlot1 = it1.value();
            }

            for (std::size_t k = 0; k + 1ULL < polyPts.size(); ++k) {
                const gp_Pnt& pa = polyPts[k];
                const gp_Pnt& pb = polyPts[k + 1ULL];
                if (!std::isfinite(pa.X()) || !std::isfinite(pa.Y()) || !std::isfinite(pa.Z()) ||
                    !std::isfinite(pb.X()) || !std::isfinite(pb.Y()) || !std::isfinite(pb.Z())) continue;
                segPositions.insert(segPositions.end(), {
                    static_cast<float>(pa.X()), static_cast<float>(pa.Y()), static_cast<float>(pa.Z()),
                    static_cast<float>(pb.X()), static_cast<float>(pb.Y()), static_cast<float>(pb.Z())});
                segToEdgeSlot.push_back(edgeSlotIdx);
                ++es.segmentCount;
            }
            if (es.segmentCount > 0U) edgeSlots.push_back(es);
        }
    }

    if (overlayWs != nullptr && !overlayWs->sheetMetalAssembly().empty()) {
        detail::appendSheetMetalTcmsOverlayEdges(
            *overlayWs, strPool, entityRecs, edgeSlots, segPositions, segToEdgeSlot, outBounds);
    }
    if (overlayWs != nullptr) {
        detail::applySurfaceEntityStyling(*overlayWs, entityRecs, faceSlots);
        detail::appendSurfaceTcmsOverlayEdges(
            *overlayWs, strPool, entityRecs, edgeSlots, segPositions, segToEdgeSlot, outBounds);
    }

    out.entityCount = static_cast<std::uint32_t>(entityRecs.size());
    out.faceSlotCount = static_cast<std::uint32_t>(faceSlots.size());
    out.vertexCount = static_cast<std::uint32_t>(positions.size() / 3ULL);
    out.triangleCount = static_cast<std::uint32_t>(triToFaceSlot.size());
    out.edgeSlotCount = static_cast<std::uint32_t>(edgeSlots.size());
    out.segmentCount = static_cast<std::uint32_t>(segToEdgeSlot.size());

    TcmsBrepHeader bh{out.entityCount, out.faceSlotCount, out.vertexCount, out.triangleCount,
                      static_cast<float>(linDefl), static_cast<float>(angDefl), {0U, 0U}};
    detail::appendPod(out.brepPayload, bh);
    detail::appendPodVector(out.brepPayload, entityRecs);
    detail::appendPodVector(out.brepPayload, faceSlots);
    detail::appendPodVector(out.brepPayload, positions);
    detail::appendPodVector(out.brepPayload, normals);
    detail::appendPodVector(out.brepPayload, indices);
    detail::appendPodVector(out.brepPayload, triToFaceSlot);

    TcmsBedgHeader eh{out.edgeSlotCount, out.segmentCount, {0U, 0U}};
    detail::appendPod(out.bedgPayload, eh);
    detail::appendPodVector(out.bedgPayload, edgeSlots);
    detail::appendPodVector(out.bedgPayload, segPositions);
    detail::appendPodVector(out.bedgPayload, segToEdgeSlot);
    return out;
}

QByteArray buildGpreSectionPayload(const BRepTopologyReport& baseTopo,
                                   const CadWorkspaceDocument& ghostWs,
                                   double linDefl,
                                   double angDefl,
                                   detail::StringPoolBuilder& strPool,
                                   detail::SceneBoundsAccumulator& bounds,
                                   std::uint32_t& outGhostTris)
{
    std::vector<EntityShapeLookup> ghostLookups;
    const BRepTopologyReport ghostTopo = BRepTopologyExtractor::extractWithShapeLookup(ghostWs, ghostLookups);
    std::vector<EntityTessInput> deltaInputs;
    for (std::size_t i = 0; i < ghostTopo.entities.size() && i < ghostLookups.size(); ++i) {
        const BodyWingedGraph& ge = ghostTopo.entities[i];
        const BodyWingedGraph* origMatch = nullptr;
        for (const BodyWingedGraph& be : baseTopo.entities) {
            if (be.isTubeMember == ge.isTubeMember && be.isSheetMetal == ge.isSheetMetal && be.objectId == ge.objectId) {
                origMatch = &be; break;
            }
        }
        bool changed = (origMatch == nullptr), isCut = false;
        if (origMatch) {
            const double dVol = ge.volumeMm3 - origMatch->volumeMm3;
            const double dCom = (ge.centerOfMassMm - origMatch->centerOfMassMm).norm();
            if (std::abs(dVol) > 1e-4 || dCom > 1e-4 ||
                ge.faces.size() != origMatch->faces.size() || ge.edges.size() != origMatch->edges.size()) {
                changed = true;
                isCut = (dVol < -1e-3);
            } else {
                for (std::size_t f = 0; f < ge.faces.size(); ++f) {
                    const BRepFaceNode& gf = ge.faces[f];
                    const BRepFaceNode& bf = origMatch->faces[f];
                    if (std::abs(gf.areaMm2 - bf.areaMm2) > 1e-3 ||
                        (gf.centroidMm - bf.centroidMm).norm() > 1e-3 ||
                        (gf.normalOrAxis - bf.normalOrAxis).norm() > 1e-4) {
                        changed = true;
                        break;
                    }
                }
            }
        }
        if (changed) deltaInputs.push_back({&ge, &ghostLookups[i], true, isCut});
    }

    const EncodedBrepAndBedg sub = encodeBrepAndBedgSubblocks(deltaInputs, linDefl, angDefl, strPool, &bounds, &ghostWs);
    outGhostTris = sub.triangleCount;

    TcmsGpreHeader gh{};
    gh.brepByteOffset = sizeof(TcmsGpreHeader);
    gh.brepByteLength = static_cast<std::uint32_t>(sub.brepPayload.size());
    const std::size_t bedgOff = detail::alignUp8(static_cast<std::size_t>(gh.brepByteOffset) + gh.brepByteLength);
    gh.bedgByteOffset = static_cast<std::uint32_t>(bedgOff);
    gh.bedgByteLength = static_cast<std::uint32_t>(sub.bedgPayload.size());

    QByteArray gpre;
    gpre.reserve(static_cast<qsizetype>(bedgOff + sub.bedgPayload.size()));
    detail::appendPod(gpre, gh);
    gpre.append(sub.brepPayload);
    detail::padZeroTo8(gpre);
    gpre.append(sub.bedgPayload);
    return gpre;
}

} // namespace

TessellateSceneResult WebSceneTessellator::tessellate(
    const CadWorkspaceDocument& ws,
    const TessellateSceneOptions& opts,
    const CadWorkspaceDocument* stagedGhostPreview)
{
    const auto t0 = std::chrono::steady_clock::now();
    TessellateSceneResult res;
    detail::StringPoolBuilder strPool;
    detail::SceneBoundsAccumulator bounds;
    std::uint32_t headerFlags = 0U;

    std::vector<EntityShapeLookup> lookups;
    BRepTopologyReport topo;
    EncodedBrepAndBedg mainCad;

    if (opts.includeCadBRep) {
        topo = BRepTopologyExtractor::extractWithShapeLookup(ws, lookups);
        std::vector<EntityTessInput> inputs;
        inputs.reserve(topo.entities.size());
        for (std::size_t i = 0; i < topo.entities.size() && i < lookups.size(); ++i) {
            inputs.push_back({&topo.entities[i], &lookups[i], false, false});
        }
        mainCad = encodeBrepAndBedgSubblocks(
            inputs, opts.linearDeflectionMm, opts.angularDeflectionRad, strPool, &bounds, &ws);
        res.entityCount = mainCad.entityCount;
        res.faceSlotCount = mainCad.faceSlotCount;
        res.brepTriangleCount = mainCad.triangleCount;
        res.edgeSlotCount = mainCad.edgeSlotCount;
        res.brepSegmentCount = mainCad.segmentCount;
        headerFlags |= TcmsFlags::HasBrep | TcmsFlags::HasBedg;
        if (mainCad.anyClampViolation) headerFlags |= TcmsFlags::HasClampViolation;
    }

    QByteArray gprePayload;
    std::uint32_t gpreTris = 0U;
    if (opts.includeGhostPreview && stagedGhostPreview != nullptr) {
        if (!opts.includeCadBRep) topo = BRepTopologyExtractor::extract(ws);
        gprePayload = buildGpreSectionPayload(
            topo, *stagedGhostPreview, opts.linearDeflectionMm, opts.angularDeflectionRad, strPool, bounds, gpreTris);
        headerFlags |= TcmsFlags::HasGhost;
    }

    const CadWorkspaceDocument& ovWs = (opts.includeGhostPreview && stagedGhostPreview != nullptr)
        ? *stagedGhostPreview
        : ws;

    QByteArray sk2dPayload;
    if (opts.includeSketches) {
        sk2dPayload = detail::buildSk2dSectionPayload(ovWs, strPool, bounds, res.sketchCount);
        headerFlags |= TcmsFlags::HasSk2d;
    }

    QByteArray datmPayload;
    std::uint32_t datmItems = 0U;
    if (opts.includeDatums) {
        datmPayload = detail::buildDatmSectionPayload(ovWs, strPool, datmItems);
        headerFlags |= TcmsFlags::HasDatm;
    }

    QByteArray slodPayload;
    if (opts.includeStlLod && ovWs.rawScanMesh() && !ovWs.rawScanMesh()->empty()) {
        slodPayload = detail::buildSlodSectionPayload(ovWs, opts.stlTargetMaxTriangles, bounds, res.stlLodTriangleCount);
        if (!slodPayload.isEmpty()) headerFlags |= TcmsFlags::HasSlod;
    }

    std::vector<detail::RawSectionBlock> sections;
    sections.reserve(7);
    sections.push_back({{'S', 'T', 'R', 'N'}, strPool.count(), strPool.encodeSectionPayload()});
    if (opts.includeCadBRep) {
        sections.push_back({{'B', 'R', 'E', 'P'}, mainCad.triangleCount, std::move(mainCad.brepPayload)});
        sections.push_back({{'B', 'E', 'D', 'G'}, mainCad.segmentCount, std::move(mainCad.bedgPayload)});
    }
    if (!gprePayload.isEmpty()) sections.push_back({{'G', 'P', 'R', 'E'}, gpreTris, std::move(gprePayload)});
    if (opts.includeSketches) sections.push_back({{'S', 'K', '2', 'D'}, res.sketchCount, std::move(sk2dPayload)});
    if (opts.includeDatums) sections.push_back({{'D', 'A', 'T', 'M'}, datmItems, std::move(datmPayload)});
    if (!slodPayload.isEmpty()) sections.push_back({{'S', 'L', 'O', 'D'}, res.stlLodTriangleCount, std::move(slodPayload)});

    QByteArray pkt = detail::assembleTcmsPacketV1(
        headerFlags, opts.rpcRequestId, ws.computeWorkspaceStateHash(), bounds, sections);
    if (pkt.isEmpty()) {
        res.ok = false;
        res.errorCode = QStringLiteral("ERR_TCMS_OVERSIZED");
        res.errorMessage = QStringLiteral("TCMS v1 packet exceeded 256 MiB safety limit.");
        return res;
    }
    res.ok = true;
    res.tcmsBytes = std::move(pkt);
    res.tessellateTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::Workspace
