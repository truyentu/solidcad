// libs/TubeCAD.Model/src/Parametric/FeatureDefsInternal.h
// Private declarations & shared expression-preserving base for built-in Solid IFeatureDefinition registrars (Layer 2).
#pragma once

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>

#include <utility>

namespace TubeCAD::Model::detail {

/**
 * @brief NVI base preserving dual IEEE-754 + ParamValue::expression metadata across
 *        all 17 canonical Solid IFeatureDefinition implementations.
 */
class FeatureDefBase : public IFeatureDefinition {
public:
    bool applyParams(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const final
    {
        if (!applyParamsImpl(feat, bag, ctx)) return false;
        for (const auto& [key, pv] : bag.entries()) {
            feat.setParamExpression(key, pv.expression);
        }
        return true;
    }

    ParamBag extractParams(const IFeature& feat) const final
    {
        ParamBag out = extractParamsImpl(feat);
        for (const auto& [key, expr] : feat.paramExpressions()) {
            if (const ParamValue* existing = out.find(key)) {
                ParamValue copy = *existing;
                copy.expression = expr;
                out.set(key, std::move(copy));
            }
        }
        return out;
    }

protected:
    virtual bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const = 0;
    virtual ParamBag extractParamsImpl(const IFeature& feat) const = 0;
};

void registerSketchBasedSolidFeatureDefs(FeatureRegistry& reg);
void registerSweepLoftRibSolidFeatureDefs(FeatureRegistry& reg);
void registerEdgeHoleAndBooleanFeatureDefs(FeatureRegistry& reg);
void registerModifyAndBodyFeatureDefs(FeatureRegistry& reg);
void registerParametricDatumFeatureDefs(FeatureRegistry& reg);
void registerSurfaceFeatureDefs(FeatureRegistry& reg);

} // namespace TubeCAD::Model::detail
