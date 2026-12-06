/**
 * @file SolidFaceSelectionOverlay.cpp
 * @brief Renders smooth SOLIDWORKS-style hover (orange) & click-selected (cyan-blue) single-face highlights
 *        with true OCCT B-Rep boundary wires and zero internal mesh triangulation diagonals
 */

#include "SolidFaceSelectionOverlay.h"

#include <cmath>
#include <vector>

#include <BRepAdaptor_Curve.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyDataNormals.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>

namespace {

vtkSmartPointer<vtkPolyData> buildFaceBoundaryWirePoly(const TopoDS_Face& face)
{
    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(face, TopAbs_EDGE, edgeMap);

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 1; i <= edgeMap.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeMap(i));
        if (BRep_Tool::Degenerated(edge)) {
            continue;
        }
        if (BRep_Tool::IsClosed(edge, face) == Standard_True) {
            continue;
        }

        std::vector<gp_Pnt> sampled;
        try {
            BRepAdaptor_Curve curve(edge);
            const double u0 = curve.FirstParameter();
            const double u1 = curve.LastParameter();
            if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) {
                continue;
            }

            if (curve.GetType() == GeomAbs_Line) {
                sampled.push_back(curve.Value(u0));
                sampled.push_back(curve.Value(u1));
            } else {
                GCPnts_TangentialDeflection disc(curve, 0.12, 0.08, 2);
                const int nbPts = disc.NbPoints();
                if (nbPts >= 2) {
                    sampled.reserve(static_cast<size_t>(nbPts));
                    for (int k = 1; k <= nbPts; ++k) {
                        sampled.push_back(disc.Value(k));
                    }
                } else {
                    constexpr int kSteps = 24;
                    sampled.reserve(kSteps + 1);
                    for (int k = 0; k <= kSteps; ++k) {
                        const double t = static_cast<double>(k) / static_cast<double>(kSteps);
                        sampled.push_back(curve.Value(u0 + (u1 - u0) * t));
                    }
                }
            }
        } catch (const Standard_Failure&) {
            continue;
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

    if (lines->GetNumberOfCells() == 0) {
        return nullptr;
    }

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetLines(lines);
    return poly;
}

} // namespace

SolidFaceSelectionOverlay::SolidFaceSelectionOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

SolidFaceSelectionOverlay::~SolidFaceSelectionOverlay()
{
    removePairNoRender(m_hoverFaceActor, m_hoverEdgeActor);
    removePairNoRender(m_selFaceActor, m_selEdgeActor);
}

void SolidFaceSelectionOverlay::removePairNoRender(
    vtkSmartPointer<vtkActor>& faceAct,
    vtkSmartPointer<vtkActor>& edgeAct)
{
    if (m_renderer && faceAct) {
        m_renderer->RemoveActor(faceAct);
    }
    if (m_renderer && edgeAct) {
        m_renderer->RemoveActor(edgeAct);
    }
    faceAct = nullptr;
    edgeAct = nullptr;
}

void SolidFaceSelectionOverlay::clearHover()
{
    if (!m_hoverFaceActor && !m_hoverEdgeActor && m_hoveredFace.IsNull()) return;
    removePairNoRender(m_hoverFaceActor, m_hoverEdgeActor);
    m_hoveredFace = TopoDS_Face();
    render();
}

void SolidFaceSelectionOverlay::clearSelection()
{
    if (!m_selFaceActor && !m_selEdgeActor && m_selectedFace.IsNull()) return;
    removePairNoRender(m_selFaceActor, m_selEdgeActor);
    m_selectedFace = TopoDS_Face();
    render();
}

void SolidFaceSelectionOverlay::clearAll()
{
    const bool hadAny = m_hoverFaceActor || m_hoverEdgeActor || m_selFaceActor || m_selEdgeActor;
    removePairNoRender(m_hoverFaceActor, m_hoverEdgeActor);
    removePairNoRender(m_selFaceActor, m_selEdgeActor);
    m_hoveredFace = TopoDS_Face();
    m_selectedFace = TopoDS_Face();
    if (hadAny) render();
}

