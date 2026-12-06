// src/app/SurfaceSubDUiWiring.h
// Connects SurfaceSubDController, SurfaceFeatureEditBridge, 17 Ribbon commands + Wave 2 notices,
// Dual-Theme sync, Sidebar Keep-Out toggles & LIFO EventFilter (0 lines added to MainWindow.cpp or ModernShellWiring.cpp).
#pragma once

class CadEvaluateAndSketchPlaneController;
class ParametricHistoryController;
class SelectOtherAndGestureController;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;
class SurfaceSubDController;

SurfaceSubDController* installSurfaceSubDUi(
    const MainWindowWorkbenchRefs& r,
    ParametricHistoryController* historyCtrl,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl);

} // namespace TubeCAD::AppShell
