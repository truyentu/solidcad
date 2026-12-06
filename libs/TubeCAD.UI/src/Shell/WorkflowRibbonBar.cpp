// libs/TubeCAD.UI/src/Shell/WorkflowRibbonBar.cpp
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

struct TabSpec {
    TubeCAD::App::WorkflowTab tab;
    const char* label;
    bool contextualSketch;
};

constexpr TabSpec kTabSpecs[6] = {
    {TubeCAD::App::WorkflowTab::ScanPrep,      "1. Scan && Prep",      false},
    {TubeCAD::App::WorkflowTab::DatumSTL,      "2. Datum (STL)",       false},
    {TubeCAD::App::WorkflowTab::Solid3D,       "3. 3D Part",           false},
    {TubeCAD::App::WorkflowTab::TubeFrame,     "4. Tube Frame",        false},
    {TubeCAD::App::WorkflowTab::InspectExport, "5. Inspect && Export", false},
    {TubeCAD::App::WorkflowTab::Sketch2D,      "SKETCH 2D",            true}
};

} // namespace

WorkflowRibbonBar::WorkflowRibbonBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("WorkflowRibbonBar"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* headerFrame = new QFrame(this);
    headerFrame->setObjectName(QStringLiteral("RibbonHeaderStrip"));
    buildHeaderStrip(headerFrame);
    rootLayout->addWidget(headerFrame);

    auto* toolStripFrame = new QFrame(this);
    toolStripFrame->setObjectName(QStringLiteral("RibbonToolStrip"));
    buildToolStrip(toolStripFrame);
    rootLayout->addWidget(toolStripFrame);

    setActiveTab(TubeCAD::App::WorkflowTab::ScanPrep);
    setSketchModeActive(false);
    setThemeDisplay(FusionTheme::PhotoBoothLight);
}

int WorkflowRibbonBar::tabToIndex(TubeCAD::App::WorkflowTab tab) {
    switch (tab) {
        case TubeCAD::App::WorkflowTab::ScanPrep:      return 0;
        case TubeCAD::App::WorkflowTab::DatumSTL:      return 1;
        case TubeCAD::App::WorkflowTab::Solid3D:       return 2;
        case TubeCAD::App::WorkflowTab::TubeFrame:     return 3;
        case TubeCAD::App::WorkflowTab::InspectExport: return 4;
        case TubeCAD::App::WorkflowTab::Sketch2D:      return 5;
        case TubeCAD::App::WorkflowTab::ViewportHud:   return -1;
    }
    return -1;
}

QString WorkflowRibbonBar::defaultIconForTab(TubeCAD::App::WorkflowTab tab) {
    switch (tab) {
        case TubeCAD::App::WorkflowTab::ScanPrep:      return QStringLiteral("import_stl");
        case TubeCAD::App::WorkflowTab::DatumSTL:      return QStringLiteral("fit_plane");
        case TubeCAD::App::WorkflowTab::Solid3D:       return QStringLiteral("extrude");
        case TubeCAD::App::WorkflowTab::TubeFrame:     return QStringLiteral("tube_route");
        case TubeCAD::App::WorkflowTab::InspectExport: return QStringLiteral("export_pack");
        case TubeCAD::App::WorkflowTab::Sketch2D:      return QStringLiteral("sketch_new");
        case TubeCAD::App::WorkflowTab::ViewportHud:   return QStringLiteral("measure");
    }
    return QStringLiteral("extrude");
}

