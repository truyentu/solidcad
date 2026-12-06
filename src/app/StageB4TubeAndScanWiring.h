// src/app/StageB4TubeAndScanWiring.h
// Entry point wiring Stage B-4 controllers (Unified Shop Export, Cut-List BOM, Tube/Scan B-4 bridges).
#pragma once

class CadEvaluateAndSketchPlaneController;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void wireStageB4TubeAndScan(
    const MainWindowWorkbenchRefs& r,
    CadEvaluateAndSketchPlaneController* evalCtrl);

} // namespace TubeCAD::AppShell
