/**
 * @file FeatureTreeWidget.cpp
 * @brief Feature tree widget implementation
 */

#include "FeatureTreeWidget.h"

#include <QHeaderView>
#include <QMenu>
#include <QContextMenuEvent>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#endif

FeatureTreeWidget::FeatureTreeWidget(QWidget* parent)
    : QTreeWidget(parent)
    , m_originItem(nullptr)
    , m_sketchesItem(nullptr)
    , m_featuresItem(nullptr)
{
    setupUI();

    connect(this, &QTreeWidget::itemDoubleClicked,
            this, &FeatureTreeWidget::onItemDoubleClicked);
    connect(this, &QTreeWidget::itemSelectionChanged,
            this, &FeatureTreeWidget::onItemSelectionChanged);
}

FeatureTreeWidget::~FeatureTreeWidget() = default;

void FeatureTreeWidget::setupUI()
{
    setHeaderLabel(tr("Feature Tree"));
    setSelectionMode(QAbstractItemView::SingleSelection);
    setExpandsOnDoubleClick(false);
    setAnimated(true);

    // Add root items
    addOriginItem();

    m_sketchesItem = new QTreeWidgetItem(this);
    m_sketchesItem->setText(0, tr("Sketches"));
    m_sketchesItem->setExpanded(true);

    m_featuresItem = new QTreeWidgetItem(this);
    m_featuresItem->setText(0, tr("Features"));
    m_featuresItem->setExpanded(true);
}

void FeatureTreeWidget::clear()
{
    // Clear feature and sketch items, keep structure
    m_featureItems.clear();
    m_sketchItems.clear();

    if (m_sketchesItem) {
        while (m_sketchesItem->childCount() > 0) {
            delete m_sketchesItem->takeChild(0);
        }
    }

    if (m_featuresItem) {
        while (m_featuresItem->childCount() > 0) {
            delete m_featuresItem->takeChild(0);
        }
    }
}

void FeatureTreeWidget::addOriginItem()
{
    m_originItem = new QTreeWidgetItem(this);
    m_originItem->setText(0, tr("Origin"));

    // Add reference planes
    QTreeWidgetItem* xyPlane = new QTreeWidgetItem(m_originItem);
    xyPlane->setText(0, tr("XY Plane (Front)"));

    QTreeWidgetItem* xzPlane = new QTreeWidgetItem(m_originItem);
    xzPlane->setText(0, tr("XZ Plane (Top)"));

    QTreeWidgetItem* yzPlane = new QTreeWidgetItem(m_originItem);
    yzPlane->setText(0, tr("YZ Plane (Right)"));

    // Add origin point
    QTreeWidgetItem* originPt = new QTreeWidgetItem(m_originItem);
    originPt->setText(0, tr("Origin Point"));

    m_originItem->setExpanded(true);
}

void FeatureTreeWidget::addSketch(TubeCAD::Model::Sketch* sketch)
{
#ifdef TUBECAD_NEW_MODEL
    if (!sketch || !m_sketchesItem) return;

    QTreeWidgetItem* item = new QTreeWidgetItem(m_sketchesItem);
    item->setText(0, sketch->name());
    item->setData(0, Qt::UserRole, QVariant::fromValue(static_cast<void*>(sketch)));
    item->setData(0, Qt::UserRole + 1, QString("Sketch"));

    m_sketchItems[sketch] = item;
#else
    Q_UNUSED(sketch)
#endif
}

void FeatureTreeWidget::addFeature(TubeCAD::Model::IFeature* feature)
{
#ifdef TUBECAD_NEW_MODEL
    if (!feature || !m_featuresItem) return;

    QTreeWidgetItem* item = new QTreeWidgetItem(m_featuresItem);
    item->setText(0, QString("%1 (%2)").arg(feature->name()).arg(feature->typeName()));
    item->setData(0, Qt::UserRole, feature->id());
    item->setData(0, Qt::UserRole + 1, feature->typeName());
    item->setData(0, Qt::UserRole + 2, QVariant::fromValue(static_cast<void*>(feature)));

    if (feature->isSuppressed()) {
        item->setForeground(0, Qt::gray);
    }

    if (!feature->isValid()) {
        item->setForeground(0, Qt::red);
        item->setToolTip(0, feature->errorMessage());
    }

    m_featureItems[feature->id()] = item;
#else
    Q_UNUSED(feature)
#endif
}

void FeatureTreeWidget::removeFeature(int featureId)
{
    QTreeWidgetItem* item = findFeatureItem(featureId);
    if (item) {
        delete item;
        m_featureItems.remove(featureId);
    }
}

void FeatureTreeWidget::removeSketch(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch) return;

    QTreeWidgetItem* item = m_sketchItems.value(sketch, nullptr);
    if (item) {
        delete item;
        m_sketchItems.remove(sketch);
    }
}

