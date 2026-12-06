// src/app/CtrlDragOffsetPlaneController.cpp
#include "CtrlDragOffsetPlaneController.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>
#include <scan/ScanConstructPlaneTool.h>

#include <vtkCoordinate.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QUndoStack>

#include <cmath>

namespace TubeCAD::AppShell {

namespace {

bool screenPosToWorldRay(VTKViewerWidget* vtk, const QPoint& pt, Eigen::Vector3d& outO, Eigen::Vector3d& outD)
{
    if (!vtk || !vtk->getRenderer()) return false;
    vtkRenderer* ren = vtk->getRenderer();
    const double dpr = vtk->devicePixelRatioF();
    const double x = pt.x() * dpr;
    const double y = (vtk->height() - pt.y()) * dpr;
    ren->SetDisplayPoint(x, y, 0.0);
    ren->DisplayToWorld();
    double pNear[4] = {0, 0, 0, 1};
    ren->GetWorldPoint(pNear);
    if (std::abs(pNear[3]) < 1e-12) return false;
    ren->SetDisplayPoint(x, y, 1.0);
    ren->DisplayToWorld();
    double pFar[4] = {0, 0, 0, 1};
    ren->GetWorldPoint(pFar);
    if (std::abs(pFar[3]) < 1e-12) return false;

    outO = {pNear[0] / pNear[3], pNear[1] / pNear[3], pNear[2] / pNear[3]};
    const Eigen::Vector3d farPt(pFar[0] / pFar[3], pFar[1] / pFar[3], pFar[2] / pFar[3]);
    const Eigen::Vector3d d = farPt - outO;
    if (!d.allFinite() || d.norm() <= 1e-9) return false;
    outD = d.normalized();
    return true;
}

} // namespace

CtrlDragOffsetPlaneController::CtrlDragOffsetPlaneController(
    VTKViewerWidget* vtkWidget,
    ReferencePlaneVisualizer* planeVis,
    TubeCAD::Model::PartDocument* partDoc,
    std::shared_ptr<TubeCAD::App::ScanSessionState> scanState,
    QUndoStack* undoStack,
    std::function<bool()> canStartDragCheck,
    QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
    , m_planeVis(planeVis)
    , m_partDoc(partDoc)
    , m_scanState(std::move(scanState))
    , m_undoStack(undoStack)
    , m_canStartDrag(std::move(canStartDragCheck))
{
    if (m_vtkWidget) m_vtkWidget->installEventFilter(this);
}

double CtrlDragOffsetPlaneController::snapOffsetMm(double rawOffsetMm, bool fineShift)
{
    if (!std::isfinite(rawOffsetMm)) return 0.0;
    const double step = fineShift ? 1.0 : 5.0;
    return std::round(rawOffsetMm / step) * step;
}

bool CtrlDragOffsetPlaneController::computeOffsetAlongNormal(const QPoint& screenPos, double& outOffsetMm) const
{
    Eigen::Vector3d rayO, rayD;
    if (!screenPosToWorldRay(m_vtkWidget, screenPos, rayO, rayD)) return false;

    const Eigen::Vector3d pO(m_sourcePlane.origin().x(), m_sourcePlane.origin().y(), m_sourcePlane.origin().z());
    const Eigen::Vector3d pN = Eigen::Vector3d(m_sourcePlane.normal().x(), m_sourcePlane.normal().y(), m_sourcePlane.normal().z()).normalized();

    // Closest point on line L(s) = pO + s * pN to ray R(t) = rayO + t * rayD
    const Eigen::Vector3d w0 = pO - rayO;
    const double b = pN.dot(rayD);
    const double denom = 1.0 - b * b;
    if (denom <= 1e-6) return false;
    const double d = pN.dot(w0);
    const double e = rayD.dot(w0);
    outOffsetMm = (b * e - d) / denom;
    return std::isfinite(outOffsetMm);
}

void CtrlDragOffsetPlaneController::cancelDrag()
{
    m_dragging = false;
    m_sourcePlaneId = 0;
    m_currentOffsetMm = 0.0;
    if (m_planeVis) m_planeVis->clearDraftPlanePreview();
    if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

bool CtrlDragOffsetPlaneController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !event) return false;

    if (m_dragging && event->type() == QEvent::KeyPress) {
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            cancelDrag();
            emit statusMessage(tr("Quick Offset Plane cancelled"));
            return true;
        }
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton || !(me->modifiers() & Qt::ControlModifier)) return false;
        if (m_canStartDrag && !m_canStartDrag()) return false;
        if (!m_planeVis || !m_partDoc || !m_vtkWidget) return false;