void WorkflowRibbonBar::buildHeaderStrip(QWidget* headerHost) {
    auto* layout = new QHBoxLayout(headerHost);
    layout->setContentsMargins(10, 4, 10, 0);
    layout->setSpacing(8);

    auto* wsFrame = new QFrame(headerHost);
    wsFrame->setObjectName(QStringLiteral("WorkspaceSwitcherFrame"));
    auto* wsLayout = new QHBoxLayout(wsFrame);
    wsLayout->setContentsMargins(2, 2, 2, 2);
    wsLayout->setSpacing(2);

    m_workspaceGroup = new QButtonGroup(this);
    m_workspaceGroup->setExclusive(true);

    m_designButton = new QPushButton(QStringLiteral("DESIGN"), wsFrame);
    m_designButton->setProperty("workspacePill", true);
    m_designButton->setCheckable(true);
    m_designButton->setChecked(true);
    m_workspaceGroup->addButton(m_designButton, 0);
    wsLayout->addWidget(m_designButton);

    m_fabricateButton = new QPushButton(QStringLiteral("FABRICATE"), wsFrame);
    m_fabricateButton->setProperty("workspacePill", true);
    m_fabricateButton->setCheckable(true);
    m_workspaceGroup->addButton(m_fabricateButton, 1);
    wsLayout->addWidget(m_fabricateButton);

    connect(m_designButton, &QPushButton::clicked, this, [this]() {
        if (m_workspaceMode != TubeCAD::App::WorkspaceMode::Design) {
            m_workspaceMode = TubeCAD::App::WorkspaceMode::Design;
            emit workspaceModeChanged(m_workspaceMode);
        }
    });
    connect(m_fabricateButton, &QPushButton::clicked, this, [this]() {
        if (m_workspaceMode != TubeCAD::App::WorkspaceMode::FabricateCAM) {
            m_workspaceMode = TubeCAD::App::WorkspaceMode::FabricateCAM;
            emit workspaceModeChanged(m_workspaceMode);
        }
    });

    layout->addWidget(wsFrame, 0, Qt::AlignVCenter);
    layout->addSpacing(6);

    m_tabGroup = new QButtonGroup(this);
    m_tabGroup->setExclusive(true);

    for (int i = 0; i < kRibbonTabCount; ++i) {
        const auto& spec = kTabSpecs[i];
        auto* btn = new QPushButton(QString::fromLatin1(spec.label), headerHost);
        btn->setCheckable(true);
        btn->setProperty(spec.contextualSketch ? "contextualSketchTab" : "workflowTab", true);
        if (spec.contextualSketch) {
            btn->setIcon(ThemeManager::fusionIcon(QStringLiteral("sketch_new"), 16));
            btn->setIconSize(QSize(16, 16));
            btn->setVisible(false);
        }
        m_tabGroup->addButton(btn, i);
        m_tabButtons[static_cast<std::size_t>(i)] = btn;
        layout->addWidget(btn, 0, Qt::AlignBottom);

        const auto tab = spec.tab;
        connect(btn, &QPushButton::clicked, this, [this, tab]() {
            setActiveTab(tab);
        });
    }

    m_finishSketchButton = new QPushButton(QStringLiteral("Finish Sketch"), headerHost);
    m_finishSketchButton->setObjectName(QStringLiteral("FinishSketchButton"));
    m_finishSketchButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("sketch_finish"), 16));
    m_finishSketchButton->setIconSize(QSize(16, 16));
    m_finishSketchButton->setVisible(false);
    connect(m_finishSketchButton, &QPushButton::clicked, this, [this]() {
        emit finishSketchRequested();
    });
    layout->addWidget(m_finishSketchButton, 0, Qt::AlignVCenter);

    layout->addStretch(1);

    m_themeToggleButton = new QPushButton(QStringLiteral("Photo Booth"), headerHost);
    m_themeToggleButton->setObjectName(QStringLiteral("ThemeToggleButton"));
    m_themeToggleButton->setIcon(ThemeManager::fusionIcon(QStringLiteral("theme_toggle"), 16));
    m_themeToggleButton->setIconSize(QSize(16, 16));
    m_themeToggleButton->setToolTip(QStringLiteral("Switch Autodesk Fusion 360 Light / Dark Theme"));
    connect(m_themeToggleButton, &QPushButton::clicked, this, [this]() {
        emit themeToggleRequested();
    });
    layout->addWidget(m_themeToggleButton, 0, Qt::AlignVCenter);
}

void WorkflowRibbonBar::buildToolStrip(QWidget* stripHost) {
    auto* stripLayout = new QVBoxLayout(stripHost);
    stripLayout->setContentsMargins(8, 4, 8, 4);
    stripLayout->setSpacing(0);

    m_toolStack = new QStackedWidget(stripHost);
    m_toolStack->setMinimumHeight(64);
    stripLayout->addWidget(m_toolStack);

    for (int i = 0; i < kRibbonTabCount; ++i) {
        auto* page = new QWidget(m_toolStack);
        auto* pageLayout = new QHBoxLayout(page);
        pageLayout->setContentsMargins(0, 0, 0, 0);
        pageLayout->setSpacing(6);
        pageLayout->addStretch(1);

        m_pages[static_cast<std::size_t>(i)] = TabPageData{page, pageLayout, {}, 0, 0};
        m_toolStack->addWidget(page);
    }
}