void FeatureTreeWidget::updateFeature(int featureId)
{
#ifdef TUBECAD_NEW_MODEL
    QTreeWidgetItem* item = findFeatureItem(featureId);
    if (!item) return;

    TubeCAD::Model::IFeature* feature =
        static_cast<TubeCAD::Model::IFeature*>(item->data(0, Qt::UserRole + 2).value<void*>());

    if (!feature) return;

    item->setText(0, QString("%1 (%2)").arg(feature->name()).arg(feature->typeName()));

    if (feature->isSuppressed()) {
        item->setForeground(0, Qt::gray);
    } else if (!feature->isValid()) {
        item->setForeground(0, Qt::red);
        item->setToolTip(0, feature->errorMessage());
    } else {
        item->setForeground(0, palette().text().color());
        item->setToolTip(0, QString());
    }
#else
    Q_UNUSED(featureId)
#endif
}

void FeatureTreeWidget::setFeatureError(int featureId, const QString& error)
{
    QTreeWidgetItem* item = findFeatureItem(featureId);
    if (item) {
        item->setForeground(0, Qt::red);
        item->setToolTip(0, error);
    }
}

QTreeWidgetItem* FeatureTreeWidget::findFeatureItem(int featureId)
{
    return m_featureItems.value(featureId, nullptr);
}

void FeatureTreeWidget::onItemDoubleClicked(QTreeWidgetItem* item, int column)
{
    Q_UNUSED(column)

    if (!item) return;

    QString type = item->data(0, Qt::UserRole + 1).toString();

#ifdef TUBECAD_NEW_MODEL
    if (type == "Sketch") {
        TubeCAD::Model::Sketch* sketch =
            static_cast<TubeCAD::Model::Sketch*>(item->data(0, Qt::UserRole).value<void*>());
        if (sketch) {
            emit sketchDoubleClicked(sketch);
        }
    } else if (!type.isEmpty()) {
        TubeCAD::Model::IFeature* feature =
            static_cast<TubeCAD::Model::IFeature*>(item->data(0, Qt::UserRole + 2).value<void*>());
        if (feature) {
            emit featureDoubleClicked(feature);
        }
    }
#endif
}

void FeatureTreeWidget::onItemSelectionChanged()
{
#ifdef TUBECAD_NEW_MODEL
    QList<QTreeWidgetItem*> items = selectedItems();
    if (items.isEmpty()) return;

    QTreeWidgetItem* item = items.first();
    QString type = item->data(0, Qt::UserRole + 1).toString();

    if (!type.isEmpty() && type != "Sketch") {
        TubeCAD::Model::IFeature* feature =
            static_cast<TubeCAD::Model::IFeature*>(item->data(0, Qt::UserRole + 2).value<void*>());
        if (feature) {
            emit featureSelected(feature);
        }
    }
#endif
}

void FeatureTreeWidget::contextMenuEvent(QContextMenuEvent* event)
{
    QTreeWidgetItem* item = itemAt(event->pos());
    if (!item) return;

    QString type = item->data(0, Qt::UserRole + 1).toString();
    if (type.isEmpty()) return;

    QMenu menu(this);

#ifdef TUBECAD_NEW_MODEL
    if (type == "Sketch") {
        TubeCAD::Model::Sketch* sketch =
            static_cast<TubeCAD::Model::Sketch*>(item->data(0, Qt::UserRole).value<void*>());

        menu.addAction(tr("Edit Sketch"), this, [this, sketch]() {
            if (sketch) {
                emit sketchDoubleClicked(sketch);
            }
        });

        menu.addSeparator();

        menu.addAction(tr("Delete Sketch"), this, [this, sketch]() {
            if (sketch) {
                emit deleteSketchRequested(sketch);
            }
        });
    } else {
        int featureId = item->data(0, Qt::UserRole).toInt();

        menu.addAction(tr("Edit Feature"), this, [this, featureId]() {
            emit editFeatureRequested(featureId);
        });

        menu.addSeparator();

        TubeCAD::Model::IFeature* feature =
            static_cast<TubeCAD::Model::IFeature*>(item->data(0, Qt::UserRole + 2).value<void*>());

        if (feature) {
            bool suppressed = feature->isSuppressed();
            menu.addAction(suppressed ? tr("Unsuppress") : tr("Suppress"),
                          this, [this, featureId, suppressed]() {
                emit suppressFeature(featureId, !suppressed);
            });
        }

        menu.addSeparator();

        menu.addAction(tr("Delete"), this, [this, featureId]() {
            emit deleteFeatureRequested(featureId);
        });
    }
#endif

    menu.exec(event->globalPos());
}

QString FeatureTreeWidget::getFeatureIcon(const QString& typeName)
{
    // Future: Return icon path based on feature type
    Q_UNUSED(typeName)
    return QString();
}
