// apps/web-lite/src/viewport/SubDCageTopology.ts
// Pure Sub-D Cage Topology Analyzer (Valence / EV Stars / Creases / Quad Edge Loops),
// Ray-Plane Triad Drag Math, LOD Soft Budget Warnings & MoveVertices/LOD Transaction Builders (<= 450 lines).

import * as THREE from 'three';
import type { SurfaceCagePayload, SurfaceLodFeatureInfo } from '../protocol/DomainExtensionTypes';
import type { CadTransactionJson, Vec3Tuple } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import { distToSegment2D, projectWorldToScreen } from './SelectionMathHelpers';

export interface CageEdgeRecord {
  readonly v0: number;
  readonly v1: number;
  readonly faces: readonly number[];
  readonly sharpness: number;
}

export interface CageTopologyAnalysis {
  readonly edges: readonly CageEdgeRecord[];
  readonly valences: readonly number[];
  readonly isBoundaryVertex: readonly boolean[];
  readonly extraordinaryVertices: readonly number[];
  readonly quadCount: number;
  readonly creaseCount: number;
}

export type TriadHandleKind = 'axis-x' | 'axis-y' | 'axis-z' | 'plane-xy' | 'plane-yz' | 'plane-xz';

export interface TriadDragPlaneSpec {
  readonly handle: TriadHandleKind;
  readonly origin: THREE.Vector3;
  readonly plane: THREE.Plane;
  readonly axisDir: THREE.Vector3 | null;
}

export interface LodSoftWarningInfo {
  readonly level: 'none' | 'warn500' | 'warn2000';
  readonly text: string;
}

function r4(v: number): number {
  return Number.isFinite(v) ? Math.round(v * 1e4) / 1e4 : 0;
}

export function makeCageEdgeKey(a: number, b: number): string {
  return a < b ? `${a}:${b}` : `${b}:${a}`;
}

export function analyzeCageTopology(cage: SurfaceCagePayload): CageTopologyAnalysis {
  const nV = cage.vertices.length;
  const creaseMap = new Map<string, number>();
  for (const ec of cage.edgeCreases) {
    if (ec[2] > 1e-6) creaseMap.set(makeCageEdgeKey(ec[0], ec[1]), ec[2]);
  }
  const edgeMap = new Map<string, { v0: number; v1: number; faces: number[] }>();
  let quadCount = 0;

  for (let fi = 0; fi < cage.faces.length; fi++) {
    const face = cage.faces[fi]!;
    if (face.length === 4) quadCount++;
    const fn = face.length;
    for (let i = 0; i < fn; i++) {
      const a = face[i]!;
      const b = face[(i + 1) % fn]!;
      if (a < 0 || b < 0 || a >= nV || b >= nV || a === b) continue;
      const key = makeCageEdgeKey(a, b);
      let rec = edgeMap.get(key);
      if (!rec) {
        rec = { v0: Math.min(a, b), v1: Math.max(a, b), faces: [] };
        edgeMap.set(key, rec);
      }
      rec.faces.push(fi);
    }
  }

  const valences = new Array<number>(nV).fill(0);
  const isBoundaryVertex = new Array<boolean>(nV).fill(false);
  const edges: CageEdgeRecord[] = [];
  let creaseCount = 0;

  for (const [key, rec] of edgeMap) {
    valences[rec.v0] = (valences[rec.v0] ?? 0) + 1;
    valences[rec.v1] = (valences[rec.v1] ?? 0) + 1;
    if (rec.faces.length === 1) {
      isBoundaryVertex[rec.v0] = true;
      isBoundaryVertex[rec.v1] = true;
    }
    const sharpness = creaseMap.get(key) ?? 0;
    if (sharpness > 1e-6) creaseCount++;
    edges.push({ v0: rec.v0, v1: rec.v1, faces: rec.faces, sharpness });
  }

  const extraordinaryVertices: number[] = [];
  for (let vi = 0; vi < nV; vi++) {
    if (!isBoundaryVertex[vi] && valences[vi]! > 0 && valences[vi]! !== 4) {
      extraordinaryVertices.push(vi);
    }
  }
  return { edges, valences, isBoundaryVertex, extraordinaryVertices, quadCount, creaseCount };
}

