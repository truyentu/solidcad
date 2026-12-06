/**
 * @file SolidWorksViewportInteraction.cpp
 * @brief SolidWorks mouse navigation (MMB Orbit, Ctrl+MMB Pan, Shift+MMB Zoom, MMB DblClick Fit, Wheel-to-Cursor),
 *        Orange hover pre-selection, Cyan-Blue click selection, and RMB context menu
 */

#include "SolidWorksViewportInteraction.h"

#include "DatumPointOverlay.h"
#include "ReferencePlaneVisualizer.h"
#include "VTKViewerWidget.h"
#include "core/datum/DatumManager.h"

#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>

#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

void cross3(const double a[3], const double b[3], double out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

bool normalize3(double v[3])
{
    const double len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!std::isfinite(len) || len < 1e-12) return false;
    v[0] /= len; v[1] /= len; v[2] /= len;
    return true;
}

#ifdef TUBECAD_NEW_MODEL
double solidActorRayDepthAt(VTKViewerWidget* vtk, int vx, int vy)
{
    vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
    vtkActor* act = (vtk && vtk->isFeatureShapeVisible()) ? vtk->featureShapeActor() : nullptr;
    if (!ren || !act || act->GetVisibility() == 0) return -1.0;
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005); picker->PickFromListOn(); picker->AddPickList(act);
    if (!picker->Pick(vx, vy, 0, ren) || picker->GetActor() != act) return -1.0;
    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return -1.0;
    double d[3] = {fw[0] / fw[3] - nw[0] / nw[3], fw[1] / fw[3] - nw[1] / nw[3], fw[2] / fw[3] - nw[2] / nw[3]};
    if (!normalize3(d)) return -1.0;
    double pp[3] = {0, 0, 0}; picker->GetPickPosition(pp);
    return (pp[0] - nw[0] / nw[3]) * d[0] + (pp[1] - nw[1] / nw[3]) * d[1] + (pp[2] - nw[2] / nw[3]) * d[2];
}

int pickUnoccludedPlaneAt(VTKViewerWidget* vtk, ReferencePlaneVisualizer* rpv, int vx, int vy)
{
    if (!rpv) return 0;
    const double dpr = vtk ? vtk->devicePixelRatioF() : 1.0;
    const auto plHit = rpv->pickPlaneAtScreenPos(vx, vy, dpr);
    if (plHit.planeId == 0) return 0;
    const double tSolid = solidActorRayDepthAt(vtk, vx, vy);
    return SolidWorksGestureClassifier::isPlaneOccludedBySolid(
               true, plHit.isBorderOrLabel, plHit.rayDepth, tSolid, plHit.planeId < 0) ? 0 : plHit.planeId;
}
#endif

} // namespace

SolidWorksViewportInteraction::SolidWorksViewportInteraction(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    if (m_deps.vtkWidget) {
        m_deps.vtkWidget->setMouseTracking(true);
        m_deps.vtkWidget->installEventFilter(this);
    }
    m_hoverTimer.start();
}

SolidWorksViewportInteraction::~SolidWorksViewportInteraction()
{
    if (m_deps.vtkWidget) m_deps.vtkWidget->removeEventFilter(this);
}

void SolidWorksViewportInteraction::clearAllSelectionAndHover()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.referencePlaneVisualizer) {
        m_deps.referencePlaneVisualizer->setHoveredPlane(0);
        m_deps.referencePlaneVisualizer->clearSelection();
    }
#endif
    if (m_deps.datumPointOverlay) m_deps.datumPointOverlay->clearAllHighlights();
}

bool SolidWorksViewportInteraction::isInViewCubeCorner(const QPoint& qtPos) const
{
    if (!m_deps.vtkWidget) return false;
    if (m_deps.vtkWidget->findChild<QWidget*>(QStringLiteral("SolidWorksViewCubeHost")) != nullptr) return false;
    return qtPos.x() >= (m_deps.vtkWidget->width() - 128) && qtPos.y() >= (m_deps.vtkWidget->height() - 128);
}

bool SolidWorksViewportInteraction::isLegacyPickOrSegmentActive() const
{
    return m_deps.vtkWidget && (m_deps.vtkWidget->isPickingEnabled() ||
           m_deps.vtkWidget->isSnapEnabled() || m_deps.vtkWidget->isSegmentModeEnabled());
}

