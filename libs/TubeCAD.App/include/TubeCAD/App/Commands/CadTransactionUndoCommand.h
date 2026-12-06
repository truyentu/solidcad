// libs/TubeCAD.App/include/TubeCAD/App/Commands/CadTransactionUndoCommand.h
// Layer 4 QUndoCommand wrapper around Layer 2 ExecutedCadTransaction (real detach/patch, 0 ghost features).
#pragma once

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>

#include <QPointer>
#include <QString>
#include <QUndoCommand>

#include <functional>

namespace TubeCAD::App {

class CadTransactionUndoCommand : public QUndoCommand {
public:
    using AfterSyncCallback = std::function<void()>;

    // Construct from an already-executed Layer 2 transaction handle
    CadTransactionUndoCommand(Model::PartDocument* partDoc,
                              Model::ExecutedCadTransaction executed,
                              const QString& label = QString(),
                              Workspace::FlightRecorder* recorder = nullptr,
                              AfterSyncCallback afterSync = {},
                              Workspace::CadWorkspaceDocument* workspaceDoc = nullptr);

    // Construct from a pending CadTransaction (executed on first redo() when push() runs)
    CadTransactionUndoCommand(Model::PartDocument* partDoc,
                              Model::CadTransaction pendingTx,
                              const QString& label = QString(),
                              Workspace::FlightRecorder* recorder = nullptr,
                              AfterSyncCallback afterSync = {},
                              Workspace::CadWorkspaceDocument* workspaceDoc = nullptr);

    ~CadTransactionUndoCommand() override = default;

    void redo() override;
    void undo() override;

    bool succeeded() const noexcept { return m_succeeded; }
    const QString& lastError() const noexcept { return m_lastError; }
    const Model::CadTransaction& transaction() const noexcept;
    const Model::ExecutedCadTransaction& executedTransaction() const noexcept { return m_executed; }
    std::vector<int> createdFeatureIds() const { return m_executed.isValid() ? m_executed.createdFeatureIds() : std::vector<int>{}; }
    std::vector<int> createdTubeMemberIds() const { return m_executed.isValid() ? m_executed.createdTubeMemberIds() : std::vector<int>{}; }

private:
    QPointer<Model::PartDocument> m_partDoc;
    Workspace::CadWorkspaceDocument* m_workspaceDoc = nullptr;
    Model::CadTransaction m_pendingTx;
    Model::ExecutedCadTransaction m_executed;
    Workspace::FlightRecorder* m_recorder = nullptr;
    AfterSyncCallback m_afterSync;
    bool m_alreadyApplied = false;
    bool m_hasExecutedOnce = false;
    bool m_succeeded = false;
    QString m_lastError;
};

} // namespace TubeCAD::App
