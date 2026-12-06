// src/app/SectionView3DCapAndGizmo.cpp
#include "SectionView3DCapAndGizmo.h"
#include "SectionCapPipeline.h"
#include "SolidRaycastHelper.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>

#include <GeomAbs_SurfaceType.hxx>

#include <QEvent>
#include <QMouseEvent>

#include <Eigen/Geometry>

#include <vtkActor.h>
#include <vtkArrowSource.h>
#include <vtkMapper.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkPlaneSource.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

constexpr double kPi = 3.14159265358979323846;

Eigen::Vector3d toEig(const TubeCAD::Geometry::Point3& p) { return {p.x(), p.y(), p.z()}; }
Eigen::Vector3d toEig(const TubeCAD::Geometry::Vector3& v) { return {v.x(), v.y(), v.z()}; }

vtkSmartPointer<vtkPolyData> buildArrowGeometry(
    const Eigen::Vector3d& origin, const Eigen::Vector3d& unitDir, double lengthMm)
{
    vtkNew<vtkArrowSource> src;
    src->SetTipResolution(18);
    src->SetShaftResolution(16);
    src->SetTipLength(0.28);
    src->SetTipRadius(0.09);
    src->SetShaftRadius(0.032);
    src->Update();

    const Eigen::Vector3d xAxis = unitDir.normalized();
    const Eigen::Vector3d seed = (std::abs(xAxis.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX();
    const Eigen::Vector3d yAxis = seed.cross(xAxis).normalized();
    const Eigen::Vector3d zAxis = xAxis.cross(yAxis).normalized();

    vtkNew<vtkMatrix4x4> mat;
    mat->Identity();
    for (int r = 0; r < 3; ++r) {
        mat->SetElement(r, 0, xAxis[r] * lengthMm);
        mat->SetElement(r, 1, yAxis[r] * lengthMm);
        mat->SetElement(r, 2, zAxis[r] * lengthMm);
        mat->SetElement(r, 3, origin[r]);
    }
    vtkNew<vtkTransform> tr;
    tr->SetMatrix(mat);
    vtkNew<vtkTransformPolyDataFilter> tf;
    tf->SetTransform(tr);
    tf->SetInputConnection(src->GetOutputPort());
    tf->Update();
    auto out = vtkSmartPointer<vtkPolyData>::New();
    out->DeepCopy(tf->GetOutput());
    return out;
}

} // namespace

SectionView3DCapAndGizmo::SectionView3DCapAndGizmo(VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent), m_vtkWidget(vtkWidget)
{
    if (m_vtkWidget) m_vtkWidget->installEventFilter(this);
}

SectionView3DCapAndGizmo::~SectionView3DCapAndGizmo()
{
    if (m_vtkWidget) m_vtkWidget->removeEventFilter(this);
    clearVisuals();
}

TubeCAD::Geometry::Plane SectionView3DCapAndGizmo::computeOrientedSectionPlane(
    const TubeCAD::Geometry::Plane& basePlane, double offsetMm, double rotXDeg, double rotYDeg, bool flipNormal)
{
    return SectionCapPipeline::computeOrientedSectionPlane(basePlane, offsetMm, rotXDeg, rotYDeg, flipNormal);
}

vtkSmartPointer<vtkPolyData> SectionView3DCapAndGizmo::tessellateClosedBRepShape(
    const TopoDS_Shape& shape, double linearDeflection)
{
    return SectionCapPipeline::tessellateClosedBRepShape(shape, linearDeflection);
}

vtkSmartPointer<vtkPolyData> SectionView3DCapAndGizmo::buildCapForWatertightMesh(
    vtkPolyData* watertightMesh, const Eigen::Vector3d& planeOrigin,
    const Eigen::Vector3d& planeNormal, vtkSmartPointer<vtkPolyData>* outContourLines)
{
    return SectionCapPipeline::buildCapForWatertightMesh(watertightMesh, planeOrigin, planeNormal, outContourLines);
}

vtkSmartPointer<vtkPolyData> SectionView3DCapAndGizmo::buildCombinedSectionCaps(
    const TubeCAD::Model::PartDocument* doc, const std::vector<TopoDS_Shape>& tubeShapes,
    const Eigen::Vector3d& planeOrigin, const Eigen::Vector3d& planeNormal,
    vtkSmartPointer<vtkPolyData>* outCombinedLines)
{
    return SectionCapPipeline::buildCombinedSectionCaps(doc, tubeShapes, planeOrigin, planeNormal, outCombinedLines);
}

void SectionView3DCapAndGizmo::updateVisuals(
    const TubeCAD::Geometry::Plane& sectionPlane,
    bool showCap,
    const TubeCAD::Model::PartDocument* doc,
    const std::vector<TopoDS_Shape>& tubeShapes,
    double currentOffsetMm)
{
    m_active = true;
    m_currentPlane = sectionPlane;
    m_baseOffsetMm = currentOffsetMm;
    m_lastDoc = doc;

    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren) return;

    const Eigen::Vector3d o = toEig(sectionPlane.origin());
    const Eigen::Vector3d n = toEig(sectionPlane.normal()).normalized();
    const Eigen::Vector3d xAx = toEig(sectionPlane.xAxis()).normalized();
    const Eigen::Vector3d yAx = n.cross(xAx).normalized();

    // 1. Translucent Section Guide Plane
    if (!m_guideActor) {
        m_guideActor = vtkSmartPointer<vtkActor>::New();
        m_guideActor->PickableOff();
        if (auto* p = m_guideActor->GetProperty()) {
            p->SetColor(0.05, 0.65, 0.91);
            p->SetOpacity(0.14);
            p->EdgeVisibilityOn();
            p->SetEdgeColor(0.22, 0.74, 0.97);
            p->SetLineWidth(1.4f);
        }
        ren->AddActor(m_guideActor);
    }
    const double halfSz = 120.0;
    const Eigen::Vector3d c0 = o - xAx * halfSz - yAx * halfSz;
    const Eigen::Vector3d p1 = o + xAx * halfSz - yAx * halfSz;
    const Eigen::Vector3d p2 = o - xAx * halfSz + yAx * halfSz;
    vtkNew<vtkPlaneSource> ps;
    ps->SetOrigin(c0.x(), c0.y(), c0.z());
    ps->SetPoint1(p1.x(), p1.y(), p1.z());
    ps->SetPoint2(p2.x(), p2.y(), p2.z());
    ps->Update();
    auto gm = vtkSmartPointer<vtkPolyDataMapper>::New();
    gm->SetInputData(ps->GetOutput());
    m_guideActor->SetMapper(gm);
    m_guideActor->VisibilityOn();

    // 2. Solid Section Cap + Crisp Outline (closed B-Rep & Tubes only — Decision D3)
    if (showCap) {
        vtkSmartPointer<vtkPolyData> linesPd;
        auto capPd = buildCombinedSectionCaps(doc, tubeShapes, o, n, &linesPd);

        if (!m_capActor) {
            m_capActor = vtkSmartPointer<vtkActor>::New();
            m_capActor->PickableOff();
            if (auto* p = m_capActor->GetProperty()) {
                p->SetColor(0.16, 0.62, 0.88);
                p->SetAmbient(0.45);
                p->SetDiffuse(0.55);
                p->SetSpecular(0.12);
                p->LightingOn();
            }
            ren->AddActor(m_capActor);
        }
        auto cm = vtkSmartPointer<vtkPolyDataMapper>::New();
        cm->SetInputData(capPd);
        cm->SetResolveCoincidentTopologyToPolygonOffset();
        cm->SetRelativeCoincidentTopologyPolygonOffsetParameters(-1.0, -1.0);
        m_capActor->SetMapper(cm);
        m_capActor->SetVisibility(capPd && capPd->GetNumberOfPolys() > 0 ? 1 : 0);

        if (!m_outlineActor) {
            m_outlineActor = vtkSmartPointer<vtkActor>::New();
            m_outlineActor->PickableOff();
            if (auto* p = m_outlineActor->GetProperty()) {
                p->SetColor(0.05, 0.90, 0.98);
                p->SetLineWidth(2.2f);
                p->LightingOff();
            }
            ren->AddActor(m_outlineActor);
        }
        auto om = vtkSmartPointer<vtkPolyDataMapper>::New();
        om->SetInputData(linesPd);
        m_outlineActor->SetMapper(om);
        m_outlineActor->SetVisibility(linesPd && linesPd->GetNumberOfLines() > 0 ? 1 : 0);
    } else {
        if (m_capActor) m_capActor->VisibilityOff();
        if (m_outlineActor) m_outlineActor->VisibilityOff();
    }

    // 3. On-Canvas Drag Arrow Gizmo pointing along section normal
    const double arrowLen = 48.0;
    m_arrowTipWorld = o + n * arrowLen;
    if (!m_arrowActor) {
        m_arrowActor = vtkSmartPointer<vtkActor>::New();
        m_arrowActor->PickableOff();
        if (auto* p = m_arrowActor->GetProperty()) {
            p->SetColor(0.98, 0.72, 0.08);
            p->SetAmbient(0.35);
            p->SetDiffuse(0.65);
        }
        ren->AddActor(m_arrowActor);
    }
    auto am = vtkSmartPointer<vtkPolyDataMapper>::New();
    am->SetInputData(buildArrowGeometry(o, n, arrowLen));
    m_arrowActor->SetMapper(am);
    m_arrowActor->VisibilityOn();
}