void SolidWorksViewportInteraction::qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY) const
{
    if (!m_deps.vtkWidget) { vtkX = 0; vtkY = 0; return; }
    const double dpr = m_deps.vtkWidget->devicePixelRatioF();
    vtkX = static_cast<int>(std::lround(qtPos.x() * dpr));
    vtkY = static_cast<int>(std::lround((m_deps.vtkWidget->height() - 1.0 - qtPos.y()) * dpr));
}

bool SolidWorksViewportInteraction::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_deps.vtkWidget || !event) return QObject::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseButtonPress:    return handleMousePress(static_cast<QMouseEvent*>(event));
    case QEvent::MouseMove:           return handleMouseMove(static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonRelease:  return handleMouseRelease(static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonDblClick: return handleMouseDoubleClick(static_cast<QMouseEvent*>(event));
    case QEvent::Wheel:               return handleWheel(static_cast<QWheelEvent*>(event));
    case QEvent::Leave:
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->setHoveredPlane(0);
#endif
        if (m_deps.datumPointOverlay) {
            m_deps.datumPointOverlay->setHoveredPoint(-1);
            m_deps.datumPointOverlay->setHoveredAxis(-1);
        }
        return false;
    default:
        return false;
    }
}

bool SolidWorksViewportInteraction::handleMousePress(QMouseEvent* ev)
{
    if (!ev || !m_deps.vtkWidget) return false;
    const QPoint pos = ev->position().toPoint();
    if (isInViewCubeCorner(pos)) return false;

    // 1. SolidWorks Middle Mouse Button (MMB): Orbit / Ctrl+MMB Pan / Shift+MMB Zoom
    if (ev->button() == Qt::MiddleButton) {
        m_activeNav = SolidWorksGestureClassifier::classifyMiddleButton(ev->modifiers());
        m_lastNavPos = pos;
        m_mmbPressPos = pos;
        return true;
    }

    const bool inSketch = m_deps.isSketchModeActive && m_deps.isSketchModeActive();
    const bool toolBusy = m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive();
    const bool pendingPlane = m_deps.isPendingSketchPlane && m_deps.isPendingSketchPlane();

    // 2. Touchpad fallback: Alt + LMB Drag = Orbit 3D (when not in Sketch)
    if (ev->button() == Qt::LeftButton && !inSketch && ev->modifiers().testFlag(Qt::AltModifier)) {
        m_activeNav = SolidWorksMouseGesture::Orbit3D;
        m_lastNavPos = pos;
        return true;
    }

    // 3. SolidWorks LMB Click-to-Select in 3D Normal Mode (no camera wobble on LMB!)
    if (ev->button() == Qt::LeftButton && !inSketch && !toolBusy && (!isLegacyPickOrSegmentActive() || pendingPlane)) {
        if (pendingPlane) {
            int vx = 0, vy = 0;
            qtToVtkDisplay(pos, vx, vy);
#ifdef TUBECAD_NEW_MODEL
            const int unoccludedPl = pickUnoccludedPlaneAt(m_deps.vtkWidget, m_deps.referencePlaneVisualizer, vx, vy);
            if (unoccludedPl != 0) { emit planePickedForSketch(unoccludedPl); return true; }
            if (m_deps.vtkWidget && m_deps.vtkWidget->pickFaceAtScreenPos(vx, vy).isValid) {
                emit m_deps.vtkWidget->faceClicked(vx, vy);
                return true;
            }
            emit statusHint(tr("Select a Datum Plane (click plane, edge, or label) or flat 3D Solid Face — Esc to cancel"));
            return true;
#else
            return false;
#endif
        }
        m_lmbTracking = true;
        m_lmbPressPos = pos;
        return true;
    }

    // 4. SolidWorks RMB Context Menu tracking in 3D Normal Mode
    if (ev->button() == Qt::RightButton && !inSketch && !toolBusy && !pendingPlane && !isLegacyPickOrSegmentActive()) {
        m_rmbTracking = true;
        m_rmbPressPos = pos;
        return true;
    }

    return false;
}

