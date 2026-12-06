// libs/TubeCAD.UI/src/Widgets/Instant3DRulerOverlay.cpp
// INS-SW-05 F03 & Wave 2: Safe-viewport clamped Instant3D live dual-handle ruler & Direct Keyboard Quick-Edit pill.
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {

QString formatInstant3DPillText(const QString& label, double value, const QString& unitSuffix)
{
    QString tag = label.trimmed();
    if (tag.isEmpty() || tag.compare(QLatin1String("Depth"), Qt::CaseInsensitive) == 0 ||
        tag.compare(QLatin1String("Distance"), Qt::CaseInsensitive) == 0 ||
        tag.compare(QLatin1String("Extrude"), Qt::CaseInsensitive) == 0) {
        tag = QStringLiteral("D1");
    } else if (tag.compare(QLatin1String("Radius"), Qt::CaseInsensitive) == 0 ||
               tag.compare(QLatin1String("Fillet"), Qt::CaseInsensitive) == 0) {
        tag = QStringLiteral("R");
    } else if (tag.compare(QLatin1String("Angle"), Qt::CaseInsensitive) == 0 ||
               tag.compare(QLatin1String("Revolve"), Qt::CaseInsensitive) == 0) {
        tag = QStringLiteral("A");
    }
    if (unitSuffix == QStringLiteral("°") || unitSuffix == QLatin1String("deg")) {
        return QStringLiteral("%1 \u00B7 %2\u00B0").arg(tag).arg(value, 0, 'f', 1);
    }
    const QString unit = unitSuffix.isEmpty() ? QStringLiteral("mm") : unitSuffix;
    return QStringLiteral("%1 \u00B7 %2 %3").arg(tag).arg(value, 0, 'f', 1).arg(unit);
}

void computeSingleRulerLayout(
    const QPoint& rawBase, const QPoint& rawTip, const QString& pillText, const QFont& pillFont,
    const QRect& safe, const QRect& cubeRect, const std::vector<QRect>& obstacles,
    QPoint& outBase, QPoint& outTip, QPoint& outEnd, QRect& outBounds, QRect& outPill)
{
    const QPointF rawVec(rawTip - rawBase);
    const double rawLen = std::hypot(rawVec.x(), rawVec.y());
    const QPointF dir = (rawLen >= 6.0) ? (rawVec / rawLen) : QPointF(0.0, -1.0);
    const QRect inner = safe.adjusted(10, 10, -10, -10);

    double L = std::clamp(rawLen >= 6.0 ? rawLen : 48.0, 28.0, std::max(34.0, 0.42 * inner.height()));
    double R = std::clamp(std::max(L + 36.0, 104.0), 46.0, std::max(50.0, 0.72 * std::min(inner.width(), inner.height()) + 28.0));

    auto nudgeBaseOutOfCube = [&](QPointF& pt) {
        if (!cubeRect.isValid() || !cubeRect.contains(pt.toPoint())) return;
        if (cubeRect.right() + 14 <= inner.right()) pt.setX(cubeRect.right() + 14);
        else if (cubeRect.bottom() + 14 <= inner.bottom()) pt.setY(cubeRect.bottom() + 14);
    };

    QPointF B(std::clamp<double>(rawBase.x(), inner.left(), inner.right()),
              std::clamp<double>(rawBase.y(), inner.top(), inner.bottom()));
    nudgeBaseOutOfCube(B);

    const QPointF tryEnd = B + dir * R;
    if (tryEnd.x() < inner.left()) B.rx() += (inner.left() - tryEnd.x());
    else if (tryEnd.x() > inner.right()) B.rx() -= (tryEnd.x() - inner.right());
    if (tryEnd.y() < inner.top()) B.ry() += (inner.top() - tryEnd.y());
    else if (tryEnd.y() > inner.bottom()) B.ry() -= (tryEnd.y() - inner.bottom());

    B.setX(std::clamp<double>(B.x(), inner.left(), inner.right()));
    B.setY(std::clamp<double>(B.y(), inner.top(), inner.bottom()));
    nudgeBaseOutOfCube(B);

    double maxRay = R;
    if (dir.x() > 1e-6) maxRay = std::min(maxRay, (inner.right() - B.x()) / dir.x());
    else if (dir.x() < -1e-6) maxRay = std::min(maxRay, (inner.left() - B.x()) / dir.x());
    if (dir.y() > 1e-6) maxRay = std::min(maxRay, (inner.bottom() - B.y()) / dir.y());
    else if (dir.y() < -1e-6) maxRay = std::min(maxRay, (inner.top() - B.y()) / dir.y());

    R = std::max(26.0, maxRay);
    L = std::clamp(L, 16.0, std::max(16.0, R - 12.0));
    const QPointF T = B + dir * L, E = B + dir * R;
    outBase = B.toPoint(); outTip = T.toPoint(); outEnd = E.toPoint();
    outBounds = QRect(QPoint(std::min({outBase.x(), outTip.x(), outEnd.x()}) - 8,
                             std::min({outBase.y(), outTip.y(), outEnd.y()}) - 8),
                      QPoint(std::max({outBase.x(), outTip.x(), outEnd.x()}) + 8,
                             std::max({outBase.y(), outTip.y(), outEnd.y()}) + 8));

    const int pw = std::min(std::max(80, safe.width()), QFontMetrics(pillFont).horizontalAdvance(pillText) + 18), ph = 24;
    int px = static_cast<int>(std::lround(T.x() + 14));
    if (px + pw > safe.right()) px = static_cast<int>(std::lround(std::min(B.x(), T.x()) - 14 - pw));
    px = std::clamp(px, safe.left(), std::max(safe.left(), safe.right() - pw));
    int py = std::clamp(static_cast<int>(std::lround(T.y() - ph / 2.0)), safe.top(), std::max(safe.top(), safe.bottom() - ph));
    if (cubeRect.isValid() && QRect(px, py, pw, ph).intersects(cubeRect)) {
        if (cubeRect.right() + 10 + pw <= safe.right()) px = cubeRect.right() + 10;
        else py = std::clamp(cubeRect.bottom() + 8, safe.top(), std::max(safe.top(), safe.bottom() - ph));
    }
    for (const QRect& obs : obstacles) {
        if (QRect(px, py, pw, ph).intersects(obs)) {
            if (obs.bottom() + 8 + ph <= safe.bottom()) py = obs.bottom() + 8;
            else if (obs.top() - ph - 8 >= safe.top()) py = obs.top() - ph - 8;
            else if (obs.left() - pw - 8 >= safe.left()) px = obs.left() - pw - 8;
        }
    }
    outPill = QRect(px, py, pw, ph);
}

void paintSingleRulerAndPill(
    QPainter& p, const QPoint& basePx, const QPoint& tipPx, const QPoint& endPx,
    const QRect& pillRect, const QString& pillText, const QFont& pillFont,
    bool dragging, bool isSecondary, bool darkTheme)
{
    const QPointF B(basePx), T(tipPx), rulerEnd(endPx);
    QPointF dir = rulerEnd - B;
    const double len = std::hypot(dir.x(), dir.y());
    if (len < 8.0) return;
    dir /= len;
    const QPointF perp(-dir.y(), dir.x());

    p.setPen(QPen(darkTheme ? QColor(15, 23, 42, 190) : QColor(248, 250, 252, 200), 4.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(B, rulerEnd);
    p.setPen(QPen(QColor(217, 119, 6, 225), 1.6));
    p.drawLine(B, rulerEnd);

    for (int k = 0; k <= 6; ++k) {
        const QPointF tp = B + (rulerEnd - B) * (static_cast<double>(k) / 6.0);
        const double tickHalf = (k % 2 == 0) ? 6.5 : 3.5;
        p.setPen(QPen(darkTheme ? QColor(254, 240, 138, 220) : QColor(180, 83, 9, 210), (k % 2 == 0) ? 1.5 : 1.0));
        p.drawLine(tp - perp * tickHalf, tp + perp * tickHalf);
    }

    const QColor shaftCol = dragging
        ? QColor(245, 158, 11)
        : (isSecondary ? QColor(56, 189, 248) : QColor(37, 99, 235));
    p.setPen(QPen(shaftCol, 3.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(B, T);

    QPainterPath head;
    head.moveTo(T + dir * 7.0);
    head.lineTo(T - dir * 10.0 + perp * 6.5);
    head.lineTo(T - dir * 10.0 - perp * 6.5);
    head.closeSubpath();
    p.setPen(QPen(QColor(255, 255, 255), 1.2));
    p.setBrush(shaftCol);
    p.drawPath(head);

    p.setFont(pillFont);
    if (darkTheme) {
        p.setPen(QPen(isSecondary ? QColor(56, 189, 248) : QColor(245, 158, 11), 1.4));
        p.setBrush(QColor(15, 23, 42, 238));
        p.drawRoundedRect(pillRect, 6.0, 6.0);
        p.setPen(QColor(248, 250, 252));
    } else {
        p.setPen(QPen(isSecondary ? QColor(2, 132, 199) : QColor(37, 99, 235), 1.4));
        p.setBrush(QColor(255, 255, 255, 242));
        p.drawRoundedRect(pillRect, 6.0, 6.0);
        p.setPen(QColor(15, 23, 42));
    }
    p.drawText(pillRect, Qt::AlignCenter,
               QFontMetrics(pillFont).elidedText(pillText, Qt::ElideMiddle, std::max(24, pillRect.width() - 10)));
}

QString quickEditNormalQss(bool darkTheme)
{
    if (darkTheme) {
        return QStringLiteral(
            "QLineEdit#swInstant3DQuickEdit { background:#0F172A; color:#F8FAFC; border:2px solid #F59E0B;"
            " border-radius:6px; padding:2px 8px; font-weight:800; font-size:12px; selection-background-color:#2563EB; }");
    }
    return QStringLiteral(
        "QLineEdit#swInstant3DQuickEdit { background:#FFFFFF; color:#0F172A; border:2px solid #2563EB;"
        " border-radius:6px; padding:2px 8px; font-weight:800; font-size:12px; selection-background-color:#2563EB; selection-color:#FFFFFF; }");
}

const QString& quickEditErrorQss()
{
    static const QString s = QStringLiteral(
        "QLineEdit#swInstant3DQuickEdit { background:#7F1D1D; color:#FECACA; border:2px solid #EF4444;"
        " border-radius:6px; padding:2px 8px; font-weight:800; font-size:12px; }");
    return s;
}

} // namespace

Instant3DRulerOverlay::Instant3DRulerOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SolidWorksInstant3DRulerOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();
}

Instant3DRulerOverlay::~Instant3DRulerOverlay()
{
    if (m_inlineEdit) m_inlineEdit->deleteLater();
}

void Instant3DRulerOverlay::setSafeViewportRect(const QRect& safeRect)
{
    m_explicitSafeRect = safeRect;
    if (m_active) { recomputeLayout(); update(); }
}

void Instant3DRulerOverlay::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (m_inlineEdit && m_editingInline) m_inlineEdit->setStyleSheet(quickEditNormalQss(m_dark));
    if (m_active) update();
}

QRect Instant3DRulerOverlay::effectiveSafeRect() const
{
    const int w = std::max(120, width()), h = std::max(120, height());
    int sL = 14, sT = std::min(56, h / 4), sR = w - 14, sB = h - 16;
    if (m_explicitSafeRect.isValid()) {
        sL = std::max(sL, m_explicitSafeRect.left());  sT = std::max(sT, m_explicitSafeRect.top());
        sR = std::min(sR, m_explicitSafeRect.right()); sB = std::min(sB, m_explicitSafeRect.bottom());
    }
    if (QWidget* p = parentWidget()) {
        for (QObject* ch : p->children()) {
            auto* sw = qobject_cast<QWidget*>(ch);
            if (!sw || sw == this || sw->isHidden()) continue;
            if (qobject_cast<FloatingCommandCard*>(sw)) {
                if (sw->geometry().center().x() < w / 2) {
                    sL = std::max(sL, sw->geometry().right() + 14);
                } else {
                    sR = std::min(sR, sw->geometry().left() - 16);
                }
            } else if (qobject_cast<ViewportHudOverlay*>(sw) ||
                       qobject_cast<ConfirmationCornerWidget*>(sw) ||
                       sw->objectName() == QLatin1String("HeadsUpViewPillV2")) {
                sT = std::max(sT, sw->geometry().bottom() + 10);
            }
        }
    }
    return QRect(QPoint(sL, sT), QPoint(std::max(sL + 48, sR), std::max(sT + 56, sB)));
}

void Instant3DRulerOverlay::setHandleState(
    const QPoint& baseScreenPx, const QPoint& tipScreenPx,
    double currentValueMm, const QString& featureLabel, bool dragging,
    const QString& unitSuffix)
{
    if (QWidget* p = parentWidget(); p && p->width() > 160 && p->height() > 120) setGeometry(p->rect());
    m_active = true; m_dragging = dragging;
    m_basePx = baseScreenPx; m_tipPx = tipScreenPx;
    m_valueMm = currentValueMm; m_label = featureLabel;
    m_unitSuffix = unitSuffix.isEmpty() ? QStringLiteral("mm") : unitSuffix;
    recomputeLayout();
    if (m_editingInline) repositionInlineEdit();
    show();
    update();
}

void Instant3DRulerOverlay::setSecondaryHandleState(
    const QPoint& baseScreenPx, const QPoint& tipScreenPx,
    double currentValue, const QString& featureLabel, bool dragging,
    const QString& unitSuffix)
{
    if (QWidget* p = parentWidget(); p && p->width() > 160 && p->height() > 120) setGeometry(p->rect());
    m_secActive = true; m_secDragging = dragging;
    m_secBasePx = baseScreenPx; m_secTipPx = tipScreenPx;
    m_secValue = currentValue; m_secLabel = featureLabel;
    m_secUnitSuffix = unitSuffix.isEmpty() ? QStringLiteral("mm") : unitSuffix;
    recomputeLayout();
    if (m_editingInline) repositionInlineEdit();
    if (m_active) { show(); update(); }
}

void Instant3DRulerOverlay::clearSecondaryHandle()
{
    m_secActive = false; m_secDragging = false;
    m_secLastPillRect = QRect();
    if (m_editingInline && m_editingSecondary) cancelInlineEdit();
}

void Instant3DRulerOverlay::clearHandle()
{
    cancelInlineEdit();
    m_active = false; m_dragging = false;
    clearSecondaryHandle();
    m_paintedRulerBounds = QRect(); m_lastPillRect = QRect();
    hide();
}

void Instant3DRulerOverlay::beginInlineEdit(bool secondary, const QString& initialText)
{
    if (!m_active) return;
    const bool useSec = secondary && m_secActive;
    QWidget* host = parentWidget() ? parentWidget() : this;
    if (!m_inlineEdit || m_inlineEdit->parentWidget() != host) {
        if (m_inlineEdit) m_inlineEdit->deleteLater();
        m_inlineEdit = new QLineEdit(host);
        m_inlineEdit->setObjectName(QStringLiteral("swInstant3DQuickEdit"));
        m_inlineEdit->setAlignment(Qt::AlignCenter);
        m_inlineEdit->installEventFilter(this);
    }

    m_editingInline = true;
    m_editingSecondary = useSec;
    m_inlineEdit->setStyleSheet(quickEditNormalQss(m_dark));
    repositionInlineEdit();

    const double curVal = useSec ? m_secValue : m_valueMm;
    if (initialText.isEmpty()) {
        m_inlineEdit->setText(QString::number(curVal, 'f', 1));
        m_inlineEdit->selectAll();
    } else {
        m_inlineEdit->setText(initialText);
        m_inlineEdit->deselect();
        m_inlineEdit->setCursorPosition(initialText.size());
    }
    m_inlineEdit->show();
    m_inlineEdit->raise();
    m_inlineEdit->setFocus(Qt::OtherFocusReason);
}

void Instant3DRulerOverlay::repositionInlineEdit()
{
    if (!m_inlineEdit) return;
    const QRect target = (m_editingSecondary && m_secActive && m_secLastPillRect.isValid())
        ? m_secLastPillRect : m_lastPillRect;
    if (!target.isValid()) return;
    const int w = std::max(108, target.width());
    const int h = std::max(26, target.height() + 2);
    m_inlineEdit->setGeometry(target.x(), target.y() - 1, w, h);
}

bool Instant3DRulerOverlay::commitInlineEdit()
{
    if (!m_editingInline || !m_inlineEdit) return false;
    const QString raw = m_inlineEdit->text().trimmed();
    const QString unit = m_editingSecondary ? m_secUnitSuffix : m_unitSuffix;
    const QString parserUnit = (unit == QStringLiteral("°")) ? QStringLiteral("deg") : unit;

    auto parsed = App::NumericExprParser::evaluateInUnit(raw, parserUnit);
    double val = 0.0;
    bool ok = false;
    if (parsed.has_value() && std::isfinite(*parsed)) {
        val = *parsed;
        ok = true;
    } else {
        val = raw.toDouble(&ok);
        ok = ok && std::isfinite(val);
    }
    if (!ok) {
        m_inlineEdit->setStyleSheet(quickEditErrorQss());
        return false;
    }

    const bool wasSec = m_editingSecondary;
    m_editingInline = false;
    m_inlineEdit->hide();
    if (wasSec) m_secValue = val;
    else m_valueMm = val;
    update();
    emit inlineValueSubmitted(wasSec, val);
    return true;
}

void Instant3DRulerOverlay::cancelInlineEdit()
{
    m_editingInline = false;
    if (m_inlineEdit) m_inlineEdit->hide();
    update();
}

bool Instant3DRulerOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_inlineEdit && m_editingInline && event) {
        if (event->type() == QEvent::ShortcutOverride) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter ||
                ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_Tab) {
                event->accept();
                return true;
            }
        } else if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                commitInlineEdit();
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                cancelInlineEdit();
                return true;
            }
            if (ke->key() == Qt::Key_Tab) {
                const bool nextSec = !m_editingSecondary;
                if (commitInlineEdit() && m_secActive) {
                    beginInlineEdit(nextSec);
                }
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            cancelInlineEdit();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Instant3DRulerOverlay::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_active) { recomputeLayout(); if (m_editingInline) repositionInlineEdit(); }
}

