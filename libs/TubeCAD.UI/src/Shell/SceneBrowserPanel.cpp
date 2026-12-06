// libs/TubeCAD.UI/src/Shell/SceneBrowserPanel.cpp
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>

#include <QEvent>
#include <QHeaderView>
#include <QLabel>
#include <QMetaObject>
#include <QPoint>
#include <QPointer>
#include <QStyle>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace TubeCAD::UI {

class SceneBrowserPanel::DispatchGuard {
public:
    explicit DispatchGuard(SceneBrowserPanel* panel) : m_panel(panel) {
        if (m_panel) {
            ++m_panel->m_dispatchDepth;
        }
    }
    ~DispatchGuard() {
        if (m_panel && --m_panel->m_dispatchDepth == 0 && !m_panel->m_deferredDeletes.empty()) {
            m_panel->scheduleDeferredFlush();
        }
    }

private:
    QPointer<SceneBrowserPanel> m_panel;
};

namespace {

constexpr int kItemIdRole = Qt::UserRole + 1;

constexpr const char* kCategoryLabels[5] = {
    "Scans",
    "Reference Datums",
    "Sketches",
    "Solid Bodies",
    "Roll Cage Tubes"
};

} // namespace

SceneBrowserPanel::SceneBrowserPanel(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SceneBrowserPanel"));
    setFrameShape(QFrame::StyledPanel);
    setMinimumWidth(220);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    m_titleLabel = new QLabel(QStringLiteral("BROWSER"), this);
    m_titleLabel->setObjectName(QStringLiteral("SceneBrowserTitle"));
    layout->addWidget(m_titleLabel);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("SceneBrowserTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({
        QStringLiteral("Scene"),
        QStringLiteral("Vis"),
        QStringLiteral("Lock")
    });
    m_tree->setIndentation(14);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setRootIsDecorated(true);
    m_tree->setAnimated(false);
    m_tree->setMouseTracking(true);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    if (QWidget* vp = m_tree->viewport()) {
        vp->setMouseTracking(true);
        vp->installEventFilter(this);
    }

    if (QHeaderView* header = m_tree->header()) {
        header->setStretchLastSection(false);
        header->setSectionResizeMode(kColName, QHeaderView::Stretch);
        header->setSectionResizeMode(kColVisible, QHeaderView::Fixed);
        header->setSectionResizeMode(kColLocked, QHeaderView::Fixed);
        m_tree->setColumnWidth(kColVisible, 34);
        m_tree->setColumnWidth(kColLocked, 36);
    }

    m_updating = true;
    for (int i = 0; i < kCategoryCount; ++i) {
        auto* root = new QTreeWidgetItem(m_tree);
        root->setText(kColName, QString::fromLatin1(kCategoryLabels[i]));
        root->setFlags(Qt::ItemIsEnabled);
        root->setExpanded(true);
        QFont boldFont = root->font(kColName);
        boldFont.setBold(true);
        root->setFont(kColName, boldFont);
        m_categoryRoots[static_cast<std::size_t>(i)] = root;
    }
    m_updating = false;

    connect(m_tree, &QTreeWidget::itemChanged, this, &SceneBrowserPanel::handleItemChanged);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &SceneBrowserPanel::handleSelectionChanged);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &SceneBrowserPanel::handleItemDoubleClicked);
    connect(m_tree, &QTreeWidget::itemEntered, this, &SceneBrowserPanel::handleItemEntered);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &SceneBrowserPanel::handleContextMenuRequested);

    layout->addWidget(m_tree, 1);

    m_dfmFooter = new QLabel(QStringLiteral("DFM: Ready"), this);
    m_dfmFooter->setObjectName(QStringLiteral("DfmStatusFooter"));
    m_dfmFooter->setWordWrap(true);
    setDfmStatusText(QStringLiteral("DFM: Ready"), TubeCAD::App::DiagnosticSeverity::Info);
    layout->addWidget(m_dfmFooter);
}

SceneBrowserPanel::~SceneBrowserPanel() {
    m_deferredDeletes.clear();
}

void SceneBrowserPanel::scheduleDeferredFlush() {
    if (m_flushScheduled) {
        return;
    }
    m_flushScheduled = true;
    QMetaObject::invokeMethod(this, [this]() {
        m_flushScheduled = false;
        if (m_dispatchDepth == 0) {
            m_deferredDeletes.clear();
        }
    }, Qt::QueuedConnection);
}

