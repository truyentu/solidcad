// libs/TubeCAD.App/src/Commands/UndoFlightRecorderBridge.cpp
// Layer 4 QUndoStack <-> Layer 2 FlightRecorder & DragSessionCoalescer bridge.
#include <TubeCAD/App/Commands/UndoFlightRecorderBridge.h>

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QJsonDocument>
#include <QUuid>

#include <set>
#include <utility>
#include <vector>

namespace TubeCAD::App {

UndoFlightRecorderBridge::UndoFlightRecorderBridge(Model::PartDocument* partDoc,
                                                   QUndoStack* undoStack,
                                                   Workspace::FlightRecorder* recorder,
                                                   QObject* parent)
    : QObject(parent)
    , m_doc(partDoc)
    , m_undoStack(undoStack)
    , m_recorder(recorder)
{
    syncExternalBaseline();
    if (m_undoStack) {
        m_prevUndoIndex = m_undoStack->index();
        m_lastTopCmdPtr = (m_prevUndoIndex > 0) ? m_undoStack->command(m_prevUndoIndex - 1) : nullptr;
        connect(m_undoStack, &QUndoStack::indexChanged, this, &UndoFlightRecorderBridge::onUndoIndexChanged);
    }
}

void UndoFlightRecorderBridge::syncExternalBaseline()
{
    if (!m_doc) return;
    m_lastStateHash = Model::CadTransactionExecutor::computeDocumentStateHash(*m_doc);
    m_lastRollbackIndex = m_doc->rollbackIndex();

    m_lastFeatures.clear();
    for (const auto* f : m_doc->features()) {
        if (!f) continue;
        CachedFeatureState st;
        st.suppressed = f->isSuppressed();
        if (const auto* def = Model::FeatureRegistry::instance().findByFeature(*f)) {
            st.bag = def->extractParams(*f);
            st.compactJson = QJsonDocument(st.bag.toJson()).toJson(QJsonDocument::Compact);
        }
        m_lastFeatures[f->id()] = std::move(st);
    }

    m_lastSketches.clear();
    for (const auto* sk : m_doc->sketches()) {
        if (!sk) continue;
        CachedSketchState ss;
        ss.snap = Model::SketchStateSnapshot::capture(*sk);
        ss.compactJson = QJsonDocument(ss.snap.toJson()).toJson(QJsonDocument::Compact);
        m_lastSketches[sk->id()] = std::move(ss);
    }
}

Model::CadTransaction UndoFlightRecorderBridge::buildDiffTransaction(const QUndoCommand* cmd) const
{
    Model::CadTransaction tx;
    const QString cmdText = cmd ? cmd->text() : QStringLiteral("UI Operation");
    tx.txId = QStringLiteral("tx_ui_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(12));
    tx.intentSummary = cmdText;

    const bool isInstant = cmdText.startsWith(QLatin1String("Instant3D"), Qt::CaseInsensitive);
    tx.actor = isInstant ? Model::CadActorKind::Instant3D : Model::CadActorKind::UserCard;
    tx.dragCoalesced = isInstant;
    if (!m_doc) return tx;

    std::set<int> currentFeatureIds;
    for (const auto* f : m_doc->features()) {
        if (!f) continue;
        currentFeatureIds.insert(f->id());
        const auto* def = Model::FeatureRegistry::instance().findByFeature(*f);
        if (!def) continue;

        const Model::ParamBag curBag = def->extractParams(*f);
        const QByteArray curJson = QJsonDocument(curBag.toJson()).toJson(QJsonDocument::Compact);
        auto prevIt = m_lastFeatures.find(f->id());
        if (prevIt == m_lastFeatures.end()) {
            tx.ops.push_back(Model::CreateFeatureOp{f->id(), def->typeId(), f->name(), curBag});
        } else {
            if (prevIt->second.compactJson != curJson) {
                tx.ops.push_back(Model::UpdateFeatureParamsOp{f->id(), prevIt->second.bag, curBag});
            }
            if (prevIt->second.suppressed != f->isSuppressed()) {
                tx.ops.push_back(Model::SetSuppressedOp{f->id(), prevIt->second.suppressed, f->isSuppressed()});
            }
        }
    }

    std::vector<int> deletedIds;
    for (auto rit = m_lastFeatures.rbegin(); rit != m_lastFeatures.rend(); ++rit) {
        if (currentFeatureIds.count(rit->first) == 0) deletedIds.push_back(rit->first);
    }
    if (!deletedIds.empty()) {
        tx.ops.push_back(Model::DeleteFeatureOp{std::move(deletedIds)});
    }

    if (m_doc->rollbackIndex() != m_lastRollbackIndex) {
        tx.ops.push_back(Model::SetRollbackIndexOp{m_lastRollbackIndex, m_doc->rollbackIndex()});
    }

    // Also diff 2D sketches if no solid feature creation/deletion already explained the command
    if (tx.ops.empty()) {
        for (const auto* sk : m_doc->sketches()) {
            if (!sk) continue;
            const auto curSnap = Model::SketchStateSnapshot::capture(*sk);
            const QByteArray curJson = QJsonDocument(curSnap.toJson()).toJson(QJsonDocument::Compact);
            auto prevIt = m_lastSketches.find(sk->id());
            if (prevIt == m_lastSketches.end() || prevIt->second.compactJson != curJson) {
                Model::PatchSketchOp patch;
                patch.sketchId = sk->id();
                patch.summary = cmdText;
                if (prevIt != m_lastSketches.end()) patch.beforeSnapshot = prevIt->second.snap;
                patch.afterSnapshot = curSnap;
                tx.ops.push_back(std::move(patch));
                tx.actor = Model::CadActorKind::SketchInteractive;
                tx.dragCoalesced = cmdText.contains(QLatin1String("Drag"), Qt::CaseInsensitive) ||
                                   cmdText.contains(QLatin1String("Trim"), Qt::CaseInsensitive);
            }
        }
    }

    return tx;
}

void UndoFlightRecorderBridge::onUndoIndexChanged(int newIndex)
{
    if (m_inUndoChange || !m_doc || !m_undoStack) return;
    m_inUndoChange = true;

    if (m_undoStack->count() == 0) {
        m_slots.clear();
        m_prevUndoIndex = 0;
        m_lastTopCmdPtr = nullptr;
        syncExternalBaseline();
        m_inUndoChange = false;
        return;
    }

    const int prevIdx = m_prevUndoIndex;
    const QUndoCommand* curTopPtr = (newIndex > 0) ? m_undoStack->command(newIndex - 1) : nullptr;
    const bool limitShiftedPush = (newIndex == prevIdx && newIndex > 0 &&
                                   m_undoStack->undoLimit() > 0 &&
                                   newIndex == m_undoStack->undoLimit() &&
                                   curTopPtr != nullptr && curTopPtr != m_lastTopCmdPtr);

    if (limitShiftedPush) {
        std::map<int, RecordedSlot> shifted;
        for (auto& [k, v] : m_slots) {
            if (k > 0) shifted[k - 1] = std::move(v);
        }
        m_slots = std::move(shifted);
    }

    const QString curHash = Model::CadTransactionExecutor::computeDocumentStateHash(*m_doc);

    if ((newIndex == prevIdx + 1 && newIndex > 0) || limitShiftedPush) {
        const int slot = newIndex - 1;
        const QUndoCommand* cmd = m_undoStack->command(slot);
        auto existingIt = m_slots.find(slot);
        const bool isSameCmdRedo = (existingIt != m_slots.end() && existingIt->second.cmdPtr == cmd);

        if (!isSameCmdRedo) {
            // A brand-new command was pushed — truncate any undone branch slots >= slot!
            for (auto it = m_slots.lower_bound(slot); it != m_slots.end();) {
                it = m_slots.erase(it);
            }
        }

        if (dynamic_cast<const CadTransactionUndoCommand*>(cmd) == nullptr && cmd != nullptr) {
            if (isSameCmdRedo) {
                if (m_recorder && m_recorder->isEnabled()) {
                    m_recorder->recordTransactionRedone(existingIt->second.tx, curHash);
                }
            } else {
                Model::CadTransaction tx = buildDiffTransaction(cmd);
                if (!tx.ops.empty()) {
                    if (m_recorder && m_recorder->isEnabled()) {
                        bool allValid = true;
                        for (const auto* f : m_doc->features()) {
                            if (f && !f->isSuppressed() && !f->isValid()) { allValid = false; break; }
                        }
                        Workspace::FlightTraceRecordInfo info;
                        info.txId = tx.txId;
                        info.stateHashBefore = m_lastStateHash;
                        info.stateHashAfter = curHash;
                        info.transaction = tx;
                        info.rebuildValid = allValid;
                        info.activeBodyCount = m_doc->bodyRegistry().activeCount();
                        m_recorder->recordTransactionCommitted(info);
                    }
                    m_slots[slot] = RecordedSlot{cmd, std::move(tx), m_lastStateHash};
                }
            }
        }
    } else if (newIndex == prevIdx - 1 && prevIdx > 0) {
        const int undoneSlot = newIndex;
        const QUndoCommand* undoneCmd = m_undoStack->command(undoneSlot);
        if (dynamic_cast<const CadTransactionUndoCommand*>(undoneCmd) == nullptr) {
            if (auto it = m_slots.find(undoneSlot); it != m_slots.end() && it->second.cmdPtr == undoneCmd) {
                if (m_recorder && m_recorder->isEnabled()) {
                    m_recorder->recordTransactionUndone(it->second.tx, it->second.hashBefore, curHash);
                }
            }
        }
    }

    m_prevUndoIndex = newIndex;
    m_lastTopCmdPtr = curTopPtr;
    syncExternalBaseline();
    m_inUndoChange = false;
}

void UndoFlightRecorderBridge::beginLiveSketchDrag(int sketchId, const QString& label)
{
    if (!m_doc) return;
    if (const auto* sk = m_doc->sketch(sketchId)) {
        m_sketchDragCoalescer.beginSketchDrag(sketchId, label, Model::SketchStateSnapshot::capture(*sk));
    }
}

void UndoFlightRecorderBridge::updateLiveSketchDrag(int sketchId)
{
    if (!m_doc || !m_sketchDragCoalescer.isActive()) return;
    if (const auto* sk = m_doc->sketch(sketchId)) {
        m_sketchDragCoalescer.updateSketchDrag(Model::SketchStateSnapshot::capture(*sk));
    }
}

bool UndoFlightRecorderBridge::commitLiveSketchDragOnRelease(int sketchId, AfterSyncCallback afterSync)
{
    if (!m_doc || !m_sketchDragCoalescer.isActive()) return false;
    auto* sk = m_doc->sketch(sketchId);
    if (!sk) {
        m_sketchDragCoalescer.cancel();
        return false;
    }
    m_sketchDragCoalescer.updateSketchDrag(Model::SketchStateSnapshot::capture(*sk));
    auto coalescedTx = m_sketchDragCoalescer.finishSketchDrag();
    if (!coalescedTx.has_value() || coalescedTx->ops.empty()) {
        syncExternalBaseline();
        return false;
    }

    const auto* patch = std::get_if<Model::PatchSketchOp>(&coalescedTx->ops[0]);
    if (!patch || !patch->beforeSnapshot.has_value()) {
        syncExternalBaseline();
        return false;
    }

    Model::SketchStateSnapshot::restore(*sk, *patch->beforeSnapshot);
    if (m_undoStack) {
        m_undoStack->push(new CadTransactionUndoCommand(
            m_doc.data(), std::move(*coalescedTx), coalescedTx->intentSummary, m_recorder, std::move(afterSync)));
    } else {
        Model::CadWorkspaceContext ctx{m_doc.data(), nullptr, nullptr};
        Model::ExecutedCadTransaction exec;
        if (Model::CadTransactionExecutor::execute(*coalescedTx, ctx, exec) && m_recorder && m_recorder->isEnabled()) {
            Workspace::FlightTraceRecordInfo info;
            info.txId = exec.transaction().txId;
            info.stateHashBefore = exec.stateHashBefore();
            info.stateHashAfter = exec.stateHashAfter();
            info.transaction = exec.transaction();
            info.rebuildValid = true;
            info.activeBodyCount = m_doc->bodyRegistry().activeCount();
            m_recorder->recordTransactionCommitted(info);
        }
        if (afterSync) afterSync();
        syncExternalBaseline();
    }
    return true;
}

void UndoFlightRecorderBridge::cancelLiveSketchDrag() noexcept
{
    m_sketchDragCoalescer.cancel();
}

} // namespace TubeCAD::App
