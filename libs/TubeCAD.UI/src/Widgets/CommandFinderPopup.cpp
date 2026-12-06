// libs/TubeCAD.UI/src/Widgets/CommandFinderPopup.cpp
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>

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

CommandFinderPopup::CommandFinderPopup(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("CommandFinderPopup"));
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(364);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    hdr->setContentsMargins(0, 0, 0, 0);
    auto* iconLbl = new QLabel(this);
    iconLbl->setPixmap(ThemeManager::fusionIcon(QStringLiteral("search"), 14).pixmap(14, 14));
    hdr->addWidget(iconLbl);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("CommandFinderInput"));
    m_searchEdit->setPlaceholderText(QStringLiteral("Type command name (e.g. Extrude, Fillet, Notch)..."));
    m_searchEdit->installEventFilter(this);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& q) {
        m_selectedIndex = 0;
        rebuildResults(q);
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this]() {
        const QString id = selectedCommandId();
        if (!id.isEmpty()) {
            hide();
            emit commandTriggered(id);
        }
    });
    hdr->addWidget(m_searchEdit, 1);

    auto* closeBtn = new QToolButton(this);
    closeBtn->setText(QStringLiteral("\u00D7"));
    closeBtn->setFixedSize(22, 22);
    closeBtn->setToolTip(QStringLiteral("Close (Esc)"));
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::hide);
    hdr->addWidget(closeBtn);
    root->addLayout(hdr);

    m_listHost = new QWidget(this);
    m_listLayout = new QVBoxLayout(m_listHost);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(3);
    root->addWidget(m_listHost);

    hide();
}

void CommandFinderPopup::setCommands(std::vector<FinderCommandItem> commands)
{
    m_allCommands = std::move(commands);
    rebuildResults(m_searchEdit ? m_searchEdit->text() : QString());
}

void CommandFinderPopup::openAnchored(const QPoint& topLeftInParent, const QRect& parentBounds)
{
    m_selectedIndex = 0;
    if (m_searchEdit) m_searchEdit->clear();
    rebuildResults(QString());
    adjustSize();
    const int x = std::clamp(topLeftInParent.x(), 8, std::max(8, parentBounds.width() - width() - 8));
    const int y = std::clamp(topLeftInParent.y(), 8, std::max(8, parentBounds.height() - height() - 8));
    move(x, y);
    show();
    raise();
    if (m_searchEdit) m_searchEdit->setFocus();
}

void CommandFinderPopup::setFilterText(const QString& text)
{
    if (m_searchEdit) m_searchEdit->setText(text);
    else rebuildResults(text);
}

QString CommandFinderPopup::selectedCommandId() const
{
    if (m_matches.empty()) return {};
    const int idx = std::clamp(m_selectedIndex, 0, static_cast<int>(m_matches.size()) - 1);
    return m_matches[static_cast<std::size_t>(idx)].id;
}

void CommandFinderPopup::rebuildResults(const QString& query)
{
    while (QLayoutItem* it = m_listLayout->takeAt(0)) {
        if (QWidget* w = it->widget()) w->deleteLater();
        delete it;
    }
    m_matches.clear();

    const QString q = query.trimmed();
    for (const auto& item : m_allCommands) {
        if (q.isEmpty() ||
            item.label.contains(q, Qt::CaseInsensitive) ||
            item.id.contains(q, Qt::CaseInsensitive) ||
            item.tabName.contains(q, Qt::CaseInsensitive) ||
            item.keywords.contains(q, Qt::CaseInsensitive)) {
            m_matches.push_back(item);
            if (m_matches.size() >= 8) break;
        }
    }

    if (m_matches.empty()) {
        auto* none = new QLabel(QStringLiteral("No matching commands"), m_listHost);
        none->setAlignment(Qt::AlignCenter);
        none->setContentsMargins(6, 10, 6, 10);
        m_listLayout->addWidget(none);
        adjustSize();
        return;
    }

    m_selectedIndex = std::clamp(m_selectedIndex, 0, static_cast<int>(m_matches.size()) - 1);
    for (int i = 0; i < static_cast<int>(m_matches.size()); ++i) {
        const auto& item = m_matches[static_cast<std::size_t>(i)];
        auto* rowW = new QFrame(m_listHost);
        rowW->setProperty("finderSelected", i == m_selectedIndex);
        auto* rl = new QHBoxLayout(rowW);
        rl->setContentsMargins(4, 2, 4, 2);
        rl->setSpacing(6);

        auto* runBtn = new QToolButton(rowW);
        runBtn->setIcon(ThemeManager::fusionIcon(item.iconName, 16));
        runBtn->setIconSize(QSize(16, 16));
        const QString displayText = item.shortcut.isEmpty()
            ? QStringLiteral("%1   [%2]").arg(item.label, item.tabName)
            : QStringLiteral("%1   [%2 \u00B7 %3]").arg(item.label, item.tabName, item.shortcut);
        runBtn->setText(displayText);
        runBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        runBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        runBtn->setCheckable(true);
        runBtn->setChecked(i == m_selectedIndex);
        runBtn->setProperty("cmdTier", QStringLiteral("stack"));
        connect(runBtn, &QToolButton::clicked, this, [this, id = item.id]() {
            hide();
            emit commandTriggered(id);
        });
        rl->addWidget(runBtn, 1);

        auto* locateBtn = new QPushButton(QStringLiteral("Locate"), rowW);
        locateBtn->setFixedHeight(22);
        locateBtn->setToolTip(QStringLiteral("Switch to %1 tab and flash button").arg(item.tabName));
        connect(locateBtn, &QPushButton::clicked, this, [this, id = item.id]() {
            hide();
            emit locateRequested(id);
        });
        rl->addWidget(locateBtn);

        m_listLayout->addWidget(rowW);
    }
    adjustSize();
}

void CommandFinderPopup::moveSelection(int delta)
{
    if (m_matches.empty()) return;
    const int n = static_cast<int>(m_matches.size());
    m_selectedIndex = ((m_selectedIndex + delta) % n + n) % n;
    rebuildResults(m_searchEdit ? m_searchEdit->text() : QString());
}

bool CommandFinderPopup::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_searchEdit && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Down) { moveSelection(1); return true; }
        if (ke->key() == Qt::Key_Up)   { moveSelection(-1); return true; }
        if (ke->key() == Qt::Key_Escape) { hide(); return true; }
    }
    return QFrame::eventFilter(watched, event);
}

void CommandFinderPopup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) { hide(); event->accept(); return; }
    QFrame::keyPressEvent(event);
}

} // namespace TubeCAD::UI