void SceneBrowserPanel::disposeTreeItem(QTreeWidgetItem* item) {
    if (item == nullptr) {
        return;
    }
    if (m_dispatchDepth > 0) {
        m_deferredDeletes.emplace_back(item);
    } else {
        delete item;
    }
}

int SceneBrowserPanel::categoryIndex(Category category) {
    const int idx = static_cast<int>(category);
    return (idx >= 0 && idx < kCategoryCount) ? idx : 0;
}

void SceneBrowserPanel::addItem(
    Category category,
    const QString& id,
    const QString& label,
    bool visible,
    bool locked)
{
    if (id.trimmed().isEmpty()) {
        return;
    }
    if (m_itemById.contains(id)) {
        removeItem(id);
    }

    QTreeWidgetItem* root = categoryRoot(category);
    if (root == nullptr) {
        return;
    }

    const bool prevUpdating = m_updating;
    m_updating = true;
    auto* item = new QTreeWidgetItem(root);
    item->setText(kColName, label);
    item->setData(kColName, kItemIdRole, id);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    item->setCheckState(kColVisible, visible ? Qt::Checked : Qt::Unchecked);
    item->setCheckState(kColLocked, locked ? Qt::Checked : Qt::Unchecked);
    item->setToolTip(kColVisible, QStringLiteral("Show / Hide"));
    item->setToolTip(kColLocked, QStringLiteral("Lock / Unlock selection"));
    root->setExpanded(true);
    m_itemById.insert(id, item);
    m_updating = prevUpdating;
}

void SceneBrowserPanel::removeItem(const QString& id) {
    QTreeWidgetItem* item = m_itemById.take(id);
    if (item == nullptr) {
        return;
    }
    const bool prevUpdating = m_updating;
    m_updating = true;
    if (QTreeWidgetItem* parent = item->parent()) {
        parent->removeChild(item);
    }
    disposeTreeItem(item);
    m_updating = prevUpdating;
}

void SceneBrowserPanel::clearCategory(Category category) {
    QTreeWidgetItem* root = categoryRoot(category);
    if (root == nullptr) {
        return;
    }
    const bool prevUpdating = m_updating;
    m_updating = true;
    while (root->childCount() > 0) {
        QTreeWidgetItem* child = root->takeChild(0);
        if (child != nullptr) {
            const QString id = child->data(kColName, kItemIdRole).toString();
            m_itemById.remove(id);
            disposeTreeItem(child);
        }
    }
    m_updating = prevUpdating;
}

void SceneBrowserPanel::clearAllItems() {
    clearCategory(Category::Scans);
    clearCategory(Category::ReferenceDatums);
    clearCategory(Category::Sketches);
    clearCategory(Category::SolidBodies);
    clearCategory(Category::RollCageTubes);
}

void SceneBrowserPanel::setItemVisible(const QString& id, bool visible) {
    QTreeWidgetItem* item = findItem(id);
    if (item == nullptr) {
        return;
    }
    const Qt::CheckState target = visible ? Qt::Checked : Qt::Unchecked;
    if (item->checkState(kColVisible) == target) {
        return;
    }
    const bool prevUpdating = m_updating;
    m_updating = true;
    item->setCheckState(kColVisible, target);
    m_updating = prevUpdating;
}

void SceneBrowserPanel::setItemLocked(const QString& id, bool locked) {
    QTreeWidgetItem* item = findItem(id);
    if (item == nullptr) {
        return;
    }
    const Qt::CheckState target = locked ? Qt::Checked : Qt::Unchecked;
    if (item->checkState(kColLocked) == target) {
        return;
    }
    const bool prevUpdating = m_updating;
    m_updating = true;
    item->setCheckState(kColLocked, target);
    m_updating = prevUpdating;
}

void SceneBrowserPanel::setDfmStatusText(
    const QString& text,
    TubeCAD::App::DiagnosticSeverity severity)
{
    m_dfmSeverity = severity;
    if (m_dfmFooter == nullptr) {
        return;
    }
    m_dfmFooter->setText(text);
    QString severityProp = QStringLiteral("info");
    if (severity == TubeCAD::App::DiagnosticSeverity::Warning) {
        severityProp = QStringLiteral("warning");
    } else if (severity == TubeCAD::App::DiagnosticSeverity::Error) {
        severityProp = QStringLiteral("error");
    }
    m_dfmFooter->setProperty("dfmSeverity", severityProp);
    if (QStyle* s = m_dfmFooter->style()) {
        s->unpolish(m_dfmFooter);
        s->polish(m_dfmFooter);
    }
}

