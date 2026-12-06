// libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QAction>
#include <QButtonGroup>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

void repolish(QWidget* w)
{
    if (!w) return;
    if (QStyle* s = w->style()) { s->unpolish(w); s->polish(w); }
    w->update();
}

} // namespace

CommandManagerBarV2::CommandManagerBarV2(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("CommandManagerBarV2"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Top Strip: 3-tier vector tool pages (76 px)
    auto* toolStrip = new QFrame(this);
    toolStrip->setObjectName(QStringLiteral("CmdMgrToolStrip"));
    auto* toolStripLay = new QVBoxLayout(toolStrip);
    toolStripLay->setContentsMargins(8, 3, 8, 2);
    toolStripLay->setSpacing(0);

    m_toolStack = new QStackedWidget(toolStrip);
    m_toolStack->setFixedHeight(84);
    toolStripLay->addWidget(m_toolStack);

    for (int i = 0; i < kDomainTabCount; ++i) {
        auto* page = new QWidget(m_toolStack);
        auto* lay = new QHBoxLayout(page);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(6);
        lay->addStretch(1);
        m_pages[static_cast<std::size_t>(i)] = TabPage{page, lay, {}, 0, 0};
        m_toolStack->addWidget(page);
    }
    root->addWidget(toolStrip);

    // Bottom Strip: 7 Domain Tabs pinned along bottom edge (SOLIDWORKS CommandManager ergonomics)
    auto* tabStrip = new QFrame(this);
    tabStrip->setObjectName(QStringLiteral("CmdMgrTabStrip"));
    tabStrip->setFixedHeight(26);
    auto* tabLay = new QHBoxLayout(tabStrip);
    tabLay->setContentsMargins(10, 0, 10, 0);
    tabLay->setSpacing(2);

    m_tabGroup = new QButtonGroup(this);
    m_tabGroup->setExclusive(true);

    for (int i = 0; i < kDomainTabCount; ++i) {
        const auto tab = static_cast<ModernDomainTab>(i);
        auto* btn = new QPushButton(domainTabLabel(tab), tabStrip);
        btn->setObjectName(QStringLiteral("domainTab_%1").arg(i));
        btn->setCheckable(true);
        btn->setProperty("domainTab", true);
        if (tab == ModernDomainTab::Sketch) btn->setProperty("sketchDomainTab", true);
        if (tab == ModernDomainTab::SurfaceSubD) btn->setProperty("surfaceDomainTab", true);
        m_tabGroup->addButton(btn, i);
        m_tabButtons[static_cast<std::size_t>(i)] = btn;
        tabLay->addWidget(btn);

        // Use toggled(bool) so BOTH mouse click AND Windows UIA DoDefaultAction switch tabs cleanly!
        connect(btn, &QPushButton::toggled, this, [this, tab](bool checked) {
            if (checked) setActiveDomainTab(tab);
        });
    }
    tabLay->addStretch(1);
    root->addWidget(tabStrip);

    setActiveDomainTab(ModernDomainTab::Features);
}

QString CommandManagerBarV2::domainTabLabel(ModernDomainTab tab)
{
    switch (tab) {
    case ModernDomainTab::Features:       return QStringLiteral("Features");
    case ModernDomainTab::Sketch:         return QStringLiteral("Sketch");
    case ModernDomainTab::SheetMetal:     return QStringLiteral("Sheet Metal");
    case ModernDomainTab::SurfaceSubD:    return QStringLiteral("Surface / Sub-D");
    case ModernDomainTab::TubeWeldments:  return QStringLiteral("Tube && Weldments");
    case ModernDomainTab::Scan3D:         return QStringLiteral("3D Scan");
    case ModernDomainTab::EvaluateExport: return QStringLiteral("Evaluate && Export");
    }
    return QStringLiteral("Features");
}

ModernDomainTab CommandManagerBarV2::fromWorkflowTab(TubeCAD::App::WorkflowTab wfTab)
{
    switch (wfTab) {
    case TubeCAD::App::WorkflowTab::Solid3D:       return ModernDomainTab::Features;
    case TubeCAD::App::WorkflowTab::Sketch2D:      return ModernDomainTab::Sketch;
    case TubeCAD::App::WorkflowTab::TubeFrame:     return ModernDomainTab::TubeWeldments;
    case TubeCAD::App::WorkflowTab::ScanPrep:
    case TubeCAD::App::WorkflowTab::DatumSTL:      return ModernDomainTab::Scan3D;
    case TubeCAD::App::WorkflowTab::InspectExport: return ModernDomainTab::EvaluateExport;
    case TubeCAD::App::WorkflowTab::ViewportHud:   return ModernDomainTab::Features;
    }
    return ModernDomainTab::Features;
}

TubeCAD::App::WorkflowTab CommandManagerBarV2::toWorkflowTab(ModernDomainTab tab)
{
    switch (tab) {
    case ModernDomainTab::Features:       return TubeCAD::App::WorkflowTab::Solid3D;
    case ModernDomainTab::Sketch:         return TubeCAD::App::WorkflowTab::Sketch2D;
    case ModernDomainTab::SheetMetal:     return TubeCAD::App::WorkflowTab::Solid3D;
    case ModernDomainTab::SurfaceSubD:    return TubeCAD::App::WorkflowTab::Solid3D;
    case ModernDomainTab::TubeWeldments:  return TubeCAD::App::WorkflowTab::TubeFrame;
    case ModernDomainTab::Scan3D:         return TubeCAD::App::WorkflowTab::ScanPrep;
    case ModernDomainTab::EvaluateExport: return TubeCAD::App::WorkflowTab::InspectExport;
    }
    return TubeCAD::App::WorkflowTab::Solid3D;
}

void CommandManagerBarV2::clearCommands()
{
    for (auto& pageData : m_pages) {
        while (pageData.layout->count() > 1) {
            QLayoutItem* item = pageData.layout->takeAt(0);
            if (!item) break;
            if (QWidget* w = item->widget()) {
                w->disconnect(this);
                w->hide();
                w->deleteLater();
            }
            delete item;
        }
        pageData.groups.clear();
        pageData.groupCount = 0;
        pageData.actionCount = 0;
    }
    m_buttonById.clear();
    m_tabByCommandId.clear();
    m_exitSketchHeroBtn = nullptr;
    m_subDMainBtn = nullptr;
    m_subDArrowBtn = nullptr;
}

CommandManagerBarV2::GroupWidgets& CommandManagerBarV2::ensureGroup(TabPage& page, const QString& groupName)
{
    const QString key = groupName.trimmed().isEmpty() ? QStringLiteral("TOOLS") : groupName.trimmed();
    if (page.groups.contains(key)) return page.groups[key];

    const int insertPos = std::max(0, page.layout->count() - 1);
    if (page.groupCount > 0) {
        auto* div = new QFrame(page.page);
        div->setObjectName(QStringLiteral("RibbonGroupDivider"));
        div->setFixedHeight(60);
        page.layout->insertWidget(insertPos, div, 0, Qt::AlignVCenter);
    }

    auto* host = new QWidget(page.page);
    host->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    auto* v = new QVBoxLayout(host);
    v->setContentsMargins(2, 0, 2, 0);
    v->setSpacing(1);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(3);
    v->addLayout(body, 1);

    auto* lbl = new QLabel(key.toUpper(), host);
    lbl->setProperty("ribbonGroupLabel", true);
    lbl->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    v->addWidget(lbl);

    page.layout->insertWidget(std::max(0, page.layout->count() - 1), host);
    ++page.groupCount;
    page.groups.insert(key, GroupWidgets{body, nullptr, 0, nullptr, 0});
    return page.groups[key];
}

void CommandManagerBarV2::setCommandSpecs(const std::vector<RibbonCommandItemSpec>& specs)
{
    clearCommands();
    for (const auto& spec : specs) {
        const int idx = static_cast<int>(spec.tab);
        if (idx < 0 || idx >= kDomainTabCount) continue;
        TabPage& page = m_pages[static_cast<std::size_t>(idx)];
        GroupWidgets& grp = ensureGroup(page, spec.groupName);

        switch (spec.tier) {
        case RibbonItemTier::Hero:         addHeroButton(page, grp, spec); break;
        case RibbonItemTier::SplitHero:    addSplitHeroButton(page, grp, spec); break;
        case RibbonItemTier::CompactStack: addCompactStackButton(page, grp, spec); break;
        case RibbonItemTier::SketchGrid:   addSketchGridButton(page, grp, spec); break;
        }
    }
    updateExitSketchHeroVisual();
    updateExitSubDHeroVisual();
}

void CommandManagerBarV2::addHeroButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec)
{
    auto* btn = new QToolButton(page.page);
    btn->setObjectName(QStringLiteral("cmdV2_%1").arg(spec.id));
    btn->setProperty("cmdTier", QStringLiteral("hero"));
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setIcon(ThemeManager::fusionIcon(spec.iconName, 22));
    btn->setIconSize(QSize(22, 22));
    btn->setText(spec.label);
    btn->setToolTip(spec.tooltip.isEmpty() ? spec.label : spec.tooltip);
    btn->setCheckable(spec.checkable);
    btn->setMinimumSize(56, 64);
    btn->setMaximumHeight(66);

    const QString cid = spec.id;
    if (cid == QLatin1String("sketch.exit_or_new")) {
        m_exitSketchHeroBtn = btn;
        connect(btn, &QToolButton::clicked, this, [this]() {
            if (m_sketchModeActive) emit finishSketchRequested();
            else emit commandTriggered(QStringLiteral("part.new_sketch"));
        });
    } else if (spec.checkable) {
        connect(btn, &QToolButton::toggled, this, [this, cid](bool) { emit commandTriggered(cid); });
    } else {
        connect(btn, &QToolButton::clicked, this, [this, cid]() { emit commandTriggered(cid); });
    }

    grp.currentStackCol = nullptr;
    grp.currentStackCount = 0;
    grp.bodyRow->addWidget(btn);
    if (!m_buttonById.contains(cid)) m_buttonById.insert(cid, btn);
    if (!m_tabByCommandId.contains(cid)) m_tabByCommandId.insert(cid, spec.tab);
    ++page.actionCount;
}

