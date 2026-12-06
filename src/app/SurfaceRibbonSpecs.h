// src/app/SurfaceRibbonSpecs.h
// Domain Tab #7 "Surface / Sub-D" (Q1: 17 buttons = 6 Hero + 3 SplitHero + 8 CompactStack, 1,026 px <= 1,366 px)
// and 6 Wave 2 Roadmap Command Finder [S] entries (INS-SF-01/F01, INS-SF-04/F07).
#pragma once

#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>

#include <vector>

namespace TubeCAD::AppShell {

void appendSurfaceRibbonSpecs(std::vector<TubeCAD::UI::RibbonCommandItemSpec>& out);
void appendSurfaceWave2FinderItems(std::vector<TubeCAD::UI::FinderCommandItem>& out);

} // namespace TubeCAD::AppShell
