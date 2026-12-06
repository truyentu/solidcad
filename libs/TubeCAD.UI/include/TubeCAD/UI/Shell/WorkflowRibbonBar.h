// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/WorkflowRibbonBar.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QHash>
#include <QMetaObject>
#include <QPointer>
#include <QString>
#include <QWidget>

#include <array>
#include <vector>

class QButtonGroup;
class QHBoxLayout;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace TubeCAD::App {
class CommandRegistry;
class InteractionCoordinator;
} // namespace TubeCAD::App

namespace TubeCAD::UI {

class WorkflowRibbonBar : public QWidget {
    Q_OBJECT

public:
    explicit WorkflowRibbonBar(QWidget* parent = nullptr);
    ~WorkflowRibbonBar() override = default;

    void populateFromRegistry(const TubeCAD::App::CommandRegistry& registry);
    void addTabAction(
        TubeCAD::App::WorkflowTab tab,
        const QString& groupName,
        const QString& id,
        const QString& label,
        const QString& iconName,
        const QString& tooltip = QString(),
        bool checkable = false);
    void clearActions();

    void bindCoordinator(TubeCAD::App::InteractionCoordinator* coordinator);

    void setActiveTab(TubeCAD::App::WorkflowTab tab);
    TubeCAD::App::WorkflowTab activeTab() const { return m_activeTab; }

    void setSketchModeActive(bool active);
    bool isSketchModeActive() const { return m_sketchModeActive; }
    bool isSketchTabVisible() const;

    void setWorkspaceMode(TubeCAD::App::WorkspaceMode mode);
    TubeCAD::App::WorkspaceMode workspaceMode() const { return m_workspaceMode; }

    void setThemeDisplay(FusionTheme theme);

    QToolButton* actionButton(const QString& commandId) const;
    QPushButton* tabButton(TubeCAD::App::WorkflowTab tab) const;
    QPushButton* finishSketchButton() const { return m_finishSketchButton; }
    QPushButton* themeToggleButton() const { return m_themeToggleButton; }
    QPushButton* workspaceButton(TubeCAD::App::WorkspaceMode mode) const;

    int actionCountForTab(TubeCAD::App::WorkflowTab tab) const;
    int totalActionCount() const { return static_cast<int>(m_buttonById.size()); }

signals:
    void commandTriggered(const QString& commandId);
    void workspaceModeChanged(TubeCAD::App::WorkspaceMode mode);
    void finishSketchRequested();
    void themeToggleRequested();
    void activeTabChanged(TubeCAD::App::WorkflowTab tab);

private:
    static constexpr int kRibbonTabCount = 6;

    struct TabPageData {
        QWidget* page = nullptr;
        QHBoxLayout* pageLayout = nullptr;
        QHash<QString, QHBoxLayout*> groupButtonLayouts;
        int groupCount = 0;
        int actionCount = 0;
    };

    static int tabToIndex(TubeCAD::App::WorkflowTab tab);
    static QString defaultIconForTab(TubeCAD::App::WorkflowTab tab);

    void buildHeaderStrip(QWidget* headerHost);
    void buildToolStrip(QWidget* stripHost);
    QHBoxLayout* ensureGroupLayout(TabPageData& pageData, const QString& groupName);

    QButtonGroup* m_workspaceGroup = nullptr;
    QPushButton* m_designButton = nullptr;
    QPushButton* m_fabricateButton = nullptr;

    QButtonGroup* m_tabGroup = nullptr;
    std::array<QPushButton*, kRibbonTabCount> m_tabButtons{};
    QPushButton* m_finishSketchButton = nullptr;
    QPushButton* m_themeToggleButton = nullptr;

    QStackedWidget* m_toolStack = nullptr;
    std::array<TabPageData, kRibbonTabCount> m_pages{};
    QHash<QString, QToolButton*> m_buttonById;

    TubeCAD::App::WorkflowTab m_activeTab = TubeCAD::App::WorkflowTab::ScanPrep;
    TubeCAD::App::WorkflowTab m_previousNonSketchTab = TubeCAD::App::WorkflowTab::ScanPrep;
    TubeCAD::App::WorkspaceMode m_workspaceMode = TubeCAD::App::WorkspaceMode::Design;
    bool m_sketchModeActive = false;

    QPointer<TubeCAD::App::InteractionCoordinator> m_coordinator;
    std::vector<QMetaObject::Connection> m_coordinatorConnections;
};

} // namespace TubeCAD::UI
