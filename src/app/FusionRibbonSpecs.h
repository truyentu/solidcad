/**
 * @file FusionRibbonSpecs.h
 * @brief Declarative Fusion 360 workflow ribbon action catalog for FusionShellController
 */

#pragma once

#ifdef TUBECAD_HAS_FUSION_SHELL
#include <TubeCAD/App/Commands/CommandDescriptor.h>

namespace TubeCAD::AppShell {

using Tab = TubeCAD::App::WorkflowTab;

struct RibbonActionSpec {
    Tab tab;
    const char* group;
    const char* id;
    const char* label;
    const char* icon;
    const char* tooltip;
    bool checkable;
};

inline constexpr RibbonActionSpec kRibbonSpecs[] = {
    // Tab 1: Scan & Prep
    {Tab::ScanPrep, "Import",  "scan.import_stl",   "Import STL",   "import_stl",     "Import 3D scan STL mesh (Ctrl+O)", false},
    {Tab::ScanPrep, "Import",  "scan.open_project", "Open Project", "open_project",   "Open TubeCAD project (.tcproj, .tubeproj)", false},
    {Tab::ScanPrep, "Import",  "scan.save_project", "Save Project", "save_project",   "Save TubeCAD project (.tcproj) (Ctrl+S)", false},
#ifdef TUBECAD_NEW_MODEL
    {Tab::ScanPrep, "Prepare", "scan.caliper",        "2-Pt Caliper",  "caliper",        "Calibrate STL scale from 2 reference points", false},
    {Tab::ScanPrep, "Prepare", "scan.crop_box",       "Crop Box",      "crop_box",       "Restrict active STL workzone with 3D crop box", false},
    {Tab::ScanPrep, "Prepare", "scan.clean_islands",  "Clean Islands", "clean_islands",  "Hide small detached floating scan noise islands", false},
    {Tab::ScanPrep, "Prepare", "scan.measure",        "Measure",       "measure",        "Measure 3D distance, angle, or 3-point radius on scan", false},
    {Tab::ScanPrep, "Align",   "scan.align_321",      "3-2-1 Align",   "align_321",      "Align scan to world XYZ via rigid 3-2-1 datum transform", false},
    {Tab::ScanPrep, "Align",   "scan.symmetry_plane", "Symmetry",      "symmetry_plane", "Fit bilateral symmetry plane with Symmetric ICP", false},
#endif
    {Tab::ScanPrep, "Display", "scan.xray",         "X-Ray",        "xray_view",    "Toggle X-Ray depth-peeling translucency (X)", true},
    {Tab::ScanPrep, "Display", "scan.reset_view",   "Reset View",   "reset_view",   "Fit model in 3D viewport (R)", false},
    {Tab::ScanPrep, "Display", "scan.iso_view",     "Isometric",    "iso_view",     "Switch to Isometric camera view (0)", false},
    // Tab 2: Datum (STL)
#ifdef TUBECAD_NEW_MODEL
    {Tab::DatumSTL, "Fit (STL)", "datum.fit_plane",       "Fit Plane",    "fit_plane",       "Fit datum plane from STL scan surface (Magic Wand / Brush / 3-Pt)", false},
    {Tab::DatumSTL, "Fit (STL)", "datum.fit_cylinder",    "Fit Cylinder", "fit_cylinder",    "Fit tube/cylinder axis via RANSAC + Levenberg-Marquardt", false},
    {Tab::DatumSTL, "Fit (STL)", "datum.stud_bolt",       "Stud/Bolt",    "stud_bolt",       "1-click stud/bolt extractor (base point + axis + thread)", false},
    {Tab::DatumSTL, "Fit (STL)", "datum.sphere_target",   "Sphere",       "sphere_target",   "Fit calibration target sphere center & diameter", false},
    {Tab::DatumSTL, "Construct", "datum.point",           "Point",        "datum_point",     "Create 3D reference datum point on STL scan or XYZ", false},
    {Tab::DatumSTL, "Construct", "datum.line_2pt",        "Line",         "datum_line",      "Create 3D reference datum line/axis through 2 points", false},
    {Tab::DatumSTL, "Construct", "datum.construct_plane", "Plane",        "construct_plane", "Construct SolidWorks Reference Plane (3-Point, Offset, Angle, Midplane, Line+Pt)", false},
    {Tab::DatumSTL, "Construct", "datum.live_slice",      "Live Slice",   "live_slice",      "Live STL cross-section contour with hardware Auto-Clip", false},
    {Tab::DatumSTL, "Construct", "datum.new_sketch",      "Sketch",       "sketch_new",      "Start a 2D Sketch directly on the selected Reference Plane", false},
#endif
    {Tab::DatumSTL, "Tube Pick", "datum.pick_point",      "Pick Point",   "pick_point",   "Pick reference points on STL mesh (P)", true},
    {Tab::DatumSTL, "Tube Pick", "datum.snap_centerline", "Snap Axis",    "snap_axis",    "RANSAC snap to tube centerline (Shift+S)", true},
    {Tab::DatumSTL, "Tube Pick", "datum.auto_centerline", "Auto Axis",    "tube_route",   "Extract tube centerline automatically (Ctrl+E)", false},
    {Tab::DatumSTL, "Views",     "datum.iso",             "Iso",          "iso_view",     "Isometric view (0)", false},
    {Tab::DatumSTL, "Views",     "datum.front",           "Front",        "view_front",   "Front orthographic view (1)", false},
    {Tab::DatumSTL, "Views",     "datum.top",             "Top",          "view_top",     "Top orthographic view (2)", false},
    // Tab 3: 3D Part
#ifdef TUBECAD_NEW_MODEL
    {Tab::Solid3D, "Create",  "part.new_sketch",     "Sketch",  "sketch_new",    "Create a 2D parametric sketch on a plane or face", false},
    {Tab::Solid3D, "Create",  "part.extrude",        "Extrude", "extrude",       "Extrude a closed 2D sketch into a 3D solid or Up to STL", false},
    {Tab::Solid3D, "Create",  "part.cut_extrude",    "Cut",     "cut_extrude",   "Cut material from an active solid body using a closed sketch", false},
    {Tab::Solid3D, "Create",  "part.revolve",        "Revolve", "revolve",       "Boss or Cut Revolve around Auto Centerline, Sketch Y/X, or 3D Axis", false},
    {Tab::Solid3D, "Create",  "part.rib",            "Rib",     "rib",           "Build structural stiffener Rib / Web from an open 2D sketch line", false},
    {Tab::Solid3D, "Create",  "part.sweep",          "Sweep",   "sweep",         "Sweep a closed 2D profile sketch along a path sketch", false},
    {Tab::Solid3D, "Create",  "part.loft",           "Loft",    "loft",          "Loft a solid transition between two closed section sketches", false},
    {Tab::Solid3D, "Modify",  "part.hole_wizard",    "Hole",    "hole_wizard",   "Metric Hole Wizard with live DIN 3124 virtual wrench clearance check", false},
    {Tab::Solid3D, "Modify",  "part.offset_face",    "Offset",  "offset_face",   "Push or pull a 3D solid face directly", false},
    {Tab::Solid3D, "Modify",  "part.shell",          "Shell",   "shell",         "Hollow a 3D solid body (click faces to open, or 0 faces for cavity)", false},
    {Tab::Solid3D, "Modify",  "part.split_body",     "Split",   "split_body",    "Split an active 3D solid body into 2 clamp halves with optional gap", false},
    {Tab::Solid3D, "Modify",  "part.pattern_3d",     "Pattern", "pattern_3d",    "Mirror, Linear, or Circular 3D pattern of an active solid body", false},
    {Tab::Solid3D, "Modify",  "part.transform_body", "Move",    "move_body",     "Rigidly translate or rotate an active 3D solid body", false},
    {Tab::Solid3D, "Modify",  "part.fillet",         "Fillet",  "fillet",        "Round edges on an active 3D solid body", false},
    {Tab::Solid3D, "Modify",  "part.chamfer",        "Chamfer", "chamfer",       "Bevel edges on an active 3D solid body", false},
    {Tab::Solid3D, "Select",  "part.select_other",   "SelOth",  "select_other",  "Select Other ray-hit disambiguation list (Alt+LMB)", false},
    {Tab::Solid3D, "Select",  "part.instant3d",      "Inst3D",  "instant3d",     "Toggle Instant3D live viewport drag ruler (5 mm / 0.5 mm snap)", true},
#endif
    {Tab::Solid3D, "History", "part.undo",           "Undo",    "undo",          "Undo last action (Ctrl+Z)", false},
    {Tab::Solid3D, "History", "part.redo",           "Redo",    "redo",          "Redo undone action (Ctrl+Y)", false},
    // Tab 4: Tube Frame
#ifdef TUBECAD_NEW_MODEL
    {Tab::TubeFrame, "Tube",      "tube.bent_tube",      "Bent Tube",     "tube_route",   "Create CNC bent tube from CLR die catalog with live Min Clamp check", false},
    {Tab::TubeFrame, "Tube",      "tube.cut_weld",       "Cut-Weld",      "cut_weld",     "Create straight cut-and-weld tube member (no CLR/YBC)", false},
    {Tab::TubeFrame, "Tube",      "tube.quick_notch",    "2-Click Notch", "tube_notch",   "2-click laser tube notch (4-axis ID wall compensation, OD, or Miter)", false},
    {Tab::TubeFrame, "Tube",      "tube.auto_notch_all", "Auto-Notch",    "auto_notch",   "Automatically detect and notch all intersecting tube frame junctions", false},
    {Tab::TubeFrame, "Tube",      "tube.mirror_tube",    "Mirror",        "mirror_tube",  "Mirror tube member across YZ/XZ/XY symmetry plane (DEC-SC-004)", false},
    {Tab::TubeFrame, "Fabricate", "tube.corner_gusset",  "Gusset",        "gusset",       "Build laser-cuttable triangular corner gusset plate with optional Tab & Slot", false},
    {Tab::TubeFrame, "Fabricate", "tube.end_cap",        "End Cap",       "end_cap",      "Build laser-cuttable Outward, Inward, or Internal Tube End Cap plate (1:1 DXF)", false},
    {Tab::TubeFrame, "Fabricate", "tube.welding_jig",    "Welding Jig",   "welding_jig",  "Generate 3D-printable FDM welding alignment jig and export fine STL", false},
    {Tab::TubeFrame, "Fabricate", "tube.dfm_check",      "DFM / TIG",     "dfm_check",    "Check STL collision clearance map and 360-deg TIG torch weldability", false},
#endif
    {Tab::TubeFrame, "Legacy",    "tube.roll_cage",      "Roll Cage",     "roll_cage",    "Focus Roll Cage Designer panel", false},
    {Tab::TubeFrame, "Legacy",    "tube.panel",          "Tube Builder",  "tube_builder", "Toggle legacy Tube Builder dock", true},
    {Tab::TubeFrame, "Legacy",    "tube.build",          "Build Tube",    "build_tube",   "Build 3D solid tube from PI points", false},
    {Tab::TubeFrame, "Export",    "tube.export_step",    "Export STEP",   "export_pack",  "Export built tube to STEP", false},
    {Tab::TubeFrame, "Export",    "tube.export_lra",     "Export LRA",    "export_lra",   "Export tube bend table (LRA CSV)", false},
    // Tab 5: Inspect & Export
#ifdef TUBECAD_NEW_MODEL
    {Tab::InspectExport, "Evaluate",     "eval.section_3d",   "Section 3D",   "section_3d",  "Hardware 3D Section View across CAD solids, Roll Cage tubes & STL", true},
    {Tab::InspectExport, "Evaluate",     "eval.mass_props",   "Mass Props",   "mass_props",  "Compute Mass (kg), Volume, Area, Principal Inertia & 3D COM marker", false},
    {Tab::InspectExport, "Solid Export", "part.import_step",  "Import STEP",  "import_step", "Import external hardware STEP solid into PartDocument", false},
    {Tab::InspectExport, "Solid Export", "export.part_step",  "Part STEP",    "export_pack", "Export active 3D solid part bodies to STEP (mm)", false},
    {Tab::InspectExport, "Solid Export", "export.flat_dxf",   "Flat DXF 1:1", "flat_dxf",    "Export flat plate solid to 1:1 laser-cut ASCII DXF R12", false},
#endif
    {Tab::InspectExport, "Bent STEP", "export.import_bent",       "Bent STEP",      "bent_step",       "Import bent tube STEP for analysis", false},
    {Tab::InspectExport, "Bent STEP", "export.convert_bent",      "Unfold Preview", "unfold_preview",  "Convert bent STEP to straight OD preview", false},
    {Tab::InspectExport, "Bent STEP", "export.step_only",         "STEP-Only Tube", "step_only_tube",  "Run STEP-only straight tube unfolding", false},
    {Tab::InspectExport, "Bent STEP", "export.sw_payload",        "SW Payload",     "sw_payload",      "Import SolidWorks tube payload folder", false},
    {Tab::InspectExport, "Laser Cut", "export.selected_straight", "Selected Tube",  "export_tube_one", "Export selected Roll Cage tube as straight notched STEP", false},
    {Tab::InspectExport, "Laser Cut", "export.all_straight",      "All Tubes",      "export_tube_all", "Batch export all Roll Cage tubes as straight notched STEP", false},
    {Tab::InspectExport, "History",   "export.undo",              "Undo",           "undo",          "Undo last action (Ctrl+Z)", false},
    {Tab::InspectExport, "History",   "export.redo",              "Redo",           "redo",          "Redo undone action (Ctrl+Y)", false},
    // Contextual Tab 6: SKETCH 2D (compact short-label strip for zero truncation at 1366x768)
#ifdef TUBECAD_NEW_MODEL
    {Tab::Sketch2D, "Draw",   "sketch.line",                "Line",   "sk_line",       "Draw 2D line segment with auto-relations & numeric input (click again or Esc to exit)", true},
    {Tab::Sketch2D, "Draw",   "sketch.centerline",          "CLine",  "sk_centerline", "Draw dashed 2D construction centerline (click again or Esc to exit)", true},
    {Tab::Sketch2D, "Draw",   "sketch.rect_flyout",         "Rect▾",  "sk_rect",       "Rectangle flyout: Center Rect, Corner Rect, or 3-Point Skewed Rect", true},
    {Tab::Sketch2D, "Draw",   "sketch.circle",              "Circle", "sk_circle",     "Draw 2D circle with direct diameter input (click again or Esc to exit)", true},
    {Tab::Sketch2D, "Draw",   "sketch.arc",                 "Arc",    "sk_arc",        "Draw 2D arc (click again or Esc to exit)", true},
    {Tab::Sketch2D, "Draw",   "sketch.slot",                "Slot",   "sk_slot",       "Create closed obround bolt slot", true},
    {Tab::Sketch2D, "Draw",   "sketch.polygon",             "Poly",   "sk_polygon",    "Create Inscribed (Across-Flats) or Circumscribed regular polygon", true},
    {Tab::Sketch2D, "Modify", "sketch.power_trim",          "PTrim",  "sk_trim",       "Drag cursor across segments to Power Trim (Shift+click to Extend)", true},
    {Tab::Sketch2D, "Modify", "sketch.fillet_2d",           "Fil2D",  "sk_fillet2d",   "2D Sketch Fillet with Virtual Sharp preservation & Equal Radius", true},
    {Tab::Sketch2D, "Modify", "sketch.chamfer_2d",          "Chm2D",  "sk_chamfer2d",  "2D Sketch Chamfer (Dist-Dist or Angle-Dist) with Virtual Sharp", true},
    {Tab::Sketch2D, "Modify", "sketch.offset",              "Offset", "sk_offset",     "Offset closed 2D profile outward or inward", true},
    {Tab::Sketch2D, "Modify", "sketch.mirror_2d",           "Mir2D",  "sk_mirror",     "Mirror 2D entities across Centerline with Equal coupling", true},
    {Tab::Sketch2D, "Modify", "sketch.pattern_2d",          "Pat2D",  "sk_pattern",    "Linear or Circular 2D Sketch Pattern with Skip Instances", true},
    {Tab::Sketch2D, "Modify", "sketch.mouse_hole",          "Relief", "sk_relief",     "Add laser-cut circular corner relief (Mouse Hole)", true},
    {Tab::Sketch2D, "Modify", "sketch.toggle_construction", "Constr", "sk_constr",     "Toggle construction geometry on selected entities (X)", false},
    {Tab::Sketch2D, "Ref",    "sketch.convert_entities",    "Conv3D", "sk_convert",    "Convert 3D solid/tube edges onto active Sketch plane", true},
    {Tab::Sketch2D, "Ref",    "sketch.intersection_curve",  "Isect",  "sk_intersect",  "Slice 3D Solid Bodies & Roll Cage Tubes with Sketch plane", true},
    {Tab::Sketch2D, "Ref",    "sketch.smart_fit_stl",       "FitSTL", "sk_fit_stl",    "Smart Fit active STL Live Section polylines into CAD lines/arcs", true},
    {Tab::Sketch2D, "Dim",    "sketch.dim",                 "Dim",    "sk_dim",        "Smart Dimension tool (click again or Esc to exit)", true},
    {Tab::Sketch2D, "3D",     "sketch.to_extrude",          "Extrude","extrude",       "Finish Sketch & launch Boss Extrude immediately", false},
    {Tab::Sketch2D, "3D",     "sketch.to_cut",              "Cut",    "cut_extrude",   "Finish Sketch & launch Cut Extrude immediately", false},
    {Tab::Sketch2D, "3D",     "sketch.to_revolve",          "Revolve","revolve",       "Finish Sketch & launch Revolve immediately", false},
#endif
};

} // namespace TubeCAD::AppShell
#endif
