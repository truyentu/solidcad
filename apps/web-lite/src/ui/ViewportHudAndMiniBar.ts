// apps/web-lite/src/ui/ViewportHudAndMiniBar.ts
// Zone 3 Overlays: Floating Top HUD, ViewCube + 26-View Space Popup, Breadcrumb, Select-Other, [D] Pill & Shapr3D Mini-Bar (<= 450 lines).

import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import type { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';
import { STANDARD_26_VIEWS } from '../viewport/CadCameraController';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import { populateAdaptiveMiniBar } from './AdaptiveMiniBarBuilder';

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

  constructor(
    private readonly viewportEl: HTMLElement,
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly sketchCtrl: SketchController2D,
    private readonly quickNotchCtrl: QuickNotchTwoClickController,
    private readonly callbacks: HudCallbacks
  ) {
    this.topHud.className = 'tc-top-hud';
    this.topHud.setAttribute('data-testid', 'viewport-top-hud');

    this.viewCube.className = 'tc-viewcube-box';
    this.viewCube.setAttribute('data-testid', 'viewport-viewcube');

    this.view26Popup.className = 'tc-select-other';
    this.view26Popup.style.top = '112px';
    this.view26Popup.style.right = '12px';
    this.view26Popup.style.width = '290px';
    this.view26Popup.style.flexWrap = 'wrap';
    this.view26Popup.style.display = 'none';
    this.view26Popup.setAttribute('data-testid', 'popup-26-views');

    this.breadcrumb.className = 'tc-breadcrumb-bar';
    this.breadcrumb.setAttribute('data-testid', 'selection-breadcrumb');

    this.miniBar.className = 'tc-mini-bar';
    this.miniBar.style.display = 'none';
    this.miniBar.setAttribute('data-testid', 'adaptive-mini-bar');

    this.confirmPill.className = 'tc-confirm-pill';
    this.confirmPill.style.display = 'none';
    this.confirmPill.setAttribute('data-testid', 'd-confirm-pill');

    this.selectOtherBox.className = 'tc-select-other';
    this.selectOtherBox.style.flexDirection = 'column';
    this.selectOtherBox.style.alignItems = 'stretch';
    this.selectOtherBox.style.display = 'none';
    this.selectOtherBox.setAttribute('data-testid', 'select-other-popover');

    this.viewportEl.append(
      this.topHud,
      this.viewCube,
      this.view26Popup,
      this.breadcrumb,
      this.miniBar,
      this.confirmPill,
      this.selectOtherBox
    );

    this.renderTopHud();
    this.renderViewCube();
    this.render26ViewsPopup();
    this.renderBreadcrumb();
    this.renderMiniBar();

    store.stlOpacity.subscribe(() => this.renderTopHud());
    store.lockStl.subscribe(() => this.renderTopHud());
    store.autoClipForeground.subscribe(() => this.renderTopHud());
    store.orthoProjection.subscribe(() => this.renderTopHud());
    store.navPreset.subscribe(() => this.renderTopHud());

    store.hoveredEntity.subscribe(() => this.renderBreadcrumb());
    store.selectedEntity.subscribe(() => {
      this.renderBreadcrumb();
      this.renderMiniBar();
    });
    store.activeCard.subscribe(() => this.renderMiniBar());
    store.lastNotchSession.subscribe(() => this.renderMiniBar());
    store.fsm.mode.subscribe(() => {
      this.renderBreadcrumb();
      this.renderMiniBar();
    });
    store.statusBanner.subscribe(() => this.renderBreadcrumb());
    store.stlStreamProgress.subscribe(() => this.renderBreadcrumb());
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
    this.view26Popup.style.display = this.show26Views ? 'flex' : 'none';
  }

  summonConfirmPillAtCursor(): void {
    const inSketch = this.store.fsm.mode.value === 'SketchEdit2D';
    const hasCard = this.store.activeCard.value !== null;
    if (!inSketch && !hasCard) return;

    const pt = this.store.lastPointerScreen.value;
    this.confirmPill.innerHTML = '';
    this.confirmPill.style.left = `${Math.max(16, Math.min(pt.x + 12, this.viewportEl.clientWidth - 150))}px`;
    this.confirmPill.style.top = `${Math.max(44, Math.min(pt.y - 16, this.viewportEl.clientHeight - 54))}px`;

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
  }

  openSelectOtherAt(clientX: number, clientY: number, candidates: readonly PickedSceneEntity[]): void {
    if (candidates.length === 0) {
      this.selectOtherBox.style.display = 'none';
      return;
    }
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
        this.store.selectedEntity.value = c;
        this.selectOtherBox.style.display = 'none';
      };
      this.selectOtherBox.appendChild(btn);
    }

    this.selectOtherBox.style.left = `${Math.max(12, clientX - rect.left + 8)}px`;
    this.selectOtherBox.style.top = `${Math.max(44, clientY - rect.top + 8)}px`;
    this.selectOtherBox.style.display = 'flex';
  }

  hidePopovers(): void {
    this.confirmPill.style.display = 'none';
    this.selectOtherBox.style.display = 'none';
    this.show26Views = false;
    this.view26Popup.style.display = 'none';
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
    const grid = document.createElement('div');
    grid.className = 'tc-vc-grid';
    const items: [string, string][] = [
      ['Front', 'front'],
      ['Top', 'top'],
      ['Right', 'right'],
      ['Back', 'back'],
      ['Bottom', 'bottom'],
      ['Left', 'left'],
    ];
    for (const [lbl, id] of items) {
      const b = document.createElement('button');
      b.className = 'tc-hud-btn';
      b.setAttribute('data-testid', `vc-${id}`);
      b.textContent = lbl;
      b.onclick = () => this.sceneMgr.cameraCtrl.snapToNamedView(id);
      grid.appendChild(b);
    }

    const row2 = document.createElement('div');
    row2.className = 'tc-vc-grid';
    row2.style.gridTemplateColumns = 'repeat(4, 1fr)';
    const isoBtn = document.createElement('button');
    isoBtn.className = 'tc-hud-btn';
    isoBtn.setAttribute('data-testid', 'vc-iso');
    isoBtn.textContent = 'Iso';
    isoBtn.onclick = () => this.sceneMgr.cameraCtrl.snapToNamedView('iso');

    const rollL = document.createElement('button');
    rollL.className = 'tc-hud-btn';
    rollL.textContent = '↶ 90°';
    rollL.onclick = () => this.sceneMgr.cameraCtrl.rollScreen90Deg(false);

    const fitBtn = document.createElement('button');
    fitBtn.className = 'tc-hud-btn';
    fitBtn.setAttribute('data-testid', 'vc-fit-all');
    fitBtn.textContent = '⤢ Fit';
    fitBtn.onclick = () => this.sceneMgr.fitAllScene();

    const rollR = document.createElement('button');
    rollR.className = 'tc-hud-btn';
    rollR.textContent = '↷ 90°';
    rollR.onclick = () => this.sceneMgr.cameraCtrl.rollScreen90Deg(true);
    row2.append(isoBtn, rollL, fitBtn, rollR);

    const row3 = document.createElement('div');
    row3.style.display = 'flex';
    row3.style.gap = '3px';
    const normBtn = document.createElement('button');
    normBtn.className = 'tc-hud-btn';
    normBtn.style.flex = '1';
    normBtn.setAttribute('data-testid', 'vc-normal-to');
    normBtn.textContent = '⌖ Normal [N]';
    normBtn.onclick = () => this.triggerNormalTo();

    const v26Btn = document.createElement('button');
    v26Btn.className = 'tc-hud-btn';
    v26Btn.setAttribute('data-testid', 'vc-26-views');
    v26Btn.textContent = '⊞ [Space]';
    v26Btn.onclick = () => this.toggle26ViewPopup();
    row3.append(normBtn, v26Btn);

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
    } else {
      this.miniBar.style.display = 'none';
    }
  }

  private positionMiniBarNearCursor(): void {
    const pt = this.store.lastPointerScreen.value;
    const barW = Math.max(260, this.miniBar.offsetWidth || 340);
    const x = Math.max(16, Math.min(pt.x + 14, Math.max(16, this.viewportEl.clientWidth - barW - 16)));
    const y = Math.max(52, Math.min(pt.y - 42, Math.max(52, this.viewportEl.clientHeight - 64)));
    this.miniBar.style.left = `${x}px`;
    this.miniBar.style.top = `${y}px`;
  }
}