export function traceQuadEdgeLoop(
  analysis: CageTopologyAnalysis,
  faces: readonly (readonly number[])[],
  startEdge: readonly [number, number]
): readonly (readonly [number, number])[] {
  const byKey = new Map<string, CageEdgeRecord>();
  const vertEdges = new Map<number, CageEdgeRecord[]>();
  for (const e of analysis.edges) {
    byKey.set(makeCageEdgeKey(e.v0, e.v1), e);
    if (!vertEdges.has(e.v0)) vertEdges.set(e.v0, []);
    if (!vertEdges.has(e.v1)) vertEdges.set(e.v1, []);
    vertEdges.get(e.v0)!.push(e);
    vertEdges.get(e.v1)!.push(e);
  }
  const startRec = byKey.get(makeCageEdgeKey(startEdge[0], startEdge[1]));
  if (!startRec) return [];

  const visited = new Set<string>([makeCageEdgeKey(startRec.v0, startRec.v1)]);
  const result: [number, number][] = [[startRec.v0, startRec.v1]];

  const march = (fromV: number, toV: number) => {
    let curFrom = fromV;
    let curTo = toV;
    for (let guard = 0; guard < analysis.edges.length; guard++) {
      const curRec = byKey.get(makeCageEdgeKey(curFrom, curTo));
      if (!curRec) break;
      const inc = vertEdges.get(curTo) ?? [];
      let nextRec: CageEdgeRecord | null = null;
      const curKey = makeCageEdgeKey(curRec.v0, curRec.v1);

      if (curRec.faces.length === 1 && analysis.isBoundaryVertex[curTo]) {
        const bdy = inc.filter((e) => e.faces.length === 1 && makeCageEdgeKey(e.v0, e.v1) !== curKey);
        if (bdy.length === 1) nextRec = bdy[0]!;
      } else if (!analysis.isBoundaryVertex[curTo] && analysis.valences[curTo] === 4) {
        if (curRec.faces.every((fi) => (faces[fi]?.length ?? 0) === 4)) {
          const shared = new Set(curRec.faces);
          const opp = inc.filter(
            (e) => makeCageEdgeKey(e.v0, e.v1) !== curKey && e.faces.every((fi) => !shared.has(fi))
          );
          if (opp.length === 1) nextRec = opp[0]!;
        }
      }
      if (!nextRec) break;
      const nk = makeCageEdgeKey(nextRec.v0, nextRec.v1);
      if (visited.has(nk)) break;
      visited.add(nk);
      result.push([nextRec.v0, nextRec.v1]);
      curFrom = curTo;
      curTo = nextRec.v0 === curTo ? nextRec.v1 : nextRec.v0;
    }
  };

  march(startRec.v0, startRec.v1);
  march(startRec.v1, startRec.v0);
  return result;
}

export const TRIAD_MIN_RAY_PLANE_COS = 0.05;
export const TRIAD_MAX_DRAG_DELTA_MM = 5000.0;

export function buildTriadDragPlane(
  handle: TriadHandleKind,
  origin: Vec3Tuple,
  viewRayDir: Vec3Tuple
): TriadDragPlaneSpec {
  const originVec = new THREE.Vector3(origin[0], origin[1], origin[2]);
  if (handle === 'plane-xy') {
    return { handle, origin: originVec, plane: new THREE.Plane().setFromNormalAndCoplanarPoint(new THREE.Vector3(0, 0, 1), originVec), axisDir: null };
  }
  if (handle === 'plane-yz') {
    return { handle, origin: originVec, plane: new THREE.Plane().setFromNormalAndCoplanarPoint(new THREE.Vector3(1, 0, 0), originVec), axisDir: null };
  }
  if (handle === 'plane-xz') {
    return { handle, origin: originVec, plane: new THREE.Plane().setFromNormalAndCoplanarPoint(new THREE.Vector3(0, 1, 0), originVec), axisDir: null };
  }
  const axisDir =
    handle === 'axis-x' ? new THREE.Vector3(1, 0, 0) : handle === 'axis-y' ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(0, 0, 1);
  const viewVec = new THREE.Vector3(viewRayDir[0], viewRayDir[1], viewRayDir[2]);
  let planeN = viewVec.clone().cross(axisDir).cross(axisDir);
  if (planeN.lengthSq() <= 1e-2) {
    const fallback = Math.abs(axisDir.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0);
    planeN = fallback.cross(axisDir).normalize();
  } else {
    planeN.normalize();
  }
  return { handle, origin: originVec, plane: new THREE.Plane().setFromNormalAndCoplanarPoint(planeN, originVec), axisDir };
}

