// apps/web-lite/src/viewport/SurfaceInspectionShaders.ts
// WebGL2 Singleton GLSL Inspection Shaders (Zebra H/V, Draft Pull Angle, BoxMode Translucent) & 5-Stop Heatmap LUT Mapper (<= 450 lines).

import * as THREE from 'three';
import type { SurfaceCagePayload } from '../protocol/DomainExtensionTypes';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { SurfaceShadeMode } from '../state/DomainUiState';
import type { TcmsMeshBuilder } from './TcmsMeshBuilder';

export type ZebraOrientation = 'H' | 'V';
export type DraftPullAxis = '+Z' | '-Z' | '+X' | '-X' | '+Y' | '-Y';
export type DraftZoneKind = 'Safe' | 'Marginal' | 'Undercut';

export const HEATMAP_DEFAULT_RANGE_MM = 2.0;

// 5-Stop Signed Deviation LUT: -2.0mm Blue -> -1.0mm Cyan -> 0.0mm Green -> +1.0mm Amber -> +2.0mm Red
const LUT_STOPS: readonly (readonly [number, number, number])[] = [
  [0.145, 0.388, 0.922], // -2.0 mm (#2563EB)
  [0.024, 0.714, 0.831], // -1.0 mm (#06B6D4)
  [0.133, 0.773, 0.369], //  0.0 mm (#22C55E)
  [0.961, 0.620, 0.043], // +1.0 mm (#F59E0B)
  [0.937, 0.267, 0.267], // +2.0 mm (#EF4444)
];

const ZEBRA_VERTEX_GLSL = /* glsl */ `
#include <clipping_planes_pars_vertex>
varying vec3 vViewNormal;
varying vec3 vViewPos;

void main() {
  vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);
  vViewNormal = normalize(normalMatrix * normal);
  vViewPos = -mvPosition.xyz;
  gl_Position = projectionMatrix * mvPosition;
  #include <clipping_planes_vertex>
}
`;

const ZEBRA_FRAGMENT_GLSL = /* glsl */ `
#include <clipping_planes_pars_fragment>
uniform float uStripeDirection;
uniform float uStripeDensity;
varying vec3 vViewNormal;
varying vec3 vViewPos;

void main() {
  #include <clipping_planes_fragment>
  vec3 N = normalize(vViewNormal);
  if (!gl_FrontFacing) N = -N;
  vec3 V = isOrthographic ? vec3(0.0, 0.0, 1.0) : normalize(vViewPos);
  vec3 R = reflect(-V, N);
  float axisVal = (uStripeDirection < 0.5) ? R.y : R.x;
  float angle = asin(clamp(axisVal, -1.0, 1.0));
  float s = sin(angle * uStripeDensity);
  float band = smoothstep(-0.08, 0.08, s);
  float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0) * 0.10;
  vec3 darkStripe = vec3(0.06, 0.08, 0.13) + vec3(fresnel);
  vec3 lightStripe = vec3(0.96, 0.98, 1.0);
  gl_FragColor = vec4(mix(darkStripe, lightStripe, band), 1.0);
}
`;

const DRAFT_VERTEX_GLSL = /* glsl */ `
#include <clipping_planes_pars_vertex>
varying vec3 vWorldNormal;
varying vec3 vViewNormal;
varying vec3 vViewPos;

void main() {
  vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);
  vWorldNormal = normalize(mat3(modelMatrix) * normal);
  vViewNormal = normalize(normalMatrix * normal);
  vViewPos = -mvPosition.xyz;
  gl_Position = projectionMatrix * mvPosition;
  #include <clipping_planes_vertex>
}
`;

