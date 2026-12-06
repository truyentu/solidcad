// src/app/SheetMetalRibbonSpecs.cpp
#include "SheetMetalRibbonSpecs.h"

namespace TubeCAD::AppShell {

void appendSheetMetalRibbonSpecs(std::vector<TubeCAD::UI::RibbonCommandItemSpec>& out)
{
    using Tab = TubeCAD::UI::ModernDomainTab;
    using Tier = TubeCAD::UI::RibbonItemTier;

    const std::vector<TubeCAD::UI::RibbonCommandItemSpec> sm = {
        // Group 1: BASE & RULES (5 commands, 5 unique SVGs)
        {Tab::SheetMetal, QStringLiteral("Base & Rules"), Tier::Hero, QStringLiteral("sheet.base_flange"),
         QStringLiteral("Base Flange\n/ Tab"), QStringLiteral("sm_base_flange"),
         QStringLiteral("Create Base Flange, coplanar Tab, or Open-Sketch Contour Flange on Plane / STL FitPlane (UP-06)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Base & Rules"), Tier::Hero, QStringLiteral("sheet.shop_rules"),
         QStringLiteral("Shop\nRules"), QStringLiteral("sm_shop_rules"),
         QStringLiteral("Unified Shop Sheet-Metal Rules: Material, T, Inside R, V-Die, K-Factor/BA/BD & Auto-Relief (UP-02)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Base & Rules"), Tier::CompactStack, QStringLiteral("sheet.convert_solid"),
         QStringLiteral("Convert to Sheet Metal"), QStringLiteral("sm_convert"),
         QStringLiteral("Convert a thin solid body into a bendable sheet-metal part"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Base & Rules"), Tier::CompactStack, QStringLiteral("sheet.recognize_step"),
         QStringLiteral("Recognize STEP"), QStringLiteral("sm_recognize_step"),
         QStringLiteral("Geometry-First Recognize & Unfold imported STEP sheet metal (UP-04)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Base & Rules"), Tier::CompactStack, QStringLiteral("sheet.rip_insert_bends"),
         QStringLiteral("Insert Bends / Rip"), QStringLiteral("sm_insert_rip"),
         QStringLiteral("Insert Rip cuts on closed corners and recognize cylindrical bends"), false, {}},

        // Group 2: FLANGES & BENDS (6 commands, 6 unique SVGs)
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::Hero, QStringLiteral("sheet.edge_flange"),
         QStringLiteral("Edge\nFlange"), QStringLiteral("sm_edge_flange"),
         QStringLiteral("Multi-Edge Flange with Auto-Miter, 5 Positions, 3 Length Datums & Up-to-STL + Weld Gap (UP-06)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::Hero, QStringLiteral("sheet.miter_flange"),
         QStringLiteral("Miter\nFlange"), QStringLiteral("sm_miter_flange"),
         QStringLiteral("Sweep a perpendicular open profile around connected sheet edges with Auto-Miter"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::SplitHero, QStringLiteral("sheet.hem"),
         QStringLiteral("Hem"), QStringLiteral("sm_hem"),
         QStringLiteral("Fold safe edge Hem (Closed, Open, Tear Drop, or Rolled)"), false, {
             {QStringLiteral("sheet.hem"), QStringLiteral("Open / Closed Hem"), QStringLiteral("sm_hem"),
              QStringLiteral("Create Open or Closed Hem along sheet edge")},
             {QStringLiteral("sheet.hem_teardrop"), QStringLiteral("Tear Drop Hem"), QStringLiteral("sm_hem"),
              QStringLiteral("Create Tear Drop Hem (>180 deg) for stiffer edge")},
             {QStringLiteral("sheet.hem_rolled"), QStringLiteral("Rolled Hem"), QStringLiteral("sm_hem"),
              QStringLiteral("Create Rolled cylindrical Hem around bend radius")}
         }},
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::CompactStack, QStringLiteral("sheet.sketched_bend"),
         QStringLiteral("Sketched Bend"), QStringLiteral("sm_sketched_bend"),
         QStringLiteral("Bend a planar sheet face along 2D sketch line(s)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::CompactStack, QStringLiteral("sheet.jog"),
         QStringLiteral("Jog"), QStringLiteral("sm_jog"),
         QStringLiteral("Create dual-bend S-offset Jog with Fix Projected Length"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Flanges & Bends"), Tier::CompactStack, QStringLiteral("sheet.unfold_fold"),
         QStringLiteral("Unfold / Fold"), QStringLiteral("sm_unfold_fold"),
         QStringLiteral("Temporarily Unfold selected bends for across-bend features, then Fold back"), false, {}},

        // Group 3: CORNERS & CUTS (5 commands, 5 unique SVGs)
        {Tab::SheetMetal, QStringLiteral("Corners & Cuts"), Tier::SplitHero, QStringLiteral("sheet.closed_corner"),
         QStringLiteral("Corners"), QStringLiteral("sm_corners"),
         QStringLiteral("Close Corner (30..150 deg UP-03), Welded Corner, Break Corner / Trim & Corner Relief"), false, {
             {QStringLiteral("sheet.closed_corner"), QStringLiteral("Closed Corner (30..150 deg)"), QStringLiteral("sm_corners"),
              QStringLiteral("Extend adjacent flanges into Butt, Overlap, or Underlap corner")},
             {QStringLiteral("sheet.welded_corner"), QStringLiteral("Welded Corner"), QStringLiteral("sm_corners"),
              QStringLiteral("Add TIG weld bead across closed sheet-metal corner")},
             {QStringLiteral("sheet.break_corner"), QStringLiteral("Break Corner / Trim"), QStringLiteral("sm_corners"),
              QStringLiteral("Chamfer or fillet sharp outer sheet corners")},
             {QStringLiteral("sheet.corner_relief"), QStringLiteral("Corner / Bulge Relief"), QStringLiteral("sm_corners"),
              QStringLiteral("Cut Rectangular, Circular, Obround, Tear, or Bend-Bulge relief")}
         }},
        {Tab::SheetMetal, QStringLiteral("Corners & Cuts"), Tier::Hero, QStringLiteral("sheet.normal_cut"),
         QStringLiteral("Normal\nCut"), QStringLiteral("sm_normal_cut"),
         QStringLiteral("Laser-true Normal Cut across bends with perpendicular flat-pattern walls"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Corners & Cuts"), Tier::CompactStack, QStringLiteral("sheet.laser_etch"),
         QStringLiteral("Laser Etch"), QStringLiteral("sm_laser_etch"),
         QStringLiteral("Native zero-volume Laser Etch part ID / weld marks on DXF ETCH layer (UP-03)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Corners & Cuts"), Tier::CompactStack, QStringLiteral("sheet.bend_notch"),
         QStringLiteral("Bend Notch"), QStringLiteral("sm_bend_notch"),
         QStringLiteral("Add Triangular, Circular, or Rectangular Bend Notches at flat bend ends (SW 2025/2026)"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Corners & Cuts"), Tier::CompactStack, QStringLiteral("sheet.tab_and_slot"),
         QStringLiteral("Tab && Slot"), QStringLiteral("sm_tab_slot"),
         QStringLiteral("Self-jigging Tab & Slot: Sheet-to-Sheet & Sheet-to-Tube Round/SHS/RHS (UP-06)"), false, {}},

        // Group 4: FLAT, DFM & EXPORT (5 commands, 5 unique SVGs)
        {Tab::SheetMetal, QStringLiteral("Flat, DFM & Export"), Tier::Hero, QStringLiteral("sheet.triview_toggle"),
         QStringLiteral("Tri-View\nFlat 2D"), QStringLiteral("sm_triview"),
         QStringLiteral("Simultaneous Tri-View: 3D Folded + Live 2D Flat + Interactive Bend Table (UP-01)"), true, {}},
        {Tab::SheetMetal, QStringLiteral("Flat, DFM & Export"), Tier::Hero, QStringLiteral("sheet.fold_sim"),
         QStringLiteral("Fold Sim\n0..100%"), QStringLiteral("sm_fold_sim"),
         QStringLiteral("Live 0..100% Fold Simulation & Press-Brake Punch Collision Advisory Pre-Check (UP-05)"), true, {}},
        {Tab::SheetMetal, QStringLiteral("Flat, DFM & Export"), Tier::CompactStack, QStringLiteral("sheet.flatten_toggle"),
         QStringLiteral("Flatten / No Bends"), QStringLiteral("sm_flatten"),
         QStringLiteral("Toggle Flat Pattern preview / No Bends flat verification state"), true, {}},
        {Tab::SheetMetal, QStringLiteral("Flat, DFM & Export"), Tier::CompactStack, QStringLiteral("sheet.press_brake_dfm"),
         QStringLiteral("Press-Brake DFM"), QStringLiteral("sm_press_dfm"),
         QStringLiteral("Live 4-Rule Press-Brake DFM Check: Self-Intersection, Min Flange, Hole/Slot-to-Bend & Relief"), false, {}},
        {Tab::SheetMetal, QStringLiteral("Flat, DFM & Export"), Tier::CompactStack, QStringLiteral("sheet.dxf_pack"),
         QStringLiteral("DXF 5-Layer Pack"), QStringLiteral("sm_dxf_pack"),
         QStringLiteral("Export 5-Layer DXF R12 (mm) + Bend_Tables.csv + Unified Shop Pack ZIP (UP-06)"), false, {}},
    };

    out.insert(out.end(), sm.begin(), sm.end());
}

void appendSheetMetalPhase2FinderItems(std::vector<TubeCAD::UI::FinderCommandItem>& out)
{
    const QString tabLabel = QStringLiteral("Sheet Metal (Phase 2 Roadmap)");
    const std::vector<TubeCAD::UI::FinderCommandItem> deferred = {
        {QStringLiteral("sheet.phase2.lofted_bend"), QStringLiteral("Lofted-Bend"),
         tabLabel, QStringLiteral("loft"), QString(),
         QStringLiteral("Planned Phase 2: Transition cones/hoppers (round-to-square) with faceted bend lines")},
        {QStringLiteral("sheet.phase2.swept_flange"), QStringLiteral("Swept Flange"),
         tabLabel, QStringLiteral("sweep"), QString(),
         QStringLiteral("Planned Phase 2: Sweep profile along non-linear/curved sheet edges")},
        {QStringLiteral("sheet.phase2.forming_tool"), QStringLiteral("Forming Tool / Louver / Lance"),
         tabLabel, QStringLiteral("sm_corners"), QString(),
         QStringLiteral("Planned Phase 2: Library die forming tools (louver, emboss, bridge lance)")},
        {QStringLiteral("sheet.phase2.stamp"), QStringLiteral("Stamp"),
         tabLabel, QStringLiteral("sm_laser_etch"), QString(),
         QStringLiteral("Planned Phase 2: Sketch-driven parametric die-less stamping")},
        {QStringLiteral("sheet.phase2.sm_gusset"), QStringLiteral("Sheet Metal Gusset"),
         tabLabel, QStringLiteral("gusset"), QString(),
         QStringLiteral("Planned Phase 2: Stamped stiffening rib across a 90 deg sheet bend")},
        {QStringLiteral("sheet.phase2.cross_break"), QStringLiteral("Cross-Break"),
         tabLabel, QStringLiteral("sm_sketched_bend"), QString(),
         QStringLiteral("Planned Phase 2: HVAC diagonal stiffening crease callout on large flat sheets")},
        {QStringLiteral("sheet.phase2.vent"), QStringLiteral("Vent"),
         tabLabel, QStringLiteral("sm_normal_cut"), QString(),
         QStringLiteral("Planned Phase 2: Parametric rib/spar ventilation cutout pattern")}
    };
    out.insert(out.end(), deferred.begin(), deferred.end());
}

} // namespace TubeCAD::AppShell
