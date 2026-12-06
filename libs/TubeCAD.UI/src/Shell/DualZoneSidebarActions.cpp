// libs/TubeCAD.UI/src/Shell/DualZoneSidebarActions.cpp
// Filter engine, DFM status badge, Rollback Bar drag interaction, and event filter for DualZoneSidebarPanel.
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>

#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QStyle>
#include <QTreeWidget>

namespace TubeCAD::UI {

namespace {

bool matchesQuery(const QString& q, const QString& label, const QString& kind, bool hasError, bool isKeepOut = false)
{
    if (q.isEmpty()) return true;
    if (q == QLatin1String(":sketch"))  return kind == QLatin1String("sketch");
    if (q == QLatin1String(":sheet"))   return kind == QLatin1String("sheet") || label.contains(QLatin1String("Sheet"), Qt::CaseInsensitive) || label.contains(QLatin1String("Flange"), Qt::CaseInsensitive);
    if (q == QLatin1String(":bend"))    return kind == QLatin1String("bend") || label.contains(QLatin1String("Bend"), Qt::CaseInsensitive) || label.contains(QLatin1String("Flange"), Qt::CaseInsensitive) || label.contains(QLatin1String("Hem"), Qt::CaseInsensitive) || label.contains(QLatin1String("Jog"), Qt::CaseInsensitive);
    if (q == QLatin1String(":surf"))    return kind == QLatin1String("surf") || label.contains(QLatin1String("SubD"), Qt::CaseInsensitive) || label.contains(QLatin1String("Surface"), Qt::CaseInsensitive) || label.contains(QLatin1String("Fairing"), Qt::CaseInsensitive) || label.contains(QLatin1String("SplitPanel"), Qt::CaseInsensitive);
    if (q == QLatin1String(":keepout")) return isKeepOut;
    if (q == QLatin1String(":dfm"))     return hasError || label.contains(QLatin1String("DFM"), Qt::CaseInsensitive);
    if (q == QLatin1String(":tube"))    return kind == QLatin1String("tube");
    if (q == QLatin1String(":body"))    return kind == QLatin1String("body");
    if (q == QLatin1String(":scan"))    return kind == QLatin1String("scan");
    if (q == QLatin1String(":datum"))   return kind == QLatin1String("datum");
    if (q == QLatin1String(":error"))   return hasError;
    return label.contains(q, Qt::CaseInsensitive) || kind.contains(q, Qt::CaseInsensitive);
}

void repolish(QWidget* w)
{
    if (!w) return;
    if (QStyle* s = w->style()) { s->unpolish(w); s->polish(w); }
    w->update();
}

} // namespace

void DualZoneSidebarPanel::setDfmStatus(const QString& text, TubeCAD::App::DiagnosticSeverity severity)
{
    if (!m_dfmPill) return;
    m_dfmPill->setText(text.isEmpty() ? QStringLiteral("DFM: Ready") : text);
    QString sev = QStringLiteral("info");
    if (severity == TubeCAD::App::DiagnosticSeverity::Warning) sev = QStringLiteral("warning");
    else if (severity == TubeCAD::App::DiagnosticSeverity::Error) sev = QStringLiteral("error");
    m_dfmPill->setProperty("dfmSeverity", sev);
    repolish(m_dfmPill);
}

QString DualZoneSidebarPanel::dfmStatusText() const
{
    return m_dfmPill ? m_dfmPill->text() : QString();
}

void DualZoneSidebarPanel::setFilterText(const QString& text)
{
    if (m_filterEdit) m_filterEdit->setText(text);
    else applyFilter(text);
}

QString DualZoneSidebarPanel::filterText() const
{
    return m_filterEdit ? m_filterEdit->text() : QString();
}

bool DualZoneSidebarPanel::isOriginFolderExpanded() const
{
    return m_originRoot != nullptr && m_originRoot->isExpanded();
}

int DualZoneSidebarPanel::visibleHistoryCount() const
{
    int count = 0;
    for (int i = 1; i < m_historyTree->topLevelItemCount(); ++i) {
        if (!m_historyTree->topLevelItem(i)->isHidden()) ++count;
    }
    return count;
}

int DualZoneSidebarPanel::entityCount(EntityFolder folder) const
{
    const int idx = static_cast<int>(folder);
    return (idx >= 0 && idx < kFolderCount && m_folderRoots[static_cast<std::size_t>(idx)])
        ? m_folderRoots[static_cast<std::size_t>(idx)]->childCount() : 0;
}

void DualZoneSidebarPanel::applyFilter(const QString& query)
{
    const QString q = query.trimmed().toLower();
    bool anyOriginVis = false;
    for (int i = 0; i < m_originRoot->childCount(); ++i) {
        QTreeWidgetItem* ch = m_originRoot->child(i);
        const bool vis = matchesQuery(q, ch->text(0), ch->data(0, kKindRole).toString(), ch->data(0, kErrorRole).toBool());
        ch->setHidden(!vis);
        if (vis) anyOriginVis = true;
    }
    m_originRoot->setHidden(!q.isEmpty() && !anyOriginVis);

    for (int i = 1; i < m_historyTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* top = m_historyTree->topLevelItem(i);
        bool childMatch = false;
        for (int c = 0; c < top->childCount(); ++c) {
            QTreeWidgetItem* ch = top->child(c);
            const bool cVis = matchesQuery(q, ch->text(0), ch->data(0, kKindRole).toString(), ch->data(0, kErrorRole).toBool());
            ch->setHidden(!cVis);
            if (cVis) childMatch = true;
        }
        const bool selfMatch = matchesQuery(q, top->text(0), top->data(0, kKindRole).toString(), top->data(0, kErrorRole).toBool());
        top->setHidden(!selfMatch && !childMatch);
        if (childMatch && !q.isEmpty()) top->setExpanded(true);
    }

    for (int f = 0; f < kFolderCount; ++f) {
        QTreeWidgetItem* rootItem = m_folderRoots[static_cast<std::size_t>(f)];
        bool anyVis = false;
        for (int c = 0; c < rootItem->childCount(); ++c) {
            QTreeWidgetItem* ch = rootItem->child(c);
            const bool vis = matchesQuery(q, ch->text(0), ch->data(0, kKindRole).toString(),
                                          ch->data(0, kErrorRole).toBool(),
                                          ch->data(0, kKeepOutRole).toBool());
            ch->setHidden(!vis);
            if (vis) anyVis = true;
        }
        rootItem->setHidden(!q.isEmpty() && !anyVis);
        if (anyVis && !q.isEmpty()) rootItem->setExpanded(true);
    }
}

int DualZoneSidebarPanel::computeRollbackOrdinalFromGlobalY(int globalY) const
{
    if (!m_historyTree || m_totalFeatures <= 0) return -1;
    const QPoint vpPos = m_historyTree->viewport()->mapFromGlobal(QPoint(0, globalY));
    int ordinal = 0;
    for (int i = 1; i < m_historyTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* it = m_historyTree->topLevelItem(i);
        if (it->data(0, kKindRole).toString() != QLatin1String("feature")) continue;
        const QRect r = m_historyTree->visualItemRect(it);
        if (r.isValid() && vpPos.y() < r.center().y()) return ordinal;
        ++ordinal;
    }
    return m_totalFeatures;
}

bool DualZoneSidebarPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (m_entitiesTree && watched == m_entitiesTree->viewport() && event && event->type() == QEvent::Leave) {
        if (m_hoveredEntityItem && m_hoveredEntityItem->parent()) {
            updateEntityRowIcons(m_hoveredEntityItem, false);
        }
        m_hoveredEntityItem = nullptr;
    } else if (m_rollbackStrip && watched == m_rollbackStrip && event) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                m_draggingRollback = true;
                m_rollbackDraggedMoved = false;
                m_lastDraggedOrdinal = -2;
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingRollback) {
            auto* me = static_cast<QMouseEvent*>(event);
            const int ord = computeRollbackOrdinalFromGlobalY(me->globalPosition().toPoint().y());
            if (ord >= 0 && ord != m_lastDraggedOrdinal) {
                m_rollbackDraggedMoved = true;
                m_lastDraggedOrdinal = ord;
                emit rollbackOrdinalDragged(ord);
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_draggingRollback) {
            m_draggingRollback = false;
            if (!m_rollbackDraggedMoved) emit rollbackResetRequested();
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace TubeCAD::UI
