// libs/TubeCAD.UI/src/Widgets/OnCanvasMiniBar.cpp
#include <TubeCAD/UI/Widgets/OnCanvasMiniBar.h>

#include <QHBoxLayout>
#include <QLayoutItem>
#include <QPushButton>
#include <QSignalBlocker>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

constexpr int kCursorOffsetPx = 24;
constexpr int kEdgeMarginPx = 6;

} // namespace

OnCanvasMiniBar::OnCanvasMiniBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("OnCanvasMiniBar"));
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet(QStringLiteral(
        "#OnCanvasMiniBar { background: rgba(255, 255, 255, 242); "
        "border: 1px solid #CBD5E1; border-radius: 6px; }"
        "#OnCanvasMiniBar QPushButton { border: 1px solid transparent; "
        "border-radius: 4px; padding: 4px 8px; background: #F8FAFC; color: #0F172A; }"
        "#OnCanvasMiniBar QPushButton:hover { background: #E2E8F0; }"
        "#OnCanvasMiniBar QPushButton:checked { background: #E3F4FC; "
        "border-color: #0696D7; color: #0369A1; font-weight: 600; }"));

    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(6, 4, 6, 4);
    m_layout->setSpacing(4);
}

void OnCanvasMiniBar::setActions(const std::vector<MiniBarAction>& actions) {
    clearActions();

    for (const auto& action : actions) {
        auto* button = new QPushButton(action.label, this);
        button->setObjectName(QStringLiteral("miniBar_%1").arg(action.id));
        if (!action.tooltip.isEmpty()) {
            button->setToolTip(action.tooltip);
        }
        button->setCheckable(action.checkable);
        if (action.checkable) {
            button->setChecked(action.checked);
        }

        const QString id = action.id;
        connect(button, &QPushButton::clicked, this, [this, id](bool checked) {
            emit actionTriggered(id, checked);
        });

        m_layout->addWidget(button);
        m_buttons.push_back(button);
        if (!action.id.isEmpty()) {
            m_buttonById.insert(action.id, button);
        }
    }

    adjustSize();
}

void OnCanvasMiniBar::clearActions() {
    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->disconnect(this);
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    m_buttons.clear();
    m_buttonById.clear();
}

void OnCanvasMiniBar::setActionChecked(const QString& id, bool checked) {
    QPushButton* button = m_buttonById.value(id, nullptr);
    if (button == nullptr || !button->isCheckable()) {
        return;
    }
    const QSignalBlocker blocker(button);
    button->setChecked(checked);
}

QPushButton* OnCanvasMiniBar::actionButton(const QString& id) const {
    return m_buttonById.value(id, nullptr);
}

void OnCanvasMiniBar::showNear(const QPoint& localPos, const QRect& viewportBounds) {
    m_layout->activate();
    const QSize barSize = sizeHint().expandedTo(minimumSizeHint());
    resize(barSize);

    int x = localPos.x() + kCursorOffsetPx;
    int y = localPos.y() + kCursorOffsetPx;

    if (viewportBounds.isValid() &&
        viewportBounds.width() > 0 &&
        viewportBounds.height() > 0) {
        const int marginX =
            (viewportBounds.width() >= barSize.width() + 2 * kEdgeMarginPx)
                ? kEdgeMarginPx
                : 0;
        const int marginY =
            (viewportBounds.height() >= barSize.height() + 2 * kEdgeMarginPx)
                ? kEdgeMarginPx
                : 0;

        const int minX = viewportBounds.left() + marginX;
        const int maxX = std::max(
            minX,
            viewportBounds.left() + viewportBounds.width() - barSize.width() - marginX);

        const int minY = viewportBounds.top() + marginY;
        const int maxY = std::max(
            minY,
            viewportBounds.top() + viewportBounds.height() - barSize.height() - marginY);

        x = std::clamp(x, minX, maxX);
        y = std::clamp(y, minY, maxY);
    }

    move(x, y);
    show();
    raise();
}

} // namespace TubeCAD::UI
