/**
 * @file SketchProfileOverlay.cpp
 * @brief Renders closed multi-hole 2D sketch profiles as translucent Fusion Blue surfaces on any 3D plane
 */

#include "SketchProfileOverlay.h"

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkContourTriangulator.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <cmath>
#include <vector>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#endif

namespace {

constexpr double kFusionBlueR = 0.024;
constexpr double kFusionBlueG = 0.588;
constexpr double kFusionBlueB = 0.843;
constexpr double kProfileOpacity = 0.20;
constexpr double kNormalOffsetMm = 0.05;
constexpr double kOriginOffsetMm = 0.09;

#ifdef TUBECAD_NEW_MODEL
vtkSmartPointer<vtkPolyData> buildSketchOriginPolyData(const TubeCAD::Geometry::Plane& plane, vtkRenderer* ren)
{
    double mmPerPx = 0.45;
    if (ren && ren->GetActiveCamera()) {
        vtkCamera* cam = ren->GetActiveCamera();
        const int* sz = ren->GetSize();
        const double hPx = std::max(240.0, sz ? static_cast<double>(sz[1]) : 600.0);
        if (cam->GetParallelProjection()) {
            mmPerPx = std::max(0.02, (2.0 * cam->GetParallelScale()) / hPx);
        } else {
            double cp[3] = {0.0, 0.0, 0.0};
            cam->GetPosition(cp);
            const auto o = plane.origin();
            const double dist = std::max(10.0, std::hypot(cp[0] - o.x(), std::hypot(cp[1] - o.y(), cp[2] - o.z())));
            const double halfRad = cam->GetViewAngle() * 0.5 * 3.14159265358979323846 / 180.0;
            mmPerPx = std::max(0.02, (2.0 * dist * std::tan(halfRad)) / hPx);
        }
    }
    const double s = mmPerPx;
    vtkNew<vtkPoints> pts;
    vtkNew<vtkCellArray> lines;
    const auto n = plane.normal();
    auto addPt = [&](double uPx, double vPx) -> vtkIdType {
        const auto w = plane.toWorld3D(uPx * s, vPx * s);
        return pts->InsertNextPoint(
            w.x() + kOriginOffsetMm * n.x(),
            w.y() + kOriginOffsetMm * n.y(),
            w.z() + kOriginOffsetMm * n.z());
    };
    auto addSeg = [&](vtkIdType a, vtkIdType b) {
        vtkIdType seg[2] = {a, b};
        lines->InsertNextCell(2, seg);
    };

    const vtkIdType o = addPt(0.0, 0.0);
    const vtkIdType xTip = addPt(46.0, 0.0);
    const vtkIdType xW1 = addPt(37.0, 4.5);
    const vtkIdType xW2 = addPt(37.0, -4.5);
    addSeg(o, xTip);
    addSeg(xTip, xW1);
    addSeg(xTip, xW2);

    const vtkIdType yTip = addPt(0.0, 36.0);
    const vtkIdType yW1 = addPt(-4.2, 27.5);
    const vtkIdType yW2 = addPt(4.2, 27.5);
    addSeg(o, yTip);
    addSeg(yTip, yW1);
    addSeg(yTip, yW2);

    constexpr int kRingSegs = 16;
    constexpr double kRingR = 5.0;
    constexpr double kTwoPi = 6.283185307179586;
    vtkIdType ringIds[kRingSegs];
    for (int i = 0; i < kRingSegs; ++i) {
        const double ang = kTwoPi * static_cast<double>(i) / static_cast<double>(kRingSegs);
        ringIds[i] = addPt(kRingR * std::cos(ang), kRingR * std::sin(ang));
    }
    for (int i = 0; i < kRingSegs; ++i) {
        addSeg(ringIds[i], ringIds[(i + 1) % kRingSegs]);
    }

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(pts);
    poly->SetLines(lines);
    return poly;
}
void appendContourRing(const std::vector<Eigen::Vector2d>& ring,
                       vtkPoints* localPts,
                       vtkCellArray* localLines)
{
    const size_t n = ring.size();
    if (n < 3ULL) return;
    std::vector<vtkIdType> ids;
    ids.reserve(n);
    for (const auto& p : ring) {
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return;
        ids.push_back(localPts->InsertNextPoint(p.x(), p.y(), 0.0));
    }
    for (size_t i = 0; i < n; ++i) {
        vtkIdType seg[2] = {ids[i], ids[(i + 1ULL) % n]};
        localLines->InsertNextCell(2, seg);
    }
}

void triangulateProfileToWorld(const TubeCAD::Geometry::Plane& plane,
                               const TubeCAD::Model::SketchProfile& profile,
                               vtkPoints* outWorldPts,
                               vtkCellArray* outWorldTris)
{
    if (profile.outerPolygon2D.size() < 3ULL) return;

    vtkNew<vtkPoints> localPts;
    vtkNew<vtkCellArray> localLines;
    appendContourRing(profile.outerPolygon2D, localPts, localLines);
    for (const auto& hole : profile.innerPolygons2D) {
        appendContourRing(hole, localPts, localLines);
    }

    const vtkIdType numLines = localLines->GetNumberOfCells();
    if (numLines < 3) return;

    vtkNew<vtkPolyData> contourPoly;
    contourPoly->SetPoints(localPts);
    contourPoly->SetLines(localLines);

    vtkNew<vtkCellArray> localTris;
    const double normalZ[3] = {0.0, 0.0, 1.0};
    vtkContourTriangulator::TriangulateContours(contourPoly, 0, numLines, localTris, normalZ);
    if (localTris->GetNumberOfCells() <= 0) return;

    const auto n = plane.normal();
    const double offX = kNormalOffsetMm * n.x();
    const double offY = kNormalOffsetMm * n.y();
    const double offZ = kNormalOffsetMm * n.z();

    const vtkIdType ptBase = outWorldPts->GetNumberOfPoints();
    const vtkIdType numLocalPts = localPts->GetNumberOfPoints();
    for (vtkIdType i = 0; i < numLocalPts; ++i) {
        double p2[3] = {0.0, 0.0, 0.0};
        localPts->GetPoint(i, p2);
        const auto w = plane.toWorld3D(p2[0], p2[1]);
        outWorldPts->InsertNextPoint(w.x() + offX, w.y() + offY, w.z() + offZ);
    }

    localTris->InitTraversal();
    vtkIdType npts = 0;
    const vtkIdType* pts = nullptr;
    while (localTris->GetNextCell(npts, pts)) {
        if (npts == 3) {
            vtkIdType tri[3] = {ptBase + pts[0], ptBase + pts[1], ptBase + pts[2]};
            outWorldTris->InsertNextCell(3, tri);
        }
    }
}
#endif

} // namespace