void CommandManagerBarV2::addSplitHeroButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec)
{
    auto* holder = new QWidget(page.page);
    auto* col = new QVBoxLayout(holder);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);

    auto* mainBtn = new QToolButton(holder);
    mainBtn->setObjectName(QStringLiteral("cmdV2_%1").arg(spec.id));
    mainBtn->setProperty("splitMain", true);
    mainBtn->setIcon(ThemeManager::fusionIcon(spec.iconName, 22));
    mainBtn->setIconSize(QSize(22, 22));
    mainBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mainBtn->setMinimumSize(56, 40);
    mainBtn->setToolTip(spec.tooltip.isEmpty() ? spec.label : spec.tooltip);
    mainBtn->setCheckable(spec.checkable);
    const QString primaryId = spec.id;
    if (primaryId == QLatin1String("surf.new_or_finish")) {
        m_subDMainBtn = mainBtn;
        connect(mainBtn, &QToolButton::clicked, this, [this, primaryId]() {
            if (m_subDModeActive) emit finishSubDRequested();
            else emit commandTriggered(primaryId);
        });
    } else if (spec.checkable) {
        connect(mainBtn, &QToolButton::toggled, this, [this, primaryId](bool) { emit commandTriggered(primaryId); });
    } else {
        connect(mainBtn, &QToolButton::clicked, this, [this, primaryId]() { emit commandTriggered(primaryId); });
    }

    auto* arrowBtn = new QToolButton(holder);
    arrowBtn->setObjectName(QStringLiteral("cmdV2_%1_menu").arg(spec.id));
    arrowBtn->setProperty("splitArrow", true);
    QString cleanLbl = spec.label.trimmed();
    while (cleanLbl.endsWith(QChar(0x25BE))) cleanLbl.chop(1);
    arrowBtn->setText(cleanLbl.trimmed() + QStringLiteral(" \u25BE"));
    arrowBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    arrowBtn->setPopupMode(QToolButton::InstantPopup);
    arrowBtn->setMinimumWidth(56);
    arrowBtn->setFixedHeight(22);
    if (primaryId == QLatin1String("surf.new_or_finish")) m_subDArrowBtn = arrowBtn;

    auto* menu = new QMenu(arrowBtn);
    for (const auto& sub : spec.subActions) {
        QAction* act = menu->addAction(ThemeManager::fusionIcon(sub.iconName, 16), sub.label);
        act->setToolTip(sub.tooltip);
        const QString subId = sub.id;
        connect(act, &QAction::triggered, this, [this, subId]() { emit commandTriggered(subId); });
        if (!m_buttonById.contains(subId)) m_buttonById.insert(subId, mainBtn);
        if (!m_tabByCommandId.contains(subId)) m_tabByCommandId.insert(subId, spec.tab);
    }
    arrowBtn->setMenu(menu);

    col->addWidget(mainBtn);
    col->addWidget(arrowBtn);

    grp.currentStackCol = nullptr;
    grp.currentStackCount = 0;
    grp.bodyRow->addWidget(holder);
    if (!m_buttonById.contains(primaryId)) m_buttonById.insert(primaryId, mainBtn);
    if (!m_tabByCommandId.contains(primaryId)) m_tabByCommandId.insert(primaryId, spec.tab);
    ++page.actionCount;
}

