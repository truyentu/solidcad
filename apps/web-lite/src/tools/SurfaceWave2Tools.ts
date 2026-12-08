// apps/web-lite/src/tools/SurfaceWave2Tools.ts
// Surface / Sub-D Wave 2 + W4-S0 Read RPCs (5), L0-Guarded Cage Quick Ops, Parsers & 1-Click 3D Curve -> Sweep (<= 450 lines).

import type {
  SurfaceCagePayload,
  SurfaceCurve3DInfoResult,
  SurfaceDimensionCheckResult,
  SurfaceLodInfoResult,
  SurfacePowerShellCheckResult,
} from '../protocol/DomainExtensionTypes';
import type { CadTransactionJson, ParamBagJson, ParamValueJson, Vec3Tuple } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export type SubDCageQuickAction =
  | 'PinVertices'
  | 'UnpinVertices'
  | 'ExtrudeFaces'
  | 'Subdivide'
  | 'DeleteFaces'
  | 'SetFaceRegion';

export interface CageQuickOpGuardResult {
  readonly allowed: boolean;
  readonly requiresL0: boolean;
  readonly clearsWave2TopologyState: boolean;
  readonly reason?: string;
}

export interface SubDCageQuickOpSpec {
  readonly featureId?: number;
  readonly action: SubDCageQuickAction;
  readonly vertexIndices?: readonly number[];
  readonly faceIndices?: readonly number[];
  readonly extrudeDistanceMm?: number;
  readonly scaleFactor?: number;
  readonly segments?: number;
  readonly regionId?: number;
}

const TOPOLOGY_MUTATING_CAGE_ACTIONS = new Set<SubDCageQuickAction>([
  'ExtrudeFaces',
  'Subdivide',
  'DeleteFaces',
]);

// W4-S0 contract (WorkspaceSurfaceInteractiveOps.cpp): Pin/Unpin/Region/Extrude/Subdivide/Delete operate on L0 base cage!
export function checkCageQuickOpLodGuard(
  action: SubDCageQuickAction,
  activeEditLevel: number
): CageQuickOpGuardResult {
  const clearsWave2TopologyState = TOPOLOGY_MUTATING_CAGE_ACTIONS.has(action);
  if (activeEditLevel > 0) {
    return {
      allowed: false,
      requiresL0: true,
      clearsWave2TopologyState,
      reason: `Active LOD is L${activeEditLevel}. Switch to L0 before running ${action} (W4-S0 contract).`,
    };
  }
  return { allowed: true, requiresL0: false, clearsWave2TopologyState };
}

export function buildSubDCageQuickOpTx(spec: SubDCageQuickOpSpec): CadTransactionJson {
  const params: ParamBagJson = {
    action: { kind: 'String', val: spec.action },
  };
  if (typeof spec.featureId === 'number' && Number.isInteger(spec.featureId) && spec.featureId > 0) {
    params.featureId = { kind: 'Integer', val: spec.featureId };
  }
  if (spec.vertexIndices && spec.vertexIndices.length > 0) {
    params.vertexIndices = {
      kind: 'ObjectIdList',
      val: [...new Set(spec.vertexIndices.map((v) => Math.trunc(v)).filter((v) => v >= 0))],
    };
  }
  if (spec.faceIndices && spec.faceIndices.length > 0) {
    params.faceIndices = {
      kind: 'ObjectIdList',
      val: [...new Set(spec.faceIndices.map((f) => Math.trunc(f)).filter((f) => f >= 0))],
    };
  }
  if (spec.action === 'ExtrudeFaces') {
    const dist = Number.isFinite(spec.extrudeDistanceMm) ? Number(spec.extrudeDistanceMm) : 10.0;
    const scale = Number.isFinite(spec.scaleFactor) && Number(spec.scaleFactor) > 0.01 ? Number(spec.scaleFactor) : 1.0;
    const segs = Number.isInteger(spec.segments) ? Math.max(1, Math.min(8, Number(spec.segments))) : 1;
    params.extrudeDistanceMm = { kind: 'LengthMm', val: dist };
    params.scaleFactor = { kind: 'LengthMm', val: scale };
    params.segments = { kind: 'Integer', val: segs };
  }
  if (spec.action === 'SetFaceRegion') {
    const regId = Math.max(0, Math.min(65535, Math.trunc(spec.regionId ?? 1)));
    params.regionId = { kind: 'Integer', val: regId };
  }
  return {
    schemaVersion: 1,
    actor: 'UserCard',
    intentSummary: `Sub-D Cage ${spec.action}${spec.action === 'SetFaceRegion' ? ` #${spec.regionId ?? 1}` : ''}`,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId: 'surface.subd_cage_edit', name: `SubD${spec.action}`, params }],
  };
}

