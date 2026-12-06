// libs/TubeCAD.Model/src/Features/RibFeature.cpp
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepIntCurveSurface_Inter.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

Eigen::Vector3d toEigen3(const Geometry::Point3& p) { return {p.x(), p.y(), p.z()}; }
Eigen::Vector3d toEigen3(const Geometry::Vector3& v) { return {v.x(), v.y(), v.z()}; }
gp_Pnt toGpPnt(const Eigen::Vector3d& v) { return gp_Pnt(v.x(), v.y(), v.z()); }

std::vector<double> rayHitsOnShape(const TopoDS_Shape& shape,
                                   const Eigen::Vector3d& origin,
                                   const Eigen::Vector3d& unitDir)
{
    std::vector<double> hits;
    try {
        const gp_Lin ray(toGpPnt(origin), gp_Dir(unitDir.x(), unitDir.y(), unitDir.z()));
        BRepIntCurveSurface_Inter inter;
        inter.Init(shape, ray, 1e-4);
        for (; inter.More(); inter.Next()) {
            const double w = inter.W();
            if (std::isfinite(w)) hits.push_back(w);
        }
    } catch (const Standard_Failure&) {}
    std::sort(hits.begin(), hits.end());
    std::vector<double> dedup;
    for (double w : hits) {
        if (dedup.empty() || std::abs(w - dedup.back()) > 1e-3) dedup.push_back(w);
    }
    return dedup;
}

bool buildPolygonPrism(const std::vector<Eigen::Vector3d>& polyPts,
                       const Eigen::Vector3d& extrudeOriginOffset,
                       const Eigen::Vector3d& extrudeVec,
                       TopoDS_Shape& outPrism)
{
    if (polyPts.size() < 3 || extrudeVec.norm() <= 1e-5) return false;
    BRepBuilderAPI_MakePolygon poly;
    for (const auto& p : polyPts) poly.Add(toGpPnt(p + extrudeOriginOffset));
    poly.Close();
    if (!poly.IsDone()) return false;
    BRepBuilderAPI_MakeFace mkFace(poly.Wire(), Standard_True);
    if (!mkFace.IsDone()) return false;
    BRepPrimAPI_MakePrism mkPrism(mkFace.Face(), gp_Vec(extrudeVec.x(), extrudeVec.y(), extrudeVec.z()), Standard_True);
    if (!mkPrism.IsDone()) return false;
    outPrism = mkPrism.Shape();
    return !outPrism.IsNull();
}

struct RibCurveSpec {
    int entityId = -1;
    std::vector<Eigen::Vector3d> pts3; // ordered start -> end on sketch plane
};

std::vector<RibCurveSpec> extractRibCurves(const Sketch& sketch)
{
    std::vector<RibCurveSpec> out;
    const auto& pl = sketch.plane();
    for (const SketchLine* l : sketch.lines()) {
        if (!l || l->isConstruction() || !l->startPoint() || !l->endPoint()) continue;
        const Eigen::Vector3d a = toEigen3(pl.toWorld3D(l->startPoint()->x(), l->startPoint()->y()));
        const Eigen::Vector3d b = toEigen3(pl.toWorld3D(l->endPoint()->x(), l->endPoint()->y()));
        if ((b - a).norm() > 1e-4) out.push_back({l->id(), {a, b}});
    }
    for (const SketchArc* arc : sketch.arcs()) {
        if (!arc || arc->isConstruction() || !arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
        const double r = arc->radius();
        if (!std::isfinite(r) || r <= 1e-4) continue;
        const double cx = arc->center()->x(), cy = arc->center()->y();
        const double a0 = arc->startAngle(), a1 = arc->endAngle();
        double sweep = a1 - a0;
        if (sweep <= 1e-6) sweep += 2.0 * kPi;
        const int steps = std::clamp(static_cast<int>(std::ceil(sweep * 180.0 / kPi / 7.5)), 8, 24);
        RibCurveSpec spec;
        spec.entityId = arc->id();
        spec.pts3.reserve(static_cast<size_t>(steps) + 1ULL);
        for (int i = 0; i <= steps; ++i) {
            const double ang = a0 + sweep * (static_cast<double>(i) / static_cast<double>(steps));
            spec.pts3.push_back(toEigen3(pl.toWorld3D(cx + r * std::cos(ang), cy + r * std::sin(ang))));
        }
        out.push_back(std::move(spec));
    }
    return out;
}

double firstWallEmbedDepth(const TopoDS_Shape& baseCopy, const Eigen::Vector3d& src,
                           const Eigen::Vector3d& rayDir, const Eigen::Vector3d& tangentNudge)
{
    auto hits = rayHitsOnShape(baseCopy, src, rayDir);
    if (hits.size() < 2) hits = rayHitsOnShape(baseCopy, src + 0.023 * tangentNudge, rayDir);
    for (size_t h = 0; h + 1 < hits.size(); ++h) {
        if (hits[h] >= -0.2 && hits[h + 1] > std::max(0.0, hits[h]) + 1e-3) {
            const double enter = std::max(0.0, hits[h]);
            const double exit = hits[h + 1];
            return std::min(enter + std::max(0.8, 0.45 * (exit - enter)), 0.5 * (enter + exit));
        }
    }
    return -1.0;
}

} // namespace