void SectionView3DCapAndGizmo::clearVisuals()
{
    m_active = false;
    m_draggingOffset = false;
    m_pickFaceMode = false;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    auto drop = [ren](vtkSmartPointer<vtkActor>& act) {
        if (act && ren) ren->RemoveActor(act);
        act = nullptr;
    };
    drop(m_guideActor);
    drop(m_capActor);
    drop(m_outlineActor);
    drop(m_arrowActor);
}

bool SectionView3DCapAndGizmo::isOwnedActor(const vtkActor* actor) const noexcept
{
    if (!actor) return false;
    return actor == m_guideActor.Get() || actor == m_capActor.Get() ||
           actor == m_outlineActor.Get() || actor == m_arrowActor.Get();
}

void SectionView3DCapAndGizmo::setPickFaceMode(bool enabled)
{
    m_pickFaceMode = enabled;
    if (enabled) emit statusMessage(tr("Click any planar B-Rep Face or Datum Plane to align 3D Section View"));
}

bool SectionView3DCapAndGizmo::computeScreenDistToPoint(
    const Eigen::Vector3d& worldPt, const QPoint& widgetPos, double& outPx) const
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return false;
    vtkRenderer* r = m_vtkWidget->getRenderer();
    r->SetWorldPoint(worldPt.x(), worldPt.y(), worldPt.z(), 1.0);
    r->WorldToDisplay();
    double dp[3] = {0, 0, 0};
    r->GetDisplayPoint(dp);
    const double dpr = m_vtkWidget->devicePixelRatioF();
    const double mx = widgetPos.x() * dpr;
    const double my = (m_vtkWidget->height() - widgetPos.y()) * dpr;
    outPx = std::hypot(dp[0] - mx, dp[1] - my);
    return std::isfinite(outPx);
}

