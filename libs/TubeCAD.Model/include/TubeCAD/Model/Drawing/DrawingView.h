// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/DrawingView.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Plane.h>

namespace TubeCAD::Model {

class IDocument;

/**
 * @brief Types of drawing views
 */
enum class ViewType {
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom,
    Isometric,
    Section,    // Cross-section view
    Detail      // Detailed view of a region
};

/**
 * @brief A 2D view in a drawing
 */
class DrawingView {
public:
    DrawingView(IDocument* source, ViewType type);

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    ViewType viewType() const { return m_viewType; }
    IDocument* sourceDocument() const { return m_source; }

    // Position on sheet (mm from bottom-left)
    double positionX() const { return m_posX; }
    double positionY() const { return m_posY; }
    void setPosition(double x, double y);

    // View scale (relative to sheet scale)
    double scale() const { return m_scale; }
    void setScale(double scale);

    // View rotation (degrees)
    double rotation() const { return m_rotation; }
    void setRotation(double degrees);

    // Show hidden lines
    bool showHiddenLines() const { return m_showHiddenLines; }
    void setShowHiddenLines(bool show);

    // Rebuild the view geometry
    void rebuild();

    // Section view settings
    Geometry::Plane sectionPlane() const { return m_sectionPlane; }
    void setSectionPlane(const Geometry::Plane& plane);

    // Detail view settings
    double detailCenterX() const { return m_detailCenterX; }
    double detailCenterY() const { return m_detailCenterY; }
    double detailRadius() const { return m_detailRadius; }
    void setDetailRegion(double cx, double cy, double radius);

private:
    int m_id = 0;
    QString m_name;
    ViewType m_viewType;
    IDocument* m_source;

    double m_posX = 0.0;
    double m_posY = 0.0;
    double m_scale = 1.0;
    double m_rotation = 0.0;
    bool m_showHiddenLines = true;

    Geometry::Plane m_sectionPlane;

    // Detail view
    double m_detailCenterX = 0.0;
    double m_detailCenterY = 0.0;
    double m_detailRadius = 50.0;
};

} // namespace TubeCAD::Model