SketchProfileOverlay::SketchProfileOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
    m_mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_mapper->ScalarVisibilityOff();
    m_mapper->SetResolveCoincidentTopologyToPolygonOffset();
    m_mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(1.0, 2.0);

    m_actor = vtkSmartPointer<vtkActor>::New();
    m_actor->SetMapper(m_mapper);
    m_actor->PickableOff();
    m_actor->SetVisibility(0);

    if (vtkProperty* prop = m_actor->GetProperty()) {
        prop->SetColor(kFusionBlueR, kFusionBlueG, kFusionBlueB);
        prop->SetOpacity(kProfileOpacity);
        prop->SetLighting(false);
        prop->BackfaceCullingOff();
        prop->FrontfaceCullingOff();
    }

    m_originMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_originMapper->ScalarVisibilityOff();
    m_originMapper->SetResolveCoincidentTopologyToPolygonOffset();
    m_originMapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -4.0);

    m_originActor = vtkSmartPointer<vtkActor>::New();
    m_originActor->SetMapper(m_originMapper);
    m_originActor->PickableOff();
    m_originActor->SetVisibility(0);
    if (vtkProperty* oprop = m_originActor->GetProperty()) {
        oprop->SetColor(0.863, 0.149, 0.149);
        oprop->SetLineWidth(2.6f);
        oprop->SetLighting(false);
    }

    if (vtkRenderer* ren = m_renderer.Get()) {
        ren->AddActor(m_actor);
        ren->AddActor(m_originActor);
        m_actorAdded = true;
        m_originActorAdded = true;
    }
}

