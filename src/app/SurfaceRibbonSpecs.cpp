// src/app/SurfaceRibbonSpecs.cpp
#include "SurfaceRibbonSpecs.h"

namespace TubeCAD::AppShell {

void appendSurfaceRibbonSpecs(std::vector<TubeCAD::UI::RibbonCommandItemSpec>& out)
{
    using Tab = TubeCAD::UI::ModernDomainTab;
    using Tier = TubeCAD::UI::RibbonItemTier;
    using Sub = TubeCAD::UI::SplitSubActionSpec;

    // Exact 17 buttons (6 Hero + 3 SplitHero + 8 CompactStack, 17 unique SVGs, 0 "▾" in SplitHero labels)
    const std::vector<TubeCAD::UI::RibbonCommandItemSpec> sf = {
        // Group 1: Start & Scan (4 items: 2 SplitHero + 2 CompactStack)
        {Tab::SurfaceSubD, QStringLiteral("Start & Scan"), Tier::SplitHero, QStringLiteral("surf.new_or_finish"),
         QStringLiteral("Sub-D"), QStringLiteral("sf_subd_start"),
         QStringLiteral("Enter Sub-D edit mode or Finish Sub-D to convert to Direct C2 NURBS B-Rep"), false, {
             Sub{QStringLiteral("surf.convert_settings"), QStringLiteral("Convert Settings (Direct C2 / 1-to-1)"),
                 QStringLiteral("sf_subd_finish"), QStringLiteral("Configure isolation level, Bfr G1 refinement & packing mode")},
             Sub{QStringLiteral("surf.keep_open_shell"), QStringLiteral("Keep Open Shell (BodyKind::SurfaceShell)"),
                 QStringLiteral("sf_subd_start"), QStringLiteral("Keep converted B-Rep as an open SurfaceShell body")},
             Sub{QStringLiteral("surf.cancel_session"), QStringLiteral("Cancel Sub-D Session (Discard Local)"),
                 QStringLiteral("sf_subd_start"), QStringLiteral("Discard local Sub-D cage edits and return to Idle3D")}
         }},
        {Tab::SurfaceSubD, QStringLiteral("Start & Scan"), Tier::SplitHero, QStringLiteral("surf.create_prim"),
         QStringLiteral("Create"), QStringLiteral("sf_create_prim"),
         QStringLiteral("Create Plane Sheet (click arrow for Box, Cylinder, Torus, Cone, Draw on Plane, Sub-D Loft, Offset Wrap)"), false, {
             Sub{QStringLiteral("surf.create_plane"), QStringLiteral("Plane Sheet (200x120 · 6x4)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Create flat Sub-D quad sheet primitive")},
             Sub{QStringLiteral("surf.create_box"), QStringLiteral("Box Primitive (100^3)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Create closed Sub-D box primitive")},
             Sub{QStringLiteral("surf.create_cylinder"), QStringLiteral("Cylinder (R50x120)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Create open Sub-D cylinder primitive")},
             Sub{QStringLiteral("surf.create_torus"), QStringLiteral("Torus Primitive (R60 / r18)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Create 100% quad manifold Sub-D torus primitive (SF-02)")},
             Sub{QStringLiteral("surf.create_cone"), QStringLiteral("Cone / Frustum (Pure Quad Cap)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Create 100% quad manifold Sub-D cone or frustum primitive (SF-02)")},
             Sub{QStringLiteral("surf.draw_on_plane"), QStringLiteral("Draw on Plane (3D Reference)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Draw pure-quad Sub-D patch on any 3D ReferencePlane (SF-02)")},
             Sub{QStringLiteral("surf.create_loft"), QStringLiteral("Sub-D Loft (>= 2 Sketches)"),
                 QStringLiteral("sf_create_prim"), QStringLiteral("Loft smooth Sub-D cage across closed sketch sections")},
             Sub{QStringLiteral("surf.create_offset_wrap"), QStringLiteral("Offset Wrap +12 mm (Keep-Out)"),
                 QStringLiteral("sf_keep_out"), QStringLiteral("Generate offset fairing wrap around active Keep-Out / scan bounds")}
         }},
        {Tab::SurfaceSubD, QStringLiteral("Start & Scan"), Tier::CompactStack, QStringLiteral("surf.smart_roi"),
         QStringLiteral("Smart Scan ROI"), QStringLiteral("sf_smart_roi"),
         QStringLiteral("Zero-copy Smart Scan ROI (Box / Lasso / Plane / Curved Wand) with Keep Selected Holes"), false, {}},
        {Tab::SurfaceSubD, QStringLiteral("Start & Scan"), Tier::CompactStack, QStringLiteral("surf.auto_quad_wrap"),
         QStringLiteral("Auto-Quad Wrap"), QStringLiteral("sf_auto_quad"),
         QStringLiteral("1-click 100% pure quad wrap (100..1200 quads, multi-scale crease filter +-1.8 mm)"), false, {}},

        // Group 2: Sub-D Model (5 items: 2 Hero + 3 CompactStack)
        {Tab::SurfaceSubD, QStringLiteral("Sub-D Model"), Tier::Hero, QStringLiteral("surf.edit_cage"),
         QStringLiteral("Edit\nCage"), QStringLiteral("sf_edit_cage"),
         QStringLiteral("Direct Sub-D cage editing: 4/5/6/7 filter, Triad [W], [A] Additive, [Shift] Relax, [G] Magnet"), true, {}},
        {Tab::SurfaceSubD, QStringLiteral("Sub-D Model"), Tier::Hero, QStringLiteral("surf.quad_draw"),
         QStringLiteral("Quad\nDraw"), QStringLiteral("sf_quad_draw"),
         QStringLiteral("Draw quads directly on scan mesh or Wrap Around chassis tubes"), true, {}},
        {Tab::SurfaceSubD, QStringLiteral("Sub-D Model"), Tier::CompactStack, QStringLiteral("surf.loop_knife"),
         QStringLiteral("Loop / Knife"), QStringLiteral("sf_loop_knife"),
         QStringLiteral("Insert Edge Loop (50% midpoint snap), Offset Loop, Knife Split, or Chamfer Edge"), false, {}},
        {Tab::SurfaceSubD, QStringLiteral("Sub-D Model"), Tier::CompactStack, QStringLiteral("surf.bridge_fill"),
         QStringLiteral("Bridge / Fill"), QStringLiteral("sf_bridge_fill"),
         QStringLiteral("Context-aware Bridge, Quad Fill, Smart Fill, Merge / Sew, Subdivide, or Dissolve [B]"), false, {}},
        {Tab::SurfaceSubD, QStringLiteral("Sub-D Model"), Tier::CompactStack, QStringLiteral("surf.return_flange"),
         QStringLiteral("Return Flange"), QStringLiteral("sf_return_flange"),
         QStringLiteral("Fold mounting return flange (15-25 mm) along open Sub-D border tagged SubDFlange"), false, {}},

        // Group 3: Shape & Guide (4 items: 1 Hero + 3 CompactStack)
        {Tab::SurfaceSubD, QStringLiteral("Shape & Guide"), Tier::Hero, QStringLiteral("surf.crease_brush"),
         QStringLiteral("Crease\nBrush"), QStringLiteral("sf_crease_brush"),
         QStringLiteral("Paint semi-sharp crease weight (0/30/60/100%) with Auto-Fade Dart Tips [C]"), true, {}},
        {Tab::SurfaceSubD, QStringLiteral("Shape & Guide"), Tier::CompactStack, QStringLiteral("surf.live_symmetry"),
         QStringLiteral("Live Symmetry"), QStringLiteral("sf_live_symmetry"),
         QStringLiteral("Scan-linked Live Symmetry across ICP/Datum plane with auto-weld <= 0.5 mm & G1 lock [M]"), true, {}},
        {Tab::SurfaceSubD, QStringLiteral("Shape & Guide"), Tier::CompactStack, QStringLiteral("surf.flatten_pin"),
         QStringLiteral("Flatten / Pin"), QStringLiteral("sf_flatten_pin"),
         QStringLiteral("3-tab card: Flatten (SubDFlatPad <= 0.01 mm), Pin / Free-Pull zones, CAD Match G0/G1/G2"), false, {}},
        {Tab::SurfaceSubD, QStringLiteral("Shape & Guide"), Tier::CompactStack, QStringLiteral("surf.keep_out"),
         QStringLiteral("Keep-Out Guard"), QStringLiteral("sf_keep_out"),
         QStringLiteral("Manage Keep-Out clearance [K], 4 Wheel Arch Envelopes (Q4), and Auto Push-Out"), false, {}},

        // Group 4: Fit & Thicken (2 items: 2 Hero)
        {Tab::SurfaceSubD, QStringLiteral("Fit & Thicken"), Tier::Hero, QStringLiteral("surf.shrink_wrap"),
         QStringLiteral("Shrink\nWrap"), QStringLiteral("sf_shrink_wrap"),
         QStringLiteral("Inverse limit-surface Shrink Wrap (L0/L1/L2 Local-Frame LOD) respecting Pin & Free-Pull zones"), false, {}},
        {Tab::SurfaceSubD, QStringLiteral("Fit & Thicken"), Tier::Hero, QStringLiteral("surf.thicken"),
         QStringLiteral("Thicken\nShell"), QStringLiteral("sf_thicken"),
         QStringLiteral("Diagnostic Thicken + Power Shell 5.0 (Variable-t / Open Faces), Soft Bevel & Mold Offset"), false, {}},

        // Group 5: Solid & Panels (2 items: 1 SplitHero + 1 Hero #17)
        {Tab::SurfaceSubD, QStringLiteral("Solid & Panels"), Tier::SplitHero, QStringLiteral("surf.trim_split"),
         QStringLiteral("Trim / Split"), QStringLiteral("sf_trim_split"),
         QStringLiteral("Overbuild & Trim (click arrow for Split Panels, Extract 3D Curve, or Export STEP)"), false, {
             Sub{QStringLiteral("surf.overbuild_trim"), QStringLiteral("Overbuild && Trim (Sketch 2D)"),
                 QStringLiteral("sf_trim_split"), QStringLiteral("Trim Solid or SurfaceShell cleanly with analytic 2D Sketch")},
             Sub{QStringLiteral("surf.split_panels"), QStringLiteral("Split Panels + Gap (3-5 mm)"),
                 QStringLiteral("sf_trim_split"), QStringLiteral("Split Master Shell into multi-body panels with stable panelUid")},
             Sub{QStringLiteral("surf.extract_3d_curve"), QStringLiteral("Extract 3D Curve (Sub-D -> Sweep)"),
                 QStringLiteral("sf_trim_split"), QStringLiteral("Extract C2 cubic B-Spline 3D curve wire from Sub-D edges for SweepFeature (SF-28)")},
             Sub{QStringLiteral("surf.export_step"), QStringLiteral("Export STEP (Solid / SurfaceShell)"),
                 QStringLiteral("export_tube_all"), QStringLiteral("Export active Solid and optional SurfaceShell bodies to STEP (Q3)")}
         }},
        {Tab::SurfaceSubD, QStringLiteral("Solid & Panels"), Tier::Hero, QStringLiteral("surf.fairing_boss"),
         QStringLiteral("Fairing\nBoss"), QStringLiteral("sf_fairing_boss"),
         QStringLiteral("1-click Up-to-Fairing Boss (+0.4 mm embed into SubDInnerSkin, hard OuterSkinUntouched lock)"), false, {}}
    };

    out.insert(out.end(), sf.begin(), sf.end());
}

void appendSurfaceWave2FinderItems(std::vector<TubeCAD::UI::FinderCommandItem>& out)
{
    const QString tabLabel = QStringLiteral("Surface / Sub-D (Wave 2)");
    const std::vector<TubeCAD::UI::FinderCommandItem> wave2Live = {
        {QStringLiteral("surf.wave2.torus_cone"), QStringLiteral("Create Torus / Cone / Draw on Plane"),
         tabLabel, QStringLiteral("sf_create_prim"), QString(),
         QStringLiteral("SF-02: Create 100% quad Torus, Cone/Frustum (pureQuadCap), or Draw on 3D ReferencePlane")},
        {QStringLiteral("surf.wave2.align_collinear"), QStringLiteral("Align Collinear / Parallel / Equal Length"),
         tabLabel, QStringLiteral("sf_flatten_pin"), QString(),
         QStringLiteral("SF-10: Align Sub-D edges Collinear, Parallel, Perpendicular, or Equal Length with Pin protection")},
        {QStringLiteral("surf.wave2.curve_deform"), QStringLiteral("Curve Deform / Bend / Twist / Taper / Hinge"),
         tabLabel, QStringLiteral("sf_edit_cage"), QString(),
         QStringLiteral("SF-22: Deform Sub-D cage (Bend, Twist, Taper, Hinge, Curve Deform RMF) or Quadize to 100% quad")},
        {QStringLiteral("surf.wave2.bake_lod"), QStringLiteral("Bake into Multi-Res LOD (L1-L2 Local Frame)"),
         tabLabel, QStringLiteral("sf_shrink_wrap"), QString(),
         QStringLiteral("SF-24: Bake & switch Multi-Res Local-Frame Darboux LOD (L0 / L1 / L2, <= 8,000 quads)")},
        {QStringLiteral("surf.wave2.g2_match"), QStringLiteral("G2 Curvature Match && 3D Sketch from Sub-D"),
         tabLabel, QStringLiteral("sf_flatten_pin"), QString(),
         QStringLiteral("SF-28: Match Sub-D border to CAD with G2 Curvature & Extract C2 3D Curve wire for Sweep")},
        {QStringLiteral("surf.wave2.dimension_subd"), QStringLiteral("Dimension-Driven Sub-D / Power Shell 5.0"),
         tabLabel, QStringLiteral("sf_thicken"), QString(),
         QStringLiteral("SF-31: Solve parametric Sub-D Dimensions (<= 0.01 mm) & Power Shell 5.0 Variable-t / Open Faces")}
    };
    out.insert(out.end(), wave2Live.begin(), wave2Live.end());
}

} // namespace TubeCAD::AppShell