bool Instant3DRulerOverlay::hitTestPillOnly(const QPoint& posInParent, bool* outIsSecondary) const
{
    if (!m_active || !isVisible()) return false;
    if (m_lastPillRect.adjusted(-3, -3, 3, 3).contains(posInParent)) {
        if (outIsSecondary) *outIsSecondary = false;
        return true;
    }
    if (m_secActive && m_secLastPillRect.adjusted(-3, -3, 3, 3).contains(posInParent)) {
        if (outIsSecondary) *outIsSecondary = true;
        return true;
    }
    return false;
}

bool Instant3DRulerOverlay::hitTestHandle(const QPoint& posInParent, int radiusPx) const
{
    if (!m_active || !isVisible()) return false;
    return std::hypot(posInParent.x() - m_paintedTipPx.x(), posInParent.y() - m_paintedTipPx.y()) <= static_cast<double>(radiusPx) ||
           m_lastPillRect.adjusted(-4, -4, 4, 4).contains(posInParent);
}

bool Instant3DRulerOverlay::hitTestSecondaryHandle(const QPoint& posInParent, int radiusPx) const
{
    if (!m_active || !m_secActive || !isVisible()) return false;
    return std::hypot(posInParent.x() - m_secPaintedTipPx.x(), posInParent.y() - m_secPaintedTipPx.y()) <= static_cast<double>(radiusPx) ||
           m_secLastPillRect.adjusted(-4, -4, 4, 4).contains(posInParent);
}

