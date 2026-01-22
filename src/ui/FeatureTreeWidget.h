/**
 * @file FeatureTreeWidget.h
 * @brief Tree widget showing feature history and hierarchy
 */

#pragma once

#include <QTreeWidget>
#include <QMap>

// Forward declarations
namespace TubeCAD::Model {
    class IFeature;
    class Sketch;
}

/**
 * @class FeatureTreeWidget
 * @brief Displays the parametric feature tree (like SolidWorks FeatureManager)
 *
 * Shows:
 * - Origin (Reference planes)
 * - Sketches
 * - Features (Extrude, Cut, Revolve, etc.)
 * - Tubes
 *
 * Supports:
 * - Double-click to edit sketch
 * - Right-click context menu
 * - Drag to reorder (future)
 * - Suppress/Unsuppress features
 */
class FeatureTreeWidget : public QTreeWidget
{
    Q_OBJECT

public:
    explicit FeatureTreeWidget(QWidget* parent = nullptr);
    ~FeatureTreeWidget() override;

    void clear();
    void addOriginItem();
    void addSketch(TubeCAD::Model::Sketch* sketch);
    void removeSketch(TubeCAD::Model::Sketch* sketch);
    void addFeature(TubeCAD::Model::IFeature* feature);
    void removeFeature(int featureId);
    void updateFeature(int featureId);
    void setFeatureError(int featureId, const QString& error);

signals:
    void sketchDoubleClicked(TubeCAD::Model::Sketch* sketch);
    void deleteSketchRequested(TubeCAD::Model::Sketch* sketch);
    void featureSelected(TubeCAD::Model::IFeature* feature);
    void featureDoubleClicked(TubeCAD::Model::IFeature* feature);
    void suppressFeature(int featureId, bool suppress);
    void deleteFeatureRequested(int featureId);
    void editFeatureRequested(int featureId);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onItemDoubleClicked(QTreeWidgetItem* item, int column);
    void onItemSelectionChanged();

private:
    void setupUI();
    QTreeWidgetItem* findFeatureItem(int featureId);
    QString getFeatureIcon(const QString& typeName);

    QTreeWidgetItem* m_originItem;
    QTreeWidgetItem* m_sketchesItem;
    QTreeWidgetItem* m_featuresItem;

    QMap<int, QTreeWidgetItem*> m_featureItems;
    QMap<TubeCAD::Model::Sketch*, QTreeWidgetItem*> m_sketchItems;
};
