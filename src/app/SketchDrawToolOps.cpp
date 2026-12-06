// src/app/SketchDrawToolOps.cpp
// Implements SOLIDWORKS Line (Click-Drag, A Tangent Arc, Hover-Back, Auto-Close, Undo-per-segment),
// Corner Rect 4-edge preview + H/V, Midpoint Line, 3-Pt/Tangent Arc, Point, Split Entities & Direct Drag Line/Circle.
#include "SketchDrawToolOps.h"

#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchFastOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap2Pi(double a) { double r = std::fmod(a, kTwoPi); return (r < 0.0) ? (r + kTwoPi) : r; }
double ccwDelta(double a0, double a1) { double d = wrap2Pi(a1) - wrap2Pi(a0); return (d <= 1e-12) ? (d + kTwoPi) : d; }

} // namespace

class SketchDrawToolOps::DrawOverlay final : public QWidget
{
public:
    explicit DrawOverlay(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("SketchDrawToolOpsOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        if (parent) setGeometry(parent->rect());
        hide();
    }

    bool darkTheme = false;
    bool hasSplitMarker = false;
    QPointF splitMarkerQt;
    std::vector<std::vector<QPointF>> previewPolys;
    QString modeTag;
    QPointF tagPos;

protected:
    void paintEvent(QPaintEvent*) override
    {
        if (previewPolys.empty() && !hasSplitMarker) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor lineCol = darkTheme ? QColor(56, 189, 248, 240) : QColor(2, 132, 199, 240);
        p.setPen(QPen(lineCol, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        for (const auto& poly : previewPolys) {
            if (poly.size() < 2) continue;
            QPainterPath path(poly.front());
            for (size_t i = 1; i < poly.size(); ++i) path.lineTo(poly[i]);
            p.drawPath(path);
        }

        if (hasSplitMarker) {
            const QColor cutCol(249, 115, 22, 245);
            p.setPen(QPen(cutCol, 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(splitMarkerQt + QPointF(-7, -7), splitMarkerQt + QPointF(7, 7));
            p.drawLine(splitMarkerQt + QPointF(7, -7), splitMarkerQt + QPointF(-7, 7));
            p.setPen(QPen(cutCol, 1.3));
            p.drawEllipse(splitMarkerQt, 10.0, 10.0);
        }

        if (!modeTag.isEmpty()) {
            QFont f = font(); f.setPointSize(9); f.setBold(true); p.setFont(f);
            const QRect tr = QFontMetrics(f).boundingRect(modeTag).adjusted(-6, -3, 6, 3);
            QRect rc(static_cast<int>(tagPos.x()) + 14, static_cast<int>(tagPos.y()) - tr.height() - 34,
                     tr.width(), tr.height());
            rc.moveLeft(std::clamp(rc.left(), 6, std::max(6, width() - rc.width() - 6)));
            rc.moveTop(std::clamp(rc.top(), 6, std::max(6, height() - rc.height() - 6)));
            p.setPen(QPen(lineCol, 1.1));
            p.setBrush(darkTheme ? QColor(15, 23, 42, 230) : QColor(255, 255, 255, 238));
            p.drawRoundedRect(rc, 5, 5);
            p.setPen(darkTheme ? QColor(241, 245, 249) : QColor(15, 23, 42));
            p.drawText(rc, Qt::AlignCenter, modeTag);
        }
    }
};

SketchDrawToolOps::SketchDrawToolOps(VTKViewerWidget* vtkWidget,
                                     SketchInteractorStyle* style,
                                     SketchVisualizer* visualizer,
                                     SketchFabController* fabCtrl,
                                     SketchFastAssistant* fastAssist,
                                     SketchConstraintController* constraintCtrl,
                                     ActiveSketchProvider sketchProvider,
                                     QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
    , m_style(style)
    , m_visualizer(visualizer)
    , m_fabCtrl(fabCtrl)
    , m_fastAssist(fastAssist)
    , m_constraintCtrl(constraintCtrl)
    , m_sketchProvider(std::move(sketchProvider))
{
    if (m_vtkWidget) {
        m_vtkWidget->installEventFilter(this);
        m_overlay = new DrawOverlay(m_vtkWidget);
    }
    if (m_style) {
        connect(m_style, &SketchInteractorStyle::toolChanged, this, [this](SketchTool t) {
            resetTransientState();
            if (t != SketchTool::None && m_extraTool != ExtraTool::None) clearExtraTool();
        });
    }
}

SketchDrawToolOps::~SketchDrawToolOps() = default;

void SketchDrawToolOps::applyTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_overlay) { m_overlay->darkTheme = dark; m_overlay->update(); }
}

void SketchDrawToolOps::activateExtraTool(ExtraTool tool)
{
    if (!m_sketchProvider || !m_sketchProvider()) return;
    resetTransientState();
    if (m_fastAssist && m_fastAssist->hasCustomTool()) m_fastAssist->clearCustomTool();
    if (m_fabCtrl && m_fabCtrl->hasActiveTool()) m_fabCtrl->cancelActiveTool();
    if (m_style && tool != ExtraTool::None) m_style->SetTool(SketchTool::None);
    m_extraTool = tool;
    emit extraToolChanged();
    switch (tool) {
    case ExtraTool::MidpointLine: emit statusMessage(QStringLiteral("Midpoint Line: click center midpoint, then drag to endpoint.")); break;
    case ExtraTool::Arc3Pt:       emit statusMessage(QStringLiteral("3-Point Arc: click Start, End, then bulge point.")); break;
    case ExtraTool::ArcTangent:   emit statusMessage(QStringLiteral("Tangent Arc: click an existing Line or Arc endpoint, then place end.")); break;
    case ExtraTool::SketchPoint:  emit statusMessage(QStringLiteral("Sketch Point: click to place reference points.")); break;
    case ExtraTool::SplitEntity:  emit statusMessage(QStringLiteral("Split Entities: click any Line, Arc, or Circle to split.")); break;
    case ExtraTool::None:         break;
    }
}

void SketchDrawToolOps::clearExtraTool()
{
    const bool had = (m_extraTool != ExtraTool::None);
    m_extraTool = ExtraTool::None;
    resetTransientState();
    if (had) emit extraToolChanged();
}

QString SketchDrawToolOps::activeExtraCommandId() const
{
    switch (m_extraTool) {
    case ExtraTool::MidpointLine: return QStringLiteral("sketch.midpoint_line");
    case ExtraTool::Arc3Pt:       return QStringLiteral("sketch.arc_3pt");
    case ExtraTool::ArcTangent:   return QStringLiteral("sketch.arc_tangent");
    case ExtraTool::SketchPoint:  return QStringLiteral("sketch.point");
    case ExtraTool::SplitEntity:  return QStringLiteral("sketch.split");
    case ExtraTool::None:         return QString();
    }
    return QString();
}

bool SketchDrawToolOps::hasPendingOperation() const
{
    return m_lineChaining || m_step > 0 || m_dragKind != DragKind::None;
}

bool SketchDrawToolOps::cancelCurrentStep()
{
    if (hasPendingOperation()) {
        resetTransientState();
        return true;
    }
    if (m_extraTool != ExtraTool::None) {
        clearExtraTool();
        return true;
    }
    return false;
}

void SketchDrawToolOps::resetTransientState()
{
    m_lineChaining = false;
    m_lineArcMode = false;
    m_linePressedForDrag = false;
    m_lineMovedAway = false;
    m_chainStartPtId = -1;
    m_lastPtId = -1;
    m_lastCurveId = -1;
    m_step = 0;
    m_p1Id = -1;
    m_p2Id = -1;
    m_tanSrcCurveId = -1;
    m_tanSrcPtId = -1;
    m_dragKind = DragKind::None;
    m_dragEntityId = -1;
    m_dragMoved = false;
    if (m_overlay) {
        m_overlay->previewPolys.clear();
        m_overlay->hasSplitMarker = false;
        m_overlay->modeTag.clear();
        m_overlay->hide();
    }
}

void SketchDrawToolOps::updateOverlayGeometry()
{
    if (m_overlay && m_vtkWidget) m_overlay->setGeometry(m_vtkWidget->rect());
}

void SketchDrawToolOps::setOverlayPreview(const std::vector<std::vector<QPointF>>& polys,
                                          const QString& tag, const QPointF& tagPos,
                                          bool hasSplit, const QPointF& splitPt)
{
    if (!m_overlay) return;
    updateOverlayGeometry();
    m_overlay->previewPolys = polys;
    m_overlay->modeTag = tag;
    m_overlay->tagPos = tagPos;
    m_overlay->hasSplitMarker = hasSplit;
    m_overlay->splitMarkerQt = splitPt;
    m_overlay->show();
    m_overlay->raise();
    m_overlay->update();
}

void SketchDrawToolOps::hideOverlayPreview()
{
    if (m_overlay) m_overlay->hide();
}

bool SketchDrawToolOps::sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || !m_vtkWidget || m_vtkWidget->height() <= 0 || !pt2D.allFinite()) return false;
    const auto wp = sk->plane().toWorld3D(pt2D.x(), pt2D.y()) + sk->plane().normal() * 0.06;
    ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    outQt = QPointF(dp[0] / dpr, m_vtkWidget->height() - dp[1] / dpr);
    return std::isfinite(outQt.x()) && std::isfinite(outQt.y());
}

bool SketchDrawToolOps::qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!sk || !ren || !m_vtkWidget || m_vtkWidget->height() <= 0) return false;
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const double vx = qtPos.x() * dpr, vy = (m_vtkWidget->height() - qtPos.y()) * dpr;
    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
    const Eigen::Vector3d rayO(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const Eigen::Vector3d rayD = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - rayO;
    if (!rayD.allFinite() || rayD.norm() <= 1e-9) return false;
    const Eigen::Vector3d unitD = rayD.normalized();
    const auto& pl = sk->plane();
    const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
    const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
    const double denom = unitD.dot(pn);
    if (std::abs(denom) <= 1e-6) return false;
    const Eigen::Vector3d wp = rayO + unitD * ((po - rayO).dot(pn) / denom);
    const auto [u, v] = pl.toLocal2D(TubeCAD::Geometry::Point3(wp.x(), wp.y(), wp.z()));
    out2D = Eigen::Vector2d(u, v);
    return out2D.allFinite();
}

bool SketchDrawToolOps::snapPoint2D(const QPointF& qtPos, Eigen::Vector2d& io2D, int& outSnapPointId) const
{
    outSnapPointId = -1;
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return false;
    double bestPx = 12.0;
    QPointF origPx;
    if (sketch2DToQt({0.0, 0.0}, origPx)) {
        const double d = std::hypot(qtPos.x() - origPx.x(), qtPos.y() - origPx.y());
        if (d <= bestPx) { bestPx = d; io2D = {0.0, 0.0}; }
    }
    for (const auto* pt : sk->points()) {
        if (!pt) continue;
        QPointF px;
        if (sketch2DToQt({pt->x(), pt->y()}, px)) {
            const double d = std::hypot(qtPos.x() - px.x(), qtPos.y() - px.y());
            if (d <= bestPx) { bestPx = d; io2D = {pt->x(), pt->y()}; outSnapPointId = pt->id(); }
        }
    }
    return outSnapPointId >= 0;
}

bool SketchDrawToolOps::commitMutation(const QString& label, const std::function<bool(TubeCAD::Model::Sketch&)>& fn)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return false;
    bool ok = false;
    if (m_constraintCtrl) {
        ok = m_constraintCtrl->runCustomSketchMutationUndoable(label, fn);
    } else {
        ok = fn(*sk);
    }
    if (ok) {
        if (m_fabCtrl) m_fabCtrl->refreshSketchOverlay(false);
        else if (m_visualizer) m_visualizer->updateAll();
        if (m_fastAssist) m_fastAssist->refreshCommittedBadges();
    }
    return ok;
}

