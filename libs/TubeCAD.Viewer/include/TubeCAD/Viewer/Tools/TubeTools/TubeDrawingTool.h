// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h
#pragma once

#include "../ITool.h"
#include <gp_Pnt.hxx>
#include <memory>
#include <vector>

namespace TubeCAD::Viewer {

class ViewerWidget;

/**
 * @brief Tool for interactive tube centerline drawing
 *
 * This implements Workflow B - the existing 3D tube drawing workflow.
 *
 * Usage:
 * 1. First click: Place anchor point on mesh
 * 2. Subsequent clicks: Add FIXED points
 * 3. Mouse move: Preview flexible point position
 * 4. Enter/Double-click: Finish centerline
 * 5. Escape: Cancel
 */
class TubeDrawingTool : public ITool {
    Q_OBJECT

public:
    explicit TubeDrawingTool(ViewerWidget* viewer, QObject* parent = nullptr);
    ~TubeDrawingTool() override;

    QString name() const override { return "Tube Drawing"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Tube Parameters ===
    void setOuterDiameter(double od) { m_outerDiameter = od; }
    double outerDiameter() const { return m_outerDiameter; }
    void setDefaultBendRadius(double radius) { m_defaultBendRadius = radius; }
    double defaultBendRadius() const { return m_defaultBendRadius; }
    void setAutoArcEnabled(bool enabled) { m_autoArcEnabled = enabled; }
    bool isAutoArcEnabled() const { return m_autoArcEnabled; }

    // === State ===
    const std::vector<gp_Pnt>& points() const { return m_points; }
    bool hasAnchor() const { return !m_points.empty(); }
    void clear();

signals:
    void anchorPlaced(const gp_Pnt& position);
    void pointAdded(int index, const gp_Pnt& position);
    void pointMoved(int index, const gp_Pnt& position);
    void centerlineCompleted();
    void bendRadiusRequired(int pointIndex, double angle);

private:
    ViewerWidget* m_viewer;
    std::vector<gp_Pnt> m_points;
    gp_Pnt m_previewPoint;
    bool m_hasPreview = false;

    double m_outerDiameter = 50.8;
    double m_defaultBendRadius = 76.2;
    bool m_autoArcEnabled = true;
};

} // namespace TubeCAD::Viewer
