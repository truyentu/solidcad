// libs/TubeCAD.Workspace/src/BRepTopologyExtractor.cpp
// Layer 2 BRepNet-style Winged Half-Edge Topology Graph Extractor (AD-02/AD-04, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include "BRepTopologyEdgeBuilder.h"

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Geom_BSplineSurface.hxx>
#include <NCollection_DataMap.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_State.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace TubeCAD::Workspace {

namespace {

constexpr double kPi = 3.14159265358979323846;

QString topoRoleToString(Model::TopoRole r)
{
    switch (r) {
        case Model::TopoRole::TopCap:              return QStringLiteral("TopCap");
        case Model::TopoRole::BottomCap:           return QStringLiteral("BottomCap");
        case Model::TopoRole::SideWall:            return QStringLiteral("SideWall");
        case Model::TopoRole::FilletFace:          return QStringLiteral("FilletFace");
        case Model::TopoRole::ChamferFace:         return QStringLiteral("ChamferFace");
        case Model::TopoRole::RevolveFace:         return QStringLiteral("RevolveFace");
        case Model::TopoRole::StlTrimmedCap:       return QStringLiteral("StlTrimmedCap");
        case Model::TopoRole::OffsetFace:          return QStringLiteral("OffsetFace");
        case Model::TopoRole::ShellInnerWall:      return QStringLiteral("ShellInnerWall");
        case Model::TopoRole::HoleCylindricalWall: return QStringLiteral("HoleCylindricalWall");
        case Model::TopoRole::SplitCap:            return QStringLiteral("SplitCap");
        case Model::TopoRole::TubeOuterWall:       return QStringLiteral("TubeOuterWall");
        case Model::TopoRole::TubeInnerWall:       return QStringLiteral("TubeInnerWall");
        case Model::TopoRole::TubeStartCap:        return QStringLiteral("TubeStartCap");
        case Model::TopoRole::TubeEndCap:          return QStringLiteral("TubeEndCap");
        case Model::TopoRole::TubeNotchCut:        return QStringLiteral("TubeNotchCut");
        case Model::TopoRole::TubeBendOuter:       return QStringLiteral("TubeBendOuter");
        case Model::TopoRole::TubeBendInner:       return QStringLiteral("TubeBendInner");
        case Model::TopoRole::SubDOuterSkin:       return QStringLiteral("SubDOuterSkin");
        case Model::TopoRole::SubDInnerSkin:       return QStringLiteral("SubDInnerSkin");
        case Model::TopoRole::SubDRim:             return QStringLiteral("SubDRim");
        case Model::TopoRole::SubDFlatPad:         return QStringLiteral("SubDFlatPad");
        case Model::TopoRole::SubDFlange:          return QStringLiteral("SubDFlange");
        case Model::TopoRole::SubDPanelSeamWall:   return QStringLiteral("SubDPanelSeamWall");
        case Model::TopoRole::GenericEdge:         return QStringLiteral("GenericEdge");
        default:                                   return QStringLiteral("GenericFace");
    }
}

long long qCoord(double v) noexcept
{
    return static_cast<long long>(std::llround(v * 100.0));
}

// Fast exact UV-domain quadrature for untrimmed multi-span Sub-D BSpline faces
// (avoids OCCT's O(spans * boundaryEdges) BRepGProp::SurfaceProperties bottleneck).
bool tryFastUntrimmedBSplineAreaCentroid(const TopoDS_Face& face,
                                         const BRepAdaptor_Surface& surf,
                                         int wireCnt,
                                         double& outArea,
                                         gp_Pnt& outCentroid)
{
    if (wireCnt != 1 || surf.GetType() != GeomAbs_BSplineSurface) return false;
    Handle(Geom_BSplineSurface) bs = surf.BSpline();
    if (bs.IsNull()) return false;

    Standard_Real u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;
    bs->Bounds(u1, u2, v1, v2);
    if (!std::isfinite(u1) || !std::isfinite(u2) || !std::isfinite(v1) || !std::isfinite(v2) ||
        u2 - u1 <= 1e-9 || v2 - v1 <= 1e-9) return false;

    const double tolU = 1e-4 * (u2 - u1);
    const double tolV = 1e-4 * (v2 - v1);
    for (TopExp_Explorer eExp(face, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        if (BRep_Tool::Degenerated(e)) continue;
        Standard_Real f = 0.0, l = 0.0;
        Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(e, face, f, l);
        if (pc.IsNull()) return false;
        const gp_Pnt2d pa = pc->Value(f);
        const gp_Pnt2d pm = pc->Value(0.5 * (f + l));
        const gp_Pnt2d pb = pc->Value(l);
        auto onBdy = [&](const gp_Pnt2d& p) {
            return std::abs(p.X() - u1) <= tolU || std::abs(p.X() - u2) <= tolU ||
                   std::abs(p.Y() - v1) <= tolV || std::abs(p.Y() - v2) <= tolV;
        };
        if (!onBdy(pa) || !onBdy(pm) || !onBdy(pb)) return false;
    }

    const int kN = (bs->NbUKnots() > 4 || bs->NbVKnots() > 4) ? 16 : 6;
    const double du = (u2 - u1) / kN;
    const double dv = (v2 - v1) / kN;
    double area = 0.0;
    double cx = 0.0, cy = 0.0, cz = 0.0;
    for (int iu = 0; iu < kN; ++iu) {
        const double u = u1 + (iu + 0.5) * du;
        for (int iv = 0; iv < kN; ++iv) {
            const double v = v1 + (iv + 0.5) * dv;
            gp_Pnt p;
            gp_Vec dU, dV;
            surf.D1(u, v, p, dU, dV);
            const double dA = dU.Crossed(dV).Magnitude() * du * dv;
            area += dA;
            cx += dA * p.X();
            cy += dA * p.Y();
            cz += dA * p.Z();
        }
    }
    if (!std::isfinite(area) || area <= 1e-9) return false;
    outArea = area;
    outCentroid = gp_Pnt(cx / area, cy / area, cz / area);
    return true;
}

struct RawExtractedFace {
    TopoDS_Face face;
    BRepFaceNode node;
    int mapIndex = 0;
};

void extractSingleShapeGraph(const QString& handlePrefix,
                             const QString& displayName,
                             bool isTubeMember,
                             int bodyRefId,
                             int creatorFeatureId,
                             const TopoDS_Shape& shape,
                             const TopoDS_Shape& ownerShapeForTopoRef,
                             const Model::FeatureShapeHistory* history,
                             BodyWingedGraph& outGraph,
                             std::map<QString, Model::TopoRef>& outHandleMap,
                             EntityShapeLookup* outLookup = nullptr)
{
    outGraph = BodyWingedGraph{};
    outGraph.handle = handlePrefix;
    outGraph.name = displayName;
    outGraph.isTubeMember = isTubeMember;
    outGraph.objectId = std::abs(bodyRefId);
    outGraph.ownerFeatureId = isTubeMember ? -1 : creatorFeatureId;
    if (outLookup) {
        *outLookup = EntityShapeLookup{};
        outLookup->shape = shape;
    }
    if (shape.IsNull()) return;
    const TopoDS_Shape& topoOwnerShape = ownerShapeForTopoRef.IsNull() ? shape : ownerShapeForTopoRef;

    try {
        TopExp_Explorer solidExp(shape, TopAbs_SOLID);
        if (solidExp.More()) {
            // CGFlag=Standard_False still computes CentreOfMass on the volume Gauss nodes while avoiding
            // infinite adaptive subdivision on symmetric bodies whose X/Y first moments are ~0.
            GProp_GProps vprops;
            const Standard_Real gkErr = BRepGProp::VolumePropertiesGK(
                shape, vprops, 1e-4, Standard_False, Standard_False, Standard_False, Standard_False);
            if (gkErr < 0.0 || !std::isfinite(vprops.Mass())) {
                vprops = GProp_GProps();
                BRepGProp::VolumeProperties(shape, vprops);
            }
            outGraph.volumeMm3 = std::abs(vprops.Mass());
            const gp_Pnt com = vprops.CentreOfMass();
            outGraph.centerOfMassMm = Eigen::Vector3d(com.X(), com.Y(), com.Z());
        }
    } catch (const Standard_Failure&) {
    }

    // Precompute owner bounding box ONCE per body (eliminates O(F + E) repeated BRepBndLib::Add calls).
    detail::CachedOwnerBBox ownerBox;
    try {
        Bnd_Box ob;
        BRepBndLib::Add(topoOwnerShape, ob);
        if (!ob.IsVoid()) {
            ob.Get(ownerBox.mn[0], ownerBox.mn[1], ownerBox.mn[2], ownerBox.mx[0], ownerBox.mx[1], ownerBox.mx[2]);
            ownerBox.valid = true;
        }
    } catch (const Standard_Failure&) {
    }

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    std::vector<RawExtractedFace> rawFaces;
    rawFaces.reserve(static_cast<std::size_t>(faceMap.Extent()));

    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face face = TopoDS::Face(faceMap(i));
        if (face.IsNull()) continue;
        try {
            BRepAdaptor_Surface surf(face);
            const GeomAbs_SurfaceType st = surf.GetType();
            int wireCnt = 0;
            for (TopExp_Explorer wExp(face, TopAbs_WIRE); wExp.More(); wExp.Next()) ++wireCnt;

            double area = 0.0;
            gp_Pnt c(0.0, 0.0, 0.0);
            bool usedFastUntrimmedBSpline = tryFastUntrimmedBSplineAreaCentroid(face, surf, wireCnt, area, c);
            if (!usedFastUntrimmedBSpline) {
                GProp_GProps sprops;
                if (st == GeomAbs_BSplineSurface || st == GeomAbs_BezierSurface) {
                    BRepGProp::SurfaceProperties(face, sprops, 1e-3);
                } else {
                    BRepGProp::SurfaceProperties(face, sprops);
                }
                area = sprops.Mass();
                c = sprops.CentreOfMass();
            }
            if (!std::isfinite(area) || area <= 1e-9) continue;

            BRepFaceNode fn;
            fn.areaMm2 = area;
            fn.centroidMm = Eigen::Vector3d(c.X(), c.Y(), c.Z());
            fn.samplePointMm = fn.centroidMm;

            Model::TopoGeomKind faceGeomKind = Model::TopoGeomKind::OtherSurface;
            std::array<double, 3> topoFaceNormal = {0.0, 0.0, 1.0};
            bool hasTopoFaceNormal = false;
            switch (st) {
                case GeomAbs_Plane: {
                    fn.surfType = QStringLiteral("Plane");
                    faceGeomKind = Model::TopoGeomKind::Plane;
                    gp_Dir d = surf.Plane().Axis().Direction();
                    if (face.Orientation() == TopAbs_REVERSED) d.Reverse();
                    fn.normalOrAxis = Eigen::Vector3d(d.X(), d.Y(), d.Z()).normalized();
                    topoFaceNormal = {d.X(), d.Y(), d.Z()};
                    hasTopoFaceNormal = true;
                    break;
                }
                case GeomAbs_Cylinder: {
                    fn.surfType = QStringLiteral("Cylinder");
                    faceGeomKind = Model::TopoGeomKind::Cylinder;
                    const gp_Cylinder cyl = surf.Cylinder();
                    fn.radiusMm = cyl.Radius();
                    const gp_Dir ax = cyl.Axis().Direction();
                    fn.normalOrAxis = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
                    break;
                }
                case GeomAbs_Cone: {
                    fn.surfType = QStringLiteral("Cone");
                    faceGeomKind = Model::TopoGeomKind::Cone;
                    const gp_Dir ax = surf.Cone().Axis().Direction();
                    fn.normalOrAxis = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
                    break;
                }
                case GeomAbs_Sphere: {
                    fn.surfType = QStringLiteral("Sphere");
                    faceGeomKind = Model::TopoGeomKind::Sphere;
                    fn.radiusMm = surf.Sphere().Radius();
                    break;
                }
                case GeomAbs_Torus: {
                    fn.surfType = QStringLiteral("Torus");
                    faceGeomKind = Model::TopoGeomKind::Torus;
                    fn.radiusMm = surf.Torus().MinorRadius();
                    const gp_Dir ax = surf.Torus().Axis().Direction();
                    fn.normalOrAxis = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
                    break;
                }
                case GeomAbs_BSplineSurface:
                case GeomAbs_BezierSurface:
                    fn.surfType = QStringLiteral("BSplineSurface");
                    faceGeomKind = Model::TopoGeomKind::BSplineSurface;
                    break;
                default:
                    fn.surfType = QStringLiteral("OtherSurface");
                    break;
            }

            try {
                BRepGProp_Face pf(face);
                Standard_Real u1 = 0, u2 = 0, v1 = 0, v2 = 0;
                pf.Bounds(u1, u2, v1, v2);
                const Standard_Real um = 0.5 * (u1 + u2), vm = 0.5 * (v1 + v2);
                gp_Pnt pMid;
                gp_Vec nVec;
                pf.Normal(um, vm, pMid, nVec);
                if (usedFastUntrimmedBSpline) {
                    fn.samplePointMm = Eigen::Vector3d(pMid.X(), pMid.Y(), pMid.Z());
                } else {
                    BRepTopAdaptor_FClass2d cls(face, 1e-5);
                    if (cls.Perform(gp_Pnt2d(um, vm)) == TopAbs_IN) {
                        fn.samplePointMm = Eigen::Vector3d(pMid.X(), pMid.Y(), pMid.Z());
                    }
                }
                if (nVec.Magnitude() > 1e-9) {
                    const Eigen::Vector3d nv = Eigen::Vector3d(nVec.X(), nVec.Y(), nVec.Z()).normalized();
                    if (!hasTopoFaceNormal) {
                        topoFaceNormal = {nv.x(), nv.y(), nv.z()};
                        hasTopoFaceNormal = true;
                    }
                    if (st != GeomAbs_Plane && st != GeomAbs_Cylinder &&
                        st != GeomAbs_Cone && st != GeomAbs_Torus) {
                        fn.normalOrAxis = nv;
                    }
                }
            } catch (const Standard_Failure&) {
            }

            fn.innerLoops = std::max(0, wireCnt - 1);

            if (hasTopoFaceNormal) {
                Model::TopoRef& tr = fn.topoRef;
                tr.schemaVer = 2;
                tr.bodyId = bodyRefId;
                tr.creatorFeatureId = std::max(0, creatorFeatureId);
                tr.role = Model::TopoRole::GenericFace;
                tr.sketchEntityId = -1;
                tr.geomKind = faceGeomKind;
                tr.centroid = {c.X(), c.Y(), c.Z()};
                tr.normal = topoFaceNormal;
                tr.areaOrLength = area;
                if (history != nullptr) {
                    Model::SemanticFaceKey hk;
                    if (history->findFaceKey(face, hk) && hk.isMeaningful()) {
                        tr.creatorFeatureId = hk.creatorFeatureId;
                        tr.role = hk.role;
                        tr.profileIndex = hk.profileIndex;
                        tr.sketchEntityId = hk.sketchEntityId;
                        tr.instanceIndex = hk.instanceIndex;
                    }
                }
                tr.hasBboxNormalized = ownerBox.normalize(tr.centroid, tr.bboxNormalizedCentroid);
            }
            fn.role = topoRoleToString(fn.topoRef.role);
            fn.sketchEntityId = fn.topoRef.sketchEntityId;

            rawFaces.push_back({face, std::move(fn), i});
        } catch (const Standard_Failure&) {
        }
    }

    std::sort(rawFaces.begin(), rawFaces.end(), [](const RawExtractedFace& a, const RawExtractedFace& b) {
        return std::make_tuple(qCoord(a.node.centroidMm.z()), qCoord(a.node.centroidMm.y()), qCoord(a.node.centroidMm.x()),
                               qCoord(a.node.normalOrAxis.z()), qCoord(a.node.normalOrAxis.y()), qCoord(a.node.normalOrAxis.x()),
                               qCoord(a.node.areaMm2), a.mapIndex)
             < std::make_tuple(qCoord(b.node.centroidMm.z()), qCoord(b.node.centroidMm.y()), qCoord(b.node.centroidMm.x()),
                               qCoord(b.node.normalOrAxis.z()), qCoord(b.node.normalOrAxis.y()), qCoord(b.node.normalOrAxis.x()),
                               qCoord(b.node.areaMm2), b.mapIndex);
    });

    NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher> faceShapeToHandle;
    outGraph.faces.reserve(rawFaces.size());
    if (outLookup) outLookup->orderedFaces.reserve(rawFaces.size());
    for (std::size_t idx = 0; idx < rawFaces.size(); ++idx) {
        BRepFaceNode fn = std::move(rawFaces[idx].node);
        fn.id = QStringLiteral("%1.F%2").arg(handlePrefix).arg(static_cast<int>(idx + 1));
        faceShapeToHandle.Bind(rawFaces[idx].face, fn.id);
        if (outLookup) {
            outLookup->faceShapeToHandle.Bind(rawFaces[idx].face, fn.id);
            outLookup->orderedFaces.push_back(rawFaces[idx].face);
        }
        outHandleMap[fn.id] = fn.topoRef;
        outGraph.faces.push_back(std::move(fn));
    }

    detail::extractSingleShapeEdgesFast(
        handlePrefix, bodyRefId, creatorFeatureId, shape, topoOwnerShape, ownerBox,
        history, faceShapeToHandle, outGraph, outHandleMap, outLookup);
}

BRepTopologyReport extractPartOnlyInternal(const Model::PartDocument& partDoc,
                                           std::vector<EntityShapeLookup>* outLookups)
{
    BRepTopologyReport rep;
    auto active = partDoc.bodyRegistry().activeBodies();
    std::sort(active.begin(), active.end(),
              [](const Model::SolidBodyRecord& a, const Model::SolidBodyRecord& b) { return a.bodyId < b.bodyId; });

    int activeBodyOrdinal = 0;
    for (const auto& b : active) {
        if (b.shape.IsNull()) continue;
        ++activeBodyOrdinal;
        const int ownerFeatId = (b.lastFeatureId >= 0) ? b.lastFeatureId : b.sourceFeatureId;
        const Model::IFeature* feat = partDoc.feature(ownerFeatId);
        const Model::FeatureShapeHistory* hist = feat ? feat->shapeHistory() : nullptr;
        const TopoDS_Shape& topoOwnerShape = (feat && !feat->shape().IsNull()) ? feat->shape() : b.shape;
        BodyWingedGraph g;
        EntityShapeLookup lk;
        extractSingleShapeGraph(
            QStringLiteral("B%1").arg(activeBodyOrdinal),
            b.name.isEmpty() ? QStringLiteral("Solid Body #%1").arg(activeBodyOrdinal) : b.name,
            false, b.bodyId, std::max(0, ownerFeatId), b.shape, topoOwnerShape, hist, g, rep.handleToTopoRef,
            outLookups ? &lk : nullptr);
        rep.entities.push_back(std::move(g));
        if (outLookups) outLookups->push_back(std::move(lk));
    }
    return rep;
}

} // namespace

