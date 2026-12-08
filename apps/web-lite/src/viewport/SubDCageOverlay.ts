// apps/web-lite/src/viewport/SubDCageOverlay.ts
// WebGL2 Sub-D Control Cage Overlay: Quad Wireframe, Creases (#A855F7), Pins (#F59E0B), EV Stars (valence != 4),
// Box-Mode Shaded Cage, Edge Loop Tracer, Zero-Alloc 60 FPS Vertex Drag Buffer & Tier 2/3/4 Cage Picking (<= 450 lines).

import * as THREE from 'three';
import type { SurfaceCagePayload } from '../protocol/DomainExtensionTypes';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import {
  analyzeCageTopology,
  areCageSelectionsEqual,
  makeCageEdgeKey,
  pickSubDCageElement,
  traceQuadEdgeLoop,
  type CageEdgeRecord,
  type CageTopologyAnalysis,
} from './SubDCageTopology';

export { analyzeCageTopology, makeCageEdgeKey, traceQuadEdgeLoop, type CageEdgeRecord, type CageTopologyAnalysis };

export interface SubDCageHoverState {
  readonly kind: 'Vertex' | 'Edge' | 'Face';
  readonly index: number;
  readonly edgePair?: readonly [number, number];
}

export class SubDCageOverlay {
  readonly group = new THREE.Group();

  private cage: SurfaceCagePayload | null = null;
  private analysis: CageTopologyAnalysis | null = null;
  private workingPos = new Float32Array(0);
  private sharedPosAttr: THREE.BufferAttribute | null = null;
  private vertexColorAttr: THREE.BufferAttribute | null = null;

  private wireLines: THREE.LineSegments | null = null;
  private creaseLines: THREE.LineSegments | null = null;
  private selEdgeLines: THREE.LineSegments | null = null;
  private hovEdgeLines: THREE.LineSegments | null = null;
  private vertexPoints: THREE.Points | null = null;
  private pinPoints: THREE.Points | null = null;
  private evPoints: THREE.Points | null = null;
  private boxFaceMesh: THREE.Mesh | null = null;
  private selFaceMesh: THREE.Mesh | null = null;
  private hovFaceMesh: THREE.Mesh | null = null;

  private darkSky = false;
  private hasTransientOffset = false;
  private lastSelection: SubDCageSelectionState = { mode: 'Vertex', vertices: [], edges: [], faces: [] };
  private lastHover: SubDCageHoverState | null = null;

  private readonly wireMat = new THREE.LineBasicMaterial({ color: 0x0284c7, transparent: true, opacity: 0.85 });
  private readonly creaseMat = new THREE.LineBasicMaterial({ color: 0xa855f7, depthTest: false });
  private readonly selEdgeMat = new THREE.LineBasicMaterial({ color: 0x0095ff, depthTest: false });
  private readonly hovEdgeMat = new THREE.LineBasicMaterial({ color: 0xff8c00, depthTest: false });
  private readonly vertexPtsMat = new THREE.PointsMaterial({ size: 8.5, sizeAttenuation: false, vertexColors: true, depthTest: false });
  private readonly pinPtsMat = new THREE.PointsMaterial({ color: 0xf59e0b, size: 12.0, sizeAttenuation: false, depthTest: false });
  private readonly evPtsMat = new THREE.PointsMaterial({ color: 0xec4899, size: 13.0, sizeAttenuation: false, depthTest: false });
  private readonly boxFaceMat = new THREE.MeshStandardMaterial({
    color: 0x38bdf8, roughness: 0.55, metalness: 0.12, transparent: true, opacity: 0.72,
    side: THREE.DoubleSide, flatShading: true, polygonOffset: true, polygonOffsetFactor: 1.5, polygonOffsetUnits: 1.5,
  });
  private readonly selFaceMat = new THREE.MeshBasicMaterial({ color: 0x0095ff, transparent: true, opacity: 0.36, depthWrite: false, side: THREE.DoubleSide });
  private readonly hovFaceMat = new THREE.MeshBasicMaterial({ color: 0xff8c00, transparent: true, opacity: 0.28, depthWrite: false, side: THREE.DoubleSide });

