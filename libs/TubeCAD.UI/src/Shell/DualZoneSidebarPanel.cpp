// libs/TubeCAD.UI/src/Shell/DualZoneSidebarPanel.cpp
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QAction>
#include <QBrush>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QSplitter>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

constexpr int kColEntityName = 0;
constexpr int kColEntityEye = 1;
constexpr int kColEntityLock = 2;
constexpr int kColEntityKeepOut = 3;

QString folderBaseName(DualZoneSidebarPanel::EntityFolder f)
{
    switch (f) {
    case DualZoneSidebarPanel::EntityFolder::Scans:            return QStringLiteral("Scans");
    case DualZoneSidebarPanel::EntityFolder::SolidBodies:      return QStringLiteral("Solid Bodies");
    case DualZoneSidebarPanel::EntityFolder::SheetMetalBodies: return QStringLiteral("Sheet-Metal Bodies");
    case DualZoneSidebarPanel::EntityFolder::TubeCutList:      return QStringLiteral("Tube Cut-List");
    case DualZoneSidebarPanel::EntityFolder::SurfaceBodies:    return QStringLiteral("Surface Bodies");
    }
    return QStringLiteral("Entities");
}

QString folderKindTag(DualZoneSidebarPanel::EntityFolder f)
{
    switch (f) {
    case DualZoneSidebarPanel::EntityFolder::Scans:            return QStringLiteral("scan");
    case DualZoneSidebarPanel::EntityFolder::SolidBodies:      return QStringLiteral("body");
    case DualZoneSidebarPanel::EntityFolder::SheetMetalBodies: return QStringLiteral("sheet");
    case DualZoneSidebarPanel::EntityFolder::TubeCutList:      return QStringLiteral("tube");
    case DualZoneSidebarPanel::EntityFolder::SurfaceBodies:    return QStringLiteral("surf");
    }
    return QStringLiteral("entity");
}

} // namespace

