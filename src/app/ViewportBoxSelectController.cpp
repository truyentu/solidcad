// src/app/ViewportBoxSelectController.cpp
// 2-direction Window (L->R Blue Solid) vs Crossing (R->L Green Dashed) Box Selection for 2D Sketch & 3D Part.
#include "ViewportBoxSelectController.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "SketchRelationBadgeOverlay.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#ifdef TUBECAD_HAS_FUSION_SHELL
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#endif

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <vtkCellPicker.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

TubeCAD::Viewer::BoxModifierMode modifiersToBoxMode(Qt::KeyboardModifiers mods)
{
    if (mods & Qt::ShiftModifier) return TubeCAD::Viewer::BoxModifierMode::UnionShift;
    if (mods & Qt::ControlModifier) return TubeCAD::Viewer::BoxModifierMode::ToggleCtrl;
    return TubeCAD::Viewer::BoxModifierMode::Replace;
}

double wrap2Pi(double a)
{
    double r = std::fmod(a, kTwoPi);
    return (r < 0.0) ? (r + kTwoPi) : r;
}

double ccwDelta(double a0, double a1)
{
    double d = wrap2Pi(a1) - wrap2Pi(a0);
    if (d <= 1e-12) d += kTwoPi;
    return d;
}

} // namespace

class ViewportBoxSelectController::RubberbandOverlay final : public QWidget
{
public:
    explicit RubberbandOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("ViewportBoxSelectOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    QRect boxRect;
    TubeCAD::Viewer::BoxSelectMode mode = TubeCAD::Viewer::BoxSelectMode::WindowContained;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (boxRect.width() < 2 && boxRect.height() < 2) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);
        const bool isWindow = (mode == TubeCAD::Viewer::BoxSelectMode::WindowContained);
        const QColor border = isWindow ? QColor(37, 99, 235, 235) : QColor(22, 163, 74, 235);
        const QColor fill = isWindow ? QColor(37, 99, 235, 38) : QColor(22, 163, 74, 38);
        QPen pen(border, 1.5, isWindow ? Qt::SolidLine : Qt::DashLine);
        if (!isWindow) pen.setDashPattern({5.0, 4.0});
        p.setPen(pen);
        p.setBrush(fill);
        p.drawRect(boxRect.normalized());
    }
};

class ViewportBoxSelectController::SketchMiniActionBar final : public QFrame
{
public:
    explicit SketchMiniActionBar(QWidget* parent) : QFrame(parent)
    {
        setObjectName(QStringLiteral("SketchBoxMiniActionBar"));
        auto* lay = new QHBoxLayout(this);
        lay->setContentsMargins(6, 4, 6, 4);
        lay->setSpacing(4);

        auto addBtn = [&](const QString& text, const QString& tip) {
            auto* b = new QToolButton(this);
            b->setText(text);
            b->setToolTip(tip);
            b->setAutoRaise(true);
            b->setCursor(Qt::PointingHandCursor);
            lay->addWidget(b);
            return b;
        };
        constrBtn  = addBtn(QStringLiteral("Constr"),  QStringLiteral("Toggle Construction geometry"));
        mirrorBtn  = addBtn(QStringLiteral("Mirror"),  QStringLiteral("Mirror selected entities"));
        patternBtn = addBtn(QStringLiteral("Pattern"), QStringLiteral("Pattern selected entities"));
        deleteBtn  = addBtn(QStringLiteral("Delete"),  QStringLiteral("Delete selected entities (Del)"));
        applyTheme(false);
        hide();
    }

