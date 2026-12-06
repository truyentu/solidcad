// libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutRevolveFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <gp_Ax1.hxx>
#include <vector>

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

    void setTargetBody(IFeature* body);
    IFeature* targetBody() const { return m_targetBody; }

    void setAngle(double angleDegrees);
    double angle() const { return m_angle; }

    void setAxis(double px, double py, double pz,
                 double dx, double dy, double dz);

    void useSketchXAxis();
    void useSketchYAxis();
    void useAutoCenterline();
    void useSketchLineAxis(int sketchLineId);

    gp_Ax1 axis() const { return m_axis; }
    bool usesSketchXAxis() const { return m_useSketchXAxis; }
    bool usesSketchYAxis() const { return m_useSketchYAxis; }
    bool usesAutoCenterline() const { return m_useAutoCenterline; }
    bool usesSketchLineAxis() const { return m_axisSketchLineId >= 0; }
    int axisSketchLineId() const { return m_axisSketchLineId; }

    void setMidPlane(bool midPlane);
    bool isMidPlane() const { return m_midPlane; }

    void setReverseDirection(bool reverse);
    bool isReverseDirection() const { return m_reverseDirection; }

    void setSelectedProfileIndices(const std::vector<int>& indices);
    const std::vector<int>& selectedProfileIndices() const { return m_selectedProfileIndices; }

private:
    IFeature* m_targetBody = nullptr;
    double m_angle = 360.0;  // Full revolution by default
    gp_Ax1 m_axis;
    bool m_useSketchXAxis = true;
    bool m_useSketchYAxis = false;
    bool m_useAutoCenterline = false;
    int m_axisSketchLineId = -1;
    bool m_midPlane = false;
    bool m_reverseDirection = false;
    std::vector<int> m_selectedProfileIndices;
};

} // namespace TubeCAD::Model