DualZoneSidebarPanel::DualZoneSidebarPanel(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("DualZoneSidebarPanel"));
    setMinimumWidth(228);
    setMaximumWidth(340);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Search / Filter strip
    auto* filterHost = new QWidget(this);
    auto* filterLay = new QHBoxLayout(filterHost);
    filterLay->setContentsMargins(8, 6, 8, 6);
    filterLay->setSpacing(4);

    m_filterEdit = new QLineEdit(filterHost);
    m_filterEdit->setObjectName(QStringLiteral("SidebarFilterEdit"));
    m_filterEdit->setPlaceholderText(QStringLiteral("Filter (:surf, :keepout, :sheet, :sketch, name...)"));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->addAction(ThemeManager::fusionIcon(QStringLiteral("filter"), 14), QLineEdit::LeadingPosition);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &DualZoneSidebarPanel::applyFilter);
    filterLay->addWidget(m_filterEdit);
    root->addWidget(filterHost);

    // Dual-zone vertical splitter (Onshape Part Studio pattern)
    m_splitter = new QSplitter(Qt::Vertical, this);
    m_splitter->setHandleWidth(4);
    m_splitter->setChildrenCollapsible(false);

    // === ZONE A: FEATURE HISTORY ===
    auto* topZone = new QWidget(m_splitter);
    auto* topLay = new QVBoxLayout(topZone);
    topLay->setContentsMargins(0, 0, 0, 0);
    topLay->setSpacing(0);

    auto* histHdr = new QFrame(topZone);
    histHdr->setObjectName(QStringLiteral("SidebarSectionHeader"));
    histHdr->setFixedHeight(24);
    auto* histHdrLay = new QHBoxLayout(histHdr);
    histHdrLay->setContentsMargins(10, 0, 10, 0);
    m_historyHeaderLabel = new QLabel(QStringLiteral("FEATURE HISTORY (0)"), histHdr);
    auto* studioBadge = new QLabel(QStringLiteral("PART STUDIO"), histHdr);
    histHdrLay->addWidget(m_historyHeaderLabel, 1);
    histHdrLay->addWidget(studioBadge);
    topLay->addWidget(histHdr);

    m_historyTree = new QTreeWidget(topZone);
    m_historyTree->setObjectName(QStringLiteral("SidebarHistoryTree"));
    m_historyTree->setColumnCount(2);
    m_historyTree->setHeaderHidden(true);
    m_historyTree->setIndentation(14);
    m_historyTree->setUniformRowHeights(true);
    m_historyTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_historyTree->header()->setStretchLastSection(false);
    m_historyTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_historyTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    m_originRoot = new QTreeWidgetItem(m_historyTree);
    m_originRoot->setText(0, QStringLiteral("Origin & Base Planes (4)"));
    m_originRoot->setData(0, kIdRole, QStringLiteral("origin_group"));
    m_originRoot->setData(0, kKindRole, QStringLiteral("datum"));
    m_originRoot->setIcon(0, ThemeManager::fusionIcon(QStringLiteral("align_321"), 14));
    QFont grpFont = m_originRoot->font(0);
    grpFont.setBold(true);
    m_originRoot->setFont(0, grpFont);
    m_originRoot->setExpanded(false); // Collapsed by default per UI v2.1 Rule 7

    connect(m_historyTree, &QTreeWidget::itemSelectionChanged, this, [this]() {
        if (m_updating) return;
        if (QTreeWidgetItem* it = m_historyTree->currentItem()) {
            const QString id = it->data(0, kIdRole).toString();
            if (!id.isEmpty() && id != QLatin1String("origin_group")) emit historyItemSelected(id);
        }
    });
    connect(m_historyTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it, int) {
        if (!it) return;
        const QString id = it->data(0, kIdRole).toString();
        if (!id.isEmpty() && id != QLatin1String("origin_group")) emit historyItemDoubleClicked(id);
    });
    connect(m_historyTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (QTreeWidgetItem* it = m_historyTree->itemAt(pos)) {
            const QString id = it->data(0, kIdRole).toString();
            if (!id.isEmpty() && id != QLatin1String("origin_group")) {
                emit historyItemContextMenuRequested(id, m_historyTree->viewport()->mapToGlobal(pos));
            }
        }
    });
    topLay->addWidget(m_historyTree, 1);

    // Vertical Amber Rollback Bar at bottom of Feature History
    m_rollbackStrip = new QLabel(QStringLiteral("Rollback Bar (End) — drag up to roll back"), topZone);
    m_rollbackStrip->setObjectName(QStringLiteral("SidebarRollbackStrip"));
    m_rollbackStrip->setAlignment(Qt::AlignCenter);
    m_rollbackStrip->setFixedHeight(20);
    m_rollbackStrip->setCursor(Qt::SizeVerCursor);
    m_rollbackStrip->installEventFilter(this);
    topLay->addWidget(m_rollbackStrip);

    // === ZONE B: ENTITIES & CUT-LIST ===
    auto* botZone = new QWidget(m_splitter);
    auto* botLay = new QVBoxLayout(botZone);
    botLay->setContentsMargins(0, 0, 0, 0);
    botLay->setSpacing(0);

    auto* entHdr = new QFrame(botZone);
    entHdr->setObjectName(QStringLiteral("SidebarSectionHeader"));
    entHdr->setFixedHeight(24);
    auto* entHdrLay = new QHBoxLayout(entHdr);
    entHdrLay->setContentsMargins(10, 0, 8, 0);
    m_entitiesHeaderLabel = new QLabel(QStringLiteral("ENTITIES & CUT-LIST"), entHdr);
    m_dfmPill = new QLabel(QStringLiteral("DFM: Ready"), entHdr);
    m_dfmPill->setObjectName(QStringLiteral("SidebarDfmPill"));
    m_dfmPill->setProperty("dfmSeverity", QStringLiteral("info"));
    entHdrLay->addWidget(m_entitiesHeaderLabel, 1);
    entHdrLay->addWidget(m_dfmPill);
    botLay->addWidget(entHdr);

    m_entitiesTree = new QTreeWidget(botZone);
    m_entitiesTree->setObjectName(QStringLiteral("SidebarEntitiesTree"));
    m_entitiesTree->setColumnCount(4);
    m_entitiesTree->setHeaderHidden(true);
    m_entitiesTree->setIndentation(14);
    m_entitiesTree->setUniformRowHeights(true);
    m_entitiesTree->setMouseTracking(true);
    m_entitiesTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_entitiesTree->header()->setStretchLastSection(false);
    m_entitiesTree->header()->setSectionResizeMode(kColEntityName, QHeaderView::Stretch);
    m_entitiesTree->header()->setSectionResizeMode(kColEntityEye, QHeaderView::Fixed);
    m_entitiesTree->header()->setSectionResizeMode(kColEntityLock, QHeaderView::Fixed);
    m_entitiesTree->header()->setSectionResizeMode(kColEntityKeepOut, QHeaderView::Fixed);
    m_entitiesTree->setColumnWidth(kColEntityEye, 22);
    m_entitiesTree->setColumnWidth(kColEntityLock, 22);
    m_entitiesTree->setColumnWidth(kColEntityKeepOut, 22);

    const std::array<const char*, kFolderCount> kFolderIcons = {
        "import_stl", "extrude", "sm_base_flange", "tube_route", "sf_subd_start"
    };
    for (int i = 0; i < kFolderCount; ++i) {
        const auto folder = static_cast<EntityFolder>(i);
        auto* rootItem = new QTreeWidgetItem(m_entitiesTree);
        rootItem->setText(0, QStringLiteral("%1 (0)").arg(folderBaseName(folder)));
        rootItem->setIcon(0, ThemeManager::fusionIcon(QString::fromLatin1(kFolderIcons[static_cast<std::size_t>(i)]), 14));
        rootItem->setData(0, kKindRole, folderKindTag(folder));
        rootItem->setFont(0, grpFont);
        rootItem->setExpanded(folder != EntityFolder::SolidBodies);
        m_folderRoots[static_cast<std::size_t>(i)] = rootItem;
    }

    connect(m_entitiesTree, &QTreeWidget::itemEntered, this, [this](QTreeWidgetItem* it, int) {
        if (m_hoveredEntityItem == it) return;
        if (m_hoveredEntityItem && m_hoveredEntityItem->parent()) updateEntityRowIcons(m_hoveredEntityItem, false);
        m_hoveredEntityItem = it;
        if (m_hoveredEntityItem && m_hoveredEntityItem->parent()) updateEntityRowIcons(m_hoveredEntityItem, true);
    });
    m_entitiesTree->viewport()->installEventFilter(this);

    connect(m_entitiesTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it, int col) {
        if (!it || !it->parent()) return;
        const QString id = it->data(0, kIdRole).toString();
        if (id.isEmpty()) return;
        if (col == kColEntityEye) {
            const bool nextVis = !it->data(0, kVisRole).toBool();
            it->setData(0, kVisRole, nextVis);
            updateEntityRowIcons(it, it == m_hoveredEntityItem);
            emit entityVisibilityToggled(id, nextVis);
        } else if (col == kColEntityLock) {
            const bool nextLock = !it->data(0, kLockRole).toBool();
            it->setData(0, kLockRole, nextLock);
            updateEntityRowIcons(it, it == m_hoveredEntityItem);
            emit entityLockToggled(id, nextLock);
        } else if (col == kColEntityKeepOut && it->data(0, kKindRole).toString() != QLatin1String("surf")) {
            const bool nextKo = !it->data(0, kKeepOutRole).toBool();
            if (nextKo) m_keepOutEntityIds.insert(id);
            else m_keepOutEntityIds.remove(id);
            it->setData(0, kKeepOutRole, nextKo);
            updateEntityRowIcons(it, it == m_hoveredEntityItem);
            emit entityKeepOutToggled(id, nextKo);
        } else {
            emit entitySelected(id);
        }
    });
    connect(m_entitiesTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it, int col) {
        if (!it || !it->parent() || col != kColEntityName) return;
        const QString id = it->data(0, kIdRole).toString();
        if (!id.isEmpty()) emit entityDoubleClicked(id);
    });
    connect(m_entitiesTree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (QTreeWidgetItem* it = m_entitiesTree->itemAt(pos); it && it->parent()) {
            const QString id = it->data(0, kIdRole).toString();
            if (!id.isEmpty()) emit entityContextMenuRequested(id, m_entitiesTree->viewport()->mapToGlobal(pos));
        }
    });

    botLay->addWidget(m_entitiesTree, 1);

    m_splitter->addWidget(topZone);
    m_splitter->addWidget(botZone);
    m_splitter->setStretchFactor(0, 6);
    m_splitter->setStretchFactor(1, 4);
    root->addWidget(m_splitter, 1);

    setOriginDatums({
        {QStringLiteral("datum_xy"), QStringLiteral("Front Plane (XY)"), QStringLiteral("fit_plane"), {}, QStringLiteral("datum")},
        {QStringLiteral("datum_xz"), QStringLiteral("Top Plane (XZ)"), QStringLiteral("fit_plane"), {}, QStringLiteral("datum")},
        {QStringLiteral("datum_yz"), QStringLiteral("Right Plane (YZ)"), QStringLiteral("fit_plane"), {}, QStringLiteral("datum")},
        {QStringLiteral("origin"),   QStringLiteral("Origin Point"), QStringLiteral("datum_point"), {}, QStringLiteral("datum")}
    });
}