void CommandManagerBarV2::addCompactStackButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec)
{
    if (!grp.currentStackCol || grp.currentStackCount >= 3) {
        auto* colHost = new QWidget(page.page);
        grp.currentStackCol = new QVBoxLayout(colHost);
        grp.currentStackCol->setContentsMargins(0, 0, 0, 0);
        grp.currentStackCol->setSpacing(1);
        grp.currentStackCount = 0;
        grp.bodyRow->addWidget(colHost);
    }

    auto* btn = new QToolButton(page.page);
    btn->setObjectName(QStringLiteral("cmdV2_%1").arg(spec.id));
    btn->setProperty("cmdTier", QStringLiteral("stack"));
    btn->setIcon(ThemeManager::fusionIcon(spec.iconName, 15));
    btn->setIconSize(QSize(15, 15));
    btn->setText(spec.label);
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btn->setToolTip(spec.tooltip.isEmpty() ? spec.label : spec.tooltip);
    btn->setCheckable(spec.checkable);
    btn->setFixedHeight(19);
    btn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    const QString cid = spec.id;
    if (spec.checkable) {
        connect(btn, &QToolButton::toggled, this, [this, cid](bool) { emit commandTriggered(cid); });
    } else {
        connect(btn, &QToolButton::clicked, this, [this, cid]() { emit commandTriggered(cid); });
    }

    grp.currentStackCol->addWidget(btn);
    ++grp.currentStackCount;
    if (!m_buttonById.contains(cid)) m_buttonById.insert(cid, btn);
    if (!m_tabByCommandId.contains(cid)) m_tabByCommandId.insert(cid, spec.tab);
    ++page.actionCount;
}

