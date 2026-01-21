// libs/TubeCAD.Viewer/src/Renderers/FeatureRenderer.cpp
#include <TubeCAD/Viewer/Renderers/FeatureRenderer.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>

#include <vtkRenderer.h>
#include <vtkActor.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>

namespace TubeCAD::Viewer {

FeatureRenderer::FeatureRenderer(vtkRenderer* renderer)
    : m_renderer(renderer)
{
}

FeatureRenderer::~FeatureRenderer() {
    clear();
}

void FeatureRenderer::setDocument(Model::PartDocument* document) {
    clear();
    m_document = document;
    if (m_document) {
        updateAll();
    }
}

void FeatureRenderer::updateAll() {
    if (!m_document) return;

    for (auto* feature : m_document->features()) {
        if (m_featureActors.find(feature->id()) == m_featureActors.end()) {
            createActorForFeature(feature);
        } else {
            updateActorForFeature(feature);
        }
    }
}

void FeatureRenderer::updateFeature(int featureId) {
    if (!m_document) return;

    auto* feature = m_document->feature(featureId);
    if (feature) {
        if (m_featureActors.find(featureId) == m_featureActors.end()) {
            createActorForFeature(feature);
        } else {
            updateActorForFeature(feature);
        }
    }
}

void FeatureRenderer::removeFeature(int featureId) {
    auto it = m_featureActors.find(featureId);
    if (it != m_featureActors.end()) {
        m_renderer->RemoveActor(it->second);
        m_actorToFeature.erase(it->second);
        m_featureActors.erase(it);
    }
}

void FeatureRenderer::clear() {
    for (auto& [id, actor] : m_featureActors) {
        m_renderer->RemoveActor(actor);
    }
    m_featureActors.clear();
    m_actorToFeature.clear();
}

vtkActor* FeatureRenderer::actorForFeature(int featureId) const {
    auto it = m_featureActors.find(featureId);
    if (it != m_featureActors.end()) {
        return it->second;
    }
    return nullptr;
}

int FeatureRenderer::featureForActor(vtkActor* actor) const {
    auto it = m_actorToFeature.find(actor);
    if (it != m_actorToFeature.end()) {
        return it->second;
    }
    return -1;
}

void FeatureRenderer::createActorForFeature(Model::IFeature* feature) {
    if (!feature || !feature->hasShape()) return;

    // TODO: Convert TopoDS_Shape to VTK polydata
    // For now, create an empty actor placeholder
    auto actor = vtkSmartPointer<vtkActor>::New();
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();

    // Placeholder - would convert OCCT shape to VTK
    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    mapper->SetInputData(polyData);
    actor->SetMapper(mapper);

    // Default appearance
    actor->GetProperty()->SetColor(0.7, 0.7, 0.8);
    actor->GetProperty()->SetSpecular(0.3);

    m_renderer->AddActor(actor);
    m_featureActors[feature->id()] = actor;
    m_actorToFeature[actor] = feature->id();
}

void FeatureRenderer::updateActorForFeature(Model::IFeature* feature) {
    if (!feature) return;

    auto it = m_featureActors.find(feature->id());
    if (it == m_featureActors.end()) return;

    // TODO: Update VTK polydata from feature's TopoDS_Shape
    // For now, just update visibility
    it->second->SetVisibility(!feature->isSuppressed());
}

} // namespace TubeCAD::Viewer