QTreeWidgetItem* DualZoneSidebarPanel::createHistoryItem(const SidebarHistoryEntry& e, QTreeWidgetItem* parent)
{
    auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_historyTree);
    it->setText(0, e.label);
    it->setText(1, e.metricBadge);
    it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    it->setData(0, kIdRole, e.id);
    it->setData(0, kKindRole, e.kindTag);
    it->setData(0, kErrorRole, e.hasError);
    if (!e.iconName.isEmpty()) it->setIcon(0, ThemeManager::fusionIcon(e.iconName, 14));
    if (e.suppressed || e.rolledBack) {
        QFont f = it->font(0);
        f.setItalic(true);
        it->setFont(0, f);
        it->setForeground(0, QBrush(QColor(QStringLiteral("#94A3B8"))));
    } else if (e.hasError) {
        it->setForeground(0, QBrush(QColor(QStringLiteral("#DC2626"))));
    }
    if (!e.id.isEmpty()) m_historyById.insert(e.id, it);
    for (const auto& ch : e.children) {
        createHistoryItem(ch, it);
    }
    return it;
}

void DualZoneSidebarPanel::setOriginDatums(const std::vector<SidebarHistoryEntry>& datums)
{
    m_updating = true;
    while (m_originRoot->childCount() > 0) {
        QTreeWidgetItem* ch = m_originRoot->takeChild(0);
        m_historyById.remove(ch->data(0, kIdRole).toString());
        delete ch;
    }
    for (const auto& d : datums) createHistoryItem(d, m_originRoot);
    m_originRoot->setText(0, QStringLiteral("Origin & Base Planes (%1)").arg(datums.size()));
    m_updating = false;
    applyFilter(filterText());
}