    void applyTheme(bool dark)
    {
        setStyleSheet(dark
            ? QStringLiteral(
                "QFrame#SketchBoxMiniActionBar{background:rgba(15,23,42,238);border:1px solid #334155;border-radius:7px;}"
                "QToolButton{color:#F1F5F9;font-size:11px;font-weight:600;padding:3px 7px;border-radius:4px;}"
                "QToolButton:hover{background:#1E293B;color:#38BDF8;}")
            : QStringLiteral(
                "QFrame#SketchBoxMiniActionBar{background:rgba(255,255,255,244);border:1px solid #CBD5E1;border-radius:7px;}"
                "QToolButton{color:#0F172A;font-size:11px;font-weight:600;padding:3px 7px;border-radius:4px;}"
                "QToolButton:hover{background:#EFF6FF;color:#1D4ED8;}"));
    }

    QToolButton* constrBtn = nullptr;
    QToolButton* mirrorBtn = nullptr;
    QToolButton* patternBtn = nullptr;
    QToolButton* deleteBtn = nullptr;
};

ViewportBoxSelectController::ViewportBoxSelectController(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    if (m_deps.vtkWidget) {
        m_deps.vtkWidget->installEventFilter(this);
        m_overlay = new RubberbandOverlay(m_deps.vtkWidget);
        m_miniBar = new SketchMiniActionBar(m_deps.vtkWidget);

        connect(m_miniBar->constrBtn, &QToolButton::clicked, this, [this]() {
            dismissMiniBar();
            if (m_deps.sketchFab) m_deps.sketchFab->toggleSelectedConstruction();
        });
        connect(m_miniBar->mirrorBtn, &QToolButton::clicked, this, [this]() {
            dismissMiniBar();
            if (m_deps.sketchFab) m_deps.sketchFab->activateTool(QStringLiteral("sketch.mirror_2d"));
        });
        connect(m_miniBar->patternBtn, &QToolButton::clicked, this, [this]() {
            dismissMiniBar();
            if (m_deps.sketchFab) m_deps.sketchFab->activateTool(QStringLiteral("sketch.pattern_2d"));
        });
        connect(m_miniBar->deleteBtn, &QToolButton::clicked, this, [this]() {
            dismissMiniBar();
            if (m_deps.sketchStyle) m_deps.sketchStyle->deleteSelectedSketchItems();
        });
    }

    if (m_deps.sketchSession) {
        connect(m_deps.sketchSession, &SketchSessionController::sketchModeExited, this, [this]() {
            cancelDrag();
            dismissMiniBar();
        });
    }
    if (m_deps.sketchStyle) {
        connect(m_deps.sketchStyle, &SketchInteractorStyle::toolChanged, this, [this](SketchTool) {
            cancelDrag();
            dismissMiniBar();
        });
    }
}

ViewportBoxSelectController::~ViewportBoxSelectController() = default;

void ViewportBoxSelectController::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_miniBar) m_miniBar->applyTheme(dark);
}

void ViewportBoxSelectController::cancelDrag()
{
    m_armed = false;
    m_dragging = false;
    if (m_overlay) m_overlay->hide();
}

void ViewportBoxSelectController::dismissMiniBar()
{
    if (m_miniBar) m_miniBar->hide();
}

bool ViewportBoxSelectController::isInSketchMode() const
{
    return m_deps.sketchSession && m_deps.sketchSession->currentSketch() != nullptr;
}

bool ViewportBoxSelectController::canArmSketchBox(const QPoint& qtPos) const
{
    if (!isInSketchMode() || !m_deps.vtkWidget || !m_deps.sketchStyle || !m_deps.sketchVisualizer) return false;
    if (m_deps.sketchStyle->GetTool() != SketchTool::None) return false;
    if (m_deps.sketchFab && m_deps.sketchFab->hasActiveTool()) return false;
    if (m_deps.sketchFast && m_deps.sketchFast->hasCustomTool()) return false;
    if (m_deps.badgeOverlay && m_deps.badgeOverlay->hitTestConstraintAt(qtPos) >= 0) return false;

    const double dpr = std::max(0.5, m_deps.vtkWidget->devicePixelRatioF());
    const int vx = static_cast<int>(std::lround(qtPos.x() * dpr));
    const int vy = static_cast<int>(std::lround((m_deps.vtkWidget->height() - qtPos.y()) * dpr));
    const double tol = std::max(10.0, m_deps.sketchStyle->GetPointSnapTolerance());
    if (m_deps.sketchVisualizer->findDimensionAtScreenPos(vx, vy) >= 0) return false;
    if (m_deps.sketchVisualizer->findPointAtScreenPos(vx, vy, tol) >= 0) return false;
    if (m_deps.sketchVisualizer->findEntityAtScreenPos(vx, vy, tol) >= 0) return false;
    return true;
}

