// libs/TubeCAD.Model/include/TubeCAD/Model/Features/RevolveFeature.h
#pragma once

#include "ExtrudeDraftAndThinOps.h"
#include "SketchBasedFeature.h"
#include <gp_Ax1.hxx>
#include <vector>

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

    void setAngle2(double angle2Degrees) { if (m_angle2 != angle2Degrees) { m_angle2 = angle2Degrees; m_isDirty = true; } }
    double angle2() const { return m_angle2; }

    void setThinFeatureSpec(const ThinFeatureSpec& spec) { if (m_thinSpec != spec) { m_thinSpec = spec; m_isDirty = true; } }
    const ThinFeatureSpec& thinFeatureSpec() const { return m_thinSpec; }

    void setMergeResult(bool merge) { if (m_mergeResult != merge) { m_mergeResult = merge; m_isDirty = true; } }
    bool mergeResult() const { return m_mergeResult; }

    void setMergeTargetFeature(IFeature* target) { if (m_mergeTargetFeature != target) { m_mergeTargetFeature = target; m_isDirty = true; } }
    IFeature* mergeTargetFeature() const { return m_mergeTargetFeature; }

    std::vector<int> dependencies() const override;

    /**
     * @brief Set revolution axis
     * @param px, py, pz Point on axis
     * @param dx, dy, dz Axis direction
     */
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

    static bool resolveSketchLineAxis(const Sketch& sketch, int sketchLineId, gp_Ax1& outAxis);
    static bool resolveAutoCenterlineAxis(const Sketch& sketch, gp_Ax1& outAxis);

private:
    double m_angle = 360.0;  // Full revolution by default
    double m_angle2 = 0.0;   // Optional Direction 2 angle (degrees)
    gp_Ax1 m_axis;
    bool m_useSketchXAxis = true;
    bool m_useSketchYAxis = false;
    bool m_useAutoCenterline = false;
    int m_axisSketchLineId = -1;
    bool m_midPlane = false;
    bool m_reverseDirection = false;
    ThinFeatureSpec m_thinSpec{};
    bool m_mergeResult = false;
    IFeature* m_mergeTargetFeature = nullptr;
    std::vector<int> m_selectedProfileIndices;
};

} // namespace TubeCAD::Model
