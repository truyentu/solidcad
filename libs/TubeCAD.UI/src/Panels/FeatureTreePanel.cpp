// libs/TubeCAD.UI/src/Panels/FeatureTreePanel.cpp
#include <TubeCAD/UI/Panels/FeatureTreePanel.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>

#include <QVBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>
#include <QHeaderView>

namespace TubeCAD::UI {

FeatureTreePanel::FeatureTreePanel(QWidget* parent)
    : QDockWidget(tr("Features"), parent)
{
    setupUI();
}

FeatureTreePanel::~FeatureTreePanel() = default;

void FeatureTreePanel::setupUI() {
    auto* container = new QWidget(this);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);

    m_treeView = new QTreeView(container);
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({tr("Name"), tr("Type")});

    m_treeView->setModel(m_model);
    m_treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_treeView->setDragDropMode(QAbstractItemView::InternalMove);
    m_treeView->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_treeView->header()->setStretchLastSection(true);
    m_treeView->setContextMenuPolicy(Qt::DefaultContextMenu);

    connect(m_treeView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FeatureTreePanel::onSelectionChanged);
    connect(m_treeView, &QTreeView::doubleClicked,
            this, &FeatureTreePanel::onItemDoubleClicked);

    layout->addWidget(m_treeView);
    setWidget(container);
}

void FeatureTreePanel::setDocument(Model::PartDocument* document) {
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }

    m_document = document;

    if (m_document) {
        connect(m_document, &Model::PartDocument::featureAdded,
                this, &FeatureTreePanel::onDocumentChanged);
        connect(m_document, &Model::PartDocument::featureRemoved,
                this, &FeatureTreePanel::onDocumentChanged);
        connect(m_document, &Model::PartDocument::featureModified,
                this, &FeatureTreePanel::onDocumentChanged);
    }

    rebuildTree();
}

int FeatureTreePanel::selectedFeatureId() const {
    auto indexes = m_treeView->selectionModel()->selectedIndexes();
    if (indexes.isEmpty()) return -1;

    return m_model->data(indexes.first(), FeatureIdRole).toInt();
}

void FeatureTreePanel::selectFeature(int featureId) {
    for (int row = 0; row < m_model->rowCount(); ++row) {
        auto index = m_model->index(row, 0);
        if (m_model->data(index, FeatureIdRole).toInt() == featureId) {
            m_treeView->setCurrentIndex(index);
            return;
        }
    }
}

void FeatureTreePanel::contextMenuEvent(QContextMenuEvent* event) {
    auto index = m_treeView->indexAt(m_treeView->viewport()->mapFromGlobal(event->globalPos()));
    if (!index.isValid()) return;

    int featureId = m_model->data(index, FeatureIdRole).toInt();
    if (featureId < 0) return;

    QMenu menu(this);
    auto* editAction = menu.addAction(tr("Edit"));
    auto* renameAction = menu.addAction(tr("Rename"));
    menu.addSeparator();
    auto* suppressAction = menu.addAction(tr("Suppress"));
    suppressAction->setCheckable(true);
    menu.addSeparator();
    auto* deleteAction = menu.addAction(tr("Delete"));

    connect(editAction, &QAction::triggered, this, [this, featureId]() {
        emit editFeatureRequested(featureId);
    });
    connect(renameAction, &QAction::triggered, this, [this, index]() {
        m_treeView->edit(index);
    });
    connect(deleteAction, &QAction::triggered, this, [this, featureId]() {
        emit deleteFeatureRequested(featureId);
    });
    connect(suppressAction, &QAction::triggered, this, [this, featureId](bool checked) {
        emit suppressFeatureRequested(featureId, checked);
    });

    emit featureContextMenu(featureId, event->globalPos());
    menu.exec(event->globalPos());
}

void FeatureTreePanel::onSelectionChanged() {
    int featureId = selectedFeatureId();
    if (featureId >= 0) {
        emit featureSelected(featureId);
    }
}

void FeatureTreePanel::onItemDoubleClicked(const QModelIndex& index) {
    int featureId = m_model->data(index, FeatureIdRole).toInt();
    if (featureId >= 0) {
        emit featureDoubleClicked(featureId);
    }
}

void FeatureTreePanel::onDocumentChanged() {
    rebuildTree();
}

void FeatureTreePanel::rebuildTree() {
    m_model->removeRows(0, m_model->rowCount());

    if (!m_document) return;

    for (auto* feature : m_document->features()) {
        addFeatureItem(feature, m_model->invisibleRootItem());
    }

    m_treeView->expandAll();
}

void FeatureTreePanel::addFeatureItem(Model::IFeature* feature, QStandardItem* parent) {
    auto* nameItem = new QStandardItem(iconForFeature(feature), displayNameForFeature(feature));
    nameItem->setData(feature->id(), FeatureIdRole);
    nameItem->setData(feature->typeName(), FeatureTypeRole);

    auto* typeItem = new QStandardItem(feature->typeName());
    typeItem->setEditable(false);

    if (feature->isSuppressed()) {
        QFont font = nameItem->font();
        font.setItalic(true);
        nameItem->setFont(font);
        typeItem->setFont(font);
    }

    parent->appendRow({nameItem, typeItem});
}

QIcon FeatureTreePanel::iconForFeature(Model::IFeature* feature) const {
    // TODO: Return appropriate icon based on feature type
    Q_UNUSED(feature);
    return QIcon();
}

QString FeatureTreePanel::displayNameForFeature(Model::IFeature* feature) const {
    return feature->name();
}

} // namespace TubeCAD::UI
