/**
 * @file DocumentSketchesOverlay.cpp
 * @brief Layer-3 VTK wireframe overlay for committed/inactive 2D Sketches in 3D space
 */

#include "DocumentSketchesOverlay.h"

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <vector>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kNormalLiftMm = 0.08;
constexpr double kPointCrossHalfMm = 2.2;
constexpr int kCircleSegments = 64;
constexpr int kArcSegments = 36;

#ifdef TUBECAD_NEW_MODEL
TubeCAD::Geometry::Point3 liftedWorldPoint(const TubeCAD::Geometry::Plane& plane, double u, double v)
{
    return plane.toWorld3D(u, v) + plane.normal() * kNormalLiftMm;
}

void appendWorldSegment(const TubeCAD::Geometry::Plane& plane,
                        double u1, double v1, double u2, double v2,
                        vtkPoints* pts, vtkCellArray* lines)
{
    const auto p1 = liftedWorldPoint(plane, u1, v1);
    const auto p2 = liftedWorldPoint(plane, u2, v2);
    const vtkIdType i1 = pts->InsertNextPoint(p1.x(), p1.y(), p1.z());
    const vtkIdType i2 = pts->InsertNextPoint(p2.x(), p2.y(), p2.z());
    const vtkIdType seg[2] = {i1, i2};
    lines->InsertNextCell(2, seg);
}

bool projectIfInFrontOfCamera(vtkRenderer* ren, const TubeCAD::Geometry::Point3& wp,
                              const double camPos[3], const double camDir[3], double outPx[2])
{
    const double vx = wp.x() - camPos[0];
    const double vy = wp.y() - camPos[1];
    const double vz = wp.z() - camPos[2];
    if (vx * camDir[0] + vy * camDir[1] + vz * camDir[2] <= 1e-3) return false;
    ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    outPx[0] = dp[0];
    outPx[1] = dp[1];
    return std::isfinite(outPx[0]) && std::isfinite(outPx[1]);
}

double pointToSegmentDistPx(double sx, double sy, const double a[2], const double b[2])
{
    const double dx = b[0] - a[0];
    const double dy = b[1] - a[1];
    const double len2 = dx * dx + dy * dy;
    if (len2 <= 1e-9) return std::hypot(sx - a[0], sy - a[1]);
    const double t = std::clamp(((sx - a[0]) * dx + (sy - a[1]) * dy) / len2, 0.0, 1.0);
    return std::hypot(sx - (a[0] + t * dx), sy - (a[1] + t * dy));
}
#endif

vtkSmartPointer<vtkPolyDataMapper> makeSketchLineMapper()
{
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->ScalarVisibilityOff();
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-4.5, -9.0);
    return mapper;
}

vtkSmartPointer<vtkActor> makeSketchLineActor(vtkPolyDataMapper* mapper, bool dashed)
{
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->SetForceOpaque(true);
    actor->SetVisibility(0);
    if (vtkProperty* prop = actor->GetProperty()) {
        prop->SetLighting(false);
        prop->SetOpacity(1.0);
        prop->SetLineWidth(dashed ? 1.6f : 2.2f);
        if (dashed) prop->SetLineStipplePattern(0xAAAA);
    }
    return actor;
}

} // namespace

DocumentSketchesOverlay::DocumentSketchesOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

DocumentSketchesOverlay::~DocumentSketchesOverlay()
{
    clearAll();
}

void DocumentSketchesOverlay::setPartDocument(TubeCAD::Model::PartDocument* document)
{
    if (m_document == document) return;
    clearAll();
    m_document = document;
    if (m_document) updateAll();
}

void DocumentSketchesOverlay::setEditingSketchId(int sketchId)
{
    if (m_editingSketchId == sketchId) return;
    m_editingSketchId = sketchId;
    updateAll();
}

void DocumentSketchesOverlay::setVisible(bool visible)
{
    if (m_visible == visible) return;
    m_visible = visible;
    updateAll();
}

void DocumentSketchesOverlay::setSketchVisibilityOverride(int sketchId, bool visible)
{
    m_visibilityOverrides[sketchId] = visible ? VisibilityMode::ForceVisible : VisibilityMode::ForceHidden;
    updateAll();
}

void DocumentSketchesOverlay::clearSketchVisibilityOverride(int sketchId)
{
    if (m_visibilityOverrides.remove(sketchId) > 0) updateAll();
}

