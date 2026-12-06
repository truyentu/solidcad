// libs/TubeCAD.UI/src/Shell/ModernHeaderBar.cpp
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>

#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>

namespace TubeCAD::UI {

ModernHeaderBar::ModernHeaderBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("ModernHeaderBar"));
    setFixedHeight(34);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(8, 3, 8, 3);
    row->setSpacing(6);

    m_menuButton = new QToolButton(this);
    m_menuButton->setObjectName(QStringLiteral("HeaderBrandButton"));
    m_menuButton->setText(QStringLiteral("TubeCAD"));
    m_menuButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("menu_hamburger"), 16));
    m_menuButton->setIconSize(QSize(16, 16));
    m_menuButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setToolTip(QStringLiteral("Application Menu (File, Edit, View, Tools, Help)"));
    row->addWidget(m_menuButton);

    auto* sep1 = new QFrame(this);
    sep1->setObjectName(QStringLiteral("RibbonGroupDivider"));
    sep1->setFixedHeight(18);
    row->addWidget(sep1);

    row->addWidget(makeQuickBtn(QStringLiteral("scan.open_project"), QStringLiteral("open_project"), QStringLiteral("Open Project")));
    row->addWidget(makeQuickBtn(QStringLiteral("scan.save_project"), QStringLiteral("save_project"), QStringLiteral("Save Project (Ctrl+S)")));
    row->addWidget(makeQuickBtn(QStringLiteral("part.undo"), QStringLiteral("undo"), QStringLiteral("Undo (Ctrl+Z)")));
    row->addWidget(makeQuickBtn(QStringLiteral("part.redo"), QStringLiteral("redo"), QStringLiteral("Redo (Ctrl+Y)")));
    row->addWidget(makeQuickBtn(QStringLiteral("part.rebuild"), QStringLiteral("rebuild"), QStringLiteral("Rebuild Part (Ctrl+B)")));

    row->addStretch(1);

    m_docTitleLabel = new QLabel(m_docTitle, this);
    m_docTitleLabel->setObjectName(QStringLiteral("HeaderDocTitle"));
    row->addWidget(m_docTitleLabel);

    m_sketchPill = new QLabel(this);
    m_sketchPill->setObjectName(QStringLiteral("HeaderSketchPill"));
    m_sketchPill->setVisible(false);
    row->addWidget(m_sketchPill);

    m_subDPill = new QLabel(this);
    m_subDPill->setObjectName(QStringLiteral("HeaderSubDPill"));
    m_subDPill->setVisible(false);
    row->addWidget(m_subDPill);

    m_subDProgressPill = new QLabel(this);
    m_subDProgressPill->setObjectName(QStringLiteral("HeaderSubDProgressPill"));
    m_subDProgressPill->setVisible(false);
    row->addWidget(m_subDProgressPill);

    m_subDCancelBtn = new QToolButton(this);
    m_subDCancelBtn->setObjectName(QStringLiteral("HeaderSubDCancelBtn"));
    m_subDCancelBtn->setText(QStringLiteral("Cancel"));
    m_subDCancelBtn->setFixedHeight(22);
    m_subDCancelBtn->setVisible(false);
    connect(m_subDCancelBtn, &QToolButton::clicked, this, &ModernHeaderBar::subDProgressCancelRequested);
    row->addWidget(m_subDCancelBtn);

    row->addStretch(1);

    m_searchButton = new QPushButton(QStringLiteral("Search commands...   [S]"), this);
    m_searchButton->setObjectName(QStringLiteral("HeaderSearchButton"));
    m_searchButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("search"), 14));
    m_searchButton->setIconSize(QSize(14, 14));
    m_searchButton->setFixedWidth(210);
    m_searchButton->setFixedHeight(26);
    m_searchButton->setCursor(Qt::PointingHandCursor);
    m_searchButton->setToolTip(QStringLiteral("Find and locate any command (S or Ctrl+Shift+P)"));
    connect(m_searchButton, &QPushButton::clicked, this, &ModernHeaderBar::commandFinderRequested);
    row->addWidget(m_searchButton);

    m_copilotButton = new QToolButton(this);
    m_copilotButton->setObjectName(QStringLiteral("HeaderCopilotButton"));
    m_copilotButton->setText(QStringLiteral("Co-Pilot  Ctrl+K"));
    m_copilotButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("copilot_spark"), 14));
    m_copilotButton->setIconSize(QSize(14, 14));
    m_copilotButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_copilotButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_copilotButton->setFixedHeight(26);
    m_copilotButton->setToolTip(QStringLiteral("Open Spatial Co-Pilot (Ctrl+K) or select L0..L3 mode"));
    connect(m_copilotButton, &QToolButton::clicked, this, &ModernHeaderBar::copilotPaletteRequested);
    rebuildCopilotMenu();
    row->addWidget(m_copilotButton);

    m_themeButton = new QToolButton(this);
    m_themeButton->setObjectName(QStringLiteral("HeaderThemeButton"));
    m_themeButton->setText(QStringLiteral("Photo Booth"));
    m_themeButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("theme_toggle"), 15));
    m_themeButton->setIconSize(QSize(15, 15));
    m_themeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_themeButton->setFixedHeight(26);
    m_themeButton->setToolTip(QStringLiteral("Switch Photo Booth Light / Dark Sky Theme"));
    connect(m_themeButton, &QToolButton::clicked, this, &ModernHeaderBar::themeToggleRequested);
    row->addWidget(m_themeButton);
}

