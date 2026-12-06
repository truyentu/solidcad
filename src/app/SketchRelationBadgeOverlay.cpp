// src/app/SketchRelationBadgeOverlay.cpp
// Interactive screen-space relation badges with non-blocking hit-test, hover highlight & click-to-delete.
#include "SketchRelationBadgeOverlay.h"

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegion>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {

bool entityAnchor2D(const TubeCAD::Model::Sketch& sk, int entId, double& outU, double& outV)
{
    const auto* e = sk.entity(entId);
    if (!e) return false;
    using T = TubeCAD::Model::SketchEntityType;
    if (e->type() == T::Line) {
        const auto* ln = static_cast<const TubeCAD::Model::SketchLine*>(e);
        if (!ln->startPoint() || !ln->endPoint()) return false;
        outU = 0.5 * (ln->startPoint()->x() + ln->endPoint()->x());
        outV = 0.5 * (ln->startPoint()->y() + ln->endPoint()->y());
        return true;
    }
    if (e->type() == T::Point) {
        const auto* pt = static_cast<const TubeCAD::Model::SketchPoint*>(e);
        outU = pt->x(); outV = pt->y();
        return true;
    }
    if (e->type() == T::Circle) {
        const auto* cir = static_cast<const TubeCAD::Model::SketchCircle*>(e);
        if (!cir->center()) return false;
        outU = cir->center()->x() + 0.7071 * cir->radius();
        outV = cir->center()->y() + 0.7071 * cir->radius();
        return true;
    }
    if (e->type() == T::Arc) {
        const auto* arc = static_cast<const TubeCAD::Model::SketchArc*>(e);
        if (!arc->startPoint() || !arc->endPoint()) return false;
        outU = 0.5 * (arc->startPoint()->x() + arc->endPoint()->x());
        outV = 0.5 * (arc->startPoint()->y() + arc->endPoint()->y());
        return true;
    }
    return false;
}

bool glyphAndNameForConstraint(const TubeCAD::Model::SketchConstraintRecord& c, QString& glyph, QString& name)
{
    using CT = TubeCAD::Solver::ConstraintType;
    switch (c.type) {
        case CT::Horizontal:    glyph = QStringLiteral("\u2014"); name = QStringLiteral("Horizontal"); return true;
        case CT::Vertical:      glyph = QStringLiteral("|");      name = QStringLiteral("Vertical"); return true;
        case CT::Perpendicular: glyph = QStringLiteral("\u22A5"); name = QStringLiteral("Perpendicular"); return true;
        case CT::Parallel:      glyph = QStringLiteral("//");     name = QStringLiteral("Parallel"); return true;
        case CT::Equal:         glyph = QStringLiteral("=");      name = QStringLiteral("Equal"); return true;
        case CT::Fixed:         glyph = QStringLiteral("\u2693"); name = QStringLiteral("Fixed"); return true;
        case CT::PointOnLine:
            if (std::abs(c.value - 0.5) < 1e-6) { glyph = QStringLiteral("\u2299M"); name = QStringLiteral("Midpoint"); }
            else { glyph = QStringLiteral("\u25CF"); name = QStringLiteral("Point on Line"); }
            return true;
        case CT::PointOnCircle: glyph = QStringLiteral("\u25CF"); name = QStringLiteral("Point on Curve"); return true;
        case CT::Tangent:       glyph = QStringLiteral("\u25E0"); name = QStringLiteral("Tangent"); return true;
        case CT::Coincident:    glyph = QStringLiteral("\u25CF"); name = QStringLiteral("Coincident"); return true;
        case CT::Concentric:    glyph = QStringLiteral("\u25CE"); name = QStringLiteral("Concentric"); return true;
        case CT::Collinear:     glyph = QStringLiteral("\u2261"); name = QStringLiteral("Collinear"); return true;
        case CT::Symmetric:     glyph = QStringLiteral("\u2AFC"); name = QStringLiteral("Symmetric"); return true;
        default: return false;
    }
}

} // namespace