  constructor(
    scene: THREE.Scene,
    private readonly requestRender: () => void
  ) {
    this.group.visible = false;
    this.group.renderOrder = 13;
    scene.add(this.group);
  }

  get currentCage(): SurfaceCagePayload | null { return this.cage; }
  get currentTopology(): CageTopologyAnalysis | null { return this.analysis; }

  setThemeColors(darkSky: boolean): void {
    this.darkSky = darkSky;
    this.wireMat.color.setHex(darkSky ? 0x38bdf8 : 0x0284c7);
    this.boxFaceMat.color.setHex(darkSky ? 0x38bdf8 : 0x0ea5e9);
    this.refreshVertexColors();
    this.requestRender();
  }

  private clearGeometries(): void {
    const children = [...this.group.children];
    // Dispose non-owning geometries first (detaching shared 'position' attr), then dispose the single owner (wireLines)
    // with 'position' intact so Three.js WebGLAttributes calls gl.deleteBuffer(sharedPosAttr) exactly once!
    const disposeChild = (child: THREE.Object3D) => {
      const obj = child as THREE.Mesh & { geometry?: THREE.BufferGeometry };
      if (obj.geometry) {
        if (obj.userData.sharedCagePos) obj.geometry.deleteAttribute('position');
        obj.geometry.dispose();
      }
      this.group.remove(child);
    };
    for (const c of children) if (c.userData.sharedCagePos) disposeChild(c);
    for (const c of children) if (!c.userData.sharedCagePos) disposeChild(c);
    this.wireLines = null; this.creaseLines = null; this.selEdgeLines = null; this.hovEdgeLines = null;
    this.vertexPoints = null; this.pinPoints = null; this.evPoints = null;
    this.boxFaceMesh = null; this.selFaceMesh = null; this.hovFaceMesh = null;
    this.sharedPosAttr = null; this.vertexColorAttr = null;
    this.hasTransientOffset = false;
  }

