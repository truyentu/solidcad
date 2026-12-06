// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/SceneBrowserPanel.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>

#include <QFrame>
#include <QHash>
#include <QString>

#include <array>
#include <memory>
#include <vector>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace TubeCAD::UI {

class SceneBrowserPanel : public QFrame {
    Q_OBJECT

public:
    enum class Category {
        Scans = 0,
        ReferenceDatums = 1,
        Sketches = 2,
        SolidBodies = 3,
        RollCageTubes = 4
    };

    explicit SceneBrowserPanel(QWidget* parent = nullptr);
    ~SceneBrowserPanel() override;

    void addItem(
        Category category,
        const QString& id,
        const QString& label,
        bool visible = true,
        bool locked = false);
    void removeItem(const QString& id);
    void clearCategory(Category category);
    void clearAllItems();

    void setItemVisible(const QString& id, bool visible);
    void setItemLocked(const QString& id, bool locked);
    void selectItemById(const QString& id);

    void setDfmStatusText(
        const QString& text,
        TubeCAD::App::DiagnosticSeverity severity =
            TubeCAD::App::DiagnosticSeverity::Info);
    QString dfmStatusText() const;
    TubeCAD::App::DiagnosticSeverity dfmStatusSeverity() const noexcept { return m_dfmSeverity; }

    int categoryCount() const { return kCategoryCount; }
    int itemCount(Category category) const;
    QTreeWidgetItem* categoryRoot(Category category) const;
    QTreeWidgetItem* findItem(const QString& id) const;
    QTreeWidget* treeWidget() const { return m_tree; }

signals:
    void itemVisibilityToggled(const QString& id, bool visible);
    void itemLockToggled(const QString& id, bool locked);
    void itemSelected(const QString& id);
    void itemDoubleClicked(const QString& id);
    void itemHovered(const QString& id);
    void itemContextMenuRequested(const QString& id, const QPoint& globalPos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class DispatchGuard;

    static constexpr int kCategoryCount = 5;
    static constexpr int kColName = 0;
    static constexpr int kColVisible = 1;
    static constexpr int kColLocked = 2;

    static int categoryIndex(Category category);

    void handleItemChanged(QTreeWidgetItem* item, int column);
    void handleSelectionChanged();
    void handleItemDoubleClicked(QTreeWidgetItem* item, int column);
    void handleItemEntered(QTreeWidgetItem* item, int column);
    void handleContextMenuRequested(const QPoint& pos);
    void disposeTreeItem(QTreeWidgetItem* item);
    void scheduleDeferredFlush();

    QLabel* m_titleLabel = nullptr;
    QTreeWidget* m_tree = nullptr;
    QLabel* m_dfmFooter = nullptr;
    TubeCAD::App::DiagnosticSeverity m_dfmSeverity = TubeCAD::App::DiagnosticSeverity::Info;
    std::array<QTreeWidgetItem*, kCategoryCount> m_categoryRoots{};
    QHash<QString, QTreeWidgetItem*> m_itemById;
    bool m_updating = false;
    int m_dispatchDepth = 0;
    bool m_flushScheduled = false;
    std::vector<std::unique_ptr<QTreeWidgetItem>> m_deferredDeletes;
};

} // namespace TubeCAD::UI
