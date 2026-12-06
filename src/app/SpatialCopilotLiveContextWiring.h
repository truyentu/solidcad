// src/app/SpatialCopilotLiveContextWiring.h
// Layer 4 live viewport probe & Tune-in-Card v2 routing (BentTube, CutWeld SHS/RHS, CornerGusset, Tab&Slot, Combine).
#pragma once

#include "SpatialCopilotSelectionPicker.h"

#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <vector>

class FusionShellController;
class ParametricHistoryController;
class QUndoStack;
class SketchSessionController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD {
class SpatialCopilotController;
}

namespace TubeCAD::AppShell {

struct TuneInCardV2Context {
    FusionShellController* fusionShell = nullptr;
    ParametricHistoryController* historyCtrl = nullptr;
    TubeFrameController* tubeFrameCtrl = nullptr;
    QUndoStack* undoStack = nullptr;
};

// Routes "Tune in Card" for Solid3D features (incl. Combine), BentTube, CutWeld (SHS/RHS),
// SketchChain, CornerGusset (D4 clean undo + prefill), and Tab & Slot (D4 clean undo + prefill).
bool routeCopilotTuneInCardV2(
    const TuneInCardV2Context& ctx,
    int createdFeatureId,
    const std::vector<int>& createdTubeMemberIds,
    const Model::CadTransaction& executedTx);

// Builds Ctrl+K live context selection hints for SubDSurfaceFeature, SurfaceShell & KeepOutRefs.
std::vector<Workspace::ActiveSelectionHint> buildSurfaceLiveContextHints(
    const Workspace::CadWorkspaceDocument& ws,
    int preferredFeatureId = -1);

// Synchronizes live Surface/Sub-D/SurfaceShell/KeepOutRefs context into SpatialCopilotController.
void syncSurfaceLiveContextToCopilot(
    const Workspace::CadWorkspaceDocument& ws,
    SpatialCopilotController* copilot,
    int preferredFeatureId = -1);

// Installs viewport click + Ctrl+Click + STL bolt-probe event filter on VTKViewerWidget.
void installCopilotViewportProbeFilter(
    VTKViewerWidget* vtk,
    SketchSessionController* sketchSession,
    Workspace::CadWorkspaceDocument* ws,
    SpatialCopilotController* copilot);

} // namespace TubeCAD::AppShell