  setCage(cage: SurfaceCagePayload | null): void {
    this.clearGeometries();
    this.cage = cage;
    if (!cage || cage.vertices.length === 0) {
      this.analysis = null;
      this.workingPos = new Float32Array(0);
      this.requestRender();
      return;
    }

    const analysis = analyzeCageTopology(cage);
    this.analysis = analysis;
    const nV = cage.vertices.length;
    this.workingPos = new Float32Array(nV * 3);
    for (let i = 0; i < nV; i++) {
      const v = cage.vertices[i]!;
      this.workingPos[i * 3] = v[0];
      this.workingPos[i * 3 + 1] = v[1];
      this.workingPos[i * 3 + 2] = v[2];
    }
    const posAttr = new THREE.BufferAttribute(this.workingPos, 3);
    this.sharedPosAttr = posAttr;

    const wireIdx: number[] = [];
    const creaseIdx: number[] = [];
    for (const e of analysis.edges) {
      if (e.sharpness > 1e-6) creaseIdx.push(e.v0, e.v1);
      else wireIdx.push(e.v0, e.v1);
    }
    const makeIndexedLines = (
      indices: number[] | Uint32Array, mat: THREE.LineBasicMaterial, order: number, isShared: boolean, initialCount?: number
    ): THREE.LineSegments => {
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', posAttr);
      g.setIndex(indices instanceof Uint32Array ? new THREE.BufferAttribute(indices, 1) : indices);
      if (initialCount !== undefined) g.setDrawRange(0, initialCount);
      const l = new THREE.LineSegments(g, mat);
      l.frustumCulled = false;
      l.renderOrder = order;
      l.userData.sharedCagePos = isShared;
      this.group.add(l);
      return l;
    };
    this.wireLines = makeIndexedLines(wireIdx, this.wireMat, 13, false); // Single VBO owner!
    this.creaseLines = makeIndexedLines(creaseIdx, this.creaseMat, 14, true);
    this.selEdgeLines = makeIndexedLines(new Uint32Array(Math.max(2, analysis.edges.length * 2)), this.selEdgeMat, 15, true, 0);
    this.hovEdgeLines = makeIndexedLines(new Uint32Array(2), this.hovEdgeMat, 15, true, 0);

    const triIdx: number[] = [];
    let maxFaceTris = 2;
    for (const f of cage.faces) {
      if (f.length >= 3) maxFaceTris = Math.max(maxFaceTris, f.length - 2);
      for (let i = 1; i + 1 < f.length; i++) triIdx.push(f[0]!, f[i]!, f[i + 1]!);
    }
    const boxGeo = new THREE.BufferGeometry();
    boxGeo.setAttribute('position', posAttr);
    boxGeo.setIndex(triIdx);
    boxGeo.computeVertexNormals();
    this.boxFaceMesh = new THREE.Mesh(boxGeo, this.boxFaceMat);
    this.boxFaceMesh.visible = false;
    this.boxFaceMesh.frustumCulled = false;
    this.boxFaceMesh.renderOrder = 11;
    this.boxFaceMesh.userData.sharedCagePos = true;
    this.group.add(this.boxFaceMesh);

    const makeFaceHighlight = (cap: number, mat: THREE.MeshBasicMaterial, order: number): THREE.Mesh => {
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', posAttr);
      g.setIndex(new THREE.BufferAttribute(new Uint32Array(Math.max(3, cap)), 1));
      g.setDrawRange(0, 0);
      const m = new THREE.Mesh(g, mat);
      m.frustumCulled = false;
      m.renderOrder = order;
      m.userData.sharedCagePos = true;
      this.group.add(m);
      return m;
    };
    this.selFaceMesh = makeFaceHighlight(triIdx.length, this.selFaceMat, 12);
    this.hovFaceMesh = makeFaceHighlight(maxFaceTris * 3, this.hovFaceMat, 12);

    const vGeo = new THREE.BufferGeometry();
    vGeo.setAttribute('position', posAttr);
    this.vertexColorAttr = new THREE.BufferAttribute(new Float32Array(nV * 3), 3);
    vGeo.setAttribute('color', this.vertexColorAttr);
    this.vertexPoints = new THREE.Points(vGeo, this.vertexPtsMat);
    this.vertexPoints.frustumCulled = false;
    this.vertexPoints.renderOrder = 16;
    this.vertexPoints.userData.sharedCagePos = true;
    this.group.add(this.vertexPoints);

    const makeSubsetPoints = (indices: readonly number[], mat: THREE.PointsMaterial, order: number): THREE.Points => {
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.BufferAttribute(new Float32Array(Math.max(1, indices.length) * 3), 3));
      g.setDrawRange(0, indices.length);
      const pts = new THREE.Points(g, mat);
      pts.frustumCulled = false;
      pts.renderOrder = order;
      pts.userData.subsetIndices = indices;
      this.group.add(pts);
      return pts;
    };
    this.pinPoints = makeSubsetPoints(cage.pinnedVertices, this.pinPtsMat, 17);
    this.evPoints = makeSubsetPoints(analysis.extraordinaryVertices, this.evPtsMat, 17);
    this.syncSubsetPointBuffers();
    this.refreshVertexColors();
    this.refreshSelectionAndHoverBuffers();
    this.requestRender();
  }

  setDisplayOptions(opts: { visible: boolean; showBoxModeFaces: boolean; showVertices: boolean; showEvStars: boolean }): void {
    this.group.visible = opts.visible && this.cage !== null;
    if (this.boxFaceMesh) this.boxFaceMesh.visible = opts.showBoxModeFaces;
    if (this.vertexPoints) this.vertexPoints.visible = opts.showVertices;
    if (this.pinPoints) this.pinPoints.visible = opts.showVertices || opts.showEvStars;
    if (this.evPoints) this.evPoints.visible = opts.showEvStars;
    this.requestRender();
  }

  setSelectionAndHover(selection: SubDCageSelectionState, hover: SubDCageHoverState | null): void {
    const sameHover =
      this.lastHover === hover ||
      (this.lastHover !== null && hover !== null &&
        this.lastHover.kind === hover.kind && this.lastHover.index === hover.index &&
        this.lastHover.edgePair?.[0] === hover.edgePair?.[0] && this.lastHover.edgePair?.[1] === hover.edgePair?.[1]);
    if (sameHover && areCageSelectionsEqual(this.lastSelection, selection)) return;
    this.lastSelection = selection;
    this.lastHover = hover;
    this.refreshVertexColors();
    this.refreshSelectionAndHoverBuffers();
    this.requestRender();
  }

  applyTransientVertexOffset(vertexIndices: readonly number[], deltaMm: Vec3Tuple): void {
    if (!this.cage || !this.sharedPosAttr) return;
    const base = this.cage.vertices;
    for (let i = 0; i < base.length; i++) {
      const v = base[i]!;
      this.workingPos[i * 3] = v[0];
      this.workingPos[i * 3 + 1] = v[1];
      this.workingPos[i * 3 + 2] = v[2];
    }
    const nonZero = vertexIndices.length > 0 && Math.hypot(deltaMm[0], deltaMm[1], deltaMm[2]) > 1e-9;
    this.hasTransientOffset = nonZero;
    for (const vi of vertexIndices) {
      const v = base[vi];
      if (!v) continue;
      this.workingPos[vi * 3] = v[0] + deltaMm[0];
      this.workingPos[vi * 3 + 1] = v[1] + deltaMm[1];
      this.workingPos[vi * 3 + 2] = v[2] + deltaMm[2];
    }
    this.sharedPosAttr.needsUpdate = true;
    this.syncSubsetPointBuffers();
    if (this.boxFaceMesh?.visible) this.boxFaceMesh.geometry.computeVertexNormals();
    this.requestRender();
  }

  resetTransientOffsets(): void {
    this.applyTransientVertexOffset([], [0, 0, 0]);
  }

  resetTransientOffsetsIfDirty(): void {
    if (this.hasTransientOffset) this.resetTransientOffsets();
  }

  getWorkingVertex(vi: number): Vec3Tuple | null {
    if (vi < 0 || vi * 3 + 2 >= this.workingPos.length) return null;
    return [this.workingPos[vi * 3]!, this.workingPos[vi * 3 + 1]!, this.workingPos[vi * 3 + 2]!];
  }

  getSelectionCentroid(sel: SubDCageSelectionState): Vec3Tuple | null {
    if (!this.cage) return null;
    const indices = new Set<number>();
    for (const vi of sel.vertices) indices.add(vi);
    for (const [a, b] of sel.edges) { indices.add(a); indices.add(b); }
    for (const fi of sel.faces) {
      for (const vi of this.cage.faces[fi] ?? []) indices.add(vi);
    }
    if (indices.size === 0) return null;
    let sx = 0, sy = 0, sz = 0, cnt = 0;
    for (const vi of indices) {
      const p = this.getWorkingVertex(vi);
      if (!p) continue;
      sx += p[0]; sy += p[1]; sz += p[2]; cnt++;
    }
    return cnt > 0 ? [sx / cnt, sy / cnt, sz / cnt] : null;
  }

  pickCageElement(
    ray: THREE.Ray,
    pv: ArrayLike<number>,
    vpW: number,
    vpH: number,
    screenX: number,
    screenY: number,
    filterMode: 'Vertex' | 'Edge' | 'Face' | 'Any'
  ): PickedSceneEntity | null {
    if (!this.cage || !this.analysis || !this.group.visible) return null;
    return pickSubDCageElement(this.cage, this.analysis, this.workingPos, ray, pv, vpW, vpH, screenX, screenY, filterMode);
  }

  private syncSubsetPointBuffers(): void {
    const syncPts = (pts: THREE.Points | null) => {
      if (!pts) return;
      const indices = (pts.userData.subsetIndices as readonly number[] | undefined) ?? [];
      const attr = pts.geometry.getAttribute('position') as THREE.BufferAttribute;
      const arr = attr.array as Float32Array;
      for (let i = 0; i < indices.length; i++) {
        const vi = indices[i]!;
        arr[i * 3] = this.workingPos[vi * 3] ?? 0;
        arr[i * 3 + 1] = this.workingPos[vi * 3 + 1] ?? 0;
        arr[i * 3 + 2] = this.workingPos[vi * 3 + 2] ?? 0;
      }
      attr.needsUpdate = true;
    };
    syncPts(this.pinPoints);
    syncPts(this.evPoints);
  }

  private refreshVertexColors(): void {
    if (!this.cage || !this.analysis || !this.vertexColorAttr) return;
    const arr = this.vertexColorAttr.array as Float32Array;
    const selVerts = new Set(this.lastSelection.vertices);
    const pinSet = new Set(this.cage.pinnedVertices);
    const evSet = new Set(this.analysis.extraordinaryVertices);
    const hovV = this.lastHover?.kind === 'Vertex' ? this.lastHover.index : -1;
    const defRgb = this.darkSky ? [0.22, 0.74, 0.97] : [0.01, 0.52, 0.78];

    for (let i = 0; i < this.cage.vertices.length; i++) {
      let r = defRgb[0]!, g = defRgb[1]!, b = defRgb[2]!;
      if (i === hovV) { r = 1.0; g = 0.55; b = 0.0; }
      else if (selVerts.has(i)) { r = 0.0; g = 0.58; b = 1.0; }
      else if (pinSet.has(i)) { r = 0.96; g = 0.62; b = 0.04; }
      else if (evSet.has(i)) { r = 0.93; g = 0.28; b = 0.6; }
      arr[i * 3] = r; arr[i * 3 + 1] = g; arr[i * 3 + 2] = b;
    }
    this.vertexColorAttr.needsUpdate = true;
  }

  private writeReusableIndex(geo: THREE.BufferGeometry, values: readonly number[]): void {
    const idxAttr = geo.getIndex();
    if (!idxAttr) return;
    const arr = idxAttr.array as Uint32Array;
    const count = Math.min(values.length, arr.length);
    for (let i = 0; i < count; i++) arr[i] = values[i]!;
    idxAttr.needsUpdate = true;
    geo.setDrawRange(0, count);
  }

  private refreshSelectionAndHoverBuffers(): void {
    if (!this.cage) return;
    const nV = this.cage.vertices.length;
    if (this.selEdgeLines) {
      const idx: number[] = [];
      for (const [a, b] of this.lastSelection.edges) {
        if (a >= 0 && a < nV && b >= 0 && b < nV) idx.push(a, b);
      }
      this.writeReusableIndex(this.selEdgeLines.geometry, idx);
    }
    if (this.hovEdgeLines) {
      const ep = this.lastHover?.kind === 'Edge' ? this.lastHover.edgePair : undefined;
      const valid = ep && ep[0] >= 0 && ep[0] < nV && ep[1] >= 0 && ep[1] < nV;
      this.writeReusableIndex(this.hovEdgeLines.geometry, valid ? [ep[0], ep[1]] : []);
    }
    const buildFaceTris = (faceIndices: readonly number[]): number[] => {
      const tris: number[] = [];
      for (const fi of faceIndices) {
        const f = this.cage?.faces[fi];
        if (!f || f.length < 3) continue;
        for (let i = 1; i + 1 < f.length; i++) {
          const i0 = f[0]!, i1 = f[i]!, i2 = f[i + 1]!;
          if (i0 >= 0 && i0 < nV && i1 >= 0 && i1 < nV && i2 >= 0 && i2 < nV) tris.push(i0, i1, i2);
        }
      }
      return tris;
    };
    if (this.selFaceMesh) this.writeReusableIndex(this.selFaceMesh.geometry, buildFaceTris(this.lastSelection.faces));
    if (this.hovFaceMesh) {
      this.writeReusableIndex(
        this.hovFaceMesh.geometry,
        this.lastHover?.kind === 'Face' ? buildFaceTris([this.lastHover.index]) : []
      );
    }
  }

  dispose(): void {
    this.clearGeometries();
    for (const m of [
      this.wireMat, this.creaseMat, this.selEdgeMat, this.hovEdgeMat,
      this.vertexPtsMat, this.pinPtsMat, this.evPtsMat,
      this.boxFaceMat, this.selFaceMat, this.hovFaceMat,
    ]) {
      m.dispose();
    }
  }
}
