// libs/TubeCAD.UI/src/Widgets/SolidWorksInContextPopups.cpp
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

// =============================================================================
// ShortcutBarPopup (INS-SW-01 F06 & F07)
// =============================================================================
ShortcutBarPopup::ShortcutBarPopup(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SolidWorksShortcutBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedSize(432, 232);
    setStyleSheet(QStringLiteral(
        "QFrame#SolidWorksShortcutBar { background:rgba(15,23,42,248); border:1.5px solid #38bdf8; border-radius:10px; }"
        "QFrame#SolidWorksShortcutBar QLabel { background:transparent; border:none; }"
        "QFrame#SolidWorksShortcutBar QLineEdit { background:#1e293b; color:#f8fafc; border:1px solid #0284c7; border-radius:6px; padding:4px 8px; font-size:11.5px; }"
        "QFrame#SolidWorksShortcutBar QPushButton { background:#1e293b; color:#e2e8f0; border:1px solid #334155; border-radius:6px; font-size:10.5px; font-weight:600; padding:4px 3px; }"
        "QFrame#SolidWorksShortcutBar QPushButton:hover { background:#0284c7; color:white; border-color:#7dd3fc; }"));

    auto* vbox = new QVBoxLayout(this);
    vbox->setContentsMargins(10, 8, 10, 10);
    vbox->setSpacing(6);

    auto* hdrRow = new QHBoxLayout();
    hdrRow->setContentsMargins(0, 0, 0, 0);
    m_hdrLabel = new QLabel(QStringLiteral("Shortcut Bar [S]"), this);
    hdrRow->addWidget(m_hdrLabel, 1);

    m_closeBtn = new QToolButton(this);
    m_closeBtn->setText(QStringLiteral("\u2715"));
    m_closeBtn->setToolTip(QStringLiteral("Close Shortcut Bar (Esc / Click outside)"));
    connect(m_closeBtn, &QToolButton::clicked, this, &QWidget::hide);
    hdrRow->addWidget(m_closeBtn);
    vbox->addLayout(hdrRow);

    auto* searchRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(QStringLiteral("Search all commands... (Arrows / Enter)"));
    m_searchEdit->installEventFilter(this);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& txt) {
        m_selectedIndex = 0;
        rebuildGrid(txt);
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this]() {
        if (!m_topFilteredCommandId.isEmpty()) {
            hide();
            emit commandTriggered(m_topFilteredCommandId);
        }
    });
    searchRow->addWidget(m_searchEdit, 1);

    m_pinBtn = new QToolButton(this);
    m_pinBtn->setText(QStringLiteral("+ Pin"));
    m_pinBtn->setStyleSheet(QStringLiteral("background:#0c4a6e; color:#7dd3fc; border:1px solid #0284c7; border-radius:5px; padding:4px 8px; font-weight:700;"));
    connect(m_pinBtn, &QToolButton::clicked, this, [this]() {
        if (!m_topFilteredCommandId.isEmpty()) emit pinCommandRequested(m_topFilteredCommandId);
    });
    searchRow->addWidget(m_pinBtn);
    vbox->addLayout(searchRow);

    m_grid = new QGridLayout();
    m_grid->setSpacing(5);
    for (int col = 0; col < 5; ++col) {
        m_grid->setColumnStretch(col, 1);
    }
    vbox->addLayout(m_grid, 1);
    setDarkTheme(false);
    hide();
}

