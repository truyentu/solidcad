// src/app/SketchConstraintHelpers.cpp
// Extracted Undo transaction & 3-entity constraint dispatch helpers for SketchConstraintController.
#include "SketchConstraintHelpers.h"

#ifdef TUBECAD_NEW_MODEL

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>

#include <QObject>
#include <QUndoCommand>
#include <QUndoStack>
#include <QUuid>

#include <cmath>

namespace TubeCAD::AppShell {

namespace {

class StandaloneSketchUndoCmd final : public QUndoCommand {
public:
    StandaloneSketchUndoCmd(TubeCAD::Model::Sketch* sketch,
                            TubeCAD::Model::SketchStateSnapshot before,
                            TubeCAD::Model::SketchStateSnapshot after,
                            const QString& label,
                            std::function<void()> onSync)
        : QUndoCommand(label), m_sketch(sketch), m_before(std::move(before))
        , m_after(std::move(after)), m_onSync(std::move(onSync)) {}

    void redo() override
    {
        if (!m_sketch) return;
        if (m_firstPush) { m_firstPush = false; if (m_onSync) m_onSync(); return; }
        TubeCAD::Model::SketchStateSnapshot::restore(*m_sketch, m_after);
        if (m_onSync) m_onSync();
    }
    void undo() override
    {
        if (!m_sketch) return;
        TubeCAD::Model::SketchStateSnapshot::restore(*m_sketch, m_before);
        if (m_onSync) m_onSync();
    }

private:
    TubeCAD::Model::Sketch* m_sketch = nullptr;
    TubeCAD::Model::SketchStateSnapshot m_before;
    TubeCAD::Model::SketchStateSnapshot m_after;
    std::function<void()> m_onSync;
    bool m_firstPush = true;
};

} // namespace

int dispatchAddConstraintToSketch(TubeCAD::Model::Sketch& sketch,
                                  TubeCAD::Solver::ConstraintType type,
                                  int e1, int e2, int e3, double val, int flags)
{
    using CT = TubeCAD::Solver::ConstraintType;
    switch (type) {
    case CT::Coincident:         return sketch.addCoincidentConstraint(e1, e2);
    case CT::Horizontal:         return sketch.addHorizontalConstraint(e1);
    case CT::Vertical:           return sketch.addVerticalConstraint(e1);
    case CT::Parallel:           return sketch.addParallelConstraint(e1, e2);
    case CT::Perpendicular:      return sketch.addPerpendicularConstraint(e1, e2);
    case CT::Equal:              return sketch.addEqualConstraint(e1, e2);
    case CT::Tangent:            return sketch.addTangentConstraint(e1, e2);
    case CT::Fixed:              return sketch.addFixedConstraint(e1);
    case CT::PointOnLine:        return (std::abs(val - 0.5) < 1e-6)
                                     ? sketch.addMidpointConstraint(e1, e2)
                                     : sketch.addPointOnLineConstraint(e1, e2);
    case CT::PointOnCircle:      return sketch.addPointOnCircleConstraint(e1, e2);
    case CT::Distance:           return sketch.addDistanceConstraint(e1, e2, val);
    case CT::HorizontalDistance: return sketch.addHorizontalDistanceConstraint(e1, e2, val, flags);
    case CT::VerticalDistance:   return sketch.addVerticalDistanceConstraint(e1, e2, val, flags);
    case CT::Angle:              return sketch.addAngleConstraint(e1, e2, val);
    case CT::Radius:             return sketch.addRadiusConstraint(e1, val);
    case CT::Diameter:           return sketch.addRadiusConstraint(e1, 0.5 * val);
    case CT::Symmetric:          return sketch.addSymmetricConstraint(e1, e2, e3);
    case CT::Collinear:          return sketch.addCollinearConstraint(e1, e2);
    case CT::Concentric:         return sketch.addConcentricConstraint(e1, e2);
    }
    return -1;
}

int executeUndoableSketchMutation(QObject* ownerGuard,
                                  TubeCAD::Model::Sketch* sketch,
                                  QUndoStack* undoStack,
                                  TubeCAD::Model::PartDocument* partDoc,
                                  TubeCAD::Workspace::FlightRecorder* recorder,
                                  const QString& labelPrefix,
                                  const QString& explicitLabel,
                                  const std::function<int(TubeCAD::Model::Sketch&)>& mutate,
                                  std::function<void(int)> syncBySketchId)
{
    if (!sketch || !mutate) return -1;
    const auto beforeSnap = TubeCAD::Model::SketchStateSnapshot::capture(*sketch);
    const int outId = mutate(*sketch);
    if (outId <= 0) return -1;

    sketch->solve();
    const auto afterSnap = TubeCAD::Model::SketchStateSnapshot::capture(*sketch);
    const QString cmdLabel = explicitLabel.isEmpty()
        ? QStringLiteral("%1 #%2").arg(labelPrefix).arg(outId)
        : explicitLabel;
    const int skId = sketch->id();
    QPointer<QObject> guard(ownerGuard);
    auto syncCb = [guard, skId, syncBySketchId]() {
        if (guard && syncBySketchId) syncBySketchId(skId);
    };

    if (undoStack && partDoc && partDoc->sketch(skId) == sketch) {
        TubeCAD::Model::SketchStateSnapshot::restore(*sketch, beforeSnap);
        TubeCAD::Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_sketch_%1_%2")
                      .arg(skId)
                      .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        tx.actor = TubeCAD::Model::CadActorKind::SketchInteractive;
        tx.intentSummary = cmdLabel;
        TubeCAD::Model::PatchSketchOp op;
        op.sketchId = skId;
        op.summary = cmdLabel;
        op.beforeSnapshot = beforeSnap;
        op.afterSnapshot = afterSnap;
        tx.ops.push_back(std::move(op));
        undoStack->push(new TubeCAD::App::CadTransactionUndoCommand(
            partDoc, std::move(tx), cmdLabel, recorder, std::move(syncCb)));
    } else if (undoStack) {
        undoStack->push(new StandaloneSketchUndoCmd(sketch, beforeSnap, afterSnap, cmdLabel, std::move(syncCb)));
    } else {
        if (partDoc && partDoc->sketch(skId) == sketch) {
            partDoc->markDirty(skId);
            for (int depId : TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*partDoc, skId)) {
                partDoc->markDirty(depId);
            }
            partDoc->recompute();
        }
        syncCb();
    }
    return outId;
}

} // namespace TubeCAD::AppShell

#endif // TUBECAD_NEW_MODEL
