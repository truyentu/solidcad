// src/viewer/SheetMetalOverlay.cpp
#include "SheetMetalOverlay.h"

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyLine.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>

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
constexpr double kSheetR = 0x0E / 255.0, kSheetG = 0xA5 / 255.0, kSheetB = 0xE9 / 255.0; // Cyan #0EA5E9
constexpr double kFlatR  = 0x10 / 255.0, kFlatG  = 0xB9 / 255.0, kFlatB  = 0x81 / 255.0; // Emerald #10B981
constexpr double kAmberR = 0xF5 / 255.0, kAmberG = 0x9E / 255.0, kAmberB = 0x0B / 255.0; // Amber #F59E0B
constexpr double kEtchR  = 0xD9 / 255.0, kEtchG  = 0x46 / 255.0, kEtchB  = 0xEF / 255.0; // Magenta #D946EF
constexpr double kErrR   = 0xEF / 255.0, kErrG   = 0x44 / 255.0, kErrB   = 0x44 / 255.0; // Crimson #EF4444
} // namespace

SheetMetalOverlay::SheetMetalOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent), m_renderer(renderer) {}

SheetMetalOverlay::~SheetMetalOverlay()
{
    // Safe teardown: never call Render() in destructor.
    clearPartActors();
    clearDecorActors();
    clearGhostActors();
}

void SheetMetalOverlay::clearPartActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& [id, actor] : m_partActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_partActors.clear();
}

void SheetMetalOverlay::clearDecorActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& actor : m_decorActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_decorActors.clear();
}

void SheetMetalOverlay::clearGhostActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& actor : m_ghostActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_ghostActors.clear();
}

void SheetMetalOverlay::clear()
{
    const bool had = !m_partActors.empty() || !m_decorActors.empty() || !m_ghostActors.empty();
    clearPartActors();
    clearDecorActors();
    clearGhostActors();
    if (had) renderIfReady();
}

void SheetMetalOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
vtkSmartPointer<vtkPolyData> SheetMetalOverlay::shapeToPolyData(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return nullptr;
    try {
        BRepMesh_IncrementalMesh mesher(shape, 0.25, Standard_False, 0.35, Standard_True);
        if (!mesher.IsDone()) return nullptr;

        auto points = vtkSmartPointer<vtkPoints>::New();
        auto triangles = vtkSmartPointer<vtkCellArray>::New();
        vtkIdType pointOffset = 0;

        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face face = TopoDS::Face(exp.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
            if (tri.IsNull()) continue;

            const gp_Trsf trsf = loc.Transformation();
            const int nbNodes = tri->NbNodes();
            for (int i = 1; i <= nbNodes; ++i) {
                gp_Pnt p = tri->Node(i);
                p.Transform(trsf);
                points->InsertNextPoint(p.X(), p.Y(), p.Z());
            }

            const bool reversed = (face.Orientation() == TopAbs_REVERSED);
            const int nbTris = tri->NbTriangles();
            for (int i = 1; i <= nbTris; ++i) {
                int n1 = 0, n2 = 0, n3 = 0;
                tri->Triangle(i).Get(n1, n2, n3);
                vtkIdType pts[3] = {
                    pointOffset + n1 - 1,
                    reversed ? (pointOffset + n3 - 1) : (pointOffset + n2 - 1),
                    reversed ? (pointOffset + n2 - 1) : (pointOffset + n3 - 1)
                };
                triangles->InsertNextCell(3, pts);
            }
            pointOffset += nbNodes;
        }
        if (points->GetNumberOfPoints() == 0 || triangles->GetNumberOfCells() == 0) return nullptr;
        auto polyData = vtkSmartPointer<vtkPolyData>::New();
        polyData->SetPoints(points);
        polyData->SetPolys(triangles);
        return polyData;
    } catch (const Standard_Failure&) {
        return nullptr;
    }
}

