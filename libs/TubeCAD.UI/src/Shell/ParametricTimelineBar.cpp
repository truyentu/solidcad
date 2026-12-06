// libs/TubeCAD.UI/src/Shell/ParametricTimelineBar.cpp
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QContextMenuEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

ParametricTimelineBar::ParametricTimelineBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("ParametricTimelineBar"));
    setFrameShape(QFrame::NoFrame);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setObjectName(QStringLiteral("TimelineScrollArea"));
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setFixedHeight(38);

    m_nodesHost = new QWidget(m_scrollArea);
    m_nodesHost->setObjectName(QStringLiteral("TimelineNodesHost"));
    m_nodesLayout = new QHBoxLayout(m_nodesHost);
    m_nodesLayout->setContentsMargins(8, 4, 8, 4);
    m_nodesLayout->setSpacing(4);

    m_rollbackBarHandle = new QToolButton(m_nodesHost);
    m_rollbackBarHandle->setObjectName(QStringLiteral("TimelineRollbackHandle"));
    m_rollbackBarHandle->setText(QStringLiteral("▐"));
    m_rollbackBarHandle->setFixedSize(14, 28);
    m_rollbackBarHandle->setCursor(Qt::SplitHCursor);
    m_rollbackBarHandle->setToolTip(QStringLiteral("SolidWorks Rollback Bar — drag left/right to rollback history, or click to Roll to End"));
    m_rollbackBarHandle->setStyleSheet(QStringLiteral(
        "QToolButton#TimelineRollbackHandle { background:#f59e0b; color:#0f172a; border:1px solid #d97706; border-radius:3px; font-weight:900; padding:0; }"
        "QToolButton#TimelineRollbackHandle:hover { background:#fbbf24; }"));
    m_rollbackBarHandle->installEventFilter(this);
    connect(m_rollbackBarHandle, &QToolButton::clicked, this, [this]() {
        if (!m_rollbackDraggedMoved) emit rollbackHandleClicked();
    });
    m_nodesLayout->addWidget(m_rollbackBarHandle);
    m_nodesLayout->addStretch(1);

    m_scrollArea->setWidget(m_nodesHost);
    rootLayout->addWidget(m_scrollArea);

    auto* promptFrame = new QFrame(this);
    promptFrame->setObjectName(QStringLiteral("GuidedPromptBar"));
    promptFrame->setFixedHeight(26);

    m_promptLayout = new QHBoxLayout(promptFrame);
    m_promptLayout->setContentsMargins(10, 2, 10, 2);
    m_promptLayout->setSpacing(10);

    m_modeBadgeLabel = new QLabel(QStringLiteral("DESIGN"), promptFrame);
    m_modeBadgeLabel->setObjectName(QStringLiteral("ModeBadgeLabel"));
    m_promptLayout->addWidget(m_modeBadgeLabel);

    m_promptLabel = new QLabel(QStringLiteral("Ready"), promptFrame);
    m_promptLabel->setObjectName(QStringLiteral("PromptTextLabel"));
    m_promptLayout->addWidget(m_promptLabel, 1);

    m_polygonStatusLabel = new QLabel(QStringLiteral("0 tris"), promptFrame);
    m_polygonStatusLabel->setObjectName(QStringLiteral("PolygonStatusLabel"));
    m_promptLayout->addWidget(m_polygonStatusLabel);

    rootLayout->addWidget(promptFrame);
}

void ParametricTimelineBar::addNode(
    const QString& id, const QString& label, const QString& iconName, bool hasWarning)
{
    if (id.trimmed().isEmpty() || m_buttonById.contains(id)) return;

    auto* btn = new QToolButton(m_nodesHost);
    btn->setObjectName(QStringLiteral("timelineNode_%1").arg(id));
    btn->setProperty("timelineNode", true);
    btn->setProperty("nodeId", id);
    btn->setProperty("baseLabel", label);
    btn->setProperty("hasWarning", hasWarning);
    btn->setFixedSize(28, 28);
    btn->setIconSize(QSize(18, 18));
    btn->setIcon(ThemeManager::fusionIcon(
        iconName.trimmed().isEmpty() ? QStringLiteral("extrude") : iconName, 18));
    btn->setToolTip(hasWarning ? QStringLiteral("%1 (Warning)").arg(label) : label);
    btn->setCheckable(true);
    btn->installEventFilter(this);

    const QString capturedId = id;
    connect(btn, &QToolButton::clicked, this, [this, capturedId]() {
        setSelectedNode(capturedId);
        emit nodeActivated(capturedId);
    });

    int insertPos = std::max(0, m_nodesLayout->count() - 1);
    auto vecInsertIt = m_nodeButtons.end();
    if (m_rollbackBarHandle != nullptr) {
        const int rbIdx = m_nodesLayout->indexOf(m_rollbackBarHandle);
        if (rbIdx >= 0) {
            insertPos = rbIdx;
            if (id.startsWith(QLatin1String("feature_"))) {
                for (auto it = m_nodeButtons.begin(); it != m_nodeButtons.end(); ++it) {
                    if (*it && m_nodesLayout->indexOf(*it) > rbIdx) {
                        vecInsertIt = it;
                        break;
                    }
                }
            }
        }
    }
    m_nodesLayout->insertWidget(insertPos, btn);
    m_nodeButtons.insert(vecInsertIt, btn);
    m_buttonById.insert(id, btn);
}

