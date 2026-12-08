// libs/TubeCAD.Model/src/Features/SweepFeature.cpp
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_TransitionMode.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Geom_Plane.hxx>
#include <ShapeExtend_WireData.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Wire.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

double computeVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = std::abs(props.Mass());
    return std::isfinite(v) ? v : 0.0;
}

bool validateOrFixSolid(TopoDS_Shape& shape)
{
    auto ok = [](const TopoDS_Shape& s) {
        if (s.IsNull()) return false;
        TopExp_Explorer se(s, TopAbs_SOLID);
        return se.More() && BRepCheck_Analyzer(s).IsValid() == Standard_True && computeVolume(s) > 1e-6;
    };
    if (ok(shape)) return true;
    if (shape.IsNull()) return false;
    ShapeFix_Shape fixer(shape);
    fixer.SetPrecision(1e-4);
    fixer.SetMaxTolerance(1e-2);
    fixer.Perform();
    const TopoDS_Shape fixed = fixer.Shape();
    if (ok(fixed)) { shape = fixed; return true; }
    return false;
}

TopoDS_Wire buildSpineWireFromSketch(const Sketch& pathSketch)
{
    TopoDS_Wire wire = SketchWireBuilder::buildRawWire(pathSketch);
    if (!wire.IsNull() && TopExp_Explorer(wire, TopAbs_EDGE).More()) return wire;

    const Geometry::Plane& plane = pathSketch.plane();
    const gp_Pln pln = plane.toOcct();
    const gp_Dir nDir = pln.Axis().Direction();
    const gp_Dir xDir = pln.XAxis().Direction();

    Handle(ShapeExtend_WireData) wireData = new ShapeExtend_WireData();
    int edgeCount = 0;
    for (ISketchEntity* e : pathSketch.entities()) {
        if (!e || e->isConstruction()) continue;
        if (e->type() == SketchEntityType::Line) {
            auto* line = static_cast<SketchLine*>(e);
            if (!line->startPoint() || !line->endPoint()) continue;
            const gp_Pnt p1 = plane.toWorld3D(line->startPoint()->x(), line->startPoint()->y()).toOcct();
            const gp_Pnt p2 = plane.toWorld3D(line->endPoint()->x(), line->endPoint()->y()).toOcct();
            if (p1.Distance(p2) > 1e-6) {
                BRepBuilderAPI_MakeEdge em(p1, p2);
                if (em.IsDone()) { wireData->Add(em.Edge()); ++edgeCount; }
            }
        } else if (e->type() == SketchEntityType::Arc) {
            auto* arc = static_cast<SketchArc*>(e);
            if (!arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
            const gp_Pnt c = plane.toWorld3D(arc->center()->x(), arc->center()->y()).toOcct();
            const gp_Pnt s = plane.toWorld3D(arc->startPoint()->x(), arc->startPoint()->y()).toOcct();
            const gp_Pnt en = plane.toWorld3D(arc->endPoint()->x(), arc->endPoint()->y()).toOcct();
            if (arc->radius() > 1e-6 && s.Distance(en) > 1e-6) {
                GC_MakeArcOfCircle am(gp_Circ(gp_Ax2(c, nDir, xDir), arc->radius()), s, en, Standard_True);
                if (am.IsDone()) {
                    BRepBuilderAPI_MakeEdge em(am.Value());
                    if (em.IsDone()) { wireData->Add(em.Edge()); ++edgeCount; }
                }
            }
        } else if (e->type() == SketchEntityType::Circle) {
            auto* circ = static_cast<SketchCircle*>(e);
            if (!circ->center() || circ->radius() <= 1e-6) continue;
            const gp_Pnt c = plane.toWorld3D(circ->center()->x(), circ->center()->y()).toOcct();
            BRepBuilderAPI_MakeEdge em(gp_Circ(gp_Ax2(c, nDir, xDir), circ->radius()));
            if (em.IsDone()) { wireData->Add(em.Edge()); ++edgeCount; }
        }
    }
    if (edgeCount == 0) return TopoDS_Wire();
    ShapeFix_Wire fixer;
    fixer.Load(wireData);
    fixer.SetSurface(new Geom_Plane(pln));
    fixer.SetPrecision(1e-4);
    fixer.SetMaxTolerance(1e-2);
    fixer.FixReorder();
    fixer.FixConnected(1e-3);
    return fixer.Wire();
}

TopoDS_Wire buildSpineWireFromEdgeRefs(const std::vector<TopoRef>& refs, const IFeature* sourceBody)
{
    if (!sourceBody || !sourceBody->hasShape() || refs.empty()) return TopoDS_Wire();
    Handle(ShapeExtend_WireData) wd = new ShapeExtend_WireData();
    int count = 0;
    for (const auto& r : refs) {
        const auto res = SolidEdgeSelector::resolveEdge(r, sourceBody->shape(), sourceBody->shapeHistory());
        if (res.isValid() && !res.shape.IsNull() && res.shape.ShapeType() == TopAbs_EDGE) {
            wd->Add(TopoDS::Edge(res.shape));
            ++count;
        }
    }
    if (count == 0) return TopoDS_Wire();
    ShapeFix_Wire fixer;
    fixer.Load(wd);
    fixer.SetPrecision(1e-4);
    fixer.SetMaxTolerance(1e-2);
    fixer.FixReorder();
    fixer.FixConnected(1e-2);
    return fixer.Wire();
}

bool spineStartPointAndTangent(const TopoDS_Wire& spine, gp_Pnt& outP, gp_Dir& outT)
{
    BRepTools_WireExplorer we(spine);
    if (!we.More()) return false;
    const TopoDS_Edge& e = we.Current();
    BRepAdaptor_Curve c(e);
    const bool rev = (e.Orientation() == TopAbs_REVERSED);
    const double uStart = rev ? c.LastParameter() : c.FirstParameter();
    gp_Vec d1;
    c.D1(uStart, outP, d1);
    if (rev) d1.Reverse();
    if (d1.Magnitude() <= 1e-8) return false;
    outT = gp_Dir(d1);
    return true;
}

bool spineEndPointAndTangent(const TopoDS_Wire& spine, gp_Pnt& outP, gp_Dir& outT)
{
    TopoDS_Edge lastEdge;
    for (BRepTools_WireExplorer we(spine); we.More(); we.Next()) lastEdge = we.Current();
    if (lastEdge.IsNull()) return false;
    BRepAdaptor_Curve c(lastEdge);
    const bool rev = (lastEdge.Orientation() == TopAbs_REVERSED);
    const double uEnd = rev ? c.FirstParameter() : c.LastParameter();
    gp_Vec d1;
    c.D1(uEnd, outP, d1);
    if (rev) d1.Reverse();
    if (d1.Magnitude() <= 1e-8) return false;
    outT = gp_Dir(d1);
    return true;
}

bool checkTightBendSelfIntersect(const TopoDS_Wire& spine, double outerRadiusMm, QString& errOut)
{
    for (BRepTools_WireExplorer we(spine); we.More(); we.Next()) {
        BRepAdaptor_Curve c(we.Current());
        if (c.GetType() == GeomAbs_Circle) {
            const double bendR = c.Circle().Radius();
            if (bendR <= outerRadiusMm + 1e-3) {
                errOut = QStringLiteral("ERR_SWEEP_SELF_INTERSECT: Bend radius (%1 mm) <= profile radius (%2 mm).")
                    .arg(bendR, 0, 'f', 2).arg(outerRadiusMm, 0, 'f', 2);
                return false;
            }
        }
    }
    return true;
}

TopoDS_Wire buildExtendedOpenSpine(const TopoDS_Wire& spine, double extMm)
{
    gp_Pnt p0, p1;
    gp_Dir t0, t1;
    if (!spineStartPointAndTangent(spine, p0, t0) || !spineEndPointAndTangent(spine, p1, t1)) return spine;
    if (p0.Distance(p1) <= 1e-3) return spine; // closed loop spine — no cap extension needed

    BRepBuilderAPI_MakeWire mw;
    const gp_Pnt pPre(p0.X() - t0.X() * extMm, p0.Y() - t0.Y() * extMm, p0.Z() - t0.Z() * extMm);
    BRepBuilderAPI_MakeEdge ePre(pPre, p0);
    if (ePre.IsDone()) mw.Add(ePre.Edge());
    for (BRepTools_WireExplorer we(spine); we.More(); we.Next()) mw.Add(we.Current());
    const gp_Pnt pPost(p1.X() + t1.X() * extMm, p1.Y() + t1.Y() * extMm, p1.Z() + t1.Z() * extMm);
    BRepBuilderAPI_MakeEdge ePost(p1, pPost);
    if (ePost.IsDone()) mw.Add(ePost.Edge());
    return mw.IsDone() ? mw.Wire() : spine;
}

TopoDS_Shape buildPipeSolid(const TopoDS_Wire& spine, const TopoDS_Wire& profileWire, bool withCorrection)
{
    auto trySweep = [&](bool discreteMode, BRepBuilderAPI_TransitionMode tm) -> TopoDS_Shape {
        try {
            BRepOffsetAPI_MakePipeShell pipe(spine);
            if (discreteMode) pipe.SetDiscreteMode();
            else pipe.SetMode(Standard_False);
            pipe.SetTransitionMode(tm);
            pipe.Add(profileWire, Standard_False, withCorrection ? Standard_True : Standard_False);
            pipe.Build();
            if (pipe.IsDone() && pipe.MakeSolid()) {
                TopoDS_Shape s = pipe.Shape();
                if (validateOrFixSolid(s)) return s;
            }
        } catch (const Standard_Failure&) {
        }
        return TopoDS_Shape();
    };

    const BRepBuilderAPI_TransitionMode modes[3] = {
        BRepBuilderAPI_RoundCorner, BRepBuilderAPI_RightCorner, BRepBuilderAPI_Transformed
    };
    for (int i = 0; i < 2; ++i) {
        if (TopoDS_Shape s = trySweep(false, modes[i]); !s.IsNull()) return s;
    }
    if (TopoDS_Shape s = trySweep(false, modes[2]); !s.IsNull()) return s;
    for (const auto tm : modes) {
        if (TopoDS_Shape s = trySweep(true, tm); !s.IsNull()) return s;
    }
    return TopoDS_Shape();
}

TopoDS_Shape buildPiecewiseCircularPipeSolid(const TopoDS_Wire& spine, double rOut)
{
    // Exact round-corner Minkowski fallback for multi-edge 3D non-planar sharp-corner spines
    // where BRepOffsetAPI_MakePipeShell cannot join 3D non-coplanar C0 corners directly.
    std::vector<TopoDS_Edge> edges;
    for (BRepTools_WireExplorer we(spine); we.More(); we.Next()) edges.push_back(we.Current());
    if (edges.size() < 2ULL) return TopoDS_Shape();

    TopTools_ListOfShape solids;
    std::vector<gp_Pnt> cornerPts;
    for (size_t i = 0; i < edges.size(); ++i) {
        BRepBuilderAPI_MakeWire mw(edges[i]);
        if (!mw.IsDone()) return TopoDS_Shape();
        const TopoDS_Wire ew = mw.Wire();
        gp_Pnt p0, p1;
        gp_Dir t0, t1;
        if (!spineStartPointAndTangent(ew, p0, t0) || !spineEndPointAndTangent(ew, p1, t1)) return TopoDS_Shape();
        BRepBuilderAPI_MakeEdge ce(gp_Circ(gp_Ax2(p0, t0), rOut));
        if (!ce.IsDone()) return TopoDS_Shape();
        TopoDS_Wire pw = BRepBuilderAPI_MakeWire(ce.Edge()).Wire();
        TopoDS_Shape seg = buildPipeSolid(ew, pw, true);
        if (seg.IsNull()) return TopoDS_Shape();
        solids.Append(seg);
        if (i + 1ULL < edges.size()) cornerPts.push_back(p1);
    }
    gp_Pnt sP, eP; gp_Dir sT, eT;
    if (spineStartPointAndTangent(spine, sP, sT) && spineEndPointAndTangent(spine, eP, eT) &&
        sP.Distance(eP) <= 1e-2 && sT.Dot(eT) < 0.999) {
        cornerPts.push_back(sP);
    }
    for (const auto& cp : cornerPts) {
        BRepPrimAPI_MakeSphere sph(cp, rOut);
        sph.Build();
        if (!sph.IsDone()) return TopoDS_Shape();
        solids.Append(sph.Shape());
    }

    TopoDS_Shape acc = solids.First();
    solids.RemoveFirst();
    while (!solids.IsEmpty()) {
        BRepAlgoAPI_Fuse fuse;
        TopTools_ListOfShape a, t;
        a.Append(acc);
        t.Append(solids.First());
        solids.RemoveFirst();
        fuse.SetArguments(a);
        fuse.SetTools(t);
        fuse.SetFuzzyValue(1e-3);
        fuse.SetNonDestructive(Standard_True);
        fuse.Build();
        if (!fuse.IsDone()) return TopoDS_Shape();
        acc = fuse.Shape();
    }
    return validateOrFixSolid(acc) ? acc : TopoDS_Shape();
}

} // namespace

