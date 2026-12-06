// libs/TubeCAD.UI/src/Widgets/SheetFlatPatternCanvas2D.cpp
#include <TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h>

#include <QColor>
#include <QFont>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {

double distPointToSegment(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 <= 1e-9) return std::hypot(p.x() - a.x(), p.y() - a.y());
    const double t = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2, 0.0, 1.0);
    const QPointF proj = a + ab * t;
    return std::hypot(p.x() - proj.x(), p.y() - proj.y());
}

} // namespace

SheetFlatPatternCanvas2D::SheetFlatPatternCanvas2D(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SheetFlatPatternCanvas2D"));
    setMinimumSize(260, 190);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
}

void SheetFlatPatternCanvas2D::setFlatPatternData(const FlatPatternCanvasData& data)
{
    m_data = data;
    update();
}

void SheetFlatPatternCanvas2D::setSelectedBendId(int bendId)
{
    if (m_selectedBendId == bendId) return;
    m_selectedBendId = bendId;
    update();
}

void SheetFlatPatternCanvas2D::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    update();
}

void SheetFlatPatternCanvas2D::resetView()
{
    m_zoom = 1.0;
    m_panOffsetPx = QPointF(0.0, 0.0);
    update();
}

void SheetFlatPatternCanvas2D::focusPoint2D(const QPointF& ptMm)
{
    if (!m_data.valid) return;
    m_zoom = 1.85;
    const double scale = computeFitScale() * m_zoom;
    const QPointF centerW(0.5 * (m_data.minX + m_data.maxX), 0.5 * (m_data.minY + m_data.maxY));
    m_panOffsetPx = QPointF(-(ptMm.x() - centerW.x()) * scale, (ptMm.y() - centerW.y()) * scale);
    update();
}

double SheetFlatPatternCanvas2D::computeFitScale() const
{
    const double w = std::max(1.0, m_data.maxX - m_data.minX);
    const double h = std::max(1.0, m_data.maxY - m_data.minY);
    const double availW = std::max(40.0, static_cast<double>(width()) - 68.0);
    const double availH = std::max(40.0, static_cast<double>(height()) - 64.0);
    return std::min(availW / w, availH / h);
}

QPointF SheetFlatPatternCanvas2D::worldToScreen(const QPointF& worldMm) const
{
    const double scale = computeFitScale() * m_zoom;
    const QPointF centerW(0.5 * (m_data.minX + m_data.maxX), 0.5 * (m_data.minY + m_data.maxY));
    const QPointF centerS(0.5 * width(), 0.5 * height() + 4.0);
    return QPointF(
        centerS.x() + (worldMm.x() - centerW.x()) * scale + m_panOffsetPx.x(),
        centerS.y() - (worldMm.y() - centerW.y()) * scale + m_panOffsetPx.y());
}

QPointF SheetFlatPatternCanvas2D::screenToWorld(const QPointF& screenPx) const
{
    const double scale = std::max(1e-6, computeFitScale() * m_zoom);
    const QPointF centerW(0.5 * (m_data.minX + m_data.maxX), 0.5 * (m_data.minY + m_data.maxY));
    const QPointF centerS(0.5 * width(), 0.5 * height() + 4.0);
    return QPointF(
        centerW.x() + (screenPx.x() - centerS.x() - m_panOffsetPx.x()) / scale,
        centerW.y() - (screenPx.y() - centerS.y() - m_panOffsetPx.y()) / scale);
}

int SheetFlatPatternCanvas2D::hitTestBendLine(const QPointF& screenPx) const
{
    int bestId = -1;
    double bestDist = 10.0;
    for (const auto& bl : m_data.bendLines) {
        const double d = distPointToSegment(screenPx, worldToScreen(bl.p0), worldToScreen(bl.p1));
        if (d < bestDist) {
            bestDist = d;
            bestId = bl.bendId;
        }
    }
    return bestId;
}

int SheetFlatPatternCanvas2D::hitTestDfmMarker(const QPointF& screenPx) const
{
    for (const auto& mk : m_data.dfmMarkers) {
        const QPointF c = worldToScreen(mk.posMm);
        if (std::hypot(screenPx.x() - c.x(), screenPx.y() - c.y()) <= 14.0) {
            return mk.violationIndex;
        }
    }
    return -1;
}

