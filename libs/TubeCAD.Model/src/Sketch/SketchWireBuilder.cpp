// libs/TubeCAD.Model/src/Sketch/SketchWireBuilder.cpp
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ElCLib.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Plane.hxx>
#include <ShapeExtend_WireData.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Wire.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap2Pi(double a)
{
    a = std::fmod(a, kTwoPi);
    if (a < 0.0) a += kTwoPi;
    if (a >= kTwoPi - 1e-12) a = 0.0;
    return a;
}

gp_Pnt evalArcPoint3D(const Geometry::Plane& plane,
                      const Eigen::Vector2d& center2D,
                      double radius,
                      double angleRad)
{
    const gp_Pln pln = plane.toOcct();
    const gp_Pnt centerPt = plane.toWorld3D(center2D.x(), center2D.y()).toOcct();
    const gp_Circ circ(gp_Ax2(centerPt, pln.Axis().Direction(), pln.XAxis().Direction()), radius);
    return ElCLib::Value(wrap2Pi(angleRad), circ);
}

TopoDS_Edge buildSingleEdge(const Geometry::Plane& plane,
                            const ProfileEdge2D& e,
                            const gp_Pnt* startOverride = nullptr,
                            const gp_Pnt* endOverride = nullptr)
{
    const gp_Pln pln = plane.toOcct();
    const gp_Dir planeNormal = pln.Axis().Direction();
    const gp_Dir planeXDir = pln.XAxis().Direction();

    if (e.kind == ProfileEdgeKind::Line) {
        const gp_Pnt p1 = startOverride ? *startOverride : plane.toWorld3D(e.start.x(), e.start.y()).toOcct();
        const gp_Pnt p2 = endOverride ? *endOverride : plane.toWorld3D(e.end.x(), e.end.y()).toOcct();
        if (p1.Distance(p2) <= 1e-7) return TopoDS_Edge();
        BRepBuilderAPI_MakeEdge edgeMaker(p1, p2);
        return edgeMaker.IsDone() ? edgeMaker.Edge() : TopoDS_Edge();
    }

    if (e.radius <= 1e-7) return TopoDS_Edge();
    const gp_Pnt centerPt = plane.toWorld3D(e.center.x(), e.center.y()).toOcct();
    const gp_Circ circ(gp_Ax2(centerPt, planeNormal, planeXDir), e.radius);

    if (e.kind == ProfileEdgeKind::FullCircle) {
        BRepBuilderAPI_MakeEdge edgeMaker(circ);
        if (!edgeMaker.IsDone()) return TopoDS_Edge();
        TopoDS_Edge edge = edgeMaker.Edge();
        if (!e.ccw) edge.Reverse();
        return edge;
    }

    if (e.ccw) {
        double a1 = wrap2Pi(e.startAngle);
        double a2 = wrap2Pi(e.endAngle);
        if (a2 <= a1 + 1e-9) a2 += kTwoPi;
        BRepBuilderAPI_MakeEdge edgeMaker(circ, a1, a2);
        return edgeMaker.IsDone() ? edgeMaker.Edge() : TopoDS_Edge();
    }

    double a1 = wrap2Pi(e.endAngle);
    double a2 = wrap2Pi(e.startAngle);
    if (a2 <= a1 + 1e-9) a2 += kTwoPi;
    BRepBuilderAPI_MakeEdge edgeMaker(circ, a1, a2);
    if (!edgeMaker.IsDone()) return TopoDS_Edge();
    TopoDS_Edge edge = edgeMaker.Edge();
    edge.Reverse();
    return edge;
}

bool isFaceValidForProfile(const TopoDS_Face& face, const SketchProfile& profile)
{
    if (face.IsNull() || !BRepCheck_Analyzer(face).IsValid()) return false;
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    const double area = std::abs(props.Mass());
    const double tol = std::max(0.05, 1e-4 * profile.outerAreaMm2);
    return std::isfinite(area) && area > 1e-6 && std::abs(area - profile.netAreaMm2) <= tol;
}

