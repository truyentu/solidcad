// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionManager.h
#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <gp_Pnt.hxx>
#include <set>
#include <optional>
#include <map>
#include <array>

class vtkRenderer;
class vtkActor;

namespace TubeCAD::Viewer {

/**
 * @brief Types of selectable entities
 */
enum class SelectionType {
    None,
    Vertex,
    Edge,
    Face,
    Feature,    // Entire tube/feature
    Point       // Centerline point
};

/**
 * @brief Represents a single selection
 */
struct SelectionInfo {
    SelectionType type = SelectionType::None;
    int featureId = -1;
    int entityIndex = -1;   // Vertex/edge/face index within feature
    int pointIndex = -1;    // For centerline point selection
    gp_Pnt worldPosition;   // Pick position in world coords
};

/**
 * @brief Manages entity selection and highlighting
 */
class SelectionManager : public QObject {
    Q_OBJECT

public:
    explicit SelectionManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SelectionManager();

    // === Selection Mode ===
    void setSelectionFilter(SelectionType filter);
    SelectionType selectionFilter() const { return m_filter; }

    void setMultiSelectEnabled(bool enabled);
    bool isMultiSelectEnabled() const { return m_multiSelect; }

    // === Selection Operations ===
    void selectAt(int screenX, int screenY, bool add = false);
    void select(int featureId);
    void select(const SelectionInfo& info);
    void deselect(int featureId);
    void clearSelection();
    void toggleSelection(int featureId);

    // === Query ===
    bool hasSelection() const { return !m_selectedFeatures.empty(); }
    std::set<int> selectedFeatures() const { return m_selectedFeatures; }
    std::optional<int> firstSelectedFeature() const;
    bool isSelected(int featureId) const;
    std::vector<SelectionInfo> selectionInfos() const { return m_selectionInfos; }

    // === Highlighting ===
    void setSelectionColor(double r, double g, double b);
    void setPreselectionColor(double r, double g, double b);
    void updatePreselection(int screenX, int screenY);
    void clearPreselection();

signals:
    void selectionChanged();
    void preselectionChanged(int featureId);

private:
    void updateHighlighting();
    void highlightActor(vtkActor* actor, bool selected);
    vtkActor* findActorForFeature(int featureId);

    vtkRenderer* m_renderer;

    SelectionType m_filter = SelectionType::Feature;
    bool m_multiSelect = false;

    std::set<int> m_selectedFeatures;
    std::vector<SelectionInfo> m_selectionInfos;
    int m_preselectedFeature = -1;

    // Colors
    double m_selectionColor[3] = {0.0, 0.8, 0.0};   // Green
    double m_preselectionColor[3] = {0.8, 0.8, 0.0}; // Yellow

    // Original colors for restoration
    std::map<vtkActor*, std::array<double, 3>> m_originalColors;
};

} // namespace TubeCAD::Viewer
