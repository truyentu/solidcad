// libs/TubeCAD.App/include/TubeCAD/App/Commands/UndoFlightRecorderBridge.h
// Layer 4 QUndoStack <-> Layer 2 FlightRecorder & DragSessionCoalescer bridge:
// - Accurately diffs any modified/created/deleted feature or sketch across the entire PartDocument
// - Distinguishes genuine Redo from post-Undo branch truncation (preserving DPO undo_then_recommit pairs)
// - Coalesces 60 FPS live 2D Sketch point drags into a single undoable PatchSketchOp on mouseRelease
#pragma once

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>
#include <map>
#include <memory>

namespace TubeCAD::App {

class UndoFlightRecorderBridge final : public QObject {
    Q_OBJECT
public:
    using AfterSyncCallback = std::function<void()>;

    UndoFlightRecorderBridge(Model::PartDocument* partDoc,
                             QUndoStack* undoStack,
                             Workspace::FlightRecorder* recorder,
                             QObject* parent = nullptr);
    ~UndoFlightRecorderBridge() override = default;

    // Synchronize baseline feature/sketch snapshots after non-undoable setup or project reload
    void syncExternalBaseline();

    // Live 60 FPS 2D Sketch drag -> single mouseRelease coalesced CadTransactionUndoCommand
    void beginLiveSketchDrag(int sketchId, const QString& label = QStringLiteral("Drag Sketch Point"));
    void updateLiveSketchDrag(int sketchId);
    bool commitLiveSketchDragOnRelease(int sketchId, AfterSyncCallback afterSync = {});
    void cancelLiveSketchDrag() noexcept;

    bool isLiveSketchDragActive() const noexcept { return m_sketchDragCoalescer.isActive(); }
    int liveSketchDragFrameCount() const noexcept { return m_sketchDragCoalescer.updateFrameCount(); }

private slots:
    void onUndoIndexChanged(int newIndex);

private:
    struct RecordedSlot {
        const QUndoCommand* cmdPtr = nullptr;
        Model::CadTransaction tx;
        QString hashBefore;
    };

    struct CachedFeatureState {
        Model::ParamBag bag;
        QByteArray compactJson;
        bool suppressed = false;
    };

    struct CachedSketchState {
        Model::SketchStateSnapshot snap;
        QByteArray compactJson;
    };

    Model::CadTransaction buildDiffTransaction(const QUndoCommand* cmd) const;

    QPointer<Model::PartDocument> m_doc;
    QPointer<QUndoStack> m_undoStack;
    Workspace::FlightRecorder* m_recorder = nullptr;
    Workspace::DragSessionCoalescer m_sketchDragCoalescer;

    int m_prevUndoIndex = 0;
    const QUndoCommand* m_lastTopCmdPtr = nullptr;
    QString m_lastStateHash;
    int m_lastRollbackIndex = -1;
    std::map<int, CachedFeatureState> m_lastFeatures;
    std::map<int, CachedSketchState> m_lastSketches;
    std::map<int, RecordedSlot> m_slots;
    bool m_inUndoChange = false;
};

} // namespace TubeCAD::App
