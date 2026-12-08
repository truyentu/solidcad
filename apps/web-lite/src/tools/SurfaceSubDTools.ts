// apps/web-lite/src/tools/SurfaceSubDTools.ts
// Surface / Sub-D Service Layer: All 28 surface.* CadTransactions (16 W1 + 11 W2 + subd_cage_edit),
// all 9 cad.surface_* RPC wrappers, Q3 STEP Export (0 6-pole check) & 3D Curve -> Sweep bridge (<= 450 lines).

import type {
  SurfaceDeviationMapResult,
  SurfaceExportStepResult,
  SurfaceKeepOutCheckResult,
  SurfaceThickenCheckResult,
} from '../protocol/DomainExtensionTypes';
import type {
  ActiveBodySummaryJson,
  CadContextSnapshotJson,
  CadTransactionJson,
  DagNodeJson,
  ParamBagJson,
} from '../protocol/KernelTypes';
import { decodeTcexPacket, type DecodedTcmsPacket } from '../protocol/TcmsDecoder';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { triggerBrowserDownload } from '../storage/FileImportExport';
import {
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvObjRef,
  pvStr,
  pvVec3List,
} from './SheetMetalTools';
import {
  buildSubDCageQuickOpTx,
  checkCageQuickOpLodGuard,
  computePlaneBasisFromNormal,
  executeSubDCageQuickOp,
  openSweepAlong3DCurve,
  parseEdgePairsText,
  parseIntListStrict,
  parseIntNumberPairsText,
  pvVec3,
  querySurfaceCurve3DInfo,
  querySurfaceDimensionCheck,
  querySurfaceGetCage,
  querySurfaceLodInfo,
  querySurfacePowerShellCheck,
  type CageQuickOpGuardResult,
  type SubDCageQuickAction,
  type SubDCageQuickOpSpec,
} from './SurfaceWave2Tools';

export {
  buildSubDCageQuickOpTx,
  checkCageQuickOpLodGuard,
  computePlaneBasisFromNormal,
  executeSubDCageQuickOp,
  openSweepAlong3DCurve,
  parseEdgePairsText,
  parseIntListStrict,
  parseIntNumberPairsText,
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvObjRef,
  pvStr,
  pvVec3,
  pvVec3List,
  querySurfaceCurve3DInfo,
  querySurfaceDimensionCheck,
  querySurfaceGetCage,
  querySurfaceLodInfo,
  querySurfacePowerShellCheck,
  type CageQuickOpGuardResult,
  type SubDCageQuickAction,
  type SubDCageQuickOpSpec,
};

export const SURFACE_WAVE1_DOMAIN_OP_IDS = [
  'surface.subd_primitive',
  'surface.subd_loft',
  'surface.subd_offset_wrap',
  'surface.scan_smart_roi',
  'surface.auto_quad_wrap',
  'surface.crease_edges',
  'surface.live_symmetry',
  'surface.flatten_pad',
  'surface.keepout_guard',
  'surface.wheel_arch_envelopes',
  'surface.auto_push_out',
  'surface.shrink_wrap',
  'surface.subd_thicken',
  'surface.overbuild_trim',
  'surface.split_panels',
  'surface.fairing_boss',
] as const;

export const SURFACE_WAVE2_DOMAIN_OP_IDS = [
  'surface.subd_torus',
  'surface.subd_cone',
  'surface.subd_draw_on_plane',
  'surface.subd_align_geom',
  'surface.subd_deform',
  'surface.subd_quadize',
  'surface.subd_multires_lod',
  'surface.subd_g2_match',
  'surface.subd_3d_curve',
  'surface.subd_power_shell',
  'surface.subd_dimension_solve',
] as const;

export const SURFACE_INTERACTIVE_OP_IDS = ['surface.subd_cage_edit'] as const;

export const SURFACE_ALL_DOMAIN_OP_IDS = [
  ...SURFACE_WAVE1_DOMAIN_OP_IDS,
  ...SURFACE_WAVE2_DOMAIN_OP_IDS,
  ...SURFACE_INTERACTIVE_OP_IDS,
] as const;

export type SurfaceDomainOpId = (typeof SURFACE_ALL_DOMAIN_OP_IDS)[number];

export const SURFACE_READ_RPC_METHODS = [
  'cad.surface_keepout_check',
  'cad.surface_deviation_map',
  'cad.surface_thicken_check',
  'cad.surface_export_step',
  'cad.surface_lod_info',
  'cad.surface_dimension_check',
  'cad.surface_curve3d_info',
  'cad.surface_power_shell_check',
  'cad.surface_get_cage',
] as const;