QHBoxLayout* WorkflowRibbonBar::ensureGroupLayout(TabPageData& pageData, const QString& groupName) {
    const QString key = groupName.trimmed().isEmpty() ? QStringLiteral("Tools") : groupName.trimmed();
    const auto it = pageData.groupButtonLayouts.constFind(key);
    if (it != pageData.groupButtonLayouts.constEnd()) {
        return it.value();
    }

    // Insert before the trailing stretch item.
    const int insertPos = std::max(0, pageData.pageLayout->count() - 1);
    if (pageData.groupCount > 0) {
        auto* divider = new QFrame(pageData.page);
        divider->setObjectName(QStringLiteral("RibbonGroupDivider"));
        divider->setFrameShape(QFrame::VLine);
        pageData.pageLayout->insertWidget(insertPos, divider);
    }

    auto* groupWidget = new QWidget(pageData.page);
    auto* groupVBox = new QVBoxLayout(groupWidget);
    groupVBox->setContentsMargins(2, 0, 2, 0);
    groupVBox->setSpacing(1);

    auto* buttonsRow = new QHBoxLayout();
    buttonsRow->setContentsMargins(0, 0, 0, 0);
    buttonsRow->setSpacing(3);
    groupVBox->addLayout(buttonsRow);

    auto* footerLabel = new QLabel(key.toUpper(), groupWidget);
    footerLabel->setProperty("ribbonGroupLabel", true);
    footerLabel->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);
    groupVBox->addWidget(footerLabel);

    pageData.pageLayout->insertWidget(std::max(0, pageData.pageLayout->count() - 1), groupWidget);
    pageData.groupButtonLayouts.insert(key, buttonsRow);
    ++pageData.groupCount;
    return buttonsRow;
}

void WorkflowRibbonBar::populateFromRegistry(const TubeCAD::App::CommandRegistry& registry) {
    clearActions();
    for (const auto& desc : registry.allDescriptors()) {
        if (tabToIndex(desc.tab) < 0) {
            continue;
        }
        const QString icon = desc.iconPath.trimmed().isEmpty()
            ? defaultIconForTab(desc.tab)
            : desc.iconPath;
        const QString tip = desc.tooltip.isEmpty() ? desc.label : desc.tooltip;
        addTabAction(desc.tab, desc.ribbonGroup, desc.id, desc.label, icon, tip, false);
    }
}

void WorkflowRibbonBar::addTabAction(
    TubeCAD::App::WorkflowTab tab,
    const QString& groupName,
    const QString& id,
    const QString& label,
    const QString& iconName,
    const QString& tooltip,
    bool checkable)
{
    const int idx = tabToIndex(tab);
    if (idx < 0 || id.trimmed().isEmpty() || m_buttonById.contains(id)) {
        return;
    }

    TabPageData& pageData = m_pages[static_cast<std::size_t>(idx)];
    QHBoxLayout* row = ensureGroupLayout(pageData, groupName);

    auto* btn = new QToolButton(pageData.page);
    btn->setObjectName(QStringLiteral("ribbonBtn_%1").arg(id));
    btn->setProperty("ribbonTool", true);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setIconSize(QSize(24, 24));
    btn->setIcon(ThemeManager::fusionIcon(
        iconName.trimmed().isEmpty() ? defaultIconForTab(tab) : iconName, 24));
    btn->setText(label);
    btn->setToolTip(tooltip.isEmpty() ? label : tooltip);
    btn->setCheckable(checkable);

    const QString capturedId = id;
    connect(btn, &QToolButton::clicked, this, [this, capturedId]() {
        emit commandTriggered(capturedId);
    });

    row->addWidget(btn);
    m_buttonById.insert(id, btn);
    ++pageData.actionCount;
}

void WorkflowRibbonBar::clearActions() {
    for (auto& pageData : m_pages) {
        while (pageData.pageLayout->count() > 1) {
            QLayoutItem* item = pageData.pageLayout->takeAt(0);
            if (item == nullptr) {
                break;
            }
            if (QWidget* w = item->widget()) {
                const auto childButtons = w->findChildren<QToolButton*>();
                for (QToolButton* btn : childButtons) {
                    btn->disconnect(this);
                }
                w->disconnect(this);
                w->hide();
                w->deleteLater();
            }
            delete item;
        }
        pageData.groupButtonLayouts.clear();
        pageData.groupCount = 0;
        pageData.actionCount = 0;
    }
    m_buttonById.clear();
}