void Instant3DRulerOverlay::recomputeLayout()
{
    const QRect safe = effectiveSafeRect();
    QRect cubeRect;
    std::vector<QRect> popupObstacles;
    if (QWidget* p = parentWidget()) {
        for (QObject* ch : p->children()) {
            auto* sw = qobject_cast<QWidget*>(ch);
            if (!sw || sw == this || sw == m_inlineEdit || sw->isHidden()) continue;
            if (qobject_cast<ViewCubeOverlayWidget*>(sw)) {
                cubeRect = sw->geometry().adjusted(-8, -8, 10, 10);
            } else if (qobject_cast<SelectOtherPopup*>(sw) ||
                       qobject_cast<SelectionBreadcrumbBar*>(sw) ||
                       sw->objectName() == QLatin1String("swPlaneContextToolbar") ||
                       sw->objectName() == QLatin1String("PlaneContextToolbar")) {
                popupObstacles.push_back(sw->geometry().adjusted(-6, -6, 6, 6));
            }
        }
    }

    QFont pillFont = font(); pillFont.setPixelSize(11); pillFont.setBold(true);
    const QString primaryTxt = formatInstant3DPillText(m_label, m_valueMm, m_unitSuffix);
    computeSingleRulerLayout(m_basePx, m_tipPx, primaryTxt, pillFont, safe, cubeRect, popupObstacles,
                             m_paintedBasePx, m_paintedTipPx, m_paintedRulerEndPx, m_paintedRulerBounds, m_lastPillRect);

    if (m_secActive) {
        std::vector<QRect> secObs = popupObstacles;
        secObs.push_back(m_lastPillRect.adjusted(-6, -6, 6, 6));
        QRect secBounds;
        const QString secTxt = formatInstant3DPillText(m_secLabel, m_secValue, m_secUnitSuffix);
        computeSingleRulerLayout(m_secBasePx, m_secTipPx, secTxt, pillFont, safe, cubeRect, secObs,
                                 m_secPaintedBasePx, m_secPaintedTipPx, m_secPaintedRulerEndPx, secBounds, m_secLastPillRect);
        m_paintedRulerBounds = m_paintedRulerBounds.united(secBounds);
    }
}