export type SurfaceReadRpcMethod = (typeof SURFACE_READ_RPC_METHODS)[number];

export function parseSurfaceFeatureId(raw: string | number | null | undefined): number | undefined {
  if (typeof raw === 'number') return Number.isFinite(raw) && raw > 0 ? Math.trunc(raw) : undefined;
  if (typeof raw !== 'string') return undefined;
  const cleaned = raw.trim().replace(/^(?:Feature_|SURF|CURVE3D_|B)/i, '');
  if (!cleaned) return undefined;
  const n = Number(cleaned);
  return Number.isInteger(n) && n > 0 ? n : undefined;
}

export function parseStrictInt(raw: string): number | null {
  const s = raw.trim();
  if (!/^-?\d+$/.test(s)) return null;
  const n = Number(s);
  return Number.isSafeInteger(n) ? n : null;
}

export function parseStrictNumber(raw: string): number | null {
  const s = raw.trim();
  if (!s) return null;
  const n = Number(s);
  return Number.isFinite(n) ? n : null;
}

export function isSubDSurfaceDagNode(n: DagNodeJson): boolean {
  return (
    (n.type === 'surface.subd' || n.type === 'SubDSurfaceFeature' || typeof n.quadCount === 'number') &&
    n.status !== 'SUPPRESSED' &&
    n.status !== 'ROLLED_BACK'
  );
}

// Disambiguates duplicate surface names by pairing same-name active bodies in bodyId order with unconsumed SubD nodes.
export function resolveSubDNodeForBody(
  snap: CadContextSnapshotJson | null,
  tcms: DecodedTcmsPacket | null,
  body: ActiveBodySummaryJson
): DagNodeJson | undefined {
  if (!snap) return undefined;
  const activeSubDs = snap.parametricDag.nodes.filter(isSubDSurfaceDagNode);
  const sameNameAll = activeSubDs.filter((n) => n.name === body.name);
  if (sameNameAll.length <= 1) return sameNameAll[0];

  const consumedIds = new Set<number>();
  for (const n of snap.parametricDag.nodes) {
    if (
      (n.type === 'surface.overbuild_trim' || n.type === 'surface.split_panels') &&
      n.status !== 'SUPPRESSED' &&
      n.status !== 'ROLLED_BACK'
    ) {
      const tid = Number(n.params?.targetFeatureId?.val ?? -1);
      if (Number.isInteger(tid) && tid > 0) consumedIds.add(tid);
    }
  }
  const unconsumed = sameNameAll.filter((n) => !consumedIds.has(n.id));
  const pool = unconsumed.length > 0 ? unconsumed : sameNameAll;

  const sameNameSurfBodies = snap.parametricDag.activeBodies.filter((ab) => {
    if (ab.name !== body.name || ab.isTubeMember || ab.isSheetMetal || ab.bodyHandle.toUpperCase().startsWith('SM')) {
      return false;
    }
    if (ab.isSurfaceShell) return true;
    if (tcms?.brep?.entities.some((e) => e.handle === ab.bodyHandle && (e.isSurfaceSubD || e.isSurfaceShell))) {
      return true;
    }
    return true;
  });
  const ordinal = sameNameSurfBodies.findIndex((ab) => ab.bodyHandle === body.bodyHandle);
  if (ordinal >= 0 && ordinal < pool.length) return pool[ordinal];
  return pool[pool.length - 1];
}

export function resolveFeatureIdForBodyHandle(store: WorkspaceStore, rawHandle: string): number | undefined {
  const s = rawHandle.trim();
  if (!s) return undefined;
  const up = s.toUpperCase();
  if (up.startsWith('T')) {
    const tid = parseStrictInt(s.slice(1));
    return tid !== null && tid > 0 ? tid : undefined;
  }
  const snap = store.snapshot.value;
  if (up.startsWith('B') && snap) {
    const body = snap.parametricDag.activeBodies.find((b) => b.bodyHandle.toUpperCase() === up);
    if (body) {
      const sf = resolveSubDNodeForBody(snap, store.latestTcms.value, body);
      if (sf) return sf.id;
      const solidNodes = snap.parametricDag.nodes.filter(
        (n) => n.name === body.name && n.type !== 'sketch' && !n.type.startsWith('tube.') && n.status !== 'SUPPRESSED' && n.status !== 'ROLLED_BACK'
      );
      if (solidNodes.length > 0) return solidNodes[solidNodes.length - 1]!.id;
    }
  }
  return parseSurfaceFeatureId(s);
}

