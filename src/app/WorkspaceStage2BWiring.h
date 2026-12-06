// src/app/WorkspaceStage2BWiring.h
// Stage 2B live workbench integration: CadWorkspaceDocument, local FlightRecorder (.tctrace.jsonl),
// UndoFlightRecorderBridge, Sketch conflict UI sync, and coalesced Instant3D/Sketch drag trace hooks.
#pragma once

class ParametricHistoryController;
class SketchFastAssistant;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void wireWorkspaceStage2B(const MainWindowWorkbenchRefs& r,
                          ParametricHistoryController* historyCtrl,
                          SketchFastAssistant* sketchFast = nullptr);

} // namespace TubeCAD::AppShell