const DRAFT_FRAGMENT_GLSL = /* glsl */ `
#include <clipping_planes_pars_fragment>
uniform vec3 uPullDir;
uniform float uMinDraftRad;
varying vec3 vWorldNormal;
varying vec3 vViewNormal;
varying vec3 vViewPos;

void main() {
  #include <clipping_planes_fragment>
  // Intrinsic geometric draft angle MUST NOT invert with camera side (!gl_FrontFacing);
  // only view-space lighting normal Nv flips so back faces stay legible.
  vec3 Nw = normalize(vWorldNormal);
  vec3 Nv = normalize(vViewNormal);
  if (!gl_FrontFacing) Nv = -Nv;
  vec3 V = isOrthographic ? vec3(0.0, 0.0, 1.0) : normalize(vViewPos);
  vec3 pull = normalize(uPullDir);
  float draftRad = asin(clamp(dot(Nw, pull), -1.0, 1.0));
  vec3 safeGreen = vec3(0.133, 0.773, 0.369);
  vec3 marginalAmber = vec3(0.961, 0.620, 0.043);
  vec3 undercutRed = vec3(0.937, 0.267, 0.267);
  vec3 baseCol = (draftRad >= uMinDraftRad)
    ? safeGreen
    : (draftRad >= 0.0 ? marginalAmber : undercutRed);
  float shade = 0.68 + 0.32 * max(dot(Nv, V), 0.0);
  gl_FragColor = vec4(baseCol * shade, 1.0);
}
`;

export function draftPullAxisToVec3(axis: DraftPullAxis): Vec3Tuple {
  switch (axis) {
    case '+X': return [1, 0, 0];
    case '-X': return [-1, 0, 0];
    case '+Y': return [0, 1, 0];
    case '-Y': return [0, -1, 0];
    case '-Z': return [0, 0, -1];
    case '+Z':
    default:
      return [0, 0, 1];
  }
}

export function classifyDraftZone(
  normalWorld: Vec3Tuple,
  pullDir: Vec3Tuple,
  minDraftDeg = 2.0
): DraftZoneKind {
  const nLen = Math.hypot(normalWorld[0], normalWorld[1], normalWorld[2]);
  const pLen = Math.hypot(pullDir[0], pullDir[1], pullDir[2]);
  if (nLen <= 1e-12 || pLen <= 1e-12) return 'Marginal';
  const dot =
    (normalWorld[0] * pullDir[0] + normalWorld[1] * pullDir[1] + normalWorld[2] * pullDir[2]) /
    (nLen * pLen);
  const clamped = Math.max(-1, Math.min(1, dot));
  const draftDeg = (Math.asin(clamped) * 180) / Math.PI;
  if (draftDeg >= minDraftDeg) return 'Safe';
  if (draftDeg >= 0) return 'Marginal';
  return 'Undercut';
}

export function mapDeviationToRgb(
  deviationMm: number,
  rangeMm = HEATMAP_DEFAULT_RANGE_MM
): readonly [number, number, number] {
  const safeRange = Number.isFinite(rangeMm) && rangeMm > 1e-6 ? rangeMm : HEATMAP_DEFAULT_RANGE_MM;
  const safeDev = Number.isFinite(deviationMm) ? deviationMm : 0.0;
  const clamped = Math.max(-safeRange, Math.min(safeRange, safeDev));
  const t = (clamped + safeRange) / (2.0 * safeRange); // [0, 1]
  const scaled = t * (LUT_STOPS.length - 1);
  const idx0 = Math.min(LUT_STOPS.length - 2, Math.max(0, Math.floor(scaled)));
  const frac = scaled - idx0;
  const c0 = LUT_STOPS[idx0]!;
  const c1 = LUT_STOPS[idx0 + 1]!;
  return [
    c0[0] + (c1[0] - c0[0]) * frac,
    c0[1] + (c1[1] - c0[1]) * frac,
    c0[2] + (c1[2] - c0[2]) * frac,
  ];
}