bool ViewportBoxSelectController::canArm3DBox(const QPoint& qtPos) const
{
    if (isInSketchMode() || !m_deps.vtkWidget) return false;
    if (m_deps.sketchSession && m_deps.sketchSession->isPendingPlaneSelection()) return false;
    if (m_deps.solidTools && m_deps.solidTools->hasActiveTool()) return false;
    if (m_deps.vtkWidget->isPickingEnabled() || m_deps.vtkWidget->isSnapEnabled() ||
        m_deps.vtkWidget->isSegmentModeEnabled()) return false;
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell) {
        if (auto* card = m_deps.fusionShell->floatingCommandCard(); card && card->isVisible()) return false;
    }
#endif
    // Only arm 3D box select when press is on empty background (preserves face/body/plane single-click!)
    vtkRenderer* ren = m_deps.vtkWidget->getRenderer();
    vtkActor* act = m_deps.vtkWidget->isFeatureShapeVisible() ? m_deps.vtkWidget->featureShapeActor() : nullptr;
    if (ren && act && act->GetVisibility() != 0) {
        const double dpr = std::max(0.5, m_deps.vtkWidget->devicePixelRatioF());
        const double vx = qtPos.x() * dpr;
        const double vy = (m_deps.vtkWidget->height() - 1.0 - qtPos.y()) * dpr;
        auto picker = vtkSmartPointer<vtkCellPicker>::New();
        picker->SetTolerance(0.005);
        picker->PickFromListOn();
        picker->AddPickList(act);
        if (picker->Pick(vx, vy, 0.0, ren) && picker->GetActor() == act) return false;
    }
    return true;
}

bool ViewportBoxSelectController::projectWorldToQt(double wx, double wy, double wz,
                                                   TubeCAD::Viewer::ScreenPt& outPt) const
{
    vtkRenderer* ren = m_deps.vtkWidget ? m_deps.vtkWidget->getRenderer() : nullptr;
    if (!ren || !m_deps.vtkWidget || m_deps.vtkWidget->height() <= 0) return false;
    ren->SetWorldPoint(wx, wy, wz, 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_deps.vtkWidget->devicePixelRatioF());
    outPt = {dp[0] / dpr, static_cast<double>(m_deps.vtkWidget->height()) - dp[1] / dpr};
    return std::isfinite(outPt.x) && std::isfinite(outPt.y);
}

