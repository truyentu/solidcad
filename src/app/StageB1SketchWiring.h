// src/app/StageB1SketchWiring.h
// Centralized wiring entry point for Stage B-1 interactive 2D Sketch enhancements.
#pragma once

class SketchFastAssistant;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void wireStageB1SketchEnhancements(const MainWindowWorkbenchRefs& r,
                                   SketchFastAssistant* sketchFast);

} // namespace TubeCAD::AppShell