bool SolidWorksViewportInteraction::handleMouseMove(QMouseEvent* ev)
{
    if (!ev || !m_deps.vtkWidget) return false;
    const QPoint pos = ev->position().toPoint();

    if (m_activeNav != SolidWorksMouseGesture::None) {
        const int dx = pos.x() - m_lastNavPos.x();
        const int dy = pos.y() - m_lastNavPos.y();
        m_lastNavPos = pos;
        if (m_activeNav == SolidWorksMouseGesture::Orbit3D) applyOrbit(dx, dy);
        else if (m_activeNav == SolidWorksMouseGesture::Pan3D) applyPan(dx, dy);
        else if (m_activeNav == SolidWorksMouseGesture::DollyZoom3D) applyDolly(dy);
        return true;
    }

    if (m_lmbTracking && !(ev->buttons() & Qt::LeftButton)) m_lmbTracking = false;
    if (m_rmbTracking && !(ev->buttons() & Qt::RightButton)) m_rmbTracking = false;
    if (m_lmbTracking || m_rmbTracking) {
        return true; // Suppress VTK trackball left/right drag wobble during SolidWorks click
    }

    if (ev->buttons() == Qt::NoButton && m_hoverTimer.elapsed() >= 30) {
        m_hoverTimer.restart();
        handleHoverAt(pos);
    }
    return false;
}

bool SolidWorksViewportInteraction::handleMouseRelease(QMouseEvent* ev)
{
    if (!ev || !m_deps.vtkWidget) return false;
    const QPoint pos = ev->position().toPoint();

    if (m_activeNav != SolidWorksMouseGesture::None &&
        (ev->button() == Qt::MiddleButton || ev->button() == Qt::LeftButton)) {
        m_activeNav = SolidWorksMouseGesture::None;
        if (ev->button() == Qt::MiddleButton) {
            const QPoint dragDelta = pos - m_mmbPressPos;
            if (SolidWorksGestureClassifier::isShortClick(dragDelta.x(), dragDelta.y())) {
                const qint64 maxMs = std::max<qint64>(450, QApplication::doubleClickInterval());
                const QPoint tapDelta = pos - m_mmbLastTapPos;
                if (m_mmbLastTapTimer.isValid() &&
                    SolidWorksGestureClassifier::isDoubleTap(m_mmbLastTapTimer.elapsed(), tapDelta.x(), tapDelta.y(), maxMs)) {
                    m_mmbLastTapTimer.invalidate();
                    m_deps.vtkWidget->resetCamera();
                    emit statusHint(tr("Zoom to Fit (MMB double-click)"));
                } else {
                    m_mmbLastTapPos = pos;
                    m_mmbLastTapTimer.restart();
                }
            } else {
                m_mmbLastTapTimer.invalidate();
            }
        }
        return true;
    }

    if (m_lmbTracking && ev->button() == Qt::LeftButton) {
        m_lmbTracking = false;
        const QPoint delta = pos - m_lmbPressPos;
        if (SolidWorksGestureClassifier::isShortClick(delta.x(), delta.y())) {
            int vx = 0, vy = 0;
            qtToVtkDisplay(pos, vx, vy);
            const int hitPt = m_deps.datumPointOverlay ? m_deps.datumPointOverlay->findPointAtScreenPos(vx, vy) : -1;
            const int hitAxis = (hitPt < 0 && m_deps.datumPointOverlay) ? m_deps.datumPointOverlay->findAxisAtScreenPos(vx, vy) : -1;
            int hitPlane = 0;
#ifdef TUBECAD_NEW_MODEL
            if (hitPt < 0 && hitAxis < 0) {
                hitPlane = pickUnoccludedPlaneAt(m_deps.vtkWidget, m_deps.referencePlaneVisualizer, vx, vy);
            }
#endif
            if (hitPt >= 0) {
#ifdef TUBECAD_NEW_MODEL
                if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
#endif
                if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setSelectedAxis(-1); m_deps.datumPointOverlay->setSelectedPoint(hitPt); }
                emit pointClicked(hitPt);
            } else if (hitAxis >= 0) {
#ifdef TUBECAD_NEW_MODEL
                if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
#endif
                if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setSelectedPoint(-1); m_deps.datumPointOverlay->setSelectedAxis(hitAxis); }
                emit axisClicked(hitAxis);
            } else if (hitPlane != 0) {
                if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setSelectedPoint(-1); m_deps.datumPointOverlay->setSelectedAxis(-1); }
#ifdef TUBECAD_NEW_MODEL
                if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->setSelectedPlane(hitPlane);
#endif
                emit planeClicked(hitPlane);
            } else {
                clearAllSelectionAndHover();
                emit solidBodyClicked(pos, vx, vy);
            }
        }
        return true;
    }

    if (m_rmbTracking && ev->button() == Qt::RightButton) {
        m_rmbTracking = false;
        const QPoint delta = pos - m_rmbPressPos;
        if (SolidWorksGestureClassifier::isShortClick(delta.x(), delta.y())) {
            showContextMenuAt(pos, ev->globalPosition().toPoint());
        }
        return true;
    }

    return false;
}

