// src/app/SketchDrawExtraTools.cpp
// Extra 2D draw tools (Midpoint Line, 3-Pt Arc, Tangent Arc, Sketch Point, Split Entities) & Direct Drag Line/Circle.
#include "SketchDrawToolOps.h"

#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
double wrap2Pi(double a) { double r = std::fmod(a, kTwoPi); return (r < 0.0) ? (r + kTwoPi) : r; }
double ccwDelta(double a0, double a1) { double d = wrap2Pi(a1) - wrap2Pi(a0); return (d <= 1e-12) ? (d + kTwoPi) : d; }
} // namespace

bool SketchDrawToolOps::handleExtraPress(const QPointF& qtPos)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) return false;
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    int snapId = -1;
    snapPoint2D(qtPos, pt2D, snapId);

    if (m_extraTool == ExtraTool::SketchPoint) {
        commitMutation(QStringLiteral("Add Sketch Point"), [&](TubeCAD::Model::Sketch& s) {
            return s.addPoint(pt2D.x(), pt2D.y()) != nullptr;
        });
        return true;
    }
    if (m_extraTool == ExtraTool::SplitEntity) {
        const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
        const int vx = static_cast<int>(std::lround(qtPos.x() * dpr));
        const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - qtPos.y()) * dpr));
        const int hitId = m_visualizer ? m_visualizer->findEntityAtScreenPos(vx, vy, 14.0) : -1;
        if (hitId >= 0) {
            commitMutation(QStringLiteral("Split Entity"), [&](TubeCAD::Model::Sketch& s) {
                return TubeCAD::Model::SketchDrawAndSplitOps::splitEntityAtPoint(s, hitId, pt2D).success;
            });
        }
        return true;
    }
    if (m_extraTool == ExtraTool::MidpointLine) {
        if (m_step == 0) { m_p1 = pt2D; m_step = 1; return true; }
        commitMutation(QStringLiteral("Midpoint Line"), [&](TubeCAD::Model::Sketch& s) {
            return TubeCAD::Model::SketchDrawAndSplitOps::addMidpointLine(s, m_p1, pt2D).success;
        });
        resetTransientState();
        return true;
    }
    if (m_extraTool == ExtraTool::Arc3Pt) {
        if (m_step == 0) { m_p1 = pt2D; m_p1Id = snapId; m_step = 1; return true; }
        if (m_step == 1) { m_p2 = pt2D; m_p2Id = snapId; m_step = 2; return true; }
        const auto geom = TubeCAD::Model::SketchDrawAndSplitOps::computeThreePointArc(m_p1, m_p2, pt2D);
        if (geom.valid) {
            commitMutation(QStringLiteral("3-Point Arc"), [&](TubeCAD::Model::Sketch& s) {
                auto* sp = (m_p1Id >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(m_p1Id)) : s.addPoint(m_p1.x(), m_p1.y());
                auto* ep = (m_p2Id >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(m_p2Id)) : s.addPoint(m_p2.x(), m_p2.y());
                return TubeCAD::Model::SketchDrawAndSplitOps::createOrientedArc(s, geom.center, sp, ep, geom.ccw) != nullptr;
            });
        }
        resetTransientState();
        return true;
    }
    if (m_extraTool == ExtraTool::ArcTangent) {
        if (m_step == 0) {
            if (snapId < 0) { emit statusMessage(QStringLiteral("Tangent Arc: click an endpoint of an existing Line or Arc.")); return true; }
            for (const auto* e : sk->entities()) {
                if (!e) continue;
                Eigen::Vector2d tan;
                if (TubeCAD::Model::SketchDrawAndSplitOps::endpointOutwardTangent(*sk, e->id(), snapId, tan)) {
                    m_tanSrcCurveId = e->id(); m_tanSrcPtId = snapId; m_p1 = pt2D; m_tanSrcDir = tan; m_step = 1;
                    return true;
                }
            }
            emit statusMessage(QStringLiteral("Tangent Arc: picked point has no attached Line or Arc."));
            return true;
        }
        commitMutation(QStringLiteral("Tangent Arc"), [&](TubeCAD::Model::Sketch& s) {
            return TubeCAD::Model::SketchDrawAndSplitOps::addTangentArcFromEndpoint(
                s, m_tanSrcCurveId, m_tanSrcPtId, pt2D).success;
        });
        resetTransientState();
        return true;
    }
    return false;
}

