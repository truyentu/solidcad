// src/app/SheetMetalRibbonSpecs.h
// Domain Tab #3 "Sheet Metal" (INS-SW-09 B01) 3-tier vector ribbon specs (21 unique SVGs)
// and 7 Phase 2 Roadmap Command Finder entries.
#pragma once

#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>

#include <vector>

namespace TubeCAD::AppShell {

void appendSheetMetalRibbonSpecs(std::vector<TubeCAD::UI::RibbonCommandItemSpec>& out);
void appendSheetMetalPhase2FinderItems(std::vector<TubeCAD::UI::FinderCommandItem>& out);

} // namespace TubeCAD::AppShell