QStringList ParametricTimelineBar::orderedNodeIds() const
{
    QStringList out;
    for (QToolButton* btn : m_nodeButtons) {
        if (btn) out.append(btn->property("nodeId").toString());
    }
    return out;
}

void ParametricTimelineBar::syncFeatureOrder(const std::vector<int>& orderedFeatureIds)
{
    if (orderedFeatureIds.empty() || !m_nodesLayout) return;
    std::vector<QToolButton*> nonFeatures;
    for (QToolButton* btn : m_nodeButtons) {
        if (btn && !btn->property("nodeId").toString().startsWith(QLatin1String("feature_"))) {
            nonFeatures.push_back(btn);
        }
    }
    std::vector<QToolButton*> reordered = nonFeatures;
    for (int fid : orderedFeatureIds) {
        if (QToolButton* fb = m_buttonById.value(QStringLiteral("feature_%1").arg(fid), nullptr)) {
            reordered.push_back(fb);
        }
    }
    for (QToolButton* btn : m_nodeButtons) {
        if (btn && std::find(reordered.begin(), reordered.end(), btn) == reordered.end()) {
            reordered.push_back(btn);
        }
    }
    if (reordered == m_nodeButtons) return;
    m_nodeButtons = std::move(reordered);
    for (size_t i = 0; i < m_nodeButtons.size(); ++i) {
        m_nodesLayout->removeWidget(m_nodeButtons[i]);
        m_nodesLayout->insertWidget(static_cast<int>(i), m_nodeButtons[i]);
    }
}