TopoDS_Wire buildWireCollectIds(const Geometry::Plane& plane,
                                const std::vector<ProfileEdge2D>& edges,
                                std::vector<std::pair<TopoDS_Edge, int>>* outEdgeIds)
{
    if (edges.empty()) return TopoDS_Wire();
    try {
        if (edges.size() == 1) {
            const TopoDS_Edge single = buildSingleEdge(plane, edges[0]);
            if (single.IsNull()) return TopoDS_Wire();
            BRepBuilderAPI_MakeWire wb(single);
            if (!wb.IsDone()) return TopoDS_Wire();
            if (outEdgeIds) outEdgeIds->emplace_back(single, edges[0].sourceEntityId);
            return wb.Wire();
        }

        const size_t k = edges.size();
        std::vector<gp_Pnt> corners(k);
        for (size_t i = 0; i < k; ++i) {
            const auto& cur = edges[i];
            const auto& prev = edges[(i + k - 1) % k];
            if (cur.kind == ProfileEdgeKind::Arc && cur.radius > 1e-7) {
                corners[i] = evalArcPoint3D(plane, cur.center, cur.radius, cur.startAngle);
            } else if (prev.kind == ProfileEdgeKind::Arc && prev.radius > 1e-7) {
                corners[i] = evalArcPoint3D(plane, prev.center, prev.radius, prev.endAngle);
            } else {
                corners[i] = plane.toWorld3D(cur.start.x(), cur.start.y()).toOcct();
            }
        }

        std::vector<TopoDS_Edge> builtEdges;
        builtEdges.reserve(k);
        TopTools_ListOfShape edgeList;
        for (size_t i = 0; i < k; ++i) {
            const TopoDS_Edge edge = buildSingleEdge(plane, edges[i], &corners[i], &corners[(i + 1) % k]);
            if (edge.IsNull()) return TopoDS_Wire();
            builtEdges.push_back(edge);
            edgeList.Append(edge);
            if (outEdgeIds) outEdgeIds->emplace_back(edge, edges[i].sourceEntityId);
        }

        BRepBuilderAPI_MakeWire wireBuilder;
        wireBuilder.Add(edgeList);
        if (wireBuilder.IsDone()) {
            const TopoDS_Wire wire = wireBuilder.Wire();
            if (!wire.IsNull() && BRep_Tool::IsClosed(wire)) return wire;
        }

        Handle(ShapeExtend_WireData) wireData = new ShapeExtend_WireData();
        for (const auto& edge : builtEdges) wireData->Add(edge);
        ShapeFix_Wire wireFixer;
        wireFixer.Load(wireData);
        wireFixer.SetSurface(new Geom_Plane(plane.toOcct()));
        wireFixer.SetPrecision(1e-4);
        wireFixer.SetMaxTolerance(1e-2);
        wireFixer.FixReorder();
        wireFixer.FixConnected(1e-3);
        wireFixer.FixClosed(1e-3);
        const TopoDS_Wire fixed = wireFixer.Wire();
        if (!fixed.IsNull() && BRep_Tool::IsClosed(fixed)) return fixed;
        if (wireBuilder.IsDone()) return wireBuilder.Wire();
    } catch (const Standard_Failure&) {
        return TopoDS_Wire();
    }
    return TopoDS_Wire();
}

void rebindEdgesToFinalFace(const TopoDS_Face& face,
                            std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds)
{
    if (face.IsNull() || edgeSketchIds.empty()) return;
    std::vector<std::pair<TopoDS_Edge, gp_Pnt>> faceEdges;
    for (TopExp_Explorer exp(face, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge fe = TopoDS::Edge(exp.Current());
        GProp_GProps p;
        BRepGProp::LinearProperties(fe, p);
        faceEdges.emplace_back(fe, p.CentreOfMass());
    }
    for (auto& [edge, entId] : edgeSketchIds) {
        (void)entId;
        bool matchedSame = false;
        for (const auto& [fe, fc] : faceEdges) {
            (void)fc;
            if (fe.IsSame(edge)) { edge = fe; matchedSame = true; break; }
        }
        if (matchedSame) continue;
        GProp_GProps p;
        BRepGProp::LinearProperties(edge, p);
        const gp_Pnt c = p.CentreOfMass();
        double bestDist = 1e-2;
        for (const auto& [fe, fc] : faceEdges) {
            const double d = fc.Distance(c);
            if (d < bestDist) { bestDist = d; edge = fe; }
        }
    }
}

} // namespace

TopoDS_Wire SketchWireBuilder::buildWireFromEdges(const Geometry::Plane& plane,
                                                  const std::vector<ProfileEdge2D>& edges)
{
    return buildWireCollectIds(plane, edges, nullptr);
}