SweepFeature::SweepFeature(int id)
    : m_id(id), m_name(QStringLiteral("Sweep%1").arg(id)) {}

SweepFeature::~SweepFeature() = default;

std::vector<int> SweepFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_profileMode == SweepProfileMode::SketchProfile && m_profileSketch) deps.push_back(m_profileSketch->id());
    if (m_pathSketch && m_pathSketch != m_profileSketch) deps.push_back(m_pathSketch->id());
    if (m_pathSourceBody) deps.push_back(m_pathSourceBody->id());
    if (m_mergeTargetFeature && m_mergeTargetFeature != m_pathSourceBody) deps.push_back(m_mergeTargetFeature->id());
    return deps;
}

bool SweepFeature::isValid() const { return m_errorMessage.isEmpty() && !m_shape.IsNull(); }

void SweepFeature::setProfileSketch(Sketch* profile)
{
    if (m_profileSketch != profile) { m_profileSketch = profile; m_isDirty = true; }
}

void SweepFeature::setPathSketch(Sketch* path)
{
    if (m_pathSketch != path) { m_pathSketch = path; m_isDirty = true; }
}

bool SweepFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();

    const bool useEdgePath = !m_pathEdgeRefs.empty() && m_pathSourceBody != nullptr;
    if (!useEdgePath && !m_pathSketch) {
        m_errorMessage = QStringLiteral("Sweep requires a path sketch or 3D B-Rep edge path");
        m_isDirty = false;
        return false;
    }
    if (m_profileMode == SweepProfileMode::SketchProfile) {
        if (!m_profileSketch) {
            m_errorMessage = QStringLiteral("Sweep requires a closed profile sketch");
            m_isDirty = false;
            return false;
        }
        if (!useEdgePath && m_profileSketch == m_pathSketch) {
            m_errorMessage = QStringLiteral("Sweep profile and path sketches must be distinct");
            m_isDirty = false;
            return false;
        }
        if (m_profileSketch->isDirty() && !m_profileSketch->recompute()) {
            m_errorMessage = QStringLiteral("Profile sketch recompute failed: ") + m_profileSketch->errorMessage();
            m_isDirty = false;
            return false;
        }
        if (m_profileSketch->hostSupportState() != TopoRefState::Valid) {
            m_errorMessage = QStringLiteral("WARN_MISSING_TOPOREF: Profile sketch host support is unresolved");
            m_isDirty = false;
            return false;
        }
        if (!m_profileSketch->isClosed()) {
            m_errorMessage = QStringLiteral("Sweep profile sketch is not closed");
            m_isDirty = false;
            return false;
        }
    } else {
        if (!std::isfinite(m_circularDiameterMm) || m_circularDiameterMm <= 0.1) {
            m_errorMessage = QStringLiteral("Circular profile diameter must be > 0.1 mm");
            m_isDirty = false;
            return false;
        }
        if (m_thinWallThicknessMm > 1e-4 && m_thinWallThicknessMm >= 0.5 * m_circularDiameterMm - 0.05) {
            m_errorMessage = QStringLiteral("ERR_SWEEP_WALL_THICK: Pipe wall thickness must be < outer radius.");
            m_isDirty = false;
            return false;
        }
    }

    if (!useEdgePath) {
        if (m_pathSketch->isDirty() && !m_pathSketch->recompute()) {
            m_errorMessage = QStringLiteral("Path sketch recompute failed: ") + m_pathSketch->errorMessage();
            m_isDirty = false;
            return false;
        }
        if (m_pathSketch->hostSupportState() != TopoRefState::Valid) {
            m_errorMessage = QStringLiteral("WARN_MISSING_TOPOREF: Path sketch host support is unresolved");
            m_isDirty = false;
            return false;
        }
    }

    try {
        const TopoDS_Wire spineWire = useEdgePath
            ? buildSpineWireFromEdgeRefs(m_pathEdgeRefs, m_pathSourceBody)
            : buildSpineWireFromSketch(*m_pathSketch);
        if (spineWire.IsNull() || !TopExp_Explorer(spineWire, TopAbs_EDGE).More()) {
            m_errorMessage = QStringLiteral("Failed to build spine wire from sweep path");
            m_isDirty = false;
            return false;
        }

        TopoDS_Shape candidate;
        if (m_profileMode == SweepProfileMode::CircularProfile) {
            const double rOut = 0.5 * m_circularDiameterMm;
            QString bendErr;
            if (!checkTightBendSelfIntersect(spineWire, rOut, bendErr)) {
                m_errorMessage = bendErr;
                m_isDirty = false;
                return false;
            }
            gp_Pnt p0; gp_Dir t0;
            if (!spineStartPointAndTangent(spineWire, p0, t0)) {
                m_errorMessage = QStringLiteral("Could not evaluate start tangent of sweep spine");
                m_isDirty = false;
                return false;
            }
            BRepBuilderAPI_MakeEdge outerCircEdge(gp_Circ(gp_Ax2(p0, t0), rOut));
            TopoDS_Wire outerProfWire = BRepBuilderAPI_MakeWire(outerCircEdge.Edge()).Wire();
            candidate = buildPipeSolid(spineWire, outerProfWire, true);
            if (candidate.IsNull()) {
                candidate = buildPiecewiseCircularPipeSolid(spineWire, rOut);
            }
            if (candidate.IsNull()) {
                m_errorMessage = QStringLiteral("ERR_SWEEP_SELF_INTERSECT: Circular sweep failed along path.");
                m_isDirty = false;
                return false;
            }
            if (m_thinWallThicknessMm > 1e-4) {
                const double rIn = rOut - m_thinWallThicknessMm;
                const TopoDS_Wire innerSpine = buildExtendedOpenSpine(spineWire, 2.5);
                gp_Pnt ip0; gp_Dir it0;
                if (spineStartPointAndTangent(innerSpine, ip0, it0)) {
                    BRepBuilderAPI_MakeEdge innerCircEdge(gp_Circ(gp_Ax2(ip0, it0), rIn));
                    TopoDS_Wire innerProfWire = BRepBuilderAPI_MakeWire(innerCircEdge.Edge()).Wire();
                    TopoDS_Shape innerSolid = buildPipeSolid(innerSpine, innerProfWire, true);
                    if (!innerSolid.IsNull()) {
                        BRepAlgoAPI_Cut boreCut;
                        TopTools_ListOfShape a, t;
                        a.Append(candidate);
                        t.Append(innerSolid);
                        boreCut.SetArguments(a);
                        boreCut.SetTools(t);
                        boreCut.SetFuzzyValue(1e-4);
                        boreCut.SetNonDestructive(Standard_True);
                        boreCut.Build();
                        if (boreCut.IsDone()) {
                            TopoDS_Shape hollowed = boreCut.Shape();
                            if (validateOrFixSolid(hollowed)) candidate = hollowed;
                        }
                    }
                }
            }
        } else {
            const TopoDS_Face profileFace = m_profileSketch->toFace();
            TopoDS_Wire profileWire = profileFace.IsNull() ? m_profileSketch->toWire() : BRepTools::OuterWire(profileFace);
            if (profileWire.IsNull()) {
                m_errorMessage = QStringLiteral("Failed to extract outer wire from sweep profile sketch");
                m_isDirty = false;
                return false;
            }
            candidate = buildPipeSolid(spineWire, profileWire, false);
            if (candidate.IsNull()) {
                m_errorMessage = QStringLiteral("OCCT pipe shell sweep failed");
                m_isDirty = false;
                return false;
            }
        }

        if (m_mergeResult && m_mergeTargetFeature && !m_mergeTargetFeature->isSuppressed() && m_mergeTargetFeature->hasShape()) {
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape fa, ft;
            fa.Append(m_mergeTargetFeature->shape());
            ft.Append(candidate);
            fuse.SetArguments(fa);
            fuse.SetTools(ft);
            fuse.SetFuzzyValue(1e-4);
            fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (fuse.IsDone()) {
                TopoDS_Shape fused = fuse.Shape();
                if (validateOrFixSolid(fused)) candidate = fused;
            }
        }

        m_shape = candidate;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QStringLiteral("OCCT sweep error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