export function computeTriadDragDeltaMm(
  spec: TriadDragPlaneSpec,
  startWorld: THREE.Vector3,
  currentRay: THREE.Ray
): Vec3Tuple | null {
  // Refuse grazing-angle ray-plane intersections (near-parallel views) to prevent runaway +/-10,000 mm spikes!
  if (Math.abs(currentRay.direction.dot(spec.plane.normal)) < TRIAD_MIN_RAY_PLANE_COS) return null;
  const hit = new THREE.Vector3();
  if (!currentRay.intersectPlane(spec.plane, hit)) return null;
  const raw = hit.sub(startWorld);
  if (!Number.isFinite(raw.x) || !Number.isFinite(raw.y) || !Number.isFinite(raw.z)) return null;
  const clampMm = (v: number) => Math.max(-TRIAD_MAX_DRAG_DELTA_MM, Math.min(TRIAD_MAX_DRAG_DELTA_MM, v));
  if (spec.axisDir) {
    const d = clampMm(raw.dot(spec.axisDir));
    return [spec.axisDir.x * d, spec.axisDir.y * d, spec.axisDir.z * d];
  }
  if (spec.handle === 'plane-xy') return [clampMm(raw.x), clampMm(raw.y), 0];
  if (spec.handle === 'plane-yz') return [0, clampMm(raw.y), clampMm(raw.z)];
  return [clampMm(raw.x), 0, clampMm(raw.z)];
}

export function resolveSelectedCageVertexIndices(
  sel: SubDCageSelectionState,
  cage: SurfaceCagePayload | null
): number[] {
  const out = new Set<number>();
  for (const vi of sel.vertices) out.add(vi);
  for (const [a, b] of sel.edges) { out.add(a); out.add(b); }
  if (cage) {
    for (const fi of sel.faces) {
      for (const vi of cage.faces[fi] ?? []) out.add(vi);
    }
  }
  return [...out].sort((a, b) => a - b);
}

export function buildSubDMoveVerticesTransaction(opts: {
  readonly featureId: number | null;
  readonly vertexIndices: readonly number[];
  readonly deltaMm: Vec3Tuple;
  readonly activeEditLevel: number;
}): CadTransactionJson {
  const uniqueVerts = [...new Set(opts.vertexIndices)].sort((a, b) => a - b);
  const dx = r4(opts.deltaMm[0]);
  const dy = r4(opts.deltaMm[1]);
  const dz = r4(opts.deltaMm[2]);
  const deltas = uniqueVerts.map((vi) => [vi, dx, dy, dz]);
  const params: Record<string, unknown> = {
    action: { kind: 'String', val: 'MoveVertices' },
    vertexDeltasJson: { kind: 'String', val: JSON.stringify(deltas) },
    useActiveLod: { kind: 'Boolean', val: opts.activeEditLevel > 0 },
  };
  if (opts.featureId !== null && opts.featureId > 0) {
    params.featureId = { kind: 'Integer', val: opts.featureId };
  }
  return {
    schemaVersion: 1,
    actor: 'Instant3D',
    dragCoalesced: true,
    intentSummary: `Sub-D Move ${uniqueVerts.length}v (Δ${dx}, ${dy}, ${dz} mm)`,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId: 'surface.subd_cage_edit', name: 'SubDMoveVertices', params }],
  };
}

export function buildSubDLodTransaction(featureId: number, level: 0 | 1 | 2): CadTransactionJson {
  return {
    schemaVersion: 1,
    actor: 'UserCard',
    intentSummary: `Sub-D Multi-Res LOD L${level}`,
    ops: [{
      op: 'WorkspaceDomainOp',
      domainTypeId: 'surface.subd_multires_lod',
      name: `SubDLodL${level}`,
      params: {
        featureId: { kind: 'Integer', val: featureId },
        action: { kind: 'String', val: 'SetLevel' },
        level: { kind: 'Integer', val: level },
      },
    }],
  };
}

export function applySubDCageClickSelection(
  prev: SubDCageSelectionState,
  pick: PickedSceneEntity | null,
  shiftKey: boolean
): SubDCageSelectionState | null {
  if (!pick) return shiftKey ? prev : { mode: prev.mode, vertices: [], edges: [], faces: [] };
  if (pick.category === 'SubDCageVertex' && typeof pick.subId === 'number') {
    const next = shiftKey
      ? prev.vertices.includes(pick.subId) ? prev.vertices.filter((v) => v !== pick.subId) : [...prev.vertices, pick.subId]
      : [pick.subId];
    return { mode: 'Vertex', vertices: next, edges: [], faces: [] };
  }
  if (pick.category === 'SubDCageEdge' && pick.edgePair) {
    const k = makeCageEdgeKey(pick.edgePair[0], pick.edgePair[1]);
    const exists = prev.edges.some((e) => makeCageEdgeKey(e[0], e[1]) === k);
    const next = shiftKey
      ? exists ? prev.edges.filter((e) => makeCageEdgeKey(e[0], e[1]) !== k) : [...prev.edges, pick.edgePair]
      : [pick.edgePair];
    return { mode: 'Edge', vertices: [], edges: next, faces: [] };
  }
  if (pick.category === 'SubDCageFace' && typeof pick.subId === 'number') {
    const next = shiftKey
      ? prev.faces.includes(pick.subId) ? prev.faces.filter((f) => f !== pick.subId) : [...prev.faces, pick.subId]
      : [pick.subId];
    return { mode: 'Face', vertices: [], edges: [], faces: next };
  }
  return shiftKey ? prev : { mode: prev.mode, vertices: [], edges: [], faces: [] };
}

