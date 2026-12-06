// libs/TubeCAD.Model/src/Transactions/CadTransactionExecutor.cpp
// Deterministic execution, real detach/restore undo & redo for CadTransaction AST (0 ghost features).
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include "CadTransactionHelpers.h"

#include <QUuid>

#include <algorithm>
#include <unordered_map>

namespace TubeCAD::Model {

namespace {

using detail::applySingleSketchSubOp;
using detail::computeCombinedHash;
using detail::createAndPopulateSketch;
using detail::markSketchAndDownstreamDirty;
using detail::remapBagSymbolicIds;

struct UndoStepRecord {
    enum class Kind {
        CreatedFeature, UpdatedParams, DeletedFeatures, Suppressed,
        RollbackIdx, PatchedSketch, CreatedDatumPlane, CreatedSketch, DomainOp
    };
    Kind kind = Kind::CreatedFeature;

    int createdFeatureId = -1;
    DetachedFeatureRecord detachedCreated;

    int updatedFeatureId = -1;
    ParamBag beforeParams;
    ParamBag afterParams;

    std::vector<int> deletedIdsOrdered;
    std::vector<DetachedFeatureRecord> detachedDeleted;

    int suppressFeatureId = -1;
    bool beforeSuppressed = false;
    bool afterSuppressed = false;

    int beforeRollback = -1;
    int afterRollback = -1;

    int sketchId = -1;
    SketchStateSnapshot beforeSketch;
    SketchStateSnapshot afterSketch;

    CreateDatumPlaneOp createdPlaneSpec;
    CreateSketchOp createdSketchSpec;
    std::unique_ptr<Sketch> detachedSketch;

