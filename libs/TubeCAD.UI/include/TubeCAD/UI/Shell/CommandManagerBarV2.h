// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>

#include <QFrame>
#include <QHash>
#include <QString>

#include <array>
#include <vector>

class QButtonGroup;
class QHBoxLayout;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace TubeCAD::UI {

enum class ModernDomainTab {
    Features = 0,
    Sketch = 1,
    SheetMetal = 2,
    SurfaceSubD = 3,
    TubeWeldments = 4,
    Scan3D = 5,
    EvaluateExport = 6
};

enum class RibbonItemTier {
    Hero,
    SplitHero,
    CompactStack,
    SketchGrid
};

struct SplitSubActionSpec {
    QString id;
    QString label;
    QString iconName;
    QString tooltip;
};

struct RibbonCommandItemSpec {
    ModernDomainTab tab = ModernDomainTab::Features;
    QString groupName;
    RibbonItemTier tier = RibbonItemTier::Hero;
    QString id;
    QString label;
    QString iconName;
    QString tooltip;
    bool checkable = false;
    std::vector<SplitSubActionSpec> subActions;
};

class CommandManagerBarV2 : public QFrame {
    Q_OBJECT

public:
    explicit CommandManagerBarV2(QWidget* parent = nullptr);
    ~CommandManagerBarV2() override = default;

    void setCommandSpecs(const std::vector<RibbonCommandItemSpec>& specs);
    void clearCommands();

    void setActiveDomainTab(ModernDomainTab tab);
    ModernDomainTab activeDomainTab() const { return m_activeTab; }

    void setActiveWorkflowTab(TubeCAD::App::WorkflowTab wfTab);
    static ModernDomainTab fromWorkflowTab(TubeCAD::App::WorkflowTab wfTab);
    static TubeCAD::App::WorkflowTab toWorkflowTab(ModernDomainTab tab);
    static QString domainTabLabel(ModernDomainTab tab);

    void setSketchModeActive(bool active);
    bool isSketchModeActive() const { return m_sketchModeActive; }
    void setSubDModeActive(bool active);
    bool isSubDModeActive() const { return m_subDModeActive; }
    QToolButton* subDMainButton() const { return m_subDMainBtn; }
    QToolButton* subDArrowButton() const { return m_subDArrowBtn; }
    ModernDomainTab previousNonSurfaceTab() const { return m_prevNonSurfaceTab; }
    void setActionChecked(const QString& commandId, bool checked);

    bool locateAndFlashCommand(const QString& commandId);
    QToolButton* actionButton(const QString& commandId) const;
    QPushButton* domainTabButton(ModernDomainTab tab) const;
    int actionCountForTab(ModernDomainTab tab) const;
    int totalActionCount() const { return static_cast<int>(m_buttonById.size()); }

signals:
    void commandTriggered(const QString& commandId);
    void finishSketchRequested();
    void finishSubDRequested();
    void domainTabChanged(TubeCAD::UI::ModernDomainTab tab);

private:
    static constexpr int kDomainTabCount = 7;

    struct GroupWidgets {
        QHBoxLayout* bodyRow = nullptr;
        QVBoxLayout* currentStackCol = nullptr;
        int currentStackCount = 0;
        QWidget* gridHost = nullptr;
        int gridItemCount = 0;
    };

    struct TabPage {
        QWidget* page = nullptr;
        QHBoxLayout* layout = nullptr;
        QHash<QString, GroupWidgets> groups;
        int groupCount = 0;
        int actionCount = 0;
    };

    GroupWidgets& ensureGroup(TabPage& page, const QString& groupName);
    void addHeroButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec);
    void addSplitHeroButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec);
    void addCompactStackButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec);
    void addSketchGridButton(TabPage& page, GroupWidgets& grp, const RibbonCommandItemSpec& spec);
    void updateExitSketchHeroVisual();
    void updateExitSubDHeroVisual();

    QStackedWidget* m_toolStack = nullptr;
    QButtonGroup* m_tabGroup = nullptr;
    std::array<QPushButton*, kDomainTabCount> m_tabButtons{};
    std::array<TabPage, kDomainTabCount> m_pages{};

    QHash<QString, QToolButton*> m_buttonById;
    QHash<QString, ModernDomainTab> m_tabByCommandId;
    QToolButton* m_exitSketchHeroBtn = nullptr;
    QToolButton* m_subDMainBtn = nullptr;
    QToolButton* m_subDArrowBtn = nullptr;

    ModernDomainTab m_activeTab = ModernDomainTab::Features;
    ModernDomainTab m_prevNonSketchTab = ModernDomainTab::Features;
    ModernDomainTab m_prevNonSurfaceTab = ModernDomainTab::Features;
    bool m_sketchModeActive = false;
    bool m_subDModeActive = false;
};

} // namespace TubeCAD::UI
