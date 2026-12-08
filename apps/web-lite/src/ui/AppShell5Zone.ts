// apps/web-lite/src/ui/AppShell5Zone.ts
// 5-Zone CAD Application Shell, Pointer/Drag/Pick Routing, Keyboard Shortcuts & Drag-Drop Import (<= 450 lines).

import * as THREE from 'three';
import { CopilotController } from '../copilot/CopilotController';
import { importExternalStepFile, importStlScanFile, loadTcprojFile } from '../storage/FileImportExport';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { SketchController2D } from '../tools/SketchTools2D';
import { openSweepAlong3DCurve } from '../tools/SurfaceWave2Tools';
import { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';
import { SketchCanvasOverlay } from '../viewport/SketchCanvasOverlay';
import { SubDInteractiveController } from '../viewport/SubDInteractiveController';
import { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import { ViewportGizmos } from '../viewport/ViewportGizmos';
import { BottomOverlayCoordinator } from './BottomOverlayCoordinator';
import { CopilotCtrlKPalette } from './CopilotCtrlKPalette';
import { CopilotGhostBanner } from './CopilotGhostBanner';
import { CopilotModeStrip } from './CopilotModeStrip';
import { FloatingCommandCard } from './FloatingCommandCard';
import { LeftSceneBrowser } from './LeftSceneBrowser';
import { ParametricTimelineBar } from './ParametricTimelineBar';
import { SheetMetalBendTableDrawer } from './SheetMetalBendTableDrawer';
import { SheetMetalFoldSimBar } from './SheetMetalFoldSimBar';
import { ShortcutSearchModal } from './ShortcutSearchModal';
import { SketchDimensionOverlay } from './SketchDimensionOverlay';
import { SurfaceInspectionStrip } from './SurfaceInspectionStrip';
import { TopWorkflowRibbon } from './TopWorkflowRibbon';
import { ViewportHudAndMiniBar } from './ViewportHudAndMiniBar';

export class AppShell5Zone {
  readonly root = document.createElement('div');
  readonly viewportZone = document.createElement('main');
  readonly sceneMgr: ThreeSceneManager;
  readonly gizmos: ViewportGizmos;
  readonly sketchOverlay: SketchCanvasOverlay;
  readonly sketchCtrl: SketchController2D;
  readonly quickNotchCtrl: QuickNotchTwoClickController;
  readonly ribbon: TopWorkflowRibbon;
  readonly browser: LeftSceneBrowser;
  readonly hud: ViewportHudAndMiniBar;
  readonly sketchDimOverlay: SketchDimensionOverlay;
  readonly commandCard: FloatingCommandCard;
  readonly timeline: ParametricTimelineBar;
  readonly modal: ShortcutSearchModal;
  readonly copilotCtrl: CopilotController;
  readonly copilotPalette: CopilotCtrlKPalette;
  readonly copilotGhostBanner: CopilotGhostBanner;
  readonly copilotModeStrip: CopilotModeStrip;
  readonly bendTableDrawer: SheetMetalBendTableDrawer;
  readonly foldSimBar: SheetMetalFoldSimBar;
  readonly subdCtrl: SubDInteractiveController;
  readonly surfaceInspectionStrip: SurfaceInspectionStrip;
  readonly bottomOverlays: BottomOverlayCoordinator;

  private downPos = { x: 0, y: 0 };
  private holdTimer: ReturnType<typeof setTimeout> | null = null;
  private lastClientPos = { x: 640, y: 360 };

  constructor(
    container: HTMLElement,
    public readonly store: WorkspaceStore
  ) {
    this.root.className = 'tc-shell';
    this.viewportZone.className = 'tc-zone-viewport';
    this.viewportZone.setAttribute('data-testid', 'zone-center-viewport');

    this.sceneMgr = new ThreeSceneManager(this.viewportZone, store);
    this.gizmos = new ViewportGizmos(this.sceneMgr.scene, () => this.sceneMgr.requestRender());
    this.sketchOverlay = new SketchCanvasOverlay(this.sceneMgr, store);
    this.sketchCtrl = new SketchController2D(store, this.sceneMgr, this.sketchOverlay);
    this.quickNotchCtrl = new QuickNotchTwoClickController(store);

    const openCustomCard = (cardId: string, title: string) => {
      this.quickNotchCtrl.cancel();
      if (cardId.startsWith('sheet.') || cardId.startsWith('surface.')) this.copilotCtrl.dismissGhostOnUserAction();
      this.store.activeCard.value = { mode: 'DomainOp', typeId: cardId, title };
    };

    this.modal = new ShortcutSearchModal(store, this.sketchCtrl, this.quickNotchCtrl, openCustomCard, {
      onToggleBendTableDrawer: () => this.bendTableDrawer.toggle(),
      onToggleFoldSimBar: () => void this.foldSimBar.toggle(),
      onSurfaceAction: (id, t) => void this.subdCtrl.handleSurfaceAction(id, t),
    });
    this.sketchDimOverlay = new SketchDimensionOverlay(this.viewportZone, store, this.sceneMgr, this.sketchCtrl);
    this.commandCard = new FloatingCommandCard(store, this.sceneMgr, this.gizmos, this.sketchCtrl);
    this.copilotCtrl = new CopilotController(store);
    this.copilotPalette = new CopilotCtrlKPalette(store, this.copilotCtrl);
    this.copilotGhostBanner = new CopilotGhostBanner(store, this.copilotCtrl, () => this.copilotPalette.open(true));
    this.copilotModeStrip = new CopilotModeStrip(store, this.copilotCtrl, {
      onOpenPalette: () => this.copilotPalette.open(),
      onOpenDfmAudit: () => void this.modal.openYbcOrDfmModal('dfm'),
    });
    const dismissGhost = () => this.copilotCtrl.dismissGhostOnUserAction();
    this.bendTableDrawer = new SheetMetalBendTableDrawer(store, this.sceneMgr, dismissGhost);
    this.foldSimBar = new SheetMetalFoldSimBar(store, dismissGhost);
    this.subdCtrl = new SubDInteractiveController(store, this.sceneMgr, dismissGhost, openCustomCard);
    this.surfaceInspectionStrip = new SurfaceInspectionStrip(store, this.sceneMgr, this.subdCtrl);
    this.viewportZone.append(
      this.commandCard.root, this.bendTableDrawer.root, this.foldSimBar.root,
      this.subdCtrl.triadGizmo.pillEl, this.surfaceInspectionStrip.heatmapLegendEl,
      this.surfaceInspectionStrip.root, this.copilotPalette.root, this.copilotGhostBanner.root
    );

    this.hud = new ViewportHudAndMiniBar(this.viewportZone, store, this.sceneMgr, this.sketchCtrl, this.quickNotchCtrl, {
      onOpenCustomCard: openCustomCard,
      onConfirmActiveCard: () => void this.commandCard.commit(),
      onCancelActiveCard: () => void this.commandCard.cancel(),
    });

    this.ribbon = new TopWorkflowRibbon(store, this.sketchCtrl, this.quickNotchCtrl, {
      onOpenCustomCard: openCustomCard,
      onOpenCompanionModal: () => this.modal.openCompanionModal(),
      onOpenYbcOrDfmModal: (m) => void this.modal.openYbcOrDfmModal(m),
      onOpenShortcutSearch: () => this.modal.openCommandSearch(),
      onOpenCopilotPalette: () => this.copilotPalette.open(),
      onToggleBendTableDrawer: () => this.bendTableDrawer.toggle(),
      onToggleFoldSimBar: () => void this.foldSimBar.toggle(),
      onSurfaceAction: (actionId, title) => void this.subdCtrl.handleSurfaceAction(actionId, title),
    });

    this.browser = new LeftSceneBrowser(
      store, this.sceneMgr, this.sketchCtrl,
      (pick) => (this.store.activeCard.value ? this.commandCard.handleScenePick(pick) : false),
      (partId) => this.bendTableDrawer.open(partId, 'bends'),
      {
        onEnterEditCage: (fid) => void this.subdCtrl.enterEditCageForFeature(fid),
        onSweepCurve3D: (cid) => { this.copilotCtrl.dismissGhostOnUserAction(); openSweepAlong3DCurve(store, cid, 8.0); },
      }
    );
    this.timeline = new ParametricTimelineBar(store, this.sketchCtrl);
    this.timeline.mountCopilotModeStrip(this.copilotModeStrip.root);

    this.bottomOverlays = new BottomOverlayCoordinator(this.viewportZone, store, {
      ghostBannerEl: this.copilotGhostBanner.root,
      foldSimEl: this.foldSimBar.root,
      surfaceStripEl: this.surfaceInspectionStrip.root,
      onSurfaceStripAllowedChange: (allowed) => this.surfaceInspectionStrip.setAllowedVisible(allowed),
    });

    // Anti-overlap invariant: opening a manual card or entering Sketch/SubD mode dismisses any stale AI Ghost
    store.activeCard.subscribe((card) => {
      if (card !== null && store.activeCopilotGhost.value !== null) this.copilotCtrl.dismissGhostOnUserAction();
    });
    store.fsm.mode.subscribe((mode) => {
      if ((mode === 'SketchEdit2D' || mode === 'SubDEditMode') && store.activeCopilotGhost.value !== null) {
        this.copilotCtrl.dismissGhostOnUserAction();
      }
    });

    this.root.append(this.ribbon.root, this.browser.root, this.viewportZone, this.timeline.root);
    container.innerHTML = '';
    container.appendChild(this.root);

    this.sceneMgr.syncViewportSize();
    this.bindViewportPointerEvents();
    this.bindKeyboardShortcuts();
    this.bindDragAndDrop();
  }

  private buildRayAt(clientX: number, clientY: number): THREE.Ray {
    const rect = this.sceneMgr.renderer.domElement.getBoundingClientRect();
    const ndcX = ((clientX - rect.left) / Math.max(1, rect.width)) * 2 - 1;
    const ndcY = -((clientY - rect.top) / Math.max(1, rect.height)) * 2 + 1;
    const rc = new THREE.Raycaster();
    rc.setFromCamera(new THREE.Vector2(ndcX, ndcY), this.sceneMgr.cameraCtrl.activeCamera);
    return rc.ray;
  }

  private clearHoldTimer(): void {
    if (this.holdTimer !== null) {
      globalThis.clearTimeout(this.holdTimer);
      this.holdTimer = null;
    }
  }

  private bindViewportPointerEvents(): void {
    const canvas = this.sceneMgr.renderer.domElement;
    const pickGizmo = (rc: THREE.Raycaster) => this.subdCtrl.pickTriad(rc) ?? this.gizmos.pickGizmo(rc);
    const pickCage = (r: THREE.Ray, pv: ArrayLike<number>, w: number, h: number, sx: number, sy: number) =>
      this.subdCtrl.pickCage(r, pv, w, h, sx, sy);

    canvas.addEventListener('wheel', (ev) => {
      ev.preventDefault();
      const rect = canvas.getBoundingClientRect();
      const ndcX = ((ev.clientX - rect.left) / Math.max(1, rect.width)) * 2 - 1;
      const ndcY = -((ev.clientY - rect.top) / Math.max(1, rect.height)) * 2 + 1;
      this.sceneMgr.cameraCtrl.zoomAtCursor(ev.deltaY, ndcX, ndcY);
    }, { passive: false });

    canvas.addEventListener('pointerdown', (ev) => {
      this.hud.hidePopovers();
      this.downPos = { x: ev.clientX, y: ev.clientY };
      this.lastClientPos = { x: ev.clientX, y: ev.clientY };

      if (this.sceneMgr.cameraCtrl.handlePointerDown(ev)) {
        canvas.setPointerCapture(ev.pointerId);
        return;
      }

      if (ev.button !== 0) return;

      // Check 3D Gizmo (Sub-D Triad > Axis Arrow) first (skip when Shift is held for cage multi-select!)
      const ctx = this.sceneMgr.buildPickContext(ev.clientX, ev.clientY, ev.shiftKey ? undefined : pickGizmo, pickCage);
      const topHit = this.sceneMgr.arbitrator.pickTop(ctx);
      if (topHit?.category === 'Gizmo') {
        const ray = this.buildRayAt(ev.clientX, ev.clientY);
        if (this.subdCtrl.beginTriadDrag(topHit.handle, ray) || this.gizmos.beginArrowDrag(ray)) {
          canvas.setPointerCapture(ev.pointerId);
          return;
        }
      }

      // Check 60 FPS Sketch Point Drag in Sketch Select Mode
      if (
        this.store.fsm.mode.value === 'SketchEdit2D' &&
        this.store.fsm.activeSketchToolId.value === 'sketch.select'
      ) {
        const uvHit = this.sketchOverlay.projectPointerToSketchUv(ev.clientX, ev.clientY, false);
        if (uvHit?.snappedPointId && this.sketchCtrl.beginPointDrag(uvHit.snappedPointId)) {
          canvas.setPointerCapture(ev.pointerId);
          return;
        }
      }

      // Stationary 450ms hold summons Select Other depth-peeling popover!
      this.clearHoldTimer();
      this.holdTimer = globalThis.setTimeout(() => {
        const cands = this.sceneMgr.arbitrator.pickAllCandidates(
          this.sceneMgr.buildPickContext(ev.clientX, ev.clientY)
        );
        if (cands.length > 1) {
          this.hud.openSelectOtherAt(ev.clientX, ev.clientY, cands);
        }
      }, 450);
    });

    canvas.addEventListener('pointermove', (ev) => {
      this.lastClientPos = { x: ev.clientX, y: ev.clientY };
      const rect = this.viewportZone.getBoundingClientRect();
      this.store.lastPointerScreen.value = { x: ev.clientX - rect.left, y: ev.clientY - rect.top };

      if (Math.hypot(ev.clientX - this.downPos.x, ev.clientY - this.downPos.y) > 4) {
        this.clearHoldTimer();
      }

      if (this.sceneMgr.cameraCtrl.handlePointerMove(ev)) return;

      if (this.subdCtrl.isDraggingTriad) { this.subdCtrl.updateTriadDrag(this.buildRayAt(ev.clientX, ev.clientY)); return; }
      if (this.gizmos.isDragging) { this.gizmos.updateArrowDrag(this.buildRayAt(ev.clientX, ev.clientY)); return; }
      if (this.sketchCtrl.isDraggingPoint) {
        const uvHit = this.sketchOverlay.projectPointerToSketchUv(ev.clientX, ev.clientY, true);
        if (uvHit) void this.sketchCtrl.updatePointDragToUv(uvHit.u, uvHit.v);
        return;
      }
      if (this.store.fsm.mode.value === 'SketchEdit2D') this.sketchCtrl.handleCanvasHover(ev.clientX, ev.clientY, ev.ctrlKey);
      const pick = this.sceneMgr.arbitrator.pickTop(this.sceneMgr.buildPickContext(ev.clientX, ev.clientY, pickGizmo, pickCage));
      this.store.hoveredEntity.value = pick;
      this.subdCtrl.setHoveredPick(pick);
    });

    canvas.addEventListener('pointerup', (ev) => {
      this.clearHoldTimer();
      if (this.sceneMgr.cameraCtrl.handlePointerUp()) return;
      const movedPx = Math.hypot(ev.clientX - this.downPos.x, ev.clientY - this.downPos.y);
      if (this.subdCtrl.isDraggingTriad) {
        const cagePick = movedPx <= 4
          ? this.sceneMgr.arbitrator.pickTop(this.sceneMgr.buildPickContext(ev.clientX, ev.clientY, undefined, pickCage))
          : null;
        this.subdCtrl.finishTriadPointerUp(movedPx, cagePick, ev.shiftKey);
        return;
      }
      if (this.gizmos.isDragging) { this.gizmos.endArrowDrag(); return; }
      if (this.sketchCtrl.isDraggingPoint) { void this.sketchCtrl.finishPointDrag(); return; }

      if (ev.button !== 0 || movedPx > 5) return;

      // Sketch 2D Drawing Clicks
      if (
        this.store.fsm.mode.value === 'SketchEdit2D' &&
        this.store.fsm.activeSketchToolId.value !== 'sketch.select' &&
        !this.store.activeCard.value
      ) {
        this.sketchCtrl.handleCanvasClick(ev.clientX, ev.clientY, ev.ctrlKey);
        return;
      }

      const pick = this.sceneMgr.arbitrator.pickTop(
        this.sceneMgr.buildPickContext(ev.clientX, ev.clientY, ev.shiftKey ? undefined : pickGizmo, pickCage)
      );
      if (this.subdCtrl.handleCanvasClick(pick, ev.shiftKey)) return;

      if (this.store.fsm.activeToolId.value === 'tube.quick_notch' && pick) {
        void this.quickNotchCtrl.handleTubePick(pick);
        return;
      }

      if (this.store.activeCard.value && pick) {
        if (this.commandCard.handleScenePick(pick)) return;
      }

      this.store.selectedEntity.value = pick;
    });

    canvas.addEventListener('pointercancel', () => { this.clearHoldTimer(); this.subdCtrl.cancelTriadDrag(); });

    canvas.addEventListener('dblclick', (ev) => {
      const pick = this.sceneMgr.arbitrator.pickTop(this.sceneMgr.buildPickContext(ev.clientX, ev.clientY, pickGizmo, pickCage));
      if (this.subdCtrl.handleCanvasDblClick(pick)) return;
      if (!pick) return;
      if (pick.category === 'SketchProfile' && pick.objectId) {
        void this.sketchCtrl.openSketchById(pick.objectId);
      } else if (pick.category === 'DatumPlane' || pick.category === 'SolidFace') {
        void this.sketchCtrl.createAndEnterSketchOnTarget(pick);
      }
    });

    canvas.addEventListener('contextmenu', (ev) => {
      ev.preventDefault();
      if (this.store.activeCard.value || this.store.fsm.mode.value === 'SketchEdit2D') {
        this.hud.summonConfirmPillAtCursor();
      }
    });
  }

  private bindKeyboardShortcuts(): void {
    window.addEventListener('keydown', (ev) => {
      const tag = (ev.target as HTMLElement | null)?.tagName ?? '';
      const inInput = tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT';

      if ((ev.ctrlKey || ev.metaKey) && ev.key.toLowerCase() === 'k') {
        ev.preventDefault();
        this.copilotPalette.open();
        return;
      }
      if ((ev.ctrlKey || ev.metaKey) && ev.key.toLowerCase() === 'z' && !ev.shiftKey) {
        ev.preventDefault();
        void this.store.undo();
        return;
      }
      if ((ev.ctrlKey || ev.metaKey) && (ev.key.toLowerCase() === 'y' || (ev.key.toLowerCase() === 'z' && ev.shiftKey))) {
        ev.preventDefault();
        void this.store.redo();
        return;
      }

      if (ev.key === 'Escape') {
        if (this.modal.isOpen) {
          this.modal.close();
        } else if (this.ribbon.hasOpenFlyout) {
          this.ribbon.closeFlyout();
        } else if (this.copilotPalette.isOpen) {
          if (this.store.copilotBusy.value) this.copilotCtrl.cancelActiveRun();
          else this.copilotPalette.close();
        } else if (this.store.activeCopilotGhost.value !== null) {
          void this.copilotCtrl.rejectGhost();
        } else if (this.store.activeCard.value) {
          void this.commandCard.cancel();
        } else if (this.store.domainUi.bendTableDrawerOpen.value) {
          this.bendTableDrawer.close();
        } else if (this.store.domainUi.sheetFoldSim.value.open) {
          void this.foldSimBar.close();
        } else if (this.store.fsm.activeToolId.value === 'tube.quick_notch') {
          this.quickNotchCtrl.cancel();
          this.store.fsm.returnToIdle();
        } else if (this.store.fsm.mode.value === 'SketchEdit2D') {
          this.sketchCtrl.finishSketch();
        } else if (this.store.fsm.mode.value === 'SubDEditMode') {
          this.subdCtrl.handleEscape();
        } else {
          this.store.selectedEntity.value = null;
          this.hud.hidePopovers();
        }
        return;
      }

      if (
        ev.key === 'Tab' &&
        this.store.activeCopilotGhost.value !== null &&
        !inInput &&
        !this.copilotPalette.isOpen &&
        !this.modal.isOpen
      ) {
        ev.preventDefault();
        void this.copilotCtrl.acceptGhost();
        return;
      }

      const inCopilot = this.copilotPalette.root.contains(ev.target as Node | null);
      if (ev.key === 'Enter' && this.store.activeCard.value && tag !== 'TEXTAREA' && !inCopilot && !this.copilotPalette.isOpen) {
        ev.preventDefault();
        void this.commandCard.commit();
        return;
      }

      if (this.subdCtrl.handleKeyDown(ev, inInput, this.modal.isOpen || this.copilotPalette.isOpen)) return;
      if (inInput || this.modal.isOpen || this.copilotPalette.isOpen) return;

      const k = ev.key.toLowerCase();
      if (k === 's' && !ev.ctrlKey) {
        ev.preventDefault();
        this.modal.openCommandSearch();
      } else if (k === 'd') {
        ev.preventDefault();
        this.hud.summonConfirmPillAtCursor();
      } else if (k === 'n') {
        ev.preventDefault();
        this.hud.triggerNormalTo();
      } else if (ev.key === ' ') {
        ev.preventDefault();
        this.hud.toggle26ViewPopup();
      } else if (ev.shiftKey && k === 'o') {
        ev.preventDefault();
        const cands = this.sceneMgr.arbitrator.pickAllCandidates(
          this.sceneMgr.buildPickContext(this.lastClientPos.x, this.lastClientPos.y)
        );
        this.hud.openSelectOtherAt(this.lastClientPos.x, this.lastClientPos.y, cands);
      } else if (k === 'x' && this.store.fsm.mode.value === 'SketchEdit2D') {
        this.sketchCtrl.toggleConstructionMode();
      } else if (ev.key === 'Delete' || ev.key === 'Backspace') {
        const sel = this.store.selectedEntity.value;
        if (this.store.fsm.mode.value === 'SketchEdit2D' && sel?.subId) {
          void this.sketchCtrl.deleteSketchEntity(sel.subId);
        }
      }
    });
  }

  private bindDragAndDrop(): void {
    window.addEventListener('dragover', (ev) => ev.preventDefault());
    window.addEventListener('drop', (ev) => {
      ev.preventDefault();
      const file = ev.dataTransfer?.files?.[0];
      if (!file) return;
      const lower = file.name.toLowerCase();
      if (lower.endsWith('.stl')) void importStlScanFile(this.store, file);
      else if (lower.endsWith('.step') || lower.endsWith('.stp')) void importExternalStepFile(this.store, file);
      else if (lower.endsWith('.tcproj') || lower.endsWith('.json')) void loadTcprojFile(this.store, file);
    });
  }
}
