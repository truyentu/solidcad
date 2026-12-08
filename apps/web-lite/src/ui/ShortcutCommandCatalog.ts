// apps/web-lite/src/ui/ShortcutCommandCatalog.ts
// Complete [S] Command Search registry covering Sketch, Datum, Solid (17), Tube, Sheet Metal (17 + Drawer/FoldSim/DXF),
// and Surface / Sub-D Wave 1–2 (28 ops + Edit Cage + Export STEP Q3) (<= 450 lines).

import type { WorkspaceStore } from '../state/WorkspaceStore';
import { exportSheetDxfDownload, resolveDefaultSheetPartId } from '../tools/SheetMetalTools';
import type { SketchController2D } from '../tools/SketchTools2D';
import { openSolidFeatureCard } from '../tools/SolidFeatureTools';
import type { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';

export interface ShortcutCommandEntry {
  readonly id: string;
  readonly label: string;
  readonly keywords: string;
  readonly run: () => void;
}

export interface ShortcutCatalogCallbacks {
  readonly onOpenCustomCard: (cardId: string, title: string) => void;
  readonly onToggleBendTableDrawer?: () => void;
  readonly onToggleFoldSimBar?: () => void;
  readonly onSurfaceAction?: (actionId: string, title: string) => void;
}

export function buildShortcutCommandEntries(
  store: WorkspaceStore,
  sketchCtrl: SketchController2D,
  quickNotchCtrl: QuickNotchTwoClickController,
  cb: ShortcutCatalogCallbacks
): ShortcutCommandEntry[] {
  const openCard = (id: string, title: string) => () => cb.onOpenCustomCard(id, title);
  const runSurf = (id: string, title: string) => () => {
    if (cb.onSurfaceAction) cb.onSurfaceAction(id, title);
    else cb.onOpenCustomCard(id, title);
  };

  const entries: ShortcutCommandEntry[] = [
    // Sketch / Datum / Scan / Tube / Inspect
    { id: 'sketch.create', label: '✏️ Create 2D Sketch', keywords: 'sketch 2d plane draw', run: () => void sketchCtrl.createAndEnterSketchOnTarget(store.selectedEntity.value) },
    { id: 'datum.fit_plane', label: '▭ Fit Plane on STL Scan', keywords: 'datum plane stl fit', run: openCard('datum.fit_plane', 'Fit Plane on STL Scan') },
    { id: 'datum.fit_cylinder', label: '⌭ Fit Cylinder Axis on STL', keywords: 'datum cylinder axis stl', run: openCard('datum.fit_cylinder', 'Fit Cylinder Axis on STL') },
    { id: 'datum.extract_stud', label: '🔩 1-Click Stud Extractor', keywords: 'stud bolt datum extract', run: openCard('datum.extract_stud', '1-Click Stud Extractor') },
    { id: 'datum.offset_plane', label: '⇅ Offset / Angle Datum Plane', keywords: 'offset plane datum', run: openCard('datum.offset_plane', 'Construct Offset / Oblique Plane') },
    { id: 'scan.set_live_section', label: '✂️ Live Section Slice', keywords: 'slice section stl', run: openCard('scan.set_live_section', 'Live Section Slice') },
    { id: 'tube.bent_member', label: '➰ Route CNC BentTube', keywords: 'tube bend rollcage pipe', run: openCard('tube.bent_member', 'Route CNC BentTube') },
    { id: 'tube.cut_weld_member', label: '📏 Create CutWeldMember', keywords: 'tube straight cut weld', run: openCard('tube.cut_weld_member', 'Create CutWeldMember') },
    { id: 'tube.quick_notch', label: '⚡ 2-Click Quick Notch (Laser ID)', keywords: 'notch cope miter tube laser', run: () => quickNotchCtrl.activate() },
    { id: 'tube.corner_gusset', label: '◢ Corner Gusset Plate', keywords: 'gusset plate weldment tube', run: openCard('tube.corner_gusset', 'Corner Gusset Plate') },
    { id: 'tube.end_cap', label: '⬭ Tube End Cap', keywords: 'endcap cap tube', run: openCard('tube.end_cap', 'Tube End Cap') },
    { id: 'inspect.measure', label: '📏 3D Measure Distance / Angle', keywords: 'measure inspect distance angle', run: openCard('inspect.measure', '3D Measure') },

    // Sheet Metal (Tab 5 — full SM-S1..SM-S7 + Bend Table + Fold Sim + 5-Layer DXF)
    { id: 'sheet.set_rule', label: '⚙️ Sheet Metal: Shop Rule', keywords: 'sm sheet rule kfactor vdie ss400 inox', run: openCard('sheet.set_rule', 'Shop Sheet-Metal Rule') },
    { id: 'sheet.base_flange', label: '📐 Sheet Metal: Base Flange / Tab', keywords: 'sm sheet base flange tab', run: openCard('sheet.base_flange', 'Base Flange / Tab') },
    { id: 'sheet.edge_flange', label: '⤴ Sheet Metal: Edge Flange', keywords: 'sm sheet edge flange bend', run: openCard('sheet.edge_flange', 'Edge Flange') },
    { id: 'sheet.miter_flange', label: '📐 Sheet Metal: Miter Flange', keywords: 'sm sheet miter flange', run: openCard('sheet.miter_flange', 'Miter Flange') },
    { id: 'sheet.hem', label: '↪ Sheet Metal: Hem', keywords: 'sm sheet hem closed open teardrop rolled', run: openCard('sheet.hem', 'Sheet Metal Hem') },
    { id: 'sheet.jog', label: '⚡ Sheet Metal: Jog', keywords: 'sm sheet jog offset step', run: openCard('sheet.jog', 'Sheet Metal Jog') },
    { id: 'sheet.sketched_bend', label: '⟋ Sheet Metal: Sketched Bend', keywords: 'sm sheet sketched bend', run: openCard('sheet.sketched_bend', 'Sketched Bend') },
    { id: 'sheet.normal_cut', label: '◻ Sheet Metal: Normal Cut Opening', keywords: 'sm sheet normal cut hole slot', run: openCard('sheet.normal_cut', 'Normal Cut Opening') },
    { id: 'sheet.bend_notch', label: '⌵ Sheet Metal: Bend Relief Notch', keywords: 'sm sheet bend notch relief', run: openCard('sheet.bend_notch', 'Bend Relief Notch') },
    { id: 'sheet.laser_etch', label: '✒ Sheet Metal: Laser Etch Marking', keywords: 'sm sheet laser etch mark', run: openCard('sheet.laser_etch', 'Laser Etch Marking') },
    { id: 'sheet.closed_corner', label: '◿ Sheet Metal: Closed / Welded Corner', keywords: 'sm sheet closed welded corner', run: openCard('sheet.closed_corner', 'Closed / Welded Corner') },
    { id: 'sheet.break_corner', label: '╭ Sheet Metal: Break Corner', keywords: 'sm sheet break corner chamfer fillet', run: openCard('sheet.break_corner', 'Break Corner (Chamfer / Fillet)') },
    { id: 'sheet.corner_relief', label: '◎ Sheet Metal: Corner Relief', keywords: 'sm sheet corner relief', run: openCard('sheet.corner_relief', 'Corner Relief') },
    { id: 'sheet.tab_and_slot', label: '🧩 Sheet Metal: Tab & Slot', keywords: 'sm sheet tab slot weld fixture', run: openCard('sheet.tab_and_slot', 'Sheet Tab & Slot') },
    { id: 'sheet.convert_solid', label: '🔄 Sheet Metal: Convert Solid', keywords: 'sm sheet convert solid body', run: openCard('sheet.convert_solid', 'Convert Solid to Sheet Metal') },
    { id: 'sheet.unfold_step', label: '📄 Sheet Metal: Unfold STEP (RAM)', keywords: 'sm sheet unfold step recognize flat', run: openCard('sheet.unfold_step', 'Recognize & Unfold STEP (RAM)') },
    {
      id: 'sheet.bend_table',
      label: '📋 Sheet Metal: Bend Table & Press-Brake DFM',
      keywords: 'sm sheet bend table dfm csv k-factor',
      run: () => {
        if (cb.onToggleBendTableDrawer) cb.onToggleBendTableDrawer();
        else store.domainUi.openBendTableDrawer(resolveDefaultSheetPartId(store) ?? null, 'bends');
      },
    },
    {
      id: 'sheet.fold_sim',
      label: '🎞 Sheet Metal: Fold Simulation (0–100%)',
      keywords: 'sm sheet fold sim animation press brake punch',
      run: () => {
        if (cb.onToggleFoldSimBar) cb.onToggleFoldSimBar();
        else store.domainUi.openFoldSim(resolveDefaultSheetPartId(store) ?? null);
      },
    },
    {
      id: 'sheet.export_dxf',
      label: '📐 Sheet Metal: Export 5-Layer DXF',
      keywords: 'sm sheet export dxf flat pattern 5 layer laser',
      run: () => {
        const pid = resolveDefaultSheetPartId(store);
        void exportSheetDxfDownload(store, pid, pid ? `SM${pid}_flat_5layer.dxf` : 'sheet_flat_5layer.dxf');
      },
    },

    // Surface / Sub-D Wave 1 + Wave 2 (Tab 6 — all 28 ops + Edit Cage + Export STEP Q3)
    { id: 'surface.subd_primitive', label: '🌊 Surface: Sub-D Primitive (Patch / Box / Cyl)', keywords: 'sf surface subd primitive curved patch fairing', run: runSurf('surface.subd_primitive', 'Sub-D Primitive') },
    { id: 'surface.subd_loft', label: '⬠ Surface: Sub-D Loft', keywords: 'sf surface subd loft fairing', run: runSurf('surface.subd_loft', 'Sub-D Loft') },
    { id: 'surface.subd_offset_wrap', label: '◎ Surface: Sub-D Offset Wrap', keywords: 'sf surface subd offset wrap scan', run: runSurf('surface.subd_offset_wrap', 'Sub-D Offset Wrap') },
    { id: 'surface.subd_torus', label: '⭕ Surface: Sub-D Torus (Wave 2)', keywords: 'sf surface subd torus ring wave2', run: runSurf('surface.subd_torus', 'Sub-D Torus') },
    { id: 'surface.subd_cone', label: '▲ Surface: Sub-D Cone / Frustum (Pure Quad Cap)', keywords: 'sf surface subd cone frustum quad cap wave2', run: runSurf('surface.subd_cone', 'Sub-D Cone / Frustum') },
    { id: 'surface.subd_draw_on_plane', label: '✏️ Surface: Sub-D Draw on Plane', keywords: 'sf surface subd draw plane polygon datum wave2', run: runSurf('surface.subd_draw_on_plane', 'Sub-D Draw on Plane') },
    { id: 'surface.scan_smart_roi', label: '🎯 Surface: Smart Scan ROI', keywords: 'sf surface scan roi flood plane cut box', run: runSurf('surface.scan_roi', 'Smart Scan ROI') },
    { id: 'surface.auto_quad_wrap', label: '🕸 Surface: Auto-Quad Wrap (Retopo)', keywords: 'sf surface auto quad wrap retopo instant meshes', run: runSurf('surface.auto_quad_wrap', 'Auto-Quad Wrap') },
    { id: 'surface.edit_cage', label: '✏️ Surface: Edit Sub-D Cage (Triad & Quick Ops)', keywords: 'sf surface edit cage triad pin extrude subdivide region', run: runSurf('surface.edit_cage', 'Edit Sub-D Cage') },
    { id: 'surface.crease_edges', label: '⚡ Surface: Crease Edges', keywords: 'sf surface crease sharp edges', run: runSurf('surface.crease_edges', 'Crease Edges') },
    { id: 'surface.live_symmetry', label: '⇆ Surface: Live Symmetry Plane', keywords: 'sf surface live symmetry mirror internal', run: runSurf('surface.symmetry', 'Live Symmetry') },
    { id: 'surface.flatten_pad', label: '▭ Surface: Flatten Mounting Pad', keywords: 'sf surface flatten pad planar boss', run: runSurf('surface.flatten_pad', 'Flatten Pad') },
    { id: 'surface.subd_align_geom', label: '📐 Surface: Align Geometry (Collinear / Parallel / Equal)', keywords: 'sf surface align geom collinear parallel perpendicular equal length wave2', run: runSurf('surface.subd_align_geom', 'Align Geometry') },
    { id: 'surface.subd_deform', label: '🌀 Surface: Deform (Bend / Twist / Taper / Hinge / Curve)', keywords: 'sf surface deform bend twist taper hinge curve wave2', run: runSurf('surface.subd_deform', 'Sub-D Deformer') },
    { id: 'surface.subd_quadize', label: '⊞ Surface: Quadize Cage', keywords: 'sf surface quadize triangles quads wave2', run: runSurf('surface.subd_quadize', 'Sub-D Quadize') },
    { id: 'surface.shrink_wrap_lod', label: '🧲 Surface: Shrink Wrap & Multi-Res LOD (L0/L1/L2)', keywords: 'sf surface shrink wrap multires lod darboux l0 l1 l2 wave2', run: runSurf('surface.shrink_wrap_lod', 'Shrink Wrap & Multi-Res LOD') },
    { id: 'surface.keepout', label: '🛡 Surface: Keep-Out Guard & Clearance Check', keywords: 'sf surface keepout guard clearance', run: runSurf('surface.keepout', 'Keep-Out Guard & Auto Push-Out') },
    { id: 'surface.wheel_arch_envelopes', label: '🛞 Surface: 4-Wheel Arch Envelopes', keywords: 'sf surface wheel arch tire steering bump rebound keepout', run: runSurf('surface.wheel_arch_envelopes', '4-Wheel Arch Envelopes') },
    { id: 'surface.auto_push_out', label: '⬆ Surface: Auto Push-Out Clearance', keywords: 'sf surface auto push out clearance keepout pushout', run: runSurf('surface.auto_push_out', 'Auto Push-Out Clearance') },
    { id: 'surface.subd_thicken', label: '🧱 Surface: Diagnostic Thicken (Solid Shell)', keywords: 'sf surface diagnostic thicken solid wall thickness', run: runSurf('surface.subd_thicken', 'Diagnostic Thicken / Power Shell 5.0') },
    { id: 'surface.subd_power_shell', label: '🧱 Surface: Power Shell 5.0 (Variable-t / Open Faces)', keywords: 'sf surface thicken power shell variable thickness pierced open relief wave2', run: runSurf('surface.subd_power_shell', 'Power Shell 5.0 (Variable-t)') },
    { id: 'surface.subd_dimension_solve', label: '📐 Surface: Sub-D Parametric Dimensions', keywords: 'sf surface dimensions constraint solver distance angle pin wave2', run: runSurf('surface.dimensions', 'Sub-D Dimensions') },
    { id: 'surface.subd_g2_match', label: '🔗 Surface: G2 Curvature CAD Match', keywords: 'sf surface g2 match curvature tangent cad edge face wave2', run: runSurf('surface.g2_match', 'G2 Curvature Match') },
    { id: 'surface.subd_3d_curve', label: '〰 Surface: Extract 3D Curve -> Sweep Along Curve', keywords: 'sf surface 3d curve bspline sweep pipe trim wave2', run: runSurf('surface.subd_3d_curve', 'Extract 3D Curve') },
    { id: 'surface.overbuild_trim', label: '✂️ Surface: Overbuild & Trim', keywords: 'sf surface overbuild trim cut boundary', run: runSurf('surface.overbuild_trim', 'Overbuild & Trim') },
    { id: 'surface.split_panels', label: '⊞ Surface: Split Panels + Gap', keywords: 'sf surface split panels gap seam', run: runSurf('surface.split_panels', 'Split Panels + Gap') },
    { id: 'surface.fairing_boss', label: '🔩 Surface: Fairing Mounting Boss', keywords: 'sf surface fairing boss embed outer skin', run: runSurf('surface.fairing_boss', 'Fairing Boss') },
    { id: 'surface.export_step_q3', label: '📦 Surface: Export STEP Q3 (0 6-Pole Check)', keywords: 'sf surface export step q3 shell 6-pole ap214', run: runSurf('surface.export_step_q3', 'Export Surface STEP Q3') },
  ];

  for (const f of store.catalogs.value?.featureSchema.features ?? []) {
    entries.push({
      id: f.typeId,
      label: `🧊 ${f.displayName} (${f.typeId})`,
      keywords: `solid 3d ${f.typeId} ${f.displayName}`,
      run: () => openSolidFeatureCard(store, f.typeId),
    });
  }

  return entries;
}