TopoDS_Wire SketchWireBuilder::buildRawWire(const Sketch& sketch)
{
    try {
        TopTools_ListOfShape edgeList;
        const Geometry::Plane& plane = sketch.plane();
        const gp_Pln pln = plane.toOcct();
        const gp_Dir planeNormal = pln.Axis().Direction();
        const gp_Dir planeXDir = pln.XAxis().Direction();

        for (ISketchEntity* e : sketch.entities()) {
            if (!e || e->isConstruction()) continue;
            if (e->type() == SketchEntityType::Circle) {
                auto* circle = static_cast<SketchCircle*>(e);
                if (!circle->center() || circle->radius() <= 1e-6) continue;
                const gp_Pnt centerPt = plane.toWorld3D(circle->center()->x(), circle->center()->y()).toOcct();
                BRepBuilderAPI_MakeEdge edgeMaker(gp_Circ(gp_Ax2(centerPt, planeNormal, planeXDir), circle->radius()));
                if (edgeMaker.IsDone()) edgeList.Append(edgeMaker.Edge());
            } else if (e->type() == SketchEntityType::Line) {
                auto* line = static_cast<SketchLine*>(e);
                if (!line->startPoint() || !line->endPoint()) continue;
                const gp_Pnt p1 = plane.toWorld3D(line->startPoint()->x(), line->startPoint()->y()).toOcct();
                const gp_Pnt p2 = plane.toWorld3D(line->endPoint()->x(), line->endPoint()->y()).toOcct();
                if (p1.Distance(p2) > 1e-6) {
                    BRepBuilderAPI_MakeEdge edgeMaker(p1, p2);
                    if (edgeMaker.IsDone()) edgeList.Append(edgeMaker.Edge());
                }
            } else if (e->type() == SketchEntityType::Arc) {
                auto* arc = static_cast<SketchArc*>(e);
                if (!arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
                const gp_Pnt centerPt = plane.toWorld3D(arc->center()->x(), arc->center()->y()).toOcct();
                const gp_Pnt startPt = plane.toWorld3D(arc->startPoint()->x(), arc->startPoint()->y()).toOcct();
                const gp_Pnt endPt = plane.toWorld3D(arc->endPoint()->x(), arc->endPoint()->y()).toOcct();
                const double radius = arc->radius();
                if (radius > 1e-6 && startPt.Distance(endPt) > 1e-6) {
                    GC_MakeArcOfCircle arcMaker(gp_Circ(gp_Ax2(centerPt, planeNormal, planeXDir), radius), startPt, endPt, true);
                    if (arcMaker.IsDone()) {
                        BRepBuilderAPI_MakeEdge edgeMaker(arcMaker.Value());
                        if (edgeMaker.IsDone()) edgeList.Append(edgeMaker.Edge());
                    }
                }
            }
        }

        if (edgeList.IsEmpty()) return TopoDS_Wire();
        BRepBuilderAPI_MakeWire wireBuilder;
        wireBuilder.Add(edgeList);
        if (wireBuilder.IsDone()) return wireBuilder.Wire();
    } catch (const Standard_Failure&) {
        return TopoDS_Wire();
    }
    return TopoDS_Wire();
}

BuiltProfileFace SketchWireBuilder::buildFaceWithProvenance(const Geometry::Plane& plane,
                                                            const SketchProfile& profile)
{
    BuiltProfileFace out;
    out.profileIndex = profile.profileId;
    if (profile.outerEdges.empty()) return out;
    for (const auto& oe : profile.outerEdges) {
        if (oe.sourceEntityId >= 0 &&
            (out.outerAnchorEntityId < 0 || oe.sourceEntityId < out.outerAnchorEntityId)) {
            out.outerAnchorEntityId = oe.sourceEntityId;
        }
    }
    try {
        const TopoDS_Wire outerWire = buildWireCollectIds(plane, profile.outerEdges, &out.edgeSketchIds);
        if (outerWire.IsNull()) return BuiltProfileFace{};

        const gp_Pln pln = plane.toOcct();
        BRepBuilderAPI_MakeFace faceBuilder(pln, outerWire, Standard_True);
        if (!faceBuilder.IsDone()) return BuiltProfileFace{};

        for (const auto& holeLoop : profile.innerHoleLoops) {
            const TopoDS_Wire holeWire = buildWireCollectIds(plane, holeLoop, &out.edgeSketchIds);
            if (holeWire.IsNull()) return BuiltProfileFace{};
            faceBuilder.Add(holeWire);
        }
        if (!faceBuilder.IsDone()) return BuiltProfileFace{};

        TopoDS_Face face = faceBuilder.Face();
        if (!isFaceValidForProfile(face, profile)) {
            ShapeFix_Face fixer(face);
            fixer.FixOrientation();
            fixer.Perform();
            if (!fixer.Face().IsNull()) face = fixer.Face();
        }
        if (isFaceValidForProfile(face, profile)) {
            rebindEdgesToFinalFace(face, out.edgeSketchIds);
            out.face = face;
            return out;
        }
    } catch (const Standard_Failure&) {
    }
    return BuiltProfileFace{};
}

TopoDS_Face SketchWireBuilder::buildFaceFromProfile(const Geometry::Plane& plane,
                                                    const SketchProfile& profile)
{
    return buildFaceWithProvenance(plane, profile).face;
}

std::vector<BuiltProfileFace> SketchWireBuilder::buildAllFacesWithProvenance(const Sketch& sketch)
{
    const auto profiles = ClosedProfileFinder::findProfiles(sketch);
    std::vector<BuiltProfileFace> built;
    built.reserve(profiles.size());
    for (const auto& profile : profiles) {
        BuiltProfileFace pf = buildFaceWithProvenance(sketch.plane(), profile);
        if (!pf.face.IsNull()) built.push_back(std::move(pf));
    }
    return built;
}

std::vector<TopoDS_Face> SketchWireBuilder::buildAllFaces(const Sketch& sketch)
{
    const auto built = buildAllFacesWithProvenance(sketch);
    std::vector<TopoDS_Face> faces;
    faces.reserve(built.size());
    for (const auto& pf : built) faces.push_back(pf.face);
    return faces;
}

TopoDS_Shape SketchWireBuilder::buildAllProfileFaces(const Sketch& sketch)
{
    const auto faces = buildAllFaces(sketch);
    if (faces.empty()) return TopoDS_Shape();
    if (faces.size() == 1) return faces[0];

    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    for (const auto& face : faces) builder.Add(compound, face);
    return compound;
}

} // namespace TubeCAD::Model