bool SolidWorksViewportInteraction::handleMouseDoubleClick(QMouseEvent* ev)
{
    if (!ev || !m_deps.vtkWidget) return false;
    const QPoint pos = ev->position().toPoint();
    if (isInViewCubeCorner(pos)) return false;

    // SolidWorks MMB Double-Click = Zoom to Fit (works in BOTH 3D and Sketch!)
    if (ev->button() == Qt::MiddleButton) {
        m_activeNav = SolidWorksMouseGesture::None;
        m_mmbLastTapTimer.invalidate();
        m_deps.vtkWidget->resetCamera();
        emit statusHint(tr("Zoom to Fit (MMB double-click)"));
        return true;
    }

    const bool inSketch = m_deps.isSketchModeActive && m_deps.isSketchModeActive();
    const bool toolBusy = m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive();
    if (ev->button() == Qt::LeftButton && !inSketch && !toolBusy && !isLegacyPickOrSegmentActive()) {
        int vx = 0, vy = 0;
        qtToVtkDisplay(pos, vx, vy);
#ifdef TUBECAD_NEW_MODEL
        const int planeId = pickUnoccludedPlaneAt(m_deps.vtkWidget, m_deps.referencePlaneVisualizer, vx, vy);
        if (planeId != 0) {
            m_lmbTracking = false;
            emit planeDoubleClicked(planeId);
            return true;
        }
#endif
    }
    return false;
}

bool SolidWorksViewportInteraction::handleWheel(QWheelEvent* ev)
{
    if (!ev || !m_deps.vtkWidget) return false;
    const int deltaY = ev->angleDelta().y();
    if (deltaY == 0) return false;
    applyWheelZoomAtCursor(ev->position().toPoint(), deltaY);
    return true;
}

void SolidWorksViewportInteraction::handleHoverAt(const QPoint& qtPos)
{
    const bool inSketch = m_deps.isSketchModeActive && m_deps.isSketchModeActive();
    const bool toolBusy = m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive();
    const bool pendingPlane = m_deps.isPendingSketchPlane && m_deps.isPendingSketchPlane();
    if (inSketch || isInViewCubeCorner(qtPos)) return;

    int vx = 0, vy = 0;
    qtToVtkDisplay(qtPos, vx, vy);

    if (toolBusy && !pendingPlane) {
        int hovPt = -1, hovAx = -1;
        if (m_deps.datumPointOverlay) {
            hovPt = m_deps.datumPointOverlay->findPointAtScreenPos(vx, vy, 18.0);
            hovAx = (hovPt < 0) ? m_deps.datumPointOverlay->findAxisAtScreenPos(vx, vy, 14.0) : -1;
            m_deps.datumPointOverlay->setHoveredPoint(hovPt);
            m_deps.datumPointOverlay->setHoveredAxis(hovAx);
        }
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.referencePlaneVisualizer) {
            const double dpr = m_deps.vtkWidget ? m_deps.vtkWidget->devicePixelRatioF() : 1.0;
            const int hovPl = (hovPt < 0 && hovAx < 0) ? m_deps.referencePlaneVisualizer->findPlaneAtScreenPos(vx, vy, dpr) : 0;
            m_deps.referencePlaneVisualizer->setHoveredPlane(hovPl);
        }
#endif
        return;
    }

    const int hovPt = (!pendingPlane && m_deps.datumPointOverlay) ? m_deps.datumPointOverlay->findPointAtScreenPos(vx, vy) : -1;
    const int hovAx = (!pendingPlane && hovPt < 0 && m_deps.datumPointOverlay) ? m_deps.datumPointOverlay->findAxisAtScreenPos(vx, vy) : -1;
    if (m_deps.datumPointOverlay) {
        m_deps.datumPointOverlay->setHoveredPoint(hovPt);
        m_deps.datumPointOverlay->setHoveredAxis(hovAx);
    }
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.referencePlaneVisualizer) {
        const int hovPlane = (hovPt < 0 && hovAx < 0)
            ? pickUnoccludedPlaneAt(m_deps.vtkWidget, m_deps.referencePlaneVisualizer, vx, vy) : 0;
        m_deps.referencePlaneVisualizer->setHoveredPlane(hovPlane);
    }