std::set<int> ViewportBoxSelectController::querySketchHits(const TubeCAD::Viewer::ScreenRect& rect,
                                                           TubeCAD::Viewer::BoxSelectMode mode) const
{
    std::set<int> hits;
    auto* sk = m_deps.sketchSession ? m_deps.sketchSession->currentSketch() : nullptr;
    if (!sk) return hits;

    auto project2D = [&](double u, double v, TubeCAD::Viewer::ScreenPt& pt) {
        const auto wp = sk->plane().toWorld3D(u, v);
        return projectWorldToQt(wp.x(), wp.y(), wp.z(), pt);
    };

    for (const auto* ent : sk->entities()) {
        if (!ent) continue;
        using T = TubeCAD::Model::SketchEntityType;
        if (ent->type() == T::Line) {
            const auto* ln = static_cast<const TubeCAD::Model::SketchLine*>(ent);
            if (!ln->startPoint() || !ln->endPoint()) continue;
            TubeCAD::Viewer::ScreenPt a, b;
            if (project2D(ln->startPoint()->x(), ln->startPoint()->y(), a) &&
                project2D(ln->endPoint()->x(), ln->endPoint()->y(), b) &&
                TubeCAD::Viewer::BoxSelectionMath::segmentMatchesBox(a, b, rect, mode)) {
                hits.insert(ln->id());
            }
        } else if (ent->type() == T::Circle) {
            const auto* cir = static_cast<const TubeCAD::Model::SketchCircle*>(ent);
            if (!cir->center() || cir->radius() <= 1e-6) continue;
            std::vector<TubeCAD::Viewer::ScreenPt> poly;
            poly.reserve(32);
            for (int i = 0; i < 32; ++i) {
                const double ang = kTwoPi * (static_cast<double>(i) / 32.0);
                TubeCAD::Viewer::ScreenPt sp;
                if (project2D(cir->center()->x() + cir->radius() * std::cos(ang),
                              cir->center()->y() + cir->radius() * std::sin(ang), sp)) {
                    poly.push_back(sp);
                }
            }
            if (TubeCAD::Viewer::BoxSelectionMath::polylineMatchesBox(poly, true, rect, mode)) {
                hits.insert(cir->id());
            }
        } else if (ent->type() == T::Arc) {
            const auto* arc = static_cast<const TubeCAD::Model::SketchArc*>(ent);
            if (!arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
            const double cx = arc->center()->x(), cy = arc->center()->y();
            const double r = std::hypot(arc->startPoint()->x() - cx, arc->startPoint()->y() - cy);
            const double a0 = std::atan2(arc->startPoint()->y() - cy, arc->startPoint()->x() - cx);
            const double a1 = std::atan2(arc->endPoint()->y() - cy, arc->endPoint()->x() - cx);
            const double sweep = ccwDelta(a0, a1);
            std::vector<TubeCAD::Viewer::ScreenPt> poly;
            poly.reserve(25);
            for (int i = 0; i <= 24; ++i) {
                const double ang = a0 + sweep * (static_cast<double>(i) / 24.0);
                TubeCAD::Viewer::ScreenPt sp;
                if (project2D(cx + r * std::cos(ang), cy + r * std::sin(ang), sp)) poly.push_back(sp);
            }
            if (TubeCAD::Viewer::BoxSelectionMath::polylineMatchesBox(poly, false, rect, mode)) {
                hits.insert(arc->id());
            }
        } else if (ent->type() == T::Point && hits.empty()) {
            // Standalone sketch points matched only when inside box
            const auto* pt = static_cast<const TubeCAD::Model::SketchPoint*>(ent);
            TubeCAD::Viewer::ScreenPt sp;
            if (project2D(pt->x(), pt->y(), sp) && TubeCAD::Viewer::BoxSelectionMath::pointInRect(sp, rect)) {
                hits.insert(pt->id());
            }
        }
    }
    return hits;
}

std::set<int> ViewportBoxSelectController::query3DBodyHits(const TubeCAD::Viewer::ScreenRect& rect,
                                                           TubeCAD::Viewer::BoxSelectMode mode) const
{
    std::set<int> hits;
    if (!m_deps.partDocument) return hits;

    for (const auto& body : m_deps.partDocument->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        Bnd_Box bnd;
        BRepBndLib::Add(body.shape, bnd);
        if (bnd.IsVoid()) continue;
        double x0, y0, z0, x1, y1, z1;
        bnd.Get(x0, y0, z0, x1, y1, z1);
        const double xs[2] = {x0, x1}, ys[2] = {y0, y1}, zs[2] = {z0, z1};
        std::vector<TubeCAD::Viewer::ScreenPt> corners;
        corners.reserve(8);
        for (double x : xs) {
            for (double y : ys) {
                for (double z : zs) {
                    TubeCAD::Viewer::ScreenPt sp;
                    if (projectWorldToQt(x, y, z, sp)) corners.push_back(sp);
                }
            }
        }
        if (TubeCAD::Viewer::BoxSelectionMath::projectedAabbMatchesBox(corners, rect, mode)) {
            hits.insert(body.bodyId);
        }
    }
    return hits;
}

void ViewportBoxSelectController::showSketchMiniBarNear(const QPoint& anchorQt, int count)
{
    if (!m_miniBar || !m_deps.vtkWidget) return;
    if (count <= 0) { m_miniBar->hide(); return; }
    m_miniBar->adjustSize();
    const int x = std::clamp(anchorQt.x() + 10, 8, std::max(8, m_deps.vtkWidget->width() - m_miniBar->width() - 8));
    const int y = std::clamp(anchorQt.y() + 10, 8, std::max(8, m_deps.vtkWidget->height() - m_miniBar->height() - 8));
    m_miniBar->move(x, y);
    m_miniBar->show();
    m_miniBar->raise();
}

void ViewportBoxSelectController::setSketchSelectionForTest(const std::set<int>& ids)
{
    if (!m_deps.sketchVisualizer) return;
    m_deps.sketchVisualizer->clearHighlight();
    for (int id : ids) m_deps.sketchVisualizer->addToSelection(id);
}

void ViewportBoxSelectController::commitBoxSelection(const QPoint& endQt, Qt::KeyboardModifiers mods)
{
    const auto rect = TubeCAD::Viewer::ScreenRect::fromCorners(
        {static_cast<double>(m_pressQt.x()), static_cast<double>(m_pressQt.y())},
        {static_cast<double>(endQt.x()), static_cast<double>(endQt.y())});
    const auto mode = TubeCAD::Viewer::BoxSelectionMath::classifyDirection(m_pressQt.x(), endQt.x());
    const auto modMode = modifiersToBoxMode(mods);

    if (m_dragInSketchMode && m_deps.sketchVisualizer) {
        const auto existing = m_deps.sketchVisualizer->selectedEntityIds();
        const auto hits = querySketchHits(rect, mode);
        const auto finalSet = TubeCAD::Viewer::BoxSelectionMath::applySelectionModifier(existing, hits, modMode);
        m_deps.sketchVisualizer->clearHighlight();
        for (int id : finalSet) m_deps.sketchVisualizer->addToSelection(id);
        if (m_deps.sketchStyle) {
            emit m_deps.sketchStyle->entitySelected(finalSet.empty() ? -1 : *finalSet.begin());
        }
        emit sketchBoxSelected(static_cast<int>(finalSet.size()));
        showSketchMiniBarNear(endQt, static_cast<int>(finalSet.size()));
        emit statusMessage(QStringLiteral("%1 select: %2 sketch %3")
            .arg(mode == TubeCAD::Viewer::BoxSelectMode::WindowContained ? QStringLiteral("Window") : QStringLiteral("Crossing"))
            .arg(finalSet.size())
            .arg(finalSet.size() == 1 ? QStringLiteral("entity") : QStringLiteral("entities")));
    } else if (!m_dragInSketchMode) {
        const auto hits = query3DBodyHits(rect, mode);
        m_selectedBodyIds = TubeCAD::Viewer::BoxSelectionMath::applySelectionModifier(m_selectedBodyIds, hits, modMode);
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser() && !m_selectedBodyIds.empty()) {
            const QString bid = QStringLiteral("body_%1").arg(*m_selectedBodyIds.begin());
            m_deps.fusionShell->sceneBrowser()->selectItemById(bid);
            emit m_deps.fusionShell->sceneBrowser()->itemSelected(bid);
        }
#endif
        emit solidBodiesBoxSelected(m_selectedBodyIds);
        emit statusMessage(QStringLiteral("%1 select: %2 solid %3")
            .arg(mode == TubeCAD::Viewer::BoxSelectMode::WindowContained ? QStringLiteral("Window") : QStringLiteral("Crossing"))
            .arg(m_selectedBodyIds.size())
            .arg(m_selectedBodyIds.size() == 1 ? QStringLiteral("body") : QStringLiteral("bodies")));
    }
}