void SolidFaceSelectionOverlay::setHoveredFace(const TopoDS_Face& face)
{
    if (face.IsNull() || (!m_selectedFace.IsNull() && m_selectedFace.IsSame(face))) {
        clearHover();
        return;
    }
    if (!m_hoveredFace.IsNull() && m_hoveredFace.IsSame(face) && m_hoverFaceActor != nullptr) {
        return;
    }
    removePairNoRender(m_hoverFaceActor, m_hoverEdgeActor);
    m_hoveredFace = face;
    rebuildActors(face, false, m_hoverFaceActor, m_hoverEdgeActor);
    render();
}

void SolidFaceSelectionOverlay::setSelectedFace(const TopoDS_Face& face)
{
    if (face.IsNull()) {
        clearSelection();
        return;
    }
    if (!m_hoveredFace.IsNull() && m_hoveredFace.IsSame(face)) {
        removePairNoRender(m_hoverFaceActor, m_hoverEdgeActor);
        m_hoveredFace = TopoDS_Face();
    }
    removePairNoRender(m_selFaceActor, m_selEdgeActor);
    m_selectedFace = face;
    rebuildActors(face, true, m_selFaceActor, m_selEdgeActor);
    render();
}

void SolidFaceSelectionOverlay::rebuildActors(
    const TopoDS_Face& face,
    bool isSelection,
    vtkSmartPointer<vtkActor>& faceAct,
    vtkSmartPointer<vtkActor>& edgeAct)
{
    if (!m_renderer || face.IsNull()) return;

    TopLoc_Location loc;
    Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
    if (tri.IsNull()) {
        BRepMesh_IncrementalMesh mesher(face, 0.12, Standard_False, 0.25, Standard_True);
        mesher.Perform();
        tri = BRep_Tool::Triangulation(face, loc);
    }
    if (tri.IsNull()) return;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();
    const gp_Trsf trsf = loc.Transformation();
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
            static_cast<vtkIdType>(n1 - 1),
            static_cast<vtkIdType>((reversed ? n3 : n2) - 1),
            static_cast<vtkIdType>((reversed ? n2 : n3) - 1)
        };
        tris->InsertNextCell(3, ids);
    }
    if (points->GetNumberOfPoints() == 0 || tris->GetNumberOfCells() == 0) return;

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
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(isSelection ? -1.4 : -1.1, isSelection ? -2.0 : -1.5);

    faceAct = vtkSmartPointer<vtkActor>::New();
    faceAct->SetMapper(mapper);
    faceAct->SetPickable(0);
    faceAct->SetForceOpaque(false);

    auto styleFace = [isSelection](vtkProperty* prop) {
        if (!prop) return;
        if (isSelection) {
            prop->SetColor(0.04, 0.62, 0.98);
            prop->SetOpacity(0.30);
        } else {
            prop->SetColor(1.00, 0.55, 0.00);
            prop->SetOpacity(0.18);
        }
        prop->SetAmbient(0.35);
        prop->SetDiffuse(0.60);
        prop->SetSpecular(0.10);
        prop->EdgeVisibilityOff();
        prop->SetBackfaceCulling(0);
        prop->SetFrontfaceCulling(0);
    };
    styleFace(faceAct->GetProperty());
    auto backProp = vtkSmartPointer<vtkProperty>::New();
    styleFace(backProp);
    faceAct->SetBackfaceProperty(backProp);
    m_renderer->AddActor(faceAct);

    if (auto wirePoly = buildFaceBoundaryWirePoly(face)) {
        auto edgeMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        edgeMapper->SetInputData(wirePoly);
        edgeMapper->SetResolveCoincidentTopologyToPolygonOffset();
        edgeMapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-3.0, -5.0);

        edgeAct = vtkSmartPointer<vtkActor>::New();
        edgeAct->SetMapper(edgeMapper);
        edgeAct->SetPickable(0);
        if (vtkProperty* ep = edgeAct->GetProperty()) {
            if (isSelection) {
                ep->SetColor(0.00, 0.72, 1.00);
                ep->SetLineWidth(2.8f);
            } else {
                ep->SetColor(1.00, 0.55, 0.00);
                ep->SetLineWidth(2.2f);
            }
            ep->SetOpacity(0.95);
            ep->SetLighting(false);
        }
        m_renderer->AddActor(edgeAct);
    }
}

void SolidFaceSelectionOverlay::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}