export function resolveDefaultSurfaceFeatureId(store: WorkspaceStore): number | undefined {
  const pref = store.domainUi.activeSubDFeatureId.value;
  const snap = store.snapshot.value;
  const activeSubDs = (snap?.parametricDag.nodes ?? []).filter(isSubDSurfaceDagNode);
  if (pref !== null && activeSubDs.some((n) => n.id === pref)) return pref;

  const sel = store.selectedEntity.value;
  if (sel) {
    if (sel.category.startsWith('SubDCage') && typeof sel.objectId === 'number' && sel.objectId > 0) {
      return sel.objectId;
    }
    const owner = sel.ownerHandle ?? sel.handle.split('.')[0] ?? '';
    const matchBody = snap?.parametricDag.activeBodies.find(
      (b) => b.bodyHandle.toUpperCase() === owner.toUpperCase()
    );
    if (matchBody) {
      const matched = resolveSubDNodeForBody(snap, store.latestTcms.value, matchBody);
      if (matched) return matched.id;
    }
  }
  return activeSubDs.length > 0 ? activeSubDs[activeSubDs.length - 1]!.id : undefined;
}

export function resolveLatestCurve3DFeatureId(store: WorkspaceStore): number | undefined {
  const sel = store.selectedEntity.value;
  if (sel && sel.handle.toUpperCase().startsWith('CURVE3D_') && typeof sel.objectId === 'number' && sel.objectId > 0) {
    return sel.objectId;
  }
  const curves =
    store.snapshot.value?.parametricDag.nodes.filter(
      (n) =>
        (n.type === 'SubD3DCurveFeature' ||
          n.type.toLowerCase().includes('3dcurve') ||
          n.type === 'surface.subd_3d_curve') &&
        n.status !== 'SUPPRESSED' &&
        n.status !== 'ROLLED_BACK'
    ) ?? [];
  return curves.length > 0 ? curves[curves.length - 1]!.id : undefined;
}

export function isSelectedSurfaceOrShell(store: WorkspaceStore): boolean {
  const snap = store.snapshot.value;
  const tcms = store.latestTcms.value;
  const sel = store.selectedEntity.value;
  const isSurfHandle = (handle: string): boolean => {
    const up = handle.toUpperCase();
    if (up.startsWith('SURF') || up.startsWith('SUBD:')) return true;
    const body = snap?.parametricDag.activeBodies.find((b) => b.bodyHandle.toUpperCase() === up);
    if (body?.isSurfaceShell) return true;
    if (tcms?.brep?.entities.some((e) => e.handle.toUpperCase() === up && (e.isSurfaceSubD || e.isSurfaceShell))) {
      return true;
    }
    return Boolean(
      body &&
        snap?.parametricDag.nodes.some(
          (n) => (n.type === 'SubDSurfaceFeature' || n.type.startsWith('surface.')) && n.name === body.name
        )
    );
  };
  if (sel) {
    const owner = sel.ownerHandle ?? sel.handle.split('.')[0] ?? sel.handle;
    if (isSurfHandle(owner)) return true;
    return false;
  }
  const active = snap?.parametricDag.activeBodies ?? [];
  if (active.length === 0) return false;
  const hasSurfaceShell = active.some((b) => isSurfHandle(b.bodyHandle));
  const hasPureSolidOrTube = active.some((b) => !isSurfHandle(b.bodyHandle) && !b.isSheetMetal);
  return hasSurfaceShell && !hasPureSolidOrTube;
}

export function buildSurfaceDomainOpTx(
  domainTypeId: SurfaceDomainOpId,
  name: string,
  params: ParamBagJson,
  intentSummary?: string
): CadTransactionJson {
  return {
    schemaVersion: 1,
    actor: 'UserCard',
    intentSummary: intentSummary ?? `${domainTypeId} (${name})`,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId, name, params }],
  };
}

export async function executeSurfaceDomainOp(
  store: WorkspaceStore,
  domainTypeId: SurfaceDomainOpId,
  name: string,
  params: ParamBagJson,
  stageOnly = false
): Promise<{ ok: boolean; error?: string }> {
  const tx = buildSurfaceDomainOpTx(domainTypeId, name, params);
  return stageOnly ? store.stageGhostTransaction(tx, false) : store.commitTransaction(tx, false);
}

export async function querySurfaceKeepOutCheck(
  store: WorkspaceStore,
  opts?: { readonly featureId?: number; readonly minClearanceMm?: number }
): Promise<{ ok: boolean; result?: SurfaceKeepOutCheckResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof opts?.featureId === 'number' && opts.featureId > 0) params.featureId = opts.featureId;
  if (typeof opts?.minClearanceMm === 'number' && Number.isFinite(opts.minClearanceMm)) {
    params.minClearanceMm = opts.minClearanceMm;
  }
  const resp = await store.router.call<SurfaceKeepOutCheckResult>('cad.surface_keepout_check', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to check Keep-Out clearance.' };
  }
  return { ok: true, result: resp.result };
}