void DocumentSketchesOverlay::clearAllOverrides()
{
    if (m_visibilityOverrides.isEmpty()) return;
    m_visibilityOverrides.clear();
    updateAll();
}

DocumentSketchesOverlay::VisibilityMode DocumentSketchesOverlay::sketchVisibilityMode(int sketchId) const
{
    return m_visibilityOverrides.value(sketchId, VisibilityMode::Auto);
}

bool DocumentSketchesOverlay::isSketchConsumedByActiveFeature(
    const TubeCAD::Model::PartDocument& document,
    const TubeCAD::Model::Sketch* sketch)
{
#ifdef TUBECAD_NEW_MODEL
    if (!sketch) return false;
    for (const auto* f : document.features()) {
        if (!f || f->isSuppressed() || document.isFeatureRolledBack(f->id())) continue;
        if (const auto* sbf = dynamic_cast<const TubeCAD::Model::SketchBasedFeature*>(f)) {
            if (sbf->sketch() == sketch) return true;
        } else if (const auto* sw = dynamic_cast<const TubeCAD::Model::SweepFeature*>(f)) {
            if (sw->profileSketch() == sketch || sw->pathSketch() == sketch) return true;
        } else if (const auto* loft = dynamic_cast<const TubeCAD::Model::LoftFeature*>(f)) {
            const auto& secs = loft->sectionSketches();
            if (std::find(secs.begin(), secs.end(), sketch) != secs.end()) return true;
        }
    }
#else
    Q_UNUSED(document);
    Q_UNUSED(sketch);
#endif
    return false;
}

bool DocumentSketchesOverlay::isSketchVisible(int sketchId) const
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_visible || !m_document) return false;
    const auto* sk = m_document->sketch(sketchId);
    if (!sk) return false;
    switch (sketchVisibilityMode(sketchId)) {
    case VisibilityMode::ForceVisible: return true;
    case VisibilityMode::ForceHidden:  return false;
    case VisibilityMode::Auto: {
        if (sk->hostSupport().kind == TubeCAD::Model::SketchHostKind::SolidFace) {
            const int hfid = sk->hostSupport().hostFeatureId;
            const auto* hf = m_document->feature(hfid);
            if (!hf || hf->isSuppressed() || m_document->isFeatureRolledBack(hfid)) return false;
        }
        return !isSketchConsumedByActiveFeature(*m_document, sk);
    }
    }
#else
    Q_UNUSED(sketchId);
#endif
    return false;
}

bool DocumentSketchesOverlay::isSketchRenderedInViewport(int sketchId) const
{
    if (!m_visible || !m_renderer || sketchId == m_editingSketchId) return false;
    const auto it = m_actorsBySketchId.constFind(sketchId);
    if (it == m_actorsBySketchId.constEnd()) return false;
    const bool solidShown = it->hasSolidGeometry && it->solidActor && it->solidActor->GetVisibility() != 0;
    const bool consShown = it->hasConstructionGeometry && it->constructionActor && it->constructionActor->GetVisibility() != 0;
    return solidShown || consShown;
}

int DocumentSketchesOverlay::renderedSketchCount() const
{
    int count = 0;
    for (auto it = m_actorsBySketchId.cbegin(); it != m_actorsBySketchId.cend(); ++it) {
        if (isSketchRenderedInViewport(it.key())) ++count;
    }
    return count;
}

void DocumentSketchesOverlay::setSelectedSketch(int sketchId)
{
    if (m_selectedSketchId == sketchId) return;
    m_selectedSketchId = sketchId;
    const bool dark = isDarkBackground();
    for (auto it = m_actorsBySketchId.begin(); it != m_actorsBySketchId.end(); ++it) {
        applySketchStyle(it.key(), it.value(), dark);
    }
    renderIfReady();
}

void DocumentSketchesOverlay::setHoveredSketch(int sketchId)
{
    if (m_hoveredSketchId == sketchId) return;
    m_hoveredSketchId = sketchId;
    const bool dark = isDarkBackground();
    for (auto it = m_actorsBySketchId.begin(); it != m_actorsBySketchId.end(); ++it) {
        applySketchStyle(it.key(), it.value(), dark);
    }
    renderIfReady();
}

