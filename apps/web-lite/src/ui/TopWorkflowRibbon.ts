// apps/web-lite/src/ui/TopWorkflowRibbon.ts
// Zone 1: Top Header Bar, 7 Linear Workflow Tabs + Contextual [SKETCH 2D] Ribbon, Flyouts & File Inputs (<= 450 lines).

import {
  exportFlatDxfDownload,
  exportSheetDxfDownload,
  exportStepDownload,
  exportYbcJsonDownload,
  importExternalStepFile,
  importStlScanFile,
  loadTcprojFile,
  saveTcprojDownload,
} from '../storage/FileImportExport';
import type { WorkflowTabId } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { executeScanDomainCommand } from '../tools/ScanAndDatumTools';
import { parseSheetPartId } from '../tools/SheetMetalTools';
import { exportSurfaceStepDownload, isSelectedSurfaceOrShell } from '../tools/SurfaceSubDTools';
import type { SketchController2D } from '../tools/SketchTools2D';
import { openSolidFeatureCard } from '../tools/SolidFeatureTools';
import { runAutoNotchAll, type QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';
import {
  buildSheetMetalRibbonTools,
  buildSurfaceSubDRibbonTools,
  RibbonFlyoutController,
  type RibbonToolButtonSpec,
} from './RibbonSheetAndSurfaceSpecs';

export interface RibbonActionCallbacks {
  readonly onOpenCustomCard: (cardId: string, title: string) => void;
  readonly onOpenCompanionModal: () => void;
  readonly onOpenYbcOrDfmModal: (mode: 'ybc' | 'dfm') => void;
  readonly onOpenShortcutSearch: () => void;
  readonly onOpenCopilotPalette: () => void;
  readonly onToggleBendTableDrawer: () => void;
  readonly onToggleFoldSimBar: () => void;
  readonly onSurfaceAction?: (actionId: string, title: string) => void;
}

export class TopWorkflowRibbon {
  readonly root = document.createElement('header');
  private readonly stlFileInput = document.createElement('input');
  private readonly stepFileInput = document.createElement('input');
  private readonly tcprojFileInput = document.createElement('input');
  private readonly flyout = new RibbonFlyoutController();

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sketchCtrl: SketchController2D,
    private readonly quickNotchCtrl: QuickNotchTwoClickController,
    private readonly callbacks: RibbonActionCallbacks
  ) {
    this.root.className = 'tc-zone-ribbon';
    this.root.setAttribute('data-testid', 'zone-top-ribbon');

    this.stlFileInput.type = 'file';
    this.stlFileInput.accept = '.stl';
    this.stlFileInput.style.display = 'none';
    this.stlFileInput.setAttribute('data-testid', 'input-stl-file');
    this.stlFileInput.onchange = () => {
      const f = this.stlFileInput.files?.[0];
      if (f) void importStlScanFile(this.store, f);
      this.stlFileInput.value = '';
    };

    this.stepFileInput.type = 'file';
    this.stepFileInput.accept = '.step,.stp';
    this.stepFileInput.style.display = 'none';
    this.stepFileInput.setAttribute('data-testid', 'input-step-file');
    this.stepFileInput.onchange = () => {
      const f = this.stepFileInput.files?.[0];
      if (f) void importExternalStepFile(this.store, f);
      this.stepFileInput.value = '';
    };

    this.tcprojFileInput.type = 'file';
    this.tcprojFileInput.accept = '.tcproj,.json';
    this.tcprojFileInput.style.display = 'none';
    this.tcprojFileInput.setAttribute('data-testid', 'input-tcproj-file');
    this.tcprojFileInput.onchange = () => {
      const f = this.tcprojFileInput.files?.[0];
      if (f) void loadTcprojFile(this.store, f);
      this.tcprojFileInput.value = '';
    };

    document.body.append(this.stlFileInput, this.stepFileInput, this.tcprojFileInput);

    this.render();
    store.fsm.activeTab.subscribe(() => {
      this.flyout.close();
      this.render();
    });
    store.fsm.mode.subscribe(() => {
      this.flyout.close();
      this.render();
    });
    store.fsm.activeSketchToolId.subscribe(() => this.render());
    store.fsm.activeToolId.subscribe(() => this.render());
    store.domainUi.bendTableDrawerOpen.subscribe(() => this.render());
    store.domainUi.sheetFoldSim.subscribe(() => this.render());
    store.undoDepth.subscribe(() => this.render());
    store.redoDepth.subscribe(() => this.render());
    store.autosaveStatus.subscribe(() => this.render());
    store.transportKind.subscribe(() => this.render());
    store.theme.subscribe(() => this.render());
  }

  get hasOpenFlyout(): boolean {
    return this.flyout.hasOpenFlyout;
  }

  closeFlyout(): void {
    this.flyout.close();
  }

  triggerStlPicker(): void {
    this.stlFileInput.click();
  }

  private render(): void {
    this.root.innerHTML = '';

    // 1. Header Bar
    const hdr = document.createElement('div');
    hdr.className = 'tc-header-bar';

    const leftGrp = document.createElement('div');
    leftGrp.className = 'tc-header-group';
    const brand = document.createElement('span');
    brand.className = 'tc-brand';
    brand.textContent = 'TubeCAD Web Lite';
    leftGrp.appendChild(brand);

    const openBtn = this.makeHdrBtn('📂 Open .tcproj', 'btn-open-tcproj', () => this.tcprojFileInput.click());
    const saveBtn = this.makeHdrBtn('💾 Save .tcproj', 'btn-save-tcproj', () => void saveTcprojDownload(this.store));
    const undoBtn = this.makeHdrBtn(`↶ Undo (${this.store.undoDepth.value})`, 'btn-undo', () => void this.store.undo());
    undoBtn.disabled = this.store.undoDepth.value <= 0;
    const redoBtn = this.makeHdrBtn(`↷ Redo (${this.store.redoDepth.value})`, 'btn-redo', () => void this.store.redo());
    redoBtn.disabled = this.store.redoDepth.value <= 0;
    const searchBtn = this.makeHdrBtn('🔍 [S] Search', 'btn-shortcut-s', () => this.callbacks.onOpenShortcutSearch());

    const autosaveSpan = document.createElement('span');
    autosaveSpan.className = 'tc-autosave-pill';
    autosaveSpan.setAttribute('data-testid', 'autosave-status');
    autosaveSpan.textContent = this.store.autosaveStatus.value;

    leftGrp.append(openBtn, saveBtn, undoBtn, redoBtn, searchBtn, autosaveSpan);

    const rightGrp = document.createElement('div');
    rightGrp.className = 'tc-header-group';

    const transportBadge = document.createElement('button');
    const isWs = this.store.transportKind.value === 'local-ws';
    transportBadge.className = `tc-badge ${isWs ? 'tc-badge-ws' : 'tc-badge-wasm'}`;
    transportBadge.setAttribute('data-testid', 'btn-local-companion');
    transportBadge.textContent = isWs ? '⚡ Local WS (16-Thread)' : '🟢 Wasm Offline';
    transportBadge.title = 'Click to configure Local Companion WebSocket (Heavy Scan)';
    transportBadge.onclick = () => this.callbacks.onOpenCompanionModal();

    const themeBtn = this.makeHdrBtn(
      this.store.theme.value === 'photo-booth' ? '🌙 Dark Sky' : '☀️ Photo Booth',
      'btn-toggle-theme',
      () => this.store.toggleTheme()
    );

    const aiSlotBtn = this.makeHdrBtn('✨ AI Co-Pilot (Ctrl+K)', 'btn-ai-copilot-slot', () => {
      this.callbacks.onOpenCopilotPalette();
    });
    aiSlotBtn.classList.add('tc-copilot-ribbon-btn');

    rightGrp.append(transportBadge, themeBtn, aiSlotBtn);
    hdr.append(leftGrp, rightGrp);

    // 2. Workflow Tab Strip
    const tabStrip = document.createElement('div');
    tabStrip.className = 'tc-tab-strip';
    const tabs: { id: WorkflowTabId; label: string }[] = [
      { id: 'ScanPrep', label: '1. Scan Prep' },
      { id: 'DatumSlice', label: '2. Datum & Slice' },
      { id: 'Solid3D', label: '3. 3D Part' },
      { id: 'TubeFrame', label: '4. Tube Frame' },
      { id: 'SheetMetal', label: '5. Sheet Metal' },
      { id: 'SurfaceSubD', label: '6. Surface / Sub-D' },
      { id: 'InspectExport', label: '7. Inspect & Export' },
    ];
    const inSketch = this.store.fsm.mode.value === 'SketchEdit2D';
    for (const t of tabs) {
      const btn = document.createElement('button');
      btn.className = `tc-tab-btn ${!inSketch && this.store.fsm.activeTab.value === t.id ? 'active' : ''}`;
      btn.setAttribute('data-testid', `tab-${t.id}`);
      btn.textContent = t.label;
      btn.onclick = () => {
        if (inSketch) this.sketchCtrl.finishSketch();
        this.store.fsm.setTab(t.id);
      };
      tabStrip.appendChild(btn);
    }

    if (inSketch) {
      const skTab = document.createElement('button');
      skTab.className = 'tc-tab-btn sketch-contextual';
      skTab.setAttribute('data-testid', 'tab-Sketch2D');
      skTab.textContent = '✏️ SKETCH 2D';
      tabStrip.appendChild(skTab);
    }

    // 3. Active Ribbon Tool Buttons
    const toolRow = document.createElement('div');
    toolRow.className = 'tc-toolbar-row';

    const specs = inSketch ? this.getSketchTools() : this.getToolsForTab(this.store.fsm.activeTab.value);
    for (const sp of specs) {
      const b = document.createElement('button');
      const isActive =
        Boolean(sp.active) ||
        (inSketch
          ? this.store.fsm.activeSketchToolId.value === sp.id
          : this.store.fsm.activeToolId.value === sp.id);
      b.className = `tc-tool-btn ${isActive ? 'active' : ''}${sp.flyoutItems ? ' tc-tool-flyout' : ''}`;
      b.setAttribute('data-testid', sp.testId);
      b.textContent = sp.label;
      if (sp.flyoutItems && sp.flyoutItems.length > 0) {
        const items = sp.flyoutItems;
        b.onclick = (ev) => {
          ev.stopPropagation();
          this.flyout.toggle(sp.id, b, items);
        };
      } else if (sp.onClick) {
        const fn = sp.onClick;
        b.onclick = () => {
          this.flyout.close();
          fn();
        };
      }
      toolRow.appendChild(b);
    }

    if (inSketch) {
      const finBtn = document.createElement('button');
      finBtn.className = 'tc-tool-btn finish-sketch';
      finBtn.setAttribute('data-testid', 'btn-finish-sketch');
      finBtn.textContent = '✓ Finish Sketch';
      finBtn.onclick = () => this.sketchCtrl.finishSketch();
      toolRow.appendChild(finBtn);
    }

    this.root.append(hdr, tabStrip, toolRow);
  }

  private makeHdrBtn(label: string, testId: string, onClick: () => void): HTMLButtonElement {
    const b = document.createElement('button');
    b.className = 'tc-hdr-btn';
    b.setAttribute('data-testid', testId);
    b.textContent = label;
    b.onclick = onClick;
    return b;
  }

  private getSketchTools(): RibbonToolButtonSpec[] {
    const setTool = (id: string, prompt: string) => {
      this.store.fsm.activeSketchToolId.value = id;
      this.store.fsm.guidedPrompt.value = prompt;
    };
    return [
      { id: 'sketch.select', label: '🖱️ Select / Drag 60FPS', testId: 'sk-select', onClick: () => setTool('sketch.select', 'Drag any under-defined point at 60 FPS (coalesced into 1 Undo step).') },
      { id: 'sketch.line', label: '╱ Line', testId: 'sk-line', onClick: () => setTool('sketch.line', 'Click start & end points on 3D Sketch Plane.') },
      { id: 'sketch.rect_corner', label: '▭ Corner Rect', testId: 'sk-rect', onClick: () => setTool('sketch.rect_corner', 'Click Corner 1 and Corner 2 to create constrained rectangle.') },
      { id: 'sketch.rect_center', label: '⊡ Center Rect', testId: 'sk-rect-center', onClick: () => setTool('sketch.rect_center', 'Click Center then Corner point to create symmetric rectangle with diagonals.') },
      { id: 'sketch.circle', label: '◯ Circle', testId: 'sk-circle', onClick: () => setTool('sketch.circle', 'Click Center then Radius point.') },
      { id: 'sketch.arc_3pt', label: '⌒ 3-Pt Arc', testId: 'sk-arc', onClick: () => setTool('sketch.arc_3pt', 'Click Start, Mid, and End points.') },
      {
        id: 'sketch.trim',
        label: '✂️ Trim / Delete',
        testId: 'sk-trim',
        onClick: () => {
          const sel = this.store.selectedEntity.value;
          if (sel && (sel.category === 'SketchCurve' || sel.category === 'SketchPoint') && sel.subId && sel.subId > 0) {
            void this.sketchCtrl.deleteSketchEntity(sel.subId);
            this.store.selectedEntity.value = null;
          }
          setTool('sketch.trim', 'Click any Sketch segment at intersection to Trim, or click an entity to Delete.');
        },
      },
      { id: 'sketch.smart_fit', label: '✨ Smart Fit STL', testId: 'sk-smart-fit', onClick: () => void this.sketchCtrl.smartFitFromLiveSection() },
      { id: 'sketch.construction', label: this.sketchCtrl.isConstructionMode ? '⬚ Construction: ON' : '⬚ Construction [X]', testId: 'sk-construction', onClick: () => { this.sketchCtrl.toggleConstructionMode(); this.render(); } },
      { id: 'sketch.dim_card', label: '📏 Smart Dimension / Relation', testId: 'sk-dimension', onClick: () => this.callbacks.onOpenCustomCard('sketch.constraint_dim', 'Add Constraint / Smart Dimension') },
    ];
  }

  private getToolsForTab(tab: WorkflowTabId): RibbonToolButtonSpec[] {
    if (tab === 'ScanPrep') {
      return [
        { id: 'scan.import_stl', label: '📥 Import STL Scan', testId: 'tool-import-stl', onClick: () => this.stlFileInput.click() },
        { id: 'scan.import_step', label: '🔩 Import STEP Body', testId: 'tool-import-step', onClick: () => this.stepFileInput.click() },
        { id: 'scan.crop_box', label: '📦 Workzone Crop Box', testId: 'tool-crop-box', onClick: () => this.callbacks.onOpenCustomCard('scan.crop_box', 'Workzone Crop Box') },
        { id: 'scan.caliper_scale', label: '📐 2-Pt Caliper Scale', testId: 'tool-caliper', onClick: () => this.callbacks.onOpenCustomCard('scan.caliper_scale', '2-Point Caliper Scale') },
        { id: 'scan.align_321', label: '🧭 3-2-1 Alignment', testId: 'tool-align-321', onClick: () => this.callbacks.onOpenCustomCard('scan.align_321', '3-2-1 Vehicle Alignment') },
        { id: 'scan.symmetry_plane', label: '⇆ Symmetry Plane ICP', testId: 'tool-symmetry-icp', onClick: () => this.callbacks.onOpenCustomCard('scan.symmetry_plane', 'Symmetry Plane ICP') },
        { id: 'scan.clean_islands', label: '🧹 Clean Islands', testId: 'tool-clean-islands', onClick: () => void executeScanDomainCommand(this.store, 'scan.clean_islands', 'Clean Disconnected Islands', { minIslandRatio: 0.005, minIslandTriangles: 500 }) },
        { id: 'scan.reset_xf', label: '↺ Reset Transform', testId: 'tool-reset-scan-xf', onClick: () => void executeScanDomainCommand(this.store, 'scan.set_transform', 'Reset Scan Transform', { reset: true }) },
      ];
    }
    if (tab === 'DatumSlice') {
      return [
        { id: 'datum.fit_plane', label: '▭ Fit Plane on STL', testId: 'tool-fit-plane', onClick: () => this.callbacks.onOpenCustomCard('datum.fit_plane', 'Fit Plane on STL Scan') },
        { id: 'datum.fit_cylinder', label: '⌭ Fit Cylinder Axis', testId: 'tool-fit-cylinder', onClick: () => this.callbacks.onOpenCustomCard('datum.fit_cylinder', 'Fit Cylinder Axis on STL') },
        { id: 'datum.extract_stud', label: '🔩 1-Click Stud Extractor', testId: 'tool-extract-stud', onClick: () => this.callbacks.onOpenCustomCard('datum.extract_stud', '1-Click Stud / Bolt Extractor') },
        { id: 'datum.offset_plane', label: '⇅ Offset / Angle Plane', testId: 'tool-offset-plane', onClick: () => this.callbacks.onOpenCustomCard('datum.offset_plane', 'Construct Offset / Oblique Plane') },
        { id: 'datum.live_slice', label: '✂️ Live Section Slice', testId: 'tool-live-slice', onClick: () => this.callbacks.onOpenCustomCard('scan.set_live_section', 'Live Section Slice') },
        { id: 'datum.sketch_here', label: '✏️ Sketch on Selected Plane', testId: 'tool-sketch-on-plane', onClick: () => void this.sketchCtrl.createAndEnterSketchOnTarget(this.store.selectedEntity.value) },
      ];
    }
    if (tab === 'Solid3D') {
      return [
        { id: 'solid.new_sketch', label: '✏️ Create Sketch', testId: 'tool-create-sketch', onClick: () => void this.sketchCtrl.createAndEnterSketchOnTarget(this.store.selectedEntity.value) },
        { id: 'solid.extrude', label: '⬆ Extrude', testId: 'tool-extrude', onClick: () => openSolidFeatureCard(this.store, 'solid.extrude') },
        { id: 'solid.cut_extrude', label: '⬇ Cut-Extrude', testId: 'tool-cut-extrude', onClick: () => openSolidFeatureCard(this.store, 'solid.cut_extrude') },
        { id: 'solid.revolve', label: '🔄 Revolve', testId: 'tool-revolve', onClick: () => openSolidFeatureCard(this.store, 'solid.revolve') },
        { id: 'solid.cut_revolve', label: '⊖ Cut-Revolve', testId: 'tool-cut-revolve', onClick: () => openSolidFeatureCard(this.store, 'solid.cut_revolve') },
        { id: 'solid.sweep', label: '〰 Sweep', testId: 'tool-sweep', onClick: () => openSolidFeatureCard(this.store, 'solid.sweep') },
        { id: 'solid.loft', label: '⬠ Loft', testId: 'tool-loft', onClick: () => openSolidFeatureCard(this.store, 'solid.loft') },
        { id: 'solid.rib', label: '📐 Rib', testId: 'tool-rib', onClick: () => openSolidFeatureCard(this.store, 'solid.rib') },
        { id: 'solid.hole_wizard', label: '◎ Hole Wizard', testId: 'tool-hole-wizard', onClick: () => openSolidFeatureCard(this.store, 'solid.hole_wizard') },
        { id: 'solid.fillet', label: '╭ Fillet', testId: 'tool-fillet', onClick: () => openSolidFeatureCard(this.store, 'solid.fillet') },
        { id: 'solid.chamfer', label: '⟋ Chamfer', testId: 'tool-chamfer', onClick: () => openSolidFeatureCard(this.store, 'solid.chamfer') },
        { id: 'solid.offset_face', label: '↔ Offset Face', testId: 'tool-offset-face', onClick: () => openSolidFeatureCard(this.store, 'solid.offset_face') },
        { id: 'solid.shell', label: '▢ Shell', testId: 'tool-shell', onClick: () => openSolidFeatureCard(this.store, 'solid.shell') },
        { id: 'solid.boolean', label: '∪ Boolean', testId: 'tool-boolean', onClick: () => openSolidFeatureCard(this.store, 'solid.boolean') },
        { id: 'solid.split_body', label: '✂ Split Body', testId: 'tool-split-body', onClick: () => openSolidFeatureCard(this.store, 'solid.split_body') },
        { id: 'solid.pattern_3d', label: '⊞ Pattern / Mirror 3D', testId: 'tool-pattern-3d', onClick: () => openSolidFeatureCard(this.store, 'solid.pattern_3d') },
        { id: 'solid.transform_body', label: '✥ Move / Rotate Body', testId: 'tool-transform-body', onClick: () => openSolidFeatureCard(this.store, 'solid.transform_body') },
      ];
    }
    if (tab === 'TubeFrame') {
      return [
        { id: 'tube.bent_member', label: '➰ Route BentTube', testId: 'tool-bent-tube', onClick: () => this.callbacks.onOpenCustomCard('tube.bent_member', 'Route CNC BentTube') },
        { id: 'tube.cut_weld_member', label: '📏 CutWeldMember', testId: 'tool-cut-weld-tube', onClick: () => this.callbacks.onOpenCustomCard('tube.cut_weld_member', 'Create Straight CutWeldMember') },
        { id: 'tube.quick_notch', label: '⚡ 2-Click Quick Notch', testId: 'tool-quick-notch', onClick: () => this.quickNotchCtrl.activate() },
        { id: 'tube.auto_notch_all', label: '⚙️ Auto-Notch All (ID)', testId: 'tool-auto-notch-all', onClick: () => void runAutoNotchAll(this.store, 'InnerDiameter', 0.0) },
        { id: 'tube.mirror', label: '🪞 Mirror Tube', testId: 'tool-mirror-tube', onClick: () => this.callbacks.onOpenCustomCard('tube.mirror', 'Mirror Tube Member') },
        { id: 'tube.corner_gusset', label: '◢ Corner Gusset', testId: 'tool-corner-gusset', onClick: () => this.callbacks.onOpenCustomCard('tube.corner_gusset', 'Corner Gusset Plate (+ Tab & Slot)') },
        { id: 'tube.end_cap', label: '⬭ Tube End Cap', testId: 'tool-tube-endcap', onClick: () => this.callbacks.onOpenCustomCard('tube.end_cap', 'Tube End Cap') },
      ];
    }
    if (tab === 'SheetMetal') {
      return buildSheetMetalRibbonTools(this.store, this.callbacks);
    }
    if (tab === 'SurfaceSubD') {
      return buildSurfaceSubDRibbonTools(this.store, this.callbacks);
    }
    return [
      { id: 'inspect.measure', label: '📏 3D Measure', testId: 'tool-measure-3d', onClick: () => this.callbacks.onOpenCustomCard('inspect.measure', '3D Distance / Angle / Ø Circle') },
      { id: 'inspect.dfm', label: '🛡️ Run DFM & Verifier Audit', testId: 'tool-dfm-audit', onClick: () => this.callbacks.onOpenYbcOrDfmModal('dfm') },
      { id: 'inspect.ybc_viewer', label: '📋 YBC CNC Bend Table', testId: 'tool-ybc-viewer', onClick: () => this.callbacks.onOpenYbcOrDfmModal('ybc') },
      { id: 'export.tcproj', label: '💾 Save .tcproj v3', testId: 'tool-export-tcproj', onClick: () => void saveTcprojDownload(this.store) },
      { id: 'export.step', label: '📦 Export STEP AP214', testId: 'tool-export-step', onClick: () => {
        if (isSelectedSurfaceOrShell(this.store)) {
          void exportSurfaceStepDownload(this.store, { allowSurfaceShells: true });
          return;
        }
        void exportStepDownload(this.store);
      } },
      { id: 'export.dxf', label: '📐 Export Flat DXF R12 1:1', testId: 'tool-export-dxf', onClick: () => {
        const sel = this.store.selectedEntity.value;
        const owner = (sel?.ownerHandle ?? sel?.handle.split('.')[0] ?? '').toUpperCase();
        if (owner.startsWith('SM')) {
          const pid = parseSheetPartId(owner) ?? sel?.objectId;
          void exportSheetDxfDownload(this.store, pid, pid ? `SM${pid}_flat_5layer.dxf` : 'sheet_flat_5layer.dxf');
          return;
        }
        const selBodyId = owner.startsWith('B') ? sel?.objectId : undefined;
        void exportFlatDxfDownload(this.store, selBodyId);
      } },
      { id: 'export.ybc', label: '📄 Export YBC JSON', testId: 'tool-export-ybc', onClick: () => void exportYbcJsonDownload(this.store) },
    ];
  }
}