SketchRelationBadgeOverlay::SketchRelationBadgeOverlay(QWidget* parentViewport)
    : QWidget(parentViewport)
{
    setObjectName(QStringLiteral("SketchRelationBadgeOverlay"));
    // Paint-only transparent overlay; hit-testing happens selectively via parentViewport eventFilter!
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    if (parentViewport) {
        setGeometry(parentViewport->rect());
        parentViewport->installEventFilter(this);
    }
    hide();
}

void SketchRelationBadgeOverlay::applyTheme(bool dark)
{
    m_darkTheme = dark;
    update();
}

void SketchRelationBadgeOverlay::setBadgesVisible(bool visible)
{
    m_badgesVisible = visible;
    if (!visible) hide();
    else if (!m_badges.empty()) { show(); update(); }
}

void SketchRelationBadgeOverlay::clearBadges()
{
    m_badges.clear();
    m_hoveredConstraintId = -1;
    m_selectedConstraintId = -1;
    hide();
}

void SketchRelationBadgeOverlay::refreshFromSketch(const TubeCAD::Model::Sketch& sketch, const Project2DFn& project2D)
{
    m_badges.clear();
    if (!m_badgesVisible || !project2D) {
        hide();
        return;
    }

    const auto& badCids = sketch.conflictingConstraintIds();
    std::unordered_map<int, int> perEntitySlot;

    for (const auto& c : sketch.constraints()) {
        QString glyph, name;
        if (!glyphAndNameForConstraint(c, glyph, name)) continue;
        double u = 0.0, v = 0.0;
        if (!entityAnchor2D(sketch, c.entity1Id, u, v)) continue;
        QPoint sp;
        if (!project2D(u, v, sp)) continue;

        const int slot = perEntitySlot[c.entity1Id]++;
        const QPoint offsetPos = sp + QPoint((slot % 3) * 21 - 9, -18 - (slot / 3) * 19);

        BadgeItem item;
        item.constraintId = c.id;
        if (c.entity1Id > 0) item.entityIds.push_back(c.entity1Id);
        if (c.entity2Id > 0) item.entityIds.push_back(c.entity2Id);
        if (c.entity3Id > 0) item.entityIds.push_back(c.entity3Id);
        item.hitRect = QRect(offsetPos.x() - 10, offsetPos.y() - 9, 20, 18);
        item.glyph = glyph;
        item.conflicting = std::binary_search(badCids.begin(), badCids.end(), c.id);
        item.tooltip = item.conflicting
            ? QStringLiteral("%1 (#%2 — Conflict!) — Click & press Delete to remove").arg(name).arg(c.id)
            : QStringLiteral("%1 (#%2) — Click & press Delete to remove").arg(name).arg(c.id);
        m_badges.push_back(std::move(item));
    }

    if (m_selectedConstraintId > 0 && !findBadgeById(m_selectedConstraintId)) m_selectedConstraintId = -1;
    if (m_hoveredConstraintId > 0 && !findBadgeById(m_hoveredConstraintId)) m_hoveredConstraintId = -1;

    if (parentWidget()) setGeometry(parentWidget()->rect());
    if (!m_badges.empty()) {
        show();
        raise();
        update();
    } else {
        hide();
    }
}

const SketchRelationBadgeOverlay::BadgeItem* SketchRelationBadgeOverlay::findBadgeById(int constraintId) const
{
    for (const auto& b : m_badges) {
        if (b.constraintId == constraintId) return &b;
    }
    return nullptr;
}

int SketchRelationBadgeOverlay::hitTestConstraintAt(const QPoint& qtLocalPos) const
{
    if (!m_badgesVisible) return -1;
    for (auto it = m_badges.rbegin(); it != m_badges.rend(); ++it) {
        if (it->hitRect.adjusted(-2, -2, 2, 2).contains(qtLocalPos)) return it->constraintId;
    }
    return -1;
}

QRect SketchRelationBadgeOverlay::badgeRectForConstraint(int constraintId) const
{
    if (const auto* b = findBadgeById(constraintId)) return b->hitRect;
    return QRect();
}

