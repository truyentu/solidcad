// apps/web-lite/src/viewport/CadCameraController.ts
// Mechanical Y-Up Ortho/Persp Camera Controller, 26-View Slerp & Normal-To 180° Flip (SPEC-WEB-P2-v1.0 §3.2).

import * as THREE from 'three';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { NavPreset } from '../state/WorkspaceStore';

export interface NamedViewSpec {
  readonly id: string;
  readonly label: string;
  readonly dirFromTarget: Vec3Tuple;
  readonly up: Vec3Tuple;
}

const S2 = Math.SQRT1_2;
const S3 = 1 / Math.sqrt(3);

export const STANDARD_26_VIEWS: readonly NamedViewSpec[] = [
  // 6 Principal Faces (Y-Up SOLIDWORKS convention: Front=+Z, Top=+Y, Right=+X)
  { id: 'front', label: 'Front', dirFromTarget: [0, 0, 1], up: [0, 1, 0] },
  { id: 'back', label: 'Back', dirFromTarget: [0, 0, -1], up: [0, 1, 0] },
  { id: 'top', label: 'Top', dirFromTarget: [0, 1, 0], up: [0, 0, -1] },
  { id: 'bottom', label: 'Bottom', dirFromTarget: [0, -1, 0], up: [0, 0, 1] },
  { id: 'right', label: 'Right', dirFromTarget: [1, 0, 0], up: [0, 1, 0] },
  { id: 'left', label: 'Left', dirFromTarget: [-1, 0, 0], up: [0, 1, 0] },
  // 8 Corners (Isometric + 7 octants)
  { id: 'iso', label: 'Isometric', dirFromTarget: [S3, S3, S3], up: [0, 1, 0] },
  { id: 'iso_nw', label: 'Top-Front-Left', dirFromTarget: [-S3, S3, S3], up: [0, 1, 0] },
  { id: 'iso_ne', label: 'Top-Back-Right', dirFromTarget: [S3, S3, -S3], up: [0, 1, 0] },
  { id: 'iso_nbw', label: 'Top-Back-Left', dirFromTarget: [-S3, S3, -S3], up: [0, 1, 0] },
  { id: 'iso_se', label: 'Bottom-Front-Right', dirFromTarget: [S3, -S3, S3], up: [0, 1, 0] },
  { id: 'iso_sw', label: 'Bottom-Front-Left', dirFromTarget: [-S3, -S3, S3], up: [0, 1, 0] },
  { id: 'iso_sbe', label: 'Bottom-Back-Right', dirFromTarget: [S3, -S3, -S3], up: [0, 1, 0] },
  { id: 'iso_sbw', label: 'Bottom-Back-Left', dirFromTarget: [-S3, -S3, -S3], up: [0, 1, 0] },
  // 12 Bevel 45° Edges
  { id: 'e_tf', label: 'Top-Front', dirFromTarget: [0, S2, S2], up: [0, S2, -S2] },
  { id: 'e_tb', label: 'Top-Back', dirFromTarget: [0, S2, -S2], up: [0, S2, S2] },
  { id: 'e_tr', label: 'Top-Right', dirFromTarget: [S2, S2, 0], up: [-S2, S2, 0] },
  { id: 'e_tl', label: 'Top-Left', dirFromTarget: [-S2, S2, 0], up: [S2, S2, 0] },
  { id: 'e_bf', label: 'Bottom-Front', dirFromTarget: [0, -S2, S2], up: [0, S2, S2] },
  { id: 'e_bb', label: 'Bottom-Back', dirFromTarget: [0, -S2, -S2], up: [0, S2, -S2] },
  { id: 'e_br', label: 'Bottom-Right', dirFromTarget: [S2, -S2, 0], up: [S2, S2, 0] },
  { id: 'e_bl', label: 'Bottom-Left', dirFromTarget: [-S2, -S2, 0], up: [-S2, S2, 0] },
  { id: 'e_fr', label: 'Front-Right', dirFromTarget: [S2, 0, S2], up: [0, 1, 0] },
  { id: 'e_fl', label: 'Front-Left', dirFromTarget: [-S2, 0, S2], up: [0, 1, 0] },
  { id: 'e_bkr', label: 'Back-Right', dirFromTarget: [S2, 0, -S2], up: [0, 1, 0] },
  { id: 'e_bkl', label: 'Back-Left', dirFromTarget: [-S2, 0, -S2], up: [0, 1, 0] },
];

export class CadCameraController {
  readonly perspCam: THREE.PerspectiveCamera;
  readonly orthoCam: THREE.OrthographicCamera;
  readonly target = new THREE.Vector3(0, 0, 0);

