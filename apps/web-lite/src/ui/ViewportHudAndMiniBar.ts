// apps/web-lite/src/ui/ViewportHudAndMiniBar.ts
// Zone 3 Overlays: Floating Top HUD, ViewCube + 26-View Space Popup, Breadcrumb, Select-Other, [D] Pill & Shapr3D Mini-Bar (<= 450 lines).

import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import type { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';
import { STANDARD_26_VIEWS } from '../viewport/CadCameraController';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import { populateAdaptiveMiniBar } from './AdaptiveMiniBarBuilder';
import { buildExpectedBottomReserveObstacles, positionOverlayAvoidingObstacles } from './ViewportOverlayPositioner';

export interface HudCallbacks {
  readonly onOpenCustomCard: (cardId: string, title: string) => void;
  readonly onConfirmActiveCard: () => void;
  readonly onCancelActiveCard: () => void;
}

export class ViewportHudAndMiniBar {
  private readonly topHud = document.createElement('div');
  private readonly viewCube = document.createElement('div');
  private readonly view26Popup = document.createElement('div');
  private readonly breadcrumb = document.createElement('div');
  private readonly miniBar = document.createElement('div');
  private readonly confirmPill = document.createElement('div');
  private readonly selectOtherBox = document.createElement('div');

  private show26Views = false;
  private selectOtherOpen = false;
  private confirmPillOpen = false;
  private lastSelectOtherPref = { x: 160, y: 120 };
  private microtaskScheduled = false;

  constructor(
    private readonly viewportEl: HTMLElement,
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly sketchCtrl: SketchController2D,
    private readonly quickNotchCtrl: QuickNotchTwoClickController,
    private readonly callbacks: HudCallbacks
  ) {
    const setup = (el: HTMLElement, cls: string, testId: string, css = '') => {
      el.className = cls;
      el.setAttribute('data-testid', testId);
      if (css) el.style.cssText = css;
    };
    setup(this.topHud, 'tc-top-hud', 'viewport-top-hud');
    setup(this.viewCube, 'tc-viewcube-box', 'viewport-viewcube');
    setup(this.view26Popup, 'tc-select-other', 'popup-26-views', 'width:290px;flex-wrap:wrap;overflow-y:auto;display:none');
    setup(this.breadcrumb, 'tc-breadcrumb-bar', 'selection-breadcrumb');
    setup(this.miniBar, 'tc-mini-bar', 'adaptive-mini-bar', 'display:none');
    setup(this.confirmPill, 'tc-confirm-pill', 'd-confirm-pill', 'display:none');
    setup(this.selectOtherBox, 'tc-select-other', 'select-other-popover', 'flex-direction:column;align-items:stretch;overflow-y:auto;display:none');
    this.viewportEl.append(this.topHud, this.viewCube, this.view26Popup, this.breadcrumb, this.miniBar, this.confirmPill, this.selectOtherBox);

    this.renderTopHud();
    this.renderViewCube();
    this.render26ViewsPopup();
    this.renderBreadcrumb();
    this.renderMiniBar();

    const syncHud = () => this.renderTopHud();
    const syncCrumb = () => this.renderBreadcrumb();
    const syncPopoversAndMiniBar = () => {
      this.renderMiniBar();
      this.repositionActivePopovers();
      this.scheduleSettleReposition();
    };
    const onMajorOverlay = (open: boolean) => {
      if (open && this.show26Views) {
        this.show26Views = false;
        this.view26Popup.style.display = 'none';
      }
      syncPopoversAndMiniBar();
    };

    for (const sig of [store.stlOpacity, store.lockStl, store.autoClipForeground, store.orthoProjection, store.navPreset]) sig.subscribe(syncHud);
    for (const sig of [store.hoveredEntity, store.statusBanner, store.stlStreamProgress]) sig.subscribe(syncCrumb);
    store.selectedEntity.subscribe(() => { syncCrumb(); this.renderMiniBar(); });
    for (const sig of [store.activeCard, store.lastNotchSession, store.activeCopilotGhost, store.domainUi.sheetFoldSim, store.domainUi.surfaceShadeMode, store.fsm.activeTab]) {
      sig.subscribe(syncPopoversAndMiniBar);
    }
    store.domainUi.copilotPaletteOpen.subscribe(onMajorOverlay);
    store.domainUi.bendTableDrawerOpen.subscribe(onMajorOverlay);
    store.fsm.mode.subscribe(() => { syncCrumb(); syncPopoversAndMiniBar(); });
    window.addEventListener('resize', () => {
      if (this.miniBar.style.display !== 'none') this.positionMiniBarNearCursor();
      this.repositionActivePopovers();
    });
  }

  triggerNormalTo(): void {
    const sk = this.store.activeSketch.value;
    if (sk && this.store.fsm.mode.value === 'SketchEdit2D') {
      this.sceneMgr.cameraCtrl.alignNormalTo(sk.plane.origin, sk.plane.normal, sk.plane.uAxis);
      return;
    }
    const sel = this.store.selectedEntity.value;
    if (sel?.normalWorld) {
      this.sceneMgr.cameraCtrl.alignNormalTo(sel.pointWorld, sel.normalWorld);
      return;
    }
    this.sceneMgr.cameraCtrl.snapToNamedView('front');
  }

  toggle26ViewPopup(): void {
    this.show26Views = !this.show26Views;
    if (this.show26Views) {
      this.selectOtherOpen = false;
      this.selectOtherBox.style.display = 'none';
      this.confirmPillOpen = false;
      this.confirmPill.style.display = 'none';
      this.renderMiniBar();
      this.view26Popup.style.display = 'flex';
      this.position26ViewsPopup();
      this.scheduleSettleReposition();
    } else {
      this.view26Popup.style.display = 'none';
      this.renderMiniBar();
    }
  }

  summonConfirmPillAtCursor(): void {
    const inSketch = this.store.fsm.mode.value === 'SketchEdit2D';
    const hasCard = this.store.activeCard.value !== null;
    if (!inSketch && !hasCard) return;

    this.show26Views = false;
    this.view26Popup.style.display = 'none';
    this.selectOtherOpen = false;
    this.selectOtherBox.style.display = 'none';
    this.confirmPillOpen = true;
    this.renderMiniBar();

    this.confirmPill.innerHTML = '';

    const okBtn = document.createElement('button');
    okBtn.className = 'tc-hud-btn active';
    okBtn.setAttribute('data-testid', 'd-pill-ok');
    okBtn.textContent = '✓ OK';
    okBtn.onclick = () => {
      this.hidePopovers();
      if (hasCard) this.callbacks.onConfirmActiveCard();
      else if (inSketch) this.sketchCtrl.finishSketch();
    };

    const cancelBtn = document.createElement('button');
    cancelBtn.className = 'tc-hud-btn';
    cancelBtn.setAttribute('data-testid', 'd-pill-cancel');
    cancelBtn.textContent = '✕ Esc';
    cancelBtn.onclick = () => {
      this.hidePopovers();
      if (hasCard) this.callbacks.onCancelActiveCard();
      else if (inSketch) this.sketchCtrl.finishSketch();
    };

    this.confirmPill.append(okBtn, cancelBtn);
    this.confirmPill.style.display = 'flex';
    const pt = this.store.lastPointerScreen.value;
    this.placeOverlay(this.confirmPill, pt.x + 12, pt.y - 16, 220);
  }

  openSelectOtherAt(clientX: number, clientY: number, candidates: readonly PickedSceneEntity[]): void {
    if (candidates.length === 0) {
      this.selectOtherOpen = false;
      this.selectOtherBox.style.display = 'none';
      this.renderMiniBar();
      return;
    }
    this.show26Views = false;
    this.view26Popup.style.display = 'none';
    this.confirmPillOpen = false;
    this.confirmPill.style.display = 'none';
    this.selectOtherOpen = true;
    this.renderMiniBar();

    const rect = this.viewportEl.getBoundingClientRect();
    this.selectOtherBox.innerHTML = '';
    const title = document.createElement('div');
    title.style.fontSize = '10.5px';
    title.style.color = '#94a3b8';
    title.style.padding = '2px 4px';
    title.textContent = `Select Other (${candidates.length} depth hits)`;
    this.selectOtherBox.appendChild(title);

    for (const c of candidates.slice(0, 8)) {
      const btn = document.createElement('button');
      btn.className = 'tc-hud-btn';
      btn.style.textAlign = 'left';
      btn.textContent = `${c.label} (${c.rayDepthMm.toFixed(1)} mm)`;
      btn.onmouseenter = () => {
        this.store.hoveredEntity.value = c;
      };
      btn.onclick = () => {
        this.selectOtherOpen = false;
        this.selectOtherBox.style.display = 'none';
        this.store.selectedEntity.value = c;
      };
      this.selectOtherBox.appendChild(btn);
    }

    this.lastSelectOtherPref = { x: clientX - rect.left + 8, y: clientY - rect.top + 8 };
    this.selectOtherBox.style.display = 'flex';
    this.positionSelectOtherBox();
  }

  hidePopovers(): void {
    this.confirmPillOpen = false;
    this.confirmPill.style.display = 'none';
    this.selectOtherOpen = false;
    this.selectOtherBox.style.display = 'none';
    this.show26Views = false;
    this.view26Popup.style.display = 'none';
    this.renderMiniBar();
  }

  private renderTopHud(): void {
    this.topHud.innerHTML = '';

    const opLabel = document.createElement('span');
    opLabel.style.fontSize = '11px';
    opLabel.textContent = `STL ${Math.round(this.store.stlOpacity.value * 100)}%`;

    const slider = document.createElement('input');
    slider.type = 'range';
    slider.min = '5';
    slider.max = '100';
    slider.value = String(Math.round(this.store.stlOpacity.value * 100));
    slider.style.width = '68px';
    slider.setAttribute('data-testid', 'hud-stl-opacity');
    slider.oninput = () => {
      this.store.stlOpacity.value = Number(slider.value) / 100;
    };

    const mkBtn = (txt: string, active: boolean, testId: string, fn: () => void) => {
      const b = document.createElement('button');
      b.className = `tc-hud-btn ${active ? 'active' : ''}`;
      b.setAttribute('data-testid', testId);
      b.textContent = txt;
      b.onclick = fn;
      return b;
    };

    this.topHud.append(
      opLabel,
      slider,
      mkBtn(this.store.lockStl.value ? '🔒 STL Locked' : '🔓 Lock STL', this.store.lockStl.value, 'hud-lock-stl', () => {
        this.store.lockStl.value = !this.store.lockStl.value;
      }),
      mkBtn('📦 Crop', false, 'hud-crop-box', () => this.callbacks.onOpenCustomCard('scan.crop_box', 'Workzone Crop Box')),
      mkBtn('✂️ Slice', false, 'hud-live-slice', () => this.callbacks.onOpenCustomCard('scan.set_live_section', 'Live Section Slice')),
      mkBtn('👁️‍🗨️ Auto-Clip', this.store.autoClipForeground.value, 'hud-auto-clip', () => {
        this.store.autoClipForeground.value = !this.store.autoClipForeground.value;
      }),
      mkBtn('📏 Measure', false, 'hud-measure', () => this.callbacks.onOpenCustomCard('inspect.measure', '3D Distance / Angle / Ø Circle')),
      mkBtn(this.store.orthoProjection.value ? 'Ortho' : 'Persp', this.store.orthoProjection.value, 'hud-ortho-toggle', () => {
        this.store.orthoProjection.value = !this.store.orthoProjection.value;
      }),
      mkBtn(`Nav: ${this.store.navPreset.value === 'SOLIDWORKS' ? 'SW' : 'Fusion'}`, false, 'hud-nav-preset', () => {
        this.store.navPreset.value = this.store.navPreset.value === 'SOLIDWORKS' ? 'Fusion360' : 'SOLIDWORKS';
      })
    );
  }

  private renderViewCube(): void {
    this.viewCube.innerHTML = '';
    const mk = (txt: string, fn: () => void, testId?: string) => {
      const b = document.createElement('button');
      b.className = 'tc-hud-btn';
      if (testId) b.setAttribute('data-testid', testId);
      b.textContent = txt;
      b.onclick = fn;
      return b;
    };
    const grid = document.createElement('div');
    grid.className = 'tc-vc-grid';
    for (const [lbl, id] of [['Front', 'front'], ['Top', 'top'], ['Right', 'right'], ['Back', 'back'], ['Bottom', 'bottom'], ['Left', 'left']] as const) {
      grid.appendChild(mk(lbl, () => this.sceneMgr.cameraCtrl.snapToNamedView(id), `vc-${id}`));
    }
    const row2 = document.createElement('div');
    row2.className = 'tc-vc-grid';
    row2.style.gridTemplateColumns = 'repeat(4, 1fr)';
    row2.append(
      mk('Iso', () => this.sceneMgr.cameraCtrl.snapToNamedView('iso'), 'vc-iso'),
      mk('↶ 90°', () => this.sceneMgr.cameraCtrl.rollScreen90Deg(false)),
      mk('⤢ Fit', () => this.sceneMgr.fitAllScene(), 'vc-fit-all'),
      mk('↷ 90°', () => this.sceneMgr.cameraCtrl.rollScreen90Deg(true))
    );
    const row3 = document.createElement('div');
    row3.style.cssText = 'display:flex;gap:3px';
    const normBtn = mk('⌖ Normal [N]', () => this.triggerNormalTo(), 'vc-normal-to');
    normBtn.style.flex = '1';
    row3.append(normBtn, mk('⊞ [Space]', () => this.toggle26ViewPopup(), 'vc-26-views'));
    this.viewCube.append(grid, row2, row3);
  }

  private render26ViewsPopup(): void {
    this.view26Popup.innerHTML = '';
    for (const v of STANDARD_26_VIEWS) {
      const b = document.createElement('button');
      b.className = 'tc-hud-btn';
      b.textContent = v.label;
      b.onclick = () => {
        this.sceneMgr.cameraCtrl.snapToNamedView(v.id);
        this.toggle26ViewPopup();
      };
      this.view26Popup.appendChild(b);
    }
  }

  private renderBreadcrumb(): void {
    const prog = this.store.stlStreamProgress.value;
    if (prog) {
      const pct = Math.min(100, Math.round((prog.loaded / Math.max(1, prog.total)) * 100));
      this.breadcrumb.textContent = `📡 Streaming STL: ${pct}% (${prog.tris.toLocaleString()} tris parsed)`;
      return;
    }
    const hov = this.store.hoveredEntity.value;
    const sel = this.store.selectedEntity.value;
    const sk = this.store.activeSketch.value;
    if (sk && this.store.fsm.mode.value === 'SketchEdit2D') {
      this.breadcrumb.textContent = `✏️ ${sk.name} (DOF=${sk.dof}${sk.hasConflicts ? ' ⚠️ CONFLICT' : ''}) ${hov ? '› ' + hov.label : ''}`;
      return;
    }
    if (hov) {
      this.breadcrumb.textContent = `Hover: ${hov.label}`;
    } else if (sel) {
      this.breadcrumb.textContent = `Selected: ${sel.label}`;
    } else if (this.store.statusBanner.value) {
      this.breadcrumb.textContent = this.store.statusBanner.value;
    } else {
      this.breadcrumb.textContent = 'Ready — Y-Up Millimeter Space';
    }
  }

  private renderMiniBar(): void {
    if (
      this.store.domainUi.copilotPaletteOpen.value ||
      this.store.domainUi.bendTableDrawerOpen.value ||
      this.store.domainUi.sheetFoldSim.value.open ||
      this.store.activeCopilotGhost.value !== null ||
      this.show26Views ||
      this.selectOtherOpen ||
      this.confirmPillOpen
    ) {
      this.miniBar.style.display = 'none';
      return;
    }
    const visible = populateAdaptiveMiniBar({
      miniBar: this.miniBar,
      store: this.store,
      sceneMgr: this.sceneMgr,
      sketchCtrl: this.sketchCtrl,
      quickNotchCtrl: this.quickNotchCtrl,
      onOpenCustomCard: this.callbacks.onOpenCustomCard,
      onNormalTo: () => this.triggerNormalTo(),
    });
    if (visible) {
      this.miniBar.style.display = 'flex';
      this.positionMiniBarNearCursor();
      this.scheduleSettleReposition();
    } else {
      this.miniBar.style.display = 'none';
    }
  }

  private placeOverlay(el: HTMLElement, prefX: number, prefY: number, maxWidthPx: number, pad = 10): void {
    const vpH = Math.max(240, this.viewportEl.clientHeight);
    const hasBottomBar =
      this.store.activeCopilotGhost.value !== null ||
      this.store.domainUi.sheetFoldSim.value.open ||
      this.store.fsm.activeTab.value === 'SurfaceSubD' ||
      this.store.fsm.mode.value === 'SubDEditMode';
    const extraObstacles = buildExpectedBottomReserveObstacles(this.viewportEl, {
      hasBottomBar,
      hasHeatmapLut: this.store.domainUi.surfaceShadeMode.value === 'Heatmap',
    });
    positionOverlayAvoidingObstacles(this.viewportEl, el, prefX, prefY, {
      pad,
      gap: 8,
      maxWidthPx,
      maxHeightPx: Math.max(120, vpH - 128),
      extraObstacles,
    });
  }

  private scheduleSettleReposition(): void {
    if (this.microtaskScheduled) return;
    this.microtaskScheduled = true;
    queueMicrotask(() => {
      this.microtaskScheduled = false;
      if (this.miniBar.style.display !== 'none') this.positionMiniBarNearCursor();
      this.repositionActivePopovers();
    });
  }

  private repositionActivePopovers(): void {
    if (this.show26Views) this.position26ViewsPopup();
    if (this.selectOtherOpen) this.positionSelectOtherBox();
    if (this.confirmPillOpen) {
      const pt = this.store.lastPointerScreen.value;
      this.placeOverlay(this.confirmPill, pt.x + 12, pt.y - 16, 220);
    }
  }

  private position26ViewsPopup(): void {
    const vpW = Math.max(320, this.viewportEl.clientWidth);
    this.placeOverlay(this.view26Popup, vpW - 302, 122, 290);
  }

  private positionSelectOtherBox(): void {
    this.placeOverlay(this.selectOtherBox, this.lastSelectOtherPref.x, this.lastSelectOtherPref.y, 280);
  }

  private positionMiniBarNearCursor(): void {
    const pt = this.store.lastPointerScreen.value;
    this.placeOverlay(this.miniBar, pt.x + 14, pt.y - 42, 460, 12);
  }
}
