/**
 * @file SketchSlotPolyWorkbenchBridge.cpp
 * @brief Live VTK 2D canvas click/hover event filter + 2-way FloatingCommandCard sync for Slot & Polygon
 */

#include "SketchSlotPolyWorkbenchBridge.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "SketchSlotPolyCanvasDriver.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sketch/SketchToolState.h>

#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QUndoStack>

#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

class SlotPolyViewportEventBridge : public QObject
{
public:
    QPointer<VTKViewerWidget> vtk;
    QPointer<FusionShellController> shell;
    QPointer<SketchSessionController> session;
    QPointer<SketchFabController> fab;
    QPointer<QUndoStack> undo;
    SketchSlotPolyCanvasDriver* driver = nullptr;
    std::function<void(const QString&)> statusCb;

    explicit SlotPolyViewportEventBridge(QObject* parent) : QObject(parent) {}

    bool sketch2DToQtPos(const Eigen::Vector2d& pt2D, QPoint& outQt) const
    {
        auto* sk = session ? session->currentSketch() : nullptr;
        vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
        if (!sk || !ren || vtk->height() <= 0 || !pt2D.allFinite()) return false;
        const auto w = sk->plane().toWorld3D(pt2D.x(), pt2D.y());
        ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
        ren->WorldToDisplay();
        double dp[3] = {0.0, 0.0, 0.0};
        ren->GetDisplayPoint(dp);
        const double dpr = std::max(0.5, vtk->devicePixelRatioF());
        outQt = QPoint(
            static_cast<int>(std::lround(dp[0] / dpr)),
            vtk->height() - static_cast<int>(std::lround(dp[1] / dpr)));
        return vtk->rect().adjusted(-80, -80, 80, 80).contains(outQt);
    }