bool ViewportBoxSelectController::beginPressAt(const QPoint& qtPos, Qt::KeyboardModifiers mods, bool hitExistingObject)
{
    if (mods & Qt::AltModifier) return false; // Alt + LMB drag reserved for laptop camera orbit
    if (hitExistingObject) return false;
    m_armed = true;
    m_dragging = false;
    m_dragInSketchMode = isInSketchMode();
    m_pressQt = qtPos;
    m_curQt = qtPos;
    return true;
}

bool ViewportBoxSelectController::moveDragTo(const QPoint& qtPos)
{
    if (!m_armed) return false;
    m_curQt = qtPos;
    if (!m_dragging) {
        if (!TubeCAD::Viewer::BoxSelectionMath::exceedsDragThreshold(
                {static_cast<double>(m_pressQt.x()), static_cast<double>(m_pressQt.y())},
                {static_cast<double>(qtPos.x()), static_cast<double>(qtPos.y())}, 5.0)) {
            return false;
        }
        m_dragging = true;
        dismissMiniBar();
    }
    if (m_overlay && m_deps.vtkWidget) {
        m_overlay->setGeometry(m_deps.vtkWidget->rect());
        m_overlay->boxRect = QRect(m_pressQt, m_curQt).normalized();
        m_overlay->mode = TubeCAD::Viewer::BoxSelectionMath::classifyDirection(m_pressQt.x(), m_curQt.x());
        m_overlay->show();
        m_overlay->raise();
        m_overlay->update();
    }
    return true;
}

