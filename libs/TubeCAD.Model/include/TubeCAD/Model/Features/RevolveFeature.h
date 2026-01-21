// libs/TubeCAD.Model/include/TubeCAD/Model/Features/RevolveFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <gp_Ax1.hxx>

namespace TubeCAD::Model {

/**
 * @brief Feature that revolves a sketch profile around an axis
 *
 * Uses BRepPrimAPI_MakeRevol to create the revolution.
 */
class RevolveFeature : public SketchBasedFeature {
public:
    RevolveFeature(int id);
    ~RevolveFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "RevolveFeature"; }
    bool recompute() override;

    // === Revolve Parameters ===

    /**
     * @brief Set revolution angle in degrees (0-360)
     */
    void setAngle(double angleDegrees);
    double angle() const { return m_angle; }

    /**
     * @brief Set revolution axis
     * @param px, py, pz Point on axis
     * @param dx, dy, dz Axis direction
     */
    void setAxis(double px, double py, double pz,
                 double dx, double dy, double dz);

    /**
     * @brief Use sketch X-axis as revolution axis
     */
    void useSketchXAxis();

    /**
     * @brief Use sketch Y-axis as revolution axis
     */
    void useSketchYAxis();

    /**
     * @brief Get the revolution axis
     */
    gp_Ax1 axis() const { return m_axis; }

private:
    double m_angle = 360.0;  // Full revolution by default
    gp_Ax1 m_axis;
    bool m_useSketchXAxis = true;
    bool m_useSketchYAxis = false;
};

} // namespace TubeCAD::Model