bool SketchDrawToolOps::handleExtraMove(const QPointF& qtPos)
{
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;

    if (m_extraTool == ExtraTool::SplitEntity) {
        const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
        const int vx = static_cast<int>(std::lround(qtPos.x() * dpr));
        const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - qtPos.y()) * dpr));
        const int hitId = m_visualizer ? m_visualizer->findEntityAtScreenPos(vx, vy, 14.0) : -1;
        if (hitId >= 0) setOverlayPreview({}, QStringLiteral("Click to Split"), qtPos, true, qtPos);
        else hideOverlayPreview();
        return false;
    }
    if (m_extraTool == ExtraTool::MidpointLine && m_step == 1) {
        QPointF qa, qb;
        if (sketch2DToQt(2.0 * m_p1 - pt2D, qa) && sketch2DToQt(pt2D, qb)) {
            setOverlayPreview({{qa, qb}}, QStringLiteral("Midpoint L=%1 mm").arg(2.0 * (pt2D - m_p1).norm(), 0, 'f', 1), qtPos);
        }
        return true;
    }
    auto showArc = [&](const TubeCAD::Model::ArcGeom2D& g) {
        if (!g.valid) return;
        const double sweep = g.ccw ? ccwDelta(g.startAngle, g.endAngle) : -ccwDelta(g.endAngle, g.startAngle);
        std::vector<QPointF> poly;
        for (int i = 0; i <= 32; ++i) {
            const double a = g.startAngle + sweep * (static_cast<double>(i) / 32.0);
            QPointF qp;
            if (sketch2DToQt(g.center + g.radius * Eigen::Vector2d(std::cos(a), std::sin(a)), qp)) poly.push_back(qp);
        }
        setOverlayPreview({std::move(poly)}, QStringLiteral("R=%1 mm").arg(g.radius, 0, 'f', 1), qtPos);
    };
    if (m_extraTool == ExtraTool::Arc3Pt) {
        if (m_step == 1) {
            QPointF qa, qb;
            if (sketch2DToQt(m_p1, qa) && sketch2DToQt(pt2D, qb)) setOverlayPreview({{qa, qb}}, QString(), qtPos);
        } else if (m_step == 2) {
            showArc(TubeCAD::Model::SketchDrawAndSplitOps::computeThreePointArc(m_p1, m_p2, pt2D));
        }
        return true;
    }
    if (m_extraTool == ExtraTool::ArcTangent && m_step == 1) {
        showArc(TubeCAD::Model::SketchDrawAndSplitOps::computeTangentArcGeometry(m_p1, m_tanSrcDir, pt2D));
        return true;
    }
    return false;
}

bool SketchDrawToolOps::handleDirectDragPress(const QPointF& qtPos, Qt::KeyboardModifiers mods)
{
    if (mods & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier)) return false;
    if (!m_style || m_style->GetTool() != SketchTool::None || m_style->isPersistentMultiSelect()) return false;
    if (m_fabCtrl && m_fabCtrl->hasActiveTool()) return false;
    if (m_fastAssist && m_fastAssist->hasCustomTool()) return false;
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !m_visualizer) return false;

    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const int vx = static_cast<int>(std::lround(qtPos.x() * dpr));
    const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - qtPos.y()) * dpr));
    if (m_visualizer->findPointAtScreenPos(vx, vy, 12.0) >= 0) return false;
    const int hitId = m_visualizer->findEntityAtScreenPos(vx, vy, 10.0);
    if (hitId < 0) return false;
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;

    auto* ent = sk->entity(hitId);
    if (!ent) return false;
    if (ent->type() == TubeCAD::Model::SketchEntityType::Line) {
        auto* ln = static_cast<TubeCAD::Model::SketchLine*>(ent);
        if (!ln->startPoint() || !ln->endPoint()) return false;
        m_dragKind = DragKind::LineBody;
        m_dragEntityId = hitId;
        m_dragStart2D = pt2D;
        m_dragOrigA = {ln->startPoint()->x(), ln->startPoint()->y()};
        m_dragOrigB = {ln->endPoint()->x(), ln->endPoint()->y()};
        m_dragMoved = false;
        return false;
    }
    if (ent->type() == TubeCAD::Model::SketchEntityType::Circle) {
        auto* cir = static_cast<TubeCAD::Model::SketchCircle*>(ent);
        if (!cir->center()) return false;
        m_dragKind = DragKind::CircleRim;
        m_dragEntityId = hitId;
        m_dragStart2D = pt2D;
        m_dragOrigA = {cir->center()->x(), cir->center()->y()};
        m_dragOrigRadius = cir->radius();
        m_dragMoved = false;
        return false;
    }
    return false;
}

