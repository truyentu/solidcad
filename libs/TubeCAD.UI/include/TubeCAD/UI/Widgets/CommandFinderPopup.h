// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/CommandFinderPopup.h
#pragma once

#include <QFrame>
#include <QString>

#include <vector>

class QEvent;
class QKeyEvent;
class QLineEdit;
class QVBoxLayout;

namespace TubeCAD::UI {

struct FinderCommandItem {
    QString id;
    QString label;
    QString tabName;
    QString iconName;
    QString shortcut;
    QString keywords;
};

class CommandFinderPopup : public QFrame {
    Q_OBJECT

public:
    explicit CommandFinderPopup(QWidget* parent = nullptr);
    ~CommandFinderPopup() override = default;

    void setCommands(std::vector<FinderCommandItem> commands);
    void openAnchored(const QPoint& topLeftInParent, const QRect& parentBounds);
    void setFilterText(const QString& text);
    int visibleMatchCount() const { return static_cast<int>(m_matches.size()); }
    QString selectedCommandId() const;

signals:
    void commandTriggered(const QString& commandId);
    void locateRequested(const QString& commandId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void rebuildResults(const QString& query);
    void moveSelection(int delta);

    QLineEdit* m_searchEdit = nullptr;
    QWidget* m_listHost = nullptr;
    QVBoxLayout* m_listLayout = nullptr;
    std::vector<FinderCommandItem> m_allCommands;
    std::vector<FinderCommandItem> m_matches;
    int m_selectedIndex = 0;
};

} // namespace TubeCAD::UI
