// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h
#pragma once

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QFrame>
#include <QString>

class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

namespace TubeCAD::UI {

class ModernHeaderBar : public QFrame {
    Q_OBJECT

public:
    explicit ModernHeaderBar(QWidget* parent = nullptr);
    ~ModernHeaderBar() override = default;

    void setAppMenu(QMenu* menu);
    QMenu* appMenu() const { return m_appMenu; }

    void setDocumentTitle(const QString& title, bool dirty = false);
    QString documentTitle() const { return m_docTitle; }
    bool isDocumentDirty() const { return m_dirty; }

    void setSketchContext(bool active, const QString& sketchName = QString(), const QString& planeName = QString());
    bool isSketchContextVisible() const;

    void setSubDContext(bool active, const QString& subDName = QString(), int quadCount = 0);
    bool isSubDContextVisible() const;
    QString subDContextText() const;

    void setSubDProgress(bool active, const QString& stageText = QString(), int pct = -1);
    bool isSubDProgressVisible() const;

    void setCopilotLevelDisplay(int levelIndex);
    void setThemeDisplay(FusionTheme theme);

    QToolButton* menuButton() const { return m_menuButton; }
    QPushButton* searchButton() const { return m_searchButton; }
    QToolButton* copilotButton() const { return m_copilotButton; }
    QToolButton* themeButton() const { return m_themeButton; }

signals:
    void quickCommandTriggered(const QString& commandId);
    void commandFinderRequested();
    void copilotPaletteRequested();
    void copilotLevelSelected(int levelIndex);
    void themeToggleRequested();
    void subDProgressCancelRequested();

private:
    QToolButton* makeQuickBtn(const QString& id, const QString& icon, const QString& tooltip);
    void rebuildCopilotMenu();

    QToolButton* m_menuButton = nullptr;
    QMenu* m_appMenu = nullptr;
    QLabel* m_docTitleLabel = nullptr;
    QLabel* m_sketchPill = nullptr;
    QLabel* m_subDPill = nullptr;
    QLabel* m_subDProgressPill = nullptr;
    QToolButton* m_subDCancelBtn = nullptr;
    QPushButton* m_searchButton = nullptr;
    QToolButton* m_copilotButton = nullptr;
    QMenu* m_copilotMenu = nullptr;
    QToolButton* m_themeButton = nullptr;

    QString m_docTitle = QStringLiteral("Untitled");
    bool m_dirty = false;
    int m_copilotLevel = 0;
};

} // namespace TubeCAD::UI
