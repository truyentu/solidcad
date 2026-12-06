// src/app/StageB3ModifyMeasureWiring.h
#pragma once

class CadEvaluateAndSketchPlaneController;
class SelectOtherAndGestureController;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void wireStageB3ModifyAndMeasure(
    const MainWindowWorkbenchRefs& r,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl);

} // namespace TubeCAD::AppShell