    QJsonObject beforeDomainState;
    QJsonObject afterDomainState;
    std::vector<int> domainCreatedPartFeatIds;
    std::vector<DetachedFeatureRecord> domainDetachedFeats;
    std::vector<int> domainCreatedSketchIds;
    std::vector<std::unique_ptr<Sketch>> domainDetachedSketches;
};

} // namespace

struct ExecutedCadTransaction::Impl {
    bool valid = false;
    bool currentlyApplied = false;
    CadTransaction tx;
    QString hashBefore;
    QString hashAfter;
    std::vector<int> createdIds;
    std::vector<int> createdTubeIds;
    std::unordered_map<int, int> symbolicIdMap;
    std::vector<UndoStepRecord> steps;
};

ExecutedCadTransaction::ExecutedCadTransaction() : m_impl(std::make_unique<Impl>()) {}
ExecutedCadTransaction::~ExecutedCadTransaction() = default;
ExecutedCadTransaction::ExecutedCadTransaction(ExecutedCadTransaction&&) noexcept = default;
ExecutedCadTransaction& ExecutedCadTransaction::operator=(ExecutedCadTransaction&&) noexcept = default;

bool ExecutedCadTransaction::isValid() const noexcept { return m_impl && m_impl->valid; }
const CadTransaction& ExecutedCadTransaction::transaction() const noexcept { return m_impl->tx; }
const QString& ExecutedCadTransaction::stateHashBefore() const noexcept { return m_impl->hashBefore; }
const QString& ExecutedCadTransaction::stateHashAfter() const noexcept { return m_impl->hashAfter; }
const std::vector<int>& ExecutedCadTransaction::createdFeatureIds() const noexcept { return m_impl->createdIds; }
const std::vector<int>& ExecutedCadTransaction::createdTubeMemberIds() const noexcept { return m_impl->createdTubeIds; }
const std::unordered_map<int, int>& ExecutedCadTransaction::symbolicIdMap() const noexcept { return m_impl->symbolicIdMap; }

bool CadTransactionExecutor::execute(const CadTransaction& tx,
                                     CadWorkspaceContext& ctx,
                                     ExecutedCadTransaction& outExecuted,
                                     QString* errorOut)
{
    outExecuted = ExecutedCadTransaction{};
    if (!ctx.partDocument) {
        if (errorOut) *errorOut = QStringLiteral("ERR_NO_DOCUMENT");
        return false;
    }
    PartDocument& doc = *ctx.partDocument;

    auto& impl = *outExecuted.m_impl;
    impl.tx = tx;
    if (impl.tx.txId.isEmpty()) {
        impl.tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    impl.hashBefore = computeCombinedHash(doc, ctx);

    std::unordered_map<int, int> symbolicIdMap;

    for (std::size_t idx = 0; idx < impl.tx.ops.size(); ++idx) {
        CadOp& op = impl.tx.ops[idx];
        bool stepOk = false;

        std::visit([&](auto& item) {
            using T = std::decay_t<decltype(item)>;

            if constexpr (std::is_same_v<T, CreateFeatureOp>) {
                remapBagSymbolicIds(item.params, symbolicIdMap);
                const auto* def = FeatureRegistry::instance().findByTypeId(item.typeId);
                if (!def) {
                    if (errorOut) *errorOut = QStringLiteral("Unknown feature typeId '%1'").arg(item.typeId);
                    return;
                }
                const auto val = def->validate(item.params, ctx);
                if (!val.ok) {
                    if (errorOut) *errorOut = val.message.isEmpty() ? val.errorCode : val.message;
                    return;
                }
                const int symOrig = item.featureId;
                const int newId = (item.featureId > 0) ? item.featureId : doc.nextObjectId();
                if (doc.feature(newId) != nullptr || doc.sketch(newId) != nullptr) {
                    if (errorOut) *errorOut = QStringLiteral("Object ID %1 already exists").arg(newId);
                    return;
                }
                if (symOrig <= -100) symbolicIdMap[symOrig] = newId;
                item.featureId = newId;
                auto inst = def->createInstance(newId);
                if (!inst || !def->applyParams(*inst, item.params, ctx)) {
                    if (errorOut) *errorOut = QStringLiteral("Failed to apply params for '%1'").arg(item.typeId);
                    return;
                }
                if (!item.name.isEmpty()) inst->setName(item.name);
                doc.addFeature(std::move(inst));
                doc.recompute();

                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::CreatedFeature;
                step.createdFeatureId = newId;
                impl.steps.push_back(std::move(step));
                impl.createdIds.push_back(newId);
                stepOk = true;
            } else if constexpr (std::is_same_v<T, UpdateFeatureParamsOp>) {
                if (item.featureId <= -100 && symbolicIdMap.count(item.featureId)) item.featureId = symbolicIdMap[item.featureId];
                remapBagSymbolicIds(item.afterParams, symbolicIdMap);
                IFeature* feat = doc.feature(item.featureId);
                const auto* def = feat ? FeatureRegistry::instance().findByFeature(*feat) : nullptr;
                if (!feat || !def) {
                    if (errorOut) *errorOut = QStringLiteral("Feature %1 not found or unregistered").arg(item.featureId);
                    return;
                }
                const auto val = def->validate(item.afterParams, ctx);
                if (!val.ok) {
                    if (errorOut) *errorOut = val.message.isEmpty() ? val.errorCode : val.message;
                    return;
                }
                if (item.beforeParams.empty()) item.beforeParams = def->extractParams(*feat);

                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::UpdatedParams;
                step.updatedFeatureId = item.featureId;
                step.beforeParams = item.beforeParams;
                step.afterParams = item.afterParams;

                if (!def->applyParams(*feat, item.afterParams, ctx)) {
                    if (errorOut) *errorOut = QStringLiteral("Failed to update feature %1").arg(item.featureId);
                    return;
                }
                doc.markDirty(item.featureId);
                doc.recompute();
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, DeleteFeatureOp>) {
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::DeletedFeatures;
                step.deletedIdsOrdered = item.featureIds;
                for (int fid : item.featureIds) {
                    auto rec = doc.detachFeatureForUndo(fid);
                    if (rec.feature) step.detachedDeleted.push_back(std::move(rec));
                }
                doc.recompute();
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, SetSuppressedOp>) {
                IFeature* feat = doc.feature(item.featureId);
                if (!feat) {
                    if (errorOut) *errorOut = QStringLiteral("Feature %1 not found").arg(item.featureId);
                    return;
                }
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::Suppressed;
                step.suppressFeatureId = item.featureId;
                step.beforeSuppressed = feat->isSuppressed();
                step.afterSuppressed = item.afterSuppressed;
                item.beforeSuppressed = step.beforeSuppressed;
                feat->setSuppressed(item.afterSuppressed);
                doc.markDirty(item.featureId);
                doc.recompute();
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, SetRollbackIndexOp>) {
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::RollbackIdx;
                step.beforeRollback = doc.rollbackIndex();
                step.afterRollback = item.afterRollbackIndex;
                item.beforeRollbackIndex = step.beforeRollback;
                doc.setRollbackIndex(item.afterRollbackIndex);
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, PatchSketchOp>) {
                if (item.sketchId <= -100 && symbolicIdMap.count(item.sketchId)) item.sketchId = symbolicIdMap[item.sketchId];
                Sketch* sk = doc.sketch(item.sketchId);
                if (!sk) {
                    if (errorOut) *errorOut = QStringLiteral("Sketch %1 not found").arg(item.sketchId);
                    return;
                }
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::PatchedSketch;
                step.sketchId = item.sketchId;
                step.beforeSketch = item.beforeSnapshot.has_value() ? *item.beforeSnapshot : SketchStateSnapshot::capture(*sk);
                item.beforeSnapshot = step.beforeSketch;

                if (item.afterSnapshot.has_value()) {
                    SketchStateSnapshot::restore(*sk, *item.afterSnapshot);
                } else {
                    for (const auto& sub : item.subOps) {
                        if (!applySingleSketchSubOp(*sk, sub)) {
                            SketchStateSnapshot::restore(*sk, step.beforeSketch);
                            if (errorOut) *errorOut = QStringLiteral("SketchSubOp failed on Sketch %1").arg(item.sketchId);
                            return;
                        }
                    }
                    sk->solve();
                }
                step.afterSketch = SketchStateSnapshot::capture(*sk);
                item.afterSnapshot = step.afterSketch;
                markSketchAndDownstreamDirty(doc, item.sketchId);
                doc.recompute();
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, CreateDatumPlaneOp>) {
                const int symOrig = item.planeId;
                const int realId = (item.planeId > 0)
                    ? doc.addReferencePlaneWithId(item.planeId, item.name, item.plane, true)
                    : doc.addReferencePlane(item.name, item.plane);
                if (realId <= 0) {
                    if (errorOut) *errorOut = QStringLiteral("Failed to create DatumPlane '%1'").arg(item.name);
                    return;
                }
                if (symOrig <= -100) symbolicIdMap[symOrig] = realId;
                item.planeId = realId;
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::CreatedDatumPlane;
                step.createdPlaneSpec = item;
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, CreateSketchOp>) {
                if (item.referencePlaneId <= -100 && symbolicIdMap.count(item.referencePlaneId)) {
                    item.referencePlaneId = symbolicIdMap[item.referencePlaneId];
                }
                if (item.hostFeatureId <= -100 && symbolicIdMap.count(item.hostFeatureId)) {
                    item.hostFeatureId = symbolicIdMap[item.hostFeatureId];
                }
                const int symOrig = item.sketchId;
                const int newId = (item.sketchId > 0 && !doc.sketch(item.sketchId) && !doc.feature(item.sketchId))
                    ? item.sketchId
                    : doc.nextObjectId();
                if (symOrig <= -100) symbolicIdMap[symOrig] = newId;
                item.sketchId = newId;
                if (!createAndPopulateSketch(doc, item, errorOut)) return;

                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::CreatedSketch;
                step.createdSketchSpec = item;
                impl.steps.push_back(std::move(step));
                stepOk = true;
            } else if constexpr (std::is_same_v<T, WorkspaceDomainOp>) {
                if (!ctx.domainExecutor) {
                    if (errorOut) *errorOut = QStringLiteral("WorkspaceDomainOp '%1' requires a CadWorkspaceDocument context").arg(item.domainTypeId);
                    return;
                }
                remapBagSymbolicIds(item.params, symbolicIdMap);
                UndoStepRecord step;
                step.kind = UndoStepRecord::Kind::DomainOp;
                step.beforeDomainState = ctx.domainExecutor->captureDomainState();
                const int symId = item.params.intOr(QStringLiteral("symbolicMemberId"), 0);
                const int symPartId = item.params.intOr(QStringLiteral("symbolicPartId"), 0);
                const int symFeatId = item.params.intOr(QStringLiteral("symbolicFeatureId"), 0);
                if (!ctx.domainExecutor->executeDomainOp(item.domainTypeId, item.name, item.params, step.domainCreatedPartFeatIds, errorOut)) {
                    for (auto fit = step.domainCreatedPartFeatIds.rbegin(); fit != step.domainCreatedPartFeatIds.rend(); ++fit) {
                        (void)doc.detachFeatureForUndo(*fit);
                    }
                    const int leakedSkId = item.params.intOr(QStringLiteral("assignedSketchId"), -1);
                    if (leakedSkId > 0) (void)doc.detachSketchForUndo(leakedSkId);
                    ctx.domainExecutor->restoreDomainState(step.beforeDomainState);
                    doc.recompute();
                    return;
                }
                const int assignedSkId = item.params.intOr(QStringLiteral("assignedSketchId"), -1);
                if (assignedSkId > 0) step.domainCreatedSketchIds.push_back(assignedSkId);
                for (int sid : item.params.objectListOr(QStringLiteral("assignedSketchIds"))) {
                    if (sid > 0 && std::find(step.domainCreatedSketchIds.begin(), step.domainCreatedSketchIds.end(), sid) == step.domainCreatedSketchIds.end()) {
                        step.domainCreatedSketchIds.push_back(sid);
                    }
                }
                const int assignedId = item.params.intOr(QStringLiteral("assignedMemberId"), -1);
                if (symId <= -100 && assignedId > 0) symbolicIdMap[symId] = assignedId;
                const int assignedPartId = item.params.intOr(QStringLiteral("assignedPartId"), -1);
                if (symPartId <= -100 && assignedPartId > 0) symbolicIdMap[symPartId] = assignedPartId;
                if (assignedId > 0) impl.createdTubeIds.push_back(assignedId);
                for (int aid : item.params.objectListOr(QStringLiteral("assignedMemberIds"))) {
                    if (aid > 0) impl.createdTubeIds.push_back(aid);
                }
                if (symFeatId <= -100 && !step.domainCreatedPartFeatIds.empty()) {
                    symbolicIdMap[symFeatId] = step.domainCreatedPartFeatIds.front();
                }
                step.afterDomainState = ctx.domainExecutor->captureDomainState();
                for (int fid : step.domainCreatedPartFeatIds) impl.createdIds.push_back(fid);
                impl.steps.push_back(std::move(step));
                stepOk = true;
            }
        }, op);

        if (!stepOk) {
            impl.valid = true;
            impl.currentlyApplied = true;
            outExecuted.undo(ctx);
            impl.valid = false;
            return false;
        }
    }

    bool anyDirtyFeature = false;
    for (const auto* f : doc.features()) {
        if (f && f->isDirty() && !f->isSuppressed() && !doc.isFeatureRolledBack(f->id())) {
            anyDirtyFeature = true;
            break;
        }
    }
    if (anyDirtyFeature) {
        doc.recompute();
    }

    impl.symbolicIdMap = std::move(symbolicIdMap);
    impl.hashAfter = computeCombinedHash(doc, ctx);
    impl.valid = true;
    impl.currentlyApplied = true;
    return true;
}

bool ExecutedCadTransaction::undo(CadWorkspaceContext& ctx, QString* errorOut)
{
    if (!m_impl || !m_impl->valid || !m_impl->currentlyApplied || !ctx.partDocument) {
        if (errorOut) *errorOut = QStringLiteral("Transaction cannot be undone in current state");
        return false;
    }
    PartDocument& doc = *ctx.partDocument;

    for (auto it = m_impl->steps.rbegin(); it != m_impl->steps.rend(); ++it) {
        switch (it->kind) {
            case UndoStepRecord::Kind::CreatedFeature:
                it->detachedCreated = doc.detachFeatureForUndo(it->createdFeatureId);
                doc.recompute();
                break;
            case UndoStepRecord::Kind::UpdatedParams:
                if (IFeature* f = doc.feature(it->updatedFeatureId)) {
                    if (const auto* def = FeatureRegistry::instance().findByFeature(*f)) {
                        def->applyParams(*f, it->beforeParams, ctx);
                        doc.markDirty(it->updatedFeatureId);
                        doc.recompute();
                    }
                }
                break;
            case UndoStepRecord::Kind::DeletedFeatures:
                for (auto rit = it->detachedDeleted.rbegin(); rit != it->detachedDeleted.rend(); ++rit) {
                    if (rit->feature) doc.restoreDetachedFeature(std::move(*rit));
                }
                it->detachedDeleted.clear();
                doc.recompute();
                break;
            case UndoStepRecord::Kind::Suppressed:
                if (IFeature* f = doc.feature(it->suppressFeatureId)) {
                    f->setSuppressed(it->beforeSuppressed);
                    doc.markDirty(it->suppressFeatureId);
                    doc.recompute();
                }
                break;
            case UndoStepRecord::Kind::RollbackIdx:
                doc.setRollbackIndex(it->beforeRollback);
                break;
            case UndoStepRecord::Kind::PatchedSketch:
                if (Sketch* sk = doc.sketch(it->sketchId)) {
                    SketchStateSnapshot::restore(*sk, it->beforeSketch);
                    markSketchAndDownstreamDirty(doc, it->sketchId);
                    doc.recompute();
                }
                break;
            case UndoStepRecord::Kind::CreatedDatumPlane:
                doc.removeReferencePlane(it->createdPlaneSpec.planeId);
                doc.recompute();
                break;
            case UndoStepRecord::Kind::CreatedSketch:
                it->detachedSketch = doc.detachSketchForUndo(it->createdSketchSpec.sketchId);
                break;
            case UndoStepRecord::Kind::DomainOp: {
                it->domainDetachedFeats.clear();
                for (auto fit = it->domainCreatedPartFeatIds.rbegin(); fit != it->domainCreatedPartFeatIds.rend(); ++fit) {
                    auto rec = doc.detachFeatureForUndo(*fit);
                    if (rec.feature) it->domainDetachedFeats.push_back(std::move(rec));
                }
                it->domainDetachedSketches.clear();
                for (auto sit = it->domainCreatedSketchIds.rbegin(); sit != it->domainCreatedSketchIds.rend(); ++sit) {
                    if (auto sk = doc.detachSketchForUndo(*sit)) {
                        it->domainDetachedSketches.push_back(std::move(sk));
                    }
                }
                if (ctx.domainExecutor) ctx.domainExecutor->restoreDomainState(it->beforeDomainState);
                const auto nextIt = std::next(it);
                if (nextIt == m_impl->steps.rend() || nextIt->kind != UndoStepRecord::Kind::DomainOp) {
                    doc.recompute();
                }
                break;
            }
        }
    }
    m_impl->currentlyApplied = false;
    return true;
}

bool ExecutedCadTransaction::redo(CadWorkspaceContext& ctx, QString* errorOut)
{
    if (!m_impl || !m_impl->valid || m_impl->currentlyApplied || !ctx.partDocument) {
        if (errorOut) *errorOut = QStringLiteral("Transaction cannot be redone in current state");
        return false;
    }
    PartDocument& doc = *ctx.partDocument;

    for (std::size_t sIdx = 0; sIdx < m_impl->steps.size(); ++sIdx) {
        auto& step = m_impl->steps[sIdx];
        switch (step.kind) {
            case UndoStepRecord::Kind::CreatedFeature:
                if (step.detachedCreated.feature) {
                    doc.restoreDetachedFeature(std::move(step.detachedCreated));
                    doc.recompute();
                }
                break;
            case UndoStepRecord::Kind::UpdatedParams:
                if (IFeature* f = doc.feature(step.updatedFeatureId)) {
                    if (const auto* def = FeatureRegistry::instance().findByFeature(*f)) {
                        def->applyParams(*f, step.afterParams, ctx);
                        doc.markDirty(step.updatedFeatureId);
                        doc.recompute();
                    }
                }
                break;
            case UndoStepRecord::Kind::DeletedFeatures:
                step.detachedDeleted.clear();
                for (int fid : step.deletedIdsOrdered) {
                    auto rec = doc.detachFeatureForUndo(fid);
                    if (rec.feature) step.detachedDeleted.push_back(std::move(rec));
                }
                doc.recompute();
                break;
            case UndoStepRecord::Kind::Suppressed:
                if (IFeature* f = doc.feature(step.suppressFeatureId)) {
                    f->setSuppressed(step.afterSuppressed);
                    doc.markDirty(step.suppressFeatureId);
                    doc.recompute();
                }
                break;
            case UndoStepRecord::Kind::RollbackIdx:
                doc.setRollbackIndex(step.afterRollback);
                break;
            case UndoStepRecord::Kind::PatchedSketch:
                if (Sketch* sk = doc.sketch(step.sketchId)) {
                    SketchStateSnapshot::restore(*sk, step.afterSketch);
                    markSketchAndDownstreamDirty(doc, step.sketchId);
                    doc.recompute();
                }
                break;
            case UndoStepRecord::Kind::CreatedDatumPlane:
                doc.addReferencePlaneWithId(step.createdPlaneSpec.planeId,
                                            step.createdPlaneSpec.name,
                                            step.createdPlaneSpec.plane,
                                            true);
                doc.recompute();
                break;
            case UndoStepRecord::Kind::CreatedSketch:
                if (step.detachedSketch) {
                    doc.restoreDetachedSketch(std::move(step.detachedSketch));
                } else {
                    createAndPopulateSketch(doc, step.createdSketchSpec, errorOut);
                }
                break;
            case UndoStepRecord::Kind::DomainOp:
                for (auto sit = step.domainDetachedSketches.rbegin(); sit != step.domainDetachedSketches.rend(); ++sit) {
                    if (*sit) doc.restoreDetachedSketch(std::move(*sit));
                }
                step.domainDetachedSketches.clear();
                for (auto rit = step.domainDetachedFeats.rbegin(); rit != step.domainDetachedFeats.rend(); ++rit) {
                    if (rit->feature) doc.restoreDetachedFeature(std::move(*rit));
                }
                step.domainDetachedFeats.clear();
                if (ctx.domainExecutor) ctx.domainExecutor->restoreDomainState(step.afterDomainState);
                if (sIdx + 1 >= m_impl->steps.size() || m_impl->steps[sIdx + 1].kind != UndoStepRecord::Kind::DomainOp) {
                    doc.recompute();
                }
                break;
        }
    }
    m_impl->currentlyApplied = true;
    return true;
}

} // namespace TubeCAD::Model