RibFeature::RibFeature(int id)
    : SketchBasedFeature(id)
{
    m_name = QStringLiteral("Rib%1").arg(id);
}

RibFeature::~RibFeature() = default;

std::vector<int> RibFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool RibFeature::buildWebPrisms(
    const TopoDS_Shape& baseCopy,
    std::vector<std::pair<int, TopoDS_Shape>>& outPrisms) const
{
    outPrisms.clear();
    if (!m_sketch || baseCopy.IsNull()) return false;
    const auto curves = extractRibCurves(*m_sketch);
    if (curves.empty()) return false;

    GProp_GProps baseProps;
    BRepGProp::VolumeProperties(baseCopy, baseProps);
    const gp_Pnt comGp = baseProps.CentreOfMass();
    const Eigen::Vector3d bodyCom(comGp.X(), comGp.Y(), comGp.Z());

    Bnd_Box bbox;
    BRepBndLib::Add(baseCopy, bbox);
    double xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
    bbox.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    const double diagLen = std::max(20.0, Eigen::Vector3d(xmax - xmin, ymax - ymin, zmax - zmin).norm());

    const auto& pl = m_sketch->plane();
    const Eigen::Vector3d PlaneN = toEigen3(pl.normal()).normalized();

    Eigen::Vector3d thickOffset = Eigen::Vector3d::Zero();
    if (m_thicknessSide == RibThicknessSide::BothSides) thickOffset = -0.5 * m_thicknessMm * PlaneN;
    else if (m_thicknessSide == RibThicknessSide::SecondSide) thickOffset = -m_thicknessMm * PlaneN;
    const Eigen::Vector3d thickVec = m_thicknessMm * PlaneN;

    for (const auto& curve : curves) {
        std::vector<Eigen::Vector3d> pts = curve.pts3;
        if (pts.size() < 2ULL) continue;

        const Eigen::Vector3d startTan = (pts[1] - pts[0]).normalized();
        const Eigen::Vector3d endTan = (pts.back() - pts[pts.size() - 2ULL]).normalized();
        const Eigen::Vector3d chordDir = (pts.back() - pts.front()).normalized();
        const Eigen::Vector3d mid3 = (pts.size() == 2ULL)
            ? (0.5 * (pts[0] + pts[1]))
            : pts[pts.size() / 2ULL];

        TopoDS_Shape webPrism;
        if (m_extrudeDir == RibExtrudeDir::ParallelToSketch) {
            Eigen::Vector3d inPlaneMat = PlaneN.cross(chordDir).normalized();
            if (inPlaneMat.dot(bodyCom - mid3) < 0.0) inPlaneMat = -inPlaneMat;
            if (m_flipMaterialSide) inPlaneMat = -inPlaneMat;

            // Extend endpoints slightly along end tangents into target walls if needed
            const auto hitsBackA = rayHitsOnShape(baseCopy, pts.front(), -startTan);
            for (size_t hi = 0; hi < hitsBackA.size(); ++hi) {
                const double w = hitsBackA[hi];
                if (w >= -1e-3 && w <= diagLen) {
                    const double wNext = (hi + 1 < hitsBackA.size()) ? hitsBackA[hi + 1] : (w + 1.0);
                    pts.front() -= std::min(w + 0.5, 0.5 * (w + wNext)) * startTan;
                    break;
                }
            }
            const auto hitsFwdB = rayHitsOnShape(baseCopy, pts.back(), endTan);
            for (size_t hi = 0; hi < hitsFwdB.size(); ++hi) {
                const double w = hitsFwdB[hi];
                if (w >= -1e-3 && w <= diagLen) {
                    const double wNext = (hi + 1 < hitsFwdB.size()) ? hitsFwdB[hi + 1] : (w + 1.0);
                    pts.back() += std::min(w + 0.5, 0.5 * (w + wNext)) * endTan;
                    break;
                }
            }

            // Build top-edge sample points (subdivide straight lines into 16 samples; arcs already sampled)
            std::vector<Eigen::Vector3d> topSamples;
            if (pts.size() == 2ULL) {
                constexpr int kSamples = 16;
                for (int i = 0; i <= kSamples; ++i) {
                    const double t = static_cast<double>(i) / static_cast<double>(kSamples);
                    topSamples.push_back((1.0 - t) * pts[0] + t * pts[1]);
                }
            } else {
                topSamples = pts;
            }

            std::vector<Eigen::Vector3d> backChain;
            backChain.reserve(topSamples.size());
            for (int i = static_cast<int>(topSamples.size()) - 1; i >= 0; --i) {
                const Eigen::Vector3d& src = topSamples[static_cast<size_t>(i)];
                const double depthEmbed = firstWallEmbedDepth(baseCopy, src, inPlaneMat, (i > 0) ? -chordDir : chordDir);
                if (depthEmbed > 1e-3) backChain.push_back(src + depthEmbed * inPlaneMat);
            }
            if (backChain.size() < 2ULL) continue;

            std::vector<Eigen::Vector3d> polyPts = topSamples;
            for (const auto& bp : backChain) {
                if ((bp - polyPts.back()).norm() > 1e-3 && (bp - polyPts.front()).norm() > 1e-3) {
                    polyPts.push_back(bp);
                }
            }
            if (!buildPolygonPrism(polyPts, thickOffset, thickVec, webPrism)) continue;
        } else {
            // NormalToSketch: thicken straight or curved polyline in-plane, extrude along ±PlaneN into targetBody
            double s0 = -0.5 * m_thicknessMm, s1 = +0.5 * m_thicknessMm;
            if (m_thicknessSide == RibThicknessSide::FirstSide) { s0 = 0.0; s1 = m_thicknessMm; }
            else if (m_thicknessSide == RibThicknessSide::SecondSide) { s0 = -m_thicknessMm; s1 = 0.0; }

            Eigen::Vector3d extDir = (PlaneN.dot(bodyCom - mid3) >= 0.0) ? PlaneN : -PlaneN;
            if (m_flipMaterialSide) extDir = -extDir;
            const double extDepth = firstWallEmbedDepth(baseCopy, mid3, extDir, chordDir);
            if (extDepth <= 1e-3) continue;

            std::vector<Eigen::Vector3d> leftSide, rightSide;
            const size_t np = pts.size();
            for (size_t i = 0; i < np; ++i) {
                Eigen::Vector3d tang;
                if (i == 0) tang = (pts[1] - pts[0]).normalized();
                else if (i + 1ULL == np) tang = (pts[np - 1ULL] - pts[np - 2ULL]).normalized();
                else tang = ((pts[i] - pts[i - 1ULL]).normalized() + (pts[i + 1ULL] - pts[i]).normalized()).normalized();
                const Eigen::Vector3d side = PlaneN.cross(tang).normalized();
                leftSide.push_back(pts[i] + s0 * side);
                rightSide.push_back(pts[i] + s1 * side);
            }
            std::vector<Eigen::Vector3d> stripPts = leftSide;
            for (auto it = rightSide.rbegin(); it != rightSide.rend(); ++it) stripPts.push_back(*it);
            if (!buildPolygonPrism(stripPts, Eigen::Vector3d::Zero(), extDepth * extDir, webPrism)) continue;
            if (std::abs(m_draftAngleDeg) > 1e-4) {
                TopoDS_Shape drafted = ExtrudeDraftAndThinOps::applyDraftAngle(
                    webPrism, pl, gp_Vec(extDir.x(), extDir.y(), extDir.z()), extDepth, m_draftAngleDeg, false, nullptr);
                if (!drafted.IsNull()) webPrism = drafted;
            }
        }
        outPrisms.emplace_back(curve.entityId, webPrism);
    }
    return !outPrisms.empty();
}