  private isOrtho = false;
  private widthPx = 1280;
  private heightPx = 720;
  private navPreset: NavPreset = 'SOLIDWORKS';
  private lastNormalToSig = '';
  private lastNormalFlipped = false;

  // Smooth 220ms Slerp state
  private animActive = false;
  private animStartMs = 0;
  private animDurationMs = 220;
  private readonly animFromQuat = new THREE.Quaternion();
  private readonly animToQuat = new THREE.Quaternion();
  private readonly animFromTarget = new THREE.Vector3();
  private readonly animToTarget = new THREE.Vector3();
  private animDist = 350;

  // Pointer drag state
  private dragMode: 'none' | 'orbit' | 'pan' = 'none';
  private lastPointerX = 0;
  private lastPointerY = 0;

  constructor(private readonly requestRender: () => void) {
    this.perspCam = new THREE.PerspectiveCamera(42, 16 / 9, 0.5, 500000);
    this.perspCam.position.set(220, 180, 240);
    this.perspCam.up.set(0, 1, 0);
    this.perspCam.lookAt(this.target);

    this.orthoCam = new THREE.OrthographicCamera(-200, 200, 120, -120, -100000, 500000);
    this.syncCamerasFromPersp();
  }

  get activeCamera(): THREE.PerspectiveCamera | THREE.OrthographicCamera {
    return this.isOrtho ? this.orthoCam : this.perspCam;
  }

  get isAnimating(): boolean {
    return this.animActive;
  }

  setNavPreset(preset: NavPreset): void {
    this.navPreset = preset;
  }

  setViewportSize(width: number, height: number): void {
    this.widthPx = Math.max(1, width);
    this.heightPx = Math.max(1, height);
    this.perspCam.aspect = this.widthPx / this.heightPx;
    this.perspCam.updateProjectionMatrix();
    this.syncOrthoFrustum();
  }

  setOrthographic(enableOrtho: boolean): void {
    if (this.isOrtho === enableOrtho) return;
    this.isOrtho = enableOrtho;
    this.syncCamerasFromPersp();
    this.requestRender();
  }

  private syncOrthoFrustum(): void {
    const dist = Math.max(1.0, this.perspCam.position.distanceTo(this.target));
    const fovRad = THREE.MathUtils.degToRad(this.perspCam.fov);
    const halfH = dist * Math.tan(fovRad * 0.5);
    const halfW = halfH * (this.widthPx / this.heightPx);
    this.orthoCam.left = -halfW;
    this.orthoCam.right = halfW;
    this.orthoCam.top = halfH;
    this.orthoCam.bottom = -halfH;
    this.orthoCam.near = -Math.max(50000, dist * 20);
    this.orthoCam.far = Math.max(200000, dist * 40);
    this.orthoCam.updateProjectionMatrix();
  }

  private syncCamerasFromPersp(): void {
    const dist = Math.max(1.0, this.perspCam.position.distanceTo(this.target));
    this.perspCam.near = Math.max(0.1, dist * 0.002);
    this.perspCam.far = Math.max(50000, dist * 50);
    this.perspCam.updateProjectionMatrix();
    this.perspCam.updateMatrixWorld(true);

    this.orthoCam.position.copy(this.perspCam.position);
    this.orthoCam.quaternion.copy(this.perspCam.quaternion);
    this.orthoCam.up.copy(this.perspCam.up);
    this.syncOrthoFrustum();
    this.orthoCam.updateMatrixWorld(true);
  }

  orbitImmediate(deltaYawRad: number, deltaPitchRad: number): void {
    this.animActive = false;
    const offset = this.perspCam.position.clone().sub(this.target);
    const right = new THREE.Vector3(1, 0, 0).applyQuaternion(this.perspCam.quaternion).normalize();
    const up = this.perspCam.up.clone().normalize();

    const qYaw = new THREE.Quaternion().setFromAxisAngle(up, deltaYawRad);
    const qPitch = new THREE.Quaternion().setFromAxisAngle(right, deltaPitchRad);
    const qCombined = qYaw.multiply(qPitch);

    offset.applyQuaternion(qCombined);
    this.perspCam.up.applyQuaternion(qCombined).normalize();
    this.perspCam.position.copy(this.target).add(offset);
    this.perspCam.lookAt(this.target);
    this.syncCamerasFromPersp();
    this.requestRender();
  }