void CommandManagerBarV2::addSketchGridButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec)
{
    QGridLayout* grid = nullptr;
    if (!grp.gridHost) {
        grp.gridHost = new QWidget(page.page);
        grid = new QGridLayout(grp.gridHost);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(2);
        grid->setVerticalSpacing(2);
        grp.bodyRow->addWidget(grp.gridHost);
    } else {
        grid = qobject_cast<QGridLayout*>(grp.gridHost->layout());
    }
    if (!grid) return;

    auto* btn = new QToolButton(grp.gridHost);
    btn->setObjectName(QStringLiteral("cmdV2_%1").arg(spec.id));
    btn->setProperty("cmdTier", QStringLiteral("grid"));
    btn->setIcon(ThemeManager::fusionIcon(spec.iconName, 16));
    btn->setIconSize(QSize(16, 16));
    btn->setText(spec.label);
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btn->setToolTip(spec.tooltip.isEmpty() ? spec.label : spec.tooltip);
    btn->setCheckable(spec.checkable);
    btn->setFixedHeight(27);

    const QString cid = spec.id;
    if (spec.checkable) {
        connect(btn, &QToolButton::toggled, this, [this, cid](bool) { emit commandTriggered(cid); });
    } else {
        connect(btn, &QToolButton::clicked, this, [this, cid]() { emit commandTriggered(cid); });
    }

    const int row = grp.gridItemCount / 4;
    const int col = grp.gridItemCount % 4;
    grid->addWidget(btn, row, col);
    ++grp.gridItemCount;

    if (!m_buttonById.contains(cid)) m_buttonById.insert(cid, btn);
    if (!m_tabByCommandId.contains(cid)) m_tabByCommandId.insert(cid, spec.tab);
    ++page.actionCount;
}

void CommandManagerBarV2::setActiveDomainTab(ModernDomainTab tab)
{
    const int idx = static_cast<int>(tab);
    if (idx < 0 || idx >= kDomainTabCount) return;
    if (tab != ModernDomainTab::Sketch) m_prevNonSketchTab = tab;
    if (tab != ModernDomainTab::SurfaceSubD) m_prevNonSurfaceTab = tab;
    const bool changed = (m_activeTab != tab);
    m_activeTab = tab;

    if (QPushButton* btn = m_tabButtons[static_cast<std::size_t>(idx)]) {
        const QSignalBlocker b(btn);
        btn->setChecked(true);
    }
    if (m_toolStack) m_toolStack->setCurrentIndex(idx);
    if (changed) emit domainTabChanged(tab);
}