export function computeLodSoftWarning(
  info: SurfaceLodFeatureInfo | null,
  activeCageQuads = 0
): LodSoftWarningInfo {
  if (info) {
    if (info.webLiteSoftBudgetExceeded || (info.activeEditLevel >= 2 && info.predictedL2Quads > 2000)) {
      return { level: 'warn2000', text: `⚠ L2 ${info.predictedL2Quads.toLocaleString()}q (>2,000q)` };
    }
    const curQuads =
      info.activeEditLevel === 2
        ? info.predictedL2Quads
        : info.activeEditLevel === 1
          ? info.predictedL1Quads
          : Math.max(info.baseQuadCount, activeCageQuads);
    if (curQuads > 500) {
      return { level: 'warn500', text: `⚠ ${curQuads.toLocaleString()}q (>500q)` };
    }
    return { level: 'none', text: '' };
  }
  if (activeCageQuads > 2000) return { level: 'warn2000', text: `⚠ ${activeCageQuads.toLocaleString()}q (>2,000q)` };
  if (activeCageQuads > 500) return { level: 'warn500', text: `⚠ ${activeCageQuads.toLocaleString()}q (>500q)` };
  return { level: 'none', text: '' };
}

export function pruneSubDCageSelection(
  prev: SubDCageSelectionState,
  cage: SurfaceCagePayload | null,
  analysis: CageTopologyAnalysis | null,
  forceClear = false
): SubDCageSelectionState {
  if (forceClear || !cage) {
    return { mode: prev.mode, vertices: [], edges: [], faces: [] };
  }
  const nV = cage.vertices.length;
  const nF = cage.faces.length;
  const validEdges = analysis ? new Set(analysis.edges.map((e) => makeCageEdgeKey(e.v0, e.v1))) : null;
  const vertices = prev.vertices.filter((v) => v >= 0 && v < nV);
  const edges = prev.edges.filter(
    ([a, b]) => a >= 0 && a < nV && b >= 0 && b < nV && (!validEdges || validEdges.has(makeCageEdgeKey(a, b)))
  );
  const faces = prev.faces.filter((f) => f >= 0 && f < nF);
  return { mode: prev.mode, vertices, edges, faces };
}

export function areCageSelectionsEqual(a: SubDCageSelectionState, b: SubDCageSelectionState): boolean {
  if (a.mode !== b.mode || a.vertices.length !== b.vertices.length || a.edges.length !== b.edges.length || a.faces.length !== b.faces.length) {
    return false;
  }
  for (let i = 0; i < a.vertices.length; i++) if (a.vertices[i] !== b.vertices[i]) return false;
  for (let i = 0; i < a.edges.length; i++) {
    if (a.edges[i]![0] !== b.edges[i]![0] || a.edges[i]![1] !== b.edges[i]![1]) return false;
  }
  for (let i = 0; i < a.faces.length; i++) if (a.faces[i] !== b.faces[i]) return false;
  return true;
}

const CAGE_VERTEX_SNAP_PX = 10.0;
const CAGE_EDGE_SNAP_PX = 8.0;