  panImmediate(deltaPxX: number, deltaPxY: number): void {
    this.animActive = false;
    const dist = Math.max(1.0, this.perspCam.position.distanceTo(this.target));
    const fovRad = THREE.MathUtils.degToRad(this.perspCam.fov);
    const worldPerPx = (2 * dist * Math.tan(fovRad * 0.5)) / this.heightPx;

    const right = new THREE.Vector3(1, 0, 0).applyQuaternion(this.perspCam.quaternion).normalize();
    const up = new THREE.Vector3(0, 1, 0).applyQuaternion(this.perspCam.quaternion).normalize();
    const panVec = right.multiplyScalar(-deltaPxX * worldPerPx).add(up.multiplyScalar(deltaPxY * worldPerPx));

    this.perspCam.position.add(panVec);
    this.target.add(panVec);
    this.syncCamerasFromPersp();
    this.requestRender();
  }

  zoomAtCursor(wheelDeltaY: number, ndcX: number, ndcY: number): void {
    this.animActive = false;
    const factor = Math.exp(Math.sign(wheelDeltaY) * 0.12);
    const oldDist = Math.max(2.0, this.perspCam.position.distanceTo(this.target));
    const newDist = Math.max(2.0, Math.min(250000, oldDist * factor));

    const ray = new THREE.Raycaster();
    ray.setFromCamera(new THREE.Vector2(ndcX, ndcY), this.activeCamera);
    const plane = new THREE.Plane().setFromNormalAndCoplanarPoint(
      this.perspCam.getWorldDirection(new THREE.Vector3()).negate(),
      this.target
    );
    const cursorWorld = new THREE.Vector3();
    if (ray.ray.intersectPlane(plane, cursorWorld)) {
      const ratio = 1 - newDist / oldDist;
      const shift = cursorWorld.sub(this.target).multiplyScalar(ratio);
      this.target.add(shift);
    }

    const dirFromTarget = this.perspCam.position.clone().sub(this.target).normalize();
    this.perspCam.position.copy(this.target).addScaledVector(dirFromTarget, newDist);
    this.syncCamerasFromPersp();
    this.requestRender();
  }

  rollScreen90Deg(clockwise: boolean): void {
    const viewDir = this.perspCam.getWorldDirection(new THREE.Vector3()).normalize();
    const q = new THREE.Quaternion().setFromAxisAngle(viewDir, clockwise ? -Math.PI / 2 : Math.PI / 2);
    this.perspCam.up.applyQuaternion(q).normalize();
    this.perspCam.lookAt(this.target);
    this.syncCamerasFromPersp();
    this.requestRender();
  }

  fitBounds(bmin: Vec3Tuple, bmax: Vec3Tuple, immediate = false): void {
    if (!Number.isFinite(bmin[0]) || !Number.isFinite(bmax[0]) || bmin[0] > bmax[0]) {
      return; // Trap #5: Empty scene bbox guard!
    }
    const center = new THREE.Vector3(
      0.5 * (bmin[0] + bmax[0]),
      0.5 * (bmin[1] + bmax[1]),
      0.5 * (bmin[2] + bmax[2])
    );
    const diag = Math.hypot(bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]);
    const radius = Math.max(25, diag * 0.5);
    const fovRad = THREE.MathUtils.degToRad(this.perspCam.fov);
    const fitDist = (radius / Math.sin(fovRad * 0.5)) * 1.18;

    const dir = this.perspCam.position.clone().sub(this.target);
    if (dir.lengthSq() < 1e-9) dir.set(S3, S3, S3);
    dir.normalize();

