/**
 * @file FeatureTreeWidget.cpp
 * @brief Feature tree widget implementation
 */

#include "FeatureTreeWidget.h"

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QMenu>
#include <QSignalBlocker>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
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

    // Add reference planes with plane IDs as data
    // Default plane IDs: -1 = Front, -2 = Top, -3 = Right
    QTreeWidgetItem* frontPlane = new QTreeWidgetItem(m_originItem);
    frontPlane->setText(0, tr("Front Plane"));
    frontPlane->setData(0, Qt::UserRole, -1);  // Plane ID
    frontPlane->setData(0, Qt::UserRole + 1, QString("Plane"));

    QTreeWidgetItem* topPlane = new QTreeWidgetItem(m_originItem);
    topPlane->setText(0, tr("Top Plane"));
    topPlane->setData(0, Qt::UserRole, -2);  // Plane ID
    topPlane->setData(0, Qt::UserRole + 1, QString("Plane"));

    QTreeWidgetItem* rightPlane = new QTreeWidgetItem(m_originItem);
    rightPlane->setText(0, tr("Right Plane"));
    rightPlane->setData(0, Qt::UserRole, -3);  // Plane ID
    rightPlane->setData(0, Qt::UserRole + 1, QString("Plane"));

    // Add origin point
    QTreeWidgetItem* originPt = new QTreeWidgetItem(m_originItem);
    originPt->setText(0, tr("Origin Point"));

    m_originItem->setExpanded(true);
}

void FeatureTreeWidget::syncReferencePlanes(const std::vector<TubeCAD::Model::ReferencePlane>& planes)
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_originItem) return;
    // Remove previously appended custom planes (UserRole > 0) while preserving Front/Top/Right/Origin Point
    for (int i = m_originItem->childCount() - 1; i >= 0; --i) {
        QTreeWidgetItem* child = m_originItem->child(i);
        if (child && child->data(0, Qt::UserRole + 1).toString() == QLatin1String("Plane") &&
            child->data(0, Qt::UserRole).toInt() > 0) {
            delete m_originItem->takeChild(i);
        }
    }
    for (const auto& rp : planes) {
        if (rp.isDefault) continue;
        auto* planeItem = new QTreeWidgetItem(m_originItem);
        planeItem->setText(0, rp.name);
        planeItem->setData(0, Qt::UserRole, rp.id);
        planeItem->setData(0, Qt::UserRole + 1, QStringLiteral("Plane"));
    }
    m_originItem->setExpanded(true);
#else
    Q_UNUSED(planes);