void DocumentSketchesOverlay::clearAll()
{
    for (auto it = m_actorsBySketchId.begin(); it != m_actorsBySketchId.end(); ++it) {
        removePairFromRenderer(it.value());
    }
    m_actorsBySketchId.clear();
    m_selectedSketchId = -1;
    m_hoveredSketchId = -1;
    renderIfReady();
}

void DocumentSketchesOverlay::updateAll()
{
#ifdef TUBECAD_NEW_MODEL
    vtkRenderer* ren = m_renderer.Get();
    if (!ren || !m_document) {
        clearAll();
        return;
    }

    std::unordered_set<int> liveIds;
    for (const auto* sk : m_document->sketches()) {
        if (sk) liveIds.insert(sk->id());
    }

    for (auto it = m_actorsBySketchId.begin(); it != m_actorsBySketchId.end();) {
        if (liveIds.count(it.key()) == 0) {
            removePairFromRenderer(it.value());
            m_visibilityOverrides.remove(it.key());
            if (m_selectedSketchId == it.key()) m_selectedSketchId = -1;
            if (m_hoveredSketchId == it.key()) m_hoveredSketchId = -1;
            it = m_actorsBySketchId.erase(it);
        } else {
            ++it;
        }
    }

    const bool dark = isDarkBackground();
    for (const auto* sk : m_document->sketches()) {
        if (!sk) continue;
        SketchActorPair& pair = m_actorsBySketchId[sk->id()];
        rebuildSketchActors(*sk, pair);
        applySketchStyle(sk->id(), pair, dark);
    }
    renderIfReady();
#endif
}