BRepTopologyReport BRepTopologyExtractor::extractPartOnly(const Model::PartDocument& partDoc)
{
    return extractPartOnlyInternal(partDoc, nullptr);
}

BRepTopologyReport BRepTopologyExtractor::extractWithShapeLookup(
    const CadWorkspaceDocument& ws,
    std::vector<EntityShapeLookup>& outLookups)
{
    outLookups.clear();
    BRepTopologyReport rep = extractPartOnlyInternal(ws.partDocument(), &outLookups);

    std::vector<const TubeCore::TubeFrameMember*> tubes;
    const auto& hiddenIds = ws.hiddenTubeMemberIds();
    for (const auto& m : ws.tubeAssembly().members()) {
        if (std::find(hiddenIds.begin(), hiddenIds.end(), m.id) != hiddenIds.end()) continue;
        if (!m.activeShape().IsNull()) tubes.push_back(&m);
    }
    std::sort(tubes.begin(), tubes.end(),
              [](const TubeCore::TubeFrameMember* a, const TubeCore::TubeFrameMember* b) { return a->id < b->id; });

    for (const auto* tm : tubes) {
        BodyWingedGraph g;
        EntityShapeLookup lk;
        const int tubeCreatorId = TubeCore::tubeCreatorFeatureId(tm->id);
        const Model::FeatureShapeHistory* tubeHist = &tm->activeShapeHistory();
        extractSingleShapeGraph(
            QStringLiteral("T%1").arg(tm->id), tm->name(),
            true, -tm->id, tubeCreatorId, tm->activeShape(), tm->activeShape(), tubeHist, g, rep.handleToTopoRef, &lk);
        lk.hasClampViolation = (tm->kind == TubeCore::TubeMemberKind::BentTube) &&
                               (!tm->bentValidation.valid || tm->bentValidation.hasClampViolation);
        rep.entities.push_back(std::move(g));
        outLookups.push_back(std::move(lk));
    }

    if (!ws.sheetMetalAssembly().empty()) {
        std::vector<const SheetMetalCore::SheetMetalPart*> smParts;
        for (const auto& sp : ws.sheetMetalAssembly().parts()) {
            if (!sp.foldedShape.IsNull()) smParts.push_back(&sp);
        }
        std::sort(smParts.begin(), smParts.end(),
                  [](const SheetMetalCore::SheetMetalPart* a, const SheetMetalCore::SheetMetalPart* b) { return a->id < b->id; });
        for (const auto* sp : smParts) {
            BodyWingedGraph g;
            EntityShapeLookup lk;
            extractSingleShapeGraph(
                QStringLiteral("SM%1").arg(sp->id),
                sp->name.isEmpty() ? QStringLiteral("SheetMetal_%1").arg(sp->id) : sp->name,
                false, sp->id, 0, sp->foldedShape, sp->foldedShape, nullptr, g, rep.handleToTopoRef, &lk);
            g.isSheetMetal = true;
            rep.entities.push_back(std::move(g));
            outLookups.push_back(std::move(lk));
        }
    }
    return rep;
}

BRepTopologyReport BRepTopologyExtractor::extract(const CadWorkspaceDocument& ws)
{
    std::vector<EntityShapeLookup> unused;
    return extractWithShapeLookup(ws, unused);
}

} // namespace TubeCAD::Workspace
