// libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutExtrudeFeature.h
#pragma once

#include "ExtrudeFeature.h"
#include "SketchBasedFeature.h"
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief End condition for extruded cuts (B2-01).
 *
 * Blind          : Cut finite depth (Normal, Symmetric, or TwoSides) from fromOffsetMm.
 * ThroughAll     : Cut strictly 1-direction along cut arrow (unitDir) through entire body.
 * ThroughAllBoth : Cut 2-directions (-span .. +2*span) through entire body.
 */
enum class CutEndCondition {
    Blind = 0,
    ThroughAll = 1,
    ThroughAllBoth = 2
};

/**
 * @brief Feature that cuts material using an extruded sketch profile (B2-01 upgraded).
 */
class CutExtrudeFeature : public SketchBasedFeature {
public:
    explicit CutExtrudeFeature(int id);
    ~CutExtrudeFeature() override;

    // === IParametricObject ===
    QString typeName() const override { return "CutExtrudeFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;

    // === Cut Parameters ===
    void setTargetBody(IFeature* body);
    IFeature* targetBody() const { return m_targetBody; }

    void setDepth(double depth);
    double depth() const { return m_depth; }

    void setDepth2(double depth2);
    double depth2() const { return m_depth2; }

    void setDirectionMode(ExtrudeDirection mode);
    ExtrudeDirection directionMode() const { return m_directionMode; }

    void setEndCondition(CutEndCondition cond);
    CutEndCondition endCondition() const { return m_endCondition; }

    /**
     * @brief Legacy boolean convenience API (backward-compatible with .tcproj v2 & legacy tests).
     * true -> ThroughAllBoth; false -> Blind.
     */
    void setThroughAll(bool throughAll);
    bool isThroughAll() const
    {
        return m_endCondition == CutEndCondition::ThroughAll ||
               m_endCondition == CutEndCondition::ThroughAllBoth;
    }

    void setFlipDirection(bool flip);
    bool isFlipDirection() const { return m_flipDirection; }

    void setFromOffset(double offsetMm);
    double fromOffset() const { return m_fromOffsetMm; }

    void setSelectedProfileIndices(const std::vector<int>& indices);
    const std::vector<int>& selectedProfileIndices() const { return m_selectedProfileIndices; }

    void setFlipSideToCut(bool flipSide);
    bool isFlipSideToCut() const { return m_flipSideToCut; }

    /**
     * @brief Builds the exact 3D cutter solid/compound used by recompute() (guarantees Preview == Commit).
     */
    TopoDS_Shape buildCutterShape(QString* errorOut = nullptr) const;

private:
    IFeature* m_targetBody = nullptr;
    double m_depth = 10.0;
    double m_depth2 = 0.0;
    ExtrudeDirection m_directionMode = ExtrudeDirection::Normal;
    CutEndCondition m_endCondition = CutEndCondition::Blind;
    bool m_flipDirection = false;
    double m_fromOffsetMm = 0.0;
    std::vector<int> m_selectedProfileIndices;
    bool m_flipSideToCut = false;
};

} // namespace TubeCAD::Model