void DocumentSketchesOverlay::rebuildSketchActors(const TubeCAD::Model::Sketch& sketch, SketchActorPair& pair)
{
#ifdef TUBECAD_NEW_MODEL
    vtkRenderer* ren = m_renderer.Get();
    if (!ren) return;

    if (!pair.solidMapper) {
        pair.solidMapper = makeSketchLineMapper();
        pair.solidActor = makeSketchLineActor(pair.solidMapper, false);
        ren->AddActor(pair.solidActor);
    }
    if (!pair.constructionMapper) {
        pair.constructionMapper = makeSketchLineMapper();
        pair.constructionActor = makeSketchLineActor(pair.constructionMapper, true);
        ren->AddActor(pair.constructionActor);
    }

    vtkNew<vtkPoints> solidPts, consPts;
    vtkNew<vtkCellArray> solidLines, consLines;
    const auto& plane = sketch.plane();

    std::unordered_set<int> referencedPointIds;
    for (const auto* ln : sketch.lines()) {
        if (!ln || !ln->startPoint() || !ln->endPoint()) continue;
        referencedPointIds.insert(ln->startPoint()->id());
        referencedPointIds.insert(ln->endPoint()->id());
        const double x1 = ln->startPoint()->x(), y1 = ln->startPoint()->y();
        const double x2 = ln->endPoint()->x(), y2 = ln->endPoint()->y();
        if (std::hypot(x2 - x1, y2 - y1) <= 1e-6) continue;
        appendWorldSegment(plane, x1, y1, x2, y2,
                           ln->isConstruction() ? consPts.GetPointer() : solidPts.GetPointer(),
                           ln->isConstruction() ? consLines.GetPointer() : solidLines.GetPointer());
    }

    for (const auto* ci : sketch.circles()) {
        if (!ci || !ci->center() || ci->radius() <= 1e-6) continue;
        referencedPointIds.insert(ci->center()->id());
        const double cx = ci->center()->x(), cy = ci->center()->y(), r = ci->radius();
        vtkPoints* pts = ci->isConstruction() ? consPts.GetPointer() : solidPts.GetPointer();
        vtkCellArray* cells = ci->isConstruction() ? consLines.GetPointer() : solidLines.GetPointer();
        const vtkIdType base = pts->GetNumberOfPoints();
        for (int i = 0; i <= kCircleSegments; ++i) {
            const double ang = kTwoPi * static_cast<double>(i) / static_cast<double>(kCircleSegments);
            const auto wp = liftedWorldPoint(plane, cx + r * std::cos(ang), cy + r * std::sin(ang));
            pts->InsertNextPoint(wp.x(), wp.y(), wp.z());
        }
        cells->InsertNextCell(kCircleSegments + 1);
        for (int i = 0; i <= kCircleSegments; ++i) cells->InsertCellPoint(base + i);
    }

    for (const auto* ar : sketch.arcs()) {
        if (!ar || !ar->center() || !ar->startPoint() || !ar->endPoint() || ar->radius() <= 1e-6) continue;
        referencedPointIds.insert(ar->center()->id());
        referencedPointIds.insert(ar->startPoint()->id());
        referencedPointIds.insert(ar->endPoint()->id());
        const double cx = ar->center()->x(), cy = ar->center()->y(), r = ar->radius();
        const double aStart = std::atan2(ar->startPoint()->y() - cy, ar->startPoint()->x() - cx);
        const double aEnd = std::atan2(ar->endPoint()->y() - cy, ar->endPoint()->x() - cx);
        double span = aEnd - aStart;
        if (span <= 1e-9) span += kTwoPi;

        vtkPoints* pts = ar->isConstruction() ? consPts.GetPointer() : solidPts.GetPointer();
        vtkCellArray* cells = ar->isConstruction() ? consLines.GetPointer() : solidLines.GetPointer();
        const vtkIdType base = pts->GetNumberOfPoints();
        for (int i = 0; i <= kArcSegments; ++i) {
            const double ang = aStart + span * (static_cast<double>(i) / static_cast<double>(kArcSegments));
            const auto wp = liftedWorldPoint(plane, cx + r * std::cos(ang), cy + r * std::sin(ang));
            pts->InsertNextPoint(wp.x(), wp.y(), wp.z());
        }
        cells->InsertNextCell(kArcSegments + 1);
        for (int i = 0; i <= kArcSegments; ++i) cells->InsertCellPoint(base + i);
    }

    for (const auto* pt : sketch.points()) {
        if (!pt || referencedPointIds.count(pt->id()) != 0) continue;
        vtkPoints* pts = pt->isConstruction() ? consPts.GetPointer() : solidPts.GetPointer();
        vtkCellArray* cells = pt->isConstruction() ? consLines.GetPointer() : solidLines.GetPointer();
        appendWorldSegment(plane, pt->x() - kPointCrossHalfMm, pt->y(), pt->x() + kPointCrossHalfMm, pt->y(), pts, cells);
        appendWorldSegment(plane, pt->x(), pt->y() - kPointCrossHalfMm, pt->x(), pt->y() + kPointCrossHalfMm, pts, cells);
    }

    auto solidPoly = vtkSmartPointer<vtkPolyData>::New();
    solidPoly->SetPoints(solidPts);
    solidPoly->SetLines(solidLines);
    pair.solidMapper->SetInputData(solidPoly);
    pair.solidMapper->Modified();
    pair.hasSolidGeometry = (solidLines->GetNumberOfCells() > 0);

    auto consPoly = vtkSmartPointer<vtkPolyData>::New();
    consPoly->SetPoints(consPts);
    consPoly->SetLines(consLines);
    pair.constructionMapper->SetInputData(consPoly);
    pair.constructionMapper->Modified();
    pair.hasConstructionGeometry = (consLines->GetNumberOfCells() > 0);
#else
    Q_UNUSED(sketch);
    Q_UNUSED(pair);
#endif
}

void DocumentSketchesOverlay::applySketchStyle(int sketchId, SketchActorPair& pair, bool darkBg)
{
    const VisibilityMode mode = sketchVisibilityMode(sketchId);
    const bool selectedPreview = (sketchId == m_selectedSketchId && mode == VisibilityMode::Auto);
    const bool show = m_visible && (sketchId != m_editingSketchId) && (isSketchVisible(sketchId) || selectedPreview);
    const bool sel = (sketchId == m_selectedSketchId);
    const bool hov = (!sel && sketchId == m_hoveredSketchId);

    const double solidCol[3] = {
        sel ? 0.00 : (hov ? 1.00 : (darkBg ? 0.22 : 0.04)),
        sel ? 0.72 : (hov ? 0.55 : (darkBg ? 0.74 : 0.40)),
        sel ? 1.00 : (hov ? 0.00 : (darkBg ? 0.97 : 0.72))
    };
    const double consCol[3] = {
        sel ? 0.00 : (hov ? 1.00 : (darkBg ? 0.96 : 0.82)),
        sel ? 0.72 : (hov ? 0.55 : (darkBg ? 0.62 : 0.48)),
        sel ? 1.00 : (hov ? 0.00 : 0.04)
    };

    if (pair.solidActor) {
        if (vtkProperty* p = pair.solidActor->GetProperty()) {
            p->SetColor(solidCol[0], solidCol[1], solidCol[2]);
            p->SetLineWidth(sel ? 3.6f : (hov ? 3.1f : 2.2f));
        }
        pair.solidActor->SetVisibility((show && pair.hasSolidGeometry) ? 1 : 0);
    }
    if (pair.constructionActor) {
        if (vtkProperty* p = pair.constructionActor->GetProperty()) {
            p->SetColor(consCol[0], consCol[1], consCol[2]);
            p->SetLineWidth(sel ? 2.4f : (hov ? 2.1f : 1.6f));
        }
        pair.constructionActor->SetVisibility((show && pair.hasConstructionGeometry) ? 1 : 0);
    }
}

