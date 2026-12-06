/**
 * @file ReferencePlaneVisualizer.h
 * @brief VTK visualization for reference planes with SOLIDWORKS ultra-translucent fill, crisp border & active Sketch frame
 */

#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <QMap>
#include <QObject>

#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

namespace TubeCAD::Geometry {
class Plane;
}

namespace TubeCAD::Model {
class PartDocument;
struct ReferencePlane;
}

class ReferencePlaneVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit ReferencePlaneVisualizer(vtkRenderer* renderer, QObject* parent = nullptr);
    ~ReferencePlaneVisualizer() override;

    void setPartDocument(TubeCAD::Model::PartDocument* doc);
    void updateAll();
    void clearAll();

    void setVisible(bool visible);
    bool isVisible() const { return m_visible; }
    void setPlaneVisible(int planeId, bool visible);

    void enterSelectionMode();
    void exitSelectionMode();
    bool isInSelectionMode() const { return m_selectionMode; }

    void setHoveredPlane(int planeId);
    int hoveredPlaneId() const { return m_hoveredPlaneId; }

    void setSelectedPlane(int planeId);
    int selectedPlaneId() const { return m_selectedPlaneId; }
    void clearSelection();

    // Active 2D Sketch context retention (keeps active plane border + label visible & unpickable)
    void setSketchContextPlane(int planeId);
    void setSketchContextCustomPlane(const TubeCAD::Geometry::Plane& plane, const QString& label);
    void clearSketchContext();
    void showOnlyActiveSketchPlane(const TubeCAD::Geometry::Plane& sketchPlane, const QString& fallbackLabel);
    void restoreFromSketchContext(bool visibleIn3D);
    bool isSketchContextVisibleForPlane(int planeId) const;
    bool hasCustomSketchContextFrame() const noexcept { return m_sketchContextCustomBorder != nullptr; }

    int findPlaneByActor(vtkActor* actor) const;
    int findPlaneAtScreenPos(int screenX, int screenY, double dpr = 1.0) const;

    struct PlanePickHit {
        int planeId = 0;
        double rayDepth = 0.0;
        bool isBorderOrLabel = false;
    };
    PlanePickHit pickPlaneAtScreenPos(int screenX, int screenY, double dpr = 1.0) const;

    void setDraftPlanePreview(const TubeCAD::Geometry::Plane& plane, const QString& label);
    void clearDraftPlanePreview();

    void setPlaneSize(double size);
    double planeSize() const { return m_planeSize; }
    double effectivePlaneSize(const TubeCAD::Model::ReferencePlane& plane) const;
    void adaptPlaneSizeToSceneSpan(double maxBoundingSpanMm);
    void adaptPlaneSizeToWorldBounds(double minX, double minY, double minZ,
                                     double maxX, double maxY, double maxZ);
    void setPlaneOpacity(double opacity) { m_planeOpacity = opacity; updateAll(); }
    double planeOpacity() const { return m_planeOpacity; }

signals:
    void planeSelected(int planeId);
    void planeSelectionChanged(int planeId);

private:
    void applyPlaneStyle(int planeId);
    void updatePlaneVisibility(int planeId);
    void getPlaneColor(int planeId, double& r, double& g, double& b) const;
    void removeSketchCustomActorsFromRenderer();
    void removeDraftActorsFromRenderer();
    void removeAllActorsFromRenderer();
    void render();

    vtkWeakPointer<vtkRenderer> m_renderer;
    TubeCAD::Model::PartDocument* m_document = nullptr;

    QMap<int, vtkSmartPointer<vtkActor>> m_planeActors;
    QMap<int, vtkSmartPointer<vtkActor>> m_borderActors;
    QMap<int, vtkSmartPointer<vtkBillboardTextActor3D>> m_labelActors;
    QMap<int, bool> m_planeBaseVisible;

    vtkSmartPointer<vtkActor> m_draftPlaneActor;
    vtkSmartPointer<vtkActor> m_draftBorderActor;
    vtkSmartPointer<vtkActor> m_draftNormalActor;
    vtkSmartPointer<vtkBillboardTextActor3D> m_draftLabelActor;

    vtkSmartPointer<vtkActor> m_sketchContextCustomBorder;
    vtkSmartPointer<vtkBillboardTextActor3D> m_sketchContextCustomLabel;

    bool m_visible = true;
    bool m_selectionMode = false;
    int m_hoveredPlaneId = 0;
    int m_selectedPlaneId = 0;
    int m_sketchContextPlaneId = 0;

    double m_planeSize = 240.0;
    double m_planeOpacity = 0.07;    // SOLIDWORKS ultra-translucent glass tint (~7%)
    double m_hoverOpacity = 0.13;
    double m_selectedOpacity = 0.18;
};

#endif // TUBECAD_NEW_MODEL