    bool qtPosToSnappedSketch2D(const QPoint& qtPos, Eigen::Vector2d& out2D) const
    {
        auto* sk = session ? session->currentSketch() : nullptr;
        vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
        if (!sk || !ren || vtk->height() <= 0) return false;

        // 1. Snap to Origin (0,0) or existing SketchPoint within 10 px
        QPoint origPx;
        double bestDistPx = 10.0;
        bool snapped = false;
        if (sketch2DToQtPos(Eigen::Vector2d(0.0, 0.0), origPx)) {
            const double d = std::hypot(qtPos.x() - origPx.x(), qtPos.y() - origPx.y());
            if (d <= bestDistPx) {
                bestDistPx = d;
                out2D = Eigen::Vector2d(0.0, 0.0);
                snapped = true;
            }
        }
        for (const auto* sp : sk->points()) {
            if (!sp) continue;
            QPoint spPx;
            const Eigen::Vector2d cand(sp->x(), sp->y());
            if (sketch2DToQtPos(cand, spPx)) {
                const double d = std::hypot(qtPos.x() - spPx.x(), qtPos.y() - spPx.y());
                if (d <= bestDistPx) {
                    bestDistPx = d;
                    out2D = cand;
                    snapped = true;
                }
            }
        }
        if (snapped) return true;

        // 2. Ray-plane intersection onto active Sketch plane
        const double dpr = std::max(0.5, vtk->devicePixelRatioF());
        const double vx = qtPos.x() * dpr;
        const double vy = (vtk->height() - qtPos.y()) * dpr;
        ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
        ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
        if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
        const Eigen::Vector3d rayO(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
        const Eigen::Vector3d rayD = (Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - rayO);
        if (!rayD.allFinite() || rayD.norm() <= 1e-9) return false;
        const Eigen::Vector3d unitD = rayD.normalized();

        const auto& pl = sk->plane();
        const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
        const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
        const double denom = unitD.dot(pn);
        if (std::abs(denom) <= 1e-6) return false;
        const double t = (po - rayO).dot(pn) / denom;
        const Eigen::Vector3d wp = rayO + unitD * t;
        const auto [u, v] = pl.toLocal2D(TubeCAD::Geometry::Point3(wp.x(), wp.y(), wp.z()));
        out2D = Eigen::Vector2d(u, v);
        return out2D.allFinite();
    }

    void syncCardFromDriver() const
    {
        if (!driver || !fab || !fab->coordinator() || !shell) return;
        auto* card = shell->floatingCommandCard();
        auto* coord = fab->coordinator();
        if (!card || !card->isVisible()) return;

        if (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Slot) {
            const auto m = driver->currentSlotMetrics();
            coord->handlePropertyChanged(QStringLiteral("cx"), m.cx);
            coord->handlePropertyChanged(QStringLiteral("cy"), m.cy);
            if (driver->stepIndex() >= 1) {
                coord->handlePropertyChanged(QStringLiteral("length"), m.length);
                coord->handlePropertyChanged(QStringLiteral("angle"), m.angleDeg);
            }
            if (driver->stepIndex() >= 2) {
                coord->handlePropertyChanged(QStringLiteral("width"), m.width);
            }
            card->syncPropertyValue(QStringLiteral("cx"), m.cx);
            card->syncPropertyValue(QStringLiteral("cy"), m.cy);
            if (driver->stepIndex() >= 1) {
                card->syncPropertyValue(QStringLiteral("length"), m.length);
                card->syncPropertyValue(QStringLiteral("angle"), m.angleDeg);
            }
            if (driver->stepIndex() >= 2) {
                card->syncPropertyValue(QStringLiteral("width"), m.width);
            }
        } else if (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Polygon) {
            const auto m = driver->currentPolygonMetrics();
            coord->handlePropertyChanged(QStringLiteral("cx"), m.cx);
            coord->handlePropertyChanged(QStringLiteral("cy"), m.cy);
            if (driver->stepIndex() >= 1) {
                coord->handlePropertyChanged(QStringLiteral("diameter"), m.diameter);
                coord->handlePropertyChanged(QStringLiteral("rot"), m.rotDeg);
            }
            card->syncPropertyValue(QStringLiteral("cx"), m.cx);
            card->syncPropertyValue(QStringLiteral("cy"), m.cy);
            if (driver->stepIndex() >= 1) {
                card->syncPropertyValue(QStringLiteral("diameter"), m.diameter);
                card->syncPropertyValue(QStringLiteral("rot"), m.rotDeg);
            }
        }
    }

    bool eventFilter(QObject* watched, QEvent* e) override
    {
        if (!driver || !driver->isActive() || watched != vtk || !e) return false;
        auto* sk = session ? session->currentSketch() : nullptr;
        if (!sk) return false;

        if (e->type() == QEvent::KeyPress || e->type() == QEvent::ShortcutOverride) {
            auto* ke = static_cast<QKeyEvent*>(e);
            if (ke->key() == Qt::Key_Escape && driver->stepIndex() > 0) {
                if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; }
                driver->cancelCurrentSequence();
                if (statusCb) statusCb(QStringLiteral("Cancelled current shape click sequence — click canvas to start again"));
                return true;
            }
        }

        if (e->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->buttons() != Qt::NoButton) return false;
            Eigen::Vector2d pt2D;
            if (qtPosToSnappedSketch2D(me->position().toPoint(), pt2D)) {
                driver->updateHoverPoint(pt2D);
                driver->refreshScreenOverlay([this](const Eigen::Vector2d& p, QPoint& sp) { return sketch2DToQtPos(p, sp); });
                if (driver->stepIndex() > 0) syncCardFromDriver();
            }
            return false;
        }

        if (e->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->button() == Qt::RightButton && driver->stepIndex() > 0) {
                driver->cancelCurrentSequence();
                return true;
            }
            if (me->button() != Qt::LeftButton) return false;

            Eigen::Vector2d pt2D;
            if (!qtPosToSnappedSketch2D(me->position().toPoint(), pt2D)) return false;

            const bool isFinalStep =
                (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Slot && driver->stepIndex() == 2) ||
                (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Polygon && driver->stepIndex() == 1);

            TubeCAD::App::SketchSnapshot before;
            if (isFinalStep) before = TubeCAD::App::captureSketchSnapshot(*sk);

            const bool committed = driver->handleCanvasClick(*sk, pt2D);
            driver->refreshScreenOverlay([this](const Eigen::Vector2d& p, QPoint& sp) { return sketch2DToQtPos(p, sp); });
            syncCardFromDriver();