int DocumentSketchesOverlay::findSketchAtScreenPos(int screenX, int screenY, double tolerancePx) const
{
#ifdef TUBECAD_NEW_MODEL
    vtkRenderer* ren = m_renderer.Get();
    if (!m_visible || !ren || !m_document || !ren->GetActiveCamera()) return -1;

    vtkCamera* cam = ren->GetActiveCamera();
    double camPos[3] = {0.0, 0.0, 0.0}, camDir[3] = {0.0, 0.0, -1.0};
    cam->GetPosition(camPos);
    cam->GetDirectionOfProjection(camDir);

    double bestDist = tolerancePx;
    int bestSketchId = -1;

    auto testPolylineFromActor = [&](int skId, vtkActor* actor) {
        if (!actor || actor->GetVisibility() == 0 || !actor->GetMapper()) return;
        auto* pd = vtkPolyData::SafeDownCast(actor->GetMapper()->GetInput());
        if (!pd || !pd->GetPoints() || !pd->GetLines()) return;
        vtkPoints* pts = pd->GetPoints();
        vtkCellArray* lines = pd->GetLines();
        lines->InitTraversal();
        vtkIdType npts = 0;
        const vtkIdType* ids = nullptr;
        while (lines->GetNextCell(npts, ids)) {
            for (vtkIdType i = 0; i + 1 < npts; ++i) {
                double w1[3] = {0, 0, 0}, w2[3] = {0, 0, 0}, d1[2] = {0, 0}, d2[2] = {0, 0};
                pts->GetPoint(ids[i], w1);
                pts->GetPoint(ids[i + 1], w2);
                if (!projectIfInFrontOfCamera(ren, {w1[0], w1[1], w1[2]}, camPos, camDir, d1) ||
                    !projectIfInFrontOfCamera(ren, {w2[0], w2[1], w2[2]}, camPos, camDir, d2)) {
                    continue;
                }
                const double dist = pointToSegmentDistPx(screenX, screenY, d1, d2);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestSketchId = skId;
                }
            }
        }
    };

    for (auto it = m_actorsBySketchId.cbegin(); it != m_actorsBySketchId.cend(); ++it) {
        if (!isSketchRenderedInViewport(it.key())) continue;
        testPolylineFromActor(it.key(), it->solidActor);
        testPolylineFromActor(it.key(), it->constructionActor);
    }
    return bestSketchId;
#else
    Q_UNUSED(screenX);
    Q_UNUSED(screenY);
    Q_UNUSED(tolerancePx);
    return -1;
#endif
}

void DocumentSketchesOverlay::removePairFromRenderer(SketchActorPair& pair)
{
    if (vtkRenderer* ren = m_renderer.Get()) {
        if (pair.solidActor) ren->RemoveActor(pair.solidActor);
        if (pair.constructionActor) ren->RemoveActor(pair.constructionActor);
    }
    pair.solidActor = nullptr;
    pair.solidMapper = nullptr;
    pair.constructionActor = nullptr;
    pair.constructionMapper = nullptr;
    pair.hasSolidGeometry = false;
    pair.hasConstructionGeometry = false;
}

bool DocumentSketchesOverlay::isDarkBackground() const
{
    double bg[3] = {0.90, 0.92, 0.94};
    if (vtkRenderer* ren = m_renderer.Get()) ren->GetBackground(bg);
    return (0.299 * bg[0] + 0.587 * bg[1] + 0.114 * bg[2]) < 0.42;
}

void DocumentSketchesOverlay::renderIfReady()
{
    if (vtkRenderer* ren = m_renderer.Get(); ren && ren->GetRenderWindow()) {
        ren->GetRenderWindow()->Render();
    }
}
