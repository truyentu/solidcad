// apps/web-lite/src/ui/RibbonSheetAndSurfaceSpecs.ts
// Ribbon 7-Tab specs for Tab 5 (Sheet Metal) & Tab 6 (Surface / Sub-D) + Auto-Closing Fixed Flyout Popover (<= 450 lines).

import type { WorkspaceStore } from '../state/WorkspaceStore';
import { exportSheetDxfDownload, resolveDefaultSheetPartId } from '../tools/SheetMetalTools';

export interface RibbonFlyoutItemSpec {
  readonly id: string;
  readonly label: string;
  readonly testId: string;
  readonly onClick: () => void;
}

export interface RibbonToolButtonSpec {
  readonly id: string;
  readonly label: string;
  readonly testId: string;
  readonly active?: boolean;
  readonly onClick?: () => void;
  readonly flyoutItems?: readonly RibbonFlyoutItemSpec[];
}

export interface SheetAndSurfaceRibbonCallbacks {
  readonly onOpenCustomCard: (cardId: string, title: string) => void;
  readonly onToggleBendTableDrawer: () => void;
  readonly onToggleFoldSimBar: () => void;
  readonly onSurfaceAction?: (actionId: string, label: string) => void;
}

export class RibbonFlyoutController {
  private readonly menuEl = document.createElement('div');
  private openTriggerId: string | null = null;
  private openTriggerBtn: HTMLElement | null = null;
  private readonly onDocClick: (ev: MouseEvent) => void;
  private readonly onWinResize: () => void;

  constructor() {
    this.menuEl.className = 'tc-ribbon-flyout-menu';
    this.menuEl.setAttribute('data-testid', 'ribbon-flyout-menu');
    this.menuEl.style.display = 'none';
    document.body.appendChild(this.menuEl);

    this.onDocClick = (ev: MouseEvent) => {
      if (!this.hasOpenFlyout) return;
      const target = ev.target as Node | null;
      if (target && (this.menuEl.contains(target) || this.openTriggerBtn?.contains(target))) {
        return;
      }
      this.close();
    };
    this.onWinResize = () => this.close();
    document.addEventListener('click', this.onDocClick);
    window.addEventListener('resize', this.onWinResize);
  }

  get hasOpenFlyout(): boolean {
    return this.openTriggerId !== null;
  }

  toggle(triggerId: string, triggerBtn: HTMLElement, items: readonly RibbonFlyoutItemSpec[]): void {
    if (this.openTriggerId === triggerId) {
      this.close();
      return;
    }
    this.openTriggerId = triggerId;
    this.openTriggerBtn = triggerBtn;
    this.menuEl.innerHTML = '';

    for (const item of items) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'tc-flyout-item';
      btn.setAttribute('data-testid', item.testId);
      btn.textContent = item.label;
      btn.onclick = (ev) => {
        ev.stopPropagation();
        this.close();
        item.onClick();
      };
      this.menuEl.appendChild(btn);
    }

    const rect = triggerBtn.getBoundingClientRect();
    this.menuEl.style.display = 'flex';
    const menuW = Math.max(210, this.menuEl.offsetWidth || 220);
    const clampedLeft = Math.max(8, Math.min(rect.left, window.innerWidth - menuW - 8));
    this.menuEl.style.left = `${clampedLeft}px`;
    this.menuEl.style.top = `${Math.min(rect.bottom + 4, window.innerHeight - 120)}px`;
  }

  close(): void {
    if (this.openTriggerId === null) return;
    this.openTriggerId = null;
    this.openTriggerBtn = null;
    this.menuEl.style.display = 'none';
    this.menuEl.innerHTML = '';
  }

  dispose(): void {
    this.close();
    document.removeEventListener('click', this.onDocClick);
    window.removeEventListener('resize', this.onWinResize);
    this.menuEl.remove();
  }
}

