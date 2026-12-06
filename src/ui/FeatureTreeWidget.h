/**
 * @file FeatureTreeWidget.h
 * @brief Tree widget showing feature history and hierarchy
 */

#pragma once

#include <QMap>
#include <QTreeWidget>
#include <vector>

// Forward declarations
namespace TubeCAD::Model {
    class IFeature;
    class PartDocument;
    class Sketch;
    struct ReferencePlane;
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
    void syncReferencePlanes(const std::vector<TubeCAD::Model::ReferencePlane>& planes);
    void addSketch(TubeCAD::Model::Sketch* sketch);
    void removeSketch(TubeCAD::Model::Sketch* sketch);
    void addFeature(TubeCAD::Model::IFeature* feature);
    void removeFeature(int featureId);
    void updateFeature(int featureId);
    void setFeatureError(int featureId, const QString& error);
    void setRollbackVisualState(const TubeCAD::Model::PartDocument* doc);
    void highlightDependencyChain(const std::vector<int>& parentIds, const std::vector<int>& childIds);
    void selectPlaneItem(int planeId);
    void selectSketchItem(int sketchId);
    void selectFeatureItem(int featureId);
    void clearTreeSelection();

signals:
    void sketchSelected(TubeCAD::Model::Sketch* sketch);
    void sketchDoubleClicked(TubeCAD::Model::Sketch* sketch);
    void editSketchPlaneRequested(TubeCAD::Model::Sketch* sketch);
    void sketchToggleVisibilityRequested(TubeCAD::Model::Sketch* sketch);
    void deleteSketchRequested(TubeCAD::Model::Sketch* sketch);
    void featureSelected(TubeCAD::Model::IFeature* feature);
    void featureDoubleClicked(TubeCAD::Model::IFeature* feature);
    void suppressFeature(int featureId, bool suppress);
    void deleteFeatureRequested(int featureId);
    void editFeatureRequested(int featureId);
    void rollbackToFeatureRequested(int featureId);
    void rollToEndRequested();
    void whatsWrongRequested(int featureId);
    void planeSelected(int planeId);
    void planeDoubleClicked(int planeId);  // Emitted when reference plane is double-clicked
    void planeNormalToRequested(int planeId);
    void planeToggleVisibilityRequested(int planeId);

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
