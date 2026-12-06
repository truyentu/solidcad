/**
 * @file ViewTogglePopup.cpp
 * @brief Implementation of SolidWorks-style view visibility toggle popup
 */

#include "ViewTogglePopup.h"

#include <QGridLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QApplication>
#include <QFocusEvent>

ViewTogglePopup::ViewTogglePopup(QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setupUI();
    setFocusPolicy(Qt::StrongFocus);
}

ViewTogglePopup::~ViewTogglePopup() = default;

void ViewTogglePopup::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(4);

    // Title
    auto* titleLabel = new QLabel(tr("View Toggle"));
    titleLabel->setStyleSheet(
        "font-weight: bold;"
        "font-size: 11px;"
        "color: #333;"
        "padding-bottom: 4px;"
        "border-bottom: 1px solid #ccc;"
    );
    mainLayout->addWidget(titleLabel);

    // Grid for toggle buttons
    m_gridLayout = new QGridLayout();
    m_gridLayout->setContentsMargins(0, 8, 0, 0);
    m_gridLayout->setSpacing(6);
    mainLayout->addLayout(m_gridLayout);

    // Style
    setStyleSheet(
        "ViewTogglePopup {"
        "  background-color: #f5f5f5;"
        "  border: 1px solid #aaa;"
        "  border-radius: 6px;"
        "}"
    );

    setMinimumWidth(200);
}

void ViewTogglePopup::addItem(const QString& id, const QString& label,
                               const QString& tooltip, bool defaultVisible)
{
    if (m_items.contains(id)) return;

    ViewToggleItem item;
    item.id = id;
    item.label = label;
    item.tooltip = tooltip;
    item.isVisible = defaultVisible;

    // Create toggle button
    auto* btn = new QToolButton(this);
    btn->setCheckable(true);
    btn->setChecked(defaultVisible);
    btn->setText(label);
    btn->setToolTip(tooltip);
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn->setMinimumHeight(28);

    // Style for toggle button
    btn->setStyleSheet(
        "QToolButton {"
        "  background-color: #e0e0e0;"
        "  border: 1px solid #bbb;"
        "  border-radius: 4px;"
        "  padding: 4px 8px;"
        "  text-align: left;"
        "  font-size: 10px;"
        "}"
        "QToolButton:checked {"
        "  background-color: #4CAF50;"
        "  color: white;"
        "  border-color: #388E3C;"
        "}"
        "QToolButton:hover {"
        "  background-color: #d0d0d0;"
        "}"
        "QToolButton:checked:hover {"
        "  background-color: #45a049;"
        "}"
    );

    item.button = btn;

    // Connect signal
    connect(btn, &QToolButton::clicked, this, [this, id]() {
        onToggleClicked(id);
    });

    // Add to grid
    m_gridLayout->addWidget(btn, m_currentRow, m_currentCol);

    m_currentCol++;
    if (m_currentCol >= COLUMNS) {
        m_currentCol = 0;
        m_currentRow++;
    }

    m_items[id] = item;
    updateButtonState(id);
}

void ViewTogglePopup::setItemVisible(const QString& id, bool visible)
{
    if (!m_items.contains(id)) return;

    m_items[id].isVisible = visible;
    m_items[id].button->setChecked(visible);
    updateButtonState(id);
}

bool ViewTogglePopup::isItemVisible(const QString& id) const
{
    if (!m_items.contains(id)) return true;
    return m_items[id].isVisible;
}

void ViewTogglePopup::showAt(const QPoint& pos)
{
    adjustSize();
    move(pos);
    show();
    setFocus();
}

void ViewTogglePopup::onToggleClicked(const QString& id)
{
    if (!m_items.contains(id)) return;

    bool newState = m_items[id].button->isChecked();
    m_items[id].isVisible = newState;
    updateButtonState(id);

    emit itemToggled(id, newState);
}

void ViewTogglePopup::updateButtonState(const QString& id)
{
    if (!m_items.contains(id)) return;

    auto& item = m_items[id];
    QString icon = item.isVisible ? QString::fromUtf8("\u2713 ") : QString::fromUtf8("\u2717 ");
    item.button->setText(icon + item.label);
}

QString ViewTogglePopup::getIconForState(bool visible) const
{
    return visible ? QString::fromUtf8("\u2713") : QString::fromUtf8("\u2717");
}

void ViewTogglePopup::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw rounded background
    painter.setBrush(QColor("#f5f5f5"));
    painter.setPen(QPen(QColor("#aaa"), 1));
    painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
}

void ViewTogglePopup::focusOutEvent(QFocusEvent* event)
{
    Q_UNUSED(event);
    // Hide popup when it loses focus
    hide();
}