QString SceneBrowserPanel::dfmStatusText() const {
    return (m_dfmFooter != nullptr) ? m_dfmFooter->text() : QString();
}

int SceneBrowserPanel::itemCount(Category category) const {
    QTreeWidgetItem* root = categoryRoot(category);
    return (root != nullptr) ? root->childCount() : 0;
}

QTreeWidgetItem* SceneBrowserPanel::categoryRoot(Category category) const {
    return m_categoryRoots[static_cast<std::size_t>(categoryIndex(category))];
}

QTreeWidgetItem* SceneBrowserPanel::findItem(const QString& id) const {
    return m_itemById.value(id, nullptr);
}

void SceneBrowserPanel::handleItemChanged(QTreeWidgetItem* item, int column) {
    if (m_updating || item == nullptr || item->parent() == nullptr) {
        return;
    }
    const QString id = item->data(kColName, kItemIdRole).toString();
    if (id.isEmpty()) {
        return;
    }
    if (column == kColVisible) {
        const bool visible = (item->checkState(kColVisible) == Qt::Checked);
        DispatchGuard guard(this);
        emit itemVisibilityToggled(id, visible);
    } else if (column == kColLocked) {
        const bool locked = (item->checkState(kColLocked) == Qt::Checked);
        DispatchGuard guard(this);
        emit itemLockToggled(id, locked);
    }
}

void SceneBrowserPanel::selectItemById(const QString& id) {
    if (m_tree == nullptr) {
        return;
    }
    const bool prevUpdating = m_updating;
    m_updating = true;
    m_tree->clearSelection();
    if (!id.isEmpty()) {
        if (QTreeWidgetItem* item = findItem(id)) {
            item->setSelected(true);
            m_tree->setCurrentItem(item);
            m_tree->scrollToItem(item);
        }
    }
    m_updating = prevUpdating;
}

bool SceneBrowserPanel::eventFilter(QObject* watched, QEvent* event) {
    if (m_tree && watched == m_tree->viewport() && event && event->type() == QEvent::Leave) {
        DispatchGuard guard(this);
        emit itemHovered(QString());
    }
    return QFrame::eventFilter(watched, event);
}

void SceneBrowserPanel::handleSelectionChanged() {
    if (m_updating || m_tree == nullptr) {
        return;
    }
    const auto selected = m_tree->selectedItems();
    if (selected.isEmpty()) {
        DispatchGuard guard(this);
        emit itemSelected(QString());
        return;
    }
    QTreeWidgetItem* item = selected.first();
    if (item == nullptr || item->parent() == nullptr) {
        return;
    }
    const QString id = item->data(kColName, kItemIdRole).toString();
    if (!id.isEmpty()) {
        DispatchGuard guard(this);
        emit itemSelected(id);
    }
}

void SceneBrowserPanel::handleItemDoubleClicked(QTreeWidgetItem* item, int column) {
    if (m_updating || item == nullptr || item->parent() == nullptr || column != kColName) {
        return;
    }
    const QString id = item->data(kColName, kItemIdRole).toString();
    if (!id.isEmpty()) {
        DispatchGuard guard(this);
        emit itemDoubleClicked(id);
    }
}

void SceneBrowserPanel::handleItemEntered(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column);
    if (m_updating) {
        return;
    }
    const QString id = (item != nullptr && item->parent() != nullptr)
        ? item->data(kColName, kItemIdRole).toString()
        : QString();
    DispatchGuard guard(this);
    emit itemHovered(id);
}

void SceneBrowserPanel::handleContextMenuRequested(const QPoint& pos) {
    if (m_updating || m_tree == nullptr) {
        return;
    }
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    if (item == nullptr || item->parent() == nullptr) {
        return;
    }
    const QString id = item->data(kColName, kItemIdRole).toString();
    if (!id.isEmpty()) {
        DispatchGuard guard(this);
        emit itemContextMenuRequested(id, m_tree->viewport()->mapToGlobal(pos));
    }
}

} // namespace TubeCAD::UI