    if (immediate) {
      this.animActive = false;
      this.target.copy(center);
      this.perspCam.position.copy(center).addScaledVector(dir, fitDist);
      this.perspCam.lookAt(this.target);
      this.syncCamerasFromPersp();
      this.requestRender();
    } else {
      this.startTransitionTo(center, dir, this.perspCam.up.clone(), fitDist);
    }
  }

  snapToNamedView(viewId: string, immediate = false): void {
    const spec = STANDARD_26_VIEWS.find((v) => v.id === viewId) ?? STANDARD_26_VIEWS[0]!;
    this.lastNormalToSig = '';
    const dist = Math.max(20, this.perspCam.position.distanceTo(this.target));
    const dir = new THREE.Vector3(...spec.dirFromTarget).normalize();
    const up = new THREE.Vector3(...spec.up).normalize();
    if (immediate) {
      this.animActive = false;
      this.perspCam.position.copy(this.target).addScaledVector(dir, dist);
      this.perspCam.up.copy(up);
      this.perspCam.lookAt(this.target);
      this.syncCamerasFromPersp();
      this.requestRender();
    } else {
      this.startTransitionTo(this.target.clone(), dir, up, dist);
    }
  }

  /**
   * INS-SW-01 F03 Normal-To:
   * 1st call aligns camera looking into -normal (+uAxis horizontal);
   * 2nd consecutive call on the same plane flips 180° to -normal with -uAxis so ViewUp never inverts!
   */
  alignNormalTo(origin: Vec3Tuple, normal: Vec3Tuple, uAxis?: Vec3Tuple, immediate = false): boolean {
    const sig = `${origin[0].toFixed(2)},${origin[1].toFixed(2)},${origin[2].toFixed(2)}|${normal[0].toFixed(4)},${normal[1].toFixed(4)},${normal[2].toFixed(4)}`;
    if (this.lastNormalToSig === sig) {
      this.lastNormalFlipped = !this.lastNormalFlipped;
    } else {
      this.lastNormalToSig = sig;
      this.lastNormalFlipped = false;
    }

    const n = new THREE.Vector3(...normal).normalize();
    let u = uAxis ? new THREE.Vector3(...uAxis) : new THREE.Vector3(1, 0, 0);
    if (Math.abs(u.dot(n)) > 0.98) {
      u = Math.abs(n.y) < 0.9 ? new THREE.Vector3(0, 1, 0).cross(n) : new THREE.Vector3(1, 0, 0).cross(n);
    }
    u.sub(n.clone().multiplyScalar(u.dot(n))).normalize();

    const effNormal = this.lastNormalFlipped ? n.clone().negate() : n.clone();
    const effU = this.lastNormalFlipped ? u.clone().negate() : u.clone();
    const viewUp = effNormal.clone().cross(effU).normalize();
    const dist = Math.max(40, this.perspCam.position.distanceTo(this.target));
    const newTarget = new THREE.Vector3(...origin);

    if (immediate) {
      this.animActive = false;
      this.target.copy(newTarget);
      this.perspCam.position.copy(newTarget).addScaledVector(effNormal, dist);
      this.perspCam.up.copy(viewUp);
      this.perspCam.lookAt(this.target);
      this.syncCamerasFromPersp();
      this.requestRender();
    } else {
      this.startTransitionTo(newTarget, effNormal, viewUp, dist);
    }
    return this.lastNormalFlipped;
  }

  private startTransitionTo(newTarget: THREE.Vector3, dirFromTarget: THREE.Vector3, up: THREE.Vector3, dist: number): void {
    const tempCam = this.perspCam.clone();
    tempCam.position.copy(newTarget).addScaledVector(dirFromTarget, dist);
    tempCam.up.copy(up);
    tempCam.lookAt(newTarget);

    this.animFromQuat.copy(this.perspCam.quaternion);
    this.animToQuat.copy(tempCam.quaternion);
    this.animFromTarget.copy(this.target);
    this.animToTarget.copy(newTarget);
    this.animDist = dist;
    this.animStartMs = performance.now();
    this.animActive = true;
    this.requestRender();
  }

  stepAnimation(nowMs: number): boolean {
    if (!this.animActive) return false;
    const rawT = Math.min(1, (nowMs - this.animStartMs) / this.animDurationMs);
    const eased = 1 - Math.pow(1 - rawT, 3);

    this.target.lerpVectors(this.animFromTarget, this.animToTarget, eased);
    this.perspCam.quaternion.slerpQuaternions(this.animFromQuat, this.animToQuat, eased);
    const backDir = new THREE.Vector3(0, 0, 1).applyQuaternion(this.perspCam.quaternion);
    const upDir = new THREE.Vector3(0, 1, 0).applyQuaternion(this.perspCam.quaternion);
    this.perspCam.position.copy(this.target).addScaledVector(backDir, this.animDist);
    this.perspCam.up.copy(upDir);
    this.syncCamerasFromPersp();

    if (rawT >= 1) {
      this.animActive = false;
    }
    return this.animActive;
  }

  handlePointerDown(ev: PointerEvent): boolean {
    const isMiddle = ev.button === 1;
    const isAltLeft = ev.button === 0 && ev.altKey && !ev.shiftKey;
    if (!isMiddle && !isAltLeft) return false;

    this.lastPointerX = ev.clientX;
    this.lastPointerY = ev.clientY;
    if (this.navPreset === 'SOLIDWORKS') {
      this.dragMode = ev.ctrlKey ? 'pan' : 'orbit';
    } else {
      this.dragMode = ev.shiftKey ? 'orbit' : 'pan';
    }
    return true;
  }

  handlePointerMove(ev: PointerEvent): boolean {
    if (this.dragMode === 'none') return false;
    const dx = ev.clientX - this.lastPointerX;
    const dy = ev.clientY - this.lastPointerY;
    this.lastPointerX = ev.clientX;
    this.lastPointerY = ev.clientY;
    if (this.dragMode === 'orbit') {
      this.orbitImmediate(-dx * 0.0065, -dy * 0.0065);
    } else {
      this.panImmediate(dx, dy);
    }
    return true;
  }

  handlePointerUp(): boolean {
    if (this.dragMode === 'none') return false;
    this.dragMode = 'none';
    return true;
  }
}
