// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>

#include <QFrame>
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QString>

#include <array>
#include <vector>

class QEvent;
class QLabel;
class QLineEdit;
class QSplitter;
class QTreeWidget;
class QTreeWidgetItem;

namespace TubeCAD::UI {

struct SidebarHistoryEntry {
    QString id;              // e.g. "feature_5", "sketch_3", "datum_xy"
    QString label;           // display name
    QString iconName;        // SVG icon name
    QString metricBadge;     // e.g. "25.0 mm", "2 DOF", "R4.0"
    QString kindTag;         // "feature", "sketch", "datum"
    bool suppressed = false;
    bool hasError = false;
    bool rolledBack = false;
    std::vector<SidebarHistoryEntry> children; // consumed sketches nested under parent feature
};

class DualZoneSidebarPanel : public QFrame {
    Q_OBJECT

public:
    enum class EntityFolder {
        Scans = 0,
        SolidBodies = 1,
        SheetMetalBodies = 2,
        TubeCutList = 3,
        SurfaceBodies = 4
    };

    explicit DualZoneSidebarPanel(QWidget* parent = nullptr);
    ~DualZoneSidebarPanel() override = default;

    // Zone A: Origin & Parametric Feature History
    void setOriginDatums(const std::vector<SidebarHistoryEntry>& datums);
    void setHistoryEntries(const std::vector<SidebarHistoryEntry>& entries);
    void setRollbackPosition(int featureOrdinal, int totalFeatures);
    void selectHistoryItem(const QString& id);

    // Zone B: Entities & Cut-List (3 Accordion Folders)
    void upsertEntity(
        EntityFolder folder,
        const QString& id,
        const QString& label,
        const QString& metricBadge = QString(),
        bool visible = true,
        bool locked = false,
        bool hasError = false);
    void removeEntity(const QString& id);
    void clearEntityFolder(EntityFolder folder);
    void setEntityVisible(const QString& id, bool visible);
    void setEntityLocked(const QString& id, bool locked);
    void setEntityKeepOut(const QString& id, bool enabled);
    bool isEntityKeepOut(const QString& id) const;
    int keepOutEntityCount() const { return static_cast<int>(m_keepOutEntityIds.size()); }
    void selectEntity(const QString& id);

    void setDfmStatus(const QString& text, TubeCAD::App::DiagnosticSeverity severity);
    QString dfmStatusText() const;

    // Filter & inspection helpers
    void setFilterText(const QString& text);
    QString filterText() const;
    bool isOriginFolderExpanded() const;
    int visibleHistoryCount() const;
    int entityCount(EntityFolder folder) const;
    QTreeWidget* historyTree() const { return m_historyTree; }
    QTreeWidget* entitiesTree() const { return m_entitiesTree; }
    QLabel* rollbackStrip() const { return m_rollbackStrip; }

signals:
    void historyItemSelected(const QString& id);
    void historyItemDoubleClicked(const QString& id);
    void historyItemContextMenuRequested(const QString& id, const QPoint& globalPos);
    void rollbackOrdinalDragged(int featureOrdinal);
    void rollbackResetRequested();

    void entitySelected(const QString& id);
    void entityDoubleClicked(const QString& id);
    void entityVisibilityToggled(const QString& id, bool visible);
    void entityLockToggled(const QString& id, bool locked);
    void entityKeepOutToggled(const QString& id, bool enabled);
    void entityContextMenuRequested(const QString& id, const QPoint& globalPos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    static constexpr int kFolderCount = 5;
    static constexpr int kIdRole = Qt::UserRole + 1;
    static constexpr int kKindRole = Qt::UserRole + 2;
    static constexpr int kErrorRole = Qt::UserRole + 3;
    static constexpr int kVisRole = Qt::UserRole + 4;
    static constexpr int kLockRole = Qt::UserRole + 5;
    static constexpr int kKeepOutRole = Qt::UserRole + 6;

    QTreeWidgetItem* createHistoryItem(const SidebarHistoryEntry& e, QTreeWidgetItem* parent);
    void applyFilter(const QString& query);
    void updateFolderHeaders();
    void updateEntityRowIcons(QTreeWidgetItem* item, bool hovered);
    int computeRollbackOrdinalFromGlobalY(int globalY) const;

    QLineEdit* m_filterEdit = nullptr;
    QSplitter* m_splitter = nullptr;

    QLabel* m_historyHeaderLabel = nullptr;
    QTreeWidget* m_historyTree = nullptr;
    QTreeWidgetItem* m_originRoot = nullptr;
    QLabel* m_rollbackStrip = nullptr;

    QLabel* m_entitiesHeaderLabel = nullptr;
    QLabel* m_dfmPill = nullptr;
    QTreeWidget* m_entitiesTree = nullptr;
    std::array<QTreeWidgetItem*, kFolderCount> m_folderRoots{};

    QHash<QString, QTreeWidgetItem*> m_historyById;
    QHash<QString, QTreeWidgetItem*> m_entityById;
    QSet<QString> m_keepOutEntityIds;
    QTreeWidgetItem* m_hoveredEntityItem = nullptr;

    int m_totalFeatures = 0;
    int m_rollbackOrdinal = -1;
    bool m_draggingRollback = false;
    bool m_rollbackDraggedMoved = false;
    int m_lastDraggedOrdinal = -2;
    bool m_updating = false;
};

} // namespace TubeCAD::UI
