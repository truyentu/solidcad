/**
 * @file SolidFeaturePreviewOverlay.cpp
 * @brief Tessellates preview TopoDS_Shape, Generated Fillet/Chamfer bevel faces, and selective 3D edge hover/pick wires
 */

#include "SolidFeaturePreviewOverlay.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <Eigen/Geometry>
#include <BRepAdaptor_Curve.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>

#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyDataNormals.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkSphereSource.h>

namespace {

bool isSeamOnlyEdge(const TopoDS_Edge& edge, const TopTools_ListOfShape& adjacentFaces)
{
    if (adjacentFaces.IsEmpty()) return false;
    const TopoDS_Face firstFace = TopoDS::Face(adjacentFaces.First());
    for (TopTools_ListIteratorOfListOfShape it(adjacentFaces); it.More(); it.Next()) {
        if (!it.Value().IsSame(firstFace)) return false;
    }
    return BRep_Tool::IsClosed(edge, firstFace) == Standard_True;
}

void appendSampledEdgeToPoly(const TopoDS_Edge& edge, vtkPoints* points, vtkCellArray* lines)
{
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return;
    std::vector<gp_Pnt> sampled;
    try {
        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter();
        const double u1 = curve.LastParameter();
        if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) return;

        if (curve.GetType() == GeomAbs_Line) {
            sampled.push_back(curve.Value(u0));
            sampled.push_back(curve.Value(u1));
        } else {
            GCPnts_TangentialDeflection disc(curve, 0.12, 0.08, 2);
            const int nbPts = disc.NbPoints();
            if (nbPts >= 2) {
                sampled.reserve(static_cast<size_t>(nbPts));
                for (int k = 1; k <= nbPts; ++k) sampled.push_back(disc.Value(k));
            } else {
                constexpr int kFallbackSteps = 24;
                sampled.reserve(kFallbackSteps + 1);
                for (int k = 0; k <= kFallbackSteps; ++k) {
                    const double t = static_cast<double>(k) / static_cast<double>(kFallbackSteps);
                    sampled.push_back(curve.Value(u0 + (u1 - u0) * t));
                }
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }

    std::vector<vtkIdType> cellIds;
    cellIds.reserve(sampled.size());
    for (const gp_Pnt& p : sampled) {
        if (std::isfinite(p.X()) && std::isfinite(p.Y()) && std::isfinite(p.Z())) {
            cellIds.push_back(points->InsertNextPoint(p.X(), p.Y(), p.Z()));
        }
    }
    if (cellIds.size() >= 2) {
        lines->InsertNextCell(static_cast<vtkIdType>(cellIds.size()), cellIds.data());
    }
}

vtkSmartPointer<vtkPolyData> buildTrueBRepEdgePolyData(const TopoDS_Shape& shape)
{
    TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    if (edgeToFaces.Extent() > 0) {
        for (int i = 1; i <= edgeToFaces.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeToFaces.FindKey(i));
            if (isSeamOnlyEdge(edge, edgeToFaces.FindFromIndex(i))) continue;
            appendSampledEdgeToPoly(edge, points, lines);
        }
    } else {
        TopTools_IndexedMapOfShape standaloneEdges;
        TopExp::MapShapes(shape, TopAbs_EDGE, standaloneEdges);
        for (int i = 1; i <= standaloneEdges.Extent(); ++i) {
            appendSampledEdgeToPoly(TopoDS::Edge(standaloneEdges(i)), points, lines);
        }
    }

    if (lines->GetNumberOfCells() == 0) return nullptr;
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetLines(lines);
    return poly;
}

vtkSmartPointer<vtkActor> makeEdgeWireActor(const std::vector<TopoDS_Edge>& edges,
                                            double r, double g, double b,
                                            float lineWidth, double offsetFactor, double offsetUnits)
{
    if (edges.empty()) return nullptr;
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    for (const auto& e : edges) appendSampledEdgeToPoly(e, points, lines);
    if (lines->GetNumberOfCells() == 0) return nullptr;

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(offsetFactor, offsetUnits);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->SetPickable(0);
    if (vtkProperty* p = actor->GetProperty()) {
        p->SetColor(r, g, b);
        p->SetLineWidth(lineWidth);
        p->SetOpacity(0.98);
        p->SetLighting(false);
    }
    return actor;
}

} // namespace

SolidFeaturePreviewOverlay::SolidFeaturePreviewOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

SolidFeaturePreviewOverlay::~SolidFeaturePreviewOverlay()
{
    removeActorNoRender();
    removeArrowNoRender();
    removeEdgeHighlightsNoRender();
    removeInstanceMarkersNoRender();
    removeRemovedFacesNoRender();
}