export function buildHeatmapVertexColors(
  deviationsMm: readonly number[],
  rangeMm = HEATMAP_DEFAULT_RANGE_MM
): Float32Array {
  const out = new Float32Array(deviationsMm.length * 3);
  for (let i = 0; i < deviationsMm.length; i++) {
    const [r, g, b] = mapDeviationToRgb(deviationsMm[i] ?? 0.0, rangeMm);
    out[i * 3] = r;
    out[i * 3 + 1] = g;
    out[i * 3 + 2] = b;
  }
  return out;
}

interface CageSpatialGrid {
  readonly cellSize: number;
  readonly cells: Map<string, number[]>;
}

function buildCageSpatialGrid(cageVerts: readonly Vec3Tuple[], count: number): CageSpatialGrid | null {
  if (count <= 64) return null;
  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
  for (let i = 0; i < count; i++) {
    const v = cageVerts[i]!;
    if (v[0] < minX) minX = v[0]; if (v[0] > maxX) maxX = v[0];
    if (v[1] < minY) minY = v[1]; if (v[1] > maxY) maxY = v[1];
    if (v[2] < minZ) minZ = v[2]; if (v[2] > maxZ) maxZ = v[2];
  }
  const diag = Math.hypot(maxX - minX, maxY - minY, maxZ - minZ);
  const cellSize = Math.max(2.0, diag / Math.max(8, Math.min(24, Math.cbrt(count) * 1.6)));
  const inv = 1 / cellSize;
  const cells = new Map<string, number[]>();
  for (let i = 0; i < count; i++) {
    const v = cageVerts[i]!;
    const key = `${Math.floor(v[0] * inv)}:${Math.floor(v[1] * inv)}:${Math.floor(v[2] * inv)}`;
    let bucket = cells.get(key);
    if (!bucket) { bucket = []; cells.set(key, bucket); }
    bucket.push(i);
  }
  return { cellSize, cells };
}

function interpolateCageDeviationAtPoint(
  px: number,
  py: number,
  pz: number,
  cageVerts: readonly Vec3Tuple[],
  deviations: readonly number[],
  grid: CageSpatialGrid | null
): number {
  const n = Math.min(cageVerts.length, deviations.length);
  if (n === 0) return 0.0;
  let d0 = Infinity, d1 = Infinity, d2 = Infinity, d3 = Infinity;
  let v0 = 0, v1 = 0, v2 = 0, v3 = 0;
  const consider = (i: number): number | null => {
    const cv = cageVerts[i]!;
    const dx = px - cv[0], dy = py - cv[1], dz = pz - cv[2];
    const d2Sq = dx * dx + dy * dy + dz * dz;
    const val = deviations[i] ?? 0.0;
    if (d2Sq < 1e-8) return val;
    if (d2Sq < d0) { d3 = d2; v3 = v2; d2 = d1; v2 = v1; d1 = d0; v1 = v0; d0 = d2Sq; v0 = val; }
    else if (d2Sq < d1) { d3 = d2; v3 = v2; d2 = d1; v2 = v1; d1 = d2Sq; v1 = val; }
    else if (d2Sq < d2) { d3 = d2; v3 = v2; d2 = d2Sq; v2 = val; }
    else if (d2Sq < d3) { d3 = d2Sq; v3 = val; }
    return null;
  };
  if (grid) {
    const inv = 1 / grid.cellSize;
    const cx = Math.floor(px * inv), cy = Math.floor(py * inv), cz = Math.floor(pz * inv);
    for (let ox = -1; ox <= 1; ox++) {
      for (let oy = -1; oy <= 1; oy++) {
        for (let oz = -1; oz <= 1; oz++) {
          const bucket = grid.cells.get(`${cx + ox}:${cy + oy}:${cz + oz}`);
          if (!bucket) continue;
          for (let bi = 0; bi < bucket.length; bi++) {
            const exact = consider(bucket[bi]!);
            if (exact !== null) return exact;
          }
        }
      }
    }
  }
  if (!Number.isFinite(d0)) {
    for (let i = 0; i < n; i++) {
      const exact = consider(i);
      if (exact !== null) return exact;
    }
  }
  let wSum = 0, acc = 0;
  if (Number.isFinite(d0)) { const w = 1 / d0; wSum += w; acc += w * v0; }
  if (Number.isFinite(d1)) { const w = 1 / d1; wSum += w; acc += w * v1; }
  if (Number.isFinite(d2)) { const w = 1 / d2; wSum += w; acc += w * v2; }
  if (Number.isFinite(d3)) { const w = 1 / d3; wSum += w; acc += w * v3; }
  return wSum > 0 ? acc / wSum : 0.0;
}

