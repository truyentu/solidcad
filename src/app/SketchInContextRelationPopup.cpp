// src/app/SketchInContextRelationPopup.cpp
// Floating contextual relation toolbar near cursor with 1366x768 clamp, card avoidance & 120px auto-hide.
#include "SketchInContextRelationPopup.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QWidget>

#include <algorithm>
#include <cmath>

SketchInContextRelationPopup::SketchInContextRelationPopup(QWidget* parentViewport)
    : QFrame(parentViewport)
{
    setObjectName(QStringLiteral("SketchInContextRelationPopup"));
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_StyledBackground, true);
    hide();

    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(6, 5, 6, 5);
    m_layout->setSpacing(4);
    applyTheme(false);
}

void SketchInContextRelationPopup::applyTheme(bool dark)
{
    m_darkTheme = dark;
    const QString bg = dark ? QStringLiteral("rgba(20, 28, 42, 242)") : QStringLiteral("rgba(255, 255, 255, 246)");
    const QString border = dark ? QStringLiteral("#38BDF8") : QStringLiteral("#2563EB");
    const QString btnBg = dark ? QStringLiteral("#1E293B") : QStringLiteral("#F1F5F9");
    const QString btnHover = dark ? QStringLiteral("#2563EB") : QStringLiteral("#DBEAFE");
    const QString btnFg = dark ? QStringLiteral("#F8FAFC") : QStringLiteral("#0F172A");
    const QString btnBorder = dark ? QStringLiteral("#334155") : QStringLiteral("#CBD5E1");

    setStyleSheet(QStringLiteral(
        "#SketchInContextRelationPopup { background: %1; border: 1.5px solid %2; border-radius: 9px; }"
        "#SketchInContextRelationPopup QPushButton { background: %3; color: %5; border: 1px solid %6; "
        "border-radius: 6px; padding: 3px 7px; font-size: 12px; font-weight: 700; min-width: 28px; min-height: 26px; }"
        "#SketchInContextRelationPopup QPushButton:hover { background: %4; border-color: %2; }")
        .arg(bg, border, btnBg, btnHover, btnFg, btnBorder));
}

void SketchInContextRelationPopup::showNear(const QPoint& anchorLocalPos,
                                            const std::vector<TubeCAD::Model::RelationOption>& options,
                                            const QRect& avoidRect)
{
    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete item;
    }
    m_optionCount = 0;

    if (options.empty()) {
        hide();
        return;
    }

    for (const auto& opt : options) {
        auto* btn = new QPushButton(opt.glyph, this);
        btn->setObjectName(QStringLiteral("RelBtn_%1").arg(opt.id));
        btn->setToolTip(QStringLiteral("%1 — %2").arg(opt.label, opt.tooltip));
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedSize(34, 30);
        const auto kind = opt.kind;
        connect(btn, &QPushButton::clicked, this, [this, kind]() {
            hide();
            emit relationTriggered(kind);
        });
        m_layout->addWidget(btn);
        btn->show();
        ++m_optionCount;
    }

    m_layout->invalidate();
    m_layout->activate();
    const QSize targetSz = m_layout->totalSizeHint().expandedTo(QSize(m_optionCount * 38 + 12, 40));
    resize(targetSz);
    const QRect targetRc = computeClampedGeometry(anchorLocalPos, avoidRect);
    setGeometry(targetRc);
    show();
    raise();
}

void SketchInContextRelationPopup::dismiss()
{
    hide();
}

QRect SketchInContextRelationPopup::computeClampedGeometry(const QPoint& anchorLocalPos, const QRect& avoidRect) const
{
    const QSize layoutSz = m_layout ? m_layout->totalSizeHint() : QSize();
    const QSize minFallback(std::max(1, m_optionCount) * 38 + 12, 40);
    const QSize sz = sizeHint().expandedTo(layoutSz).expandedTo(minFallback);
    const int margin = 10;
    const QRect bounds = parentWidget() ? parentWidget()->rect().adjusted(margin, margin, -margin, -margin)
                                        : QRect(0, 0, 1366, 768);

    auto clampRect = [&](QPoint topLeft) -> QRect {
        const int maxX = std::max(bounds.left(), bounds.right() - sz.width() + 1);
        const int maxY = std::max(bounds.top(), bounds.bottom() - sz.height() + 1);
        const int cx = std::clamp(topLeft.x(), bounds.left(), maxX);
        const int cy = std::clamp(topLeft.y(), bounds.top(), maxY);
        return QRect(QPoint(cx, cy), sz);
    };

    // Primary placement: slightly above-right of cursor
    QRect rc = clampRect(QPoint(anchorLocalPos.x() + 14, anchorLocalPos.y() - sz.height() - 12));
    if (avoidRect.isValid() && !avoidRect.isEmpty() && rc.intersects(avoidRect)) {
        const QPoint candidates[4] = {
            QPoint(avoidRect.left() - sz.width() - 10, anchorLocalPos.y() - sz.height() / 2),
            QPoint(avoidRect.right() + 10, anchorLocalPos.y() - sz.height() / 2),
            QPoint(anchorLocalPos.x() - sz.width() / 2, avoidRect.bottom() + 10),
            QPoint(anchorLocalPos.x() - sz.width() / 2, avoidRect.top() - sz.height() - 10)
        };
        for (const QPoint& cand : candidates) {
            const QRect tryRc = clampRect(cand);
            if (!tryRc.intersects(avoidRect)) {
                rc = tryRc;
                break;
            }
        }
    }
    return rc;
}

bool SketchInContextRelationPopup::shouldAutoHideForCursor(const QPoint& cursorLocalPos, int thresholdPx) const
{
    if (!isVisible()) return false;
    const QRect rc = geometry();
    if (rc.contains(cursorLocalPos)) return false;
    const int dx = (cursorLocalPos.x() < rc.left()) ? (rc.left() - cursorLocalPos.x())
                 : (cursorLocalPos.x() > rc.right() ? (cursorLocalPos.x() - rc.right()) : 0);
    const int dy = (cursorLocalPos.y() < rc.top()) ? (rc.top() - cursorLocalPos.y())
                 : (cursorLocalPos.y() > rc.bottom() ? (cursorLocalPos.y() - rc.bottom()) : 0);
    return std::hypot(static_cast<double>(dx), static_cast<double>(dy)) > static_cast<double>(thresholdPx);
}