bool SectionView3DCapAndGizmo::projectMouseToNormalOffset(const QPoint& widgetPos, double& outParam) const
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return false;
    vtkRenderer* r = m_vtkWidget->getRenderer();
    const double dpr = m_vtkWidget->devicePixelRatioF();
    const double sx = widgetPos.x() * dpr;
    const double sy = (m_vtkWidget->height() - widgetPos.y()) * dpr;
    r->SetDisplayPoint(sx, sy, 0.0); r->DisplayToWorld(); double w0[4]; r->GetWorldPoint(w0);
    r->SetDisplayPoint(sx, sy, 1.0); r->DisplayToWorld(); double w1[4]; r->GetWorldPoint(w1);
    if (std::abs(w0[3]) < 1e-9 || std::abs(w1[3]) < 1e-9) return false;
    const Eigen::Vector3d ro(w0[0] / w0[3], w0[1] / w0[3], w0[2] / w0[3]);
    const Eigen::Vector3d rd = (Eigen::Vector3d(w1[0] / w1[3], w1[1] / w1[3], w1[2] / w1[3]) - ro).normalized();
    const Eigen::Vector3d pO = toEig(m_currentPlane.origin());
    const Eigen::Vector3d pN = toEig(m_currentPlane.normal()).normalized();
    const Eigen::Vector3d w = pO - ro;
    const double b = pN.dot(rd);
    const double denom = 1.0 - b * b;
    if (denom <= 1e-6) return false;
    outParam = (b * rd.dot(w) - pN.dot(w)) / denom;
    return std::isfinite(outParam);
}

