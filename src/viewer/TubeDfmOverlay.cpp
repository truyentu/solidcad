/**
 * @file TubeDfmOverlay.cpp
 * @brief Renders color-coded DFM clearance / TIG weldability spheres and translucent amber Welding Jig preview
 */

#include "TubeDfmOverlay.h"

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkGlyph3D.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>
#include <vtkUnsignedCharArray.h>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#endif

namespace {
constexpr unsigned char kSafeRgb[3] = {0x10, 0xB9, 0x81};  // Green #10B981
constexpr unsigned char kTightRgb[3] = {0xF5, 0x9E, 0x0B}; // Amber #F59E0B
constexpr unsigned char kAlertRgb[3] = {0xEF, 0x44, 0x44}; // Red #EF4444
constexpr double kJigR = 0xF5 / 255.0, kJigG = 0x9E / 255.0, kJigB = 0x0B / 255.0, kJigOpacity = 0.55;
constexpr double kStlMarkerRadiusMm = 2.2, kTigMarkerRadiusMm = 4.2;
} // namespace

TubeDfmOverlay::TubeDfmOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent), m_renderer(renderer) {}

TubeDfmOverlay::~TubeDfmOverlay()
{
    // Safe teardown: remove actors only if renderer is alive, ZERO Render() calls.
    clearActorsOnly();
}

void TubeDfmOverlay::clearActorsOnly()
{
    if (vtkRenderer* ren = m_renderer.Get()) {
        if (m_stlMarkerActor) ren->RemoveActor(m_stlMarkerActor);
        if (m_tigMarkerActor) ren->RemoveActor(m_tigMarkerActor);
        if (m_jigActor) ren->RemoveActor(m_jigActor);
    }
    m_stlMarkerActor = nullptr;
    m_tigMarkerActor = nullptr;
    m_jigActor = nullptr;
    m_markerCount = 0;
}

void TubeDfmOverlay::clear()
{
    const bool hadAny = m_stlMarkerActor || m_tigMarkerActor || m_jigActor;
    clearActorsOnly();
    if (hadAny) renderIfReady();
}

void TubeDfmOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
vtkSmartPointer<vtkActor> TubeDfmOverlay::buildSphereGlyphActor(
    const std::vector<TubeCAD::App::TubeDfmMarker>& markers, bool tigOnly, double radiusMm)
{
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto colors = vtkSmartPointer<vtkUnsignedCharArray>::New();
    colors->SetNumberOfComponents(3);
    colors->SetName("DfmColors");

    for (const auto& m : markers) {
        if (m.isTigPoint != tigOnly || !m.position.allFinite()) continue;
        points->InsertNextPoint(m.position.x(), m.position.y(), m.position.z());
        const unsigned char* rgb = (m.severity >= 2) ? kAlertRgb : ((m.severity == 1) ? kTightRgb : kSafeRgb);
        colors->InsertNextTuple3(rgb[0], rgb[1], rgb[2]);
    }
    if (points->GetNumberOfPoints() == 0) return nullptr;

    auto cloud = vtkSmartPointer<vtkPolyData>::New();
    cloud->SetPoints(points);
    cloud->GetPointData()->SetScalars(colors);

    auto sphere = vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetRadius(radiusMm);
    sphere->SetThetaResolution(tigOnly ? 14 : 10);
    sphere->SetPhiResolution(tigOnly ? 12 : 8);

    auto glyph = vtkSmartPointer<vtkGlyph3D>::New();
    glyph->SetInputData(cloud);
    glyph->SetSourceConnection(sphere->GetOutputPort());
    glyph->ScalingOff();
    glyph->SetColorModeToColorByScalar();
    glyph->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(glyph->GetOutputPort());
    mapper->ScalarVisibilityOn();
    mapper->SetScalarModeToUsePointData();
    mapper->SetColorModeToDirectScalars();

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    if (vtkProperty* prop = actor->GetProperty()) {
        prop->SetAmbient(0.35); prop->SetDiffuse(0.75); prop->SetSpecular(0.20);
    }
    return actor;
}

vtkSmartPointer<vtkPolyData> TubeDfmOverlay::shapeToPolyData(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return nullptr;
    try {
        BRepMesh_IncrementalMesh mesher(shape, 0.25, Standard_False, 0.30, Standard_True);
        if (!mesher.IsDone()) return nullptr;

        auto points = vtkSmartPointer<vtkPoints>::New();
        auto triangles = vtkSmartPointer<vtkCellArray>::New();
        vtkIdType offset = 0;

        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face face = TopoDS::Face(exp.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
            if (tri.IsNull()) continue;

            const gp_Trsf trsf = loc.Transformation();
            const int nbNodes = tri->NbNodes();
            for (int i = 1; i <= nbNodes; ++i) {
                gp_Pnt p = tri->Node(i); p.Transform(trsf);
                points->InsertNextPoint(p.X(), p.Y(), p.Z());
            }
            const bool rev = (face.Orientation() == TopAbs_REVERSED);
            const int nbTris = tri->NbTriangles();
            for (int i = 1; i <= nbTris; ++i) {
                int n1 = 0, n2 = 0, n3 = 0;
                tri->Triangle(i).Get(n1, n2, n3);
                vtkIdType pts[3] = {offset + n1 - 1, rev ? (offset + n3 - 1) : (offset + n2 - 1), rev ? (offset + n2 - 1) : (offset + n3 - 1)};
                triangles->InsertNextCell(3, pts);
            }
            offset += nbNodes;
        }
        if (points->GetNumberOfPoints() == 0 || triangles->GetNumberOfCells() == 0) return nullptr;
        auto poly = vtkSmartPointer<vtkPolyData>::New();
        poly->SetPoints(points); poly->SetPolys(triangles);
        return poly;
    } catch (const Standard_Failure&) { return nullptr; }
}

void TubeDfmOverlay::sync(
    const std::vector<TubeCAD::App::TubeDfmMarker>& markers,
    const TopoDS_Shape& jigPreviewShape)
{
    const bool hadAny = m_stlMarkerActor || m_tigMarkerActor || m_jigActor;
    clearActorsOnly();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    m_markerCount = static_cast<int>(markers.size());
    if (!markers.empty()) {
        if ((m_stlMarkerActor = buildSphereGlyphActor(markers, false, kStlMarkerRadiusMm))) ren->AddActor(m_stlMarkerActor);
        if ((m_tigMarkerActor = buildSphereGlyphActor(markers, true, kTigMarkerRadiusMm))) ren->AddActor(m_tigMarkerActor);
    }

    if (!jigPreviewShape.IsNull()) {
        if (auto poly = shapeToPolyData(jigPreviewShape)) {
            auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
            mapper->SetInputData(poly); mapper->ScalarVisibilityOff();
            m_jigActor = vtkSmartPointer<vtkActor>::New();
            m_jigActor->SetMapper(mapper); m_jigActor->PickableOff();
            if (vtkProperty* prop = m_jigActor->GetProperty()) {
                prop->SetColor(kJigR, kJigG, kJigB); prop->SetOpacity(kJigOpacity);
                prop->SetAmbient(0.28); prop->SetDiffuse(0.75); prop->SetSpecular(0.25);
                prop->BackfaceCullingOff(); prop->FrontfaceCullingOff();
            }
            ren->AddActor(m_jigActor);
        }
    }
    if (hadAny || m_stlMarkerActor || m_tigMarkerActor || m_jigActor) renderIfReady();
}
#endif
