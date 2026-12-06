// apps/web-lite/src/viewport/SketchCanvasOverlay.ts
// General 3D Sketch Plane Grid, Ray-to-UV Projection (0 Z=0 assumptions!) & Rubber-Band Preview (<= 450 lines).

import * as THREE from 'three';
import type { SketchGetStateResult, Vec3Tuple } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { ThreeSceneManager } from './ThreeSceneManager';

export interface SketchUvHit {
  readonly u: number;
  readonly v: number;
  readonly snappedPointId: number | null;
  readonly snappedToOrigin: boolean;
  readonly worldPos: Vec3Tuple;
}

export class SketchCanvasOverlay {
  readonly overlayGroup = new THREE.Group();
  private gridGroup: THREE.Group | null = null;
  private rubberBandLine: THREE.Line | null = null;

  constructor(
    private readonly sceneMgr: ThreeSceneManager,
    private readonly store: WorkspaceStore
  ) {
    this.overlayGroup.renderOrder = 10;
    this.sceneMgr.scene.add(this.overlayGroup);

    store.activeSketch.subscribe((sk) => {
      this.rebuildSketchPlaneGrid(sk);
      this.sceneMgr.requestRender();
    });
  }

  private clearGroup(g: THREE.Group | null): null {
    if (!g) return null;
    g.traverse((o) => {
      const m = o as THREE.Mesh;
      if (m.geometry) m.geometry.dispose();
    });
    this.overlayGroup.remove(g);
    return null;
  }

  private rebuildSketchPlaneGrid(sk: SketchGetStateResult | null): void {
    this.gridGroup = this.clearGroup(this.gridGroup);
    this.clearRubberBand();
    if (!sk) return;

    const g = new THREE.Group();
    const o = new THREE.Vector3(...sk.plane.origin);
    const u = new THREE.Vector3(...sk.plane.uAxis).normalize();
    const v = new THREE.Vector3(...sk.plane.vAxis).normalize();

    const halfExt = 150;
    const step = 10;
    const gridVerts: number[] = [];
    for (let d = -halfExt; d <= halfExt; d += step) {
      if (d === 0) continue;
      const pU0 = o.clone().addScaledVector(u, d).addScaledVector(v, -halfExt);
      const pU1 = o.clone().addScaledVector(u, d).addScaledVector(v, halfExt);
      const pV0 = o.clone().addScaledVector(v, d).addScaledVector(u, -halfExt);
      const pV1 = o.clone().addScaledVector(v, d).addScaledVector(u, halfExt);
      gridVerts.push(pU0.x, pU0.y, pU0.z, pU1.x, pU1.y, pU1.z);
      gridVerts.push(pV0.x, pV0.y, pV0.z, pV1.x, pV1.y, pV1.z);
    }

    const gridGeo = new THREE.BufferGeometry();
    gridGeo.setAttribute('position', new THREE.Float32BufferAttribute(gridVerts, 3));
    const gridLines = new THREE.LineSegments(
      gridGeo,
      new THREE.LineBasicMaterial({ color: 0x94a3b8, transparent: true, opacity: 0.25, depthWrite: false })
    );

    // U (+X red) & V (+Y green) principal axes + Sketch Origin (0,0) red bullseye ring
    const uAxisGeo = new THREE.BufferGeometry().setFromPoints([
      o.clone().addScaledVector(u, -halfExt),
      o.clone().addScaledVector(u, halfExt),
    ]);
    const vAxisGeo = new THREE.BufferGeometry().setFromPoints([
      o.clone().addScaledVector(v, -halfExt),
      o.clone().addScaledVector(v, halfExt),
    ]);
    const ringPts: THREE.Vector3[] = [];
    for (let k = 0; k <= 32; k++) {
      const ang = (2 * Math.PI * k) / 32;
      ringPts.push(o.clone().addScaledVector(u, Math.cos(ang) * 3.0).addScaledVector(v, Math.sin(ang) * 3.0));
    }
    const originRing = new THREE.Line(
      new THREE.BufferGeometry().setFromPoints(ringPts),
      new THREE.LineBasicMaterial({ color: 0xef4444, depthTest: false })
    );

    g.add(
      gridLines,
      new THREE.Line(uAxisGeo, new THREE.LineBasicMaterial({ color: 0xef4444, transparent: true, opacity: 0.55 })),
      new THREE.Line(vAxisGeo, new THREE.LineBasicMaterial({ color: 0x22c55e, transparent: true, opacity: 0.55 })),
      originRing
    );
    this.overlayGroup.add(g);
    this.gridGroup = g;
  }

