// src/app/StageB2SolidDatumWiring.h
// Single wiring entry point for Stage B-2 (B2-01..B2-05) collaborators — keeps SolidWorksInspireWiring.cpp <= 548 lines.
#pragma once

class CadEvaluateAndSketchPlaneController;
class SelectOtherAndGestureController;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void wireStageB2SolidAndDatum(
    const MainWindowWorkbenchRefs& r,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl);

} // namespace TubeCAD::AppShell
