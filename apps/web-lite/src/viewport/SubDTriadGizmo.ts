// apps/web-lite/src/viewport/SubDTriadGizmo.ts
// WebGL2 Sub-D 3-Axis + 3-Plane Triad Gizmo, Ray-Plane Drag Math, Floating ΔX/ΔY/ΔZ mm Pill & MoveVertices Tx Builder (<= 450 lines).

import * as THREE from 'three';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import {
  buildSubDMoveVerticesTransaction,
  buildTriadDragPlane,
  computeTriadDragDeltaMm,
  TRIAD_MIN_RAY_PLANE_COS,
  type TriadDragPlaneSpec,
  type TriadHandleKind,
} from './SubDCageTopology';

export {
  buildSubDMoveVerticesTransaction,
  buildTriadDragPlane,
  computeTriadDragDeltaMm,
  type TriadDragPlaneSpec,
  type TriadHandleKind,
};

const TRIAD_HANDLE_PREFIX = 'Gizmo:SubDTriad:';
const AXIS_LEN = 26;
const PLANE_OFFSET = 9.5;
const PLANE_SIZE = 7.2;

export interface SubDTriadCallbacks {
  readonly onPreviewDelta: (deltaMm: Vec3Tuple) => void;
  readonly onCommitDelta: (deltaMm: Vec3Tuple) => void;
  readonly onCancelDrag: () => void;
  readonly onChangeFilterMode: (mode: 'Vertex' | 'Edge' | 'Face') => void;
  readonly onSelectEdgeLoop: () => void;
  readonly onExitEditMode: () => void;
}

function parseNumericMm(raw: string): number {
  const cleaned = raw.trim().replace(/\s*mm$/i, '');
  if (!cleaned) return 0;
  const v = Number(cleaned);
  return Number.isFinite(v) ? v : 0;
}

export class SubDTriadGizmo {
  readonly group = new THREE.Group();
  readonly pillEl = document.createElement('div');

  private built3D = false;
  private readonly pickTargets: THREE.Object3D[] = [];
  private readonly ownedGeos: THREE.BufferGeometry[] = [];
  private readonly ownedMats: THREE.Material[] = [];

  private anchor: Vec3Tuple = [0, 0, 0];
  private hasSelection = false;
  private dragSpec: TriadDragPlaneSpec | null = null;
  private numericPreviewActive = false;
  private dragStartWorld = new THREE.Vector3();
  private currentDelta: Vec3Tuple = [0, 0, 0];

  private readonly selLabelEl = document.createElement('div');
  private readonly filterBtns = new Map<'Vertex' | 'Edge' | 'Face', HTMLButtonElement>();
  private readonly edgeLoopBtn = document.createElement('button');
  private readonly dxInput = document.createElement('input');
  private readonly dyInput = document.createElement('input');
  private readonly dzInput = document.createElement('input');
  private readonly applyBtn = document.createElement('button');

  constructor(
    scene: THREE.Scene,
    private readonly requestRender: () => void,
    private readonly callbacks: SubDTriadCallbacks
  ) {
    this.group.visible = false;
    this.group.renderOrder = 18;
    scene.add(this.group);
    this.buildNumericPillDom();
  }

  get isDragging(): boolean {
    return this.dragSpec !== null;
  }

  get hasActivePreview(): boolean {
    return this.dragSpec !== null || this.numericPreviewActive;
  }

  private ensureBuilt3D(): void {
    if (this.built3D) return;
    this.built3D = true;

    const addAxis = (handle: TriadHandleKind, dir: THREE.Vector3, hex: number) => {
      const mat = new THREE.MeshBasicMaterial({ color: hex, depthTest: false });
      const hitMat = new THREE.MeshBasicMaterial({ color: hex, transparent: true, opacity: 0.0, depthWrite: false, depthTest: false });
      const shaftGeo = new THREE.CylinderGeometry(1.0, 1.0, AXIS_LEN, 12);
      const coneGeo = new THREE.ConeGeometry(3.0, 8.0, 16);
      const hitGeo = new THREE.CylinderGeometry(2.6, 2.6, AXIS_LEN + 8, 8);
      this.ownedGeos.push(shaftGeo, coneGeo, hitGeo);
      this.ownedMats.push(mat, hitMat);

      const quat = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir);
      const shaft = new THREE.Mesh(shaftGeo, mat);
      shaft.quaternion.copy(quat);
      shaft.position.copy(dir).multiplyScalar(AXIS_LEN * 0.5);
      shaft.renderOrder = 18;
      shaft.userData.triadHandle = handle;

      const cone = new THREE.Mesh(coneGeo, mat);
      cone.quaternion.copy(quat);
      cone.position.copy(dir).multiplyScalar(AXIS_LEN + 4.2);
      cone.renderOrder = 18;
      cone.userData.triadHandle = handle;

      const hitCyl = new THREE.Mesh(hitGeo, hitMat);
      hitCyl.quaternion.copy(quat);
      hitCyl.position.copy(dir).multiplyScalar((AXIS_LEN + 9) * 0.5);
      hitCyl.userData.triadHandle = handle;

      this.group.add(shaft, cone, hitCyl);
      this.pickTargets.push(cone, shaft, hitCyl);
    };