bool SketchRelationBadgeOverlay::selectConstraint(int constraintId)
{
    if (constraintId < 0) {
        if (m_selectedConstraintId != -1) {
            m_selectedConstraintId = -1;
            update();
        }
        return false;
    }
    const auto* b = findBadgeById(constraintId);
    if (!b) return false;
    m_selectedConstraintId = constraintId;
    update();
    emit badgeSelected(b->constraintId, b->entityIds);
    return true;
}

bool SketchRelationBadgeOverlay::triggerDeleteSelected()
{
    if (m_selectedConstraintId <= 0) return false;
    const int cid = m_selectedConstraintId;
    m_selectedConstraintId = -1;
    update();
    emit deleteConstraintRequested(cid);
    return true;
}

void SketchRelationBadgeOverlay::paintEvent(QPaintEvent*)
{
    if (!m_badgesVisible || m_badges.empty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (QWidget* par = parentWidget()) {
        QRegion clipReg(rect());
        for (QObject* ch : par->children()) {
            auto* w = qobject_cast<QWidget*>(ch);
            if (w && w != this && !w->isHidden() && !w->testAttribute(Qt::WA_TransparentForMouseEvents)) {
                clipReg -= w->geometry();
            }
        }
        p.setClipRegion(clipReg);
    }

    QFont f = font();
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);

    for (const auto& b : m_badges) {
        const bool isSel = (b.constraintId == m_selectedConstraintId);
        const bool isHov = (!isSel && b.constraintId == m_hoveredConstraintId);

        QColor borderCol = b.conflicting ? QColor(220, 38, 38, 245) : QColor(22, 163, 74, 235);
        QColor fillCol = b.conflicting ? QColor(254, 226, 226, 246) : QColor(220, 252, 231, 240);
        QColor txtCol = b.conflicting ? QColor(153, 27, 27) : QColor(20, 83, 45);
        double penW = b.conflicting ? 1.6 : 1.3;

        if (isSel) {
            borderCol = QColor(37, 99, 235, 255);
            fillCol = QColor(219, 234, 254, 250);
            txtCol = QColor(30, 58, 138);
            penW = 2.2;
        } else if (isHov) {
            borderCol = QColor(249, 115, 22, 255);
            fillCol = QColor(255, 237, 213, 250);
            txtCol = QColor(154, 52, 18);
            penW = 1.9;
        }

        p.setPen(QPen(borderCol, penW));
        p.setBrush(fillCol);
        p.drawRoundedRect(QRectF(b.hitRect), 4.0, 4.0);
        p.setPen(txtCol);
        p.drawText(b.hitRect, Qt::AlignCenter, b.glyph);
    }
}

bool SketchRelationBadgeOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != parentWidget() || !event) return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::Resize) {
        setGeometry(parentWidget()->rect());
        return false;
    }

    if (!m_badgesVisible || m_badges.empty()) return false;

    if (event->type() == QEvent::MouseMove) {
        const auto* me = static_cast<const QMouseEvent*>(event);
        const QPoint pt = me->position().toPoint();
        const int hit = hitTestConstraintAt(pt);
        if (hit != m_hoveredConstraintId) {
            m_hoveredConstraintId = hit;
            update();
            if (const auto* b = findBadgeById(hit)) {
                QToolTip::showText(parentWidget()->mapToGlobal(pt), b->tooltip, parentWidget());
                emit badgeHovered(b->constraintId, b->entityIds);
            } else {
                QToolTip::hideText();
                emit badgeHovered(-1, {});
            }
        }
        return false; // Never block VTK mouse move
    }

    if (event->type() == QEvent::MouseButtonPress) {
        const auto* me = static_cast<const QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            const int hit = hitTestConstraintAt(me->position().toPoint());
            if (hit > 0) {
                selectConstraint(hit);
                return true; // Consume ONLY clicks directly on a badge!
            }
            if (m_selectedConstraintId > 0) {
                selectConstraint(-1);
            }
        }
        return false;
    }

    if (event->type() == QEvent::KeyPress && m_selectedConstraintId > 0) {
        const auto* ke = static_cast<const QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace) {
            return triggerDeleteSelected();
        }
        if (ke->key() == Qt::Key_Escape) {
            selectConstraint(-1);
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}
