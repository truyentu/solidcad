// libs/TubeCAD.Model/src/Parametric/FeatureDefsSweepLoftRib.cpp
// Layer 2 canonical FeatureRegistry definitions for Sweep, Loft, and Rib (split from FeatureDefsSketchBased.cpp).
#include "FeatureDefsInternal.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

namespace TubeCAD::Model::detail {

namespace {

class SweepFeatureDef final : public FeatureDefBase {
public:
    SweepFeatureDef()
    {
        m_specs = {
            {QStringLiteral("profileMode"), QStringLiteral("Profile Mode"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("SketchProfile"), 0), 0, 1, 1,
             {QStringLiteral("SketchProfile"), QStringLiteral("CircularProfile")}, 0, 0, 0, true},
            {QStringLiteral("circularDiameterMm"), QStringLiteral("Circular Dia"), ParamKind::LengthMm,
             ParamValue::fromLength(20.0), 0.2, 2000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("thinWallThicknessMm"), QStringLiteral("Pipe Wall"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 500.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("profileSketchId"), QStringLiteral("Profile Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::Sketch, 0, 1, true},
            {QStringLiteral("pathSketchId"), QStringLiteral("Path Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::Sketch, 0, 1, true}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.sweep"); }
    QString modelTypeName() const override { return QStringLiteral("SweepFeature"); }
    QString displayName() const override { return QStringLiteral("Sweep"); }
    QString iconName() const override { return QStringLiteral("sweep"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SweepFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const bool isCirc = bag.stringOr(QStringLiteral("profileMode"), QStringLiteral("SketchProfile")) == QLatin1String("CircularProfile");
        const int pid = bag.objectRefOr(QStringLiteral("profileSketchId"), -1);
        const int qid = bag.objectRefOr(QStringLiteral("pathSketchId"), -1);
        const bool hasCurvePath = ctx.partDocument && dynamic_cast<SubD3DCurveFeature*>(ctx.partDocument->feature(qid)) != nullptr;
        if (!ctx.partDocument || (!ctx.partDocument->sketch(qid) && !hasCurvePath)) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_SWEEP_SKETCHES"), QStringLiteral("Sweep requires a valid path Sketch or SubD3DCurveFeature."));
        }
        if (!isCirc && (!ctx.partDocument->sketch(pid) || pid == qid)) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_SWEEP_SKETCHES"), QStringLiteral("Sweep requires distinct valid profile and path Sketches."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* sw = dynamic_cast<SweepFeature*>(&feat);
        if (!sw || !ctx.partDocument) return false;
        const bool isCirc = bag.stringOr(QStringLiteral("profileMode"), QStringLiteral("SketchProfile")) == QLatin1String("CircularProfile");
        sw->setProfileMode(isCirc ? SweepProfileMode::CircularProfile : SweepProfileMode::SketchProfile);
        sw->setCircularDiameterMm(bag.lengthOr(QStringLiteral("circularDiameterMm"), sw->circularDiameterMm()));
        sw->setThinWallThicknessMm(bag.lengthOr(QStringLiteral("thinWallThicknessMm"), sw->thinWallThicknessMm()));
        if (auto* p = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("profileSketchId"), -1))) sw->setProfileSketch(p);
        const int qid = bag.objectRefOr(QStringLiteral("pathSketchId"), -1);
        if (auto* q = ctx.partDocument->sketch(qid)) {
            sw->setPathSketch(q);
        } else if (auto* crv = dynamic_cast<SubD3DCurveFeature*>(ctx.partDocument->feature(qid))) {
            if (crv->isDirty()) crv->recompute();
            sw->setPathEdgeRefs(crv->capturePathEdgeRefs(), crv);
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* sw = dynamic_cast<const SweepFeature*>(&feat);
        if (!sw) return b;
        const bool isCirc = sw->profileMode() == SweepProfileMode::CircularProfile;
        b.setEnum(QStringLiteral("profileMode"), isCirc ? QStringLiteral("CircularProfile") : QStringLiteral("SketchProfile"), isCirc ? 1 : 0);
        b.setLength(QStringLiteral("circularDiameterMm"), sw->circularDiameterMm());
        b.setLength(QStringLiteral("thinWallThicknessMm"), sw->thinWallThicknessMm());
        b.setObjectRef(QStringLiteral("profileSketchId"), sw->profileSketch() ? sw->profileSketch()->id() : -1);
        int pathId = sw->pathSketch() ? sw->pathSketch()->id() : -1;
        if (pathId < 0 && dynamic_cast<const SubD3DCurveFeature*>(sw->pathSourceBody()) != nullptr) {
            pathId = sw->pathSourceBody()->id();
        }
        b.setObjectRef(QStringLiteral("pathSketchId"), pathId);
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class LoftFeatureDef final : public FeatureDefBase {
public:
    LoftFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sectionSketchIds"), QStringLiteral("Section Sketches"), ParamKind::ObjectIdList,
             ParamValue::fromObjectList({}), 0, 1e9, 1, {}, TopoPickMask::Sketch, 2, 32, true},
            {QStringLiteral("ruled"), QStringLiteral("Ruled Transition"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("startConstraint"), QStringLiteral("Start Constraint"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("None"), 0), 0, 1, 1, {QStringLiteral("None"), QStringLiteral("NormalToProfile")}, 0, 0, 0, true},
            {QStringLiteral("endConstraint"), QStringLiteral("End Constraint"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("None"), 0), 0, 1, 1, {QStringLiteral("None"), QStringLiteral("NormalToProfile")}, 0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.loft"); }
    QString modelTypeName() const override { return QStringLiteral("LoftFeature"); }
    QString displayName() const override { return QStringLiteral("Loft"); }
    QString iconName() const override { return QStringLiteral("loft"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<LoftFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const auto ids = bag.objectListOr(QStringLiteral("sectionSketchIds"));
        if (!ctx.partDocument || ids.size() < 2) {
            return ParamValidation::fail(QStringLiteral("ERR_LOFT_SECTIONS"),
                QStringLiteral("Loft requires >= 2 section Sketches."));
        }
        for (int sid : ids) {
            if (!ctx.partDocument->sketch(sid)) {
                return ParamValidation::fail(QStringLiteral("ERR_MISSING_SKETCH"),
                    QStringLiteral("Loft section sketch not found."));
            }
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* lf = dynamic_cast<LoftFeature*>(&feat);
        if (!lf || !ctx.partDocument) return false;
        const auto ids = bag.objectListOr(QStringLiteral("sectionSketchIds"));
        if (ids.size() >= 2) {
            std::vector<Sketch*> secs;
            for (int sid : ids) if (auto* s = ctx.partDocument->sketch(sid)) secs.push_back(s);
            if (secs.size() >= 2) lf->setSectionSketches(secs);
        }
        lf->setRuled(bag.boolOr(QStringLiteral("ruled"), lf->isRuled()));
        lf->setStartConstraint(bag.stringOr(QStringLiteral("startConstraint"), QStringLiteral("None")) == QLatin1String("NormalToProfile")
            ? LoftEndConstraint::NormalToProfile : LoftEndConstraint::None);
        lf->setEndConstraint(bag.stringOr(QStringLiteral("endConstraint"), QStringLiteral("None")) == QLatin1String("NormalToProfile")
            ? LoftEndConstraint::NormalToProfile : LoftEndConstraint::None);
        if (bag.contains(QStringLiteral("guideSketchIds"))) {
            std::vector<Sketch*> guides;
            for (int gid : bag.objectListOr(QStringLiteral("guideSketchIds"))) {
                if (auto* gs = ctx.partDocument->sketch(gid)) guides.push_back(gs);
            }
            lf->setGuideSketches(guides);
        }
        lf->setMergeResult(bag.boolOr(QStringLiteral("mergeResult"), lf->mergeResult()));
        if (bag.contains(QStringLiteral("mergeTargetFeatureId"))) {
            const int mid = bag.objectRefOr(QStringLiteral("mergeTargetFeatureId"), -1);
            lf->setMergeTargetFeature(mid > 0 ? ctx.partDocument->feature(mid) : nullptr);
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* lf = dynamic_cast<const LoftFeature*>(&feat);
        if (!lf) return b;
        std::vector<int> ids;
        for (auto* s : lf->sectionSketches()) if (s) ids.push_back(s->id());
        b.setObjectList(QStringLiteral("sectionSketchIds"), std::move(ids));
        b.setBool(QStringLiteral("ruled"), lf->isRuled());
        const bool sn = lf->startConstraint() == LoftEndConstraint::NormalToProfile;
        const bool en = lf->endConstraint() == LoftEndConstraint::NormalToProfile;
        b.setEnum(QStringLiteral("startConstraint"), sn ? QStringLiteral("NormalToProfile") : QStringLiteral("None"), sn ? 1 : 0);
        b.setEnum(QStringLiteral("endConstraint"), en ? QStringLiteral("NormalToProfile") : QStringLiteral("None"), en ? 1 : 0);
        if (!lf->guideSketches().empty()) {
            std::vector<int> gids;
            for (auto* gs : lf->guideSketches()) if (gs) gids.push_back(gs->id());
            b.setObjectList(QStringLiteral("guideSketchIds"), std::move(gids));
        }
        b.setBool(QStringLiteral("mergeResult"), lf->mergeResult());
        if (lf->mergeTargetFeature()) {
            b.setObjectRef(QStringLiteral("mergeTargetFeatureId"), lf->mergeTargetFeature()->id());
        }
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class RibFeatureDef final : public FeatureDefBase {
public:
    RibFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sketchId"), QStringLiteral("Rib Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::Sketch, 1, 1, false},
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("extrudeDir"), QStringLiteral("Extrusion Dir"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("ParallelToSketch"), 0), 0, 1, 1,
             {QStringLiteral("ParallelToSketch"), QStringLiteral("NormalToSketch")}, 0, 0, 0, true},
            {QStringLiteral("thicknessSide"), QStringLiteral("Thickness Side"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("BothSides"), 0), 0, 2, 1,
             {QStringLiteral("BothSides"), QStringLiteral("FirstSide"), QStringLiteral("SecondSide")}, 0, 0, 0, true},
            {QStringLiteral("thicknessMm"), QStringLiteral("Rib Thickness"), ParamKind::LengthMm,
             ParamValue::fromLength(6.0), 0.5, 200.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("flipMaterialSide"), QStringLiteral("Flip Material Side"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.rib"); }
    QString modelTypeName() const override { return QStringLiteral("RibFeature"); }
    QString displayName() const override { return QStringLiteral("Rib"); }
    QString iconName() const override { return QStringLiteral("rib"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<RibFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1))) {
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_SKETCH"), QStringLiteral("Rib requires a valid Sketch."));
        }
        if (!ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) {
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("Rib requires a target body."));
        }
        if (bag.lengthOr(QStringLiteral("thicknessMm"), 6.0) <= 0.1) {
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_THICKNESS"), QStringLiteral("Rib thicknessMm must be > 0.1 mm."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* rib = dynamic_cast<RibFeature*>(&feat);
        if (!rib || !ctx.partDocument) return false;
        if (auto* sk = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1))) rib->setSketch(sk);
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) rib->setTargetBody(tb);
        rib->setThicknessMm(bag.lengthOr(QStringLiteral("thicknessMm"), rib->thicknessMm()));
        const QString ed = bag.stringOr(QStringLiteral("extrudeDir"), QStringLiteral("ParallelToSketch"));
        rib->setExtrudeDir((ed == QLatin1String("NormalToSketch") || ed == QLatin1String("Normal to Sketch"))
                               ? RibExtrudeDir::NormalToSketch : RibExtrudeDir::ParallelToSketch);
        const QString ts = bag.stringOr(QStringLiteral("thicknessSide"), QStringLiteral("BothSides"));
        if (ts == QLatin1String("FirstSide") || ts == QLatin1String("First Side")) rib->setThicknessSide(RibThicknessSide::FirstSide);
        else if (ts == QLatin1String("SecondSide") || ts == QLatin1String("Second Side")) rib->setThicknessSide(RibThicknessSide::SecondSide);
        else rib->setThicknessSide(RibThicknessSide::BothSides);
        rib->setFlipMaterialSide(bag.boolOr(QStringLiteral("flipMaterialSide"), rib->isFlipMaterialSide()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* rib = dynamic_cast<const RibFeature*>(&feat);
        if (!rib) return b;
        b.setObjectRef(QStringLiteral("sketchId"), rib->sketch() ? rib->sketch()->id() : -1);
        b.setObjectRef(QStringLiteral("targetBodyId"), rib->targetBody() ? rib->targetBody()->id() : -1);
        b.setLength(QStringLiteral("thicknessMm"), rib->thicknessMm());
        b.setEnum(QStringLiteral("extrudeDir"),
                  rib->extrudeDir() == RibExtrudeDir::NormalToSketch ? QStringLiteral("NormalToSketch") : QStringLiteral("ParallelToSketch"),
                  static_cast<int>(rib->extrudeDir()));
        const int tsIdx = static_cast<int>(rib->thicknessSide());
        b.setEnum(QStringLiteral("thicknessSide"),
                  tsIdx == 1 ? QStringLiteral("FirstSide") : (tsIdx == 2 ? QStringLiteral("SecondSide") : QStringLiteral("BothSides")),
                  tsIdx);
        b.setBool(QStringLiteral("flipMaterialSide"), rib->isFlipMaterialSide());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerSweepLoftRibSolidFeatureDefs(FeatureRegistry& reg)
{
    reg.registerDefinition(std::make_unique<SweepFeatureDef>());
    reg.registerDefinition(std::make_unique<LoftFeatureDef>());
    reg.registerDefinition(std::make_unique<RibFeatureDef>());
}

} // namespace TubeCAD::Model::detail
