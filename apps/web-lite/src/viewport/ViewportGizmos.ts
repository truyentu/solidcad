// apps/web-lite/src/viewport/ViewportGizmos.ts
// 3D Interactive Viewport Gizmos: Axis Drag Arrow, 6-Face CropBox, Measure Line & DIN 3124 Wrench Cylinder (<= 450 lines).

import * as THREE from 'three';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';

export class ViewportGizmos {
  readonly group = new THREE.Group();

  private arrowGroup: THREE.Group | null = null;
  private arrowTipMesh: THREE.Mesh | null = null;
  private arrowOrigin: Vec3Tuple = [0, 0, 0];
  private arrowDir: Vec3Tuple = [0, 0, 1];
  private arrowOnDrag?: (deltaMm: number) => void;

  private cropBoxGroup: THREE.Group | null = null;
  private socketPreviewGroup: THREE.Group | null = null;
  private measureGroup: THREE.Group | null = null;

  private draggingArrow = false;
  private dragStartWorld = new THREE.Vector3();
  private readonly dragPlane = new THREE.Plane();

  constructor(
    scene: THREE.Scene,
    private readonly requestRender: () => void
  ) {
    this.group.renderOrder = 12;
    scene.add(this.group);
  }

  private clearSubgroup(sub: THREE.Group | null): null {
    if (!sub) return null;
    sub.traverse((obj) => {
      const m = obj as THREE.Mesh;
      if (m.geometry) m.geometry.dispose();
    });
    this.group.remove(sub);
    return null;
  }

  clearAll(): void {
    this.arrowGroup = this.clearSubgroup(this.arrowGroup);
    this.arrowTipMesh = null;
    this.arrowOnDrag = undefined;
    this.cropBoxGroup = this.clearSubgroup(this.cropBoxGroup);
    this.socketPreviewGroup = this.clearSubgroup(this.socketPreviewGroup);
    this.measureGroup = this.clearSubgroup(this.measureGroup);
    this.requestRender();
  }