#endif
}

void SolidWorksViewportInteraction::showContextMenuAt(const QPoint& qtPos, const QPoint& globalPos)
{
    int vx = 0, vy = 0;
    qtToVtkDisplay(qtPos, vx, vy);

    int targetPlane = 0;
    bool hasDirectPlanarFace = false;
#ifdef TUBECAD_NEW_MODEL
    targetPlane = pickUnoccludedPlaneAt(m_deps.vtkWidget, m_deps.referencePlaneVisualizer, vx, vy);
    if (targetPlane == 0 && m_deps.vtkWidget) {
        const auto fi = m_deps.vtkWidget->pickFaceAtScreenPos(vx, vy);
        hasDirectPlanarFace = fi.isValid && fi.isPlanar;
    }
    if (targetPlane == 0 && !hasDirectPlanarFace && m_deps.referencePlaneVisualizer) {
        targetPlane = m_deps.referencePlaneVisualizer->selectedPlaneId();
    }
#endif
    int targetPt = (targetPlane == 0 && !hasDirectPlanarFace && m_deps.datumPointOverlay)
        ? m_deps.datumPointOverlay->findPointAtScreenPos(vx, vy) : -1;
    if (targetPlane == 0 && !hasDirectPlanarFace && targetPt < 0 && m_deps.datumPointOverlay) {
        targetPt = m_deps.datumPointOverlay->selectedPointId();
    }
    int targetAxis = (targetPlane == 0 && !hasDirectPlanarFace && targetPt < 0 && m_deps.datumPointOverlay)
        ? m_deps.datumPointOverlay->findAxisAtScreenPos(vx, vy) : -1;
    if (targetPlane == 0 && !hasDirectPlanarFace && targetPt < 0 && targetAxis < 0 && m_deps.datumPointOverlay) {
        targetAxis = m_deps.datumPointOverlay->selectedAxisId();
    }

    QMenu menu(m_deps.vtkWidget);
    menu.addAction(tr("Select Other… (Shift+O)"), this, [this, qtPos]() { emit selectOtherRequested(qtPos); });
    menu.addSeparator();
    if (targetPlane != 0) {
        const QString name = m_deps.planeNameProvider ? m_deps.planeNameProvider(targetPlane) : tr("Plane");
        menu.addAction(tr("New Sketch on %1").arg(name), this, [this, targetPlane]() { emit planeDoubleClicked(targetPlane); });
        menu.addAction(tr("Normal To %1").arg(name), this, [this, targetPlane]() { emit normalToPlaneRequested(targetPlane); });
        menu.addAction(tr("Hide / Show %1").arg(name), this, [this, targetPlane]() { emit togglePlaneVisibilityRequested(targetPlane); });
        menu.addSeparator();
    } else if (hasDirectPlanarFace) {
#ifdef TUBECAD_NEW_MODEL
        menu.addAction(tr("New Sketch on Solid Face"), this, [this, vx, vy]() { emit solidFaceSketchRequested(vx, vy); });
        menu.addAction(tr("Normal To Solid Face"), this, [this, vx, vy]() { emit normalToSolidFaceRequested(vx, vy); });
        menu.addSeparator();
#endif
    } else if (targetPt >= 0) {
        menu.addAction(tr("Hide / Show Datum Point"), this, [this, targetPt]() { emit togglePointVisibilityRequested(targetPt); });
        menu.addSeparator();
    } else if (targetAxis >= 0) {
        menu.addAction(tr("Hide / Show Datum Line / Axis"), this, [this, targetAxis]() { emit toggleAxisVisibilityRequested(targetAxis); });
        menu.addSeparator();
    }

    menu.addAction(tr("Zoom to Fit (MMB Double-Click)"), this, [this]() { if (m_deps.vtkWidget) m_deps.vtkWidget->resetCamera(); });
    menu.addAction(tr("Isometric View"), this, [this]() { if (m_deps.vtkWidget) m_deps.vtkWidget->setViewIsometric(); });
    menu.addAction(tr("Front View"), this, [this]() { if (m_deps.vtkWidget) m_deps.vtkWidget->setViewFront(); });
    menu.addAction(tr("Top View"), this, [this]() { if (m_deps.vtkWidget) m_deps.vtkWidget->setViewTop(); });
    menu.addAction(tr("Right View"), this, [this]() { if (m_deps.vtkWidget) m_deps.vtkWidget->setViewRight(); });
    menu.addSeparator();
    menu.addAction(tr("Clear Selection"), this, [this]() { clearAllSelectionAndHover(); emit emptySpaceClicked(); });

    menu.exec(globalPos);
}