  /**
   * Projects cursor ray onto general 3D Sketch Plane (O, u, v, n) with optional Auto-Snap (Ctrl suppresses snap).
   */
  projectPointerToSketchUv(clientX: number, clientY: number, suppressSnap = false): SketchUvHit | null {
    const sk = this.store.activeSketch.value;
    if (!sk) return null;

    const rect = this.sceneMgr.renderer.domElement.getBoundingClientRect();
    const ndcX = ((clientX - rect.left) / Math.max(1, rect.width)) * 2 - 1;
    const ndcY = -((clientY - rect.top) / Math.max(1, rect.height)) * 2 + 1;

    const raycaster = new THREE.Raycaster();
    raycaster.setFromCamera(new THREE.Vector2(ndcX, ndcY), this.sceneMgr.cameraCtrl.activeCamera);

    const o = new THREE.Vector3(...sk.plane.origin);
    const n = new THREE.Vector3(...sk.plane.normal).normalize();
    const uAx = new THREE.Vector3(...sk.plane.uAxis).normalize();
    const vAx = new THREE.Vector3(...sk.plane.vAxis).normalize();

    const denom = raycaster.ray.direction.dot(n);
    if (Math.abs(denom) <= 1e-8) return null;
    const t = o.clone().sub(raycaster.ray.origin).dot(n) / denom;
    if (!Number.isFinite(t)) return null;

    const pWorld = raycaster.ray.origin.clone().addScaledVector(raycaster.ray.direction, t);
    const rel = pWorld.clone().sub(o);
    let u = rel.dot(uAx);
    let v = rel.dot(vAx);
    let snappedPointId: number | null = null;
    let snappedToOrigin = false;

    if (!suppressSnap) {
      const snapRadiusMm = 3.5;
      if (Math.hypot(u, v) <= snapRadiusMm) {
        u = 0;
        v = 0;
        snappedToOrigin = true;
      } else {
        let bestDist = snapRadiusMm;
        for (const pt of sk.snapshot.points) {
          const d = Math.hypot(u - pt.x, v - pt.y);
          if (d <= bestDist) {
            bestDist = d;
            u = pt.x;
            v = pt.y;
            snappedPointId = pt.id;
          }
        }
      }
    }

    const snappedWorld = o.clone().addScaledVector(uAx, u).addScaledVector(vAx, v);
    return {
      u,
      v,
      snappedPointId,
      snappedToOrigin,
      worldPos: [snappedWorld.x, snappedWorld.y, snappedWorld.z],
    };
  }

  uvToWorld(u: number, v: number): Vec3Tuple {
    const sk = this.store.activeSketch.value;
    if (!sk) return [u, v, 0];
    const o = new THREE.Vector3(...sk.plane.origin);
    const uAx = new THREE.Vector3(...sk.plane.uAxis).normalize();
    const vAx = new THREE.Vector3(...sk.plane.vAxis).normalize();
    const w = o.addScaledVector(uAx, u).addScaledVector(vAx, v);
    return [w.x, w.y, w.z];
  }

  setRubberBandPoints2D(uvPoints: readonly (readonly [number, number])[]): void {
    this.clearRubberBand();
    if (uvPoints.length < 2) return;
    const pts3d = uvPoints.map(([u, v]) => new THREE.Vector3(...this.uvToWorld(u, v)));
    const geo = new THREE.BufferGeometry().setFromPoints(pts3d);
    this.rubberBandLine = new THREE.Line(
      geo,
      new THREE.LineBasicMaterial({ color: 0x38bdf8, depthTest: false })
    );
    this.overlayGroup.add(this.rubberBandLine);
    this.sceneMgr.requestRender();
  }

  clearRubberBand(): void {
    if (this.rubberBandLine) {
      this.overlayGroup.remove(this.rubberBandLine);
      this.rubberBandLine.geometry.dispose();
      this.rubberBandLine = null;
      this.sceneMgr.requestRender();
    }
  }
}