  setAxisDragArrow(
    origin: Vec3Tuple,
    dir: Vec3Tuple,
    lengthMm: number,
    onDragDeltaMm?: (deltaMm: number) => void
  ): void {
    this.arrowGroup = this.clearSubgroup(this.arrowGroup);
    this.arrowTipMesh = null;
    this.arrowOrigin = origin;
    const d = new THREE.Vector3(...dir).normalize();
    this.arrowDir = [d.x, d.y, d.z];
    this.arrowOnDrag = onDragDeltaMm;

    const g = new THREE.Group();
    const shaftLen = Math.max(18, Math.abs(lengthMm));
    const sign = lengthMm < 0 ? -1 : 1;
    const effDir = d.clone().multiplyScalar(sign);

    const shaftGeo = new THREE.CylinderGeometry(1.4, 1.4, shaftLen, 14);
    const tipGeo = new THREE.ConeGeometry(4.8, 12, 18);
    const mat = new THREE.MeshBasicMaterial({ color: 0xf59e0b, depthTest: false });

    const quat = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), effDir);
    const base = new THREE.Vector3(...origin);

    const shaft = new THREE.Mesh(shaftGeo, mat);
    shaft.quaternion.copy(quat);
    shaft.position.copy(base).addScaledVector(effDir, shaftLen * 0.5);

    const tip = new THREE.Mesh(tipGeo, mat);
    tip.quaternion.copy(quat);
    tip.position.copy(base).addScaledVector(effDir, shaftLen + 6);
    tip.userData.gizmoId = 'axis-arrow-tip';

    g.add(shaft, tip);
    this.group.add(g);
    this.arrowGroup = g;
    this.arrowTipMesh = tip;
    this.requestRender();
  }

  setCropBoxPreview(minMm: Vec3Tuple, maxMm: Vec3Tuple): void {
    this.cropBoxGroup = this.clearSubgroup(this.cropBoxGroup);
    const g = new THREE.Group();
    const sx = Math.max(1, maxMm[0] - minMm[0]);
    const sy = Math.max(1, maxMm[1] - minMm[1]);
    const sz = Math.max(1, maxMm[2] - minMm[2]);
    const boxGeo = new THREE.BoxGeometry(sx, sy, sz);
    const edgesGeo = new THREE.EdgesGeometry(boxGeo);
    boxGeo.dispose();
    const line = new THREE.LineSegments(
      edgesGeo,
      new THREE.LineBasicMaterial({ color: 0x38bdf8, transparent: true, opacity: 0.9 })
    );
    line.position.set(0.5 * (minMm[0] + maxMm[0]), 0.5 * (minMm[1] + maxMm[1]), 0.5 * (minMm[2] + maxMm[2]));
    g.add(line);
    this.group.add(g);
    this.cropBoxGroup = g;
    this.requestRender();
  }

  setSocketClearancePreview(
    entryPoints: readonly Vec3Tuple[],
    holeAxisIntoBody: Vec3Tuple,
    socketOdMm: number,
    socketLengthMm: number
  ): void {
    this.socketPreviewGroup = this.clearSubgroup(this.socketPreviewGroup);
    if (entryPoints.length === 0 || socketOdMm <= 0 || socketLengthMm <= 0) return;

    const g = new THREE.Group();
    const outward = new THREE.Vector3(...holeAxisIntoBody).normalize().negate();
    const quat = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), outward);
    const mat = new THREE.MeshBasicMaterial({
      color: 0x22d3ee,
      transparent: true,
      opacity: 0.28,
      depthWrite: false,
      wireframe: false,
    });

    for (const pt of entryPoints) {
      const cylGeo = new THREE.CylinderGeometry(socketOdMm * 0.5, socketOdMm * 0.5, socketLengthMm, 24);
      const mesh = new THREE.Mesh(cylGeo, mat);
      mesh.quaternion.copy(quat);
      mesh.position.set(pt[0], pt[1], pt[2]).addScaledVector(outward, socketLengthMm * 0.5);
      g.add(mesh);
    }
    this.group.add(g);
    this.socketPreviewGroup = g;
    this.requestRender();
  }

  setMeasureSegment(pA: Vec3Tuple | null, pB: Vec3Tuple | null): void {
    this.measureGroup = this.clearSubgroup(this.measureGroup);
    if (!pA) return;
    const g = new THREE.Group();
    const sphMat = new THREE.MeshBasicMaterial({ color: 0x10b981, depthTest: false });
    const sA = new THREE.Mesh(new THREE.SphereGeometry(2.2, 12, 12), sphMat);
    sA.position.set(...pA);
    g.add(sA);
    if (pB) {
      const sB = new THREE.Mesh(new THREE.SphereGeometry(2.2, 12, 12), sphMat);
      sB.position.set(...pB);
      const lGeo = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(...pA), new THREE.Vector3(...pB)]);
      const line = new THREE.Line(lGeo, new THREE.LineBasicMaterial({ color: 0x10b981, depthTest: false }));
      g.add(sB, line);
    }
    this.group.add(g);
    this.measureGroup = g;
    this.requestRender();
  }

  pickGizmo(raycaster: THREE.Raycaster): PickedSceneEntity | null {
    if (!this.arrowTipMesh) return null;
    const hits = raycaster.intersectObject(this.arrowTipMesh, false);
    const first = hits[0];
    if (!first) return null;
    return {
      tier: 1,
      category: 'Gizmo',
      handle: 'Gizmo:AxisArrow',
      label: 'Drag Depth / Offset Handle',
      pointWorld: [first.point.x, first.point.y, first.point.z],
      screenDistPx: 0,
      rayDepthMm: first.distance,
    };
  }

  beginArrowDrag(ray: THREE.Ray): boolean {
    if (!this.arrowTipMesh || !this.arrowOnDrag) return false;
    this.draggingArrow = true;
    const axis = new THREE.Vector3(...this.arrowDir).normalize();
    let planeN = ray.direction.clone().cross(axis).cross(axis);
    if (planeN.lengthSq() <= 1e-6) {
      const ortho = Math.abs(axis.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0);
      planeN = ortho.cross(axis).normalize();
    } else {
      planeN.normalize();
    }
    this.dragPlane.setFromNormalAndCoplanarPoint(planeN, new THREE.Vector3(...this.arrowOrigin));
    return ray.intersectPlane(this.dragPlane, this.dragStartWorld) !== null;
  }

  updateArrowDrag(ray: THREE.Ray): boolean {
    if (!this.draggingArrow || !this.arrowOnDrag) return false;
    const axis = new THREE.Vector3(...this.arrowDir).normalize();
    const cur = new THREE.Vector3();
    if (ray.intersectPlane(this.dragPlane, cur)) {
      const deltaMm = cur.sub(this.dragStartWorld).dot(axis);
      this.arrowOnDrag(deltaMm);
    }
    return true;
  }

  endArrowDrag(): void {
    this.draggingArrow = false;
  }

  get isDragging(): boolean {
    return this.draggingArrow;
  }

  get currentArrowOrigin(): Vec3Tuple | null {
    return this.arrowGroup ? this.arrowOrigin : null;
  }

  get currentArrowDir(): Vec3Tuple | null {
    return this.arrowGroup ? this.arrowDir : null;
  }
}
