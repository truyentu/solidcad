// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core/ViewerWidget.h
#pragma once

#include <QWidget>
#include <QVTKOpenGLNativeWidget.h>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <memory>
#include <optional>
#include <gp_Pnt.hxx>

class vtkActor;
class vtkInteractorStyle;

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
}

namespace TubeCAD::Viewer {

class IViewerMode;
class SelectionManager;
class FeatureRenderer;

/**
 * @brief Main 3D viewer widget
 *
 * Wraps VTK rendering with Qt integration.
 * Supports multiple interaction modes.
 */
class ViewerWidget : public QVTKOpenGLNativeWidget {
    Q_OBJECT

public:
    explicit ViewerWidget(QWidget* parent = nullptr);
    ~ViewerWidget() override;

    // === Document ===
    void setDocument(Model::PartDocument* document);
    Model::PartDocument* document() const { return m_document; }

    // === Renderer Access ===
    vtkRenderer* renderer() const { return m_renderer; }
    vtkRenderWindow* renderWindow() const;

    // === Mode Management ===
    enum class ViewerModeType {
        Normal,         // Pan, zoom, rotate
        Sketch,         // 2D sketch editing
        TubeDrawing,    // 3D tube centerline drawing
        PointEdit       // Edit existing centerline points
    };

    void setMode(ViewerModeType mode);
    ViewerModeType currentMode() const { return m_currentModeType; }
    IViewerMode* currentModeObject() const { return m_currentMode; }

    // === Camera ===
    void resetCamera();
    void setViewFront();
    void setViewBack();
    void setViewLeft();
    void setViewRight();
    void setViewTop();
    void setViewBottom();
    void setViewIsometric();
    void fitAll();
    void fitSelected();

    // === Picking ===
    std::optional<gp_Pnt> pickPointOnMesh(int screenX, int screenY);
    int pickFeature(int screenX, int screenY);

    // === Display ===
    void setMeshVisible(bool visible);
    bool isMeshVisible() const { return m_meshVisible; }
    void setDatumVisible(bool visible);
    bool isDatumVisible() const { return m_datumVisible; }
    void setOriginVisible(bool visible);
    bool isOriginVisible() const { return m_originVisible; }
    void refresh();

    // === Selection ===
    SelectionManager* selectionManager() const { return m_selectionManager.get(); }

signals:
    void modeChanged(ViewerModeType mode);
    void pickCompleted(const gp_Pnt& point);
    void featurePicked(int featureId);
    void viewChanged();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupRenderer();
    void setupInteractor();
    void createModes();
    void updateDocumentDisplay();

    Model::PartDocument* m_document = nullptr;

    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkInteractorStyle> m_interactorStyle;

    std::unique_ptr<SelectionManager> m_selectionManager;
    std::unique_ptr<FeatureRenderer> m_featureRenderer;

    // Modes
    ViewerModeType m_currentModeType = ViewerModeType::Normal;
    IViewerMode* m_currentMode = nullptr;
    std::unique_ptr<IViewerMode> m_normalMode;
    std::unique_ptr<IViewerMode> m_sketchMode;
    std::unique_ptr<IViewerMode> m_tubeDrawingMode;
    std::unique_ptr<IViewerMode> m_pointEditMode;

    // Visibility flags
    bool m_meshVisible = true;
    bool m_datumVisible = true;
    bool m_originVisible = true;
};

} // namespace TubeCAD::Viewer
