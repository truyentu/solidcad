// apps/web-lite/src/ui/SketchDimensionOverlay.ts
// On-Screen 2D Sketch Dimension Labels with Double-Click Direct Formula Editing (SPEC-WEB-P2-v1.0 §4.3, <= 450 lines).

import * as THREE from 'three';
import type { SketchDimensionRec } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { computeSketchDimensionAnchorUv, SketchDimensionType } from '../tools/SketchGeometryOps2D';
import type { SketchController2D } from '../tools/SketchTools2D';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';

interface DimBadgeRecord {
  readonly dim: SketchDimensionRec;
  readonly el: HTMLDivElement;
  uv: readonly [number, number];
}

function formatDimBadgeText(dim: SketchDimensionRec): string {
  const numStr =
    dim.type === SketchDimensionType.Angle
      ? `${dim.val.toFixed(1).replace(/\.0$/, '')}°`
      : `${dim.val.toFixed(2).replace(/\.00$/, '').replace(/(\.\d)0$/, '$1')} mm`;
  const prefix =
    dim.type === SketchDimensionType.Diameter
      ? 'Ø'
      : dim.type === SketchDimensionType.Radius
        ? 'R'
        : '';
  return `${prefix}${numStr}`;
}

export class SketchDimensionOverlay {
  readonly layer = document.createElement('div');
  private badges: DimBadgeRecord[] = [];
  private editingDimId: number | null = null;
  private readonly projVec = new THREE.Vector3();

  constructor(
    private readonly viewportEl: HTMLElement,
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly sketchCtrl: SketchController2D
  ) {
    this.layer.className = 'tc-sketch-dim-layer';
    this.layer.setAttribute('data-testid', 'sketch-dim-overlay');
    this.viewportEl.appendChild(this.layer);

    const rebuild = () => this.rebuildBadges();
    store.activeSketch.subscribe(rebuild);
    store.fsm.mode.subscribe(rebuild);
    sceneMgr.onAfterRender(() => this.syncScreenPositions());
  }

  private rebuildBadges(): void {
    this.editingDimId = null;
    this.layer.innerHTML = '';
    this.badges = [];

    const sk = this.store.activeSketch.value;
    if (!sk || this.store.fsm.mode.value !== 'SketchEdit2D') {
      this.layer.style.display = 'none';
      return;
    }

    const dims = sk.snapshot.dimensions;
    if (dims.length === 0) {
      this.layer.style.display = 'none';
      return;
    }

    this.layer.style.display = 'block';
    for (const dim of dims) {
      const el = document.createElement('div');
      el.className = 'tc-sketch-dim-badge';
      el.setAttribute('data-testid', `sketch-dim-label-${dim.id}`);
      el.setAttribute('data-dim-id', String(dim.id));
      const formula = this.sketchCtrl.getDimensionFormula(sk.sketchId, dim.id);
      el.title = formula
        ? `Formula: ${formula} — Double-click to edit`
        : 'Double-click to edit dimension formula';
      el.textContent = formatDimBadgeText(dim);

      el.addEventListener('pointerdown', (ev) => ev.stopPropagation());
      el.addEventListener('click', (ev) => ev.stopPropagation());
      el.addEventListener('dblclick', (ev) => {
        ev.stopPropagation();
        ev.preventDefault();
        this.openInlineEditor(sk.sketchId, dim, el);
      });

      this.layer.appendChild(el);
      this.badges.push({
        dim,
        el,
        uv: computeSketchDimensionAnchorUv(sk.snapshot, dim),
      });
    }
    this.syncScreenPositions();
  }

  private openInlineEditor(sketchId: number, dim: SketchDimensionRec, badgeEl: HTMLDivElement): void {
    if (this.editingDimId === dim.id) return;
    this.editingDimId = dim.id;
    badgeEl.innerHTML = '';

    const inp = document.createElement('input');
    inp.type = 'text';
    inp.className = 'tc-sketch-dim-input';
    inp.setAttribute('data-testid', 'sketch-dim-inline-input');
    const existingFormula = this.sketchCtrl.getDimensionFormula(sketchId, dim.id);
    inp.value = existingFormula ?? (dim.type === SketchDimensionType.Angle ? `${dim.val} deg` : `${dim.val} mm`);
    let settled = false;

    const commitEdit = async () => {
      if (settled) return;
      settled = true;
      const res = await this.sketchCtrl.updateDimensionByFormula(dim.id, inp.value);
      if (!res.ok) {
        settled = false;
        inp.classList.add('invalid');
        this.store.statusBanner.value = `Dimension Error: ${res.error ?? 'Invalid formula'}`;
        return;
      }
      this.editingDimId = null;
      this.rebuildBadges();
    };

    const cancelEdit = () => {
      if (settled) return;
      settled = true;
      this.editingDimId = null;
      this.rebuildBadges();
    };

    inp.addEventListener('pointerdown', (ev) => ev.stopPropagation());
    inp.addEventListener('click', (ev) => ev.stopPropagation());
    inp.addEventListener('dblclick', (ev) => ev.stopPropagation());
    inp.addEventListener('blur', () => {
      if (!settled && this.editingDimId === dim.id && !inp.classList.contains('invalid')) {
        cancelEdit();
      }
    });
    inp.addEventListener('keydown', (ev) => {
      ev.stopPropagation();
      if (ev.key === 'Enter') {
        ev.preventDefault();
        void commitEdit();
      } else if (ev.key === 'Escape') {
        ev.preventDefault();
        cancelEdit();
      }
    });

    badgeEl.appendChild(inp);
    setTimeout(() => {
      inp.focus();
      inp.select();
    }, 0);
  }

  syncScreenPositions(): void {
    const sk = this.store.activeSketch.value;
    if (!sk || this.badges.length === 0 || this.store.fsm.mode.value !== 'SketchEdit2D') return;

    const cam = this.sceneMgr.cameraCtrl.activeCamera;
    cam.updateMatrixWorld();
    const vpW = Math.max(1, this.viewportEl.clientWidth);
    const vpH = Math.max(1, this.viewportEl.clientHeight);

    for (const b of this.badges) {
      const w = this.sketchCtrl.overlay.uvToWorld(b.uv[0], b.uv[1]);
      this.projVec.set(w[0], w[1], w[2]).project(cam);
      if (this.projVec.z < -1 || this.projVec.z > 1) {
        b.el.style.visibility = 'hidden';
        continue;
      }
      const sx = (this.projVec.x * 0.5 + 0.5) * vpW;
      const sy = (-this.projVec.y * 0.5 + 0.5) * vpH;
      b.el.style.visibility = 'visible';
      b.el.style.left = `${Math.round(sx)}px`;
      b.el.style.top = `${Math.round(sy)}px`;
    }
  }
}