export function buildSheetMetalRibbonTools(
  store: WorkspaceStore,
  cb: SheetAndSurfaceRibbonCallbacks
): RibbonToolButtonSpec[] {
  const open = (id: string, title: string) => () => cb.onOpenCustomCard(id, title);
  return [
    { id: 'sheet.set_rule', label: '⚙️ Shop Rule', testId: 'tool-sheet-rule', onClick: open('sheet.set_rule', 'Shop Sheet-Metal Rule') },
    { id: 'sheet.base_flange', label: '📐 Base Flange', testId: 'tool-sheet-base-flange', onClick: open('sheet.base_flange', 'Base Flange / Tab') },
    { id: 'sheet.edge_flange', label: '⤴ Edge Flange', testId: 'tool-sheet-edge-flange', onClick: open('sheet.edge_flange', 'Edge Flange') },
    { id: 'sheet.hem', label: '↪ Hem', testId: 'tool-sheet-hem', onClick: open('sheet.hem', 'Sheet Metal Hem') },
    { id: 'sheet.tab_and_slot', label: '🧩 Tab & Slot', testId: 'tool-sheet-tab-slot', onClick: open('sheet.tab_and_slot', 'Sheet Tab & Slot') },
    { id: 'sheet.convert_solid', label: '🔄 Convert Solid', testId: 'tool-sheet-convert-solid', onClick: open('sheet.convert_solid', 'Convert Solid to Sheet Metal') },
    { id: 'sheet.unfold_step', label: '📄 Unfold STEP', testId: 'tool-sheet-unfold-step', onClick: open('sheet.unfold_step', 'Recognize & Unfold STEP (RAM)') },
    {
      id: 'sheet.more_flyout',
      label: '✂️ Cut / Bend / Corner ▾',
      testId: 'tool-sheet-more-flyout',
      flyoutItems: [
        { id: 'sheet.miter_flange', label: '📐 Miter Flange', testId: 'tool-sheet-miter-flange', onClick: open('sheet.miter_flange', 'Miter Flange') },
        { id: 'sheet.jog', label: '⚡ Jog', testId: 'tool-sheet-jog', onClick: open('sheet.jog', 'Sheet Metal Jog') },
        { id: 'sheet.sketched_bend', label: '⟋ Sketched Bend', testId: 'tool-sheet-sketched-bend', onClick: open('sheet.sketched_bend', 'Sketched Bend') },
        { id: 'sheet.normal_cut', label: '◻ Normal Cut', testId: 'tool-sheet-normal-cut', onClick: open('sheet.normal_cut', 'Normal Cut Opening') },
        { id: 'sheet.bend_notch', label: '⌵ Bend Notch', testId: 'tool-sheet-bend-notch', onClick: open('sheet.bend_notch', 'Bend Relief Notch') },
        { id: 'sheet.laser_etch', label: '✒ Laser Etch', testId: 'tool-sheet-laser-etch', onClick: open('sheet.laser_etch', 'Laser Etch Marking') },
        { id: 'sheet.closed_corner', label: '◿ Closed / Welded Corner', testId: 'tool-sheet-closed-corner', onClick: open('sheet.closed_corner', 'Closed / Welded Corner') },
        { id: 'sheet.break_corner', label: '╭ Break Corner', testId: 'tool-sheet-break-corner', onClick: open('sheet.break_corner', 'Break Corner (Chamfer / Fillet)') },
        { id: 'sheet.corner_relief', label: '◎ Corner Relief', testId: 'tool-sheet-corner-relief', onClick: open('sheet.corner_relief', 'Corner Relief') },
      ],
    },
    {
      id: 'sheet.bend_table',
      label: '📋 Bend Table & DFM',
      testId: 'tool-sheet-bend-table',
      active: store.domainUi.bendTableDrawerOpen.value,
      onClick: () => cb.onToggleBendTableDrawer(),
    },
    {
      id: 'sheet.fold_sim',
      label: '🎞 Fold Sim (0–100%)',
      testId: 'tool-sheet-fold-sim',
      active: store.domainUi.sheetFoldSim.value.open,
      onClick: () => cb.onToggleFoldSimBar(),
    },
    {
      id: 'sheet.export_dxf',
      label: '📐 Export 5-Layer DXF',
      testId: 'tool-sheet-export-dxf',
      onClick: () => {
        const pid = resolveDefaultSheetPartId(store);
        void exportSheetDxfDownload(store, pid, pid ? `SM${pid}_flat_5layer.dxf` : 'sheet_flat_5layer.dxf');
      },
    },
  ];
}