void ShortcutBarPopup::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(QStringLiteral(
            "QFrame#SolidWorksShortcutBar { background:rgba(15,23,42,248); border:1px solid #334155; border-radius:10px; }"
            "QFrame#SolidWorksShortcutBar QLabel { background:transparent; border:none; }"
            "QFrame#SolidWorksShortcutBar QLineEdit { background:#1e293b; color:#f8fafc; border:1px solid #38bdf8; border-radius:6px; padding:4px 8px; font-size:11.5px; }"));
        if (m_hdrLabel) m_hdrLabel->setStyleSheet(QStringLiteral("background:transparent; border:none; color:#7dd3fc; font-weight:800; font-size:11.5px;"));
        if (m_closeBtn) m_closeBtn->setStyleSheet(QStringLiteral("QToolButton { background:#1e293b; color:#cbd5e1; border:1px solid #475569; border-radius:4px; padding:1px 6px; font-weight:800; font-size:10.5px; } QToolButton:hover { background:#ef4444; color:white; border-color:#f87171; }"));
        if (m_pinBtn) m_pinBtn->setStyleSheet(QStringLiteral("background:#0c4a6e; color:#7dd3fc; border:1px solid #0284c7; border-radius:5px; padding:4px 8px; font-weight:700;"));
    } else {
        setStyleSheet(QStringLiteral(
            "QFrame#SolidWorksShortcutBar { background:rgba(255,255,255,248); border:1px solid #CBD5E1; border-radius:10px; }"
            "QFrame#SolidWorksShortcutBar QLabel { background:transparent; border:none; }"
            "QFrame#SolidWorksShortcutBar QLineEdit { background:#F8FAFC; color:#0F172A; border:1px solid #2563EB; border-radius:6px; padding:4px 8px; font-size:11.5px; }"));
        if (m_hdrLabel) m_hdrLabel->setStyleSheet(QStringLiteral("background:transparent; border:none; color:#0F172A; font-weight:800; font-size:11.5px;"));
        if (m_closeBtn) m_closeBtn->setStyleSheet(QStringLiteral("QToolButton { background:#F1F5F9; color:#475569; border:1px solid #CBD5E1; border-radius:4px; padding:1px 6px; font-weight:800; font-size:10.5px; } QToolButton:hover { background:#EF4444; color:white; border-color:#DC2626; }"));
        if (m_pinBtn) m_pinBtn->setStyleSheet(QStringLiteral("background:#EFF6FF; color:#1D4ED8; border:1px solid #93C5FD; border-radius:5px; padding:4px 8px; font-weight:700;"));
    }
    if (!m_shownEntries.empty()) rebuildGrid(m_searchEdit ? m_searchEdit->text() : QString());
}

void ShortcutBarPopup::openForMode(
    const QString& modeTitle,
    const std::vector<ShortcutCommandEntry>& modeShortcuts,
    const std::vector<ShortcutCommandEntry>& allCommands,
    const QPoint& cursorInParent,
    const QRect& parentBounds)
{
    m_hdrLabel->setText(QStringLiteral("Shortcut Bar [S] \u00B7 %1 (Esc)").arg(modeTitle));
    m_modeShortcuts = modeShortcuts;
    m_allCommands = allCommands;
    m_selectedIndex = 0;
    m_searchEdit->clear();
    rebuildGrid(QString());

    const int x = std::clamp(cursorInParent.x() - width() / 2, 8, std::max(8, parentBounds.width() - width() - 8));
    const int y = std::clamp(cursorInParent.y() - 24, 8, std::max(8, parentBounds.height() - height() - 8));
    move(x, y);
    show();
    raise();
    m_searchEdit->setFocus();
}

void ShortcutBarPopup::prependModeShortcut(const ShortcutCommandEntry& entry)
{
    m_modeShortcuts.erase(
        std::remove_if(m_modeShortcuts.begin(), m_modeShortcuts.end(),
                       [&](const ShortcutCommandEntry& e) { return e.id == entry.id; }),
        m_modeShortcuts.end());
    m_modeShortcuts.insert(m_modeShortcuts.begin(), entry);
    if (m_modeShortcuts.size() > 10) m_modeShortcuts.resize(10);
    m_selectedIndex = 0;
    if (m_searchEdit) { m_searchEdit->clear(); m_searchEdit->setFocus(); }
    rebuildGrid(QString());
}

