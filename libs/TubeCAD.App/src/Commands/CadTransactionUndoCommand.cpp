// libs/TubeCAD.App/src/Commands/CadTransactionUndoCommand.cpp
// Layer 4 QUndoCommand wrapping Layer 2 ExecutedCadTransaction (real detach/patch, 0 ghost features).
#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Features/IFeature.h>

#include <utility>

namespace TubeCAD::App {

namespace {
void recordExecutedCommitIfEnabled(Model::PartDocument* doc,
                                   const Model::ExecutedCadTransaction& exec,
                                   Workspace::FlightRecorder* recorder)
{
    if (!doc || !recorder || !recorder->isEnabled() || !exec.isValid()) return;
    bool allValid = true;
    for (const auto* f : doc->features()) {
        if (f && !f->isSuppressed() && !f->isValid()) { allValid = false; break; }
    }
    Workspace::FlightTraceRecordInfo info;
    info.txId = exec.transaction().txId;
    info.stateHashBefore = exec.stateHashBefore();
    info.stateHashAfter = exec.stateHashAfter();
    info.transaction = exec.transaction();
    info.rebuildValid = allValid;
    info.activeBodyCount = doc->bodyRegistry().activeCount();
    recorder->recordTransactionCommitted(info);
}
} // namespace

CadTransactionUndoCommand::CadTransactionUndoCommand(
    Model::PartDocument* partDoc,
    Model::ExecutedCadTransaction executed,
    const QString& label,
    Workspace::FlightRecorder* recorder,
    AfterSyncCallback afterSync,
    Workspace::CadWorkspaceDocument* workspaceDoc)
    : QUndoCommand(label.isEmpty() ? executed.transaction().intentSummary : label)
    , m_partDoc(partDoc)
    , m_workspaceDoc(workspaceDoc)
    , m_pendingTx(executed.transaction())
    , m_executed(std::move(executed))
    , m_recorder(recorder)
    , m_afterSync(std::move(afterSync))
    , m_alreadyApplied(true)
    , m_hasExecutedOnce(true)
    , m_succeeded(m_executed.isValid())
{
}

CadTransactionUndoCommand::CadTransactionUndoCommand(
    Model::PartDocument* partDoc,
    Model::CadTransaction pendingTx,
    const QString& label,
    Workspace::FlightRecorder* recorder,
    AfterSyncCallback afterSync,
    Workspace::CadWorkspaceDocument* workspaceDoc)
    : QUndoCommand(label.isEmpty() ? pendingTx.intentSummary : label)
    , m_partDoc(partDoc)
    , m_workspaceDoc(workspaceDoc)
    , m_pendingTx(std::move(pendingTx))
    , m_recorder(recorder)
    , m_afterSync(std::move(afterSync))
    , m_alreadyApplied(false)
    , m_hasExecutedOnce(false)
    , m_succeeded(false)
{
}

const Model::CadTransaction& CadTransactionUndoCommand::transaction() const noexcept
{
    return m_executed.isValid() ? m_executed.transaction() : m_pendingTx;
}

void CadTransactionUndoCommand::redo()
{
    if (!m_partDoc) return;

    if (m_alreadyApplied) {
        m_alreadyApplied = false;
        if (m_succeeded) recordExecutedCommitIfEnabled(m_partDoc.data(), m_executed, m_recorder);
        if (m_afterSync) m_afterSync();
        return;
    }

    Model::CadWorkspaceContext ctx = m_workspaceDoc
        ? m_workspaceDoc->makeContext()
        : Model::CadWorkspaceContext{m_partDoc.data(), nullptr, nullptr};
    if (!m_hasExecutedOnce) {
        m_hasExecutedOnce = true;
        m_succeeded = Model::CadTransactionExecutor::execute(m_pendingTx, ctx, m_executed, &m_lastError);
        if (m_succeeded) recordExecutedCommitIfEnabled(m_partDoc.data(), m_executed, m_recorder);
    } else if (m_executed.isValid()) {
        const auto txCopy = m_executed.transaction();
        m_succeeded = m_executed.redo(ctx, &m_lastError);
        if (m_succeeded && m_recorder && m_recorder->isEnabled()) {
            const QString hashAfter = Model::CadTransactionExecutor::computeDocumentStateHash(*m_partDoc)
                                    + (ctx.domainExecutor ? ctx.domainExecutor->computeExtraDomainHash() : QString());
            m_recorder->recordTransactionRedone(txCopy, hashAfter);
        }
    }

    if (m_succeeded && m_afterSync) m_afterSync();
}

void CadTransactionUndoCommand::undo()
{
    if (!m_partDoc || !m_executed.isValid()) return;

    const QString hashBeforeTx = m_executed.stateHashBefore();
    const auto txCopy = m_executed.transaction();
    Model::CadWorkspaceContext ctx = m_workspaceDoc
        ? m_workspaceDoc->makeContext()
        : Model::CadWorkspaceContext{m_partDoc.data(), nullptr, nullptr};
    if (m_executed.undo(ctx, &m_lastError)) {
        if (m_recorder && m_recorder->isEnabled()) {
            const QString hashRestored = Model::CadTransactionExecutor::computeDocumentStateHash(*m_partDoc)
                                       + (ctx.domainExecutor ? ctx.domainExecutor->computeExtraDomainHash() : QString());
            m_recorder->recordTransactionUndone(txCopy, hashBeforeTx, hashRestored);
        }
        if (m_afterSync) m_afterSync();
    }
}

} // namespace TubeCAD::App
