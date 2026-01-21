// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Renderers/FeatureRenderer.h
#pragma once

#include <vtkSmartPointer.h>
#include <map>
#include <memory>

class vtkRenderer;
class vtkActor;

namespace TubeCAD::Model {
class PartDocument;
class IFeature;
}

namespace TubeCAD::Viewer {

/**
 * @brief Renders features from PartDocument to VTK
 */
class FeatureRenderer {
public:
    explicit FeatureRenderer(vtkRenderer* renderer);
    ~FeatureRenderer();

    void setDocument(Model::PartDocument* document);
    void updateAll();
    void updateFeature(int featureId);
    void removeFeature(int featureId);
    void clear();

    vtkActor* actorForFeature(int featureId) const;
    int featureForActor(vtkActor* actor) const;

private:
    void createActorForFeature(Model::IFeature* feature);
    void updateActorForFeature(Model::IFeature* feature);

    vtkRenderer* m_renderer;
    Model::PartDocument* m_document = nullptr;

    std::map<int, vtkSmartPointer<vtkActor>> m_featureActors;
    std::map<vtkActor*, int> m_actorToFeature;
};

} // namespace TubeCAD::Viewer