bool SectionView3DCapAndGizmo::tryPickPlanarFaceOrDatum(const QPoint& widgetPos, const TubeCAD::Model::PartDocument* doc)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer() || !doc) return false;
    vtkRenderer* r = m_vtkWidget->getRenderer();
    const double dpr = m_vtkWidget->devicePixelRatioF();
    const double sx = widgetPos.x() * dpr;
    const double sy = (m_vtkWidget->height() - widgetPos.y()) * dpr;
    r->SetDisplayPoint(sx, sy, 0.0); r->DisplayToWorld(); double w0[4]; r->GetWorldPoint(w0);
    r->SetDisplayPoint(sx, sy, 1.0); r->DisplayToWorld(); double w1[4]; r->GetWorldPoint(w1);
    if (std::abs(w0[3]) < 1e-9 || std::abs(w1[3]) < 1e-9) return false;
    const Eigen::Vector3d ro(w0[0] / w0[3], w0[1] / w0[3], w0[2] / w0[3]);
    const Eigen::Vector3d rd = (Eigen::Vector3d(w1[0] / w1[3], w1[1] / w1[3], w1[2] / w1[3]) - ro).normalized();

    // 1. Check closest planar B-Rep face across active solid bodies
    BRepFaceRayHit best;
    for (const auto& body : doc->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        const auto* f = doc->feature(body.sourceFeatureId);
        BRepFaceRayHit hit;
        if (raycastSolidBodyDetailed(body.shape, ro, rd, body.bodyId, body.sourceFeatureId, 0,
                                     f ? f->shapeHistory() : nullptr, hit) &&
            hit.surfaceType == GeomAbs_Plane && hit.rayT < best.rayT) {
            best = hit;
        }
    }
    if (best.hit) {
        TubeCAD::Geometry::Point3 fc; TubeCAD::Geometry::Vector3 fn;
        if (TubeCAD::Model::SketchHostSupportOps::extractPlanarFaceCenterAndNormal(best.face, fc, fn)) {
            m_pickFaceMode = false;
            emit customPlanePicked(TubeCAD::Geometry::Plane(fc, fn), QStringLiteral("B-Rep Face #%1").arg(best.faceIndex));
            return true;
        }
    }

    // 2. Fallback: Datum / Reference Plane at screen position
    if (m_planeVis) {
        const int plId = m_planeVis->findPlaneAtScreenPos(int(std::lround(sx)), int(std::lround(sy)));
        if (plId != 0) {
            if (const auto* rp = doc->referencePlane(plId)) {
                m_pickFaceMode = false;
                emit customPlanePicked(rp->plane, rp->name);
                return true;
            }
        }
    }
    return false;
}

bool SectionView3DCapAndGizmo::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !m_active || !event) return false;
    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;
        if (m_pickFaceMode && tryPickPlanarFaceOrDatum(me->position().toPoint(), m_lastDoc)) return true;

        double distTip = 1e9, distMid = 1e9;
        const Eigen::Vector3d midPt = 0.5 * (toEig(m_currentPlane.origin()) + m_arrowTipWorld);
        computeScreenDistToPoint(m_arrowTipWorld, me->position().toPoint(), distTip);
        computeScreenDistToPoint(midPt, me->position().toPoint(), distMid);
        if (std::min(distTip, distMid) <= 22.0) {
            if (projectMouseToNormalOffset(me->position().toPoint(), m_dragStartParam)) {
                m_draggingOffset = true;
                return true;
            }
        }
    } else if (m_draggingOffset && event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        double curP = 0.0;
        if (projectMouseToNormalOffset(me->position().toPoint(), curP)) {
            const double delta = curP - m_dragStartParam;
            const double snapped = std::round((m_baseOffsetMm + delta) * 2.0) * 0.5;
            emit offsetDragged(snapped);
        }
        return true;
    } else if (m_draggingOffset && event->type() == QEvent::MouseButtonRelease) {
        m_draggingOffset = false;
        return true;
    }
    return false;
}

} // namespace TubeCAD::AppShell