bool SketchDrawToolOps::handleLinePress(const QPointF& qtPos, Qt::KeyboardModifiers mods)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return false;
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    int snapId = -1;
    snapPoint2D(qtPos, pt2D, snapId);

    // Double-click near last committed vertex -> End Chain cleanly without zero-length segment!
    if (m_lineChaining && m_lastCommitClock.isValid() && m_lastCommitClock.elapsed() < 350 &&
        std::hypot(qtPos.x() - m_lastCommitQt.x(), qtPos.y() - m_lastCommitQt.y()) < 7.0) {
        resetTransientState();
        emit statusMessage(QStringLiteral("Line chain completed."));
        return true;
    }

    if (!m_lineChaining) {
        m_linePressedForDrag = true;
        m_linePressQt = qtPos;
        m_linePress2D = pt2D;
        m_lineChaining = true;
        m_lineArcMode = false;
        m_lineMovedAway = false;
        m_lastCurveId = -1;
        m_chainStartPtId = snapId;
        m_lastPtId = snapId;
        m_lastCommitClock.start();
        m_lastCommitQt = qtPos;
        return true;
    }

    // Continuing chain: commit Line OR Tangent Arc with its own QUndoCommand!
    const bool isConstr = (m_fastAssist && m_fastAssist->activeCustomTool() == SketchFastAssistant::CustomTool::Centerline);
    const bool shiftOrtho = (mods & Qt::ShiftModifier);
    Eigen::Vector2d prevPos = m_linePress2D;
    if (auto* lp = dynamic_cast<TubeCAD::Model::SketchPoint*>(sk->entity(m_lastPtId))) prevPos = {lp->x(), lp->y()};
    if (!m_lineArcMode && shiftOrtho) {
        if (std::abs(pt2D.x() - prevPos.x()) > std::abs(pt2D.y() - prevPos.y())) pt2D.y() = prevPos.y();
        else pt2D.x() = prevPos.x();
    }
    if ((pt2D - prevPos).norm() < 0.05) return true;

    const bool closingLoop = (m_chainStartPtId >= 0 && snapId == m_chainStartPtId) ||
                             (m_chainStartPtId < 0 && (pt2D - m_linePress2D).norm() <= 0.1);
    int newEndId = -1;
    int newCurveId = -1;
    Eigen::Vector2d nextTan = m_lastTangent;

    if (m_lineArcMode && m_lastCurveId >= 0) {
        const auto geom = TubeCAD::Model::SketchDrawAndSplitOps::computeTangentArcGeometry(prevPos, m_lastTangent, pt2D);
        if (!geom.valid) return true;
        commitMutation(QStringLiteral("Draw Tangent Arc"), [&](TubeCAD::Model::Sketch& s) {
            auto* sp = dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(m_lastPtId));
            if (!sp) sp = s.addPoint(prevPos.x(), prevPos.y());
            auto* ep = (snapId >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(snapId))
                                     : s.addPoint(pt2D.x(), pt2D.y());
            if (!TubeCAD::Model::SketchDrawAndSplitOps::createOrientedArc(s, geom.center, sp, ep, geom.ccw, &newCurveId)) return false;
            if (isConstr) { if (auto* e = s.entity(newCurveId)) e->setConstruction(true); }
            s.addTangentConstraint(m_lastCurveId, newCurveId);
            s.solve();
            newEndId = ep->id();
            TubeCAD::Model::SketchDrawAndSplitOps::endpointOutwardTangent(s, newCurveId, newEndId, nextTan);
            return true;
        });
        m_lineArcMode = false;
    } else {
        commitMutation(isConstr ? QStringLiteral("Draw Centerline") : QStringLiteral("Draw Line"), [&](TubeCAD::Model::Sketch& s) {
            auto* sp = (m_lastPtId >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(m_lastPtId)) : nullptr;
            if (!sp) { sp = s.addPoint(prevPos.x(), prevPos.y()); m_chainStartPtId = sp->id(); }
            auto* ep = (snapId >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(snapId))
                                     : s.addPoint(pt2D.x(), pt2D.y());
            auto* ln = s.addLine(sp, ep);
            if (!ln) return false;
            if (isConstr) ln->setConstruction(true);
            else {
                const Eigen::Vector2d dv(ep->x() - sp->x(), ep->y() - sp->y());
                if (std::abs(dv.y()) <= std::abs(dv.x()) * 0.035) s.addHorizontalConstraint(ln->id());
                else if (std::abs(dv.x()) <= std::abs(dv.y()) * 0.035) s.addVerticalConstraint(ln->id());
            }
            s.solve();
            newCurveId = ln->id();
            newEndId = ep->id();
            nextTan = (Eigen::Vector2d(ep->x() - sp->x(), ep->y() - sp->y())).normalized();
            return true;
        });
    }

    m_lastCommitClock.restart();
    m_lastCommitQt = qtPos;
    if (closingLoop) {
        resetTransientState();
        emit statusMessage(QStringLiteral("Closed contour completed."));
        return true;
    }
    if (newEndId >= 0) {
        m_lastPtId = newEndId;
        m_lastCurveId = newCurveId;
        m_lastTangent = nextTan;
        m_lineMovedAway = false;
    }
    return true;
}

