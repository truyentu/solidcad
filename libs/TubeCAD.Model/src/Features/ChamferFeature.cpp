// libs/TubeCAD.Model/src/Features/ChamferFeature.cpp
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>

#include <Eigen/Geometry>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRepTools_History.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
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

#include <algorithm>
#include <cmath>
#include <exception>

namespace TubeCAD::Model {

ChamferFeature::ChamferFeature(int id)
    : m_id(id)
    , m_name(QString("Chamfer%1").arg(id))
{
}

ChamferFeature::~ChamferFeature() = default;

std::vector<int> ChamferFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_baseFeature) {
        deps.push_back(m_baseFeature->id());
    }
    return deps;
}

bool ChamferFeature::recompute()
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

    if (!std::isfinite(m_distance) || m_distance <= 1e-6 ||
        (m_chamferMode != ChamferMode::DistanceAngle && (!std::isfinite(m_distance2) || m_distance2 <= 1e-6))) {
        m_errorMessage = "Chamfer distances must be finite values greater than 1e-6 mm";
        m_isDirty = false;
        return false;
    }
    if (m_chamferMode == ChamferMode::DistanceAngle &&
        (!std::isfinite(m_angleDeg) || m_angleDeg < 1.0 || m_angleDeg > 89.0)) {
        m_errorMessage = "Chamfer angle must be in [1.0, 89.0] degrees";
        m_isDirty = false;
        return false;
    }

    try {
        BRepFilletAPI_MakeChamfer chamfer(m_baseFeature->shape());
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
        TopExp::MapShapesAndAncestors(
            m_baseFeature->shape(), TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);

        std::vector<TopoDS_Edge> addedEdgeShapes;
        const auto tryAddEdge = [&](const TopoDS_Edge& edge) {
            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return;
            if (!edgeFaceMap.Contains(edge)) return;
            const TopTools_ListOfShape& faces = edgeFaceMap.FindFromKey(edge);
            if (faces.IsEmpty()) return;
            TopoDS_Face face = TopoDS::Face(faces.First());
            if (m_flipFaces) {
                for (TopTools_ListIteratorOfListOfShape it(faces); it.More(); it.Next()) {
                    const TopoDS_Face cand = TopoDS::Face(it.Value());
                    if (!cand.IsSame(face)) { face = cand; break; }
                }
            }
            if (m_chamferMode == ChamferMode::DistanceAngle) {
                const double angleRad = std::clamp(m_angleDeg, 1.0, 89.0) * (3.14159265358979323846 / 180.0);
                chamfer.AddDA(m_distance, angleRad, edge, face);
            } else {
                chamfer.Add(m_distance, m_distance2, edge, face);
            }
            addedEdgeShapes.push_back(edge);
        };

        if (m_chamferAllEdges) {
            TopTools_IndexedMapOfShape edgeMap;
            TopExp::MapShapes(m_baseFeature->shape(), TopAbs_EDGE, edgeMap);
            for (int i = 1; i <= edgeMap.Extent(); ++i) {
                tryAddEdge(TopoDS::Edge(edgeMap(i)));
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
                           ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF: Referenced chamfer edges are ambiguous")
                           : QStringLiteral("WARN_MISSING_TOPOREF: All referenced chamfer edges are missing"))
                    : QStringLiteral("No edges selected for chamfer");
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
                tryAddEdge(TopoDS::Edge(uniqueEdges(i)));
            }
        }

        if (addedEdgeShapes.empty()) {
            m_errorMessage = "No valid non-degenerate edges available for chamfer";
            m_isDirty = false;
            return false;
        }

        chamfer.Build();
        if (!chamfer.IsDone()) {
            m_errorMessage = QString("Chamfer failed (distance %1 mm may exceed local geometry limits)")
                .arg(m_distance);
            m_isDirty = false;
            return false;
        }

        const TopoDS_Shape candidate = chamfer.Shape();
        TopExp_Explorer solidExp(candidate, TopAbs_SOLID);
        if (candidate.IsNull() || !solidExp.More()) {
            m_errorMessage = "Chamfer produced no valid solid";
            m_isDirty = false;
            return false;
        }

        if (!BRepCheck_Analyzer(candidate).IsValid()) {
            m_errorMessage = QString("Chamfer geometry failed B-Rep validity check at distance %1 mm")
                .arg(m_distance);
            m_isDirty = false;
            return false;
        }

        GProp_GProps props;
        BRepGProp::VolumeProperties(candidate, props);
        if (!std::isfinite(props.Mass()) || props.Mass() <= 1e-9) {
            m_errorMessage = "Chamfer produced degenerate or inverted-orientation geometry";
            m_isDirty = false;
            return false;
        }

        BRep_Builder genBuilder;
        TopoDS_Compound genComp;
        genBuilder.MakeCompound(genComp);
        TopTools_IndexedMapOfShape seenFaces;
        for (const auto& e : addedEdgeShapes) {
            for (TopTools_ListIteratorOfListOfShape it(chamfer.Generated(e)); it.More(); it.Next()) {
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
        Handle(BRepTools_History) stepHist = new BRepTools_History(histArgs, chamfer);
        m_shapeHistory.propagateFromParent(
            m_baseFeature->shape(), m_baseFeature->shapeHistory(),
            stepHist, candidate, m_id, TopoRole::ChamferFace);

        m_shape = candidate;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QString("OCCT chamfer error: %1").arg(e.GetMessageString());
        m_isDirty = false;
        return false;
    } catch (const std::exception& e) {
        m_shape = TopoDS_Shape();
        m_errorMessage = QString("Chamfer error: %1").arg(e.what());
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

bool ChamferFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void ChamferFeature::setBaseFeature(IFeature* feature)
{
    if (m_baseFeature != feature) {
        m_baseFeature = feature;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance(double distance)
{
    bool changed = false;
    if (m_distance != distance) {
        m_distance = distance;
        changed = true;
    }
    if (!m_hasExplicitDistance2 && m_distance2 != distance) {
        m_distance2 = distance;
        changed = true;
    }
    if (changed) m_isDirty = true;
}

void ChamferFeature::setSymmetricDistance(double distance)
{
    if (m_hasExplicitDistance2 || m_distance != distance || m_distance2 != distance ||
        m_chamferMode != ChamferMode::Symmetric) {
        m_hasExplicitDistance2 = false;
        m_chamferMode = ChamferMode::Symmetric;
        m_distance = distance;
        m_distance2 = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::setDistance2(double distance)
{
    m_hasExplicitDistance2 = true;
    m_chamferMode = ChamferMode::TwoDistances;
    if (m_distance2 != distance) {
        m_distance2 = distance;
        m_isDirty = true;
    }
}

void ChamferFeature::setChamferMode(ChamferMode mode)
{
    if (m_chamferMode != mode) {
        m_chamferMode = mode;
        m_hasExplicitDistance2 = (mode == ChamferMode::TwoDistances);
        m_isDirty = true;
    }
}

void ChamferFeature::setAngleDeg(double angleDeg)
{
    if (m_angleDeg != angleDeg) {
        m_angleDeg = angleDeg;
        m_isDirty = true;
    }
}

bool ChamferFeature::computeSetbackArrow(const TopoDS_Shape& shape,
                                         const TopoDS_Edge& edge,
                                         bool flipFaces,
                                         Eigen::Vector3d& outMidpoint,
                                         Eigen::Vector3d& outSetbackDir)
{
    if (shape.IsNull() || edge.IsNull()) return false;
    try {
        TopTools_IndexedDataMapOfShapeListOfShape efMap;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, efMap);
        if (!efMap.Contains(edge)) return false;
        const TopTools_ListOfShape& faces = efMap.FindFromKey(edge);
        if (faces.IsEmpty()) return false;
        TopoDS_Face activeFace = TopoDS::Face(faces.First());
        if (flipFaces) {
            for (TopTools_ListIteratorOfListOfShape it(faces); it.More(); it.Next()) {
                const TopoDS_Face cand = TopoDS::Face(it.Value());
                if (!cand.IsSame(activeFace)) { activeFace = cand; break; }
            }
        }
        BRepAdaptor_Curve c(edge);
        gp_Pnt pMid; gp_Vec vTan;
        c.D1(0.5 * (c.FirstParameter() + c.LastParameter()), pMid, vTan);
        outMidpoint = {pMid.X(), pMid.Y(), pMid.Z()};
        const Eigen::Vector3d eDir = vTan.Magnitude() > 1e-9
            ? Eigen::Vector3d(vTan.X(), vTan.Y(), vTan.Z()).normalized()
            : Eigen::Vector3d::UnitX();
        GProp_GProps fProps;
        BRepGProp::SurfaceProperties(activeFace, fProps);
        const gp_Pnt fc = fProps.CentreOfMass();
        Eigen::Vector3d toFace(fc.X() - pMid.X(), fc.Y() - pMid.Y(), fc.Z() - pMid.Z());

        Standard_Real u0 = 0, u1 = 0, v0 = 0, v1 = 0;
        BRepTools::UVBounds(activeFace, u0, u1, v0, v1);
        BRepAdaptor_Surface surf(activeFace, Standard_True);
        gp_Pnt sp; gp_Vec du, dv;
        surf.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), sp, du, dv);
        gp_Vec fn = du.Crossed(dv);
        if (fn.Magnitude() > 1e-9) {
            fn.Normalize();
            Eigen::Vector3d perp = Eigen::Vector3d(fn.X(), fn.Y(), fn.Z()).cross(eDir);
            if (perp.norm() > 1e-9) {
                perp.normalize();
                if (perp.dot(toFace) < 0.0) perp = -perp;
                outSetbackDir = perp;
                return true;
            }
        }
        toFace -= eDir * toFace.dot(eDir);
        if (toFace.norm() > 1e-9) { outSetbackDir = toFace.normalized(); return true; }
    } catch (const Standard_Failure&) {
    }
    return false;
}

void ChamferFeature::setFlipFaces(bool flip)
{
    if (m_flipFaces != flip) {
        m_flipFaces = flip;
        m_isDirty = true;
    }
}

void ChamferFeature::addEdge(const TopoDS_Edge& edge)
{
    m_edges.push_back(edge);
    m_isDirty = true;
}

void ChamferFeature::setChamferAllEdges(bool all)
{
    if (m_chamferAllEdges != all) {
        m_chamferAllEdges = all;
        m_isDirty = true;
    }
}

void ChamferFeature::clearEdges()
{
    m_edges.clear();
    m_edgeRefs.clear();
    m_unresolvedEdgeRefCount = 0;
    m_isDirty = true;
}

void ChamferFeature::setEdgeRefs(const std::vector<TopoRef>& refs)
{
    m_edgeRefs = refs;
    m_isDirty = true;
}

void ChamferFeature::setTangentPropagation(bool enabled)
{
    if (m_tangentPropagation != enabled) {
        m_tangentPropagation = enabled;
        m_isDirty = true;
    }
}

} // namespace TubeCAD::Model
