/**
 * @file TubeFrameOverlay.cpp
 * @brief Renders TubeFrameAssembly B-Rep tubes (steel raw / teal notched) and crimson Min Clamp violation overlays
 */

#include "TubeFrameOverlay.h"

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkCylinderSource.h>
#include <vtkMatrix4x4.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyLine.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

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
#include <Eigen/Geometry>
#endif

#include <algorithm>
#include <cmath>

namespace {
constexpr double kRawR = 0x64 / 255.0, kRawG = 0x74 / 255.0, kRawB = 0x8B / 255.0;          // Steel #64748B
constexpr double kNotchedR = 0x0E / 255.0, kNotchedG = 0xA5 / 255.0, kNotchedB = 0xE9 / 255.0; // Teal #0EA5E9
constexpr double kErrorR = 0xEF / 255.0, kErrorG = 0x44 / 255.0, kErrorB = 0x44 / 255.0;    // Crimson #EF4444
constexpr double kErrorOpacity = 0.58;
constexpr double kGhostCyanR = 0x0E / 255.0, kGhostCyanG = 0xA5 / 255.0, kGhostCyanB = 0xE9 / 255.0;
constexpr double kGhostGreenR = 0x10 / 255.0, kGhostGreenG = 0xB9 / 255.0, kGhostGreenB = 0x81 / 255.0;
constexpr double kGhostPiR = 0xF5 / 255.0, kGhostPiG = 0x9E / 255.0, kGhostPiB = 0x0B / 255.0;
} // namespace

TubeFrameOverlay::TubeFrameOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent), m_renderer(renderer) {}

TubeFrameOverlay::~TubeFrameOverlay()
{
    // Safe teardown: remove actors only if renderer is still alive, ZERO Render() calls.
    clearMemberActors();
    clearHighlightActors();
    clearGhostActors();
}

void TubeFrameOverlay::clearMemberActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& [id, actor] : m_memberActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_memberActors.clear();
}

void TubeFrameOverlay::clearHighlightActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& actor : m_highlightActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_highlightActors.clear();
}

void TubeFrameOverlay::clearGhostActors()
{
    vtkRenderer* ren = m_renderer.Get();
    for (const auto& actor : m_ghostActors) { if (ren && actor) ren->RemoveActor(actor); }
    m_ghostActors.clear();
}

void TubeFrameOverlay::clear()
{
    const bool hadAny = !m_memberActors.empty() || !m_highlightActors.empty() || !m_ghostActors.empty();
    clearMemberActors();
    clearHighlightActors();
    clearGhostActors();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    m_committedHighlights.clear();
    m_previewHighlights.clear();
#endif
    if (hadAny) renderIfReady();
}

void TubeFrameOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
vtkSmartPointer<vtkPolyData> TubeFrameOverlay::shapeToPolyData(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return nullptr;
    try {
        BRepMesh_IncrementalMesh mesher(shape, 0.35, Standard_False, 0.35, Standard_True);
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

void TubeFrameOverlay::syncAssembly(
    const TubeCAD::TubeCore::TubeFrameAssembly& assembly,
    const std::unordered_set<int>& hiddenMemberIds)
{
    clearMemberActors();
    m_committedHighlights.clear();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    for (const auto& member : assembly.members()) {
        if (hiddenMemberIds.count(member.id) || member.activeShape().IsNull()) continue;
        auto poly = shapeToPolyData(member.activeShape());
        if (!poly) continue;

        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(poly);
        mapper->ScalarVisibilityOff();

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->PickableOff();
        if (vtkProperty* prop = actor->GetProperty()) {
            if (member.hasNotch) prop->SetColor(kNotchedR, kNotchedG, kNotchedB);
            else prop->SetColor(kRawR, kRawG, kRawB);
            prop->SetAmbient(0.22); prop->SetDiffuse(0.75);
            prop->SetSpecular(0.30); prop->SetSpecularPower(28.0);
        }
        ren->AddActor(actor);
        m_memberActors.emplace(member.id, std::move(actor));

        if (member.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube &&
            member.bentValidation.hasClampViolation) {
            const double hlRadius = member.outerRadiusMm() + 2.0;
            for (int idx : member.bentValidation.violatingSegmentIndices) {
                if (idx >= 0 && idx < static_cast<int>(member.bentValidation.straightSegments.size())) {
                    const auto& seg = member.bentValidation.straightSegments[static_cast<std::size_t>(idx)];
                    m_committedHighlights.push_back({
                        seg.pStart, seg.pEnd, hlRadius, true,
                        QStringLiteral("ERR_MIN_CLAMP_VIOLATION #%1 Seg #%2").arg(member.id).arg(idx)
                    });
                }
            }
        }
    }
    rebuildHighlightActors();
    renderIfReady();
}

void TubeFrameOverlay::rebuildHighlightActors()
{
    clearHighlightActors();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    auto appendHighlight = [&](const TubeCAD::App::TubeHighlightSegment& seg) {
        const Eigen::Vector3d delta = seg.end - seg.start;
        const double len = delta.norm();
        if (!seg.start.allFinite() || !seg.end.allFinite() || !std::isfinite(len) ||
            len <= 1e-3 || !std::isfinite(seg.radiusMm)) return;

        const Eigen::Vector3d ey = delta / len;
        const Eigen::Vector3d ref = (std::abs(ey.x()) < 0.9) ? Eigen::Vector3d(1.0, 0.0, 0.0) : Eigen::Vector3d(0.0, 1.0, 0.0);
        const Eigen::Vector3d ex = ey.cross(ref).normalized();
        const Eigen::Vector3d ez = ex.cross(ey).normalized();
        const Eigen::Vector3d mid = 0.5 * (seg.start + seg.end);

        auto cyl = vtkSmartPointer<vtkCylinderSource>::New();
        cyl->SetResolution(36); cyl->CappingOn(); cyl->SetCenter(0.0, 0.0, 0.0);
        cyl->SetRadius(std::max(3.0, seg.radiusMm)); cyl->SetHeight(len); cyl->Update();

        auto mat = vtkSmartPointer<vtkMatrix4x4>::New();
        mat->Identity();
        for (int r = 0; r < 3; ++r) {
            mat->SetElement(r, 0, ex[r]); mat->SetElement(r, 1, ey[r]);
            mat->SetElement(r, 2, ez[r]); mat->SetElement(r, 3, mid[r]);
        }

        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(cyl->GetOutputPort());
        mapper->ScalarVisibilityOff();

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper); actor->SetUserMatrix(mat); actor->PickableOff();
        if (vtkProperty* prop = actor->GetProperty()) {
            prop->SetColor(kErrorR, kErrorG, kErrorB); prop->SetOpacity(kErrorOpacity);
            prop->SetAmbient(0.35); prop->SetDiffuse(0.75);
            prop->BackfaceCullingOff(); prop->FrontfaceCullingOff();
        }
        ren->AddActor(actor);
        m_highlightActors.push_back(std::move(actor));
    };

    for (const auto& seg : m_committedHighlights) appendHighlight(seg);
    for (const auto& seg : m_previewHighlights) appendHighlight(seg);
}

void TubeFrameOverlay::syncViolationHighlights(
    const std::vector<TubeCAD::App::TubeHighlightSegment>& highlights)
{
    const bool hadAny = !m_highlightActors.empty();
    m_previewHighlights = highlights;
    rebuildHighlightActors();
    if (hadAny || !m_highlightActors.empty()) renderIfReady();
}

void TubeFrameOverlay::setGhostPreview(const TubeCAD::App::TubeGhostPreviewData& ghost)
{
    clearGhostActors();
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    auto addShapeActor = [&](const TopoDS_Shape& shape, double r, double g, double b, double opacity) {
        auto poly = shapeToPolyData(shape);
        if (!poly) return;
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(poly);
        mapper->ScalarVisibilityOff();
        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->PickableOff();
        if (vtkProperty* prop = actor->GetProperty()) {
            prop->SetColor(r, g, b);
            prop->SetOpacity(opacity);
            prop->SetAmbient(0.32);
            prop->SetDiffuse(0.72);
            prop->SetSpecular(0.25);
            prop->BackfaceCullingOff();
        }
        ren->AddActor(actor);
        m_ghostActors.push_back(std::move(actor));
    };

    for (const auto& s : ghost.primaryCyanShapes)   addShapeActor(s, kGhostCyanR, kGhostCyanG, kGhostCyanB, 0.42);
    for (const auto& s : ghost.secondaryGreenShapes) addShapeActor(s, kGhostGreenR, kGhostGreenG, kGhostGreenB, 0.36);
    for (const auto& s : ghost.removedRedShapes)    addShapeActor(s, kErrorR, kErrorG, kErrorB, 0.55);

    for (const auto& polyPts : ghost.centerlinePolylines) {
        if (polyPts.size() < 2) continue;
        auto pts = vtkSmartPointer<vtkPoints>::New();
        auto line = vtkSmartPointer<vtkPolyLine>::New();
        line->GetPointIds()->SetNumberOfIds(static_cast<vtkIdType>(polyPts.size()));
        for (std::size_t i = 0; i < polyPts.size(); ++i) {
            pts->InsertNextPoint(polyPts[i].x(), polyPts[i].y(), polyPts[i].z());
            line->GetPointIds()->SetId(static_cast<vtkIdType>(i), static_cast<vtkIdType>(i));
        }
        auto cells = vtkSmartPointer<vtkCellArray>::New();
        cells->InsertNextCell(line);
        auto pd = vtkSmartPointer<vtkPolyData>::New();
        pd->SetPoints(pts);
        pd->SetLines(cells);
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(pd);
        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->PickableOff();
        if (vtkProperty* prop = actor->GetProperty()) {
            prop->SetColor(kGhostPiR, kGhostPiG, kGhostPiB);
            prop->SetLineWidth(2.6f);
        }
        ren->AddActor(actor);
        m_ghostActors.push_back(std::move(actor));
    }
    renderIfReady();
}

void TubeFrameOverlay::clearGhostPreview()
{
    if (m_ghostActors.empty()) return;
    clearGhostActors();
    renderIfReady();
}
#endif