void ShortcutBarPopup::rebuildGrid(const QString& filterText)
{
    while (QLayoutItem* it = m_grid->takeAt(0)) {
        if (QWidget* w = it->widget()) w->deleteLater();
        delete it;
    }
    m_topFilteredCommandId.clear();
    m_shownEntries.clear();

    const QString q = filterText.trimmed();
    if (q.isEmpty()) {
        m_shownEntries = m_modeShortcuts;
    } else {
        for (const auto& c : m_allCommands) {
            if (c.label.contains(q, Qt::CaseInsensitive) ||
                c.id.contains(q, Qt::CaseInsensitive) ||
                c.keywords.contains(q, Qt::CaseInsensitive)) {
                m_shownEntries.push_back(c);
                if (m_shownEntries.size() >= 10) break;
            }
        }
    }

    if (m_shownEntries.empty()) {
        auto* emptyLbl = new QLabel(QStringLiteral("No matching command"), this);
        emptyLbl->setStyleSheet(QStringLiteral("background:transparent; border:none; color:#94a3b8; font-size:11px;"));
        m_grid->addWidget(emptyLbl, 0, 0, 1, 5, Qt::AlignCenter);
        return;
    }

    const int count = std::min<int>(10, static_cast<int>(m_shownEntries.size()));
    m_selectedIndex = std::clamp(m_selectedIndex, 0, count - 1);
    m_topFilteredCommandId = m_shownEntries[static_cast<size_t>(m_selectedIndex)].id;
    for (int i = 0; i < count; ++i) {
        const auto& entry = m_shownEntries[static_cast<size_t>(i)];
        auto* btn = new QToolButton(this);
        btn->setText(entry.label);
        btn->setToolTip(QStringLiteral("%1 (%2)").arg(entry.label, entry.id));
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        btn->setMinimumSize(76, 56);
        if (!entry.iconName.isEmpty()) {
            btn->setIcon(ThemeManager::fusionIcon(entry.iconName, 18));
            btn->setIconSize(QSize(18, 18));
            btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        } else {
            btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        }
        const bool isSel = (i == m_selectedIndex && (!q.isEmpty() || m_selectedIndex > 0));
        const QString normalBtnCss = m_dark
            ? QStringLiteral("QToolButton { background:#1e293b; color:#e2e8f0; border:1px solid #334155; border-radius:6px; font-size:10px; font-weight:600; padding:3px 2px; } QToolButton:hover { background:#2563EB; color:white; border-color:#60A5FA; }")
            : QStringLiteral("QToolButton { background:#F8FAFC; color:#0F172A; border:1px solid #CBD5E1; border-radius:6px; font-size:10px; font-weight:600; padding:3px 2px; } QToolButton:hover { background:#2563EB; color:white; border-color:#1D4ED8; }");
        btn->setStyleSheet(isSel
            ? QStringLiteral("QToolButton { background:#2563EB; color:white; border:1.5px solid #93C5FD; border-radius:6px; font-size:10px; font-weight:800; padding:3px 2px; } QToolButton:hover { background:#1D4ED8; }")
            : normalBtnCss);
        connect(btn, &QToolButton::clicked, this, [this, cid = entry.id]() {
            hide();
            emit commandTriggered(cid);
        });
        m_grid->addWidget(btn, i / 5, i % 5);
    }
}

void ShortcutBarPopup::moveSelectionBy(int delta)
{
    const int count = std::min<int>(10, static_cast<int>(m_shownEntries.size()));
    if (count <= 0) return;
    m_selectedIndex = ((m_selectedIndex + delta) % count + count) % count;
    rebuildGrid(m_searchEdit ? m_searchEdit->text() : QString());
}