void WorkflowRibbonBar::bindCoordinator(TubeCAD::App::InteractionCoordinator* coordinator) {
    for (const auto& conn : m_coordinatorConnections) QObject::disconnect(conn);
    m_coordinatorConnections.clear();
    m_coordinator = coordinator;
    if (!coordinator) return;

    setWorkspaceMode(coordinator->workspaceMode());
    setSketchModeActive(coordinator->isInSketchMode());

    m_coordinatorConnections.push_back(connect(
        coordinator, &TubeCAD::App::InteractionCoordinator::stateChanged, this,
        [this](TubeCAD::App::InteractionState) {
            if (!m_coordinator.isNull()) setSketchModeActive(m_coordinator->isInSketchMode());
        }));
    m_coordinatorConnections.push_back(connect(
        coordinator, &TubeCAD::App::InteractionCoordinator::workspaceModeChanged, this,
        [this](TubeCAD::App::WorkspaceMode mode) { setWorkspaceMode(mode); }));
}

void WorkflowRibbonBar::setActiveTab(TubeCAD::App::WorkflowTab tab) {
    const int idx = tabToIndex(tab);
    if (idx < 0) return;
    if (tab != TubeCAD::App::WorkflowTab::Sketch2D) m_previousNonSketchTab = tab;
    const bool changed = (m_activeTab != tab);
    m_activeTab = tab;

    if (QPushButton* btn = m_tabButtons[static_cast<std::size_t>(idx)]) {
        const QSignalBlocker blocker(btn);
        btn->setChecked(true);
    }
    if (m_toolStack) m_toolStack->setCurrentIndex(idx);
    if (changed) emit activeTabChanged(tab);
}

void WorkflowRibbonBar::setSketchModeActive(bool active) {
    m_sketchModeActive = active;
    const int sketchIdx = tabToIndex(TubeCAD::App::WorkflowTab::Sketch2D);
    if (sketchIdx >= 0 && m_tabButtons[static_cast<std::size_t>(sketchIdx)]) {
        m_tabButtons[static_cast<std::size_t>(sketchIdx)]->setVisible(active);
    }
    if (m_finishSketchButton) m_finishSketchButton->setVisible(active);
    if (active) setActiveTab(TubeCAD::App::WorkflowTab::Sketch2D);
    else if (m_activeTab == TubeCAD::App::WorkflowTab::Sketch2D) setActiveTab(m_previousNonSketchTab);
}

bool WorkflowRibbonBar::isSketchTabVisible() const {
    const int sketchIdx = tabToIndex(TubeCAD::App::WorkflowTab::Sketch2D);
    QPushButton* btn = (sketchIdx >= 0) ? m_tabButtons[static_cast<std::size_t>(sketchIdx)] : nullptr;
    return btn != nullptr && !btn->isHidden();
}

void WorkflowRibbonBar::setWorkspaceMode(TubeCAD::App::WorkspaceMode mode) {
    m_workspaceMode = mode;
    const QSignalBlocker b1(m_designButton);
    const QSignalBlocker b2(m_fabricateButton);
    if (m_designButton) m_designButton->setChecked(mode == TubeCAD::App::WorkspaceMode::Design);
    if (m_fabricateButton) m_fabricateButton->setChecked(mode == TubeCAD::App::WorkspaceMode::FabricateCAM);
}

void WorkflowRibbonBar::setThemeDisplay(FusionTheme theme) {
    if (m_themeToggleButton) m_themeToggleButton->setText(ThemeManager::themeDisplayName(theme));
}

QToolButton* WorkflowRibbonBar::actionButton(const QString& commandId) const {
    return m_buttonById.value(commandId, nullptr);
}

QPushButton* WorkflowRibbonBar::tabButton(TubeCAD::App::WorkflowTab tab) const {
    const int idx = tabToIndex(tab);
    return (idx >= 0) ? m_tabButtons[static_cast<std::size_t>(idx)] : nullptr;
}

QPushButton* WorkflowRibbonBar::workspaceButton(TubeCAD::App::WorkspaceMode mode) const {
    return (mode == TubeCAD::App::WorkspaceMode::FabricateCAM) ? m_fabricateButton : m_designButton;
}

int WorkflowRibbonBar::actionCountForTab(TubeCAD::App::WorkflowTab tab) const {
    const int idx = tabToIndex(tab);
    return (idx >= 0) ? m_pages[static_cast<std::size_t>(idx)].actionCount : 0;
}

} // namespace TubeCAD::UI