        const double dpr = m_vtkWidget->devicePixelRatioF();
        const int sx = static_cast<int>(std::lround(me->position().x() * dpr));
        const int sy = static_cast<int>(std::lround((m_vtkWidget->height() - me->position().y()) * dpr));
        const int plId = m_planeVis->findPlaneAtScreenPos(sx, sy);
        if (plId == 0) return false;
        const auto* rp = m_partDoc->referencePlane(plId);
        if (!rp) return false;

        m_sourcePlaneId = rp->id;
        m_sourcePlaneName = rp->name;
        m_sourcePlane = rp->plane;
        double startT = 0.0;
        if (!computeOffsetAlongNormal(me->position().toPoint(), startT)) return false;
        m_startAnchorT = startT;
        m_currentOffsetMm = 0.0;
        m_dragging = true;
        emit statusMessage(tr("Ctrl+Drag %1 along normal to create Offset Plane (Shift = 1 mm snap)").arg(rp->name));
        return true;
    }

    if (m_dragging && event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        double curT = 0.0;
        if (!computeOffsetAlongNormal(me->position().toPoint(), curT)) return true;
        const bool fineShift = (me->modifiers() & Qt::ShiftModifier) != 0;
        m_currentOffsetMm = snapOffsetMm(curT - m_startAnchorT, fineShift);
        const Eigen::Vector3d o(m_sourcePlane.origin().x(), m_sourcePlane.origin().y(), m_sourcePlane.origin().z());
        const Eigen::Vector3d n = Eigen::Vector3d(m_sourcePlane.normal().x(), m_sourcePlane.normal().y(), m_sourcePlane.normal().z()).normalized();
        const Eigen::Vector3d newO = o + n * m_currentOffsetMm;
        const TubeCAD::Geometry::Plane previewPl(
            TubeCAD::Geometry::Point3(newO.x(), newO.y(), newO.z()),
            m_sourcePlane.normal(), m_sourcePlane.xAxis());
        if (m_planeVis) {
            m_planeVis->setDraftPlanePreview(
                previewPl, QStringLiteral("Offset %1: %2 mm").arg(m_sourcePlaneName).arg(m_currentOffsetMm, 0, 'f', 1));
        }
        if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
        return true;
    }

    if (m_dragging && event->type() == QEvent::MouseButtonRelease) {
        const double finalOffset = m_currentOffsetMm;
        const int srcId = m_sourcePlaneId;
        const QString srcName = m_sourcePlaneName;
        const TubeCAD::Geometry::Plane srcPl = m_sourcePlane;
        cancelDrag();

        if (std::abs(finalOffset) >= 0.5 && m_partDoc && m_scanState && m_undoStack) {
            const Eigen::Vector3d o(srcPl.origin().x(), srcPl.origin().y(), srcPl.origin().z());
            const Eigen::Vector3d n = Eigen::Vector3d(srcPl.normal().x(), srcPl.normal().y(), srcPl.normal().z()).normalized();
            const Eigen::Vector3d newO = o + n * finalOffset;
            const TubeCAD::Geometry::Plane outPl(
                TubeCAD::Geometry::Point3(newO.x(), newO.y(), newO.z()), srcPl.normal(), srcPl.xAxis());

            TubeCAD::Model::DatumRefInput ref;
            ref.kind = TubeCAD::Model::DatumRefKind::ReferencePlane;
            ref.referencePlaneId = srcId;
            ref.plane = srcPl;
            ref.label = srcName;

            const QString newName = TubeCAD::App::nextUniqueDatumPlaneName(
                m_partDoc.data(), QStringLiteral("Offset Plane"));
            auto cmd = TubeCAD::App::makeAddParametricRefPlaneCommand(
                m_scanState, newName, TubeCAD::Model::RefPlaneMode::Offset,
                {ref}, finalOffset, 0.0, false, false, outPl);
            m_undoStack->push(cmd.release());
            emit statusMessage(tr("Created parametric %1 (%2 mm from %3)").arg(newName).arg(finalOffset, 0, 'f', 1).arg(srcName));
        }
        return true;
    }

    return false;
}

} // namespace TubeCAD::AppShell
