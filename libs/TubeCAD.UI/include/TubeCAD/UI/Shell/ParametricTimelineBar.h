// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ParametricTimelineBar.h
#pragma once

#include <QFrame>
#include <QHash>
#include <QPoint>
#include <QString>
#include <QStringList>

#include <vector>

class QHBoxLayout;
class QLabel;
class QScrollArea;
class QToolButton;
class QWidget;

namespace TubeCAD::UI {

class ParametricTimelineBar : public QFrame {
    Q_OBJECT

public:
    explicit ParametricTimelineBar(QWidget* parent = nullptr);
    ~ParametricTimelineBar() override = default;

    void addNode(
        const QString& id,
        const QString& label,
        const QString& iconName = QString(),
        bool hasWarning = false);
    void removeNode(const QString& id);
    void clearNodes();
    int nodeCount() const { return static_cast<int>(m_nodeButtons.size()); }
    QStringList orderedNodeIds() const;
    void syncFeatureOrder(const std::vector<int>& orderedFeatureIds);

    QToolButton* nodeButton(const QString& id) const;
    void setSelectedNode(const QString& id);
    QString selectedNodeId() const { return m_selectedNodeId; }

    void setNodeSuppressed(const QString& id, bool suppressed);
    void setNodeWarning(const QString& id, bool hasWarning, const QString& tooltip = QString());
    void setRollbackPosition(int featureOrdinal, int totalFeatures);

    void setPromptText(const QString& text);
    QString promptText() const;

    void setPolygonStatus(const QString& text);
    QString polygonStatus() const;

    void setModeBadge(const QString& text, bool sketchAccent = false);
    QString modeBadge() const;
    void insertPromptRightWidget(QWidget* widget);

signals:
    void nodeActivated(const QString& nodeId);
    void nodeDoubleClicked(const QString& nodeId);
    void nodeContextMenuRequested(const QString& nodeId, const QPoint& globalPos);
    void rollbackHandleClicked();
    void rollbackOrdinalDragged(int featureOrdinal);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QScrollArea* m_scrollArea = nullptr;
    QWidget* m_nodesHost = nullptr;
    QHBoxLayout* m_nodesLayout = nullptr;
    std::vector<QToolButton*> m_nodeButtons;
    QHash<QString, QToolButton*> m_buttonById;
    QToolButton* m_rollbackBarHandle = nullptr;
    QString m_selectedNodeId;
    bool m_draggingRollback = false;
    bool m_rollbackDraggedMoved = false;
    int m_lastDraggedOrdinal = -2;

    QLabel* m_modeBadgeLabel = nullptr;
    QLabel* m_promptLabel = nullptr;
    QLabel* m_polygonStatusLabel = nullptr;
    QHBoxLayout* m_promptLayout = nullptr;
};

} // namespace TubeCAD::UI