bool ShortcutBarPopup::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_searchEdit && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Down)  { moveSelectionBy(5);  return true; }
        if (ke->key() == Qt::Key_Up)    { moveSelectionBy(-5); return true; }
        if (ke->key() == Qt::Key_Right && m_searchEdit->text().isEmpty()) { moveSelectionBy(1);  return true; }
        if (ke->key() == Qt::Key_Left  && m_searchEdit->text().isEmpty()) { moveSelectionBy(-1); return true; }
        if (ke->key() == Qt::Key_Tab)   { moveSelectionBy(1);  return true; }
    }
    return QFrame::eventFilter(watched, event);
}

void ShortcutBarPopup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

// =============================================================================
// PointerConfirmPill (INS-SW-01 F08)
// =============================================================================
PointerConfirmPill::PointerConfirmPill(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("PointerConfirmPill"));
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumHeight(44);
    setStyleSheet(QStringLiteral(
        "QFrame#PointerConfirmPill { background:rgba(15,23,42,244); border:1.5px solid #38bdf8; border-radius:10px; }"
        "QFrame#PointerConfirmPill QLabel { background:transparent; border:none; }"));

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(8, 5, 8, 5);
    row->setSpacing(8);

    m_okBtn = new QPushButton(QStringLiteral("✓ OK"), this);
    m_okBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#16a34a; color:white; border:none; border-radius:6px; padding:5px 10px; font-size:11.5px; font-weight:800; }"
        "QPushButton:hover { background:#15803d; }"
        "QPushButton:disabled { background:#475569; color:#94a3b8; }"));
    connect(m_okBtn, &QPushButton::clicked, this, [this]() { hide(); emit confirmClicked(); });

    m_cancelBtn = new QPushButton(QStringLiteral("✕ Cancel"), this);
    m_cancelBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#dc2626; color:white; border:none; border-radius:6px; padding:5px 10px; font-size:11.5px; font-weight:800; }"
        "QPushButton:hover { background:#b91c1c; }"));
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() { hide(); emit cancelClicked(); });

    row->addWidget(m_okBtn);
    row->addWidget(m_cancelBtn);
    setDarkTheme(false);
    hide();
}

void PointerConfirmPill::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? QStringLiteral("QFrame#PointerConfirmPill { background:rgba(15,23,42,244); border:1px solid #38bdf8; border-radius:10px; } QFrame#PointerConfirmPill QLabel { background:transparent; border:none; }")
        : QStringLiteral("QFrame#PointerConfirmPill { background:rgba(255,255,255,248); border:1px solid #CBD5E1; border-radius:10px; } QFrame#PointerConfirmPill QLabel { background:transparent; border:none; }"));
}

void PointerConfirmPill::configureAndShow(
    const QString& okText,
    bool canCommit,
    const QString& disabledReason,
    const QPoint& cursorInParent,
    const QRect& parentBounds)
{
    m_okBtn->setText(okText.isEmpty() ? QStringLiteral("✓ OK") : okText);
    m_okBtn->setEnabled(canCommit);
    m_okBtn->setToolTip(canCommit ? QStringLiteral("Confirm active command (Enter)") : disabledReason);
    layout()->activate();
    adjustSize();
    resize(std::max(204, sizeHint().width() + 8), 44);

    const int x = std::clamp(cursorInParent.x() + 14, 8, std::max(8, parentBounds.width() - width() - 8));
    const int y = std::clamp(cursorInParent.y() - height() / 2, 8, std::max(8, parentBounds.height() - height() - 8));
    move(x, y);
    show();
    raise();
}

