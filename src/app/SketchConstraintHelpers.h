// src/app/SketchConstraintHelpers.h
// Extracted Undo transaction & 3-entity constraint dispatch helpers for SketchConstraintController.
#pragma once

#include <TubeCAD/Solver/Sketch/ConstraintTypes.h>

#include <QPointer>
#include <QString>

#include <functional>

class QObject;
class QUndoStack;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

namespace TubeCAD::Workspace {
class FlightRecorder;
}

namespace TubeCAD::AppShell {

#ifdef TUBECAD_NEW_MODEL

int dispatchAddConstraintToSketch(TubeCAD::Model::Sketch& sketch,
                                  TubeCAD::Solver::ConstraintType type,
                                  int e1, int e2, int e3, double val, int flags = 0);

int executeUndoableSketchMutation(QObject* ownerGuard,
                                  TubeCAD::Model::Sketch* sketch,
                                  QUndoStack* undoStack,
                                  TubeCAD::Model::PartDocument* partDoc,
                                  TubeCAD::Workspace::FlightRecorder* recorder,
                                  const QString& labelPrefix,
                                  const QString& explicitLabel,
                                  const std::function<int(TubeCAD::Model::Sketch&)>& mutate,
                                  std::function<void(int)> syncBySketchId);

#endif // TUBECAD_NEW_MODEL

} // namespace TubeCAD::AppShell