bool ViewportBoxSelectController::releaseDragAt(const QPoint& qtPos, Qt::KeyboardModifiers mods)
{
    if (!m_armed) return false;
    const bool wasDragging = m_dragging;
    cancelDrag();
    if (!wasDragging) return false;
    commitBoxSelection(qtPos, mods);
    return true;
}

bool ViewportBoxSelectController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_deps.vtkWidget || !event) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Resize) {
        if (m_overlay) m_overlay->setGeometry(m_deps.vtkWidget->rect());
        return false;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            if (m_dragging || m_armed) {
                cancelDrag();
                emit statusMessage(QStringLiteral("Box selection cancelled."));
                return true;
            }
            if (m_miniBar && m_miniBar->isVisible()) {
                dismissMiniBar();
                return false;
            }
        }
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) {
            if (m_dragging) cancelDrag();
            return false;
        }
        dismissMiniBar();
        if (me->modifiers() & Qt::AltModifier) return false;

        const QPoint pos = me->position().toPoint();
        if (isInSketchMode()) {
            if (canArmSketchBox(pos)) {
                beginPressAt(pos, me->modifiers(), false);
                return false; // allow <5px click to deselect normally; consume on >=5px move!
            }
        } else {
            if (canArm3DBox(pos)) {
                beginPressAt(pos, me->modifiers(), false);
                return true; // prevent VTK orbit jitter while arming 3D box select on empty space
            }
        }
        return false;
    }
    if (event->type() == QEvent::MouseMove) {
        if (!m_armed) return false;
        auto* me = static_cast<QMouseEvent*>(event);
        if (!(me->buttons() & Qt::LeftButton)) { cancelDrag(); return false; }
        return moveDragTo(me->position().toPoint());
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        if (!m_armed) return false;
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;
        const bool consumed = releaseDragAt(me->position().toPoint(), me->modifiers());
        if (!consumed && !m_dragInSketchMode) {
            // <5px click on empty 3D background clears 3D selection cleanly
            m_selectedBodyIds.clear();
            emit solidBodiesBoxSelected(m_selectedBodyIds);
        }
        return consumed;
    }
    return QObject::eventFilter(watched, event);
}