    addAxis('axis-x', new THREE.Vector3(1, 0, 0), 0xef4444);
    addAxis('axis-y', new THREE.Vector3(0, 1, 0), 0x22c55e);
    addAxis('axis-z', new THREE.Vector3(0, 0, 1), 0x3b82f6);

    const addPlane = (handle: TriadHandleKind, normal: THREE.Vector3, pos: THREE.Vector3, hex: number) => {
      const geo = new THREE.PlaneGeometry(PLANE_SIZE, PLANE_SIZE);
      const mat = new THREE.MeshBasicMaterial({ color: hex, transparent: true, opacity: 0.42, side: THREE.DoubleSide, depthTest: false, depthWrite: false });
      this.ownedGeos.push(geo);
      this.ownedMats.push(mat);
      const mesh = new THREE.Mesh(geo, mat);
      mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), normal);
      mesh.position.copy(pos);
      mesh.renderOrder = 17;
      mesh.userData.triadHandle = handle;
      this.group.add(mesh);
      this.pickTargets.push(mesh);
    };

    addPlane('plane-xy', new THREE.Vector3(0, 0, 1), new THREE.Vector3(PLANE_OFFSET, PLANE_OFFSET, 0), 0x3b82f6);
    addPlane('plane-yz', new THREE.Vector3(1, 0, 0), new THREE.Vector3(0, PLANE_OFFSET, PLANE_OFFSET), 0xef4444);
    addPlane('plane-xz', new THREE.Vector3(0, 1, 0), new THREE.Vector3(PLANE_OFFSET, 0, PLANE_OFFSET), 0x22c55e);

    const ctrGeo = new THREE.SphereGeometry(2.4, 12, 12);
    const ctrMat = new THREE.MeshBasicMaterial({ color: 0xf8fafc, depthTest: false });
    this.ownedGeos.push(ctrGeo);
    this.ownedMats.push(ctrMat);
    const ctr = new THREE.Mesh(ctrGeo, ctrMat);
    ctr.renderOrder = 19;
    this.group.add(ctr);
  }

  private buildNumericPillDom(): void {
    this.pillEl.className = 'tc-triad-pill';
    this.pillEl.setAttribute('data-testid', 'subd-triad-numeric-pill');

    const hdr = document.createElement('div');
    hdr.className = 'tc-triad-pill-hdr';
    const title = document.createElement('span');
    title.className = 'tc-triad-pill-title';
    title.textContent = '✏️ Sub-D Cage Triad';
    const exitBtn = document.createElement('button');
    exitBtn.type = 'button';
    exitBtn.className = 'tc-triad-mini-btn';
    exitBtn.setAttribute('data-testid', 'btn-subd-exit-edit');
    exitBtn.textContent = 'Done';
    exitBtn.onclick = () => this.callbacks.onExitEditMode();
    hdr.append(title, exitBtn);

    const modeRow = document.createElement('div');
    modeRow.className = 'tc-triad-mode-row';
    for (const mode of ['Vertex', 'Edge', 'Face'] as const) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'tc-triad-mode-btn';
      btn.setAttribute('data-testid', `btn-subd-sel-${mode.toLowerCase()}`);
      btn.textContent = mode;
      btn.onclick = () => this.callbacks.onChangeFilterMode(mode);
      this.filterBtns.set(mode, btn);
      modeRow.appendChild(btn);
    }
    this.edgeLoopBtn.type = 'button';
    this.edgeLoopBtn.className = 'tc-triad-mini-btn';
    this.edgeLoopBtn.setAttribute('data-testid', 'btn-subd-edge-loop');
    this.edgeLoopBtn.textContent = 'Loop';
    this.edgeLoopBtn.title = 'Select full quad Edge Loop';
    this.edgeLoopBtn.onclick = () => this.callbacks.onSelectEdgeLoop();
    modeRow.appendChild(this.edgeLoopBtn);

    this.selLabelEl.className = 'tc-triad-sel-label';
    this.selLabelEl.setAttribute('data-testid', 'subd-triad-selection-label');

    const deltaGrid = document.createElement('div');
    deltaGrid.className = 'tc-triad-delta-grid';
    const setupAxisInput = (inp: HTMLInputElement, labelText: string, cls: string, testId: string) => {
      const wrap = document.createElement('label');
      wrap.className = `tc-triad-axis-field ${cls}`;
      const lbl = document.createElement('span');
      lbl.textContent = labelText;
      inp.type = 'text';
      inp.inputMode = 'decimal';
      inp.value = '0';
      inp.className = 'tc-triad-inp';
      inp.setAttribute('data-testid', testId);
      inp.addEventListener('input', () => {
        if (!this.hasSelection) return;
        const d = this.readInputsDelta();
        this.currentDelta = d;
        this.numericPreviewActive = Math.hypot(d[0], d[1], d[2]) > 1e-6;
        this.group.position.set(this.anchor[0] + d[0], this.anchor[1] + d[1], this.anchor[2] + d[2]);
        this.callbacks.onPreviewDelta(d);
      });
      inp.addEventListener('keydown', (ev) => {
        if (ev.key === 'Enter') {
          ev.preventDefault();
          ev.stopPropagation();
          this.commitNumericInputs();
        }
      });
      wrap.append(lbl, inp);
      deltaGrid.appendChild(wrap);
    };
    setupAxisInput(this.dxInput, 'ΔX', 'axis-x', 'input-triad-dx');
    setupAxisInput(this.dyInput, 'ΔY', 'axis-y', 'input-triad-dy');
    setupAxisInput(this.dzInput, 'ΔZ', 'axis-z', 'input-triad-dz');

    this.applyBtn.type = 'button';
    this.applyBtn.className = 'tc-triad-apply-btn';
    this.applyBtn.setAttribute('data-testid', 'btn-triad-apply');
    this.applyBtn.textContent = 'Apply Δ (Enter)';
    this.applyBtn.onclick = () => this.commitNumericInputs();

    this.pillEl.append(hdr, modeRow, this.selLabelEl, deltaGrid, this.applyBtn);
  }

  private readInputsDelta(): Vec3Tuple {
    return [parseNumericMm(this.dxInput.value), parseNumericMm(this.dyInput.value), parseNumericMm(this.dzInput.value)];
  }

  private writeInputsDelta(d: Vec3Tuple): void {
    this.dxInput.value = Math.abs(d[0]) < 1e-4 ? '0' : d[0].toFixed(2);
    this.dyInput.value = Math.abs(d[1]) < 1e-4 ? '0' : d[1].toFixed(2);
    this.dzInput.value = Math.abs(d[2]) < 1e-4 ? '0' : d[2].toFixed(2);
  }

  private commitNumericInputs(): void {
    if (!this.hasSelection) return;
    const d = this.readInputsDelta();
    if (Math.hypot(d[0], d[1], d[2]) <= 1e-6) return;
    this.callbacks.onCommitDelta(d);
  }

  syncState(opts: {
    readonly editModeOpen: boolean;
    readonly selection: SubDCageSelectionState;
    readonly anchorWorld: Vec3Tuple | null;
    readonly camera: THREE.Camera;
  }): void {
    this.pillEl.classList.toggle('open', opts.editModeOpen);
    for (const [m, btn] of this.filterBtns) {
      btn.classList.toggle('active', opts.selection.mode === m);
    }
    this.edgeLoopBtn.disabled = !(opts.selection.mode === 'Edge' && opts.selection.edges.length > 0);

    const vCnt = opts.selection.vertices.length;
    const eCnt = opts.selection.edges.length;
    const fCnt = opts.selection.faces.length;
    this.hasSelection = opts.editModeOpen && opts.anchorWorld !== null && (vCnt > 0 || eCnt > 0 || fCnt > 0);

    if (vCnt > 0) this.selLabelEl.textContent = vCnt === 1 ? `Selected: V#${opts.selection.vertices[0]}` : `Selected: ${vCnt} Vertices`;
    else if (eCnt > 0) this.selLabelEl.textContent = `Selected: ${eCnt} Edge${eCnt > 1 ? 's' : ''}`;
    else if (fCnt > 0) this.selLabelEl.textContent = `Selected: ${fCnt} Face${fCnt > 1 ? 's' : ''}`;
    else this.selLabelEl.textContent = `Click cage ${opts.selection.mode} (Shift+Click multi)`;

    this.dxInput.disabled = !this.hasSelection;
    this.dyInput.disabled = !this.hasSelection;
    this.dzInput.disabled = !this.hasSelection;
    this.applyBtn.disabled = !this.hasSelection;

    if (!this.hasSelection || !opts.anchorWorld) {
      this.group.visible = false;
      this.numericPreviewActive = false;
      this.currentDelta = [0, 0, 0];
      this.writeInputsDelta([0, 0, 0]);
      this.requestRender();
      return;
    }

    this.ensureBuilt3D();
    this.anchor = opts.anchorWorld;
    this.numericPreviewActive = false;
    this.currentDelta = [0, 0, 0];
    this.writeInputsDelta([0, 0, 0]);
    this.group.position.set(opts.anchorWorld[0], opts.anchorWorld[1], opts.anchorWorld[2]);
    this.updateScaleForCamera(opts.camera);
    this.group.visible = true;
    this.requestRender();
  }

  updateScaleForCamera(camera: THREE.Camera): void {
    if (!this.built3D) return;
    let s: number;
    if ((camera as THREE.OrthographicCamera).isOrthographicCamera) {
      const ortho = camera as THREE.OrthographicCamera;
      const frustumH = Math.abs(ortho.top - ortho.bottom) / Math.max(0.01, ortho.zoom);
      s = Math.max(0.25, Math.min(4.0, frustumH * 0.0038));
    } else {
      const pos = this.group.visible ? this.group.position : new THREE.Vector3(...this.anchor);
      const dist = camera.position.distanceTo(pos);
      s = Math.max(0.25, Math.min(4.0, dist * 0.003));
    }
    this.group.scale.setScalar(s);
  }

  pickTriad(raycaster: THREE.Raycaster, camera?: THREE.Camera): PickedSceneEntity | null {
    if (!this.group.visible || !this.built3D) return null;
    if (camera) this.updateScaleForCamera(camera);
    this.group.updateMatrixWorld(true);
    const hits = raycaster.intersectObjects(this.pickTargets, false);
    const first = hits[0];
    const handleKind = first?.object.userData.triadHandle as TriadHandleKind | undefined;
    if (!first || !handleKind) return null;
    return {
      tier: 1,
      category: 'Gizmo',
      handle: `${TRIAD_HANDLE_PREFIX}${handleKind}`,
      label: `Sub-D Triad (${handleKind.toUpperCase()})`,
      pointWorld: [first.point.x, first.point.y, first.point.z],
      screenDistPx: 0,
      rayDepthMm: first.distance,
    };
  }

  beginDrag(handleStr: string, ray: THREE.Ray): boolean {
    if (!this.hasSelection || !handleStr.startsWith(TRIAD_HANDLE_PREFIX)) return false;
    const kind = handleStr.slice(TRIAD_HANDLE_PREFIX.length) as TriadHandleKind;
    const spec = buildTriadDragPlane(kind, this.anchor, [ray.direction.x, ray.direction.y, ray.direction.z]);
    if (Math.abs(ray.direction.dot(spec.plane.normal)) < TRIAD_MIN_RAY_PLANE_COS) return false;
    const startPt = new THREE.Vector3();
    if (!ray.intersectPlane(spec.plane, startPt)) return false;
    this.dragSpec = spec;
    this.numericPreviewActive = false;
    this.dragStartWorld.copy(startPt);
    this.currentDelta = [0, 0, 0];
    return true;
  }

  updateDrag(ray: THREE.Ray): boolean {
    if (!this.dragSpec) return false;
    const delta = computeTriadDragDeltaMm(this.dragSpec, this.dragStartWorld, ray);
    if (!delta) return true;
    this.currentDelta = delta;
    this.group.position.set(this.anchor[0] + delta[0], this.anchor[1] + delta[1], this.anchor[2] + delta[2]);
    this.writeInputsDelta(delta);
    this.callbacks.onPreviewDelta(delta);
    return true;
  }

  endDrag(): void {
    if (!this.dragSpec) return;
    const delta: Vec3Tuple = [this.currentDelta[0], this.currentDelta[1], this.currentDelta[2]];
    this.dragSpec = null;
    this.numericPreviewActive = false;
    if (Math.hypot(delta[0], delta[1], delta[2]) > 1e-4) {
      this.callbacks.onCommitDelta(delta);
    } else {
      this.group.position.set(this.anchor[0], this.anchor[1], this.anchor[2]);
      this.callbacks.onCancelDrag();
    }
  }

  cancelDrag(): boolean {
    if (!this.dragSpec && !this.numericPreviewActive) return false;
    this.dragSpec = null;
    this.numericPreviewActive = false;
    this.currentDelta = [0, 0, 0];
    this.group.position.set(this.anchor[0], this.anchor[1], this.anchor[2]);
    this.writeInputsDelta([0, 0, 0]);
    if (document.activeElement && this.pillEl.contains(document.activeElement)) {
      (document.activeElement as HTMLElement).blur();
    }
    this.callbacks.onCancelDrag();
    return true;
  }

  dispose(): void {
    for (const g of this.ownedGeos) g.dispose();
    for (const m of this.ownedMats) m.dispose();
    this.ownedGeos.length = 0;
    this.ownedMats.length = 0;
    this.group.clear();
    this.pillEl.remove();
  }
}