void SolidWorksViewportInteraction::applyOrbit(int dx, int dy)
{
    vtkRenderer* ren = m_deps.vtkWidget ? m_deps.vtkWidget->getRenderer() : nullptr;
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam) return;
    cam->Azimuth(-static_cast<double>(dx) * 0.45);
    cam->Elevation(static_cast<double>(dy) * 0.45);
    cam->OrthogonalizeViewUp();
    ren->ResetCameraClippingRange();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void SolidWorksViewportInteraction::applyPan(int dx, int dy)
{
    vtkRenderer* ren = m_deps.vtkWidget ? m_deps.vtkWidget->getRenderer() : nullptr;
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam || !m_deps.vtkWidget || m_deps.vtkWidget->height() <= 0) return;

    double pos[3], fp[3], up[3], dop[3], right[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up); cam->GetDirectionOfProjection(dop);
    cross3(dop, up, right);
    if (!normalize3(right) || !normalize3(up)) return;

    const double h = static_cast<double>(m_deps.vtkWidget->height());
    const double worldHeight = cam->GetParallelProjection()
        ? (2.0 * cam->GetParallelScale())
        : (2.0 * cam->GetDistance() * std::tan(cam->GetViewAngle() * 0.5 * kPi / 180.0));
    const double scale = worldHeight / std::max(1.0, h);
    for (int i = 0; i < 3; ++i) {
        const double shift = (-dx * right[i] + dy * up[i]) * scale;
        pos[i] += shift; fp[i] += shift;
    }
    cam->SetPosition(pos); cam->SetFocalPoint(fp);
    ren->ResetCameraClippingRange();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void SolidWorksViewportInteraction::applyDolly(int dy)
{
    vtkRenderer* ren = m_deps.vtkWidget ? m_deps.vtkWidget->getRenderer() : nullptr;
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam) return;
    const double factor = std::clamp(std::pow(1.012, -static_cast<double>(dy)), 0.25, 4.0);
    if (cam->GetParallelProjection()) cam->SetParallelScale(cam->GetParallelScale() / factor);
    else cam->Dolly(factor);
    ren->ResetCameraClippingRange();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void SolidWorksViewportInteraction::applyWheelZoomAtCursor(const QPoint& qtPos, int angleDeltaY)
{
    vtkRenderer* ren = m_deps.vtkWidget ? m_deps.vtkWidget->getRenderer() : nullptr;
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam || !m_deps.vtkWidget || m_deps.vtkWidget->width() <= 0 || m_deps.vtkWidget->height() <= 0) return;

    const double factor = std::clamp(std::pow(1.18, static_cast<double>(angleDeltaY) / 120.0), 0.25, 4.0);
    double pos[3], fp[3], up[3], dop[3], right[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up); cam->GetDirectionOfProjection(dop);
    cross3(dop, up, right);
    if (normalize3(right) && normalize3(up)) {
        const double w = static_cast<double>(m_deps.vtkWidget->width()), h = static_cast<double>(m_deps.vtkWidget->height());
        const double nx = (static_cast<double>(qtPos.x()) / w) - 0.5, ny = 0.5 - (static_cast<double>(qtPos.y()) / h);
        const double worldH = cam->GetParallelProjection()
            ? (2.0 * cam->GetParallelScale())
            : (2.0 * cam->GetDistance() * std::tan(cam->GetViewAngle() * 0.5 * kPi / 180.0));
        const double worldW = worldH * (w / std::max(1.0, h)), k = 1.0 - (1.0 / factor);
        for (int i = 0; i < 3; ++i) {
            const double shift = (nx * worldW * right[i] + ny * worldH * up[i]) * k;
            pos[i] += shift; fp[i] += shift;
        }
        cam->SetPosition(pos); cam->SetFocalPoint(fp);
    }
    if (cam->GetParallelProjection()) cam->SetParallelScale(cam->GetParallelScale() / factor);
    else cam->Dolly(factor);
    ren->ResetCameraClippingRange();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}
