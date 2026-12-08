// libs/TubeCAD.Model/src/Parametric/FeatureDefsSurface.cpp
// Layer 2 canonical IFeatureDefinition implementations for Native Path A Surface features.
// Registered via FeatureRegistry::registerSurfaceDefinition so FeatureRegistry::allDefinitions().size() == 17 remains invariant.
#include "FeatureDefsInternal.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model::detail {

namespace {

class SubDSurfaceFeatureDef final : public FeatureDefBase {
public:
    SubDSurfaceFeatureDef()
    {
        m_specs = {
            {QStringLiteral("thickenEnabled"), QStringLiteral("Thicken"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("thicknessMm"), QStringLiteral("Thickness"), ParamKind::LengthMm,
             ParamValue::fromLength(2.5), 0.1, 50.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("thickenInward"), QStringLiteral("Inward"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("rimProfile"), QStringLiteral("Rim Profile"), ParamKind::Integer,
             ParamValue::fromInt(0), 0, 2, 1, {}, 0, 0, 0, true},
            {QStringLiteral("moldClearanceOffsetMm"), QStringLiteral("Mold Offset"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), -20.0, 20.0, 0.1, {}, 0, 0, 0, true},
            {QStringLiteral("keepOpenShell"), QStringLiteral("Keep Open Shell"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("enableBfrG1Refinement"), QStringLiteral("Bfr G1 Refine"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("draftCheckEnabled"), QStringLiteral("Draft Check"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("minDraftDeg"), QStringLiteral("Min Draft"), ParamKind::AngleDeg,
             ParamValue::fromAngle(2.0), 0.0, 45.0, 0.5, {}, 0, 0, 0, true}
        };
    }

    QString typeId() const override { return QStringLiteral("surface.subd"); }
    QString modelTypeName() const override { return QStringLiteral("SubDSurfaceFeature"); }
    QString displayName() const override { return QStringLiteral("Sub-D Surface"); }
    QString iconName() const override { return QStringLiteral("surface_subd"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SubDSurfaceFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext&) const override
    {
        const double t = bag.lengthOr(QStringLiteral("thicknessMm"), 2.5);
        if (!std::isfinite(t) || t <= 1e-4) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_THICKNESS"), QStringLiteral("thicknessMm must be > 0."));
        }
        const double moldOff = bag.lengthOr(QStringLiteral("moldClearanceOffsetMm"), 0.0);
        if (!std::isfinite(moldOff)) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_MOLD_OFFSET"), QStringLiteral("moldClearanceOffsetMm must be finite."));
        }
        const double minDraft = bag.angleOr(QStringLiteral("minDraftDeg"), 2.0);
        if (!std::isfinite(minDraft) || minDraft < 0.0) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_DRAFT"), QStringLiteral("minDraftDeg must be >= 0."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext&) const override
    {
        auto* subd = dynamic_cast<SubDSurfaceFeature*>(&feat);
        if (!subd) return false;
        subd->setThickenEnabled(bag.boolOr(QStringLiteral("thickenEnabled"), subd->thickenEnabled()));
        auto th = subd->thickenOptions();
        th.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), th.thicknessMm);
        th.inward = bag.boolOr(QStringLiteral("thickenInward"), th.inward);
        th.rimProfile = static_cast<SubDCore::RimProfile>(std::clamp(bag.intOr(QStringLiteral("rimProfile"), static_cast<int>(th.rimProfile)), 0, 2));
        th.moldClearanceOffsetMm = bag.lengthOr(QStringLiteral("moldClearanceOffsetMm"), th.moldClearanceOffsetMm);
        subd->setThickenOptions(th);
        subd->setKeepOpenShell(bag.boolOr(QStringLiteral("keepOpenShell"), subd->keepOpenShell()));
        auto conv = subd->convertOptions();
        conv.enableBfrG1Refinement = bag.boolOr(QStringLiteral("enableBfrG1Refinement"), conv.enableBfrG1Refinement);
        subd->setConvertOptions(conv);
        auto dc = subd->draftCheckConfig();
        dc.enabled = bag.boolOr(QStringLiteral("draftCheckEnabled"), dc.enabled);
        dc.minDraftDeg = bag.angleOr(QStringLiteral("minDraftDeg"), dc.minDraftDeg);
        subd->setDraftCheckConfig(dc);
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* subd = dynamic_cast<const SubDSurfaceFeature*>(&feat);
        if (!subd) return b;
        b.setBool(QStringLiteral("thickenEnabled"), subd->thickenEnabled());
        b.setLength(QStringLiteral("thicknessMm"), subd->thickenOptions().thicknessMm);
        b.setBool(QStringLiteral("thickenInward"), subd->thickenOptions().inward);
        b.setInt(QStringLiteral("rimProfile"), static_cast<int>(subd->thickenOptions().rimProfile));
        b.setLength(QStringLiteral("moldClearanceOffsetMm"), subd->thickenOptions().moldClearanceOffsetMm);
        b.setBool(QStringLiteral("keepOpenShell"), subd->keepOpenShell());
        b.setBool(QStringLiteral("enableBfrG1Refinement"), subd->convertOptions().enableBfrG1Refinement);
        b.setBool(QStringLiteral("draftCheckEnabled"), subd->draftCheckConfig().enabled);
        b.setAngle(QStringLiteral("minDraftDeg"), subd->draftCheckConfig().minDraftDeg);
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class SurfaceTrimFeatureDef final : public FeatureDefBase {
public:
    SurfaceTrimFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetFeatureId"), QStringLiteral("Target Surface"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("trimSketchId"), QStringLiteral("Trim Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::Sketch, 0, 1, false},
            {QStringLiteral("projectionMode"), QStringLiteral("Projection"), ParamKind::Integer,
             ParamValue::fromInt(1), 0, 2, 1, {}, 0, 0, 0, true},
            {QStringLiteral("trimAction"), QStringLiteral("Action"), ParamKind::Integer,
             ParamValue::fromInt(0), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("keepSidePositive2D"), QStringLiteral("Keep Positive Side"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("checkBoundarySpan"), QStringLiteral("Check Boundary Span"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true}
        };
    }

    QString typeId() const override { return QStringLiteral("surface.overbuild_trim"); }
    QString modelTypeName() const override { return QStringLiteral("SurfaceTrimFeature"); }
    QString displayName() const override { return QStringLiteral("Surface Trim"); }
    QString iconName() const override { return QStringLiteral("surface_trim"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SurfaceTrimFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const int tid = bag.objectRefOr(QStringLiteral("targetFeatureId"), -1);
        if (!ctx.partDocument || !ctx.partDocument->feature(tid)) {
            return ParamValidation::fail(QStringLiteral("ERR_TRIM_MISSING_TARGET"), QStringLiteral("SurfaceTrim requires valid targetFeatureId."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* trim = dynamic_cast<SurfaceTrimFeature*>(&feat);
        if (!trim || !ctx.partDocument) return false;
        const int tid = bag.objectRefOr(QStringLiteral("targetFeatureId"), -1);
        if (tid > 0) trim->setTargetBody(ctx.partDocument->feature(tid));
        const int sid = bag.objectRefOr(QStringLiteral("trimSketchId"), -1);
        if (sid > 0) trim->setTrimSketch(ctx.partDocument->sketch(sid));
        trim->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(
            std::clamp(bag.intOr(QStringLiteral("projectionMode"), static_cast<int>(trim->projectionMode())), 0, 2)));
        trim->setTrimAction(static_cast<SurfaceBRep::TrimActionMode>(
            std::clamp(bag.intOr(QStringLiteral("trimAction"), static_cast<int>(trim->trimAction())), 0, 1)));
        trim->setKeepSidePositive2D(bag.boolOr(QStringLiteral("keepSidePositive2D"), trim->keepSidePositive2D()));
        trim->setCheckBoundarySpan(bag.boolOr(QStringLiteral("checkBoundarySpan"), trim->checkBoundarySpan()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* trim = dynamic_cast<const SurfaceTrimFeature*>(&feat);
        if (!trim) return b;
        b.setObjectRef(QStringLiteral("targetFeatureId"), trim->targetBody() ? trim->targetBody()->id() : -1);
        b.setObjectRef(QStringLiteral("trimSketchId"), trim->trimSketch() ? trim->trimSketch()->id() : -1);
        b.setInt(QStringLiteral("projectionMode"), static_cast<int>(trim->projectionMode()));
        b.setInt(QStringLiteral("trimAction"), static_cast<int>(trim->trimAction()));
        b.setBool(QStringLiteral("keepSidePositive2D"), trim->keepSidePositive2D());
        b.setBool(QStringLiteral("checkBoundarySpan"), trim->checkBoundarySpan());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class SplitPanelsFeatureDef final : public FeatureDefBase {
public:
    SplitPanelsFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetFeatureId"), QStringLiteral("Target Surface"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("splitSketchId"), QStringLiteral("Split Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::Sketch, 0, 1, false},
            {QStringLiteral("projectionMode"), QStringLiteral("Projection"), ParamKind::Integer,
             ParamValue::fromInt(1), 0, 2, 1, {}, 0, 0, 0, true},
            {QStringLiteral("panelGapMm"), QStringLiteral("Panel Gap"), ParamKind::LengthMm,
             ParamValue::fromLength(4.0), 0.0, 50.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("cornerJoinStyle"), QStringLiteral("Corner Style"), ParamKind::Integer,
             ParamValue::fromInt(0), 0, 1, 1, {}, 0, 0, 0, true}
        };
    }

    QString typeId() const override { return QStringLiteral("surface.split_panels"); }
    QString modelTypeName() const override { return QStringLiteral("SplitPanelsFeature"); }
    QString displayName() const override { return QStringLiteral("Split Panels"); }
    QString iconName() const override { return QStringLiteral("surface_split_panels"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SplitPanelsFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const int tid = bag.objectRefOr(QStringLiteral("targetFeatureId"), -1);
        if (!ctx.partDocument || !ctx.partDocument->feature(tid)) {
            return ParamValidation::fail(QStringLiteral("ERR_SPLIT_MISSING_TARGET"), QStringLiteral("SplitPanels requires valid targetFeatureId."));
        }
        const double gap = bag.lengthOr(QStringLiteral("panelGapMm"), 4.0);
        if (!std::isfinite(gap) || gap < 0.0) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_GAP"), QStringLiteral("panelGapMm must be >= 0."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* sp = dynamic_cast<SplitPanelsFeature*>(&feat);
        if (!sp || !ctx.partDocument) return false;
        const int tid = bag.objectRefOr(QStringLiteral("targetFeatureId"), -1);
        if (tid > 0) sp->setTargetBody(ctx.partDocument->feature(tid));
        const int sid = bag.objectRefOr(QStringLiteral("splitSketchId"), -1);
        if (sid > 0) sp->setSplitSketch(ctx.partDocument->sketch(sid));
        sp->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(
            std::clamp(bag.intOr(QStringLiteral("projectionMode"), static_cast<int>(sp->projectionMode())), 0, 2)));
        sp->setPanelGapMm(bag.lengthOr(QStringLiteral("panelGapMm"), sp->panelGapMm()));
        sp->setCornerJoinStyle(static_cast<SurfaceBRep::CornerJoinStyle>(
            std::clamp(bag.intOr(QStringLiteral("cornerJoinStyle"), static_cast<int>(sp->cornerJoinStyle())), 0, 1)));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* sp = dynamic_cast<const SplitPanelsFeature*>(&feat);
        if (!sp) return b;
        b.setObjectRef(QStringLiteral("targetFeatureId"), sp->targetBody() ? sp->targetBody()->id() : -1);
        b.setObjectRef(QStringLiteral("splitSketchId"), sp->splitSketch() ? sp->splitSketch()->id() : -1);
        b.setInt(QStringLiteral("projectionMode"), static_cast<int>(sp->projectionMode()));
        b.setLength(QStringLiteral("panelGapMm"), sp->panelGapMm());
        b.setInt(QStringLiteral("cornerJoinStyle"), static_cast<int>(sp->cornerJoinStyle()));
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class SubD3DCurveFeatureDef final : public FeatureDefBase {
public:
    SubD3DCurveFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sourceSubDFeatureId"), QStringLiteral("Source Sub-D"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("samplesPerEdge"), QStringLiteral("Samples/Edge"), ParamKind::Integer,
             ParamValue::fromInt(9), 5, 33, 2, {}, 0, 0, 0, true},
            {QStringLiteral("approxTolMm"), QStringLiteral("Approx Tol"), ParamKind::LengthMm,
             ParamValue::fromLength(0.005), 1e-4, 0.5, 0.001, {}, 0, 0, 0, true},
            {QStringLiteral("sharpBreakDeg"), QStringLiteral("Sharp Break Angle"), ParamKind::AngleDeg,
             ParamValue::fromAngle(35.0), 1.0, 179.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("useActiveLodCage"), QStringLiteral("Use Active LOD"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true}
        };
    }

    QString typeId() const override { return QStringLiteral("surface.subd_3d_curve"); }
    QString modelTypeName() const override { return QStringLiteral("SubD3DCurveFeature"); }
    QString displayName() const override { return QStringLiteral("Sub-D 3D Curve"); }
    QString iconName() const override { return QStringLiteral("surface_3d_curve"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SubD3DCurveFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const int sid = bag.objectRefOr(QStringLiteral("sourceSubDFeatureId"), -1);
        if (!ctx.partDocument || dynamic_cast<SubDSurfaceFeature*>(ctx.partDocument->feature(sid)) == nullptr) {
            return ParamValidation::fail(QStringLiteral("ERR_SUBD_CURVE_MISSING_SOURCE"),
                                         QStringLiteral("SubD3DCurveFeature requires a valid source SubDSurfaceFeature."));
        }
        const double tol = bag.lengthOr(QStringLiteral("approxTolMm"), 0.005);
        if (!std::isfinite(tol) || tol <= 0.0) {
            return ParamValidation::fail(QStringLiteral("ERR_SUBD_CURVE_INVALID_INPUT"),
                                         QStringLiteral("approxTolMm must be > 0."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* crv = dynamic_cast<SubD3DCurveFeature*>(&feat);
        if (!crv || !ctx.partDocument) return false;
        const int sid = bag.objectRefOr(QStringLiteral("sourceSubDFeatureId"), -1);
        if (sid > 0) {
            if (auto* src = dynamic_cast<SubDSurfaceFeature*>(ctx.partDocument->feature(sid))) {
                crv->setSourceFeature(src);
            }
        }
        auto opts = crv->extractOptions();
        opts.samplesPerEdge = std::clamp(bag.intOr(QStringLiteral("samplesPerEdge"), opts.samplesPerEdge), 5, 33);
        opts.approxTolMm = bag.lengthOr(QStringLiteral("approxTolMm"), opts.approxTolMm);
        opts.sharpBreakDeg = bag.angleOr(QStringLiteral("sharpBreakDeg"), opts.sharpBreakDeg);
        crv->setExtractOptions(opts);
        crv->setUseActiveLodCage(bag.boolOr(QStringLiteral("useActiveLodCage"), crv->useActiveLodCage()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* crv = dynamic_cast<const SubD3DCurveFeature*>(&feat);
        if (!crv) return b;
        b.setObjectRef(QStringLiteral("sourceSubDFeatureId"), crv->sourceFeature() ? crv->sourceFeature()->id() : -1);
        b.setInt(QStringLiteral("samplesPerEdge"), crv->extractOptions().samplesPerEdge);
        b.setLength(QStringLiteral("approxTolMm"), crv->extractOptions().approxTolMm);
        b.setAngle(QStringLiteral("sharpBreakDeg"), crv->extractOptions().sharpBreakDeg);
        b.setBool(QStringLiteral("useActiveLodCage"), crv->useActiveLodCage());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerSurfaceFeatureDefs(FeatureRegistry& reg)
{
    reg.registerSurfaceDefinition(std::make_unique<SubDSurfaceFeatureDef>());
    reg.registerSurfaceDefinition(std::make_unique<SurfaceTrimFeatureDef>());
    reg.registerSurfaceDefinition(std::make_unique<SplitPanelsFeatureDef>());
    reg.registerSurfaceDefinition(std::make_unique<SubD3DCurveFeatureDef>());
}

} // namespace TubeCAD::Model::detail