bool ParametricTimelineBar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_rollbackBarHandle && event && m_nodesHost) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_draggingRollback = true;
                m_rollbackDraggedMoved = false;
                m_lastDraggedOrdinal = -2;
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingRollback) {
            auto* me = static_cast<QMouseEvent*>(event);
            const int hostX = m_rollbackBarHandle->mapTo(m_nodesHost, me->position().toPoint()).x();
            int featCount = 0;
            int ordinal = 0;
            for (QToolButton* nb : m_nodeButtons) {
                if (!nb || !nb->property("nodeId").toString().startsWith(QLatin1String("feature_"))) continue;
                ++featCount;
                if (hostX > nb->geometry().center().x()) ++ordinal;
            }
            if (featCount > 0 && ordinal != m_lastDraggedOrdinal) {
                m_rollbackDraggedMoved = true;
                m_lastDraggedOrdinal = ordinal;
                emit rollbackOrdinalDragged(ordinal >= featCount ? -1 : ordinal);
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_draggingRollback) {
            m_draggingRollback = false;
        }
    }
    auto* btn = qobject_cast<QToolButton*>(watched);
    if (btn && event) {
        const QString nid = btn->property("nodeId").toString();
        if (!nid.isEmpty()) {
            if (event->type() == QEvent::MouseButtonDblClick) {
                emit nodeDoubleClicked(nid);
                return true;
            }
            if (event->type() == QEvent::ContextMenu) {
                auto* ce = static_cast<QContextMenuEvent*>(event);
                emit nodeContextMenuRequested(nid, ce->globalPos());
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void ParametricTimelineBar::removeNode(const QString& id)
{
    auto it = m_buttonById.find(id);
    if (it == m_buttonById.end()) return;
    QToolButton* btn = it.value();
    m_buttonById.erase(it);
    m_nodeButtons.erase(std::remove(m_nodeButtons.begin(), m_nodeButtons.end(), btn), m_nodeButtons.end());
    if (btn != nullptr) {
        m_nodesLayout->removeWidget(btn);
        btn->disconnect(this);
        btn->hide();
        btn->deleteLater();
    }
    if (m_selectedNodeId == id) m_selectedNodeId.clear();
}

void ParametricTimelineBar::clearNodes()
{
    for (QToolButton* btn : m_nodeButtons) {
        if (!btn) continue;
        m_nodesLayout->removeWidget(btn);
        btn->disconnect(this);
        btn->hide();
        btn->deleteLater();
    }
    m_nodeButtons.clear();
    m_buttonById.clear();
    m_selectedNodeId.clear();
}

QToolButton* ParametricTimelineBar::nodeButton(const QString& id) const { return m_buttonById.value(id, nullptr); }

void ParametricTimelineBar::setSelectedNode(const QString& id)
{
    m_selectedNodeId = id;
    for (auto it = m_buttonById.cbegin(); it != m_buttonById.cend(); ++it) {
        if (QToolButton* btn = it.value()) {
            const QSignalBlocker blocker(btn);
            btn->setChecked(it.key() == id);
        }
    }
}

void ParametricTimelineBar::setNodeSuppressed(const QString& id, bool suppressed)
{
    QToolButton* btn = nodeButton(id);
    if (!btn) return;
    btn->setProperty("suppressed", suppressed);
    btn->setStyleSheet(suppressed
        ? QStringLiteral("QToolButton { opacity:0.45; border:1px dashed #64748b; background:rgba(100,116,139,35); }")
        : QString());
}

void ParametricTimelineBar::setNodeWarning(const QString& id, bool hasWarning, const QString& tooltip)
{
    QToolButton* btn = nodeButton(id);
    if (!btn) return;
    btn->setProperty("hasWarning", hasWarning);
    if (!tooltip.isEmpty()) btn->setToolTip(tooltip);
    if (hasWarning) {
        btn->setStyleSheet(QStringLiteral("QToolButton { border:1.5px solid #f59e0b; background:rgba(245,158,11,36); }"));
    } else if (!btn->property("suppressed").toBool()) {
        btn->setStyleSheet(QString());
    }
}

void ParametricTimelineBar::setRollbackPosition(int featureOrdinal, int totalFeatures)
{
    if (!m_rollbackBarHandle) return;
    int featSeen = 0;
    int targetLayoutIdx = std::max(0, m_nodesLayout->count() - 1);
    m_nodesLayout->removeWidget(m_rollbackBarHandle);

    const bool rolledBack = (featureOrdinal >= 0 && featureOrdinal < totalFeatures);
    for (QToolButton* btn : m_nodeButtons) {
        if (!btn) continue;
        const QString nid = btn->property("nodeId").toString();
        if (nid.startsWith(QLatin1String("feature_"))) {
            const bool afterBar = rolledBack && (featSeen >= featureOrdinal);
            if (rolledBack && featSeen == featureOrdinal) {
                targetLayoutIdx = m_nodesLayout->indexOf(btn);
            }
            if (afterBar) {
                btn->setStyleSheet(QStringLiteral("QToolButton { border:1px dotted #94a3b8; background:rgba(148,163,184,25); }"));
            } else if (!btn->property("suppressed").toBool() && !btn->property("hasWarning").toBool()) {
                btn->setStyleSheet(QString());
            }
            ++featSeen;
        }
    }
    if (!rolledBack) targetLayoutIdx = std::max(0, m_nodesLayout->count() - 1);
    m_nodesLayout->insertWidget(std::max(0, targetLayoutIdx), m_rollbackBarHandle);
}

void ParametricTimelineBar::setPromptText(const QString& text) { if (m_promptLabel) m_promptLabel->setText(text); }
QString ParametricTimelineBar::promptText() const { return m_promptLabel ? m_promptLabel->text() : QString(); }
void ParametricTimelineBar::setPolygonStatus(const QString& text) { if (m_polygonStatusLabel) m_polygonStatusLabel->setText(text); }
QString ParametricTimelineBar::polygonStatus() const { return m_polygonStatusLabel ? m_polygonStatusLabel->text() : QString(); }

void ParametricTimelineBar::setModeBadge(const QString& text, bool sketchAccent)
{
    if (!m_modeBadgeLabel) return;
    m_modeBadgeLabel->setText(text);
    m_modeBadgeLabel->setProperty("sketchMode", sketchAccent);
    if (QStyle* s = m_modeBadgeLabel->style()) { s->unpolish(m_modeBadgeLabel); s->polish(m_modeBadgeLabel); }
}

QString ParametricTimelineBar::modeBadge() const { return m_modeBadgeLabel ? m_modeBadgeLabel->text() : QString(); }

void ParametricTimelineBar::insertPromptRightWidget(QWidget* widget)
{
    if (!widget || !m_promptLayout) return;
    const int idx = m_polygonStatusLabel ? m_promptLayout->indexOf(m_polygonStatusLabel) : -1;
    if (idx >= 0) m_promptLayout->insertWidget(idx, widget);
    else m_promptLayout->addWidget(widget);
}

} // namespace TubeCAD::UI