QToolButton* ModernHeaderBar::makeQuickBtn(const QString& id, const QString& icon, const QString& tooltip)
{
    auto* btn = new QToolButton(this);
    btn->setObjectName(QStringLiteral("HeaderQuickButton"));
    btn->setIcon(ThemeManager::fusionIcon(icon, 16));
    btn->setIconSize(QSize(16, 16));
    btn->setFixedSize(26, 26);
    btn->setToolTip(tooltip);
    connect(btn, &QToolButton::clicked, this, [this, id]() { emit quickCommandTriggered(id); });
    return btn;
}

void ModernHeaderBar::rebuildCopilotMenu()
{
    m_copilotMenu = new QMenu(this);
    auto* grp = new QActionGroup(m_copilotMenu);
    grp->setExclusive(true);

    const QStringList labels = {
        QStringLiteral("L0 Off — Manual CAD Only"),
        QStringLiteral("L1 Assist — Silent DFM & Constraint Hints"),
        QStringLiteral("L2 Ghost — Contextual 3D Auto-Complete"),
        QStringLiteral("L3 Agent — Ctrl+K Spatial Co-Pilot")
    };
    for (int i = 0; i < labels.size(); ++i) {
        QAction* act = m_copilotMenu->addAction(labels[i]);
        act->setCheckable(true);
        act->setChecked(i == m_copilotLevel);
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [this, i]() {
            setCopilotLevelDisplay(i);
            emit copilotLevelSelected(i);
        });
    }
    m_copilotMenu->addSeparator();
    QAction* openCtrlK = m_copilotMenu->addAction(QStringLiteral("Open Co-Pilot Prompt (Ctrl+K)"));
    connect(openCtrlK, &QAction::triggered, this, &ModernHeaderBar::copilotPaletteRequested);
    m_copilotButton->setMenu(m_copilotMenu);
}

void ModernHeaderBar::setAppMenu(QMenu* menu)
{
    m_appMenu = menu;
    if (m_menuButton) m_menuButton->setMenu(menu);
}

void ModernHeaderBar::setDocumentTitle(const QString& title, bool dirty)
{
    m_docTitle = title.trimmed().isEmpty() ? QStringLiteral("Untitled") : title.trimmed();
    m_dirty = dirty;
    if (m_docTitleLabel) {
        m_docTitleLabel->setText(dirty ? (m_docTitle + QStringLiteral("  \u2022")) : m_docTitle);
    }
}

void ModernHeaderBar::setSketchContext(bool active, const QString& sketchName, const QString& planeName)
{
    if (!m_sketchPill) return;
    if (!active) {
        m_sketchPill->setVisible(false);
        return;
    }
    const QString sk = sketchName.trimmed().isEmpty() ? QStringLiteral("Sketch") : sketchName.trimmed();
    const QString text = planeName.trimmed().isEmpty()
        ? QStringLiteral("Editing %1").arg(sk)
        : QStringLiteral("Editing %1 \u00B7 %2").arg(sk, planeName.trimmed());
    m_sketchPill->setText(text);
    m_sketchPill->setVisible(true);
}

bool ModernHeaderBar::isSketchContextVisible() const
{
    return m_sketchPill != nullptr && !m_sketchPill->isHidden();
}

void ModernHeaderBar::setSubDContext(bool active, const QString& subDName, int quadCount)
{
    if (!m_subDPill) return;
    if (!active) {
        m_subDPill->setVisible(false);
        return;
    }
    const QString nm = subDName.trimmed().isEmpty() ? QStringLiteral("SubD1") : subDName.trimmed();
    const QString text = (quadCount > 0)
        ? QStringLiteral("Editing %1 \u00B7 %2 Quads").arg(nm).arg(quadCount)
        : QStringLiteral("Editing %1").arg(nm);
    m_subDPill->setText(text);
    m_subDPill->setVisible(true);
}

bool ModernHeaderBar::isSubDContextVisible() const
{
    return m_subDPill != nullptr && !m_subDPill->isHidden();
}

QString ModernHeaderBar::subDContextText() const
{
    return m_subDPill ? m_subDPill->text() : QString();
}

void ModernHeaderBar::setSubDProgress(bool active, const QString& stageText, int pct)
{
    if (!m_subDProgressPill || !m_subDCancelBtn) return;
    if (!active) {
        m_subDProgressPill->setVisible(false);
        m_subDCancelBtn->setVisible(false);
        return;
    }
    const QString st = stageText.trimmed().isEmpty() ? QStringLiteral("Converting Sub-D") : stageText.trimmed();
    const QString txt = (pct >= 0 && pct <= 100) ? QStringLiteral("%1 (%2%)").arg(st).arg(pct) : st;
    m_subDProgressPill->setText(txt);
    m_subDProgressPill->setVisible(true);
    m_subDCancelBtn->setVisible(true);
}

bool ModernHeaderBar::isSubDProgressVisible() const
{
    return m_subDProgressPill != nullptr && !m_subDProgressPill->isHidden();
}

void ModernHeaderBar::setCopilotLevelDisplay(int levelIndex)
{
    m_copilotLevel = (levelIndex >= 0 && levelIndex <= 3) ? levelIndex : 0;
    static const char* kTags[4] = {"Co-Pilot  Ctrl+K", "Co-Pilot L1", "Co-Pilot L2", "Co-Pilot L3"};
    if (m_copilotButton) m_copilotButton->setText(QString::fromLatin1(kTags[m_copilotLevel]));
    if (m_copilotMenu) {
        const auto acts = m_copilotMenu->actions();
        for (int i = 0; i < 4 && i < acts.size(); ++i) {
            acts[i]->setChecked(i == m_copilotLevel);
        }
    }
}

void ModernHeaderBar::setThemeDisplay(FusionTheme theme)
{
    if (m_themeButton) m_themeButton->setText(ThemeManager::themeDisplayName(theme));
}

} // namespace TubeCAD::UI
