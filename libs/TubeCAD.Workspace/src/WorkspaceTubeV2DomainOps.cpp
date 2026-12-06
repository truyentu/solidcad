// libs/TubeCAD.Workspace/src/WorkspaceTubeV2DomainOps.cpp
// Layer 2 reversible Tube/Weldments v2 ops: sketch_chain, tab_and_slot, corner_gusset v2, welding_jig, end_cap v2.
#include "WorkspaceTubeV2DomainOps.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TabAndSlotAutoFrame.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>

#include <Eigen/Geometry>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace::detail {

namespace {

TubeCore::TubeRole parseRole(const QString& s)
{
    if (s.compare(QLatin1String("MainHoop"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::MainHoop;
    if (s.compare(QLatin1String("APillarHalo"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::APillarHalo;
    if (s.compare(QLatin1String("DoorBar"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::DoorBar;
    if (s.compare(QLatin1String("CrossBar"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::CrossBar;
    if (s.compare(QLatin1String("GussetBrace"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::GussetBrace;
    return TubeCore::TubeRole::Custom;
}

int parseTubeRef(const Model::ParamBag& bag, const QString& key, int fallback = -1)
{
    const auto* pv = bag.find(key);
    if (!pv) return fallback;
    if ((pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) && pv->intVal > 0) {
        return pv->intVal;
    }
    QString s = pv->stringVal.trimmed();
    if (s.startsWith(QLatin1Char('T'), Qt::CaseInsensitive)) s = s.mid(1);
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : fallback;
}

Model::IFeature* findSolidFeatureByIdOrBody(Model::PartDocument& doc, int id)
{
    if (id <= 0) return nullptr;
    if (auto* f = doc.feature(id)) return f;
    if (const auto* b = doc.bodyRegistry().findBody(id)) {
        const int fid = (b->lastFeatureId > 0) ? b->lastFeatureId : b->sourceFeatureId;
        if (auto* f = doc.feature(fid)) return f;
    }
    return nullptr;
}

int addImportedSolid(Model::PartDocument& doc, const TopoDS_Shape& shape, const QString& name)
{
    auto imp = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    imp->setName(name);
    imp->setImportedShape(shape);
    const int fid = imp->id();
    doc.addFeature(std::move(imp));
    doc.recompute();
    return fid;
}

void applyTubeSlotCutAndRecord(TubeCore::TubeFrameAssembly& tubes,
                               int tubeId,
                               const TopoDS_Shape& slotTool,
                               const QString& label)
{
    TubeCore::TubeFrameMember* tm = tubes.member(tubeId);
    if (!tm || tm->activeShape().IsNull() || slotTool.IsNull()) return;
    try {
        BRepAlgoAPI_Cut cutter(tm->activeShape(), slotTool);
        cutter.SetFuzzyValue(1e-4);
        cutter.Build();
        if (cutter.IsDone() && !cutter.Shape().IsNull() &&
            TopExp_Explorer(cutter.Shape(), TopAbs_SOLID).More() &&
            BRepCheck_Analyzer(cutter.Shape()).IsValid() == Standard_True) {
            tubes.setNotchedShape(tubeId, cutter.Shape());
            TubeCore::TubeSlotCutSpec sc;
            sc.targetMemberId = tubeId;
            sc.label = label;
            sc.slotToolShape = slotTool;
            sc.valid = true;
            tubes.addSlotCut(sc);
        }
    } catch (const Standard_Failure&) {
    }
}

} // namespace

TubeCore::TubeSectionProfile parseTubeSectionProfile(const QString& s)
{
    const QString k = s.trimmed();
    if (k.compare(QLatin1String("SHS"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("SquareShs"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("SquareBox"), Qt::CaseInsensitive) == 0) {
        return TubeCore::TubeSectionProfile::SquareShs;
    }
    if (k.compare(QLatin1String("RHS"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("RectangularRhs"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("RectRhs"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("RectBox"), Qt::CaseInsensitive) == 0) {
        return TubeCore::TubeSectionProfile::RectangularRhs;
    }
    return TubeCore::TubeSectionProfile::RoundChs;
}

TubeCore::ProfileAlignment parseProfileAlignment(const QString& s)
{
    const QString k = s.trimmed();
    if (k.compare(QLatin1String("Top"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("TopFlush"), Qt::CaseInsensitive) == 0) return TubeCore::ProfileAlignment::TopFlush;
    if (k.compare(QLatin1String("Bottom"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("BottomFlush"), Qt::CaseInsensitive) == 0) return TubeCore::ProfileAlignment::BottomFlush;
    if (k.compare(QLatin1String("Left"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("LeftFlush"), Qt::CaseInsensitive) == 0) return TubeCore::ProfileAlignment::LeftFlush;
    if (k.compare(QLatin1String("Right"), Qt::CaseInsensitive) == 0 ||
        k.compare(QLatin1String("RightFlush"), Qt::CaseInsensitive) == 0) return TubeCore::ProfileAlignment::RightFlush;
    return TubeCore::ProfileAlignment::Center;
}

bool executeTubeV2DomainOp(CadWorkspaceDocument& ws,
                           const QString& domainTypeId,
                           const QString& name,
                           Model::ParamBag& bag,
                           std::vector<int>& outCreatedPartFeatureIds,
                           QString* errorOut,
                           bool& outHandled)
{
    outHandled = false;
    auto& tubes = ws.tubeAssembly();
    auto& doc = ws.partDocument();

    // 1. tube.sketch_chain (Stage B-4 Sketch Chain Miter / Butt)
    if (domainTypeId == QLatin1String("tube.sketch_chain")) {
        outHandled = true;
        const int skId = bag.objectRefOr(QStringLiteral("sketchId"), bag.intOr(QStringLiteral("sketchId"), -1));
        const Model::Sketch* sk = doc.sketch(skId);
        if (!sk) {
            if (errorOut) *errorOut = QStringLiteral("tube.sketch_chain requires valid sketchId (%1)").arg(skId);
            return false;
        }
        const auto segs = TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(*sk);
        if (segs.empty()) {
            if (errorOut) *errorOut = QStringLiteral("tube.sketch_chain found no non-construction line segments in Sketch %1").arg(skId);
            return false;
        }
        TubeCore::CutWeldMemberSpec tpl;
        tpl.role = parseRole(bag.stringOr(QStringLiteral("role"), QStringLiteral("CrossBar")));
        tpl.outerDiameterMm = bag.lengthOr(QStringLiteral("outerDiameterMm"), 38.0);
        tpl.wallThicknessMm = bag.lengthOr(QStringLiteral("wallThicknessMm"), 2.5);
        tpl.sectionProfile = parseTubeSectionProfile(bag.stringOr(QStringLiteral("sectionProfile"), QStringLiteral("Round")));
        tpl.sectionWidthMm = bag.lengthOr(QStringLiteral("sectionWidthMm"), tpl.outerDiameterMm);
        tpl.sectionHeightMm = bag.lengthOr(QStringLiteral("sectionHeightMm"), tpl.sectionWidthMm);
        if (tpl.sectionProfile == TubeCore::TubeSectionProfile::SquareShs) tpl.sectionHeightMm = tpl.sectionWidthMm;
        if (tpl.sectionProfile != TubeCore::TubeSectionProfile::RoundChs) {
            tpl.outerDiameterMm = std::min(tpl.sectionWidthMm, tpl.sectionHeightMm);
        }
        tpl.cornerRadiusMm = bag.lengthOr(QStringLiteral("cornerRadiusMm"), 0.0);
        tpl.alignment = parseProfileAlignment(bag.stringOr(QStringLiteral("alignment"), QStringLiteral("Center")));
        tpl.rotationDeg = bag.angleOr(QStringLiteral("rotationDeg"), 0.0);
        if (bag.contains(QStringLiteral("refUpHint"))) {
            tpl.refUpHint = bag.vec3Or(QStringLiteral("refUpHint"), Eigen::Vector3d::UnitZ());
        }

        const QString jm = bag.stringOr(QStringLiteral("jointMode"), QStringLiteral("Miter"));
        TubeCore::StructuralCornerMode cmode = TubeCore::StructuralCornerMode::Miter;
        if (jm.compare(QLatin1String("ButtFirst"), Qt::CaseInsensitive) == 0 ||
            jm.compare(QLatin1String("Butt"), Qt::CaseInsensitive) == 0) cmode = TubeCore::StructuralCornerMode::ButtFirst;
        else if (jm.compare(QLatin1String("ButtSecond"), Qt::CaseInsensitive) == 0) cmode = TubeCore::StructuralCornerMode::ButtSecond;

        std::vector<TubeCore::StructuralMemberResult> results;
        QString buildErr;
        if (!TubeCore::TubeSectionProfileBuilder::buildStructuralGroup(segs, tpl, cmode, results, buildErr) || results.empty()) {
            if (errorOut) *errorOut = buildErr.isEmpty() ? QStringLiteral("buildStructuralGroup failed") : buildErr;
            return false;
        }
        const QString prefix = name.isEmpty() ? bag.stringOr(QStringLiteral("namePrefix"), QStringLiteral("ChainTube")) : name;
        std::vector<int> createdIds;
        createdIds.reserve(results.size());
        for (std::size_t i = 0; i < results.size(); ++i) {
            auto spec = results[i].spec;
            spec.name = QStringLiteral("%1_%2").arg(prefix).arg(i + 1);
            const int mid = tubes.addCutWeldMember(spec, errorOut);
            if (mid <= 0) return false;
            if (results[i].wasTrimmed && !results[i].trimmedShape.IsNull()) {
                tubes.setNotchedShape(mid, results[i].trimmedShape);
            }
            createdIds.push_back(mid);
        }
        // Record parametric NotchJointSpecs between meeting chain members (E13 / B4-05)
        for (std::size_t i = 0; i < createdIds.size(); ++i) {
            for (std::size_t j = i + 1; j < createdIds.size(); ++j) {
                const auto* ma = tubes.member(createdIds[i]);
                const auto* mb = tubes.member(createdIds[j]);
                if (!ma || !mb) continue;
                const Eigen::Vector3d ptsA[2] = {ma->cutWeldSpec.startPoint, ma->cutWeldSpec.endPoint};
                const Eigen::Vector3d ptsB[2] = {mb->cutWeldSpec.startPoint, mb->cutWeldSpec.endPoint};
                for (const auto& pa : ptsA) {
                    for (const auto& pb : ptsB) {
                        if ((pa - pb).norm() <= 1.0) {
                            TubeCore::NotchJointSpec js;
                            js.branchMemberId = ma->id;
                            js.headerMemberId = mb->id;
                            js.mode = (cmode == TubeCore::StructuralCornerMode::Miter)
                                ? TubeCore::NotchJointMode::Miter : TubeCore::NotchJointMode::CopeLaserOd;
                            js.weldGapMm = 0.0;
                            js.valid = true;
                            js.junctionPointWorld = 0.5 * (pa + pb);
                            js.diagnostic = QStringLiteral("SketchChain %1").arg(jm);
                            tubes.addOrUpdateNotchJoint(js);
                        }
                    }
                }
            }
        }
        bag.setObjectList(QStringLiteral("assignedMemberIds"), createdIds);
        return true;
    }

    // 2. tube.tab_and_slot (Standalone Tab & Slot via BooleanFeature -> keeps FeatureRegistry == 17!)
    if (domainTypeId == QLatin1String("tube.tab_and_slot")) {
        outHandled = true;
        const int plateId = bag.objectRefOr(QStringLiteral("plateBodyId"), bag.intOr(QStringLiteral("plateBodyId"), -1));
        Model::IFeature* plateFeat = findSolidFeatureByIdOrBody(doc, plateId);
        if (!plateFeat || !plateFeat->hasShape()) {
            if (errorOut) *errorOut = QStringLiteral("tube.tab_and_slot requires valid plateBodyId (%1)").arg(plateId);
            return false;
        }
        const int recvTubeId = parseTubeRef(bag, QStringLiteral("receiverTubeId"), -1);
        const int recvBodyId = bag.objectRefOr(QStringLiteral("receiverBodyId"), bag.intOr(QStringLiteral("receiverBodyId"), -1));
        TopoDS_Shape recvShape;
        Model::IFeature* recvSolidFeat = nullptr;
        if (recvTubeId > 0) {
            const auto* tm = tubes.member(recvTubeId);
            if (!tm || tm->activeShape().IsNull()) {
                if (errorOut) *errorOut = QStringLiteral("tube.tab_and_slot receiverTubeId %1 not found").arg(recvTubeId);
                return false;
            }
            recvShape = tm->activeShape();
        } else {
            recvSolidFeat = findSolidFeatureByIdOrBody(doc, recvBodyId);
            if (!recvSolidFeat || !recvSolidFeat->hasShape()) {
                if (errorOut) *errorOut = QStringLiteral("tube.tab_and_slot requires valid receiverTubeId or receiverBodyId");
                return false;
            }
            recvShape = recvSolidFeat->shape();
        }

        TubeCore::TabAndSlotAutoSpec spec;
        spec.tabCount = std::clamp(bag.intOr(QStringLiteral("tabCount"), 2), 1, 6);
        spec.tabWidthMm = bag.lengthOr(QStringLiteral("tabWidthMm"), 18.0);
        spec.tabDepthMm = bag.lengthOr(QStringLiteral("tabDepthMm"), 3.0);
        spec.fitClearanceMm = bag.lengthOr(QStringLiteral("fitClearanceMm"), 0.10);
        spec.endInsetMm = bag.lengthOr(QStringLiteral("endInsetMm"), 8.0);

        Eigen::Vector3d hintPt;
        const Eigen::Vector3d* hintPtr = nullptr;
        if (bag.contains(QStringLiteral("hintPoint"))) {
            hintPt = bag.vec3Or(QStringLiteral("hintPoint"), Eigen::Vector3d::Zero());
            hintPtr = &hintPt;
        }
        const auto res = TubeCore::TabAndSlotAutoFrame::buildAutoTabAndSlots(plateFeat->shape(), recvShape, spec, hintPtr);
        if (!res.success || res.combinedTabToolShape.IsNull() || res.combinedSlotToolShape.IsNull()) {
            if (errorOut) *errorOut = res.message.isEmpty() ? res.errorCode : res.message;
            return false;
        }

        auto addTabsFeat = std::make_unique<Model::BooleanFeature>(doc.nextObjectId());
        addTabsFeat->setName(name.isEmpty() ? QStringLiteral("TabAndSlot_Tabs") : name);
        addTabsFeat->setBooleanType(Model::BooleanType::Union);
        addTabsFeat->setFirstShape(plateFeat);
        addTabsFeat->setExternalToolShapes({res.combinedTabToolShape}, {}, {QStringLiteral("TabTool")});
        const int tabFid = addTabsFeat->id();
        doc.addFeature(std::move(addTabsFeat));
        outCreatedPartFeatureIds.push_back(tabFid);

        if (recvTubeId > 0) {
            doc.recompute();
            applyTubeSlotCutAndRecord(tubes, recvTubeId, res.combinedSlotToolShape,
                                      name.isEmpty() ? QStringLiteral("TabAndSlot") : name);
        } else if (recvSolidFeat) {
            auto cutSlotsFeat = std::make_unique<Model::BooleanFeature>(doc.nextObjectId());
            cutSlotsFeat->setName((name.isEmpty() ? QStringLiteral("TabAndSlot") : name) + QStringLiteral("_Slots"));
            cutSlotsFeat->setBooleanType(Model::BooleanType::Cut);
            cutSlotsFeat->setFirstShape(recvSolidFeat);
            cutSlotsFeat->setExternalToolShapes({res.combinedSlotToolShape}, {}, {QStringLiteral("SlotTool")});
            const int slotFid = cutSlotsFeat->id();
            doc.addFeature(std::move(cutSlotsFeat));
            outCreatedPartFeatureIds.push_back(slotFid);
            doc.recompute();
        }
        return true;
    }

    // 3. tube.corner_gusset v2 (chamferNoseMm, directionalHalfExtentMm, TubeA/TubeB/Both + TubeSlotCutSpec)
    if (domainTypeId == QLatin1String("tube.corner_gusset")) {
        outHandled = true;
        const int idA = parseTubeRef(bag, QStringLiteral("tubeAId"));
        const int idB = parseTubeRef(bag, QStringLiteral("tubeBId"));
        const auto* ta = tubes.member(idA);
        const auto* tb = tubes.member(idB);
        if (!ta || !tb) {
            if (errorOut) *errorOut = QStringLiteral("tube.corner_gusset requires valid tubeAId and tubeBId");
            return false;
        }
        TubeCore::CornerGussetRequest req;
        req.legLengthMm = bag.lengthOr(QStringLiteral("legLengthMm"), 80.0);
        req.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), 4.0);
        req.weldGapMm = bag.lengthOr(QStringLiteral("weldGapMm"), 1.0);
        req.lighteningHoleDiaMm = bag.lengthOr(QStringLiteral("lighteningHoleDiaMm"), 0.0);
        req.flipLegA = bag.boolOr(QStringLiteral("flipLegA"), false);
        req.flipLegB = bag.boolOr(QStringLiteral("flipLegB"), false);
        req.chamferNoseMm = bag.lengthOr(QStringLiteral("chamferNoseMm"), 0.0);

        const auto gres = TubeCore::CornerGussetBuilder::buildCornerGusset(*ta, *tb, req);
        if (!gres.success || gres.gussetShape.IsNull()) {
            if (errorOut) *errorOut = gres.message.isEmpty() ? gres.errorCode : gres.message;
            return false;
        }

        TopoDS_Shape finalPlate = gres.gussetShape;
        if (bag.boolOr(QStringLiteral("applyTabSlot"), false)) {
            const QString targetS = bag.stringOr(QStringLiteral("tabTargetMode"), QStringLiteral("TubeA"));
            const bool doA = targetS.compare(QLatin1String("TubeB"), Qt::CaseInsensitive) != 0;
            const bool doB = targetS.compare(QLatin1String("TubeB"), Qt::CaseInsensitive) == 0 ||
                             targetS.compare(QLatin1String("Both"), Qt::CaseInsensitive) == 0;
            const double legMid = 0.5 * req.legLengthMm;
            const double sinAng = std::max(0.1, gres.dirA.cross(gres.dirB).norm());
            const Eigen::Vector3d mA = (gres.dirB - gres.dirB.dot(gres.dirA) * gres.dirA).normalized();
            const Eigen::Vector3d mB = (gres.dirA - gres.dirA.dot(gres.dirB) * gres.dirB).normalized();
            const double hA = ta->directionalHalfExtentMm(mA);
            const double hB = tb->directionalHalfExtentMm(mB);
            const double alpha0 = (hB + req.weldGapMm) / sinAng;
            const double beta0 = (hA + req.weldGapMm) / sinAng;
            const Eigen::Vector3d v0 = gres.junctionPoint + alpha0 * gres.dirA + beta0 * gres.dirB;

            auto applyOneLeg = [&](int tubeId, const TubeCore::TubeFrameMember& tm,
                                   const Eigen::Vector3d& legDir, const Eigen::Vector3d& intoDir) -> bool {
                TubeCore::TabAndSlotRequest tsReq;
                tsReq.contactPoint = v0 + legDir * legMid + intoDir * req.weldGapMm;
                tsReq.tabProtrudeDir = intoDir;
                tsReq.tabWidthDir = legDir;
                tsReq.tabWidthMm = bag.lengthOr(QStringLiteral("tabWidthMm"), 20.0);
                tsReq.tabDepthMm = bag.lengthOr(QStringLiteral("tabDepthMm"), std::min(2.5, tm.wallThicknessMm() * 0.85));
                tsReq.plateThicknessMm = req.thicknessMm;
                tsReq.fitClearanceMm = bag.lengthOr(QStringLiteral("fitClearanceMm"), 0.10);

                const auto tsRes = TubeCore::TabAndSlotBuilder::applyTabAndSlot(finalPlate, tm.activeShape(), tsReq);
                if (!tsRes.success) {
                    if (errorOut) *errorOut = tsRes.message.isEmpty() ? tsRes.errorCode : tsRes.message;
                    return false;
                }
                finalPlate = tsRes.tabbedPlateShape;
                tubes.setNotchedShape(tubeId, tsRes.slottedReceiverShape);
                if (!tsRes.slotToolShape.IsNull()) {
                    TubeCore::TubeSlotCutSpec sc;
                    sc.targetMemberId = tubeId;
                    sc.label = name.isEmpty() ? QStringLiteral("CornerGusset") : name;
                    sc.slotToolShape = tsRes.slotToolShape;
                    sc.valid = true;
                    tubes.addSlotCut(sc);
                }
                return true;
            };

            if (doA && !applyOneLeg(idA, *ta, gres.dirA, -mA)) return false;
            if (doB) {
                const auto* tbCur = tubes.member(idB);
                if (!tbCur || !applyOneLeg(idB, *tbCur, gres.dirB, -mB)) return false;
            }
        }

        const int fid = addImportedSolid(doc, finalPlate, name.isEmpty() ? QStringLiteral("CornerGusset") : name);
        outCreatedPartFeatureIds.push_back(fid);
        return true;
    }

    // 4. tube.welding_jig (FDM 3D-printable junction jig with Avoid Adjacent Gussets)
    if (domainTypeId == QLatin1String("tube.welding_jig")) {
        outHandled = true;
        const int idA = parseTubeRef(bag, QStringLiteral("tubeAId"));
        const int idB = parseTubeRef(bag, QStringLiteral("tubeBId"));
        const auto* ta = tubes.member(idA);
        const auto* tb = tubes.member(idB);
        if (!ta || !tb) {
            if (errorOut) *errorOut = QStringLiteral("tube.welding_jig requires valid tubeAId and tubeBId");
            return false;
        }
        TubeCore::WeldingJigRequest req;
        req.armLengthMm = bag.lengthOr(QStringLiteral("armLengthMm"), 40.0);
        req.wallThicknessMm = bag.lengthOr(QStringLiteral("wallThicknessMm"), 8.0);
        req.fdmClearanceMm = bag.lengthOr(QStringLiteral("fdmClearanceMm"), 0.30);
        req.openSlotAngleDeg = bag.angleOr(QStringLiteral("openSlotAngleDeg"), 110.0);
        req.avoidAdjacentSolids = bag.boolOr(QStringLiteral("avoidAdjacentSolids"), true);
        if (req.avoidAdjacentSolids) {
            for (const auto& b : doc.bodyRegistry().activeBodies()) {
                if (!b.shape.IsNull()) req.obstacleShapes.push_back(b.shape);
            }
        }
        const auto jres = TubeCore::WeldingJigStlBuilder::buildJunctionJig(*ta, *tb, req);
        if (!jres.success || jres.jigShape.IsNull()) {
            if (errorOut) *errorOut = jres.message.isEmpty() ? jres.errorCode : jres.message;
            return false;
        }
        const int fid = addImportedSolid(doc, jres.jigShape, name.isEmpty() ? QStringLiteral("WeldingJig") : name);
        outCreatedPartFeatureIds.push_back(fid);
        return true;
    }

    // 5. tube.end_cap v2 (Auto open-end detection + SHS/RHS box caps + optional inset)
    if (domainTypeId == QLatin1String("tube.end_cap")) {
        outHandled = true;
        const int tid = parseTubeRef(bag, QStringLiteral("tubeId"));
        const auto* tm = tubes.member(tid);
        if (!tm) {
            if (errorOut) *errorOut = QStringLiteral("tube.end_cap tubeId %1 not found").arg(tid);
            return false;
        }
        TubeCore::TubeEndCapRequest req;
        const QString endS = bag.stringOr(QStringLiteral("endSelect"), QStringLiteral("FinishEnd"));
        std::vector<TubeCore::TubeEndSelect> ends;
        if (endS.compare(QLatin1String("Auto"), Qt::CaseInsensitive) == 0) {
            ends.push_back(TubeCore::TubeEndCapBuilder::detectBestOpenEnd(*tm, tubes));
        } else if (endS.compare(QLatin1String("BothEnds"), Qt::CaseInsensitive) == 0 ||
                   endS.compare(QLatin1String("Both"), Qt::CaseInsensitive) == 0) {
            ends.push_back(TubeCore::TubeEndSelect::StartEnd);
            ends.push_back(TubeCore::TubeEndSelect::FinishEnd);
        } else if (endS.compare(QLatin1String("StartEnd"), Qt::CaseInsensitive) == 0 ||
                   endS.compare(QLatin1String("Start"), Qt::CaseInsensitive) == 0) {
            ends.push_back(TubeCore::TubeEndSelect::StartEnd);
        } else {
            ends.push_back(TubeCore::TubeEndSelect::FinishEnd);
        }
        const QString dirS = bag.stringOr(QStringLiteral("direction"), QStringLiteral("Outward"));
        if (dirS.compare(QLatin1String("Inward"), Qt::CaseInsensitive) == 0) req.direction = TubeCore::TubeCapDirection::Inward;
        else if (dirS.compare(QLatin1String("Internal"), Qt::CaseInsensitive) == 0) req.direction = TubeCore::TubeCapDirection::Internal;
        else req.direction = TubeCore::TubeCapDirection::Outward;
        req.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), 3.0);
        req.insetDistanceMm = bag.lengthOr(QStringLiteral("insetDistanceMm"), 3.0);
        req.useThicknessRatio = bag.boolOr(QStringLiteral("useThicknessRatio"), false);
        req.thicknessRatio = bag.lengthOr(QStringLiteral("thicknessRatio"), 0.5);
        req.explicitOffsetMm = bag.lengthOr(QStringLiteral("weldSetbackMm"), 1.5);

        for (std::size_t ei = 0; ei < ends.size(); ++ei) {
            req.endSelect = ends[ei];
            const auto cres = TubeCore::TubeEndCapBuilder::buildEndCap(*tm, req);
            if (!cres.success || cres.capShape.IsNull()) {
                if (errorOut) *errorOut = cres.message.isEmpty() ? cres.errorCode : cres.message;
                return false;
            }
            const QString capName = (ends.size() > 1)
                ? QStringLiteral("%1_%2").arg(name.isEmpty() ? QStringLiteral("TubeEndCap") : name).arg(ei + 1)
                : (name.isEmpty() ? QStringLiteral("TubeEndCap") : name);
            const int fid = addImportedSolid(doc, cres.capShape, capName);
            outCreatedPartFeatureIds.push_back(fid);
        }
        return true;
    }

    return false;
}

} // namespace TubeCAD::Workspace::detail
