// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <gp_Vec.hxx>

namespace TubeCAD::Model {

/**
 * @brief Extrusion direction mode
 */
enum class ExtrudeDirection {
    Normal,      // Along sketch plane normal
    Symmetric,   // Both directions from sketch plane
    Custom       // Custom direction vector
};

/**
 * @brief Feature that extrudes a sketch profile into a solid
 *
 * Uses BRepPrimAPI_MakePrism to create the extrusion.
 */
class ExtrudeFeature : public SketchBasedFeature {
public:
    ExtrudeFeature(int id);
    ~ExtrudeFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "ExtrudeFeature"; }
    bool recompute() override;

    // === Extrude Parameters ===

    /**
     * @brief Set extrusion depth (mm)
     */
    void setDepth(double depth);
    double depth() const { return m_depth; }

    /**
     * @brief Set second depth for symmetric extrusion (mm)
     */
    void setDepth2(double depth);
    double depth2() const { return m_depth2; }

    /**
     * @brief Set extrusion direction mode
     */
    void setDirectionMode(ExtrudeDirection mode);
    ExtrudeDirection directionMode() const { return m_directionMode; }

    /**
     * @brief Set custom direction vector (for Custom mode)
     */
    void setCustomDirection(double x, double y, double z);
    gp_Vec customDirection() const { return m_customDirection; }

    /**
     * @brief Enable/disable draft angle
     */
    void setDraftAngle(double angle);
    double draftAngle() const { return m_draftAngle; }

private:
    double m_depth = 10.0;           // Primary extrusion depth
    double m_depth2 = 0.0;           // Second depth (for symmetric)
    ExtrudeDirection m_directionMode = ExtrudeDirection::Normal;
    gp_Vec m_customDirection;
    double m_draftAngle = 0.0;       // Draft angle in degrees
};

} // namespace TubeCAD::Model