TopoDS_Shape RibFeature::buildPreviewWebShape() const
{
    if (!m_sketch || !m_targetBody || !m_targetBody->hasShape() || m_thicknessMm <= 0.1) return TopoDS_Shape();
    try {
        std::vector<std::pair<int, TopoDS_Shape>> prisms;
        if (!buildWebPrisms(m_targetBody->shape(), prisms) || prisms.empty()) return TopoDS_Shape();
        if (prisms.size() == 1ULL) return prisms.front().second;
        BRep_Builder bld;
        TopoDS_Compound comp;
        bld.MakeCompound(comp);
        for (const auto& [eid, sh] : prisms) { (void)eid; bld.Add(comp, sh); }
        return comp;
    } catch (const Standard_Failure&) {
        return TopoDS_Shape();
    }
}

bool RibFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_sketch) { setError(QStringLiteral("No sketch assigned to RibFeature")); m_isDirty = false; return false; }
    if (!m_targetBody || !m_targetBody->hasShape()) { setError(QStringLiteral("RibFeature requires a valid target solid body")); m_isDirty = false; return false; }
    if (!std::isfinite(m_thicknessMm) || m_thicknessMm <= 0.1) { setError(QStringLiteral("Rib thickness must be > 0.1 mm")); m_isDirty = false; return false; }
    if (m_sketch->isDirty() && !m_sketch->recompute()) { setError(QStringLiteral("Sketch recompute failed: ") + m_sketch->errorMessage()); m_isDirty = false; return false; }
    if (m_sketch->hostSupportState() != TopoRefState::Valid) { setError(QStringLiteral("WARN_MISSING_TOPOREF: Sketch host support is unresolved")); m_isDirty = false; return false; }

    try {
        const TopoDS_Shape baseCopy = BRepBuilderAPI_Copy(m_targetBody->shape()).Shape();
        FeatureShapeHistory workingHist;
        workingHist.propagateAcrossCopy(m_targetBody->shape(), m_targetBody->shapeHistory(), baseCopy);
        GProp_GProps baseProps;
        BRepGProp::VolumeProperties(baseCopy, baseProps);
        const double baseVol = std::abs(baseProps.Mass());

        std::vector<std::pair<int, TopoDS_Shape>> prisms;
        if (!buildWebPrisms(baseCopy, prisms)) {
            setError(QStringLiteral("ERR_RIB_NO_INTERSECTION: Rib sketch has no intersecting lines or arcs"));
            m_isDirty = false;
            return false;
        }

        TopoDS_Shape working = baseCopy;
        int builtRibCount = 0;
        for (const auto& [entId, webPrism] : prisms) {
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape fArgs, fTools;
            fArgs.Append(working);
            fTools.Append(webPrism);
            fuse.SetArguments(fArgs);
            fuse.SetTools(fTools);
            fuse.SetFuzzyValue(1e-4);
            fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (!fuse.IsDone()) continue;

            TopoDS_Shape unified = fuse.Shape();
            FeatureShapeHistory fusedHist;
            fusedHist.propagateFromParent(working, &workingHist, fuse.History(), unified, m_id, TopoRole::SideWall, entId);
            try {
                ShapeUpgrade_UnifySameDomain unifier(unified, Standard_True, Standard_True, Standard_False);
                unifier.Build();
                if (!unifier.Shape().IsNull() && BRepCheck_Analyzer(unifier.Shape()).IsValid()) {
                    FeatureShapeHistory uniHist;
                    uniHist.propagateFromParent(unified, &fusedHist, unifier.History(), unifier.Shape(), m_id, TopoRole::SideWall, entId);
                    unified = unifier.Shape();
                    fusedHist = std::move(uniHist);
                }
            } catch (const Standard_Failure&) {}

            if (TopExp_Explorer(unified, TopAbs_SOLID).More() && BRepCheck_Analyzer(unified).IsValid()) {
                working = unified;
                workingHist = std::move(fusedHist);
                ++builtRibCount;
            }
        }

        if (builtRibCount == 0) { setError(QStringLiteral("ERR_RIB_NO_INTERSECTION: Rib profile did not intersect target walls")); m_isDirty = false; return false; }
        GProp_GProps outProps;
        BRepGProp::VolumeProperties(working, outProps);
        if (std::abs(outProps.Mass()) <= baseVol + 1e-4) { setError(QStringLiteral("ERR_RIB_ZERO_VOLUME: Rib added no material to target body")); m_isDirty = false; return false; }

        m_shapeHistory = std::move(workingHist);
        m_shape = working;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        setError(QStringLiteral("OCCT Rib error: %1").arg(e.GetMessageString()));
        m_isDirty = false;
        return false;
    }
    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