vtkSmartPointer<vtkActor> SheetMetalOverlay::makePolylineActor(
    const std::vector<Eigen::Vector3d>& pts,
    double r, double g, double b,
    double lineWidth) const
{
    if (pts.size() < 2) return nullptr;
    auto vPts = vtkSmartPointer<vtkPoints>::New();
    auto line = vtkSmartPointer<vtkPolyLine>::New();
    line->GetPointIds()->SetNumberOfIds(static_cast<vtkIdType>(pts.size()));
    for (std::size_t i = 0; i < pts.size(); ++i) {
        vPts->InsertNextPoint(pts[i].x(), pts[i].y(), pts[i].z());
        line->GetPointIds()->SetId(static_cast<vtkIdType>(i), static_cast<vtkIdType>(i));
    }
    auto cells = vtkSmartPointer<vtkCellArray>::New();
    cells->InsertNextCell(line);
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(vPts);
    poly->SetLines(cells);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    if (vtkProperty* prop = actor->GetProperty()) {
        prop->SetColor(r, g, b);
        prop->SetLineWidth(static_cast<float>(lineWidth));
        prop->SetLighting(false);
    }
    return actor;
}

vtkSmartPointer<vtkActor> SheetMetalOverlay::makeSphereMarkerActor(
    const Eigen::Vector3d& center,
    double radiusMm,
    double r, double g, double b) const
{
    auto sphere = vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetCenter(center.x(), center.y(), center.z());
    sphere->SetRadius(radiusMm);
    sphere->SetThetaResolution(14);
    sphere->SetPhiResolution(14);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphere->GetOutputPort());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    if (vtkProperty* prop = actor->GetProperty()) {
        prop->SetColor(r, g, b);
        prop->SetOpacity(0.75);
    }
    return actor;
}

void SheetMetalOverlay::syncAssembly(
    const TubeCAD::SheetMetalCore::SheetMetalAssembly& assembly,
    bool flattenPreviewMode,
    const std::unordered_set<int>& hiddenPartIds)
{
    clearPartActors();
    clearDecorActors();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    for (const auto& part : assembly.parts()) {
        if (hiddenPartIds.count(part.id)) continue;

        if (flattenPreviewMode || part.noBendsActive) {
            const auto flat = TubeCAD::SheetMetalCore::FlatPatternEngine::computeFlatPattern(part);
            if (!flat.valid) continue;
            if (!flat.outerBoundaryCCW.empty()) {
                std::vector<Eigen::Vector3d> pts;
                for (const auto& p : flat.outerBoundaryCCW) pts.emplace_back(p.x, p.y, 0.2);
                pts.push_back(pts.front());
                if (auto act = makePolylineActor(pts, kFlatR, kFlatG, kFlatB, 2.4)) {
                    ren->AddActor(act);
                    m_decorActors.push_back(std::move(act));
                }
            }
            for (const auto& loop : flat.innerCutLoopsCW) {
                std::vector<Eigen::Vector3d> pts;
                for (const auto& p : loop) pts.emplace_back(p.x, p.y, 0.22);
                if (!pts.empty()) pts.push_back(pts.front());
                if (auto act = makePolylineActor(pts, kFlatR, kFlatG, kFlatB, 1.8)) {
                    ren->AddActor(act);
                    m_decorActors.push_back(std::move(act));
                }
            }
            for (const auto& bl : flat.bendLines) {
                std::vector<Eigen::Vector3d> pts = {
                    {bl.p0.x, bl.p0.y, 0.3},
                    {bl.p1.x, bl.p1.y, 0.3}
                };
                const bool isUp = bl.isBendUp;
                if (auto act = makePolylineActor(pts, isUp ? kAmberR : kSheetR, isUp ? kAmberG : kSheetG, isUp ? kAmberB : kSheetB, 2.2)) {
                    ren->AddActor(act);
                    m_decorActors.push_back(std::move(act));
                }
            }
            for (const auto& etch : flat.etchPolylines) {
                std::vector<Eigen::Vector3d> pts;
                for (const auto& p : etch) pts.emplace_back(p.x, p.y, 0.35);
                if (auto act = makePolylineActor(pts, kEtchR, kEtchG, kEtchB, 2.0)) {
                    ren->AddActor(act);
                    m_decorActors.push_back(std::move(act));
                }
            }
            continue;
        }

        if (part.foldedShape.IsNull()) continue;
        auto poly = shapeToPolyData(part.foldedShape);
        if (!poly) continue;
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(poly);
        mapper->ScalarVisibilityOff();

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->PickableOn();
        if (vtkProperty* prop = actor->GetProperty()) {
            prop->SetColor(kSheetR, kSheetG, kSheetB);
            prop->SetAmbient(0.24);
            prop->SetDiffuse(0.74);
            prop->SetSpecular(0.32);
            prop->SetSpecularPower(30.0);
            prop->SetEdgeVisibility(true);
            prop->SetEdgeColor(0.06, 0.25, 0.42);
            prop->SetLineWidth(1.0);
        }
        ren->AddActor(actor);
        m_partActors.emplace(part.id, std::move(actor));

        // Render committed magenta Laser Etch strokes on 3D flanges
        for (const auto& st : part.etchStrokes) {
            const auto* fl = part.findFlangeById(st.hostFlangeId);
            if (!fl || st.pointsLocal2D.size() < 2) continue;
            std::vector<Eigen::Vector3d> pts3;
            for (const auto& p2 : st.pointsLocal2D) {
                const auto o = fl->localPlane.origin();
                const auto ux = fl->localPlane.xAxis();
                const auto uy = fl->localPlane.yAxis();
                const auto n = fl->localPlane.normal();
                pts3.emplace_back(o.x() + ux.x() * p2.x + uy.x() * p2.y + 0.2 * n.x(),
                                  o.y() + ux.y() * p2.x + uy.y() * p2.y + 0.2 * n.y(),
                                  o.z() + ux.z() * p2.x + uy.z() * p2.y + 0.2 * n.z());
            }
            if (auto act = makePolylineActor(pts3, kEtchR, kEtchG, kEtchB, 2.2)) {
                ren->AddActor(act);
                m_decorActors.push_back(std::move(act));
            }
        }
    }
    renderIfReady();
}

