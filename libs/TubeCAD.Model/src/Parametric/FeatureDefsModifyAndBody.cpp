// libs/TubeCAD.Model/src/Parametric/FeatureDefsModifyAndBody.cpp
// Canonical IFeatureDefinition implementations for OffsetFace, Shell, SplitBody,
// Pattern3D, TransformBody, and ImportedBody (Layer 2, 0% VTK/QtGui).
#include "FeatureDefsInternal.h"
#include "Persistence/ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>

#include <QFileInfo>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model::detail {

namespace {

class OffsetFaceFeatureDef final : public FeatureDefBase {
public:
    OffsetFaceFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("offsetMm"), QStringLiteral("Offset Distance"), ParamKind::LengthMm,
             ParamValue::fromLength(5.0), -10000.0, 10000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("faceIndex"), QStringLiteral("Face Index"), ParamKind::Integer,
             ParamValue::fromInt(0), 0, 100000, 1, {}, 0, 0, 0, true},
            {QStringLiteral("faceRef"), QStringLiteral("Face TopoRef"), ParamKind::TopoRefSlot,
             ParamValue::fromTopoRef({}), 0, 0, 1, {}, TopoPickMask::AnyFace, 0, 1, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.offset_face"); }
    QString modelTypeName() const override { return QStringLiteral("OffsetFaceFeature"); }
    QString displayName() const override { return QStringLiteral("Offset Face"); }
    QString iconName() const override { return QStringLiteral("offset_face"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<OffsetFaceFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("OffsetFace requires a valid targetBodyId."));
        if (std::abs(bag.lengthOr(QStringLiteral("offsetMm"), 5.0)) < 1e-6)
            return ParamValidation::fail(QStringLiteral("ERR_ZERO_OFFSET"), QStringLiteral("OffsetFace offsetMm must be non-zero."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* off = dynamic_cast<OffsetFaceFeature*>(&feat);
        if (!off || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) off->setTargetBody(tb);
        off->setOffsetMm(bag.lengthOr(QStringLiteral("offsetMm"), off->offsetMm()));
        if (bag.contains(QStringLiteral("faceIndex"))) off->setFaceIndex(bag.intOr(QStringLiteral("faceIndex"), off->faceIndex()));
        if (bag.contains(QStringLiteral("faceRef"))) {
            const TopoRef ref = bag.topoRefOr(QStringLiteral("faceRef"));
            if (ref.isValidRef()) off->setFaceRef(ref);
        }
        if (bag.contains(QStringLiteral("extraFaceRefs"))) {
            off->setExtraFaceRefs(bag.topoRefListOr(QStringLiteral("extraFaceRefs")));
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* off = dynamic_cast<const OffsetFaceFeature*>(&feat);
        if (!off) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), off->targetBody() ? off->targetBody()->id() : -1);
        b.setLength(QStringLiteral("offsetMm"), off->offsetMm());
        b.setInt(QStringLiteral("faceIndex"), off->faceIndex());
        if (off->hasFaceRef()) b.setTopoRef(QStringLiteral("faceRef"), off->faceRef());
        if (!off->extraFaceRefs().empty()) b.setTopoRefList(QStringLiteral("extraFaceRefs"), off->extraFaceRefs());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class ShellFeatureDef final : public FeatureDefBase {
public:
    ShellFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("wallThicknessMm"), QStringLiteral("Wall Thickness"), ParamKind::LengthMm,
             ParamValue::fromLength(3.0), 0.1, 1000.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("outward"), QStringLiteral("Shell Outward"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("hollowCavity"), QStringLiteral("Hollow Cavity (0 Open Faces)"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("openFaceRefs"), QStringLiteral("Open Faces"), ParamKind::TopoRefList,
             ParamValue::fromTopoRefList({}), 0, 1e6, 1, {}, TopoPickMask::AnyFace, 0, 64, false},
            {QStringLiteral("openFaceIndices"), QStringLiteral("Legacy Open Face Indices"), ParamKind::ObjectIdList,
             ParamValue::fromObjectList({}), 0, 1e6, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.shell"); }
    QString modelTypeName() const override { return QStringLiteral("ShellFeature"); }
    QString displayName() const override { return QStringLiteral("Shell"); }
    QString iconName() const override { return QStringLiteral("shell"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ShellFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("Shell requires a valid targetBodyId."));
        if (bag.lengthOr(QStringLiteral("wallThicknessMm"), 3.0) < 0.05)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_THICKNESS"), QStringLiteral("Shell wallThicknessMm must be >= 0.05 mm."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* sh = dynamic_cast<ShellFeature*>(&feat);
        if (!sh || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) sh->setTargetBody(tb);
        sh->setWallThicknessMm(bag.lengthOr(QStringLiteral("wallThicknessMm"), sh->wallThicknessMm()));
        sh->setOutward(bag.boolOr(QStringLiteral("outward"), sh->isOutward()));
        sh->setHollowCavity(bag.boolOr(QStringLiteral("hollowCavity"), sh->isHollowCavity()));
        if (bag.contains(QStringLiteral("openFaceIndices"))) {
            sh->setOpenFaceIndices(bag.objectListOr(QStringLiteral("openFaceIndices")));
        }
        if (bag.contains(QStringLiteral("openFaceRefs"))) {
            sh->setOpenFaceRefs(bag.topoRefListOr(QStringLiteral("openFaceRefs")));
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* sh = dynamic_cast<const ShellFeature*>(&feat);
        if (!sh) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), sh->targetBody() ? sh->targetBody()->id() : -1);
        b.setLength(QStringLiteral("wallThicknessMm"), sh->wallThicknessMm());
        b.setBool(QStringLiteral("outward"), sh->isOutward());
        b.setBool(QStringLiteral("hollowCavity"), sh->isHollowCavity());
        b.setTopoRefList(QStringLiteral("openFaceRefs"), sh->openFaceRefs());
        b.setObjectList(QStringLiteral("openFaceIndices"), sh->openFaceIndices());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class SplitBodyFeatureDef final : public FeatureDefBase {
public:
    SplitBodyFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("clampGapMm"), QStringLiteral("Clamp Gap"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 100.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("splitPlane"), QStringLiteral("Split Plane"), ParamKind::Plane3D,
             ParamValue::fromPlane(Geometry::Plane::YZ()), 0, 0, 1, {}, TopoPickMask::DatumPlane | TopoPickMask::PlanarFace, 0, 1, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.split_body"); }
    QString modelTypeName() const override { return QStringLiteral("SplitBodyFeature"); }
    QString displayName() const override { return QStringLiteral("Split Body"); }
    QString iconName() const override { return QStringLiteral("split_body"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<SplitBodyFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("SplitBody requires a valid targetBodyId."));
        if (bag.lengthOr(QStringLiteral("clampGapMm"), 0.0) < 0.0)
            return ParamValidation::fail(QStringLiteral("ERR_NEGATIVE_GAP"), QStringLiteral("SplitBody clampGapMm must be >= 0."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* sp = dynamic_cast<SplitBodyFeature*>(&feat);
        if (!sp || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) sp->setTargetBody(tb);
        sp->setClampGapMm(std::max(0.0, bag.lengthOr(QStringLiteral("clampGapMm"), sp->clampGapMm())));
        if (bag.contains(QStringLiteral("splitPlane"))) sp->setSplitPlane(bag.planeOr(QStringLiteral("splitPlane"), sp->splitPlane()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* sp = dynamic_cast<const SplitBodyFeature*>(&feat);
        if (!sp) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), sp->targetBody() ? sp->targetBody()->id() : -1);
        b.setLength(QStringLiteral("clampGapMm"), sp->clampGapMm());
        b.setPlane(QStringLiteral("splitPlane"), sp->splitPlane());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class Pattern3DFeatureDef final : public FeatureDefBase {
public:
    Pattern3DFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("mode"), QStringLiteral("Pattern Mode"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Linear"), 1), 0, 2, 1,
             {QStringLiteral("Mirror"), QStringLiteral("Linear"), QStringLiteral("Circular")}, 0, 0, 0, false},
            {QStringLiteral("linearSpacingMm"), QStringLiteral("Spacing"), ParamKind::LengthMm,
             ParamValue::fromLength(25.0), -10000.0, 10000.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("totalAngleDeg"), QStringLiteral("Total Angle"), ParamKind::AngleDeg,
             ParamValue::fromAngle(360.0), -360.0, 360.0, 15.0, {}, 0, 0, 0, true},
            {QStringLiteral("count"), QStringLiteral("Instance Count"), ParamKind::Integer,
             ParamValue::fromInt(2), 2, 256, 1, {}, 0, 0, 0, true},
            {QStringLiteral("fuseWithParent"), QStringLiteral("Fuse with Parent Body"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("equalSpacing"), QStringLiteral("Equal Spacing"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.pattern_3d"); }
    QString modelTypeName() const override { return QStringLiteral("Pattern3DFeature"); }
    QString displayName() const override { return QStringLiteral("Pattern 3D"); }
    QString iconName() const override { return QStringLiteral("pattern_3d"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<Pattern3DFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("Pattern3D requires a valid targetBodyId."));
        const int cnt = bag.intOr(QStringLiteral("count"), 2);
        if (bag.stringOr(QStringLiteral("mode"), QStringLiteral("Linear")) != QLatin1String("Mirror") && (cnt < 2 || cnt > 256))
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_COUNT"), QStringLiteral("Pattern3D count must be in [2, 256]."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* pat = dynamic_cast<Pattern3DFeature*>(&feat);
        if (!pat || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) pat->setTargetBody(tb);
        if (bag.contains(QStringLiteral("mode"))) {
            const QString m = bag.stringOr(QStringLiteral("mode"), QStringLiteral("Linear"));
            if (m == QLatin1String("Mirror")) pat->setMode(Pattern3DMode::Mirror);
            else if (m == QLatin1String("Circular")) pat->setMode(Pattern3DMode::Circular);
            else pat->setMode(Pattern3DMode::Linear);
        }
        if (bag.contains(QStringLiteral("mirrorPlane"))) pat->setMirrorPlane(bag.planeOr(QStringLiteral("mirrorPlane"), pat->mirrorPlane()));
        if (bag.contains(QStringLiteral("linearDirection"))) {
            const auto d = bag.vec3Or(QStringLiteral("linearDirection"), {1, 0, 0});
            pat->setLinearDirection({d.x(), d.y(), d.z()});
        }
        pat->setLinearSpacingMm(bag.lengthOr(QStringLiteral("linearSpacingMm"), pat->linearSpacingMm()));
        pat->setTotalAngleDeg(bag.angleOr(QStringLiteral("totalAngleDeg"), pat->totalAngleDeg()));
        if (pat->mode() != Pattern3DMode::Mirror) {
            pat->setCount(std::clamp(bag.intOr(QStringLiteral("count"), pat->count()), 2, 256));
        }
        if (bag.contains(QStringLiteral("axisOrigin"))) {
            const auto o = bag.vec3Or(QStringLiteral("axisOrigin"), {0, 0, 0});
            pat->setAxisOrigin({o.x(), o.y(), o.z()});
        }
        if (bag.contains(QStringLiteral("axisDirection"))) {
            const auto d = bag.vec3Or(QStringLiteral("axisDirection"), {0, 0, 1});
            pat->setAxisDirection({d.x(), d.y(), d.z()});
        }
        pat->setEqualSpacing(bag.boolOr(QStringLiteral("equalSpacing"), pat->isEqualSpacing()));
        pat->setFuseWithParent(bag.boolOr(QStringLiteral("fuseWithParent"), pat->fuseWithParent()));
        if (bag.contains(QStringLiteral("scope"))) {
            pat->setScope(bag.stringOr(QStringLiteral("scope"), QStringLiteral("Bodies")) == QLatin1String("Features")
                ? PatternScope::Features : PatternScope::Bodies);
        }
        if (bag.contains(QStringLiteral("seedFeatureIds"))) {
            std::vector<IFeature*> seeds;
            for (int sid : bag.objectListOr(QStringLiteral("seedFeatureIds"))) {
                if (auto* sf = ctx.partDocument->feature(sid)) seeds.push_back(sf);
            }
            pat->setSeedFeatures(seeds);
        }
        pat->setDirection2Enabled(bag.boolOr(QStringLiteral("dir2Enabled"), pat->isDirection2Enabled()));
        if (bag.contains(QStringLiteral("linearDirection2"))) {
            const auto d2 = bag.vec3Or(QStringLiteral("linearDirection2"), {0, 1, 0});
            pat->setLinearDirection2({d2.x(), d2.y(), d2.z()});
        }
        pat->setLinearSpacing2Mm(bag.lengthOr(QStringLiteral("linearSpacing2Mm"), pat->linearSpacing2Mm()));
        if (bag.contains(QStringLiteral("count2"))) pat->setCount2(std::clamp(bag.intOr(QStringLiteral("count2"), pat->count2()), 1, 256));
        if (bag.contains(QStringLiteral("skippedIndices"))) pat->setSkippedIndices(bag.objectListOr(QStringLiteral("skippedIndices")));
        if (bag.contains(QStringLiteral("axisTopoRef"))) {
            const TopoRef ar = bag.topoRefOr(QStringLiteral("axisTopoRef"));
            if (ar.isValidRef()) pat->setAxisTopoRef(ar);
        }
        if (bag.contains(QStringLiteral("mirrorFaceRef"))) {
            const TopoRef mr = bag.topoRefOr(QStringLiteral("mirrorFaceRef"));
            if (mr.isValidRef()) pat->setMirrorFaceRef(mr);
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* pat = dynamic_cast<const Pattern3DFeature*>(&feat);
        if (!pat) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), pat->targetBody() ? pat->targetBody()->id() : -1);
        const int mIdx = static_cast<int>(pat->mode());
        b.setEnum(QStringLiteral("mode"),
                  mIdx == 0 ? QStringLiteral("Mirror") : (mIdx == 2 ? QStringLiteral("Circular") : QStringLiteral("Linear")),
                  mIdx);
        b.setPlane(QStringLiteral("mirrorPlane"), pat->mirrorPlane());
        const auto ld = pat->linearDirection();
        b.setVec3(QStringLiteral("linearDirection"), {ld.x(), ld.y(), ld.z()});
        b.setLength(QStringLiteral("linearSpacingMm"), pat->linearSpacingMm());
        b.setAngle(QStringLiteral("totalAngleDeg"), pat->totalAngleDeg());
        b.setInt(QStringLiteral("count"), pat->count());
        const auto ao = pat->axisOrigin();
        const auto ad = pat->axisDirection();
        b.setVec3(QStringLiteral("axisOrigin"), {ao.x(), ao.y(), ao.z()});
        b.setVec3(QStringLiteral("axisDirection"), {ad.x(), ad.y(), ad.z()});
        b.setBool(QStringLiteral("equalSpacing"), pat->isEqualSpacing());
        b.setBool(QStringLiteral("fuseWithParent"), pat->fuseWithParent());
        b.setEnum(QStringLiteral("scope"),
                  pat->scope() == PatternScope::Features ? QStringLiteral("Features") : QStringLiteral("Bodies"),
                  static_cast<int>(pat->scope()));
        std::vector<int> sids;
        for (const IFeature* s : pat->seedFeatures()) if (s) sids.push_back(s->id());
        b.setObjectList(QStringLiteral("seedFeatureIds"), sids);
        b.setBool(QStringLiteral("dir2Enabled"), pat->isDirection2Enabled());
        const auto d2 = pat->linearDirection2();
        b.setVec3(QStringLiteral("linearDirection2"), {d2.x(), d2.y(), d2.z()});
        b.setLength(QStringLiteral("linearSpacing2Mm"), pat->linearSpacing2Mm());
        b.setInt(QStringLiteral("count2"), pat->count2());
        b.setObjectList(QStringLiteral("skippedIndices"), pat->skippedIndices());
        if (pat->axisTopoRef().isValidRef()) b.setTopoRef(QStringLiteral("axisTopoRef"), pat->axisTopoRef());
        if (pat->mirrorFaceRef().isValidRef()) b.setTopoRef(QStringLiteral("mirrorFaceRef"), pat->mirrorFaceRef());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class TransformBodyFeatureDef final : public FeatureDefBase {
public:
    TransformBodyFeatureDef()
    {
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("moveXMm"), QStringLiteral("Move X"), ParamKind::LengthMm, ParamValue::fromLength(0.0), -1e6, 1e6, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("moveYMm"), QStringLiteral("Move Y"), ParamKind::LengthMm, ParamValue::fromLength(0.0), -1e6, 1e6, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("moveZMm"), QStringLiteral("Move Z"), ParamKind::LengthMm, ParamValue::fromLength(0.0), -1e6, 1e6, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("rotateXDeg"), QStringLiteral("Rotate X"), ParamKind::AngleDeg, ParamValue::fromAngle(0.0), -360.0, 360.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("rotateYDeg"), QStringLiteral("Rotate Y"), ParamKind::AngleDeg, ParamValue::fromAngle(0.0), -360.0, 360.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("rotateZDeg"), QStringLiteral("Rotate Z"), ParamKind::AngleDeg, ParamValue::fromAngle(0.0), -360.0, 360.0, 5.0, {}, 0, 0, 0, true},
            {QStringLiteral("useCustomPivot"), QStringLiteral("Use Custom Pivot"), ParamKind::Boolean, ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, false},
            {QStringLiteral("alignEnabled"), QStringLiteral("Plane Align"), ParamKind::Boolean, ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.transform_body"); }
    QString modelTypeName() const override { return QStringLiteral("TransformBodyFeature"); }
    QString displayName() const override { return QStringLiteral("Move/Rotate Body"); }
    QString iconName() const override { return QStringLiteral("move_body"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<TransformBodyFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("TransformBody requires a valid targetBodyId."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* trf = dynamic_cast<TransformBodyFeature*>(&feat);
        if (!trf || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) trf->setTargetBody(tb);
        const auto curT = trf->translationMm();
        const auto curR = trf->rotationEulerDeg();
        trf->setTranslationMm({
            bag.lengthOr(QStringLiteral("moveXMm"), curT.x()),
            bag.lengthOr(QStringLiteral("moveYMm"), curT.y()),
            bag.lengthOr(QStringLiteral("moveZMm"), curT.z())
        });
        trf->setRotationEulerDeg({
            bag.angleOr(QStringLiteral("rotateXDeg"), curR.x()),
            bag.angleOr(QStringLiteral("rotateYDeg"), curR.y()),
            bag.angleOr(QStringLiteral("rotateZDeg"), curR.z())
        });
        trf->setUseCustomPivot(bag.boolOr(QStringLiteral("useCustomPivot"), trf->useCustomPivot()));
        if (bag.contains(QStringLiteral("pivotPoint"))) {
            const auto pv = bag.vec3Or(QStringLiteral("pivotPoint"), {0, 0, 0});
            trf->setPivotPoint({pv.x(), pv.y(), pv.z()});
        }
        const bool alignOn = bag.boolOr(QStringLiteral("alignEnabled"), trf->isAlignEnabled());
        if (bag.contains(QStringLiteral("fromPlane")) && bag.contains(QStringLiteral("toPlane"))) {
            trf->setAlignPlanes(bag.planeOr(QStringLiteral("fromPlane"), trf->fromPlane()),
                                bag.planeOr(QStringLiteral("toPlane"), trf->toPlane()));
        }
        trf->setAlignEnabled(alignOn);
        trf->setAlignFlipNormal(bag.boolOr(QStringLiteral("alignFlipNormal"), trf->alignFlipNormal()));
        trf->setCreateCopy(bag.boolOr(QStringLiteral("createCopy"), trf->createCopy()));
        if (bag.contains(QStringLiteral("copyCount"))) trf->setCopyCount(bag.intOr(QStringLiteral("copyCount"), trf->copyCount()));
        trf->setPointToPointEnabled(bag.boolOr(QStringLiteral("pointToPointEnabled"), trf->isPointToPointEnabled()));
        if (bag.contains(QStringLiteral("fromPoint")) && bag.contains(QStringLiteral("toPoint"))) {
            const auto fp = bag.vec3Or(QStringLiteral("fromPoint"), {0, 0, 0});
            const auto tp = bag.vec3Or(QStringLiteral("toPoint"), {0, 0, 0});
            trf->setPointToPoint({fp.x(), fp.y(), fp.z()}, {tp.x(), tp.y(), tp.z()});
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* trf = dynamic_cast<const TransformBodyFeature*>(&feat);
        if (!trf) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), trf->targetBody() ? trf->targetBody()->id() : -1);
        const auto t = trf->translationMm();
        const auto r = trf->rotationEulerDeg();
        b.setLength(QStringLiteral("moveXMm"), t.x());
        b.setLength(QStringLiteral("moveYMm"), t.y());
        b.setLength(QStringLiteral("moveZMm"), t.z());
        b.setAngle(QStringLiteral("rotateXDeg"), r.x());
        b.setAngle(QStringLiteral("rotateYDeg"), r.y());
        b.setAngle(QStringLiteral("rotateZDeg"), r.z());
        b.setBool(QStringLiteral("useCustomPivot"), trf->useCustomPivot());
        const auto pv = trf->pivotPoint();
        b.setVec3(QStringLiteral("pivotPoint"), {pv.x(), pv.y(), pv.z()});
        b.setBool(QStringLiteral("alignEnabled"), trf->isAlignEnabled());
        b.setBool(QStringLiteral("alignFlipNormal"), trf->alignFlipNormal());
        b.setPlane(QStringLiteral("fromPlane"), trf->fromPlane());
        b.setPlane(QStringLiteral("toPlane"), trf->toPlane());
        b.setBool(QStringLiteral("createCopy"), trf->createCopy());
        b.setInt(QStringLiteral("copyCount"), trf->copyCount());
        b.setBool(QStringLiteral("pointToPointEnabled"), trf->isPointToPointEnabled());
        const auto fp = trf->fromPoint(); const auto tp = trf->toPoint();
        b.setVec3(QStringLiteral("fromPoint"), {fp.x(), fp.y(), fp.z()});
        b.setVec3(QStringLiteral("toPoint"), {tp.x(), tp.y(), tp.z()});
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class ImportedBodyFeatureDef final : public FeatureDefBase {
public:
    ImportedBodyFeatureDef()
    {
        m_specs = {
            {QStringLiteral("sourceStepPath"), QStringLiteral("STEP File Path"), ParamKind::String,
             ParamValue::fromString({}), 0, 0, 1, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.imported_body"); }
    QString modelTypeName() const override { return QStringLiteral("ImportedBodyFeature"); }
    QString displayName() const override { return QStringLiteral("Imported STEP Body"); }
    QString iconName() const override { return QStringLiteral("import_step"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ImportedBodyFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext&) const override
    {
        const QString path = bag.stringOr(QStringLiteral("sourceStepPath"));
        const QString brepZ = bag.stringOr(QStringLiteral("inlineBrepZ"));
        if (path.trimmed().isEmpty() && brepZ.trimmed().isEmpty()) {
            return ParamValidation::fail(QStringLiteral("ERR_EMPTY_IMPORTED_BODY"),
                                         QStringLiteral("ImportedBody requires sourceStepPath or inlineBrepZ."));
        }
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext&) const override
    {
        auto* imp = dynamic_cast<ImportedBodyFeature*>(&feat);
        if (!imp) return false;
        imp->setSourceStepPath(bag.stringOr(QStringLiteral("sourceStepPath"), imp->sourceStepPath()));
        const QString brepZ = bag.stringOr(QStringLiteral("inlineBrepZ"));
        if (!brepZ.isEmpty()) {
            TopoDS_Shape s;
            if (!decodeInlineBrepSolid(QJsonValue(brepZ), QStringLiteral("ImportedBody"), s, nullptr)) return false;
            imp->setImportedShape(s);
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* imp = dynamic_cast<const ImportedBodyFeature*>(&feat);
        if (!imp) return b;
        b.setString(QStringLiteral("sourceStepPath"), imp->sourceStepPath());
        const TopoDS_Shape& src = !imp->importedShape().IsNull() ? imp->importedShape() : imp->shape();
        if (!src.IsNull() && (imp->sourceStepPath().isEmpty() || !QFileInfo::exists(imp->sourceStepPath()))) {
            QString b64;
            if (encodeInlineBrepSolid(src, b64)) b.setString(QStringLiteral("inlineBrepZ"), b64);
        }
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerModifyAndBodyFeatureDefs(FeatureRegistry& reg)
{
    reg.registerDefinition(std::make_unique<OffsetFaceFeatureDef>());
    reg.registerDefinition(std::make_unique<ShellFeatureDef>());
    reg.registerDefinition(std::make_unique<SplitBodyFeatureDef>());
    reg.registerDefinition(std::make_unique<Pattern3DFeatureDef>());
    reg.registerDefinition(std::make_unique<TransformBodyFeatureDef>());
    reg.registerDefinition(std::make_unique<ImportedBodyFeatureDef>());
}

} // namespace TubeCAD::Model::detail