// =============================================================================
// ConfirmationCornerWidget (SOLIDWORKS Top-Right Viewport Confirmation Corner)
// =============================================================================
ConfirmationCornerWidget::ConfirmationCornerWidget(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SolidWorksConfirmationCorner"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "QFrame#SolidWorksConfirmationCorner { background:rgba(15,23,42,236); border:1.5px solid #38bdf8; border-radius:8px; }"
        "QFrame#SolidWorksConfirmationCorner QLabel { background:transparent; border:none; }"));

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(6);

    m_confirmBtn = new QPushButton(QStringLiteral("✓ Sketch"), this);
    m_confirmBtn->setObjectName(QStringLiteral("ConfirmationCornerOk"));
    m_confirmBtn->setCursor(Qt::PointingHandCursor);
    m_confirmBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#0284c7; color:white; border:1px solid #7dd3fc; border-radius:5px; padding:4px 9px; font-size:11px; font-weight:800; }"
        "QPushButton:hover { background:#16a34a; border-color:#86efac; }"
        "QPushButton:disabled { background:#475569; color:#94a3b8; border-color:#64748b; }"));
    connect(m_confirmBtn, &QPushButton::clicked, this, &ConfirmationCornerWidget::confirmClicked);

    m_cancelBtn = new QPushButton(QStringLiteral("✕"), this);
    m_cancelBtn->setObjectName(QStringLiteral("ConfirmationCornerCancel"));
    m_cancelBtn->setCursor(Qt::PointingHandCursor);
    m_cancelBtn->setToolTip(QStringLiteral("Cancel / Discard changes (Esc)"));
    m_cancelBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#334155; color:#fca5a5; border:1px solid #64748b; border-radius:5px; padding:4px 8px; font-size:11px; font-weight:800; }"
        "QPushButton:hover { background:#dc2626; color:white; border-color:#f87171; }"));
    connect(m_cancelBtn, &QPushButton::clicked, this, &ConfirmationCornerWidget::cancelClicked);

    row->addWidget(m_confirmBtn);
    row->addWidget(m_cancelBtn);
    setDarkTheme(false);
    adjustSize();
    hide();
}

void ConfirmationCornerWidget::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(QStringLiteral(
            "QFrame#SolidWorksConfirmationCorner { background:rgba(15,23,42,238); border:1px solid #334155; border-radius:8px; }"));
        if (m_cancelBtn) {
            m_cancelBtn->setStyleSheet(QStringLiteral(
                "QPushButton { background:#334155; color:#fca5a5; border:1px solid #475569; border-radius:5px; padding:4px 8px; font-size:11px; font-weight:800; }"
                "QPushButton:hover { background:#dc2626; color:white; border-color:#f87171; }"));
        }
    } else {
        setStyleSheet(QStringLiteral(
            "QFrame#SolidWorksConfirmationCorner { background:rgba(255,255,255,244); border:1px solid #CBD5E1; border-radius:8px; }"));
        if (m_cancelBtn) {
            m_cancelBtn->setStyleSheet(QStringLiteral(
                "QPushButton { background:#FEF2F2; color:#DC2626; border:1px solid #FECACA; border-radius:5px; padding:4px 8px; font-size:11px; font-weight:800; }"
                "QPushButton:hover { background:#DC2626; color:white; border-color:#B91C1C; }"));
        }
    }
}

void ConfirmationCornerWidget::updateState(
    bool visible,
    const QString& confirmLabel,
    bool canConfirm,
    const QString& disabledReason)
{
    if (!visible) {
        hide();
        return;
    }
    m_confirmBtn->setText(confirmLabel.isEmpty() ? QStringLiteral("✓ OK") : confirmLabel);
    m_confirmBtn->setEnabled(canConfirm);
    m_confirmBtn->setToolTip(canConfirm
        ? QStringLiteral("Confirm & Exit (Press D to bring to cursor)")
        : disabledReason);
    adjustSize();
    if (QWidget* p = parentWidget()) {
        repositionInViewport(p->rect());
    }
    show();
    raise();
}

void ConfirmationCornerWidget::repositionInViewport(const QRect& viewportRect)
{
    if (!viewportRect.isValid() || viewportRect.width() <= 0) return;
    adjustSize();
    const int x = std::max(8, viewportRect.width() - width() - 12);
    const int y = 10;
    move(x, y);
}

} // namespace TubeCAD::UI
