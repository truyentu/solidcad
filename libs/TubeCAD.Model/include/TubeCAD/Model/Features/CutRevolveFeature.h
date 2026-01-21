// libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutRevolveFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <gp_Ax1.hxx>

namespace TubeCAD::Model {

/**
 * @brief Feature that cuts material using a revolved sketch profile
 *
 * Similar to RevolveFeature but performs a boolean cut operation
 * instead of adding material.
 */
class CutRevolveFeature : public SketchBasedFeature {
public:
    CutRevolveFeature(int id);
    ~CutRevolveFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "CutRevolveFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;

    // === Cut Revolve Parameters ===

    /**
     * @brief Set the target body to cut from
     */
    void setTargetBody(IFeature* body);
    IFeature* targetBody() const { return m_targetBody; }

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
    IFeature* m_targetBody = nullptr;
    double m_angle = 360.0;  // Full revolution by default
    gp_Ax1 m_axis;
    bool m_useSketchXAxis = true;
    bool m_useSketchYAxis = false;
};

} // namespace TubeCAD::Model
