// libs/TubeCAD.Viewer/src/Selection/SelectionManager.cpp
#include <TubeCAD/Viewer/Selection/SelectionManager.h>
#include <vtkRenderer.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkCellPicker.h>

namespace TubeCAD::Viewer {

SelectionManager::SelectionManager(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

SelectionManager::~SelectionManager() = default;

void SelectionManager::setSelectionFilter(SelectionType filter) {
    m_filter = filter;
}

void SelectionManager::setMultiSelectEnabled(bool enabled) {
    m_multiSelect = enabled;
}

void SelectionManager::selectAt(int screenX, int screenY, bool add) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        vtkActor* actor = picker->GetActor();
        if (actor) {
            int featureId = -1; // TODO: Map actor to feature
            if (featureId >= 0) {
                if (!add && !m_multiSelect) {
                    clearSelection();
                }
                select(featureId);
            }
        }
    } else if (!add && !m_multiSelect) {
        clearSelection();
    }
}

void SelectionManager::select(int featureId) {
    if (m_selectedFeatures.insert(featureId).second) {
        updateHighlighting();
        emit selectionChanged();
    }
}

void SelectionManager::select(const SelectionInfo& info) {
    m_selectionInfos.push_back(info);
    if (info.featureId >= 0) {
        select(info.featureId);
    }
}

void SelectionManager::deselect(int featureId) {
    if (m_selectedFeatures.erase(featureId) > 0) {
        updateHighlighting();
        emit selectionChanged();
    }
}

void SelectionManager::clearSelection() {
    if (!m_selectedFeatures.empty()) {
        m_selectedFeatures.clear();
        m_selectionInfos.clear();
        updateHighlighting();
        emit selectionChanged();
    }
}

void SelectionManager::toggleSelection(int featureId) {
    if (isSelected(featureId)) {
        deselect(featureId);
    } else {
        select(featureId);
    }
}

std::optional<int> SelectionManager::firstSelectedFeature() const {
    if (m_selectedFeatures.empty()) {
        return std::nullopt;
    }
    return *m_selectedFeatures.begin();
}

bool SelectionManager::isSelected(int featureId) const {
    return m_selectedFeatures.count(featureId) > 0;
}

void SelectionManager::setSelectionColor(double r, double g, double b) {
    m_selectionColor[0] = r;
    m_selectionColor[1] = g;
    m_selectionColor[2] = b;
    updateHighlighting();
}

void SelectionManager::setPreselectionColor(double r, double g, double b) {
    m_preselectionColor[0] = r;
    m_preselectionColor[1] = g;
    m_preselectionColor[2] = b;
}

void SelectionManager::updatePreselection(int screenX, int screenY) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    int newPreselected = -1;
    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        vtkActor* actor = picker->GetActor();
        if (actor) {
            // TODO: Map actor to feature ID
        }
    }

    if (newPreselected != m_preselectedFeature) {
        m_preselectedFeature = newPreselected;
        emit preselectionChanged(m_preselectedFeature);
    }
}

void SelectionManager::clearPreselection() {
    if (m_preselectedFeature >= 0) {
        m_preselectedFeature = -1;
        emit preselectionChanged(-1);
    }
}

void SelectionManager::updateHighlighting() {
    // Restore all original colors first
    for (auto& [actor, color] : m_originalColors) {
        if (actor && actor->GetProperty()) {
            actor->GetProperty()->SetColor(color[0], color[1], color[2]);
        }
    }

    // Apply selection color to selected actors
    for (int featureId : m_selectedFeatures) {
        vtkActor* actor = findActorForFeature(featureId);
        if (actor) {
            highlightActor(actor, true);
        }
    }
}

void SelectionManager::highlightActor(vtkActor* actor, bool selected) {
    if (!actor || !actor->GetProperty()) return;

    if (selected) {
        // Save original color if not already saved
        if (m_originalColors.find(actor) == m_originalColors.end()) {
            double color[3];
            actor->GetProperty()->GetColor(color);
            m_originalColors[actor] = {color[0], color[1], color[2]};
        }
        actor->GetProperty()->SetColor(m_selectionColor[0], m_selectionColor[1], m_selectionColor[2]);
    } else {
        // Restore original color
        auto it = m_originalColors.find(actor);
        if (it != m_originalColors.end()) {
            actor->GetProperty()->SetColor(it->second[0], it->second[1], it->second[2]);
        }
    }
}

vtkActor* SelectionManager::findActorForFeature(int featureId) {
    // TODO: Implement via FeatureRenderer mapping
    Q_UNUSED(featureId);
    return nullptr;
}

} // namespace TubeCAD::Viewer