void SheetFlatPatternCanvas2D::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor bg = m_darkTheme ? QColor(QStringLiteral("#0F172A")) : QColor(QStringLiteral("#FFFFFF"));
    const QColor gridCol = m_darkTheme ? QColor(30, 41, 59, 140) : QColor(226, 232, 240, 160);
    const QColor outerCol = m_darkTheme ? QColor(QStringLiteral("#E2E8F0")) : QColor(QStringLiteral("#0F172A"));
    const QColor innerCol = m_darkTheme ? QColor(QStringLiteral("#38BDF8")) : QColor(QStringLiteral("#0284C7"));
    const QColor upCol = QColor(QStringLiteral("#10B981"));
    const QColor dnCol = m_darkTheme ? QColor(QStringLiteral("#F59E0B")) : QColor(QStringLiteral("#D97706"));
    const QColor etchCol = QColor(QStringLiteral("#D946EF"));
    const QColor mutedCol = m_darkTheme ? QColor(QStringLiteral("#94A3B8")) : QColor(QStringLiteral("#64748B"));

    p.fillRect(rect(), bg);

    // Subtle drafting grid
    p.setPen(QPen(gridCol, 1.0));
    constexpr int kStep = 24;
    for (int x = kStep; x < width(); x += kStep) p.drawLine(x, 0, x, height());
    for (int y = kStep; y < height(); y += kStep) p.drawLine(0, y, width(), y);

    if (!m_data.valid || m_data.outerBoundaryCCW.size() < 3) {
        p.setPen(mutedCol);
        p.drawText(rect(), Qt::AlignCenter,
                   QStringLiteral("Create a Sheet-Metal Body to display Live 1:1 2D Flat Pattern"));
        return;
    }

    // Bounding Box + Grain Direction header
    const QPointF bbTL = worldToScreen(QPointF(m_data.minX, m_data.maxY));
    const QPointF bbBR = worldToScreen(QPointF(m_data.maxX, m_data.minY));
    const QRectF bbRect(bbTL, bbBR);
    QPen bbPen(mutedCol, 1.0, Qt::DashLine);
    p.setPen(bbPen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(bbRect);

    QFont dimFont = font();
    dimFont.setPointSize(8);
    p.setFont(dimFont);
    p.setPen(mutedCol);
    const QString topDim = QStringLiteral("%1 mm (Grain ->)").arg(m_data.blankLengthMm, 0, 'f', 2);
    p.drawText(QRectF(bbRect.left(), bbRect.top() - 18.0, bbRect.width(), 16.0), Qt::AlignCenter, topDim);
    p.save();
    p.translate(bbRect.left() - 12.0, bbRect.center().y());
    p.rotate(-90.0);
    p.drawText(QRectF(-70.0, -8.0, 140.0, 16.0), Qt::AlignCenter,
               QStringLiteral("%1 mm").arg(m_data.blankWidthMm, 0, 'f', 2));
    p.restore();

    // Soft flange fill (turns light red if self-intersecting)
    QPolygonF outerPoly;
    outerPoly.reserve(static_cast<int>(m_data.outerBoundaryCCW.size()));
    for (const auto& pt : m_data.outerBoundaryCCW) outerPoly.append(worldToScreen(pt));

    QColor fillCol = m_data.hasSelfIntersection
        ? QColor(239, 68, 68, m_darkTheme ? 58 : 42)
        : QColor(6, 150, 215, m_darkTheme ? 42 : 28);
    p.setPen(Qt::NoPen);
    p.setBrush(fillCol);
    p.drawPolygon(outerPoly);

    // Subtle flange patch outlines
    if (!m_data.flangePolygons.empty()) {
        p.setPen(QPen(QColor(6, 150, 215, 70), 0.9));
        p.setBrush(Qt::NoBrush);
        for (const auto& fp : m_data.flangePolygons) {
            if (fp.size() < 3) continue;
            QPolygonF poly;
            for (const auto& pt : fp) poly.append(worldToScreen(pt));
            p.drawPolygon(poly);
        }
    }

    // Layer 1: CUT_OUTER
    p.setPen(QPen(outerCol, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(outerPoly);

    // Layer 2: CUT_INNER (holes & slots)
    p.setPen(QPen(innerCol, 1.8));
    p.setBrush(bg);
    for (const auto& hole : m_data.innerCutLoopsCW) {
        if (hole.size() < 3) continue;
        QPolygonF poly;
        for (const auto& pt : hole) poly.append(worldToScreen(pt));
        p.drawPolygon(poly);
    }

    // Layer 5: ETCH (magenta vector strokes)
    p.setPen(QPen(etchCol, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const auto& stroke : m_data.etchPolylines) {
        if (stroke.size() < 2) continue;
        QPolygonF poly;
        for (const auto& pt : stroke) poly.append(worldToScreen(pt));
        p.drawPolyline(poly);
    }

    // Layer 3 & 4: BEND_UP (Green Dash) & BEND_DOWN (Amber DashDot) + 2-way highlight
    for (const auto& bl : m_data.bendLines) {
        const QPointF s0 = worldToScreen(bl.p0);
        const QPointF s1 = worldToScreen(bl.p1);
        const bool isSel = (bl.bendId == m_selectedBendId);

        QColor col = bl.isRip ? QColor(QStringLiteral("#EF4444")) : (bl.isBendUp ? upCol : dnCol);
        Qt::PenStyle st = bl.isRip ? Qt::DotLine : (bl.isBendUp ? Qt::DashLine : Qt::DashDotLine);
        if (isSel) {
            p.setPen(QPen(QColor(6, 150, 215, 110), 6.0, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(s0, s1);
            col = QColor(QStringLiteral("#0696D7"));
            st = Qt::SolidLine;
        }
        p.setPen(QPen(col, isSel ? 2.6 : 1.9, st, Qt::RoundCap));
        p.drawLine(s0, s1);

        const QPointF mid = 0.5 * (s0 + s1);
        const QString lbl = QStringLiteral("B%1 %2 %3\u00B0")
            .arg(bl.bendId)
            .arg(bl.isRip ? QStringLiteral("RIP") : (bl.isBendUp ? QStringLiteral("UP") : QStringLiteral("DN")))
            .arg(bl.angleDeg, 0, 'f', 0);

        if (isSel) {
            const QString pill = QStringLiteral("* %1 R%2").arg(lbl).arg(bl.insideRadiusMm, 0, 'f', 1);
            const QRectF pr(mid.x() - 56.0, mid.y() - 22.0, 112.0, 18.0);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(QStringLiteral("#0284C7")));
            p.drawRoundedRect(pr, 4.0, 4.0);
            p.setPen(Qt::white);
            p.drawText(pr, Qt::AlignCenter, pill);
        } else {
            const QRectF tr(mid.x() - 38.0, mid.y() - 8.0, 76.0, 16.0);
            p.setPen(Qt::NoPen);
            p.setBrush(m_darkTheme ? QColor(15, 23, 42, 210) : QColor(255, 255, 255, 215));
            p.drawRoundedRect(tr, 3.0, 3.0);
            p.setPen(col);
            p.drawText(tr, Qt::AlignCenter, lbl);
        }
    }

    // DFM warning/error rings
    for (const auto& mk : m_data.dfmMarkers) {
        const QPointF c = worldToScreen(mk.posMm);
        const QColor ringCol = mk.isError ? QColor(QStringLiteral("#EF4444")) : QColor(QStringLiteral("#F59E0B"));
        p.setPen(QPen(ringCol, 2.0, Qt::DashLine));
        p.setBrush(QColor(ringCol.red(), ringCol.green(), ringCol.blue(), 36));
        p.drawEllipse(c, 13.0, 13.0);
        p.setPen(QPen(ringCol, 1.8));
        p.drawEllipse(c, 7.0, 7.0);
        if (!mk.shortTag.isEmpty()) {
            const QRectF tr(c.x() + 14.0, c.y() - 9.0, 76.0, 18.0);
            p.setBrush(m_darkTheme ? QColor(127, 29, 29, 220) : QColor(254, 242, 242, 235));
            p.setPen(QPen(ringCol, 1.0));
            p.drawRoundedRect(tr, 3.0, 3.0);
            p.setPen(m_darkTheme ? QColor(QStringLiteral("#FCA5A5")) : QColor(QStringLiteral("#B91C1C")));
            p.drawText(tr, Qt::AlignCenter, mk.shortTag);
        }
    }
}

void SheetFlatPatternCanvas2D::wheelEvent(QWheelEvent* event)
{
    const double factor = (event->angleDelta().y() >= 0) ? 1.15 : (1.0 / 1.15);
    m_zoom = std::clamp(m_zoom * factor, 0.25, 12.0);
    update();
    event->accept();
}

void SheetFlatPatternCanvas2D::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton || event->button() == Qt::RightButton) {
        m_panning = true;
        m_lastMousePos = event->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const QPointF pos = event->position();
        const int hitDfm = hitTestDfmMarker(pos);
        if (hitDfm >= 0) {
            emit dfmMarkerClicked(hitDfm);
            return;
        }
        const int hitBend = hitTestBendLine(pos);
        if (hitBend >= 0) {
            setSelectedBendId(hitBend);
            emit bendLineClicked(hitBend);
            return;
        }
        m_panning = true;
        m_lastMousePos = pos.toPoint();
        setCursor(Qt::ClosedHandCursor);
    }
}

void SheetFlatPatternCanvas2D::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_panning) return;
    const QPoint cur = event->position().toPoint();
    const QPoint delta = cur - m_lastMousePos;
    m_lastMousePos = cur;
    m_panOffsetPx += QPointF(delta.x(), delta.y());
    update();
}

void SheetFlatPatternCanvas2D::mouseReleaseEvent(QMouseEvent*)
{
    if (m_panning) {
        m_panning = false;
        setCursor(Qt::CrossCursor);
    }
}

void SheetFlatPatternCanvas2D::mouseDoubleClickEvent(QMouseEvent*)
{
    resetView();
}

} // namespace TubeCAD::UI
