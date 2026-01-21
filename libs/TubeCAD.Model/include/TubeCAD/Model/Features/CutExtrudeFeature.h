// libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutExtrudeFeature.h
#pragma once

#include "SketchBasedFeature.h"
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

/**
 * @brief Feature that cuts material using an extruded sketch profile
 *
 * Similar to ExtrudeFeature but performs a boolean cut operation
 * instead of adding material.
 */
class CutExtrudeFeature : public SketchBasedFeature {
public:
    CutExtrudeFeature(int id);
    ~CutExtrudeFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "CutExtrudeFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;

    // === Cut Parameters ===

    /**
     * @brief Set the target body to cut from
     */
    void setTargetBody(IFeature* body);
    IFeature* targetBody() const { return m_targetBody; }

    /**
     * @brief Set cut depth (mm)
     * Use negative value or "Through All" mode for through cuts
     */
    void setDepth(double depth);
    double depth() const { return m_depth; }

    /**
     * @brief Enable "Through All" mode - cut through entire body
     */
    void setThroughAll(bool throughAll);
    bool isThroughAll() const { return m_throughAll; }

    /**
     * @brief Flip cut direction
     */
    void setFlipDirection(bool flip);
    bool isFlipDirection() const { return m_flipDirection; }

private:
    IFeature* m_targetBody = nullptr;
    double m_depth = 10.0;
    bool m_throughAll = false;
    bool m_flipDirection = false;
};

} // namespace TubeCAD::Model
