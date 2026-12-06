// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h
#pragma once

#include "ExtrudeDraftAndThinOps.h"
#include "ExtrudeUpToStl.h"
#include "SketchBasedFeature.h"
#include <gp_Vec.hxx>

namespace TubeCAD::Model {

/**
 * @brief Extrusion direction mode
 */
enum class ExtrudeDirection {
    Normal,      // Along sketch plane normal
    Symmetric,   // Single centered solid across both sides of sketch plane
    TwoSides,    // Single solid extending depth along +normal and depth2 along -normal
    Custom,      // Custom direction vector
    UpToStl,     // Extrude up to an STL scan surface minus weld offset gap
    UpToBody     // INS-SW-03 F01: Extrude up to target 3D solid body / tube surface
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
    void setDraftAngle(double angle) { if (m_draftAngle != angle) { m_draftAngle = angle; m_isDirty = true; } }
    double draftAngle() const { return m_draftAngle; }
    void setDraftOutward(bool outward) { if (m_draftOutward != outward) { m_draftOutward = outward; m_isDirty = true; } }
    bool draftOutward() const { return m_draftOutward; }

    // === Thin Feature Parameters (B2-04) ===
    void setThinFeatureSpec(const ThinFeatureSpec& spec) { if (m_thinSpec != spec) { m_thinSpec = spec; m_isDirty = true; } }
    const ThinFeatureSpec& thinFeatureSpec() const { return m_thinSpec; }

    // === Up-to-STL Parameters (M3-01) ===
    void setWeldOffsetGap(double gapMm) { if (m_weldOffsetGapMm != gapMm) { m_weldOffsetGapMm = gapMm; m_isDirty = true; } }
    double weldOffsetGap() const { return m_weldOffsetGapMm; }

    void setFlipDirection(bool flip) { if (m_flipDirection != flip) { m_flipDirection = flip; m_isDirty = true; } }
    bool flipDirection() const { return m_flipDirection; }

    void setStlTarget(const StlExtrudeTarget& target) { m_stlTarget = target; m_isDirty = true; }
    const StlExtrudeTarget& stlTarget() const { return m_stlTarget; }

    // === INS-SW-03 F01..F02: Selected Contours, From Offset, Merge Result & Up-to-Body ===
    void setSelectedProfileIndices(const std::vector<int>& indices) { if (m_selectedProfileIndices != indices) { m_selectedProfileIndices = indices; m_isDirty = true; } }
    const std::vector<int>& selectedProfileIndices() const { return m_selectedProfileIndices; }

    void setFromOffset(double offsetMm) { if (m_fromOffsetMm != offsetMm) { m_fromOffsetMm = offsetMm; m_isDirty = true; } }
    double fromOffset() const { return m_fromOffsetMm; }

    void setMergeResult(bool merge) { if (m_mergeResult != merge) { m_mergeResult = merge; m_isDirty = true; } }
    bool mergeResult() const { return m_mergeResult; }

    void setMergeTargetFeature(IFeature* target) { if (m_mergeTargetFeature != target) { m_mergeTargetFeature = target; m_isDirty = true; } }
    IFeature* mergeTargetFeature() const { return m_mergeTargetFeature; }

    void setUpToBodyShape(const TopoDS_Shape& bodyShape) { m_upToBodyShape = bodyShape; m_isDirty = true; }
    const TopoDS_Shape& upToBodyShape() const { return m_upToBodyShape; }

    // === SF-S3 Fairing Boss UpToBody Embed & OuterSkinUntouched Guard (GB-SF-07 / NEG-02) ===
    void setUpToBodyEmbed(double embedMm) { if (m_upToBodyEmbedMm != embedMm) { m_upToBodyEmbedMm = embedMm; m_isDirty = true; } }
    double upToBodyEmbed() const { return m_upToBodyEmbedMm; }

    void setEnforceOuterSkinUntouched(bool enforce) { if (m_enforceOuterSkinUntouched != enforce) { m_enforceOuterSkinUntouched = enforce; m_isDirty = true; } }
    bool enforceOuterSkinUntouched() const { return m_enforceOuterSkinUntouched; }

    std::vector<int> dependencies() const override;

    QString warningCode() const { return m_warningCode; }
    QString diagnosticCode() const { return m_diagnosticCode; }

private:
    double m_depth = 10.0;           // Primary extrusion depth
    double m_depth2 = 0.0;           // Second depth (for symmetric)
    ExtrudeDirection m_directionMode = ExtrudeDirection::Normal;
    gp_Vec m_customDirection;
    double m_draftAngle = 0.0;       // Draft angle in degrees
    bool m_draftOutward = false;     // False = taper inward, True = taper outward
    ThinFeatureSpec m_thinSpec{};    // B2-04 Thin Feature (One-Dir / Mid-Plane / Two-Dir)
    double m_weldOffsetGapMm = 0.0;  // Weld clearance offset for UpToStl / UpToBody
    double m_upToBodyEmbedMm = 0.0;  // Positive wall embed (+unitDir) for Fairing Boss UpToBody
    bool m_enforceOuterSkinUntouched = false;
    double m_fromOffsetMm = 0.0;     // Starting plane offset along normal
    bool m_flipDirection = false;    // Reverse direction along -normal
    bool m_mergeResult = false;      // True = Boolean Fuse into m_mergeTargetFeature
    IFeature* m_mergeTargetFeature = nullptr;
    TopoDS_Shape m_upToBodyShape;
    std::vector<int> m_selectedProfileIndices;
    StlExtrudeTarget m_stlTarget;    // Shared read-only snapshot of scan context for UpToStl
    QString m_warningCode;           // Non-fatal warning (e.g. WARN_STL_HOLE_INTERPOLATED)
    QString m_diagnosticCode;        // Machine-readable error code (e.g. ERR_BOSS_BREACHED_OUTER_SKIN)
};

} // namespace TubeCAD::Model
