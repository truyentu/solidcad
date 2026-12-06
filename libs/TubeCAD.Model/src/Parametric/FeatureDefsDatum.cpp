// libs/TubeCAD.Model/src/Parametric/FeatureDefsDatum.cpp
// Layer 2 canonical FeatureRegistry definitions for datum.plane / datum.axis / datum.point (Decision D2).
#include "FeatureDefsInternal.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>

namespace TubeCAD::Model::detail {

namespace {

class ReferencePlaneFeatureDef final : public FeatureDefBase {
public:
    ReferencePlaneFeatureDef()
    {
        m_specs = {
            {QStringLiteral("mode"), QStringLiteral("Plane Mode"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Offset"), 1), 0, 8, 1,
             {QStringLiteral("Auto"), QStringLiteral("Offset"), QStringLiteral("AtAngle"),
              QStringLiteral("Midplane"), QStringLiteral("Through3Points"), QStringLiteral("NormalToCurveAtPoint"),
              QStringLiteral("ThroughLineAndPoint"), QStringLiteral("ParallelAtPoint"), QStringLiteral("TangentToCylinder")},
             0, 0, 0, true},
            {QStringLiteral("offsetMm"), QStringLiteral("Offset Distance"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), -100000.0, 100000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("angleDeg"), QStringLiteral("Angle"), ParamKind::AngleDeg,
             ParamValue::fromAngle(0.0), -360.0, 360.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("flipNormal"), QStringLiteral("Flip Normal"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("datum.plane"); }
    QString modelTypeName() const override { return QStringLiteral("ReferencePlaneFeature"); }
    QString displayName() const override { return QStringLiteral("Reference Plane"); }
    QString iconName() const override { return QStringLiteral("datum_plane"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ReferencePlaneFeature>(objectId); }
    ParamValidation validate(const ParamBag&, const CadWorkspaceContext&) const override { return ParamValidation::pass(); }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* rp = dynamic_cast<ReferencePlaneFeature*>(&feat);
        if (!rp) return false;
        if (ctx.partDocument) rp->setOwnerDocument(ctx.partDocument);
        rp->setOffsetMm(bag.lengthOr(QStringLiteral("offsetMm"), rp->offsetMm()));
        rp->setAngleDeg(bag.angleOr(QStringLiteral("angleDeg"), rp->angleDeg()));
        rp->setFlipNormal(bag.boolOr(QStringLiteral("flipNormal"), rp->flipNormal()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* rp = dynamic_cast<const ReferencePlaneFeature*>(&feat);
        if (!rp) return b;
        b.setLength(QStringLiteral("offsetMm"), rp->offsetMm());
        b.setAngle(QStringLiteral("angleDeg"), rp->angleDeg());
        b.setBool(QStringLiteral("flipNormal"), rp->flipNormal());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class ReferenceAxisFeatureDef final : public FeatureDefBase {
public:
    ReferenceAxisFeatureDef()
    {
        m_specs = {
            {QStringLiteral("mode"), QStringLiteral("Axis Mode"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("TwoPoints"), 0), 0, 4, 1,
             {QStringLiteral("TwoPoints"), QStringLiteral("CylindricalOrConicalFace"),
              QStringLiteral("TwoPlanes"), QStringLiteral("LinearEdge"), QStringLiteral("PointAndFace")},
             0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("datum.axis"); }
    QString modelTypeName() const override { return QStringLiteral("ReferenceAxisFeature"); }
    QString displayName() const override { return QStringLiteral("Reference Axis"); }
    QString iconName() const override { return QStringLiteral("datum_axis"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ReferenceAxisFeature>(objectId); }
    ParamValidation validate(const ParamBag&, const CadWorkspaceContext&) const override { return ParamValidation::pass(); }
    bool applyParamsImpl(IFeature& feat, const ParamBag&, const CadWorkspaceContext& ctx) const override
    {
        auto* ra = dynamic_cast<ReferenceAxisFeature*>(&feat);
        if (!ra) return false;
        if (ctx.partDocument) ra->setOwnerDocument(ctx.partDocument);
        return true;
    }
    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        if (const auto* ra = dynamic_cast<const ReferenceAxisFeature*>(&feat)) {
            b.setInt(QStringLiteral("mode"), static_cast<int>(ra->mode()));
        }
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class ReferencePointFeatureDef final : public FeatureDefBase {
public:
    ReferencePointFeatureDef()
    {
        m_specs = {
            {QStringLiteral("alongPercent"), QStringLiteral("Along Curve %"), ParamKind::LengthMm,
             ParamValue::fromLength(50.0), 0.0, 100.0, 5.0, {}, 0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("datum.point"); }
    QString modelTypeName() const override { return QStringLiteral("ReferencePointFeature"); }
    QString displayName() const override { return QStringLiteral("Reference Point"); }
    QString iconName() const override { return QStringLiteral("datum_point"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ReferencePointFeature>(objectId); }
    ParamValidation validate(const ParamBag&, const CadWorkspaceContext&) const override { return ParamValidation::pass(); }
    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* rp = dynamic_cast<ReferencePointFeature*>(&feat);
        if (!rp) return false;
        if (ctx.partDocument) rp->setOwnerDocument(ctx.partDocument);
        if (bag.contains(QStringLiteral("alongPercent"))) {
            rp->setAlongPercent(bag.lengthOr(QStringLiteral("alongPercent"), 50.0) / 100.0);
        }
        return true;
    }
    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        if (const auto* rp = dynamic_cast<const ReferencePointFeature*>(&feat)) {
            b.setLength(QStringLiteral("alongPercent"), rp->alongPercent() * 100.0);
        }
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerParametricDatumFeatureDefs(FeatureRegistry& reg)
{
    reg.registerDatumDefinition(std::make_unique<ReferencePlaneFeatureDef>());
    reg.registerDatumDefinition(std::make_unique<ReferenceAxisFeatureDef>());
    reg.registerDatumDefinition(std::make_unique<ReferencePointFeatureDef>());
}

} // namespace TubeCAD::Model::detail