export async function executeSubDCageQuickOp(
  store: WorkspaceStore,
  spec: SubDCageQuickOpSpec,
  activeEditLevel = 0
): Promise<{ ok: boolean; error?: string }> {
  const guard = checkCageQuickOpLodGuard(spec.action, activeEditLevel);
  if (!guard.allowed) {
    return { ok: false, error: guard.reason ?? 'Switch to LOD L0 first.' };
  }
  const tx = buildSubDCageQuickOpTx(spec);
  return store.commitTransaction(tx, false);
}

export async function querySurfaceLodInfo(
  store: WorkspaceStore,
  featureId?: number
): Promise<{ ok: boolean; result?: SurfaceLodInfoResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof featureId === 'number' && featureId > 0) params.featureId = featureId;
  const resp = await store.router.call<SurfaceLodInfoResult>('cad.surface_lod_info', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to query Sub-D Multi-Res LOD info.' };
  }
  return { ok: true, result: resp.result };
}

export async function querySurfaceDimensionCheck(
  store: WorkspaceStore,
  featureId?: number
): Promise<{ ok: boolean; result?: SurfaceDimensionCheckResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof featureId === 'number' && featureId > 0) params.featureId = featureId;
  const resp = await store.router.call<SurfaceDimensionCheckResult>('cad.surface_dimension_check', params);
  if (resp.error || !resp.result) {
    return { ok: false, error: resp.error?.message ?? 'Failed to check Sub-D dimensions.' };
  }
  return { ok: resp.result.ok, result: resp.result, error: resp.result.ok ? undefined : 'Dimension constraints reported residuals/conflicts.' };
}

export async function querySurfaceCurve3DInfo(
  store: WorkspaceStore,
  featureId?: number
): Promise<{ ok: boolean; result?: SurfaceCurve3DInfoResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof featureId === 'number' && featureId > 0) params.featureId = featureId;
  const resp = await store.router.call<SurfaceCurve3DInfoResult>('cad.surface_curve3d_info', params);
  if (resp.error || !resp.result) {
    return { ok: false, error: resp.error?.message ?? 'Failed to query 3D curve info.' };
  }
  return { ok: resp.result.ok, result: resp.result, error: resp.result.ok ? undefined : 'One or more 3D curves are invalid.' };
}

export async function querySurfacePowerShellCheck(
  store: WorkspaceStore,
  featureId?: number
): Promise<{ ok: boolean; result?: SurfacePowerShellCheckResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof featureId === 'number' && featureId > 0) params.featureId = featureId;
  const resp = await store.router.call<SurfacePowerShellCheckResult>('cad.surface_power_shell_check', params);
  if (resp.error || !resp.result) {
    return { ok: false, error: resp.error?.message ?? 'Failed to run Power Shell 5.0 check.' };
  }
  return { ok: resp.result.ok, result: resp.result, error: resp.result.ok ? undefined : 'Power Shell 5.0 diagnostic reported an issue.' };
}

export async function querySurfaceGetCage(
  store: WorkspaceStore,
  opts?: {
    readonly featureId?: number;
    readonly useActiveLod?: boolean;
    readonly includeDeviationMap?: boolean;
    readonly syntheticPreset?: string;
  }
): Promise<{ ok: boolean; result?: SurfaceCagePayload; error?: string }> {
  const params: Record<string, unknown> = {
    useActiveLod: opts?.useActiveLod ?? true,
    includeDeviationMap: opts?.includeDeviationMap ?? false,
  };
  if (typeof opts?.featureId === 'number' && opts.featureId > 0) params.featureId = opts.featureId;
  if (opts?.syntheticPreset?.trim()) params.syntheticPreset = opts.syntheticPreset.trim();
  const resp = await store.router.call<SurfaceCagePayload>('cad.surface_get_cage', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to read Sub-D control cage.' };
  }
  return { ok: true, result: resp.result };
}

// Opens the canonical solid.sweep FloatingCommandCard pre-wired for CircularProfile along a SubD3DCurveFeature!
export function openSweepAlong3DCurve(
  store: WorkspaceStore,
  curveFeatureId: number,
  circularDiameterMm = 8.0
): boolean {
  if (!Number.isInteger(curveFeatureId) || curveFeatureId <= 0) return false;
  const dia = Number.isFinite(circularDiameterMm) && circularDiameterMm > 0.2 ? circularDiameterMm : 8.0;
  if (store.fsm.mode.value === 'SubDEditMode') {
    store.fsm.exitSubDEditMode();
  }
  const def = store.catalogs.value?.featureSchema.features.find((f) => f.typeId === 'solid.sweep');
  const baseParams: Record<string, unknown> = {};
  if (def) {
    for (const ps of def.parameters) {
      baseParams[ps.key] = ps.default.kind === 'ObjectIdRef' && ps.default.val === -1 ? '' : ps.default.val;
    }
  }
  store.lastNotchSession.value = null;
  store.activeCard.value = {
    mode: 'Create',
    typeId: 'solid.sweep',
    title: def?.displayName ?? 'Sweep',
    initialParams: {
      ...baseParams,
      profileMode: 'CircularProfile',
      circularDiameterMm: dia,
      thinWallThicknessMm: 0,
      profileSketchId: '',
      pathSketchId: curveFeatureId,
    },
  };
  return true;
}

