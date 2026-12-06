// libs/TubeCAD.Model/src/Parametric/FeatureDefsSketchBased.cpp
// Canonical IFeatureDefinition implementations for 7 Sketch-Based Solid Features:
// Extrude, CutExtrude, Revolve, CutRevolve, Sweep, Loft, Rib (Layer 2, 0% VTK/QtGui).
#include "FeatureDefsInternal.h"
#include "Persistence/ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model::detail {

namespace {

QString extrudeDirToStr(ExtrudeDirection m)
{
    switch (m) {
        case ExtrudeDirection::Normal:    return QStringLiteral("Normal");
        case ExtrudeDirection::Symmetric: return QStringLiteral("Symmetric");
        case ExtrudeDirection::TwoSides:  return QStringLiteral("TwoSides");
        case ExtrudeDirection::Custom:    return QStringLiteral("Custom");
        case ExtrudeDirection::UpToStl:   return QStringLiteral("UpToStl");
        case ExtrudeDirection::UpToBody:  return QStringLiteral("UpToBody");
    }
    return QStringLiteral("Normal");
}

ExtrudeDirection extrudeDirFromBag(const ParamBag& bag)
{
    const QString s = bag.stringOr(QStringLiteral("directionMode"), QStringLiteral("Normal"));
    if (s == QLatin1String("Symmetric")) return ExtrudeDirection::Symmetric;
    if (s == QLatin1String("TwoSides"))  return ExtrudeDirection::TwoSides;
    if (s == QLatin1String("Custom"))    return ExtrudeDirection::Custom;
    if (s == QLatin1String("UpToStl"))   return ExtrudeDirection::UpToStl;
    if (s == QLatin1String("UpToBody"))  return ExtrudeDirection::UpToBody;
    return ExtrudeDirection::Normal;
}

class ExtrudeFeatureDef final : public FeatureDefBase {
public:
    ExtrudeFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sketchId"), QStringLiteral("Profile Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::Sketch, 1, 1, false},
            {QStringLiteral("directionMode"), QStringLiteral("Direction"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Normal"), 0), 0, 5, 1,
             {QStringLiteral("Normal"), QStringLiteral("Symmetric"), QStringLiteral("TwoSides"),
              QStringLiteral("Custom"), QStringLiteral("UpToStl"), QStringLiteral("UpToBody")}, 0, 0, 0, true},
            {QStringLiteral("depthMm"), QStringLiteral("Depth"), ParamKind::LengthMm,
             ParamValue::fromLength(10.0), 0.01, 100000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("depth2Mm"), QStringLiteral("Depth 2"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 100000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("fromOffsetMm"), QStringLiteral("From Offset"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), -10000.0, 10000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("weldOffsetGapMm"), QStringLiteral("Weld Gap"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 50.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("upToBodyEmbedMm"), QStringLiteral("Up-to-Body Embed"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 5.0, 0.05, {}, 0, 0, 0, true},
            {QStringLiteral("enforceOuterSkinUntouched"), QStringLiteral("Protect Outer Skin"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("draftAngleDeg"), QStringLiteral("Draft Angle"), ParamKind::AngleDeg,
             ParamValue::fromAngle(0.0), 0.0, 84.9, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("draftOutward"), QStringLiteral("Draft Outward"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("thinEnabled"), QStringLiteral("Thin Feature"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("thinMode"), QStringLiteral("Thin Mode"), ParamKind::Integer,
             ParamValue::fromInt(1), 0, 2, 1, {}, 0, 0, 0, true},
            {QStringLiteral("thinThicknessMm"), QStringLiteral("Wall T1"), ParamKind::LengthMm,
             ParamValue::fromLength(2.0), 0.05, 500.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("thinThickness2Mm"), QStringLiteral("Wall T2"), ParamKind::LengthMm,
             ParamValue::fromLength(2.0), 0.05, 500.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("mergeResult"), QStringLiteral("Merge Result"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("flipDirection"), QStringLiteral("Flip Direction"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("mergeTargetFeatureId"), QStringLiteral("Merge Target"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), -1, 1e9, 1, {}, TopoPickMask::SolidBody, 0, 1, false},
            {QStringLiteral("selectedProfileIndices"), QStringLiteral("Selected Contours"), ParamKind::ObjectIdList,
             ParamValue::fromObjectList({}), 0, 1e6, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.extrude"); }
    QString modelTypeName() const override { return QStringLiteral("ExtrudeFeature"); }
    QString displayName() const override { return QStringLiteral("Extrude"); }
    QString iconName() const override { return QStringLiteral("extrude"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ExtrudeFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const int skId = bag.objectRefOr(QStringLiteral("sketchId"), -1);
        if (!ctx.partDocument || !ctx.partDocument->sketch(skId)) {
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_SKETCH"), QStringLiteral("Extrude requires a valid Sketch ID."));
        }
        const ExtrudeDirection mode = extrudeDirFromBag(bag);
        if (mode != ExtrudeDirection::UpToStl && mode != ExtrudeDirection::UpToBody) {
            const double d = bag.lengthOr(QStringLiteral("depthMm"), 10.0);
            if (!std::isfinite(d) || d <= 1e-6) {
                return ParamValidation::fail(QStringLiteral("ERR_INVALID_DEPTH"), QStringLiteral("Extrude depthMm must be > 0."));
            }
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* ext = dynamic_cast<ExtrudeFeature*>(&feat);
        if (!ext || !ctx.partDocument) return false;
        if (auto* sk = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1))) ext->setSketch(sk);
        ext->setDirectionMode(extrudeDirFromBag(bag));
        ext->setDepth(bag.lengthOr(QStringLiteral("depthMm"), ext->depth()));
        ext->setDepth2(bag.lengthOr(QStringLiteral("depth2Mm"), ext->depth2()));
        ext->setFromOffset(bag.lengthOr(QStringLiteral("fromOffsetMm"), ext->fromOffset()));
        ext->setWeldOffsetGap(bag.lengthOr(QStringLiteral("weldOffsetGapMm"), ext->weldOffsetGap()));
        ext->setUpToBodyEmbed(bag.lengthOr(QStringLiteral("upToBodyEmbedMm"), ext->upToBodyEmbed()));
        ext->setEnforceOuterSkinUntouched(bag.boolOr(QStringLiteral("enforceOuterSkinUntouched"), ext->enforceOuterSkinUntouched()));
        ext->setDraftAngle(bag.angleOr(QStringLiteral("draftAngleDeg"), ext->draftAngle()));
        ext->setDraftOutward(bag.boolOr(QStringLiteral("draftOutward"), ext->draftOutward()));
        ThinFeatureSpec thin = ext->thinFeatureSpec();
        thin.enabled = bag.boolOr(QStringLiteral("thinEnabled"), thin.enabled);
        thin.mode = static_cast<ThinDirectionMode>(std::clamp(bag.intOr(QStringLiteral("thinMode"), static_cast<int>(thin.mode)), 0, 2));
        thin.thickness1Mm = bag.lengthOr(QStringLiteral("thinThicknessMm"), thin.thickness1Mm);
        thin.thickness2Mm = bag.lengthOr(QStringLiteral("thinThickness2Mm"), thin.thickness2Mm);
        ext->setThinFeatureSpec(thin);
        ext->setMergeResult(bag.boolOr(QStringLiteral("mergeResult"), ext->mergeResult()));
        ext->setFlipDirection(bag.boolOr(QStringLiteral("flipDirection"), ext->flipDirection()));
        const int mergeId = bag.objectRefOr(QStringLiteral("mergeTargetFeatureId"), -1);
        ext->setMergeTargetFeature(mergeId > 0 ? ctx.partDocument->feature(mergeId) : nullptr);
        if (bag.contains(QStringLiteral("customDirection"))) {
            const auto cd = bag.vec3Or(QStringLiteral("customDirection"), {0, 0, 1});
            ext->setCustomDirection(cd.x(), cd.y(), cd.z());
        }
        if (bag.contains(QStringLiteral("selectedProfileIndices")))
            ext->setSelectedProfileIndices(bag.objectListOr(QStringLiteral("selectedProfileIndices")));
        if (ctx.stlExtrudeTarget.has_value() && ctx.stlExtrudeTarget->isValid())
            ext->setStlTarget(*ctx.stlExtrudeTarget);
        if (bag.contains(QStringLiteral("upToBodyBrepZ"))) {
            TopoDS_Shape s;
            if (decodeInlineBrepSolid(QJsonValue(bag.stringOr(QStringLiteral("upToBodyBrepZ"))), QStringLiteral("upToBody"), s, nullptr))
                ext->setUpToBodyShape(s);
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* ext = dynamic_cast<const ExtrudeFeature*>(&feat);
        if (!ext) return b;
        b.setObjectRef(QStringLiteral("sketchId"), ext->sketch() ? ext->sketch()->id() : -1);
        b.setEnum(QStringLiteral("directionMode"), extrudeDirToStr(ext->directionMode()), static_cast<int>(ext->directionMode()));
        b.setLength(QStringLiteral("depthMm"), ext->depth());
        b.setLength(QStringLiteral("depth2Mm"), ext->depth2());
        b.setLength(QStringLiteral("fromOffsetMm"), ext->fromOffset());
        b.setLength(QStringLiteral("weldOffsetGapMm"), ext->weldOffsetGap());
        b.setLength(QStringLiteral("upToBodyEmbedMm"), ext->upToBodyEmbed());
        b.setBool(QStringLiteral("enforceOuterSkinUntouched"), ext->enforceOuterSkinUntouched());
        b.setAngle(QStringLiteral("draftAngleDeg"), ext->draftAngle());
        b.setBool(QStringLiteral("draftOutward"), ext->draftOutward());
        b.setBool(QStringLiteral("thinEnabled"), ext->thinFeatureSpec().enabled);
        b.setInt(QStringLiteral("thinMode"), static_cast<int>(ext->thinFeatureSpec().mode));
        b.setLength(QStringLiteral("thinThicknessMm"), ext->thinFeatureSpec().thickness1Mm);
        b.setLength(QStringLiteral("thinThickness2Mm"), ext->thinFeatureSpec().thickness2Mm);
        b.setBool(QStringLiteral("mergeResult"), ext->mergeResult());
        b.setBool(QStringLiteral("flipDirection"), ext->flipDirection());
        b.setObjectRef(QStringLiteral("mergeTargetFeatureId"), ext->mergeTargetFeature() ? ext->mergeTargetFeature()->id() : -1);
        const gp_Vec cd = ext->customDirection();
        b.setVec3(QStringLiteral("customDirection"), {cd.X(), cd.Y(), cd.Z()});
        b.setObjectList(QStringLiteral("selectedProfileIndices"), ext->selectedProfileIndices());
        if (!ext->upToBodyShape().IsNull()) {
            QString b64;
            if (encodeInlineBrepSolid(ext->upToBodyShape(), b64)) b.setString(QStringLiteral("upToBodyBrepZ"), b64);
        }
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class CutExtrudeFeatureDef final : public FeatureDefBase {
public:
    CutExtrudeFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sketchId"), QStringLiteral("Profile Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::Sketch, 1, 1, false},
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("endCondition"), QStringLiteral("End Condition"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Blind"), 0), 0, 2, 1,
             {QStringLiteral("Blind"), QStringLiteral("ThroughAll"), QStringLiteral("ThroughAllBoth")},
             0, 0, 0, true},
            {QStringLiteral("directionMode"), QStringLiteral("Direction"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Normal"), 0), 0, 2, 1,
             {QStringLiteral("Normal"), QStringLiteral("Symmetric"), QStringLiteral("TwoSides")},
             0, 0, 0, true},
            {QStringLiteral("fromOffsetMm"), QStringLiteral("From Offset"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), -10000.0, 10000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("depthMm"), QStringLiteral("Cut Depth"), ParamKind::LengthMm,
             ParamValue::fromLength(10.0), 0.01, 100000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("depth2Mm"), QStringLiteral("Cut Depth 2"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 100000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("throughAll"), QStringLiteral("Through All"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, false},
            {QStringLiteral("flipDirection"), QStringLiteral("Flip Direction"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("flipSideToCut"), QStringLiteral("Flip Side to Cut"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("selectedProfileIndices"), QStringLiteral("Selected Contours"), ParamKind::ObjectIdList,
             ParamValue::fromObjectList({}), 0, 1e6, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.cut_extrude"); }
    QString modelTypeName() const override { return QStringLiteral("CutExtrudeFeature"); }
    QString displayName() const override { return QStringLiteral("Cut-Extrude"); }
    QString iconName() const override { return QStringLiteral("cut_extrude"); }
    bool isCutFeature() const override { return true; }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<CutExtrudeFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_SKETCH"), QStringLiteral("CutExtrude requires a valid Sketch."));
        if (!ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("CutExtrude requires a target body."));
        const QString ec = bag.stringOr(QStringLiteral("endCondition"), QString());
        const bool isThrough = (ec == QLatin1String("ThroughAll") || ec == QLatin1String("ThroughAllBoth")) ||
                               (ec.isEmpty() && bag.boolOr(QStringLiteral("throughAll"), false));
        if (!isThrough && bag.lengthOr(QStringLiteral("depthMm"), 10.0) <= 1e-6)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_DEPTH"), QStringLiteral("CutExtrude depthMm must be > 0."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* cut = dynamic_cast<CutExtrudeFeature*>(&feat);
        if (!cut || !ctx.partDocument) return false;
        if (auto* sk = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1))) cut->setSketch(sk);
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) cut->setTargetBody(tb);
        cut->setDepth(bag.lengthOr(QStringLiteral("depthMm"), cut->depth()));
        cut->setDepth2(bag.lengthOr(QStringLiteral("depth2Mm"), cut->depth2()));
        cut->setFromOffset(bag.lengthOr(QStringLiteral("fromOffsetMm"), cut->fromOffset()));
        if (bag.contains(QStringLiteral("endCondition"))) {
            const QString ec = bag.stringOr(QStringLiteral("endCondition"), QStringLiteral("Blind"));
            if (ec == QLatin1String("ThroughAll")) cut->setEndCondition(CutEndCondition::ThroughAll);
            else if (ec == QLatin1String("ThroughAllBoth")) cut->setEndCondition(CutEndCondition::ThroughAllBoth);
            else cut->setEndCondition(CutEndCondition::Blind);
        } else if (bag.contains(QStringLiteral("throughAll"))) {
            cut->setThroughAll(bag.boolOr(QStringLiteral("throughAll"), cut->isThroughAll()));
        }
        if (bag.contains(QStringLiteral("directionMode"))) {
            const QString dm = bag.stringOr(QStringLiteral("directionMode"), QStringLiteral("Normal"));
            if (dm == QLatin1String("Symmetric")) cut->setDirectionMode(ExtrudeDirection::Symmetric);
            else if (dm == QLatin1String("TwoSides")) cut->setDirectionMode(ExtrudeDirection::TwoSides);
            else cut->setDirectionMode(ExtrudeDirection::Normal);
        }
        cut->setFlipDirection(bag.boolOr(QStringLiteral("flipDirection"), cut->isFlipDirection()));
        cut->setFlipSideToCut(bag.boolOr(QStringLiteral("flipSideToCut"), cut->isFlipSideToCut()));
        if (bag.contains(QStringLiteral("selectedProfileIndices"))) {
            cut->setSelectedProfileIndices(bag.objectListOr(QStringLiteral("selectedProfileIndices")));
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* cut = dynamic_cast<const CutExtrudeFeature*>(&feat);
        if (!cut) return b;
        b.setObjectRef(QStringLiteral("sketchId"), cut->sketch() ? cut->sketch()->id() : -1);
        b.setObjectRef(QStringLiteral("targetBodyId"), cut->targetBody() ? cut->targetBody()->id() : -1);
        const int ecIdx = static_cast<int>(cut->endCondition());
        b.setEnum(QStringLiteral("endCondition"),
                  ecIdx == 1 ? QStringLiteral("ThroughAll")
                             : (ecIdx == 2 ? QStringLiteral("ThroughAllBoth") : QStringLiteral("Blind")),
                  ecIdx);
        const int dmIdx = (cut->directionMode() == ExtrudeDirection::Symmetric)
            ? 1 : ((cut->directionMode() == ExtrudeDirection::TwoSides) ? 2 : 0);
        b.setEnum(QStringLiteral("directionMode"),
                  dmIdx == 1 ? QStringLiteral("Symmetric")
                             : (dmIdx == 2 ? QStringLiteral("TwoSides") : QStringLiteral("Normal")),
                  dmIdx);
        b.setLength(QStringLiteral("fromOffsetMm"), cut->fromOffset());
        b.setLength(QStringLiteral("depthMm"), cut->depth());
        b.setLength(QStringLiteral("depth2Mm"), cut->depth2());
        b.setBool(QStringLiteral("throughAll"), cut->isThroughAll());
        b.setBool(QStringLiteral("flipDirection"), cut->isFlipDirection());
        b.setBool(QStringLiteral("flipSideToCut"), cut->isFlipSideToCut());
        b.setObjectList(QStringLiteral("selectedProfileIndices"), cut->selectedProfileIndices());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

template <typename TRev, bool IsCut>
class RevolveFeatureDefBase final : public FeatureDefBase {
public:
    RevolveFeatureDefBase()
    {
        m_specs.push_back({QStringLiteral("sketchId"), QStringLiteral("Profile Sketch"), ParamKind::ObjectIdRef,
            ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::Sketch, 1, 1, false});
        if constexpr (IsCut) {
            m_specs.push_back({QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
                ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false});
        }
        m_specs.push_back({QStringLiteral("angleDeg"), IsCut ? QStringLiteral("Cut Angle") : QStringLiteral("Angle"),
            ParamKind::AngleDeg, ParamValue::fromAngle(360.0), 0.1, 360.0, 15.0, {}, 0, 0, 0, true});
        m_specs.push_back({QStringLiteral("midPlane"), QStringLiteral("Mid-Plane"), ParamKind::Boolean,
            ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true});
        m_specs.push_back({QStringLiteral("reverseDirection"), QStringLiteral("Reverse Direction"), ParamKind::Boolean,
            ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true});
        m_specs.push_back({QStringLiteral("axisMode"), QStringLiteral("Axis Mode"), ParamKind::EnumChoice,
            ParamValue::fromEnum(QStringLiteral("SketchX"), 0), 0, 4, 1,
            {QStringLiteral("SketchX"), QStringLiteral("SketchY"), QStringLiteral("AutoCenterline"),
             QStringLiteral("SketchLine"), QStringLiteral("Custom")}, 0, 0, 0, false});
        m_specs.push_back({QStringLiteral("axisSketchLineId"), QStringLiteral("Axis Line ID"), ParamKind::Integer,
            ParamValue::fromInt(-1), -1, 1e9, 1, {}, 0, 0, 0, false});
        m_specs.push_back({QStringLiteral("selectedProfileIndices"), QStringLiteral("Selected Contours"), ParamKind::ObjectIdList,
            ParamValue::fromObjectList({}), 0, 1e6, 1, {}, 0, 0, 0, false});
    }

    QString typeId() const override { return IsCut ? QStringLiteral("solid.cut_revolve") : QStringLiteral("solid.revolve"); }
    QString modelTypeName() const override { return IsCut ? QStringLiteral("CutRevolveFeature") : QStringLiteral("RevolveFeature"); }
    QString displayName() const override { return IsCut ? QStringLiteral("Cut-Revolve") : QStringLiteral("Revolve"); }
    QString iconName() const override { return QStringLiteral("revolve"); }
    bool isCutFeature() const override { return IsCut; }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<TRev>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_SKETCH"), QStringLiteral("Revolve requires a valid Sketch."));
        if constexpr (IsCut) {
            if (!ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
                return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("CutRevolve requires a target body."));
        }
        const double ang = bag.angleOr(QStringLiteral("angleDeg"), 360.0);
        if (!std::isfinite(ang) || ang < 0.05 || ang > 360.0)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_ANGLE"), QStringLiteral("Revolve angleDeg must be in (0, 360]."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* rev = dynamic_cast<TRev*>(&feat);
        if (!rev || !ctx.partDocument) return false;
        if (auto* sk = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("sketchId"), -1))) rev->setSketch(sk);
        if constexpr (IsCut) {
            if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) rev->setTargetBody(tb);
        }
        rev->setAngle(std::clamp(bag.angleOr(QStringLiteral("angleDeg"), rev->angle()), 0.1, 360.0));
        rev->setMidPlane(bag.boolOr(QStringLiteral("midPlane"), rev->isMidPlane()));
        rev->setReverseDirection(bag.boolOr(QStringLiteral("reverseDirection"), rev->isReverseDirection()));
        if (bag.contains(QStringLiteral("axisMode"))) {
            const QString mode = bag.stringOr(QStringLiteral("axisMode"), QStringLiteral("SketchX"));
            if (mode == QLatin1String("SketchX")) rev->useSketchXAxis();
            else if (mode == QLatin1String("SketchY")) rev->useSketchYAxis();
            else if (mode == QLatin1String("AutoCenterline")) rev->useAutoCenterline();
            else if (mode == QLatin1String("SketchLine")) rev->useSketchLineAxis(bag.intOr(QStringLiteral("axisSketchLineId"), -1));
            else if (mode == QLatin1String("Custom")) {
                const auto o = bag.vec3Or(QStringLiteral("customAxisOrigin"), {0, 0, 0});
                const auto d = bag.vec3Or(QStringLiteral("customAxisDir"), {1, 0, 0});
                rev->setAxis(o.x(), o.y(), o.z(), d.x(), d.y(), d.z());
            }
        }
        if (bag.contains(QStringLiteral("selectedProfileIndices"))) {
            rev->setSelectedProfileIndices(bag.objectListOr(QStringLiteral("selectedProfileIndices")));
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* rev = dynamic_cast<const TRev*>(&feat);
        if (!rev) return b;
        b.setObjectRef(QStringLiteral("sketchId"), rev->sketch() ? rev->sketch()->id() : -1);
        if constexpr (IsCut) {
            b.setObjectRef(QStringLiteral("targetBodyId"), rev->targetBody() ? rev->targetBody()->id() : -1);
        }
        b.setAngle(QStringLiteral("angleDeg"), rev->angle());
        b.setBool(QStringLiteral("midPlane"), rev->isMidPlane());
        b.setBool(QStringLiteral("reverseDirection"), rev->isReverseDirection());
        if (rev->usesSketchLineAxis()) {
            b.setEnum(QStringLiteral("axisMode"), QStringLiteral("SketchLine"), 3);
            b.setInt(QStringLiteral("axisSketchLineId"), rev->axisSketchLineId());
        } else if (rev->usesAutoCenterline()) {
            b.setEnum(QStringLiteral("axisMode"), QStringLiteral("AutoCenterline"), 2);
        } else if (rev->usesSketchYAxis()) {
            b.setEnum(QStringLiteral("axisMode"), QStringLiteral("SketchY"), 1);
        } else if (rev->usesSketchXAxis()) {
            b.setEnum(QStringLiteral("axisMode"), QStringLiteral("SketchX"), 0);
        } else {
            b.setEnum(QStringLiteral("axisMode"), QStringLiteral("Custom"), 4);
            const gp_Pnt loc = rev->axis().Location();
            const gp_Dir dir = rev->axis().Direction();
            b.setVec3(QStringLiteral("customAxisOrigin"), {loc.X(), loc.Y(), loc.Z()});
            b.setVec3(QStringLiteral("customAxisDir"), {dir.X(), dir.Y(), dir.Z()});
        }
        b.setObjectList(QStringLiteral("selectedProfileIndices"), rev->selectedProfileIndices());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerSketchBasedSolidFeatureDefs(FeatureRegistry& reg)
{
    reg.registerDefinition(std::make_unique<ExtrudeFeatureDef>());
    reg.registerDefinition(std::make_unique<CutExtrudeFeatureDef>());
    reg.registerDefinition(std::make_unique<RevolveFeatureDefBase<RevolveFeature, false>>());
    reg.registerDefinition(std::make_unique<RevolveFeatureDefBase<CutRevolveFeature, true>>());
}

} // namespace TubeCAD::Model::detail
