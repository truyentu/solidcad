// libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube/TubeFeature.h
#pragma once

#include "../IFeature.h"
#include <QString>
#include <memory>
#include <TopoDS_Shape.hxx>

// Forward declaration for existing TubeCenterline
class TubeCenterline;

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Tube workflow state (from existing TubeState)
 */
enum class TubeState {
    DRAWING,    // Actively being drawn
    FINISHED,   // Centerline complete
    BUILT,      // Solid generated
    TRIMMED     // Intersections cut
};

/**
 * @brief Feature that creates a tube solid
 *
 * Supports two creation modes:
 * - FromSketch: 2D profile + path (Workflow A)
 * - FromCenterline: Interactive 3D drawing (Workflow B)
 */
class TubeFeature : public IFeature {
public:
    enum class CreationMode {
        FromSketch,      // Workflow A
        FromCenterline   // Workflow B (existing)
    };

    TubeFeature(int id);
    ~TubeFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "TubeFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_solidShape; }
    bool hasShape() const override { return !m_solidShape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Tube Parameters ===
    double outerDiameter() const { return m_outerDiameter; }
    void setOuterDiameter(double od);

    double wallThickness() const { return m_wallThickness; }
    void setWallThickness(double wt);

    double bendRadius() const { return m_bendRadius; }
    void setBendRadius(double br);

    // === Creation Mode ===
    CreationMode creationMode() const { return m_creationMode; }

    // Mode A: From Sketch
    void setProfileSketch(Sketch* profile);
    void setPathSketch(Sketch* path);
    Sketch* profileSketch() const { return m_profileSketch; }
    Sketch* pathSketch() const { return m_pathSketch; }

    // Mode B: From Centerline (3D interactive - EXISTING WORKFLOW)
    void setCenterline(TubeCenterline* centerline);
    TubeCenterline* centerline() const { return m_centerline; }

    // === Tube State ===
    TubeState state() const { return m_state; }
    void setState(TubeState state);

    // === Trimmed Shape (for intersections) ===
    const TopoDS_Shape& trimmedShape() const { return m_trimmedShape; }
    void setTrimmedShape(const TopoDS_Shape& shape);
    bool hasTrimmedShape() const { return !m_trimmedShape.IsNull(); }

    // === Part Number (for BOM) ===
    QString partNumber() const { return m_partNumber; }
    void setPartNumber(const QString& pn) { m_partNumber = pn; }

private:
    bool executeFromSketch();
    bool executeFromCenterline();

    int m_id;
    QString m_name;
    QString m_partNumber;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    CreationMode m_creationMode = CreationMode::FromCenterline;

    // Mode A
    Sketch* m_profileSketch = nullptr;
    Sketch* m_pathSketch = nullptr;

    // Mode B
    TubeCenterline* m_centerline = nullptr;

    // Parameters
    double m_outerDiameter = 50.8;  // 2" default
    double m_wallThickness = 3.0;
    double m_bendRadius = 76.2;     // 3" default

    // State
    TubeState m_state = TubeState::DRAWING;

    // Output
    TopoDS_Shape m_solidShape;
    TopoDS_Shape m_trimmedShape;
};

} // namespace TubeCAD::Model
