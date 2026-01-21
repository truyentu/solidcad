// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/FeatureTreePanel.h
#pragma once

#include <QDockWidget>
#include <QTreeView>
#include <QStandardItemModel>
#include <memory>

namespace TubeCAD::Model {
class PartDocument;
class IFeature;
}

namespace TubeCAD::UI {

/**
 * @brief Feature tree panel showing document structure
 */
class FeatureTreePanel : public QDockWidget {
    Q_OBJECT

public:
    explicit FeatureTreePanel(QWidget* parent = nullptr);
    ~FeatureTreePanel() override;

    void setDocument(Model::PartDocument* document);
    int selectedFeatureId() const;
    void selectFeature(int featureId);

signals:
    void featureSelected(int featureId);
    void featureDoubleClicked(int featureId);
    void featureContextMenu(int featureId, const QPoint& globalPos);
    void editFeatureRequested(int featureId);
    void deleteFeatureRequested(int featureId);
    void suppressFeatureRequested(int featureId, bool suppress);
    void renameFeatureRequested(int featureId, const QString& newName);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onSelectionChanged();
    void onItemDoubleClicked(const QModelIndex& index);
    void onDocumentChanged();

private:
    void setupUI();
    void rebuildTree();
    void addFeatureItem(Model::IFeature* feature, QStandardItem* parent);
    QIcon iconForFeature(Model::IFeature* feature) const;
    QString displayNameForFeature(Model::IFeature* feature) const;

    QTreeView* m_treeView;
    QStandardItemModel* m_model;
    Model::PartDocument* m_document = nullptr;

    static constexpr int FeatureIdRole = Qt::UserRole + 1;
    static constexpr int FeatureTypeRole = Qt::UserRole + 2;
};

} // namespace TubeCAD::UI