#endif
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
        item->setData(0, Qt::ForegroundRole, QVariant());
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
    } else if (type == "Plane") {
        int planeId = item->data(0, Qt::UserRole).toInt();
        emit planeDoubleClicked(planeId);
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

    if (type == QLatin1String("Plane")) {
        emit planeSelected(item->data(0, Qt::UserRole).toInt());
    } else if (type == QLatin1String("Sketch")) {
        TubeCAD::Model::Sketch* sketch =
            static_cast<TubeCAD::Model::Sketch*>(item->data(0, Qt::UserRole).value<void*>());
        if (sketch) emit sketchSelected(sketch);
    } else if (!type.isEmpty()) {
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
    QTreeWidgetItem* item = viewport() ? itemAt(viewport()->mapFromParent(event->pos())) : nullptr;
    if (!item) item = itemAt(event->pos());
    if (!item) return;

    QString type = item->data(0, Qt::UserRole + 1).toString();
    if (type.isEmpty()) return;

    QMenu menu(this);

#ifdef TUBECAD_NEW_MODEL
    if (type == QLatin1String("Plane")) {
        const int planeId = item->data(0, Qt::UserRole).toInt();
        const QString planeName = item->text(0);
        menu.addAction(tr("New Sketch on %1").arg(planeName), this, [this, planeId]() {
            emit planeDoubleClicked(planeId);
        });
        menu.addAction(tr("Normal To %1").arg(planeName), this, [this, planeId]() {
            emit planeNormalToRequested(planeId);
        });
        menu.addAction(tr("Hide / Show %1").arg(planeName), this, [this, planeId]() {
            emit planeToggleVisibilityRequested(planeId);
        });
    } else if (type == "Sketch") {
        TubeCAD::Model::Sketch* sketch =
            static_cast<TubeCAD::Model::Sketch*>(item->data(0, Qt::UserRole).value<void*>());

        menu.addAction(tr("Edit Sketch"), this, [this, sketch]() {
            if (sketch) {
                emit sketchDoubleClicked(sketch);
            }
        });
        menu.addAction(tr("Edit Sketch Plane…"), this, [this, sketch]() {
            if (sketch) {
                emit editSketchPlaneRequested(sketch);
            }
        });
        if (sketch && (!sketch->conflictingConstraintIds().empty() || !sketch->isValid())) {
            menu.addAction(tr("What's Wrong…"), this, [this, sketch]() {
                if (sketch) emit whatsWrongRequested(sketch->id());
            });
        }
        menu.addAction(tr("Hide / Show Sketch"), this, [this, sketch]() {
            if (sketch) emit sketchToggleVisibilityRequested(sketch);
        });

        menu.addSeparator();

        menu.addAction(tr("Delete Sketch"), this, [this, sketch]() {
            if (sketch) {
                emit deleteSketchRequested(sketch);
            }
        });
    } else if (type != QLatin1String("Plane")) {
        int featureId = item->data(0, Qt::UserRole).toInt();

        menu.addAction(tr("Edit Feature…"), this, [this, featureId]() {
            emit editFeatureRequested(featureId);
        });

        TubeCAD::Model::IFeature* feature =
            static_cast<TubeCAD::Model::IFeature*>(item->data(0, Qt::UserRole + 2).value<void*>());

        if (feature && (!feature->isValid() || !feature->errorMessage().isEmpty())) {
            menu.addAction(tr("What's Wrong…"), this, [this, featureId]() {
                emit whatsWrongRequested(featureId);
            });
        }

        menu.addSeparator();
        menu.addAction(tr("Rollback to Here"), this, [this, featureId]() {
            emit rollbackToFeatureRequested(featureId);
        });
        menu.addAction(tr("Roll to End"), this, [this]() {
            emit rollToEndRequested();
        });
        menu.addSeparator();

        if (feature) {
            bool suppressed = feature->isSuppressed();
            menu.addAction(suppressed ? tr("Unsuppress") : tr("Suppress"),
                          this, [this, featureId, suppressed]() {
                emit suppressFeature(featureId, !suppressed);
            });
        }

        menu.addSeparator();

        menu.addAction(tr("Delete…"), this, [this, featureId]() {
            emit deleteFeatureRequested(featureId);
        });
    }
#endif

    menu.exec(event->globalPos());
}

void FeatureTreeWidget::setRollbackVisualState(const TubeCAD::Model::PartDocument* doc)
{
#ifdef TUBECAD_NEW_MODEL
    if (!doc) return;
    const auto& feats = doc->features();
    if (m_featuresItem) {
        for (size_t idx = 0; idx < feats.size(); ++idx) {
            if (!feats[idx]) continue;
            QTreeWidgetItem* item = findFeatureItem(feats[idx]->id());
            if (!item) continue;
            const int curIdx = m_featuresItem->indexOfChild(item);
            if (curIdx >= 0 && curIdx != static_cast<int>(idx)) {
                const bool wasSel = item->isSelected();
                m_featuresItem->takeChild(curIdx);
                m_featuresItem->insertChild(std::min(static_cast<int>(idx), m_featuresItem->childCount()), item);
                if (wasSel) item->setSelected(true);
            }
        }
    }
    for (auto it = m_sketchItems.begin(); it != m_sketchItems.end(); ++it) {
        TubeCAD::Model::Sketch* sk = it.key();
        QTreeWidgetItem* item = it.value();
        if (!sk || !item) continue;
        if (!sk->conflictingConstraintIds().empty() || !sk->isValid()) {
            item->setForeground(0, Qt::red);
            item->setToolTip(0, sk->errorMessage());
        } else {
            item->setData(0, Qt::ForegroundRole, QVariant());
            item->setToolTip(0, QString());
        }
    }
    for (auto* f : feats) {
        if (!f) continue;
        QTreeWidgetItem* item = findFeatureItem(f->id());
        if (!item) continue;
        const bool rolled = doc->isFeatureRolledBack(f->id());
        if (rolled) {
            item->setText(0, QStringLiteral("[Rolled Back] %1 (%2)").arg(f->name(), f->typeName()));
            item->setForeground(0, QColor("#94a3b8"));
        } else {
            updateFeature(f->id());
        }
    }
#else
    Q_UNUSED(doc);
#endif
}

void FeatureTreeWidget::highlightDependencyChain(
    const std::vector<int>& parentIds, const std::vector<int>& childIds)
{
    for (auto it = m_featureItems.begin(); it != m_featureItems.end(); ++it) {
        if (QTreeWidgetItem* item = it.value()) item->setBackground(0, Qt::NoBrush);
    }
    for (int pid : parentIds) {
        if (QTreeWidgetItem* item = findFeatureItem(pid)) item->setBackground(0, QColor(56, 189, 248, 45));
    }
    for (int cid : childIds) {
        if (QTreeWidgetItem* item = findFeatureItem(cid)) item->setBackground(0, QColor(168, 85, 247, 45));
    }
}

void FeatureTreeWidget::selectPlaneItem(int planeId)
{
    if (!m_originItem) return;
    const QSignalBlocker blocker(this);
    clearSelection();
    if (planeId == 0) return;
    for (int i = 0; i < m_originItem->childCount(); ++i) {
        QTreeWidgetItem* child = m_originItem->child(i);
        if (child && child->data(0, Qt::UserRole + 1).toString() == QLatin1String("Plane") &&
            child->data(0, Qt::UserRole).toInt() == planeId) {
            child->setSelected(true);
            setCurrentItem(child);
            scrollToItem(child);
            break;
        }
    }
}

void FeatureTreeWidget::selectSketchItem(int sketchId)
{
#ifdef TUBECAD_NEW_MODEL
    const QSignalBlocker blocker(this);
    clearSelection();
    for (auto it = m_sketchItems.begin(); it != m_sketchItems.end(); ++it) {
        if (it.key() && it.key()->id() == sketchId && it.value()) {
            it.value()->setSelected(true);
            setCurrentItem(it.value());
            scrollToItem(it.value());
            break;
        }
    }
#else
    Q_UNUSED(sketchId);
#endif
}

void FeatureTreeWidget::selectFeatureItem(int featureId)
{
    const QSignalBlocker blocker(this);
    clearSelection();
    if (QTreeWidgetItem* item = findFeatureItem(featureId)) {
        item->setSelected(true);
        setCurrentItem(item);
        scrollToItem(item);
    }
}

void FeatureTreeWidget::clearTreeSelection()
{
    const QSignalBlocker blocker(this);
    clearSelection();
}

QString FeatureTreeWidget::getFeatureIcon(const QString& typeName)
{
    // Future: Return icon path based on feature type
    Q_UNUSED(typeName)
    return QString();
}
