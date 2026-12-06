// libs/TubeCAD.Model/src/Features/FilletFeature.cpp
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepTools_History.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>
#include <cmath>
#include <exception>

namespace TubeCAD::Model {

FilletFeature::FilletFeature(int id)
    : m_id(id)
    , m_name(QString("Fillet%1").arg(id))
{
}

FilletFeature::~FilletFeature() = default;

std::vector<int> FilletFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_baseFeature) {
        deps.push_back(m_baseFeature->id());
    }
    return deps;
}

bool FilletFeature::recompute()
{
    m_errorMessage.clear();
    m_unresolvedEdgeRefCount = 0;
    m_shape = TopoDS_Shape();
    m_generatedFaces = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_baseFeature) {
        m_errorMessage = "No base feature assigned";
        m_isDirty = false;
        return false;
    }

    if (!m_baseFeature->hasShape()) {
        m_errorMessage = "Base feature has no shape";
        m_isDirty = false;
        return false;
    }

    if (m_filletMode == FilletMode::ConstantRadius && (!std::isfinite(m_radius) || m_radius <= 1e-6)) {
        m_errorMessage = "Fillet radius must be a finite value greater than 1e-6 mm";
        m_isDirty = false;
        return false;
    }

    try {
        if (m_filletMode == FilletMode::FullRound) {
            if (m_fullRoundFaceRefs.size() != 3) {
                m_errorMessage = QStringLiteral("Full Round Fillet requires exactly 3 adjacent faces (Side 1, Center, Side 2)");
                m_isDirty = false;
                return false;
            }
            const TopoDS_Shape& baseShape = m_baseFeature->shape();
            std::vector<TopoDS_Face> resolvedFaces;
            for (const auto& fRef : m_fullRoundFaceRefs) {
                const auto r = TopoRefResolver::resolveFace(fRef, baseShape, m_baseFeature->id(), m_baseFeature->shapeHistory());
                if (!r.isValid()) {
                    m_errorMessage = QStringLiteral("WARN_MISSING_TOPOREF: Could not resolve Full Round face");
                    m_isDirty = false;
                    return false;
                }
                resolvedFaces.push_back(TopoDS::Face(r.shape));
            }
            TopTools_IndexedDataMapOfShapeListOfShape efMap;
            TopExp::MapShapesAndAncestors(baseShape, TopAbs_EDGE, TopAbs_FACE, efMap);
            auto sharedEdge = [&](const TopoDS_Face& a, const TopoDS_Face& b) -> TopoDS_Edge {
                for (int i = 1; i <= efMap.Extent(); ++i) {
                    const TopTools_ListOfShape& fl = efMap.FindFromIndex(i);
                    bool hasA = false, hasB = false;
                    for (TopTools_ListIteratorOfListOfShape it(fl); it.More(); it.Next()) {
                        if (it.Value().IsSame(a)) hasA = true;
                        if (it.Value().IsSame(b)) hasB = true;
                    }
                    if (hasA && hasB) return TopoDS::Edge(efMap.FindKey(i));
                }
                return TopoDS_Edge();
            };
            // Auto-detect center face regardless of user pick order
            TopoDS_Edge e1, e2;
            for (int cIdx = 0; cIdx < 3; ++cIdx) {
                const int s1 = (cIdx + 1) % 3;
                const int s2 = (cIdx + 2) % 3;
                const TopoDS_Edge a = sharedEdge(resolvedFaces[static_cast<size_t>(s1)], resolvedFaces[static_cast<size_t>(cIdx)]);
                const TopoDS_Edge b = sharedEdge(resolvedFaces[static_cast<size_t>(cIdx)], resolvedFaces[static_cast<size_t>(s2)]);
                if (!a.IsNull() && !b.IsNull() && !a.IsSame(b)) { e1 = a; e2 = b; break; }
            }
            if (e1.IsNull() || e2.IsNull()) {
                m_errorMessage = QStringLiteral("Full Round faces must be 3 sequentially adjacent faces (Side 1 - Center - Side 2)");
                m_isDirty = false;
                return false;
            }
            BRepExtrema_DistShapeShape distCalc(e1, e2);
            const double width = distCalc.IsDone() ? distCalc.Value() : 0.0;
            if (!std::isfinite(width) || width <= 0.1) {
                m_errorMessage = QStringLiteral("Full Round width between side faces is too small");
                m_isDirty = false;
                return false;
            }
            const double epsList[2] = {std::min(1e-3, 1e-4 * width), 0.01};
            TopoDS_Shape candidate;
            Handle(BRepTools_History) stepHist;
            for (double eps : epsList) {
                const double rTry = 0.5 * width - eps;
                if (rTry <= 1e-4) continue;
                BRepFilletAPI_MakeFillet mk(baseShape);
                mk.Add(rTry, e1);
                mk.Add(rTry, e2);
                mk.Build();
                if (mk.IsDone() && !mk.Shape().IsNull() && BRepCheck_Analyzer(mk.Shape()).IsValid()) {
                    candidate = mk.Shape();
                    TopTools_ListOfShape histArgs; histArgs.Append(baseShape);
                    stepHist = new BRepTools_History(histArgs, mk);
                    break;
                }
            }
            if (candidate.IsNull()) {
                m_errorMessage = QStringLiteral("Full Round Fillet failed at auto radius R=%1 mm").arg(0.5 * width, 0, 'f', 2);
                m_isDirty = false;
                return false;
            }
            GProp_GProps props; BRepGProp::VolumeProperties(candidate, props);
            if (!std::isfinite(props.Mass()) || props.Mass() <= 1e-6) {
                m_errorMessage = QStringLiteral("Full Round Fillet produced degenerate volume");
                m_isDirty = false;
                return false;
            }
            if (!stepHist.IsNull()) {
                m_shapeHistory.propagateFromParent(baseShape, m_baseFeature->shapeHistory(), stepHist, candidate, m_id, TopoRole::FilletFace);
            }
            m_shape = candidate;
            m_isDirty = false;
            return true;
        }

        BRepFilletAPI_MakeFillet fillet(m_baseFeature->shape());
        std::vector<TopoDS_Edge> addedEdgeShapes;

        if (m_filletAllEdges) {
            TopTools_IndexedMapOfShape edgeMap;
            TopExp::MapShapes(m_baseFeature->shape(), TopAbs_EDGE, edgeMap);
            for (int i = 1; i <= edgeMap.Extent(); ++i) {
                const TopoDS_Edge edge = TopoDS::Edge(edgeMap(i));
                if (!edge.IsNull() && !BRep_Tool::Degenerated(edge)) {
                    fillet.Add(m_radius, edge);
                    addedEdgeShapes.push_back(edge);
                }
            }
        } else {
            std::vector<TopoDS_Edge> targetEdges = m_edges;
            bool sawAmbiguous = false;
            if (!m_edgeRefs.empty()) {
                targetEdges.clear();
                for (auto& ref : m_edgeRefs) {
                    if (!ref.hasBboxNormalized) {
                        SolidEdgeSelector::enrichEdgeRefFromShape(
                            ref, m_baseFeature->shape(), m_baseFeature->shapeHistory());
                    }
                    const auto resolved = SolidEdgeSelector::resolveEdge(
                        ref, m_baseFeature->shape(), m_baseFeature->shapeHistory());
                    if (resolved.isValid()) {
                        targetEdges.push_back(TopoDS::Edge(resolved.shape));
                    } else {
                        if (resolved.state == TopoRefState::Ambiguous) sawAmbiguous = true;
                        ++m_unresolvedEdgeRefCount;
                    }
                }
            }
            if (targetEdges.empty()) {
                m_errorMessage = (m_unresolvedEdgeRefCount > 0)
                    ? (sawAmbiguous
                           ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF: Referenced fillet edges are ambiguous")
                           : QStringLiteral("WARN_MISSING_TOPOREF: All referenced fillet edges are missing"))
                    : QStringLiteral("No edges selected for fillet");
                m_isDirty = false;
                return false;
            }
            TopTools_IndexedMapOfShape uniqueEdges;
            for (const auto& seed : targetEdges) {
                if (seed.IsNull()) continue;
                if (m_tangentPropagation) {
                    for (const auto& te : SolidEdgeSelector::collectTangentEdgeChain(m_baseFeature->shape(), seed)) {
                        uniqueEdges.Add(te);
                    }
                } else {
                    uniqueEdges.Add(seed);
                }
            }
            for (int i = 1; i <= uniqueEdges.Extent(); ++i) {
                const TopoDS_Edge edge = TopoDS::Edge(uniqueEdges(i));
                if (!edge.IsNull() && !BRep_Tool::Degenerated(edge)) {
                    fillet.Add(m_radius, edge);
                    addedEdgeShapes.push_back(edge);
                }
            }
        }

        if (addedEdgeShapes.empty()) {
            m_errorMessage = "No valid non-degenerate edges available for fillet";
            m_isDirty = false;
            return false;
        }

        fillet.Build();
        if (!fillet.IsDone()) {
            m_errorMessage = QString("Fillet failed (radius %1 mm may exceed local geometry limits)")
                .arg(m_radius);
            m_isDirty = false;
            return false;
        }

        const TopoDS_Shape candidate = fillet.Shape();
        TopExp_Explorer solidExp(candidate, TopAbs_SOLID);
        if (candidate.IsNull() || !solidExp.More()) {
            m_errorMessage = "Fillet produced no valid solid";
            m_isDirty = false;
            return false;
        }

        if (!BRepCheck_Analyzer(candidate).IsValid()) {
            m_errorMessage = QString("Fillet geometry failed B-Rep validity check at radius %1 mm")
                .arg(m_radius);
            m_isDirty = false;
            return false;
        }

        GProp_GProps props;
        BRepGProp::VolumeProperties(candidate, props);
        if (!std::isfinite(props.Mass()) || props.Mass() <= 1e-9) {
            m_errorMessage = "Fillet produced degenerate or inverted-orientation geometry";
            m_isDirty = false;
            return false;
        }

        BRep_Builder genBuilder;
        TopoDS_Compound genComp;
        genBuilder.MakeCompound(genComp);
        TopTools_IndexedMapOfShape seenFaces;
        for (const auto& e : addedEdgeShapes) {
            for (TopTools_ListIteratorOfListOfShape it(fillet.Generated(e)); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    if (!seenFaces.Contains(fExp.Current())) {
                        seenFaces.Add(fExp.Current());
                        genBuilder.Add(genComp, fExp.Current());
                    }
                }
            }
        }
        if (seenFaces.Extent() > 0) {
            m_generatedFaces = genComp;
        }

        TopTools_ListOfShape histArgs;
        histArgs.Append(m_baseFeature->shape());
        Handle(BRepTools_History) stepHist = new BRepTools_History(histArgs, fillet);
        m_shapeHistory.propagateFromParent(
            m_baseFeature->shape(), m_baseFeature->shapeHistory(),
            stepHist, candidate, m_id, TopoRole::FilletFace);

        m_shape = candidate;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QString("OCCT fillet error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    } catch (const std::exception& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QString("Fillet error: %1").arg(e.what());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool FilletFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void FilletFeature::setBaseFeature(IFeature* feature)
{
    if (m_baseFeature != feature) {
        m_baseFeature = feature;
        m_isDirty = true;
    }
}

void FilletFeature::setRadius(double radius)
{
    if (m_radius != radius) {
        m_radius = radius;
        m_isDirty = true;
    }
}

void FilletFeature::addEdge(const TopoDS_Edge& edge)
{
    m_edges.push_back(edge);
    m_isDirty = true;
}

void FilletFeature::setFilletAllEdges(bool all)
{
    if (m_filletAllEdges != all) {
        m_filletAllEdges = all;
        m_isDirty = true;
    }
}

void FilletFeature::clearEdges()
{
    m_edges.clear();
    m_edgeRefs.clear();
    m_unresolvedEdgeRefCount = 0;
    m_isDirty = true;
}

void FilletFeature::setEdgeRefs(const std::vector<TopoRef>& refs)
{
    m_edgeRefs = refs;
    m_isDirty = true;
}

void FilletFeature::setTangentPropagation(bool enabled)
{
    if (m_tangentPropagation != enabled) {
        m_tangentPropagation = enabled;
        m_isDirty = true;
    }
}

void FilletFeature::setFilletMode(FilletMode mode)
{
    if (m_filletMode != mode) {
        m_filletMode = mode;
        m_isDirty = true;
    }
}

void FilletFeature::setFullRoundFaceRefs(const std::vector<TopoRef>& faceRefs)
{
    m_fullRoundFaceRefs = faceRefs;
    m_isDirty = true;
}

} // namespace TubeCAD::Model