void DualZoneSidebarPanel::setHistoryEntries(const std::vector<SidebarHistoryEntry>& entries)
{
    m_updating = true;
    while (m_historyTree->topLevelItemCount() > 1) {
        QTreeWidgetItem* top = m_historyTree->takeTopLevelItem(1);
        const auto removeRec = [&](auto& self, QTreeWidgetItem* node) -> void {
            if (!node) return;
            m_historyById.remove(node->data(0, kIdRole).toString());
            for (int i = 0; i < node->childCount(); ++i) self(self, node->child(i));
        };
        removeRec(removeRec, top);
        delete top;
    }

    int featureCount = 0;
    for (const auto& e : entries) {
        createHistoryItem(e, nullptr);
        if (e.kindTag == QLatin1String("feature")) ++featureCount;
    }
    m_totalFeatures = featureCount;
    if (m_historyHeaderLabel) {
        m_historyHeaderLabel->setText(QStringLiteral("FEATURE HISTORY (%1)").arg(entries.size()));
    }
    m_updating = false;
    applyFilter(filterText());
}

void DualZoneSidebarPanel::setRollbackPosition(int featureOrdinal, int totalFeatures)
{
    m_rollbackOrdinal = featureOrdinal;
    m_totalFeatures = std::max(0, totalFeatures);
    if (!m_rollbackStrip) return;
    if (featureOrdinal < 0 || featureOrdinal >= m_totalFeatures) {
        m_rollbackStrip->setText(QStringLiteral("Rollback Bar (End)"));
    } else {
        m_rollbackStrip->setText(QStringLiteral("Rolled back: %1 / %2 — click to End").arg(featureOrdinal).arg(m_totalFeatures));
    }
}

