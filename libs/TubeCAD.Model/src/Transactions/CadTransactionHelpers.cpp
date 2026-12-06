// libs/TubeCAD.Model/src/Transactions/CadTransactionHelpers.cpp
// Internal Sketch creation, sub-op patching & symbolic ID remapping helpers for CadTransactionExecutor (Layer 2).
#include "CadTransactionHelpers.h"

#include <TubeCAD/Model/Documents/PartHistoryOps.h>

#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

bool applySingleSketchSubOp(Sketch& sk, const SketchSubOp& sub)
{
    switch (sub.kind) {
        case SketchSubOpKind::AddConstraint:
            return sk.addConstraintRecord({0, sub.constraintType, sub.entity1Id, sub.entity2Id, sub.value}) > 0;
        case SketchSubOpKind::RemoveConstraint:
            return sk.removeConstraint(sub.targetId);
        case SketchSubOpKind::UpdateConstraintValue:
            return sk.updateConstraintValue(sub.targetId, sub.value);
        case SketchSubOpKind::AddSmartDimension:
            return (sub.entity2Id >= 0)
                ? (sk.addSmartDimension(sub.entity1Id, sub.entity2Id, sub.value) > 0)
                : (sk.addSmartDimension(sub.entity1Id, sub.value) > 0);
        case SketchSubOpKind::AddDiameterDimension:
            return sk.addDiameterDimension(sub.entity1Id, sub.value) > 0;
        case SketchSubOpKind::UpdateDimensionValue:
            return sk.updateDimensionValue(sub.targetId, sub.value);
        case SketchSubOpKind::RemoveDimension:
            return sk.removeDimension(sub.targetId);
        case SketchSubOpKind::MovePoint:
            sk.setPointPosition(sub.targetId, sub.value, sub.valueY);
            return true;
        case SketchSubOpKind::RemoveEntity:
            return sk.removeEntity(sub.targetId);
    }
    return false;
}

void markSketchAndDownstreamDirty(PartDocument& doc, int sketchId)
{
    if (Sketch* sk = doc.sketch(sketchId)) sk->setDirty(true);
    doc.markDirty(sketchId);
    for (int cid : PartHistoryOps::allDownstreamDependentsOf(doc, sketchId)) {
        if (IFeature* cf = doc.feature(cid)) cf->setDirty(true);
        if (Sketch* cs = doc.sketch(cid)) cs->setDirty(true);
        doc.markDirty(cid);
    }
}

void remapBagSymbolicIds(ParamBag& bag, const std::unordered_map<int, int>& symMap)
{
    if (symMap.empty()) return;
    std::vector<std::pair<QString, ParamValue>> updates;
    for (const auto& [k, pv] : bag.entries()) {
        if (pv.kind == ParamKind::ObjectIdRef && pv.intVal <= -100) {
            auto it = symMap.find(pv.intVal);
            if (it != symMap.end()) updates.emplace_back(k, ParamValue::fromObjectRef(it->second));
        } else if (pv.kind == ParamKind::ObjectIdList) {
            bool changed = false;
            std::vector<int> mapped = pv.intList;
            for (int& v : mapped) {
                if (v <= -100) {
                    auto it = symMap.find(v);
                    if (it != symMap.end()) { v = it->second; changed = true; }
                }
            }
            if (changed) {
                ParamValue copy = pv;
                copy.intList = std::move(mapped);
                updates.emplace_back(k, std::move(copy));
            }
        }
    }
    for (auto& [k, v] : updates) bag.set(k, std::move(v));
}

bool createAndPopulateSketch(PartDocument& doc, const CreateSketchOp& spec, QString* errorOut)
{
    Geometry::Plane pl = spec.plane;
    int resolvedRefPlaneId = spec.referencePlaneId;
    if (spec.supportKind.compare(QLatin1String("ReferencePlane"), Qt::CaseInsensitive) == 0) {
        const ReferencePlane* rp = nullptr;
        if (!spec.referencePlaneName.trimmed().isEmpty()) {
            const QString rn = spec.referencePlaneName.trimmed();
            if (rn.startsWith(QLatin1String("DatumPlane_"))) {
                rp = doc.referencePlane(rn.mid(11).toInt());
            }
            if (!rp) rp = doc.referencePlaneByName(rn);
            if (!rp) {
                if (rn.compare(QLatin1String("XY"), Qt::CaseInsensitive) == 0 ||
                    rn.compare(QLatin1String("Front"), Qt::CaseInsensitive) == 0) rp = doc.referencePlane(-1);
                else if (rn.compare(QLatin1String("XZ"), Qt::CaseInsensitive) == 0 ||
                         rn.compare(QLatin1String("Top"), Qt::CaseInsensitive) == 0) rp = doc.referencePlane(-2);
                else if (rn.compare(QLatin1String("YZ"), Qt::CaseInsensitive) == 0 ||
                         rn.compare(QLatin1String("Right"), Qt::CaseInsensitive) == 0) rp = doc.referencePlane(-3);
            }
        } else if (resolvedRefPlaneId != 0) {
            rp = doc.referencePlane(resolvedRefPlaneId);
        }
        if (!rp) {
            if (errorOut) *errorOut = QStringLiteral("ReferencePlane not found for Sketch '%1'").arg(spec.name);
            return false;
        }
        resolvedRefPlaneId = rp->id;
        pl = rp->plane;
    }

    Sketch* sk = doc.addSketchWithId(spec.sketchId, pl);
    if (!sk) {
        if (errorOut) *errorOut = QStringLiteral("Failed to allocate Sketch ID %1").arg(spec.sketchId);
        return false;
    }
    if (!spec.name.isEmpty()) sk->setName(spec.name);

    if (spec.supportKind.compare(QLatin1String("ReferencePlane"), Qt::CaseInsensitive) == 0 && resolvedRefPlaneId != 0) {
        doc.attachSketchToReferencePlane(spec.sketchId, resolvedRefPlaneId, spec.flipNormal);
    } else if (spec.supportKind.compare(QLatin1String("SolidFace"), Qt::CaseInsensitive) == 0 &&
               spec.hostFeatureId > 0 && spec.hostFaceRef.isValidRef()) {
        if (!doc.attachSketchToSolidFace(spec.sketchId, spec.hostFeatureId, spec.hostFaceRef, spec.flipNormal)) {
            if (errorOut) *errorOut = QStringLiteral("Failed to attach Sketch %1 to SolidFace").arg(spec.sketchId);
            return false;
        }
    }

    SketchStateSnapshot::restore(*sk, spec.initialSnapshot);
    doc.markDirty(spec.sketchId);
    doc.recompute();
    return true;
}

QString computeCombinedHash(const PartDocument& doc, const CadWorkspaceContext& ctx)
{
    QString h = CadTransactionExecutor::computeDocumentStateHash(doc);
    if (ctx.domainExecutor) {
        const QString extra = ctx.domainExecutor->computeExtraDomainHash();
        if (!extra.isEmpty()) h += extra;
    }
    return h;
}

} // namespace TubeCAD::Model::detail
