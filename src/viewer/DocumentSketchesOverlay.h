/**
 * @file DocumentSketchesOverlay.h
 * @brief Layer-3 VTK wireframe overlay for committed/inactive 2D Sketches in 3D space
 */

#pragma once

#include <QMap>
#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

class vtkActor;
class vtkPolyDataMapper;
class vtkRenderer;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class DocumentSketchesOverlay : public QObject
{
    Q_OBJECT

public:
    enum class VisibilityMode {
        Auto = 0,
        ForceVisible = 1,
        ForceHidden = 2
    };

    explicit DocumentSketchesOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~DocumentSketchesOverlay() override;

    void setPartDocument(TubeCAD::Model::PartDocument* document);
    TubeCAD::Model::PartDocument* partDocument() const noexcept { return m_document; }

    void setEditingSketchId(int sketchId);
    int editingSketchId() const noexcept { return m_editingSketchId; }

    void setVisible(bool visible);
    bool isVisible() const noexcept { return m_visible; }

    void setSketchVisibilityOverride(int sketchId, bool visible);
    void clearSketchVisibilityOverride(int sketchId);
    void clearAllOverrides();
    VisibilityMode sketchVisibilityMode(int sketchId) const;

    bool isSketchVisible(int sketchId) const;
    bool isSketchRenderedInViewport(int sketchId) const;
    int renderedSketchCount() const;

    void setSelectedSketch(int sketchId);
    int selectedSketchId() const noexcept { return m_selectedSketchId; }

    void setHoveredSketch(int sketchId);
    int hoveredSketchId() const noexcept { return m_hoveredSketchId; }

    void updateAll();
    void clearAll();

    int findSketchAtScreenPos(int screenX, int screenY, double tolerancePx = 10.0) const;

    static bool isSketchConsumedByActiveFeature(const TubeCAD::Model::PartDocument& document,
                                                const TubeCAD::Model::Sketch* sketch);

private:
    struct SketchActorPair {
        vtkSmartPointer<vtkPolyDataMapper> solidMapper;
        vtkSmartPointer<vtkActor> solidActor;
        vtkSmartPointer<vtkPolyDataMapper> constructionMapper;
        vtkSmartPointer<vtkActor> constructionActor;
        bool hasSolidGeometry = false;
        bool hasConstructionGeometry = false;
    };

    void rebuildSketchActors(const TubeCAD::Model::Sketch& sketch, SketchActorPair& pair);
    void applySketchStyle(int sketchId, SketchActorPair& pair, bool darkBg);
    void removePairFromRenderer(SketchActorPair& pair);
    bool isDarkBackground() const;
    void renderIfReady();

    vtkWeakPointer<vtkRenderer> m_renderer;
    TubeCAD::Model::PartDocument* m_document = nullptr;

    QMap<int, SketchActorPair> m_actorsBySketchId;
    QMap<int, VisibilityMode> m_visibilityOverrides;

    bool m_visible = true;
    int m_editingSketchId = -1;
    int m_selectedSketchId = -1;
    int m_hoveredSketchId = -1;
};
