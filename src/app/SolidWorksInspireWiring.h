// src/app/SolidWorksInspireWiring.h
// Connects INS-SW-01..04 controllers and Ribbon actions cleanly without bloating MainWindowWorkbenchWiring.cpp.
#pragma once

namespace TubeCAD::AppShell {
struct MainWindowWorkbenchRefs;
void wireSolidWorksInspirePackages(const MainWindowWorkbenchRefs& r);
} // namespace TubeCAD::AppShell