void DualZoneSidebarPanel::selectHistoryItem(const QString& id)
{
    m_updating = true;
    if (QTreeWidgetItem* it = m_historyById.value(id, nullptr)) {
        m_historyTree->setCurrentItem(it);
        m_historyTree->scrollToItem(it);
    }
    m_updating = false;
}

void DualZoneSidebarPanel::upsertEntity(
    EntityFolder folder, const QString& id, const QString& label,
    const QString& metricBadge, bool visible, bool locked, bool hasError)
{
    const int fIdx = static_cast<int>(folder);
    if (fIdx < 0 || fIdx >= kFolderCount || id.isEmpty()) return;
    QTreeWidgetItem* rootItem = m_folderRoots[static_cast<std::size_t>(fIdx)];
    QTreeWidgetItem* item = m_entityById.value(id, nullptr);
    if (item && item->parent() != rootItem) {
        removeEntity(id);
        item = nullptr;
    }
    if (!item) {
        item = new QTreeWidgetItem(rootItem);
        m_entityById.insert(id, item);
    }
    const QString display = metricBadge.isEmpty() ? label : QStringLiteral("%1  [%2]").arg(label, metricBadge);
    item->setText(kColEntityName, display);
    item->setToolTip(kColEntityName, display);
    item->setData(0, kIdRole, id);
    item->setData(0, kKindRole, folderKindTag(folder));
    item->setData(0, kErrorRole, hasError);
    item->setData(0, kVisRole, visible);
    item->setData(0, kLockRole, locked);
    item->setData(0, kKeepOutRole, m_keepOutEntityIds.contains(id));
    if (folder != EntityFolder::SurfaceBodies) {
        item->setToolTip(kColEntityKeepOut, QStringLiteral("Toggle Keep-Out Guard reference"));
    }
    updateEntityRowIcons(item, item == m_hoveredEntityItem);
    updateFolderHeaders();
    applyFilter(filterText());
}

void DualZoneSidebarPanel::removeEntity(const QString& id)
{
    QTreeWidgetItem* item = m_entityById.take(id);
    if (!item) return;
    if (m_hoveredEntityItem == item) m_hoveredEntityItem = nullptr;
    if (QTreeWidgetItem* p = item->parent()) p->removeChild(item);
    delete item;
    updateFolderHeaders();
}