void SolidFeaturePreviewOverlay::removeActorNoRender()
{
    if (m_renderer && m_previewActor) m_renderer->RemoveActor(m_previewActor);
    if (m_renderer && m_edgeActor) m_renderer->RemoveActor(m_edgeActor);
    m_previewActor = nullptr;
    m_edgeActor = nullptr;
}

void SolidFeaturePreviewOverlay::removeArrowNoRender()
{
    if (m_renderer && m_arrowActor) m_renderer->RemoveActor(m_arrowActor);
    m_arrowActor = nullptr;
}

void SolidFeaturePreviewOverlay::removeEdgeHighlightsNoRender()
{
    if (m_renderer && m_hoveredEdgeActor) m_renderer->RemoveActor(m_hoveredEdgeActor);
    if (m_renderer && m_selectedEdgesActor) m_renderer->RemoveActor(m_selectedEdgesActor);
    m_hoveredEdgeActor = nullptr;
    m_selectedEdgesActor = nullptr;
}

void SolidFeaturePreviewOverlay::clearEdgeHighlights()
{
    if (!m_hoveredEdgeActor && !m_selectedEdgesActor) return;
    removeEdgeHighlightsNoRender();
    render();
}

void SolidFeaturePreviewOverlay::setHoveredEdge(const TopoDS_Edge& edge)
{
    if (!m_renderer) return;
    if (m_hoveredEdgeActor) {
        m_renderer->RemoveActor(m_hoveredEdgeActor);
        m_hoveredEdgeActor = nullptr;
    }
    if (!edge.IsNull()) {
        m_hoveredEdgeActor = makeEdgeWireActor({edge}, 1.0, 0.55, 0.02, 4.2f, -4.0, -8.0);
        if (m_hoveredEdgeActor) m_renderer->AddActor(m_hoveredEdgeActor);
    }
    render();
}

void SolidFeaturePreviewOverlay::setSelectedEdges(const std::vector<TopoDS_Edge>& edges)
{
    if (!m_renderer) return;
    if (m_selectedEdgesActor) {
        m_renderer->RemoveActor(m_selectedEdgesActor);
        m_selectedEdgesActor = nullptr;
    }
    if (!edges.empty()) {
        m_selectedEdgesActor = makeEdgeWireActor(edges, 0.0, 0.85, 1.0, 3.6f, -3.5, -7.0);
        if (m_selectedEdgesActor) m_renderer->AddActor(m_selectedEdgesActor);
    }
    render();
}

void SolidFeaturePreviewOverlay::clear()
{
    if (!m_previewActor && !m_edgeActor && !m_arrowActor && !m_hoveredEdgeActor &&
        !m_selectedEdgesActor && !m_removedFacesActor && m_markerActors.empty()) return;
    removeActorNoRender();
    removeArrowNoRender();
    removeEdgeHighlightsNoRender();
    removeInstanceMarkersNoRender();
    removeRemovedFacesNoRender();
    render();
}

void SolidFeaturePreviewOverlay::removeInstanceMarkersNoRender()
{
    if (m_renderer) {
        for (auto& a : m_markerActors) if (a) m_renderer->RemoveActor(a);
    }
    m_markerActors.clear();
}

void SolidFeaturePreviewOverlay::removeRemovedFacesNoRender()
{
    if (m_renderer && m_removedFacesActor) m_renderer->RemoveActor(m_removedFacesActor);
    m_removedFacesActor = nullptr;
}

void SolidFeaturePreviewOverlay::clearInstanceMarkers()
{
    if (m_markerActors.empty()) return;
    removeInstanceMarkersNoRender();
    render();
}

void SolidFeaturePreviewOverlay::setInstanceMarkers(
    const std::vector<std::pair<Eigen::Vector3d, bool>>& markers)
{
    if (!m_renderer) return;
    removeInstanceMarkersNoRender();
    for (const auto& [pt, skipped] : markers) {
        if (!pt.allFinite()) continue;
        vtkNew<vtkSphereSource> sph;
        sph->SetCenter(pt.x(), pt.y(), pt.z());
        sph->SetRadius(skipped ? 2.4 : 3.0);
        sph->SetThetaResolution(14);
        sph->SetPhiResolution(14);
        sph->Update();
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(sph->GetOutput());
        auto act = vtkSmartPointer<vtkActor>::New();
        act->SetMapper(mapper);
        act->SetPickable(0);
        if (vtkProperty* p = act->GetProperty()) {
            if (skipped) { p->SetColor(0.92, 0.25, 0.35); p->SetOpacity(0.55); }
            else { p->SetColor(0.13, 0.80, 0.42); p->SetOpacity(0.92); }
            p->SetLighting(false);
        }
        m_renderer->AddActor(act);
        m_markerActors.push_back(act);
    }
    render();
}

