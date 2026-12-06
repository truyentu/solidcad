// libs/TubeCAD.Model/include/TubeCAD/Model/Features/RibFeature.h
// Layer 2 pure OCCT Rib / Stiffener Web feature supporting SketchLine + SketchArc + Draft + Fast Preview (B2-05c).
#pragma once

#include "SketchBasedFeature.h"

#include <QString>
#include <TopoDS_Shape.hxx>

#include <utility>
#include <vector>

namespace TubeCAD::Model {

enum class RibThicknessSide {
    BothSides = 0,
    FirstSide = 1,
    SecondSide = 2
};

enum class RibExtrudeDir {
    ParallelToSketch = 0,
    NormalToSketch = 1
};

class RibFeature : public SketchBasedFeature {
public:
    explicit RibFeature(int id);
    ~RibFeature() override;

    QString typeName() const override { return QStringLiteral("RibFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;

    // Fast web-only preview solid(s) without heavy Boolean Fuse / UnifySameDomain
    TopoDS_Shape buildPreviewWebShape() const;

    void setTargetBody(IFeature* body) { if (m_targetBody != body) { m_targetBody = body; m_isDirty = true; } }
    IFeature* targetBody() const { return m_targetBody; }

    void setThicknessMm(double thicknessMm) { if (m_thicknessMm != thicknessMm) { m_thicknessMm = thicknessMm; m_isDirty = true; } }
    double thicknessMm() const { return m_thicknessMm; }

    void setThicknessSide(RibThicknessSide side) { if (m_thicknessSide != side) { m_thicknessSide = side; m_isDirty = true; } }
    RibThicknessSide thicknessSide() const { return m_thicknessSide; }

    void setExtrudeDir(RibExtrudeDir dir) { if (m_extrudeDir != dir) { m_extrudeDir = dir; m_isDirty = true; } }
    RibExtrudeDir extrudeDir() const { return m_extrudeDir; }

    void setFlipMaterialSide(bool flip) { if (m_flipMaterialSide != flip) { m_flipMaterialSide = flip; m_isDirty = true; } }
    bool isFlipMaterialSide() const { return m_flipMaterialSide; }

    void setDraftAngleDeg(double deg) { if (m_draftAngleDeg != deg) { m_draftAngleDeg = deg; m_isDirty = true; } }
    double draftAngleDeg() const { return m_draftAngleDeg; }

private:
    bool buildWebPrisms(
        const TopoDS_Shape& baseCopy,
        std::vector<std::pair<int, TopoDS_Shape>>& outPrisms) const;

    IFeature* m_targetBody = nullptr;
    double m_thicknessMm = 6.0;
    RibThicknessSide m_thicknessSide = RibThicknessSide::BothSides;
    RibExtrudeDir m_extrudeDir = RibExtrudeDir::ParallelToSketch;
    bool m_flipMaterialSide = false;
    double m_draftAngleDeg = 0.0;
};

} // namespace TubeCAD::Model
