// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h
#pragma once

#include "IViewerMode.h"
#include <memory>

namespace TubeCAD::Model {
class TubeFeature;
}

namespace TubeCAD::Viewer {

class ViewerWidget;
class TubeDrawingTool;

/**
 * @brief Mode for interactive 3D tube drawing (Workflow B)
 *
 * This mode preserves the existing tube drawing workflow:
 * - Click on mesh to place points
 * - Auto-arc insertion at bends
 * - Preview solid as you draw
 * - Enter to finish, Escape to cancel
 */
class TubeDrawingMode : public IViewerMode {
    Q_OBJECT

public:
    explicit TubeDrawingMode(ViewerWidget* viewer);
    ~TubeDrawingMode() override;

    QString name() const override { return "Tube Drawing"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Tube being drawn ===
    void setActiveTube(Model::TubeFeature* tube);
    Model::TubeFeature* activeTube() const { return m_activeTube; }

    // === Parameters ===
    void setOuterDiameter(double od);
    double outerDiameter() const { return m_outerDiameter; }
    void setDefaultBendRadius(double radius);
    double defaultBendRadius() const { return m_defaultBendRadius; }

signals:
    void tubeCompleted(Model::TubeFeature* tube);
    void tubeCancelled();
    void pointAdded(int index);
    void requestBendRadius(int pointIndex);

private:
    Model::TubeFeature* m_activeTube = nullptr;
    std::unique_ptr<TubeDrawingTool> m_tool;
    double m_outerDiameter = 50.8;    // 2"
    double m_defaultBendRadius = 76.2; // 3"
};

} // namespace TubeCAD::Viewer
