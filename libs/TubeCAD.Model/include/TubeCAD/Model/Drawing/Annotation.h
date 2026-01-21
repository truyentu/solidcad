// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/Annotation.h
#pragma once

#include <QString>

namespace TubeCAD::Model {

/**
 * @brief Types of annotations
 */
enum class AnnotationType {
    Dimension,      // Linear, radial, angular dimensions
    Note,           // Text note
    Leader,         // Leader with text
    BalloonNote,    // Numbered balloon for BOM reference
    CenterMark,     // Center mark for holes
    Weld,           // Weld symbol
    SurfaceFinish   // Surface finish symbol
};

/**
 * @brief Base class for annotations
 */
class Annotation {
public:
    virtual ~Annotation() = default;

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    virtual AnnotationType type() const = 0;
    virtual QString typeName() const = 0;

    // Position on sheet
    double x() const { return m_x; }
    double y() const { return m_y; }
    void setPosition(double x, double y) { m_x = x; m_y = y; }

protected:
    int m_id = 0;
    double m_x = 0.0;
    double m_y = 0.0;
};

/**
 * @brief Dimension annotation
 */
class DimensionAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Dimension; }
    QString typeName() const override { return "Dimension"; }

    enum class DimensionType { Linear, Radial, Angular, Diameter };

    DimensionType dimensionType() const { return m_dimType; }
    void setDimensionType(DimensionType type) { m_dimType = type; }

    double value() const { return m_value; }
    void setValue(double v) { m_value = v; }

    QString text() const { return m_text; }
    void setText(const QString& t) { m_text = t; }

    // Dimension line endpoints
    double startX() const { return m_startX; }
    double startY() const { return m_startY; }
    double endX() const { return m_endX; }
    double endY() const { return m_endY; }
    void setExtents(double sx, double sy, double ex, double ey) {
        m_startX = sx; m_startY = sy;
        m_endX = ex; m_endY = ey;
    }

private:
    DimensionType m_dimType = DimensionType::Linear;
    double m_value = 0.0;
    QString m_text;
    double m_startX = 0.0;
    double m_startY = 0.0;
    double m_endX = 0.0;
    double m_endY = 0.0;
};

/**
 * @brief Text note annotation
 */
class NoteAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Note; }
    QString typeName() const override { return "Note"; }

    QString text() const { return m_text; }
    void setText(const QString& t) { m_text = t; }

    double fontSize() const { return m_fontSize; }
    void setFontSize(double size) { m_fontSize = size; }

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString& family) { m_fontFamily = family; }

private:
    QString m_text;
    double m_fontSize = 3.5;  // mm
    QString m_fontFamily = "Arial";
};

/**
 * @brief Leader annotation with text
 */
class LeaderAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Leader; }
    QString typeName() const override { return "Leader"; }

    QString text() const { return m_text; }
    void setText(const QString& t) { m_text = t; }

    // Leader line end point (attached to geometry)
    double leaderX() const { return m_leaderX; }
    double leaderY() const { return m_leaderY; }
    void setLeaderEnd(double x, double y) { m_leaderX = x; m_leaderY = y; }

private:
    QString m_text;
    double m_leaderX = 0.0;
    double m_leaderY = 0.0;
};

/**
 * @brief Balloon note for BOM reference
 */
class BalloonAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::BalloonNote; }
    QString typeName() const override { return "Balloon"; }

    int itemNumber() const { return m_itemNumber; }
    void setItemNumber(int n) { m_itemNumber = n; }

    // Leader line end point (attached to geometry)
    double leaderX() const { return m_leaderX; }
    double leaderY() const { return m_leaderY; }
    void setLeaderEnd(double x, double y) { m_leaderX = x; m_leaderY = y; }

    double balloonRadius() const { return m_balloonRadius; }
    void setBalloonRadius(double r) { m_balloonRadius = r; }

private:
    int m_itemNumber = 1;
    double m_leaderX = 0.0;
    double m_leaderY = 0.0;
    double m_balloonRadius = 5.0;  // mm
};

/**
 * @brief Center mark annotation for holes/cylinders
 */
class CenterMarkAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::CenterMark; }
    QString typeName() const override { return "Center Mark"; }

    double size() const { return m_size; }
    void setSize(double s) { m_size = s; }

private:
    double m_size = 5.0;  // mm
};

} // namespace TubeCAD::Model