bool SketchDrawToolOps::handleDirectDragMove(const QPointF& qtPos)
{
    if (m_dragKind == DragKind::None) return false;
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk) { m_dragKind = DragKind::None; return false; }
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    const Eigen::Vector2d delta = pt2D - m_dragStart2D;
    if (!m_dragMoved && delta.norm() < 0.4) return false;
    m_dragMoved = true;

    if (m_dragKind == DragKind::LineBody) {
        if (auto* ln = dynamic_cast<TubeCAD::Model::SketchLine*>(sk->entity(m_dragEntityId)); ln && ln->startPoint() && ln->endPoint()) {
            sk->setPointPosition(ln->startPoint()->id(), m_dragOrigA.x() + delta.x(), m_dragOrigA.y() + delta.y());
            sk->setPointPosition(ln->endPoint()->id(), m_dragOrigB.x() + delta.x(), m_dragOrigB.y() + delta.y());
            sk->solve();
            if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
        }
    } else if (m_dragKind == DragKind::CircleRim) {
        sk->setCircleRadius(m_dragEntityId, std::max(0.5, (pt2D - m_dragOrigA).norm()));
        sk->solve();
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
    }
    return true;
}

bool SketchDrawToolOps::handleDirectDragRelease()
{
    if (m_dragKind == DragKind::None) return false;
    const bool moved = m_dragMoved;
    const DragKind kind = m_dragKind;
    const int entId = m_dragEntityId;
    m_dragKind = DragKind::None; m_dragEntityId = -1; m_dragMoved = false;
    if (!moved) return false;

    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (sk && m_constraintCtrl) {
        if (kind == DragKind::LineBody) {
            if (auto* ln = dynamic_cast<TubeCAD::Model::SketchLine*>(sk->entity(entId)); ln && ln->startPoint() && ln->endPoint()) {
                const Eigen::Vector2d finA(ln->startPoint()->x(), ln->startPoint()->y());
                const Eigen::Vector2d finB(ln->endPoint()->x(), ln->endPoint()->y());
                sk->setPointPosition(ln->startPoint()->id(), m_dragOrigA.x(), m_dragOrigA.y());
                sk->setPointPosition(ln->endPoint()->id(), m_dragOrigB.x(), m_dragOrigB.y());
                commitMutation(QStringLiteral("Drag Sketch Line"), [&](TubeCAD::Model::Sketch& s) {
                    s.setPointPosition(ln->startPoint()->id(), finA.x(), finA.y());
                    s.setPointPosition(ln->endPoint()->id(), finB.x(), finB.y());
                    s.solve(); return true;
                });
            }
        } else if (kind == DragKind::CircleRim) {
            if (auto* cir = dynamic_cast<TubeCAD::Model::SketchCircle*>(sk->entity(entId))) {
                const double finR = cir->radius();
                sk->setCircleRadius(entId, m_dragOrigRadius);
                commitMutation(QStringLiteral("Resize Sketch Circle"), [&](TubeCAD::Model::Sketch& s) {
                    s.setCircleRadius(entId, finR); s.solve(); return true;
                });
            }
        }
    }
    return true;
}