void SolidFeaturePreviewOverlay::setRemovedFacesHighlight(const TopoDS_Shape& facesCompound)
{
    if (!m_renderer) return;
    removeRemovedFacesNoRender();
    if (facesCompound.IsNull()) { render(); return; }
    BRepMesh_IncrementalMesh mesher(facesCompound, 0.15, Standard_False, 0.25, Standard_True);
    mesher.Perform();
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();
    for (TopExp_Explorer exp(facesCompound, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face& f = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
        if (tri.IsNull()) continue;
        const gp_Trsf tr = loc.Transformation();
        const vtkIdType base = points->GetNumberOfPoints();
        for (int i = 1; i <= tri->NbNodes(); ++i) {
            gp_Pnt p = tri->Node(i).Transformed(tr);
            points->InsertNextPoint(p.X(), p.Y(), p.Z());
        }
        const bool rev = (f.Orientation() == TopAbs_REVERSED);
        for (int i = 1; i <= tri->NbTriangles(); ++i) {
            int n1, n2, n3; tri->Triangle(i).Get(n1, n2, n3);
            vtkIdType c[3] = {base + n1 - 1, base + (rev ? n3 : n2) - 1, base + (rev ? n2 : n3) - 1};
            tris->InsertNextCell(3, c);
        }
    }
    if (tris->GetNumberOfCells() == 0) { render(); return; }
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points); poly->SetPolys(tris);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -4.0);
    m_removedFacesActor = vtkSmartPointer<vtkActor>::New();
    m_removedFacesActor->SetMapper(mapper);
    m_removedFacesActor->SetPickable(0);
    if (vtkProperty* p = m_removedFacesActor->GetProperty()) {
        p->SetColor(0.93, 0.28, 0.60); // Pink / Magenta #EC4899
        p->SetOpacity(0.50);
        p->SetLighting(false);
    }
    m_renderer->AddActor(m_removedFacesActor);
    render();
}

void SolidFeaturePreviewOverlay::setDirectionArrow(
    bool visible, const Eigen::Vector3d& origin, const Eigen::Vector3d& dir, double lengthMm)
{
    if (!m_renderer) return;
    removeArrowNoRender();
    if (!visible || !origin.allFinite() || !dir.allFinite() || dir.norm() <= 1e-6) {
        render();
        return;
    }

    const Eigen::Vector3d u = dir.normalized();
    const double len = std::max(14.0, lengthMm);
    const Eigen::Vector3d tip = origin + u * len;
    Eigen::Vector3d ortho = (std::abs(u.z()) < 0.9) ? u.cross(Eigen::Vector3d::UnitZ()) : u.cross(Eigen::Vector3d::UnitX());
    ortho.normalize();
    const Eigen::Vector3d ortho2 = u.cross(ortho).normalized();
    const double headLen = std::min(7.5, 0.28 * len);
    const double headRad = 0.45 * headLen;
    const Eigen::Vector3d w1 = tip - u * headLen + ortho * headRad;
    const Eigen::Vector3d w2 = tip - u * headLen - ortho * headRad;
    const Eigen::Vector3d w3 = tip - u * headLen + ortho2 * headRad;
    const Eigen::Vector3d w4 = tip - u * headLen - ortho2 * headRad;

    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    const vtkIdType p0 = pts->InsertNextPoint(origin.x(), origin.y(), origin.z());
    const vtkIdType pt = pts->InsertNextPoint(tip.x(), tip.y(), tip.z());
    const vtkIdType a1 = pts->InsertNextPoint(w1.x(), w1.y(), w1.z());
    const vtkIdType a2 = pts->InsertNextPoint(w2.x(), w2.y(), w2.z());
    const vtkIdType a3 = pts->InsertNextPoint(w3.x(), w3.y(), w3.z());
    const vtkIdType a4 = pts->InsertNextPoint(w4.x(), w4.y(), w4.z());
    auto addSeg = [&](vtkIdType s, vtkIdType e) { vtkIdType seg[2] = {s, e}; lines->InsertNextCell(2, seg); };
    addSeg(p0, pt); addSeg(pt, a1); addSeg(pt, a2); addSeg(pt, a3); addSeg(pt, a4);

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(pts);
    poly->SetLines(lines);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-3.0, -6.0);

    m_arrowActor = vtkSmartPointer<vtkActor>::New();
    m_arrowActor->SetMapper(mapper);
    m_arrowActor->SetPickable(0);
    if (vtkProperty* p = m_arrowActor->GetProperty()) {
        p->SetColor(0.96, 0.62, 0.04);
        p->SetLineWidth(3.5f);
        p->SetLighting(false);
    }
    m_renderer->AddActor(m_arrowActor);
    render();
}