void SheetMetalOverlay::setGhostPreview(const TubeCAD::App::SheetGhostPreviewData& ghost)
{
    clearGhostActors();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    auto addShapeList = [&](const std::vector<TopoDS_Shape>& shapes, double r, double g, double b, double opacity) {
        for (const auto& sh : shapes) {
            auto poly = shapeToPolyData(sh);
            if (!poly) continue;
            auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
            mapper->SetInputData(poly);
            mapper->ScalarVisibilityOff();
            auto actor = vtkSmartPointer<vtkActor>::New();
            actor->SetMapper(mapper);
            actor->PickableOff();
            if (vtkProperty* prop = actor->GetProperty()) {
                prop->SetColor(r, g, b);
                prop->SetOpacity(opacity);
                prop->SetEdgeVisibility(true);
                prop->SetEdgeColor(r * 0.5, g * 0.5, b * 0.5);
            }
            ren->AddActor(actor);
            m_ghostActors.push_back(std::move(actor));
        }
    };

    addShapeList(ghost.primaryCyanShapes, kSheetR, kSheetG, kSheetB, 0.62);
    addShapeList(ghost.bendAmberShapes, kAmberR, kAmberG, kAmberB, 0.72);
    addShapeList(ghost.warningRedShapes, kErrR, kErrG, kErrB, 0.68);

    for (const auto& pl : ghost.etchMagentaPolylines) {
        if (auto act = makePolylineActor(pl, kEtchR, kEtchG, kEtchB, 2.4)) {
            ren->AddActor(act);
            m_ghostActors.push_back(std::move(act));
        }
    }
    for (const auto& m : ghost.dfmMarkers) {
        if (auto act = makeSphereMarkerActor(m.position, 4.5, m.isError ? kErrR : kAmberR, m.isError ? kErrG : kAmberG, m.isError ? kErrB : kAmberB)) {
            ren->AddActor(act);
            m_ghostActors.push_back(std::move(act));
        }
    }
    for (const auto& re : ghost.ripOrBendEdges) {
        std::vector<Eigen::Vector3d> seg = {re.start, re.end};
        if (auto act = makePolylineActor(seg, re.isRip ? kErrR : kFlatR, re.isRip ? kErrG : kFlatG, re.isRip ? kErrB : kFlatB, 2.8)) {
            ren->AddActor(act);
            m_ghostActors.push_back(std::move(act));
        }
    }
    renderIfReady();
}

void SheetMetalOverlay::clearGhostPreview()
{
    if (m_ghostActors.empty()) return;
    clearGhostActors();
    renderIfReady();
}
#endif