export function parseIntListStrict(raw: string): number[] {
  const trimmed = raw.trim();
  if (!trimmed) return [];
  return trimmed
    .split(/[\s,;]+/)
    .map((s) => s.trim())
    .filter((s) => s.length > 0)
    .map((s) => Math.trunc(Number(s)))
    .filter((n) => Number.isFinite(n) && n >= 0);
}

export function parseEdgePairsText(raw: string): [number, number][] {
  const trimmed = raw.trim();
  if (!trimmed) return [];
  if (trimmed.startsWith('[')) {
    try {
      const parsed = JSON.parse(trimmed) as unknown;
      if (Array.isArray(parsed)) {
        const out: [number, number][] = [];
        for (const item of parsed) {
          if (Array.isArray(item) && item.length >= 2) {
            const a = Math.trunc(Number(item[0]));
            const b = Math.trunc(Number(item[1]));
            if (Number.isFinite(a) && Number.isFinite(b) && a >= 0 && b >= 0 && a !== b) out.push([a, b]);
          }
        }
        return out;
      }
    } catch {
      return [];
    }
  }
  const out: [number, number][] = [];
  for (const tok of trimmed.split(/[;,\n]+/)) {
    const clean = tok.replace(/[()[\]]/g, '').trim();
    if (!clean) continue;
    const m = clean.match(/^(\d+)\s*[-:_/\s]\s*(\d+)$/);
    if (!m) continue;
    const a = Number(m[1]);
    const b = Number(m[2]);
    if (Number.isInteger(a) && Number.isInteger(b) && a !== b) out.push([a, b]);
  }
  return out;
}

export function parseIntNumberPairsText(raw: string): [number, number][] {
  const trimmed = raw.trim();
  if (!trimmed) return [];
  if (trimmed.startsWith('[') || trimmed.startsWith('{')) {
    try {
      const parsed = JSON.parse(trimmed) as unknown;
      if (Array.isArray(parsed)) {
        const out: [number, number][] = [];
        for (const item of parsed) {
          if (Array.isArray(item) && item.length >= 2) {
            const k = Math.trunc(Number(item[0]));
            const v = Number(item[1]);
            if (Number.isFinite(k) && k >= 0 && Number.isFinite(v)) out.push([k, v]);
          }
        }
        return out;
      }
      if (parsed && typeof parsed === 'object') {
        const out: [number, number][] = [];
        for (const [kStr, vRaw] of Object.entries(parsed as Record<string, unknown>)) {
          const k = Math.trunc(Number(kStr));
          const v = Number(vRaw);
          if (Number.isFinite(k) && k >= 0 && Number.isFinite(v)) out.push([k, v]);
        }
        return out;
      }
    } catch {
      return [];
    }
  }
  const out: [number, number][] = [];
  for (const tok of trimmed.split(/[;,\n]+/)) {
    const clean = tok.replace(/[()[\]]/g, '').trim();
    if (!clean) continue;
    const m = clean.match(/^(\d+)\s*[:=]\s*(-?\d+(?:\.\d+)?)$/);
    if (!m) continue;
    const k = Number(m[1]);
    const v = Number(m[2]);
    if (Number.isInteger(k) && Number.isFinite(v)) out.push([k, v]);
  }
  return out;
}

export function computePlaneBasisFromNormal(normal: Vec3Tuple): { u: Vec3Tuple; v: Vec3Tuple } {
  const mag = Math.hypot(normal[0], normal[1], normal[2]) || 1;
  const nx = normal[0] / mag;
  const ny = normal[1] / mag;
  const nz = normal[2] / mag;
  const ref: Vec3Tuple = Math.abs(nx) > 0.9 ? [0, 1, 0] : [1, 0, 0];
  const dot = ref[0] * nx + ref[1] * ny + ref[2] * nz;
  const uxRaw = ref[0] - dot * nx;
  const uyRaw = ref[1] - dot * ny;
  const uzRaw = ref[2] - dot * nz;
  const uMag = Math.hypot(uxRaw, uyRaw, uzRaw) || 1;
  const u: Vec3Tuple = [uxRaw / uMag, uyRaw / uMag, uzRaw / uMag];
  const v: Vec3Tuple = [
    ny * u[2] - nz * u[1],
    nz * u[0] - nx * u[2],
    nx * u[1] - ny * u[0],
  ];
  return { u, v };
}

export const pvVec3 = (v: Vec3Tuple): ParamValueJson => ({
  kind: 'Vec3Mm',
  val: [v[0], v[1], v[2]],
});