SketchProfileOverlay::~SketchProfileOverlay()
{
    if (vtkRenderer* ren = m_renderer.Get()) {
        if (m_actorAdded && m_actor) ren->RemoveActor(m_actor);
        if (m_originActorAdded && m_originActor) ren->RemoveActor(m_originActor);
    }
    m_actorAdded = false;
    m_originActorAdded = false;
}

void SketchProfileOverlay::setSketch(TubeCAD::Model::Sketch* sketch)
{
    m_sketch = sketch;
    update();
}

void SketchProfileOverlay::setVisible(bool visible)
{
    if (m_visible == visible) return;
    m_visible = visible;
    if (!m_visible) {
        const bool wasShown = (m_actor && m_actor->GetVisibility() != 0) ||
                              (m_originActor && m_originActor->GetVisibility() != 0);
        if (m_actor) m_actor->SetVisibility(0);
        if (m_originActor) m_originActor->SetVisibility(0);
        if (wasShown) renderIfReady();
        return;
    }
    if (m_sketch) update();
}

void SketchProfileOverlay::setOriginVisible(bool visible)
{
    if (m_showOrigin == visible) return;
    m_showOrigin = visible;
    if (!m_showOrigin && m_originActor) {
        m_originActor->SetVisibility(0);
        renderIfReady();
    } else if (m_visible && m_sketch) {
        update();
    }
}

void SketchProfileOverlay::clear()
{
    const bool hadContent = (m_sketch != nullptr) || (m_profileCount != 0) ||
                            (m_actor && m_actor->GetVisibility() != 0) ||
                            (m_originActor && m_originActor->GetVisibility() != 0);
    m_sketch = nullptr;
    m_profileCount = 0;
    if (m_actor) m_actor->SetVisibility(0);
    if (m_originActor) m_originActor->SetVisibility(0);
    if (m_mapper) {
        auto emptyPoly = vtkSmartPointer<vtkPolyData>::New();
        m_mapper->SetInputData(emptyPoly);
        m_mapper->Modified();
    }
    if (hadContent) renderIfReady();
}

void SketchProfileOverlay::update()
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_sketch) {
        m_profileCount = 0;
        if (m_actor) m_actor->SetVisibility(0);
        if (m_originActor) m_originActor->SetVisibility(0);
        renderIfReady();
        return;
    }

    if (m_visible && m_showOrigin && m_originActor && m_originMapper) {
        if (vtkRenderer* ren = m_renderer.Get(); !m_originActorAdded && ren) {
            ren->AddActor(m_originActor);
            m_originActorAdded = true;
        }
        m_originMapper->SetInputData(buildSketchOriginPolyData(m_sketch->plane(), m_renderer.Get()));
        m_originMapper->Modified();
        m_originActor->SetVisibility(1);
    } else if (m_originActor) {
        m_originActor->SetVisibility(0);
    }

    const auto profiles = TubeCAD::Model::ClosedProfileFinder::findProfiles(*m_sketch);
    m_profileCount = static_cast<int>(profiles.size());
    if (!m_visible || profiles.empty()) {
        if (m_actor) m_actor->SetVisibility(0);
        renderIfReady();
        return;
    }

    vtkNew<vtkPoints> worldPts;
    vtkNew<vtkCellArray> worldTris;
    const auto& plane = m_sketch->plane();
    for (const auto& profile : profiles) {
        triangulateProfileToWorld(plane, profile, worldPts, worldTris);
    }

    if (worldTris->GetNumberOfCells() <= 0) {
        if (m_actor) m_actor->SetVisibility(0);
        renderIfReady();
        return;
    }

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(worldPts);
    polyData->SetPolys(worldTris);
    m_mapper->SetInputData(polyData);
    m_mapper->Modified();

    if (m_actor) {
        if (vtkRenderer* ren = m_renderer.Get(); !m_actorAdded && ren) {
            ren->AddActor(m_actor);
            m_actorAdded = true;
        }
        m_actor->SetVisibility(1);
    }
    renderIfReady();
#else
    m_profileCount = 0;
    if (m_actor) m_actor->SetVisibility(0);
#endif
}

void SketchProfileOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}