void CommandManagerBarV2::setActiveWorkflowTab(TubeCAD::App::WorkflowTab wfTab)
{
    setActiveDomainTab(fromWorkflowTab(wfTab));
}

void CommandManagerBarV2::setSketchModeActive(bool active)
{
    m_sketchModeActive = active;
    updateExitSketchHeroVisual();
    if (active) setActiveDomainTab(ModernDomainTab::Sketch);
    else if (m_activeTab == ModernDomainTab::Sketch) setActiveDomainTab(m_prevNonSketchTab);
}

void CommandManagerBarV2::updateExitSketchHeroVisual()
{
    if (!m_exitSketchHeroBtn) return;
    if (m_sketchModeActive) {
        m_exitSketchHeroBtn->setText(QStringLiteral("Exit\nSketch"));
        m_exitSketchHeroBtn->setIcon(ThemeManager::fusionIcon(QStringLiteral("sketch_finish"), 22));
        m_exitSketchHeroBtn->setProperty("exitSketchHero", true);
    } else {
        m_exitSketchHeroBtn->setText(QStringLiteral("New\nSketch"));
        m_exitSketchHeroBtn->setIcon(ThemeManager::fusionIcon(QStringLiteral("sketch_new"), 22));
        m_exitSketchHeroBtn->setProperty("exitSketchHero", false);
    }
    repolish(m_exitSketchHeroBtn);
}

void CommandManagerBarV2::setSubDModeActive(bool active)
{
    m_subDModeActive = active;
    updateExitSubDHeroVisual();
    if (active) setActiveDomainTab(ModernDomainTab::SurfaceSubD);
}

void CommandManagerBarV2::updateExitSubDHeroVisual()
{
    if (m_subDMainBtn) {
        m_subDMainBtn->setIcon(ThemeManager::fusionIcon(
            m_subDModeActive ? QStringLiteral("sf_subd_finish") : QStringLiteral("sf_subd_start"), 22));
        m_subDMainBtn->setToolTip(m_subDModeActive
            ? QStringLiteral("Finish Sub-D session and convert to Direct C2 NURBS B-Rep")
            : QStringLiteral("Enter Sub-D editing session (click arrow for Convert Settings / Cancel)"));
        m_subDMainBtn->setProperty("exitSubDHero", m_subDModeActive);
        repolish(m_subDMainBtn);
    }
    if (m_subDArrowBtn) {
        m_subDArrowBtn->setText(m_subDModeActive
            ? QStringLiteral("Finish \u25BE")
            : QStringLiteral("Sub-D \u25BE"));
        m_subDArrowBtn->setProperty("exitSubDHero", m_subDModeActive);
        repolish(m_subDArrowBtn);
    }
}

void CommandManagerBarV2::setActionChecked(const QString& commandId, bool checked)
{
    if (QToolButton* btn = m_buttonById.value(commandId, nullptr); btn && btn->isCheckable()) {
        const QSignalBlocker b(btn);
        btn->setChecked(checked);
    }
}

bool CommandManagerBarV2::locateAndFlashCommand(const QString& commandId)
{
    if (!m_tabByCommandId.contains(commandId)) return false;
    setActiveDomainTab(m_tabByCommandId.value(commandId));
    QToolButton* btn = m_buttonById.value(commandId, nullptr);
    if (!btn) return false;
    btn->setProperty("locateFlash", true);
    repolish(btn);
    QPointer<QToolButton> guard(btn);
    QTimer::singleShot(1400, this, [guard]() {
        if (!guard) return;
        guard->setProperty("locateFlash", false);
        repolish(guard);
    });
    return true;
}

QToolButton* CommandManagerBarV2::actionButton(const QString& commandId) const
{
    return m_buttonById.value(commandId, nullptr);
}

QPushButton* CommandManagerBarV2::domainTabButton(ModernDomainTab tab) const
{
    const int idx = static_cast<int>(tab);
    return (idx >= 0 && idx < kDomainTabCount) ? m_tabButtons[static_cast<std::size_t>(idx)] : nullptr;
}

int CommandManagerBarV2::actionCountForTab(ModernDomainTab tab) const
{
    const int idx = static_cast<int>(tab);
    return (idx >= 0 && idx < kDomainTabCount) ? m_pages[static_cast<std::size_t>(idx)].actionCount : 0;
}

} // namespace TubeCAD::UI