export function pickSubDCageElement(
  cage: SurfaceCagePayload,
  analysis: CageTopologyAnalysis,
  workingPos: Float32Array,
  ray: THREE.Ray,
  pv: ArrayLike<number>,
  vpW: number,
  vpH: number,
  screenX: number,
  screenY: number,
  filterMode: 'Vertex' | 'Edge' | 'Face' | 'Any'
): PickedSceneEntity | null {
  const fid = cage.featureId;
  if (filterMode === 'Vertex' || filterMode === 'Any') {
    let bestV: PickedSceneEntity | null = null;
    for (let i = 0; i < cage.vertices.length; i++) {
      const x = workingPos[i * 3]!, y = workingPos[i * 3 + 1]!, z = workingPos[i * 3 + 2]!;
      const pr = projectWorldToScreen(x, y, z, pv, vpW, vpH);
      if (!pr.visible) continue;
      const dPx = Math.hypot(screenX - pr.sx, screenY - pr.sy);
      if (dPx > CAGE_VERTEX_SNAP_PX) continue;
      const depth = Math.hypot(x - ray.origin.x, y - ray.origin.y, z - ray.origin.z);
      if (!bestV || dPx < bestV.screenDistPx - 2.0 || (Math.abs(dPx - bestV.screenDistPx) <= 2.0 && depth < bestV.rayDepthMm)) {
        bestV = {
          tier: 2, category: 'SubDCageVertex', handle: `SubD:V#${i}`, ownerHandle: `SURF${fid}`,
          objectId: fid, subId: i, label: `Sub-D Vertex #${i}`, pointWorld: [x, y, z], screenDistPx: dPx, rayDepthMm: depth,
        };
      }
    }
    if (bestV) return bestV;
  }
  if (filterMode === 'Edge' || filterMode === 'Any') {
    let bestE: PickedSceneEntity | null = null;
    for (let ei = 0; ei < analysis.edges.length; ei++) {
      const e = analysis.edges[ei]!;
      const ax = workingPos[e.v0 * 3]!, ay = workingPos[e.v0 * 3 + 1]!, az = workingPos[e.v0 * 3 + 2]!;
      const bx = workingPos[e.v1 * 3]!, by = workingPos[e.v1 * 3 + 1]!, bz = workingPos[e.v1 * 3 + 2]!;
      const p0 = projectWorldToScreen(ax, ay, az, pv, vpW, vpH);
      const p1 = projectWorldToScreen(bx, by, bz, pv, vpW, vpH);
      if (!p0.visible || !p1.visible) continue;
      const { distPx, t } = distToSegment2D(screenX, screenY, p0.sx, p0.sy, p1.sx, p1.sy);
      if (distPx > CAGE_EDGE_SNAP_PX) continue;
      const wx = ax + t * (bx - ax), wy = ay + t * (by - ay), wz = az + t * (bz - az);
      const depth = Math.hypot(wx - ray.origin.x, wy - ray.origin.y, wz - ray.origin.z);
      if (!bestE || distPx < bestE.screenDistPx - 1.5 || (Math.abs(distPx - bestE.screenDistPx) <= 1.5 && depth < bestE.rayDepthMm)) {
        bestE = {
          tier: 3, category: 'SubDCageEdge', handle: `SubD:E#${e.v0}_${e.v1}`, ownerHandle: `SURF${fid}`,
          objectId: fid, subId: ei, edgePair: [e.v0, e.v1], label: `Sub-D Edge (${e.v0}–${e.v1})`,
          pointWorld: [wx, wy, wz], screenDistPx: distPx, rayDepthMm: depth,
        };
      }
    }
    if (bestE) return bestE;
  }
  if (filterMode === 'Face' || filterMode === 'Any') {
    const vA = new THREE.Vector3(), vB = new THREE.Vector3(), vC = new THREE.Vector3(), hit = new THREE.Vector3();
    let bestF: PickedSceneEntity | null = null;
    for (let fi = 0; fi < cage.faces.length; fi++) {
      const f = cage.faces[fi]!;
      if (f.length < 3) continue;
      const i0 = f[0]!;
      vA.set(workingPos[i0 * 3]!, workingPos[i0 * 3 + 1]!, workingPos[i0 * 3 + 2]!);
      for (let t = 1; t + 1 < f.length; t++) {
        const i1 = f[t]!, i2 = f[t + 1]!;
        vB.set(workingPos[i1 * 3]!, workingPos[i1 * 3 + 1]!, workingPos[i1 * 3 + 2]!);
        vC.set(workingPos[i2 * 3]!, workingPos[i2 * 3 + 1]!, workingPos[i2 * 3 + 2]!);
        if (ray.intersectTriangle(vA, vB, vC, false, hit)) {
          const depth = ray.origin.distanceTo(hit);
          if (!bestF || depth < bestF.rayDepthMm) {
            bestF = {
              tier: 4, category: 'SubDCageFace', handle: `SubD:F#${fi}`, ownerHandle: `SURF${fid}`,
              objectId: fid, subId: fi, label: `Sub-D Quad Face #${fi}`,
              pointWorld: [hit.x, hit.y, hit.z], screenDistPx: 0, rayDepthMm: depth,
            };
          }
        }
      }
    }
    return bestF;
  }
  return null;
}