/**
 * Writes 5-stop LUT colors ONLY onto vertices belonging to Surface entities (isSurfaceSubD || isSurfaceShell),
 * preserving Solid/Sheet/Tube vertex colors and allocating 0 BufferGeometries.
 */
export function applySurfaceHeatmapToBrepMesh(
  meshBuilder: TcmsMeshBuilder,
  cage: SurfaceCagePayload | null,
  rangeMm = HEATMAP_DEFAULT_RANGE_MM
): void {
  const brep = meshBuilder.currentBrep;
  const mesh = meshBuilder.brepMesh;
  if (!brep || !mesh) return;
  const colAttr = mesh.geometry.getAttribute('color') as THREE.BufferAttribute | undefined;
  if (!colAttr || !(colAttr.array instanceof Float32Array)) return;

  const arr = colAttr.array;
  arr.set(brep.vertexColorsRgb);

  const hasScanData = Boolean(cage?.hasTargetScan && cage.vertexDeviationsMm && cage.vertexDeviationsMm.length > 0);
  const grid = hasScanData && cage?.vertexDeviationsMm
    ? buildCageSpatialGrid(cage.vertices, Math.min(cage.vertices.length, cage.vertexDeviationsMm.length))
    : null;
  const baselineRgb = mapDeviationToRgb(0.0, rangeMm);
  const visited = new Uint8Array(brep.vertexCount);

  for (const ent of brep.entities) {
    if (!ent.isSurfaceSubD && !ent.isSurfaceShell) continue;
    const endSlot = ent.firstFaceSlot + ent.faceSlotCount;
    for (let s = ent.firstFaceSlot; s < endSlot; s++) {
      const fs = brep.faceSlots[s];
      if (!fs) continue;
      const startK = fs.firstTriangle * 3;
      const endK = (fs.firstTriangle + fs.triangleCount) * 3;
      for (let k = startK; k < endK; k++) {
        const vi = brep.indices[k]!;
        if (vi >= brep.vertexCount || visited[vi] === 1) continue;
        visited[vi] = 1;
        const [r, g, b] = hasScanData && cage?.vertexDeviationsMm
          ? mapDeviationToRgb(
              interpolateCageDeviationAtPoint(
                brep.positions[vi * 3]!,
                brep.positions[vi * 3 + 1]!,
                brep.positions[vi * 3 + 2]!,
                cage.vertices,
                cage.vertexDeviationsMm,
                grid
              ),
              rangeMm
            )
          : baselineRgb;
        arr[vi * 3] = r;
        arr[vi * 3 + 1] = g;
        arr[vi * 3 + 2] = b;
      }
    }
  }
  colAttr.needsUpdate = true;
}

export function restoreSurfaceBrepColors(meshBuilder: TcmsMeshBuilder): void {
  const brep = meshBuilder.currentBrep;
  const mesh = meshBuilder.brepMesh;
  if (!brep || !mesh) return;
  const colAttr = mesh.geometry.getAttribute('color') as THREE.BufferAttribute | undefined;
  if (!colAttr || !(colAttr.array instanceof Float32Array)) return;
  colAttr.array.set(brep.vertexColorsRgb);
  colAttr.needsUpdate = true;
}