void SolidFeaturePreviewOverlay::setPreviewShape(
    const TopoDS_Shape& shape, bool isCut, bool isGeneratedFaceHighlight)
{
    if (!m_renderer) return;
    removeActorNoRender();
    if (shape.IsNull()) {
        render();
        return;
    }

    BRepMesh_IncrementalMesh mesher(shape, 0.12, Standard_False, 0.25, Standard_True);
    mesher.Perform();

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();

    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face& face = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull()) continue;

        const gp_Trsf trsf = loc.Transformation();
        const vtkIdType baseIdx = points->GetNumberOfPoints();
        const int nbNodes = tri->NbNodes();
        for (int i = 1; i <= nbNodes; ++i) {
            const gp_Pnt p = tri->Node(i).Transformed(trsf);
            points->InsertNextPoint(p.X(), p.Y(), p.Z());
        }

        const bool reversed = (face.Orientation() == TopAbs_REVERSED);
        const int nbTris = tri->NbTriangles();
        for (int t = 1; t <= nbTris; ++t) {
            int n1 = 0, n2 = 0, n3 = 0;
            tri->Triangle(t).Get(n1, n2, n3);
            vtkIdType ids[3] = {
                baseIdx + (n1 - 1),
                baseIdx + ((reversed ? n3 : n2) - 1),
                baseIdx + ((reversed ? n2 : n3) - 1)
            };
            tris->InsertNextCell(3, ids);
        }
    }

    if (points->GetNumberOfPoints() == 0 || tris->GetNumberOfCells() == 0) {
        render();
        return;
    }

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetPolys(tris);

    auto normals = vtkSmartPointer<vtkPolyDataNormals>::New();
    normals->SetInputData(poly);
    normals->ComputePointNormalsOn();
    normals->ComputeCellNormalsOff();
    normals->SplittingOn();
    normals->SetFeatureAngle(35.0);
    normals->ConsistencyOff();
    normals->AutoOrientNormalsOff();
    normals->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(normals->GetOutput());
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -2.5);

    m_previewActor = vtkSmartPointer<vtkActor>::New();
    m_previewActor->SetMapper(mapper);
    m_previewActor->SetPickable(0);
    m_previewActor->SetForceOpaque(false);

    auto styleProp = [isCut, isGeneratedFaceHighlight](vtkProperty* prop) {
        if (!prop) return;
        if (isGeneratedFaceHighlight) {
            prop->SetColor(0.98, 0.74, 0.14); // SOLIDWORKS Amber-Gold generated bevel/round face highlight
            prop->SetOpacity(0.50);
        } else if (isCut) {
            prop->SetColor(0.96, 0.30, 0.16);
            prop->SetOpacity(0.42);
        } else {
            prop->SetColor(0.08, 0.64, 0.94);
            prop->SetOpacity(0.36);
        }
        prop->SetAmbient(0.28);
        prop->SetDiffuse(0.68);
        prop->SetSpecular(0.18);
        prop->SetSpecularPower(22.0);
        prop->SetInterpolationToPhong();
        prop->EdgeVisibilityOff();
        prop->SetBackfaceCulling(0);
        prop->SetFrontfaceCulling(0);
    };
    styleProp(m_previewActor->GetProperty());
    auto backProp = vtkSmartPointer<vtkProperty>::New();
    styleProp(backProp);
    m_previewActor->SetBackfaceProperty(backProp);

    m_renderer->AddActor(m_previewActor);

    if (auto edgePoly = buildTrueBRepEdgePolyData(shape)) {
        auto edgeMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        edgeMapper->SetInputData(edgePoly);
        edgeMapper->SetResolveCoincidentTopologyToPolygonOffset();
        edgeMapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.5, -5.0);

        m_edgeActor = vtkSmartPointer<vtkActor>::New();
        m_edgeActor->SetMapper(edgeMapper);
        m_edgeActor->SetPickable(0);
        if (vtkProperty* ep = m_edgeActor->GetProperty()) {
            if (isGeneratedFaceHighlight) {
                ep->SetColor(0.96, 0.62, 0.04);
                ep->SetLineWidth(2.0f);
            } else if (isCut) {
                ep->SetColor(0.88, 0.20, 0.10);
                ep->SetLineWidth(1.5f);
            } else {
                ep->SetColor(0.03, 0.44, 0.74);
                ep->SetLineWidth(1.5f);
            }
            ep->SetOpacity(0.90);
            ep->SetLighting(false);
        }
        m_renderer->AddActor(m_edgeActor);
    }

    render();
}

void SolidFeaturePreviewOverlay::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}