void DualZoneSidebarPanel::clearEntityFolder(EntityFolder folder)
{
    const int fIdx = static_cast<int>(folder);
    if (fIdx < 0 || fIdx >= kFolderCount) return;
    QTreeWidgetItem* rootItem = m_folderRoots[static_cast<std::size_t>(fIdx)];
    while (rootItem->childCount() > 0) {
        QTreeWidgetItem* ch = rootItem->takeChild(0);
        if (m_hoveredEntityItem == ch) m_hoveredEntityItem = nullptr;
        m_entityById.remove(ch->data(0, kIdRole).toString());
        delete ch;
    }
    updateFolderHeaders();
}

void DualZoneSidebarPanel::setEntityVisible(const QString& id, bool visible)
{
    if (QTreeWidgetItem* it = m_entityById.value(id, nullptr)) {
        it->setData(0, kVisRole, visible);
        updateEntityRowIcons(it, it == m_hoveredEntityItem);
    }
}

void DualZoneSidebarPanel::setEntityLocked(const QString& id, bool locked)
{
    if (QTreeWidgetItem* it = m_entityById.value(id, nullptr)) {
        it->setData(0, kLockRole, locked);
        updateEntityRowIcons(it, it == m_hoveredEntityItem);
    }
}

void DualZoneSidebarPanel::setEntityKeepOut(const QString& id, bool enabled)
{
    if (id.isEmpty()) return;
    if (enabled) m_keepOutEntityIds.insert(id);
    else m_keepOutEntityIds.remove(id);
    if (QTreeWidgetItem* it = m_entityById.value(id, nullptr)) {
        it->setData(0, kKeepOutRole, enabled);
        updateEntityRowIcons(it, it == m_hoveredEntityItem);
    }
    applyFilter(filterText());
}

bool DualZoneSidebarPanel::isEntityKeepOut(const QString& id) const
{
    return m_keepOutEntityIds.contains(id);
}

void DualZoneSidebarPanel::selectEntity(const QString& id)
{
    if (QTreeWidgetItem* it = m_entityById.value(id, nullptr)) {
        m_entitiesTree->setCurrentItem(it);
        m_entitiesTree->scrollToItem(it);
    }
}

void DualZoneSidebarPanel::updateEntityRowIcons(QTreeWidgetItem* item, bool hovered)
{
    if (!item) return;
    const bool vis = item->data(0, kVisRole).toBool();
    const bool lock = item->data(0, kLockRole).toBool();
    if (!vis || hovered) {
        item->setIcon(kColEntityEye, ThemeManager::fusionIcon(vis ? QStringLiteral("eye_on") : QStringLiteral("eye_off"), 14));
    } else {
        item->setIcon(kColEntityEye, QIcon());
    }
    if (lock || hovered) {
        item->setIcon(kColEntityLock, ThemeManager::fusionIcon(lock ? QStringLiteral("lock_on") : QStringLiteral("lock_off"), 14));
    } else {
        item->setIcon(kColEntityLock, QIcon());
    }
    const bool keepOut = item->data(0, kKeepOutRole).toBool();
    const bool allowKo = item->data(0, kKindRole).toString() != QLatin1String("surf");
    if (allowKo && (keepOut || hovered)) {
        item->setIcon(kColEntityKeepOut, ThemeManager::fusionIcon(
            keepOut ? QStringLiteral("sf_keepout_shield") : QStringLiteral("sf_keep_out"), 14));
    } else {
        item->setIcon(kColEntityKeepOut, QIcon());
    }
    item->setForeground(kColEntityName, vis ? QBrush() : QBrush(QColor(QStringLiteral("#94A3B8"))));
}

void DualZoneSidebarPanel::updateFolderHeaders()
{
    for (int i = 0; i < kFolderCount; ++i) {
        const auto folder = static_cast<EntityFolder>(i);
        QTreeWidgetItem* rootItem = m_folderRoots[static_cast<std::size_t>(i)];
        rootItem->setText(0, QStringLiteral("%1 (%2)").arg(folderBaseName(folder)).arg(rootItem->childCount()));
    }
}

} // namespace TubeCAD::UI