// handleLineMove, handleLineRelease, handleRectPress, handleRectMove, Extra tools & Direct Drag -> SketchDrawExtraTools.cpp

bool SketchDrawToolOps::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !event) return QObject::eventFilter(watched, event);
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Resize) { updateOverlayGeometry(); return false; }

    if (event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_A && m_lineChaining && m_lastCurveId >= 0) {
            m_lineArcMode = !m_lineArcMode;
            emit statusMessage(m_lineArcMode ? QStringLiteral("Switched to Tangent Arc (press A for Line).")
                                             : QStringLiteral("Switched back to Line."));
            return true;
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && m_lineChaining) {
            resetTransientState();
            emit statusMessage(QStringLiteral("Line chain completed."));
            return true;
        }
        if (ke->key() == Qt::Key_Escape && (hasPendingOperation() || m_extraTool != ExtraTool::None)) {
            cancelCurrentStep();
            return true;
        }
        return false;
    }

    const SketchTool st = m_style ? m_style->GetTool() : SketchTool::None;
    const bool handlingLine = (st == SketchTool::Line) &&
        (!m_fastAssist || m_fastAssist->activeCustomTool() == SketchFastAssistant::CustomTool::None ||
         m_fastAssist->activeCustomTool() == SketchFastAssistant::CustomTool::Centerline);
    const bool handlingRect = (st == SketchTool::Rectangle) &&
        (!m_fastAssist || !m_fastAssist->hasCustomTool());

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;
        if (m_extraTool != ExtraTool::None) return handleExtraPress(me->position());
        if (handlingLine) return handleLinePress(me->position(), me->modifiers());
        if (handlingRect) return handleRectPress(me->position());
        return handleDirectDragPress(me->position(), me->modifiers());
    }
    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (m_extraTool != ExtraTool::None) return handleExtraMove(me->position());
        if (handlingLine && m_lineChaining) return handleLineMove(me->position(), me->modifiers());
        if (handlingRect && m_step == 1) return handleRectMove(me->position());
        if (m_dragKind != DragKind::None && (me->buttons() & Qt::LeftButton)) return handleDirectDragMove(me->position());
        return false;
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;
        if (handlingLine && m_linePressedForDrag) return handleLineRelease(me->position());
        if (m_dragKind != DragKind::None) return handleDirectDragRelease();
    }
    return QObject::eventFilter(watched, event);
}