export function buildSurfaceSubDRibbonTools(
  store: WorkspaceStore,
  cb: SheetAndSurfaceRibbonCallbacks
): RibbonToolButtonSpec[] {
  const trigger = (actionId: string, title: string) => () => {
    if (cb.onSurfaceAction) {
      cb.onSurfaceAction(actionId, title);
      return;
    }
    store.fsm.guidedPrompt.value = `${title} (${actionId}) — Surface / Sub-D interactive panel arrives in W4-S2 / W4-S3.`;
  };

  return [
    {
      id: 'surface.create_flyout',
      label: '➕ Create ▾',
      testId: 'tool-surf-create-flyout',
      flyoutItems: [
        { id: 'surface.subd_primitive', label: '🌊 Curved Patch / Plane / Box / Cyl', testId: 'tool-surf-primitive', onClick: trigger('surface.subd_primitive', 'Sub-D Primitive') },
        { id: 'surface.subd_loft', label: '⬠ Sub-D Loft', testId: 'tool-surf-loft', onClick: trigger('surface.subd_loft', 'Sub-D Loft') },
        { id: 'surface.subd_offset_wrap', label: '◎ Offset Wrap', testId: 'tool-surf-offset-wrap', onClick: trigger('surface.subd_offset_wrap', 'Sub-D Offset Wrap') },
        { id: 'surface.subd_torus', label: '⭕ Sub-D Torus', testId: 'tool-surf-torus', onClick: trigger('surface.subd_torus', 'Sub-D Torus') },
        { id: 'surface.subd_cone', label: '▲ Cone / Frustum', testId: 'tool-surf-cone', onClick: trigger('surface.subd_cone', 'Sub-D Cone / Frustum') },
        { id: 'surface.subd_draw_on_plane', label: '✏️ Draw on Plane', testId: 'tool-surf-draw-plane', onClick: trigger('surface.subd_draw_on_plane', 'Sub-D Draw on Plane') },
      ],
    },
    { id: 'surface.scan_roi', label: '🎯 Smart Scan ROI', testId: 'tool-surf-scan-roi', onClick: trigger('surface.scan_roi', 'Smart Scan ROI') },
    { id: 'surface.auto_quad_wrap', label: '🕸 Auto-Quad Wrap', testId: 'tool-surf-auto-quad', onClick: trigger('surface.auto_quad_wrap', 'Auto-Quad Wrap') },
    {
      id: 'surface.edit_cage',
      label: '✏️ Edit Cage',
      testId: 'tool-surf-edit-cage',
      active: store.fsm.mode.value === 'SubDEditMode',
      onClick: trigger('surface.edit_cage', 'Edit Sub-D Cage'),
    },
    { id: 'surface.crease_edges', label: '⚡ Crease', testId: 'tool-surf-crease', onClick: trigger('surface.crease_edges', 'Crease Edges') },
    { id: 'surface.symmetry', label: '⇆ Symmetry', testId: 'tool-surf-symmetry', onClick: trigger('surface.symmetry', 'Live Symmetry') },
    {
      id: 'surface.align_deform_flyout',
      label: '📏 Align & Deform ▾',
      testId: 'tool-surf-align-deform-flyout',
      flyoutItems: [
        { id: 'surface.subd_align_geom', label: '📐 Align Geom', testId: 'tool-surf-align-geom', onClick: trigger('surface.subd_align_geom', 'Align Geometry') },
        { id: 'surface.subd_deform', label: '🌀 Deform (Bend/Twist/Taper)', testId: 'tool-surf-deform', onClick: trigger('surface.subd_deform', 'Sub-D Deformer') },
        { id: 'surface.subd_quadize', label: '⊞ Quadize', testId: 'tool-surf-quadize', onClick: trigger('surface.subd_quadize', 'Sub-D Quadize') },
      ],
    },
    { id: 'surface.shrink_wrap_lod', label: '🧲 Shrink Wrap & LOD', testId: 'tool-surf-shrink-wrap', onClick: trigger('surface.shrink_wrap_lod', 'Shrink Wrap & Multi-Res LOD') },
    { id: 'surface.keepout', label: '🛡 Keep-Out / Push-Out', testId: 'tool-surf-keepout', onClick: trigger('surface.keepout', 'Keep-Out Guard & Auto Push-Out') },
    { id: 'surface.thicken', label: '🧱 Thicken / Power Shell', testId: 'tool-surf-thicken', onClick: trigger('surface.thicken', 'Diagnostic Thicken / Power Shell 5.0') },
    { id: 'surface.dimensions', label: '📐 Dimensions', testId: 'tool-surf-dimensions', onClick: trigger('surface.dimensions', 'Sub-D Dimensions') },
    { id: 'surface.g2_match', label: '🔗 G2 Match', testId: 'tool-surf-g2-match', onClick: trigger('surface.g2_match', 'G2 Curvature Match') },
    {
      id: 'surface.curve_trim_flyout',
      label: '〰 Curve & Trim ▾',
      testId: 'tool-surf-curve-trim-flyout',
      flyoutItems: [
        { id: 'surface.subd_3d_curve', label: '〰 Extract 3D Curve -> Sweep', testId: 'tool-surf-3d-curve', onClick: trigger('surface.subd_3d_curve', 'Extract 3D Curve') },
        { id: 'surface.flatten_pad', label: '▭ Flatten Pad', testId: 'tool-surf-flatten-pad', onClick: trigger('surface.flatten_pad', 'Flatten Pad') },
        { id: 'surface.overbuild_trim', label: '✂️ Overbuild & Trim', testId: 'tool-surf-overbuild-trim', onClick: trigger('surface.overbuild_trim', 'Overbuild & Trim') },
        { id: 'surface.split_panels', label: '⊞ Split Panels + Gap', testId: 'tool-surf-split-panels', onClick: trigger('surface.split_panels', 'Split Panels + Gap') },
        { id: 'surface.fairing_boss', label: '🔩 Fairing Boss', testId: 'tool-surf-fairing-boss', onClick: trigger('surface.fairing_boss', 'Fairing Boss') },
      ],
    },
    { id: 'surface.export_step_q3', label: '📦 Export STEP Q3', testId: 'tool-surf-export-step', onClick: trigger('surface.export_step_q3', 'Export Surface STEP Q3') },
  ];
}