export async function querySurfaceDeviationMap(
  store: WorkspaceStore,
  opts?: { readonly featureId?: number; readonly samplesPerFaceAxis?: number; readonly syntheticPreset?: string }
): Promise<{ ok: boolean; result?: SurfaceDeviationMapResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof opts?.featureId === 'number' && opts.featureId > 0) params.featureId = opts.featureId;
  if (typeof opts?.samplesPerFaceAxis === 'number' && opts.samplesPerFaceAxis >= 2) {
    params.samplesPerFaceAxis = Math.min(5, Math.trunc(opts.samplesPerFaceAxis));
  }
  if (opts?.syntheticPreset?.trim()) params.syntheticPreset = opts.syntheticPreset.trim();
  const resp = await store.router.call<SurfaceDeviationMapResult>('cad.surface_deviation_map', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to compute surface deviation map.' };
  }
  return { ok: true, result: resp.result };
}

export async function querySurfaceThickenCheck(
  store: WorkspaceStore,
  opts?: { readonly featureId?: number; readonly thicknessMm?: number; readonly inward?: boolean }
): Promise<{ ok: boolean; result?: SurfaceThickenCheckResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof opts?.featureId === 'number' && opts.featureId > 0) params.featureId = opts.featureId;
  if (typeof opts?.thicknessMm === 'number' && Number.isFinite(opts.thicknessMm)) params.thicknessMm = opts.thicknessMm;
  if (typeof opts?.inward === 'boolean') params.inward = opts.inward;
  const resp = await store.router.call<SurfaceThickenCheckResult>('cad.surface_thicken_check', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to run thicken diagnostic check.' };
  }
  return { ok: true, result: resp.result };
}

export interface ExportSurfaceStepOutcome {
  readonly ok: boolean;
  readonly result?: SurfaceExportStepResult;
  readonly byteLength: number;
  readonly hasIsoHeader: boolean;
  readonly error?: string;
}

export async function exportSurfaceStepDownload(
  store: WorkspaceStore,
  opts?: {
    readonly unit?: 'MM' | 'INCH';
    readonly activeBodiesOnly?: boolean;
    readonly validateBRep?: boolean;
    readonly allowSurfaceShells?: boolean;
    readonly fileName?: string;
    readonly triggerDownload?: boolean;
  }
): Promise<ExportSurfaceStepOutcome> {
  const resp = await store.router.call<SurfaceExportStepResult>('cad.surface_export_step', {
    unit: opts?.unit ?? 'MM',
    activeBodiesOnly: opts?.activeBodiesOnly ?? true,
    validateBRep: opts?.validateBRep ?? true,
    allowSurfaceShells: opts?.allowSurfaceShells ?? true,
    returnBinaryTcex: true,
    includeStepBase64: false,
  });
  if (resp.error || !resp.result?.ok) {
    const err = resp.error?.message ?? 'Surface STEP Q3 export failed.';
    store.statusBanner.value = `STEP Q3 Export Error: ${err}`;
    return { ok: false, byteLength: 0, hasIsoHeader: false, error: err };
  }
  let payloadBytes: Uint8Array | null = null;
  if (resp.binaryAttachment && resp.binaryAttachment.buffer.byteLength > 0) {
    const tcex = decodeTcexPacket(resp.binaryAttachment.buffer);
    payloadBytes = new Uint8Array(tcex.payload.byteLength);
    payloadBytes.set(tcex.payload);
  }
  const headerSlice = payloadBytes ? new TextDecoder().decode(payloadBytes.subarray(0, 64)) : '';
  const hasIsoHeader = headerSlice.includes('ISO-10303-21');
  if (payloadBytes && payloadBytes.byteLength > 0 && opts?.triggerDownload !== false && typeof document !== 'undefined') {
    const ab = payloadBytes.buffer.slice(payloadBytes.byteOffset, payloadBytes.byteOffset + payloadBytes.byteLength);
    triggerBrowserDownload(opts?.fileName ?? 'tubecad_surface_q3.step', 'application/step', ab);
  }
  const byteLength = payloadBytes?.byteLength ?? resp.result.byteLength;
  store.fsm.guidedPrompt.value = `Exported STEP Q3 (${byteLength.toLocaleString()} B · ${resp.result.exportedBodyCount} bodies · ${resp.result.exportedShellCount} shells · ${resp.result.quasiUniformSixPoleCount} 6-pole knots).`;
  return { ok: true, result: resp.result, byteLength, hasIsoHeader };
}