export class SurfaceInspectionShaders {
  readonly zebraMat: THREE.ShaderMaterial;
  readonly draftMat: THREE.ShaderMaterial;
  readonly boxModeMat: THREE.MeshStandardMaterial;
  readonly heatmapMat: THREE.MeshStandardMaterial;

  constructor() {
    this.zebraMat = new THREE.ShaderMaterial({
      uniforms: {
        uStripeDirection: { value: 0.0 },
        uStripeDensity: { value: 18.0 },
      },
      vertexShader: ZEBRA_VERTEX_GLSL,
      fragmentShader: ZEBRA_FRAGMENT_GLSL,
      side: THREE.DoubleSide,
      clipping: true,
      polygonOffset: true,
      polygonOffsetFactor: 1.0,
      polygonOffsetUnits: 1.0,
    });

    this.draftMat = new THREE.ShaderMaterial({
      uniforms: {
        uPullDir: { value: new THREE.Vector3(0, 0, 1) },
        uMinDraftRad: { value: THREE.MathUtils.degToRad(2.0) },
      },
      vertexShader: DRAFT_VERTEX_GLSL,
      fragmentShader: DRAFT_FRAGMENT_GLSL,
      side: THREE.DoubleSide,
      clipping: true,
      polygonOffset: true,
      polygonOffsetFactor: 1.0,
      polygonOffsetUnits: 1.0,
    });

    this.boxModeMat = new THREE.MeshStandardMaterial({
      vertexColors: true,
      metalness: 0.1,
      roughness: 0.58,
      transparent: true,
      opacity: 0.2,
      depthWrite: false,
      polygonOffset: true,
      polygonOffsetFactor: 1.0,
      polygonOffsetUnits: 1.0,
      side: THREE.DoubleSide,
    });

    this.heatmapMat = new THREE.MeshStandardMaterial({
      vertexColors: true,
      metalness: 0.06,
      roughness: 0.56,
      polygonOffset: true,
      polygonOffsetFactor: 1.0,
      polygonOffsetUnits: 1.0,
      side: THREE.DoubleSide,
    });
  }

  setZebraParams(orientation: ZebraOrientation, density = 18.0): void {
    this.zebraMat.uniforms.uStripeDirection!.value = orientation === 'V' ? 1.0 : 0.0;
    this.zebraMat.uniforms.uStripeDensity!.value = Math.max(4.0, Math.min(48.0, density));
  }

  setDraftParams(pull: DraftPullAxis | Vec3Tuple, minDraftDeg = 2.0): void {
    const vec = Array.isArray(pull) ? pull : draftPullAxisToVec3(pull as DraftPullAxis);
    const v = this.draftMat.uniforms.uPullDir!.value as THREE.Vector3;
    v.set(vec[0], vec[1], vec[2]);
    if (v.lengthSq() <= 1e-12) v.set(0, 0, 1);
    else v.normalize();
    this.draftMat.uniforms.uMinDraftRad!.value = THREE.MathUtils.degToRad(Math.max(0.1, Math.min(45.0, minDraftDeg)));
  }

  setClippingPlanes(planes: THREE.Plane[]): void {
    this.zebraMat.clippingPlanes = planes;
    this.draftMat.clippingPlanes = planes;
    this.boxModeMat.clippingPlanes = planes;
    this.heatmapMat.clippingPlanes = planes;
  }

  getMaterialForMode(mode: SurfaceShadeMode): THREE.Material | null {
    switch (mode) {
      case 'BoxMode': return this.boxModeMat;
      case 'Heatmap': return this.heatmapMat;
      case 'Zebra': return this.zebraMat;
      case 'Draft': return this.draftMat;
      case 'Smooth':
      case 'Topo':
      default:
        return null;
    }
  }

  dispose(): void {
    this.zebraMat.dispose();
    this.draftMat.dispose();
    this.boxModeMat.dispose();
    this.heatmapMat.dispose();
  }
}
