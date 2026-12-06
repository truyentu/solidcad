// libs/TubeCAD.Model/src/Parametric/FeatureDefsEdgeAndHole.cpp
// Canonical IFeatureDefinition implementations for Fillet, Chamfer, HoleWizard, and Boolean (Layer 2, 0% VTK/QtGui).
#include "FeatureDefsInternal.h"
#include "Persistence/ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <cmath>

namespace TubeCAD::Model::detail {

namespace {

class FilletFeatureDef final : public FeatureDefBase {
public:
    FilletFeatureDef()
    {
        m_specs = {
            {QStringLiteral("baseFeatureId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("radiusMm"), QStringLiteral("Fillet Radius"), ParamKind::LengthMm,
             ParamValue::fromLength(2.0), 0.05, 5000.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("tangentPropagation"), QStringLiteral("Tangent Propagation"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("filletAllEdges"), QStringLiteral("All Solid Edges"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("edgeRefs"), QStringLiteral("Edges"), ParamKind::TopoRefList,
             ParamValue::fromTopoRefList({}), 0, 1e6, 1, {}, TopoPickMask::SolidEdge, 0, 256, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.fillet"); }
    QString modelTypeName() const override { return QStringLiteral("FilletFeature"); }
    QString displayName() const override { return QStringLiteral("Fillet"); }
    QString iconName() const override { return QStringLiteral("fillet"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<FilletFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("baseFeatureId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_BASE_BODY"), QStringLiteral("Fillet requires a valid baseFeatureId."));
        const bool isFullRound = bag.stringOr(QStringLiteral("filletMode")) == QLatin1String("FullRound");
        if (!isFullRound && bag.lengthOr(QStringLiteral("radiusMm"), 2.0) < 0.01)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_RADIUS"), QStringLiteral("Fillet radiusMm must be >= 0.01 mm."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* fil = dynamic_cast<FilletFeature*>(&feat);
        if (!fil || !ctx.partDocument) return false;
        if (auto* bf = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("baseFeatureId"), -1))) fil->setBaseFeature(bf);
        fil->setRadius(bag.lengthOr(QStringLiteral("radiusMm"), fil->radius()));
        fil->setTangentPropagation(bag.boolOr(QStringLiteral("tangentPropagation"), fil->isTangentPropagation()));
        fil->setFilletAllEdges(bag.boolOr(QStringLiteral("filletAllEdges"), fil->isFilletAllEdges()));
        if (bag.contains(QStringLiteral("edgeRefs"))) fil->setEdgeRefs(bag.topoRefListOr(QStringLiteral("edgeRefs")));
        if (bag.contains(QStringLiteral("filletMode"))) {
            fil->setFilletMode(bag.stringOr(QStringLiteral("filletMode")) == QLatin1String("FullRound")
                ? FilletMode::FullRound : FilletMode::ConstantRadius);
        }
        if (bag.contains(QStringLiteral("fullRoundFaceRefs"))) {
            fil->setFullRoundFaceRefs(bag.topoRefListOr(QStringLiteral("fullRoundFaceRefs")));
        }
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* fil = dynamic_cast<const FilletFeature*>(&feat);
        if (!fil) return b;
        b.setObjectRef(QStringLiteral("baseFeatureId"), fil->baseFeature() ? fil->baseFeature()->id() : -1);
        b.setLength(QStringLiteral("radiusMm"), fil->radius());
        b.setBool(QStringLiteral("tangentPropagation"), fil->isTangentPropagation());
        b.setBool(QStringLiteral("filletAllEdges"), fil->isFilletAllEdges());
        b.setTopoRefList(QStringLiteral("edgeRefs"), fil->edgeRefs());
        b.setEnum(QStringLiteral("filletMode"),
                  fil->filletMode() == FilletMode::FullRound ? QStringLiteral("FullRound") : QStringLiteral("ConstantRadius"),
                  static_cast<int>(fil->filletMode()));
        b.setTopoRefList(QStringLiteral("fullRoundFaceRefs"), fil->fullRoundFaceRefs());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class ChamferFeatureDef final : public FeatureDefBase {
public:
    ChamferFeatureDef()
    {
        m_specs = {
            {QStringLiteral("baseFeatureId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("distanceMm"), QStringLiteral("Distance 1"), ParamKind::LengthMm,
             ParamValue::fromLength(2.0), 0.05, 5000.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("distance2Mm"), QStringLiteral("Distance 2"), ParamKind::LengthMm,
             ParamValue::fromLength(2.0), 0.05, 5000.0, 0.5, {}, 0, 0, 0, true},
            {QStringLiteral("hasExplicitDistance2"), QStringLiteral("Asymmetric D1xD2"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, false},
            {QStringLiteral("flipFaces"), QStringLiteral("Flip D1/D2"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("tangentPropagation"), QStringLiteral("Tangent Propagation"), ParamKind::Boolean,
             ParamValue::fromBool(true), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("chamferAllEdges"), QStringLiteral("All Solid Edges"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("edgeRefs"), QStringLiteral("Edges"), ParamKind::TopoRefList,
             ParamValue::fromTopoRefList({}), 0, 1e6, 1, {}, TopoPickMask::SolidEdge, 0, 256, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.chamfer"); }
    QString modelTypeName() const override { return QStringLiteral("ChamferFeature"); }
    QString displayName() const override { return QStringLiteral("Chamfer"); }
    QString iconName() const override { return QStringLiteral("chamfer"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<ChamferFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("baseFeatureId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_BASE_BODY"), QStringLiteral("Chamfer requires a valid baseFeatureId."));
        if (bag.lengthOr(QStringLiteral("distanceMm"), 2.0) < 0.01)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_DISTANCE"), QStringLiteral("Chamfer distanceMm must be >= 0.01 mm."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* ch = dynamic_cast<ChamferFeature*>(&feat);
        if (!ch || !ctx.partDocument) return false;
        if (auto* bf = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("baseFeatureId"), -1))) ch->setBaseFeature(bf);
        const double d1 = bag.lengthOr(QStringLiteral("distanceMm"), ch->distance());
        const double d2 = bag.lengthOr(QStringLiteral("distance2Mm"), d1);
        const bool explicitD2 = bag.boolOr(QStringLiteral("hasExplicitDistance2"), std::abs(d2 - d1) > 1e-9);
        if (bag.contains(QStringLiteral("chamferMode")) &&
            bag.stringOr(QStringLiteral("chamferMode")) == QLatin1String("DistanceAngle")) {
            ch->setDistance(d1);
            ch->setAngleDeg(bag.angleOr(QStringLiteral("angleDeg"), ch->angleDeg()));
            ch->setChamferMode(ChamferMode::DistanceAngle);
        } else if (explicitD2 || std::abs(d2 - d1) > 1e-9) {
            ch->setDistance(d1);
            ch->setDistance2(d2);
        } else {
            ch->setSymmetricDistance(d1);
        }
        ch->setFlipFaces(bag.boolOr(QStringLiteral("flipFaces"), ch->isFlipFaces()));
        ch->setTangentPropagation(bag.boolOr(QStringLiteral("tangentPropagation"), ch->isTangentPropagation()));
        ch->setChamferAllEdges(bag.boolOr(QStringLiteral("chamferAllEdges"), ch->isChamferAllEdges()));
        if (bag.contains(QStringLiteral("edgeRefs"))) ch->setEdgeRefs(bag.topoRefListOr(QStringLiteral("edgeRefs")));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* ch = dynamic_cast<const ChamferFeature*>(&feat);
        if (!ch) return b;
        b.setObjectRef(QStringLiteral("baseFeatureId"), ch->baseFeature() ? ch->baseFeature()->id() : -1);
        b.setLength(QStringLiteral("distanceMm"), ch->distance());
        b.setLength(QStringLiteral("distance2Mm"), ch->distance2());
        b.setBool(QStringLiteral("hasExplicitDistance2"), ch->hasExplicitDistance2());
        b.setAngle(QStringLiteral("angleDeg"), ch->angleDeg());
        b.setEnum(QStringLiteral("chamferMode"),
                  ch->chamferMode() == ChamferMode::DistanceAngle ? QStringLiteral("DistanceAngle")
                      : (ch->chamferMode() == ChamferMode::TwoDistances ? QStringLiteral("TwoDistances") : QStringLiteral("Symmetric")),
                  static_cast<int>(ch->chamferMode()));
        b.setBool(QStringLiteral("flipFaces"), ch->isFlipFaces());
        b.setBool(QStringLiteral("tangentPropagation"), ch->isTangentPropagation());
        b.setBool(QStringLiteral("chamferAllEdges"), ch->isChamferAllEdges());
        b.setTopoRefList(QStringLiteral("edgeRefs"), ch->edgeRefs());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class HoleWizardFeatureDef final : public FeatureDefBase {
public:
    HoleWizardFeatureDef()
    {
        QStringList boltOpts;
        for (const auto& m : metricBoltCatalog()) boltOpts.append(QString::fromLatin1(m.name));
        m_specs = {
            {QStringLiteral("targetBodyId"), QStringLiteral("Target Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("boltSize"), QStringLiteral("Bolt Size"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("M10"), 3), 0, 10, 1, boltOpts, 0, 0, 0, true},
            {QStringLiteral("holeType"), QStringLiteral("Hole Type"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Simple"), 0), 0, 3, 1,
             {QStringLiteral("Simple"), QStringLiteral("Counterbore"), QStringLiteral("Countersink"), QStringLiteral("Tapped")},
             0, 0, 0, true},
            {QStringLiteral("clearanceFit"), QStringLiteral("ISO 273 Fit"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Normal"), 1), 0, 2, 1,
             {QStringLiteral("Close"), QStringLiteral("Normal"), QStringLiteral("Loose")},
             0, 0, 0, true},
            {QStringLiteral("positionMode"), QStringLiteral("Position Mode"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("LegacyWorldPoints"), 0), 0, 3, 1,
             {QStringLiteral("LegacyWorldPoints"), QStringLiteral("FaceUV"),
              QStringLiteral("FaceTwoEdgeOffset"), QStringLiteral("PositionSketch2D")},
             0, 0, 0, false},
            {QStringLiteral("hostFaceRef"), QStringLiteral("Host Face"), ParamKind::TopoRefSlot,
             ParamValue::fromTopoRef({}), 0, 0, 0, {}, TopoPickMask::PlanarFace, 0, 1, false},
            {QStringLiteral("positionSketchId"), QStringLiteral("Position Sketch"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::Sketch, 0, 1, false},
            {QStringLiteral("edgeDist1Mm"), QStringLiteral("Edge Dist 1"), ParamKind::LengthMm,
             ParamValue::fromLength(15.0), 0.1, 10000.0, 1.0, {}, 0, 0, 0, false},
            {QStringLiteral("edgeDist2Mm"), QStringLiteral("Edge Dist 2"), ParamKind::LengthMm,
             ParamValue::fromLength(15.0), 0.1, 10000.0, 1.0, {}, 0, 0, 0, false},
            {QStringLiteral("depthMm"), QStringLiteral("Hole Depth"), ParamKind::LengthMm,
             ParamValue::fromLength(20.0), 0.1, 10000.0, 1.0, {}, 0, 0, 0, true},
            {QStringLiteral("throughAll"), QStringLiteral("Through All"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("entryPointsWorld"), QStringLiteral("Entry Points"), ParamKind::Vec3ListMm,
             ParamValue::fromVec3List({Eigen::Vector3d::Zero()}), 0, 1e9, 1, {}, 0, 1, 128, false},
            {QStringLiteral("holeAxis"), QStringLiteral("Hole Axis"), ParamKind::Vec3Mm,
             ParamValue::fromVec3({0.0, 0.0, -1.0}), -1.0, 1.0, 0.1, {}, 0, 0, 0, false},
            {QStringLiteral("customDiameterMm"), QStringLiteral("Custom Diameter"), ParamKind::LengthMm,
             ParamValue::fromLength(0.0), 0.0, 1000.0, 0.5, {}, 0, 0, 0, false},
            {QStringLiteral("socketLengthMm"), QStringLiteral("Socket Length"), ParamKind::LengthMm,
             ParamValue::fromLength(50.0), 1.0, 500.0, 5.0, {}, 0, 0, 0, false}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.hole_wizard"); }
    QString modelTypeName() const override { return QStringLiteral("HoleWizardFeature"); }
    QString displayName() const override { return QStringLiteral("Hole Wizard"); }
    QString iconName() const override { return QStringLiteral("hole_wizard"); }
    bool isCutFeature() const override { return true; }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<HoleWizardFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        if (!ctx.partDocument || !ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1)))
            return ParamValidation::fail(QStringLiteral("ERR_MISSING_TARGET_BODY"), QStringLiteral("HoleWizard requires a valid targetBodyId."));
        if (!bag.boolOr(QStringLiteral("throughAll"), false) && bag.lengthOr(QStringLiteral("depthMm"), 20.0) <= 0.05)
            return ParamValidation::fail(QStringLiteral("ERR_INVALID_DEPTH"), QStringLiteral("HoleWizard depthMm must be > 0.05 mm."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* hw = dynamic_cast<HoleWizardFeature*>(&feat);
        if (!hw || !ctx.partDocument) return false;
        if (auto* tb = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("targetBodyId"), -1))) hw->setTargetBody(tb);
        if (bag.contains(QStringLiteral("boltSize"))) hw->setBoltSize(bag.stringOr(QStringLiteral("boltSize"), hw->boltSize()));
        const QString ht = bag.stringOr(QStringLiteral("holeType"), QStringLiteral("Simple"));
        if (ht == QLatin1String("Counterbore")) hw->setHoleType(HoleType::Counterbore);
        else if (ht == QLatin1String("Countersink")) hw->setHoleType(HoleType::Countersink);
        else if (ht == QLatin1String("Tapped")) hw->setHoleType(HoleType::Tapped);
        else hw->setHoleType(HoleType::Simple);
        if (bag.contains(QStringLiteral("clearanceFit"))) {
            HoleClearanceFit fit = HoleClearanceFit::Normal;
            if (HoleWizardHostOps::parseClearanceFit(bag.stringOr(QStringLiteral("clearanceFit"), QStringLiteral("Normal")), fit)) {
                hw->setClearanceFit(fit);
            }
        }
        if (bag.contains(QStringLiteral("positionMode"))) {
            HolePositionMode pm = HolePositionMode::LegacyWorldPoints;
            if (HoleWizardHostOps::parsePositionMode(bag.stringOr(QStringLiteral("positionMode"), QString()), pm)) {
                hw->setPositionMode(pm);
            }
        }
        if (bag.contains(QStringLiteral("hostFaceRef"))) {
            HoleHostSupport hs = hw->hostSupport();
            hs.hostFaceRef = bag.topoRefOr(QStringLiteral("hostFaceRef"));
            hs.valid = hs.hostFaceRef.isValidRef();
            hw->setHostSupport(hs);
        }
        if (bag.contains(QStringLiteral("positionSketchId"))) {
            if (auto* psk = ctx.partDocument->sketch(bag.objectRefOr(QStringLiteral("positionSketchId"), -1))) {
                hw->setPositionSketch(psk);
            }
        }
        if (hw->twoEdgeOffset().has_value() &&
            (bag.contains(QStringLiteral("edgeDist1Mm")) || bag.contains(QStringLiteral("edgeDist2Mm")))) {
            auto ec = *hw->twoEdgeOffset();
            ec.dist1Mm = bag.lengthOr(QStringLiteral("edgeDist1Mm"), ec.dist1Mm);
            ec.dist2Mm = bag.lengthOr(QStringLiteral("edgeDist2Mm"), ec.dist2Mm);
            hw->setTwoEdgeOffset(ec);
        }
        hw->setDepth(bag.lengthOr(QStringLiteral("depthMm"), hw->depth()));
        hw->setThroughAll(bag.boolOr(QStringLiteral("throughAll"), hw->isThroughAll()));
        if (bag.contains(QStringLiteral("entryPointsWorld"))) {
            const auto pts = bag.vec3ListOr(QStringLiteral("entryPointsWorld"));
            if (!pts.empty()) hw->setEntryPoints(pts);
        }
        if (bag.contains(QStringLiteral("holeAxis"))) hw->setHoleAxis(bag.vec3Or(QStringLiteral("holeAxis"), hw->holeAxis()));
        hw->setCustomDiameter(bag.lengthOr(QStringLiteral("customDiameterMm"), hw->customDiameter()));
        hw->setSocketLength(bag.lengthOr(QStringLiteral("socketLengthMm"), hw->socketLength()));
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* hw = dynamic_cast<const HoleWizardFeature*>(&feat);
        if (!hw) return b;
        b.setObjectRef(QStringLiteral("targetBodyId"), hw->targetBody() ? hw->targetBody()->id() : -1);
        int bIdx = 3;
        const auto& cat = metricBoltCatalog();
        for (std::size_t i = 0; i < cat.size(); ++i) {
            if (hw->boltSize().compare(QLatin1String(cat[i].name), Qt::CaseInsensitive) == 0) bIdx = static_cast<int>(i);
        }
        b.setEnum(QStringLiteral("boltSize"), hw->boltSize(), bIdx);
        const int htIdx = static_cast<int>(hw->holeType());
        const QString htStr = htIdx == 1 ? QStringLiteral("Counterbore")
                            : (htIdx == 2 ? QStringLiteral("Countersink")
                            : (htIdx == 3 ? QStringLiteral("Tapped") : QStringLiteral("Simple")));
        b.setEnum(QStringLiteral("holeType"), htStr, htIdx);
        b.setEnum(QStringLiteral("clearanceFit"),
                  HoleWizardHostOps::clearanceFitToString(hw->clearanceFit()),
                  static_cast<int>(hw->clearanceFit()));
        b.setEnum(QStringLiteral("positionMode"),
                  HoleWizardHostOps::positionModeToString(hw->positionMode()),
                  static_cast<int>(hw->positionMode()));
        if (hw->hostSupport().valid) {
            b.setTopoRef(QStringLiteral("hostFaceRef"), hw->hostSupport().hostFaceRef);
        }
        if (hw->positionSketch()) {
            b.setObjectRef(QStringLiteral("positionSketchId"), hw->positionSketch()->id());
        }
        if (hw->twoEdgeOffset().has_value()) {
            b.setLength(QStringLiteral("edgeDist1Mm"), hw->twoEdgeOffset()->dist1Mm);
            b.setLength(QStringLiteral("edgeDist2Mm"), hw->twoEdgeOffset()->dist2Mm);
        }
        b.setLength(QStringLiteral("depthMm"), hw->depth());
        b.setBool(QStringLiteral("throughAll"), hw->isThroughAll());
        b.setVec3List(QStringLiteral("entryPointsWorld"), hw->entryPoints());
        b.setVec3(QStringLiteral("holeAxis"), hw->holeAxis());
        b.setLength(QStringLiteral("customDiameterMm"), hw->customDiameter());
        b.setLength(QStringLiteral("socketLengthMm"), hw->socketLength());
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

class BooleanFeatureDef final : public FeatureDefBase {
public:
    BooleanFeatureDef()
    {
        m_specs = {
            {QStringLiteral("firstShapeId"), QStringLiteral("Base Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 1, 1, false},
            {QStringLiteral("secondShapeId"), QStringLiteral("Tool Body"), ParamKind::ObjectIdRef,
             ParamValue::fromObjectRef(-1), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 0, 1, false},
            {QStringLiteral("extraToolFeatureIds"), QStringLiteral("Extra Tool Bodies"), ParamKind::ObjectIdList,
             ParamValue::fromObjectList({}), 0, 1e9, 1, {}, TopoPickMask::SolidBody, 0, 32, false},
            {QStringLiteral("keepToolBodies"), QStringLiteral("Keep Tool Bodies"), ParamKind::Boolean,
             ParamValue::fromBool(false), 0, 1, 1, {}, 0, 0, 0, true},
            {QStringLiteral("booleanType"), QStringLiteral("Operation"), ParamKind::EnumChoice,
             ParamValue::fromEnum(QStringLiteral("Union"), 0), 0, 2, 1,
             {QStringLiteral("Union"), QStringLiteral("Cut"), QStringLiteral("Intersection")}, 0, 0, 0, true}
        };
    }
    QString typeId() const override { return QStringLiteral("solid.boolean"); }
    QString modelTypeName() const override { return QStringLiteral("BooleanFeature"); }
    QString displayName() const override { return QStringLiteral("Combine Bodies"); }
    QString iconName() const override { return QStringLiteral("combine_bodies"); }
    const std::vector<ParamSpec>& paramSpecs() const override { return m_specs; }
    std::unique_ptr<IFeature> createInstance(int objectId) const override { return std::make_unique<BooleanFeature>(objectId); }

    ParamValidation validate(const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        const int a = bag.objectRefOr(QStringLiteral("firstShapeId"), -1);
        const int b = bag.objectRefOr(QStringLiteral("secondShapeId"), -1);
        const auto extras = bag.objectListOr(QStringLiteral("extraToolFeatureIds"));
        const bool hasExternal = bag.boolOr(QStringLiteral("hasExternalTools"), false) ||
                                 !bag.stringOr(QStringLiteral("externalToolBrepsZ")).trimmed().isEmpty();
        if (!ctx.partDocument || !ctx.partDocument->feature(a))
            return ParamValidation::fail(QStringLiteral("ERR_BOOLEAN_BODIES"), QStringLiteral("Combine requires a valid main body feature."));
        if (b >= 0 && (!ctx.partDocument->feature(b) || a == b))
            return ParamValidation::fail(QStringLiteral("ERR_BOOLEAN_BODIES"), QStringLiteral("Combine requires distinct valid body features."));
        if (b < 0 && extras.empty() && !hasExternal)
            return ParamValidation::fail(QStringLiteral("ERR_BOOLEAN_BODIES"), QStringLiteral("Combine requires at least one tool body or tube."));
        return ParamValidation::pass();
    }

    bool applyParamsImpl(IFeature& feat, const ParamBag& bag, const CadWorkspaceContext& ctx) const override
    {
        auto* bf = dynamic_cast<BooleanFeature*>(&feat);
        if (!bf || !ctx.partDocument) return false;
        if (auto* s1 = ctx.partDocument->feature(bag.objectRefOr(QStringLiteral("firstShapeId"), -1))) bf->setFirstShape(s1);
        if (bag.contains(QStringLiteral("secondShapeId"))) {
            const int id2 = bag.objectRefOr(QStringLiteral("secondShapeId"), -1);
            bf->setSecondShape(id2 >= 0 ? ctx.partDocument->feature(id2) : nullptr);
        }
        if (bag.contains(QStringLiteral("extraToolFeatureIds"))) {
            std::vector<IFeature*> extras;
            for (int eid : bag.objectListOr(QStringLiteral("extraToolFeatureIds"))) {
                if (auto* ef = ctx.partDocument->feature(eid)) extras.push_back(ef);
            }
            bf->setExtraToolShapes(extras);
        }
        bf->setKeepToolBodies(bag.boolOr(QStringLiteral("keepToolBodies"), bf->keepToolBodies()));
        if (bag.contains(QStringLiteral("externalToolBrepsZ"))) {
            const QString packed = bag.stringOr(QStringLiteral("externalToolBrepsZ"));
            std::vector<TopoDS_Shape> extShapes;
            for (const QString& token : packed.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                TopoDS_Shape s;
                if (decodeInlineBrepSolid(QJsonValue(token), QStringLiteral("booleanExtTool"), s, nullptr) && !s.IsNull()) {
                    extShapes.push_back(std::move(s));
                }
            }
            const auto extTubeIds = bag.objectListOr(QStringLiteral("externalTubeMemberIds"));
            bf->setExternalToolShapes(extShapes, extTubeIds);
        }
        const QString op = bag.stringOr(QStringLiteral("booleanType"), QStringLiteral("Union"));
        if (op == QLatin1String("Cut")) bf->setBooleanType(BooleanType::Cut);
        else if (op == QLatin1String("Intersection")) bf->setBooleanType(BooleanType::Intersection);
        else bf->setBooleanType(BooleanType::Union);
        return true;
    }

    ParamBag extractParamsImpl(const IFeature& feat) const override
    {
        ParamBag b;
        const auto* bf = dynamic_cast<const BooleanFeature*>(&feat);
        if (!bf) return b;
        b.setObjectRef(QStringLiteral("firstShapeId"), bf->firstShape() ? bf->firstShape()->id() : -1);
        b.setObjectRef(QStringLiteral("secondShapeId"), bf->secondShape() ? bf->secondShape()->id() : -1);
        std::vector<int> extraIds;
        for (const IFeature* ef : bf->extraToolShapes()) {
            if (ef) extraIds.push_back(ef->id());
        }
        b.setObjectList(QStringLiteral("extraToolFeatureIds"), extraIds);
        b.setBool(QStringLiteral("keepToolBodies"), bf->keepToolBodies());
        b.setBool(QStringLiteral("hasExternalTools"), !bf->externalToolShapes().empty());
        const int idx = static_cast<int>(bf->booleanType());
        b.setEnum(QStringLiteral("booleanType"),
                  idx == 1 ? QStringLiteral("Cut") : (idx == 2 ? QStringLiteral("Intersection") : QStringLiteral("Union")),
                  idx);
        return b;
    }

private:
    std::vector<ParamSpec> m_specs;
};

} // namespace

void registerEdgeHoleAndBooleanFeatureDefs(FeatureRegistry& reg)
{
    reg.registerDefinition(std::make_unique<FilletFeatureDef>());
    reg.registerDefinition(std::make_unique<ChamferFeatureDef>());
    reg.registerDefinition(std::make_unique<HoleWizardFeatureDef>());
    reg.registerDefinition(std::make_unique<BooleanFeatureDef>());
}

} // namespace TubeCAD::Model::detail