            if (committed) {
                if (undo && fab && fab->sketchToolState()) {
                    TubeCAD::App::SketchSnapshot after = TubeCAD::App::captureSketchSnapshot(*sk);
                    const QString lbl = (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Slot)
                        ? QStringLiteral("Sketch Slot")
                        : QStringLiteral("Sketch %1-gon").arg(driver->polygonSides());
                    undo->push(new TubeCAD::App::SketchEntitiesUndoCommand(
                        fab->sketchToolState(), sk->id(), std::move(before), std::move(after), lbl, true));
                } else if (fab) {
                    fab->refreshSketchOverlay(true);
                }
                if (statusCb) {
                    statusCb(driver->mode() == SketchSlotPolyCanvasDriver::Mode::Slot
                        ? QStringLiteral("Slot created — click 1st arc center for another Slot, or press Esc")
                        : QStringLiteral("%1-sided Polygon created — click center for another Polygon, or press Esc").arg(driver->polygonSides()));
                }
            } else if (statusCb) {
                if (driver->mode() == SketchSlotPolyCanvasDriver::Mode::Slot) {
                    statusCb(driver->stepIndex() == 1
                        ? QStringLiteral("Slot (Step 2/3): click 2nd arc center point")
                        : QStringLiteral("Slot (Step 3/3): move mouse to set slot width and click to finish"));
                } else {
                    statusCb(QStringLiteral("Polygon (Step 2/2): move mouse to set %1 radius & rotation, then click")
                        .arg(driver->isPolygonInscribed() ? QStringLiteral("Inscribed") : QStringLiteral("Circumscribed")));
                }
            }
            return true;
        }
        return false;
    }
};

} // namespace

void installSlotPolyWorkbenchBridge(
    VTKViewerWidget* vtkWidget,
    FusionShellController* fusionShell,
    SketchSessionController* sketchSession,
    SketchFabController* sketchFab,
    QUndoStack* undoStack,
    std::function<void(const QString&)> statusCb,
    QObject* ownerParent)
{
    if (!vtkWidget || !sketchFab) return;

    auto* driver = new SketchSlotPolyCanvasDriver(ownerParent);
    driver->attachPreviewViewport(vtkWidget);

    auto* bridge = new SlotPolyViewportEventBridge(ownerParent);
    bridge->vtk = vtkWidget;
    bridge->shell = fusionShell;
    bridge->session = sketchSession;
    bridge->fab = sketchFab;
    bridge->undo = undoStack;
    bridge->driver = driver;
    bridge->statusCb = std::move(statusCb);
    vtkWidget->installEventFilter(bridge);

    if (sketchFab->coordinator()) {
        QObject::connect(sketchFab->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                         driver, [driver, bridge](const QString& cmd) {
            if (cmd == QLatin1String("sketch.slot")) {
                driver->beginTool(SketchSlotPolyCanvasDriver::Mode::Slot);
                if (bridge->statusCb) bridge->statusCb(QStringLiteral("Slot (Step 1/3): click 1st arc center on canvas (or enter values in card)"));
            } else if (cmd == QLatin1String("sketch.polygon")) {
                driver->beginTool(SketchSlotPolyCanvasDriver::Mode::Polygon);
                if (bridge->statusCb) bridge->statusCb(QStringLiteral("Polygon (Step 1/2): click polygon center on canvas (or enter values in card)"));
            } else {
                driver->reset();
            }
        });
    }
    if (sketchSession) {
        QObject::connect(sketchSession, &SketchSessionController::sketchModeExited,
                         driver, &SketchSlotPolyCanvasDriver::reset);
    }
    if (fusionShell && fusionShell->floatingCommandCard()) {
        QObject::connect(fusionShell->floatingCommandCard(), &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                         driver, [driver](const QString& key, const QVariant& val) {
            if (driver->mode() != SketchSlotPolyCanvasDriver::Mode::Polygon) return;
            if (key == QLatin1String("sides")) {
                bool ok = false;
                const int n = static_cast<int>(std::llround(val.toDouble(&ok)));
                if (ok && n >= 3 && n <= 40) driver->setPolygonConfig(n, driver->isPolygonInscribed());
            } else if (key == QLatin1String("circleMode")) {
                const bool ins = (val.typeId() == QMetaType::Int)
                    ? (val.toInt() == 0)
                    : val.toString().contains(QLatin1String("Inscribed"), Qt::CaseInsensitive);
                driver->setPolygonConfig(driver->polygonSides(), ins);
            }
        });
    }
}

} // namespace TubeCAD::AppShell