bool SketchDrawToolOps::handleLineMove(const QPointF& qtPos, Qt::KeyboardModifiers mods)
{
    auto* sk = m_sketchProvider ? m_sketchProvider() : nullptr;
    if (!sk || !m_lineChaining) return false;
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    int snapId = -1;
    snapPoint2D(qtPos, pt2D, snapId);

    Eigen::Vector2d prevPos = m_linePress2D;
    if (auto* lp = dynamic_cast<TubeCAD::Model::SketchPoint*>(sk->entity(m_lastPtId))) prevPos = {lp->x(), lp->y()};
    QPointF prevPx;
    if (!sketch2DToQt(prevPos, prevPx)) return false;

    if (m_lastCurveId >= 0) {
        const double pxFromTip = std::hypot(qtPos.x() - prevPx.x(), qtPos.y() - prevPx.y());
        if (pxFromTip > 18.0) m_lineMovedAway = true;
        else if (m_lineMovedAway && pxFromTip <= 8.0) { m_lineArcMode = !m_lineArcMode; m_lineMovedAway = false; }
    }
    if (!m_lineArcMode && (mods & Qt::ShiftModifier)) {
        if (std::abs(pt2D.x() - prevPos.x()) > std::abs(pt2D.y() - prevPos.y())) pt2D.y() = prevPos.y();
        else pt2D.x() = prevPos.x();
    }

    if (m_lineArcMode && m_lastCurveId >= 0) {
        const auto geom = TubeCAD::Model::SketchDrawAndSplitOps::computeTangentArcGeometry(prevPos, m_lastTangent, pt2D);
        if (geom.valid) {
            const double sweep = geom.ccw ? ccwDelta(geom.startAngle, geom.endAngle) : -ccwDelta(geom.endAngle, geom.startAngle);
            std::vector<QPointF> poly;
            for (int i = 0; i <= 32; ++i) {
                const double a = geom.startAngle + sweep * (static_cast<double>(i) / 32.0);
                QPointF qp;
                if (sketch2DToQt(geom.center + geom.radius * Eigen::Vector2d(std::cos(a), std::sin(a)), qp)) poly.push_back(qp);
            }
            setOverlayPreview({std::move(poly)}, QStringLiteral("Tangent Arc R=%1 (A=Line)").arg(geom.radius, 0, 'f', 1), qtPos);
        }
    } else {
        QPointF curPx;
        if (sketch2DToQt(pt2D, curPx)) {
            const QString tag = (m_lastCurveId >= 0) ? QStringLiteral("A = Tangent Arc") : QString();
            setOverlayPreview({{prevPx, curPx}}, tag, qtPos);
        }
    }
    return true;
}

bool SketchDrawToolOps::handleLineRelease(const QPointF& qtPos)
{
    if (!m_linePressedForDrag) return false;
    m_linePressedForDrag = false;
    if (std::hypot(qtPos.x() - m_linePressQt.x(), qtPos.y() - m_linePressQt.y()) < 12.0) return false;

    Eigen::Vector2d end2D;
    if (!qtToSketch2D(qtPos, end2D) || (end2D - m_linePress2D).norm() < 0.05) { resetTransientState(); return true; }
    int endSnapId = -1;
    snapPoint2D(qtPos, end2D, endSnapId);
    const bool isConstr = (m_fastAssist && m_fastAssist->activeCustomTool() == SketchFastAssistant::CustomTool::Centerline);
    commitMutation(isConstr ? QStringLiteral("Draw Centerline") : QStringLiteral("Draw Line"), [&](TubeCAD::Model::Sketch& s) {
        auto* sp = (m_chainStartPtId >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(m_chainStartPtId))
                                           : s.addPoint(m_linePress2D.x(), m_linePress2D.y());
        auto* ep = (endSnapId >= 0) ? dynamic_cast<TubeCAD::Model::SketchPoint*>(s.entity(endSnapId))
                                    : s.addPoint(end2D.x(), end2D.y());
        auto* ln = s.addLine(sp, ep);
        if (!ln) return false;
        if (isConstr) ln->setConstruction(true);
        s.solve();
        return true;
    });
    resetTransientState();
    return true;
}

bool SketchDrawToolOps::handleRectPress(const QPointF& qtPos)
{
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    int snapId = -1;
    snapPoint2D(qtPos, pt2D, snapId);
    if (m_step == 0) { m_p1 = pt2D; m_step = 1; return true; }
    commitMutation(QStringLiteral("Corner Rectangle"), [&](TubeCAD::Model::Sketch& s) {
        return TubeCAD::Model::SketchDrawAndSplitOps::addCornerRectConstrained(
            s, m_p1.x(), m_p1.y(), pt2D.x(), pt2D.y()).success;
    });
    resetTransientState();
    return true;
}

bool SketchDrawToolOps::handleRectMove(const QPointF& qtPos)
{
    if (m_step != 1) return false;
    Eigen::Vector2d pt2D;
    if (!qtToSketch2D(qtPos, pt2D)) return false;
    QPointF c0, c1, c2, c3;
    if (!sketch2DToQt(m_p1, c0) || !sketch2DToQt({pt2D.x(), m_p1.y()}, c1) ||
        !sketch2DToQt(pt2D, c2) || !sketch2DToQt({m_p1.x(), pt2D.y()}, c3)) return false;
    setOverlayPreview({{c0, c1, c2, c3, c0}},
                      QStringLiteral("%1 \u00D7 %2 mm").arg(std::abs(pt2D.x() - m_p1.x()), 0, 'f', 1)
                          .arg(std::abs(pt2D.y() - m_p1.y()), 0, 'f', 1), qtPos);
    return true;
}