void Instant3DRulerOverlay::paintEvent(QPaintEvent*)
{
    if (!m_active) return;
    recomputeLayout();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (QWidget* par = parentWidget()) {
        QRegion clipReg(rect());
        for (QObject* ch : par->children()) {
            auto* w = qobject_cast<QWidget*>(ch);
            if (!w || w == this || w == m_inlineEdit || w->isHidden()) continue;
            if (qobject_cast<SpacebarOrientationOverlay*>(w) != nullptr) continue;
            if (!w->testAttribute(Qt::WA_TransparentForMouseEvents) ||
                qobject_cast<MouseGestureWheelOverlay*>(w) != nullptr) {
                clipReg -= w->geometry();
            }
        }
        p.setClipRegion(clipReg);
    }

    QFont pillFont = font(); pillFont.setPixelSize(11); pillFont.setBold(true);
    if (m_secActive) {
        paintSingleRulerAndPill(p, m_secPaintedBasePx, m_secPaintedTipPx, m_secPaintedRulerEndPx,
                                m_secLastPillRect, formatInstant3DPillText(m_secLabel, m_secValue, m_secUnitSuffix),
                                pillFont, m_secDragging, true, m_dark);
    }
    paintSingleRulerAndPill(p, m_paintedBasePx, m_paintedTipPx, m_paintedRulerEndPx,
                            m_lastPillRect, formatInstant3DPillText(m_label, m_valueMm, m_unitSuffix),
                            pillFont, m_dragging, false, m_dark);
}

} // namespace TubeCAD::UI
