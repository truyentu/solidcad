// apps/web-lite/src/tools/SheetMetalTools.ts
// Sheet Metal Tool Service: 17+ sheet.* CadTransactions (Ghost + Commit), Convert Solid atomic suppress,
// Bend Table & DFM queries, Conflated Fold Sim (0-100%, 0 Undo), and 5-Layer DXF export (<= 450 lines).

import type {
  SheetBendTableResult,
  SheetDfmResult,
  SheetFoldPunchType,
  SheetFoldSimResult,
} from '../protocol/DomainExtensionTypes';
import type {
  CadContextSnapshotJson,
  CadTransactionJson,
  DagNodeJson,
  ParamBagJson,
  ParamValueJson,
} from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { exportSheetDxfDownload } from '../storage/FileImportExport';

export { exportSheetDxfDownload };

export const SHEET_METAL_DOMAIN_OP_IDS = [
  'sheet.set_rule',
  'sheet.base_flange',
  'sheet.edge_flange',
  'sheet.miter_flange',
  'sheet.hem',
  'sheet.jog',
  'sheet.sketched_bend',
  'sheet.normal_cut',
  'sheet.bend_notch',
  'sheet.laser_etch',
  'sheet.break_corner',
  'sheet.closed_corner',
  'sheet.welded_corner',
  'sheet.corner_relief',
  'sheet.tab_and_slot',
  'sheet.edit_bend',
  'sheet.convert_solid',
  'sheet.unfold_step',
] as const;

export type SheetMetalDomainOpId = (typeof SHEET_METAL_DOMAIN_OP_IDS)[number];

export const pvLen = (val: number, expr?: string): ParamValueJson => ({
  kind: 'LengthMm',
  val,
  ...(expr ? { expr } : {}),
});
export const pvAng = (val: number, expr?: string): ParamValueJson => ({
  kind: 'AngleDeg',
  val,
  ...(expr ? { expr } : {}),
});
export const pvInt = (val: number): ParamValueJson => ({ kind: 'Integer', val: Math.trunc(val) });
export const pvBool = (val: boolean): ParamValueJson => ({ kind: 'Boolean', val });
export const pvStr = (val: string): ParamValueJson => ({ kind: 'String', val });
export const pvObjRef = (val: number | string): ParamValueJson => ({ kind: 'ObjectIdRef', val });
export const pvObjList = (vals: readonly number[]): ParamValueJson => ({
  kind: 'ObjectIdList',
  val: vals.map((n) => Math.trunc(n)),
});
export const pvVec3List = (pts: readonly (readonly [number, number, number])[]): ParamValueJson => ({
  kind: 'Vec3ListMm',
  val: pts.map((p) => [p[0], p[1], p[2]]),
});

export function parseSheetPartId(raw: string | number | null | undefined): number | undefined {
  if (typeof raw === 'number') return Number.isFinite(raw) && raw > 0 ? Math.trunc(raw) : undefined;
  if (typeof raw !== 'string') return undefined;
  const s = raw.trim().replace(/^SM/i, '');
  if (!s) return undefined;
  const n = Number(s);
  return Number.isInteger(n) && n > 0 ? n : undefined;
}

export function parseEdgeIndexList(raw: string | readonly number[]): number[] {
  if (Array.isArray(raw)) {
    const out = raw.map((n) => Math.trunc(Number(n))).filter((n) => Number.isFinite(n) && n >= 0);
    return out.length > 0 ? out : [0];
  }
  const out = String(raw)
    .split(/[\s,;]+/)
    .map((s) => s.trim())
    .filter((s) => s.length > 0)
    .map((s) => Math.trunc(Number(s)))
    .filter((n) => Number.isFinite(n) && n >= 0);
  return out.length > 0 ? out : [0];
}

export function arrayBufferToBase64Ram(buffer: ArrayBuffer): string {
  const bytes = new Uint8Array(buffer);
  const chunkSize = 0x8000;
  const parts: string[] = [];
  for (let i = 0; i < bytes.length; i += chunkSize) {
    parts.push(String.fromCharCode(...bytes.subarray(i, i + chunkSize)));
  }
  return btoa(parts.join(''));
}

export function resolveDefaultSheetPartId(store: WorkspaceStore): number | undefined {
  const sel = store.selectedEntity.value;
  if (sel) {
    const fromOwner = parseSheetPartId(sel.ownerHandle);
    if (fromOwner) return fromOwner;
    if (sel.handle.toUpperCase().startsWith('SM')) {
      const fromHandle = parseSheetPartId(sel.handle.split('.')[0]);
      if (fromHandle) return fromHandle;
    }
  }
  const snap = store.snapshot.value;
  const smNodes = snap?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
  if (smNodes.length > 0) return smNodes[smNodes.length - 1]!.id;
  const smBody = snap?.parametricDag.activeBodies.find((b) => b.isSheetMetal || b.bodyHandle.startsWith('SM'));
  return parseSheetPartId(smBody?.bodyHandle);
}

function readNumericParamRef(node: DagNodeJson, key: string): number | undefined {
  const val = node.params?.[key]?.val;
  if (typeof val === 'number' && Number.isInteger(val) && val > 0) return val;
  if (typeof val === 'string') {
    const n = Number(val.trim().replace(/^Feature_/i, ''));
    if (Number.isInteger(n) && n > 0) return n;
  }
  return undefined;
}

const TARGET_BODY_MODIFIERS = new Set([
  'solid.cut_extrude', 'solid.cut_revolve', 'solid.hole_wizard',
  'solid.offset_face', 'solid.shell', 'solid.rib', 'solid.split_body',
]);

function getConsumedParentIds(node: DagNodeJson): number[] {
  const t = node.type;
  const out: number[] = [];
  const push = (id: number | undefined) => {
    if (typeof id === 'number' && id > 0 && !out.includes(id)) out.push(id);
  };
  if (t === 'solid.fillet' || t === 'solid.chamfer') push(readNumericParamRef(node, 'baseFeatureId'));
  else if (TARGET_BODY_MODIFIERS.has(t)) push(readNumericParamRef(node, 'targetBodyId'));
  else if (t === 'solid.transform_body' && !Boolean(node.params?.createCopy?.val)) push(readNumericParamRef(node, 'targetBodyId'));
  else if (t === 'solid.extrude' && Boolean(node.params?.mergeResult?.val)) push(readNumericParamRef(node, 'mergeTargetFeatureId'));
  else if (t === 'solid.pattern_3d' && (String(node.params?.scope?.val ?? '') === 'Features' || Boolean(node.params?.fuseWithParent?.val))) {
    push(readNumericParamRef(node, 'targetBodyId'));
  } else if (t === 'solid.boolean') {
    push(readNumericParamRef(node, 'firstShapeId'));
    if (!Boolean(node.params?.keepToolBodies?.val)) {
      push(readNumericParamRef(node, 'secondShapeId'));
      const extra = node.params?.extraToolFeatureIds?.val;
      if (Array.isArray(extra)) for (const item of extra) push(Math.trunc(Number(item)));
    }
  }
  return out;
}

export function resolveSourceSolidFeatureIds(
  snapshot: CadContextSnapshotJson | null,
  bodyHandleRaw: string
): number[] {
  if (!snapshot) return [];
  const trimmed = bodyHandleRaw.trim();
  const normHandle = /^B\d+$/i.test(trimmed) ? `B${trimmed.slice(1)}` : /^\d+$/.test(trimmed) ? `B${trimmed}` : trimmed;
  const numId = Number(trimmed.replace(/^(?:Feature_|B)/i, ''));
  const activeSolids = snapshot.parametricDag.nodes.filter(
    (n) => n.type.startsWith('solid.') && n.status !== 'SUPPRESSED' && n.status !== 'ROLLED_BACK'
  );
  if (activeSolids.length === 0) return [];

  const nodeById = new Map<number, DagNodeJson>(activeSolids.map((n) => [n.id, n]));
  const consumedIds = new Set<number>();
  for (const n of activeSolids) for (const pid of getConsumedParentIds(n)) consumedIds.add(pid);
  const activeOwnerNodes = activeSolids.filter((n) => !consumedIds.has(n.id));
  const activeSolidBodies = snapshot.parametricDag.activeBodies.filter(
    (b) => !b.isTubeMember && !b.isSheetMetal && !b.isSurfaceShell
  );
  const bodyIdx = activeSolidBodies.findIndex((b) => b.bodyHandle.toUpperCase() === normHandle.toUpperCase());
  const body = bodyIdx >= 0 ? activeSolidBodies[bodyIdx] : undefined;

  let ownerId: number | undefined;
  if (body) {
    const posNode = activeOwnerNodes[bodyIdx];
    if (posNode && (!body.name || posNode.name === body.name)) ownerId = posNode.id;
    else ownerId = activeOwnerNodes.find((n) => n.name === body.name)?.id;
    if (ownerId === undefined) {
      for (let i = activeSolids.length - 1; i >= 0; i--) {
        if (activeSolids[i]!.name === body.name) { ownerId = activeSolids[i]!.id; break; }
      }
    }
  }
  if (ownerId === undefined && Number.isInteger(numId) && numId > 0) ownerId = nodeById.get(numId)?.id;
  if (ownerId === undefined) ownerId = activeOwnerNodes[activeOwnerNodes.length - 1]?.id ?? activeSolids[activeSolids.length - 1]!.id;

  const chain: number[] = [];
  const visited = new Set<number>();
  const queue: number[] = [ownerId];
  while (queue.length > 0) {
    const cur = queue.shift()!;
    if (visited.has(cur)) continue;
    visited.add(cur);
    chain.push(cur);
    const node = nodeById.get(cur);
    if (!node) continue;
    for (const pid of getConsumedParentIds(node)) {
      if (nodeById.has(pid) && !visited.has(pid)) queue.push(pid);
    }
  }
  return chain;
}

export function resolveSourceSolidFeatureId(
  snapshot: CadContextSnapshotJson | null,
  bodyHandleRaw: string
): number | undefined {
  return resolveSourceSolidFeatureIds(snapshot, bodyHandleRaw)[0];
}

export function buildSheetDomainOpTx(
  domainTypeId: SheetMetalDomainOpId,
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

export interface ConvertSolidToSheetSpec {
  readonly bodyId: string;
  readonly name?: string;
  readonly ruleId?: string;
  readonly thicknessMm: number;
  readonly insideRadiusMm: number;
  readonly ripGapMm: number;
  readonly fixedFaceIndex?: number;
  readonly keepOriginalBody: boolean;
}

export function buildConvertSolidTx(
  spec: ConvertSolidToSheetSpec,
  sourceFeatureIds?: number | readonly number[]
): CadTransactionJson {
  const rawBody = spec.bodyId.trim() || 'B1';
  const bodyRef = /^\d+$/.test(rawBody) ? `B${rawBody}` : rawBody;
  const params: ParamBagJson = {
    bodyId: pvObjRef(bodyRef),
    thicknessMm: pvLen(spec.thicknessMm),
    insideRadiusMm: pvLen(spec.insideRadiusMm),
    ripGapMm: pvLen(spec.ripGapMm),
    keepOriginalBody: pvBool(spec.keepOriginalBody),
  };
  if (spec.ruleId) params.ruleId = pvStr(spec.ruleId);
  if (typeof spec.fixedFaceIndex === 'number' && Number.isInteger(spec.fixedFaceIndex) && spec.fixedFaceIndex >= 0) {
    params.fixedFaceIndex = pvInt(spec.fixedFaceIndex);
  }
  const ops: Record<string, unknown>[] = [
    {
      op: 'WorkspaceDomainOp',
      domainTypeId: 'sheet.convert_solid',
      name: spec.name?.trim() || 'ConvertedSheet',
      params,
    },
  ];
  const ids =
    typeof sourceFeatureIds === 'number'
      ? sourceFeatureIds > 0
        ? [sourceFeatureIds]
        : []
      : (sourceFeatureIds ?? []).filter((id) => Number.isInteger(id) && id > 0);
  if (!spec.keepOriginalBody) {
    for (const fid of ids) {
      ops.push({
        op: 'SetSuppressedOp',
        featureId: fid,
        beforeSuppressed: false,
        afterSuppressed: true,
      });
    }
  }
  return {
    schemaVersion: 1,
    actor: 'UserCard',
    intentSummary: `Convert Solid ${bodyRef} to Sheet Metal${spec.keepOriginalBody ? '' : ' (Suppress Solid)'}`,
    ops,
  };
}

export async function executeSheetDomainOp(
  store: WorkspaceStore,
  domainTypeId: SheetMetalDomainOpId,
  name: string,
  params: ParamBagJson,
  stageOnly = false
): Promise<{ ok: boolean; error?: string }> {
  const tx = buildSheetDomainOpTx(domainTypeId, name, params);
  return stageOnly ? store.stageGhostTransaction(tx, false) : store.commitTransaction(tx, false);
}

export async function executeConvertSolidToSheet(
  store: WorkspaceStore,
  spec: ConvertSolidToSheetSpec,
  stageOnly = false
): Promise<{ ok: boolean; error?: string }> {
  const srcFeatIds = spec.keepOriginalBody
    ? []
    : resolveSourceSolidFeatureIds(store.snapshot.value, spec.bodyId);
  const tx = buildConvertSolidTx(spec, srcFeatIds);
  return stageOnly ? store.stageGhostTransaction(tx, false) : store.commitTransaction(tx, false);
}

export async function editSheetBendInline(
  store: WorkspaceStore,
  spec: {
    readonly partId?: number;
    readonly bendId: number;
    readonly insideRadiusMm?: number;
    readonly kFactor?: number;
    readonly sequenceOrder?: number;
  }
): Promise<{ ok: boolean; error?: string }> {
  const params: ParamBagJson = { bendId: pvInt(spec.bendId) };
  if (typeof spec.partId === 'number' && spec.partId > 0) params.partId = pvObjRef(spec.partId);
  if (typeof spec.insideRadiusMm === 'number' && Number.isFinite(spec.insideRadiusMm)) {
    params.insideRadiusMm = pvLen(spec.insideRadiusMm);
  }
  if (typeof spec.kFactor === 'number' && Number.isFinite(spec.kFactor)) {
    params.kFactor = pvLen(spec.kFactor);
  }
  if (typeof spec.sequenceOrder === 'number' && Number.isInteger(spec.sequenceOrder) && spec.sequenceOrder > 0) {
    params.sequenceOrder = pvInt(spec.sequenceOrder);
  }
  return executeSheetDomainOp(store, 'sheet.edit_bend', `EditBend_${spec.bendId}`, params, false);
}

export async function querySheetBendTable(
  store: WorkspaceStore,
  partId?: number,
  includeCsv = true,
  commitToStore = true
): Promise<{ ok: boolean; result?: SheetBendTableResult; error?: string }> {
  const params: Record<string, unknown> = { includeCsv };
  if (typeof partId === 'number' && partId > 0) params.partId = partId;
  const resp = await store.router.call<SheetBendTableResult>('cad.sheet_bend_table', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to query sheet metal bend table.' };
  }
  if (commitToStore) store.domainUi.lastBendTable.value = resp.result;
  return { ok: true, result: resp.result };
}

export async function querySheetDfm(
  store: WorkspaceStore,
  partId?: number,
  commitToStore = true
): Promise<{ ok: boolean; result?: SheetDfmResult; error?: string }> {
  const params: Record<string, unknown> = {};
  if (typeof partId === 'number' && partId > 0) params.partId = partId;
  const resp = await store.router.call<SheetDfmResult>('cad.sheet_dfm', params);
  if (resp.error || !resp.result?.ok) {
    return { ok: false, error: resp.error?.message ?? 'Failed to query press-brake DFM.' };
  }
  if (commitToStore) store.domainUi.lastSheetDfm.value = resp.result;
  return { ok: true, result: resp.result };
}

export async function runSheetFoldSim(
  store: WorkspaceStore,
  opts: {
    readonly partId?: number | null;
    readonly progress01: number;
    readonly punchType: SheetFoldPunchType;
    readonly checkPunchCollision?: boolean;
    readonly returnSceneTcms?: boolean;
  }
): Promise<{ ok: boolean; conflated?: boolean; result?: SheetFoldSimResult; error?: string }> {
  if (typeof opts.progress01 !== 'number' || !Number.isFinite(opts.progress01)) {
    return { ok: false, error: 'ERR_SM_INVALID_PARAM: progress01 must be a finite number.' };
  }
  const punchType: SheetFoldPunchType = opts.punchType === 'Straight' ? 'Straight' : 'Gooseneck';
  const clamped = Math.max(0, Math.min(1, opts.progress01));
  const params: Record<string, unknown> = {
    progress01: clamped,
    punchType,
    checkPunchCollision: opts.checkPunchCollision ?? true,
    returnSceneTcms: opts.returnSceneTcms ?? true,
  };
  if (typeof opts.partId === 'number' && opts.partId > 0) {
    params.partId = opts.partId;
  }

  const sessionEpoch = store.domainUi.foldSimSessionEpoch;
  const resp = await store.router.callConflatedDrag<SheetFoldSimResult>(
    'sheet-fold-sim',
    'cad.sheet_fold_sim',
    params
  );
  if (resp === null) return { ok: true, conflated: true };
  if (
    !store.domainUi.sheetFoldSim.value.open ||
    store.domainUi.foldSimSessionEpoch !== sessionEpoch ||
    store.activeCopilotGhost.value !== null
  ) {
    return { ok: true, conflated: true };
  }
  if (resp.error || !resp.result?.ok) {
    const err = resp.error?.message ?? 'Fold simulation failed.';
    store.domainUi.updateFoldSim({ error: err, playing: false });
    return { ok: false, error: err };
  }

  if (resp.binaryAttachment) {
    store.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
  }
  store.domainUi.updateFoldSim({
    partId: resp.result.partId,
    progress01: resp.result.progress01,
    punchType,
    lastResult: resp.result,
    error: null,
  });
  return { ok: true, result: resp.result };
}

export async function closeSheetFoldSimAndRestoreScene(store: WorkspaceStore): Promise<void> {
  store.domainUi.closeFoldSimState();
  const epochAtClose = store.domainUi.foldSimSessionEpoch;
  const tess = await store.router.call('workspace.tessellate_scene', { includeStlLod: false });
  if (
    tess.binaryAttachment &&
    store.domainUi.foldSimSessionEpoch === epochAtClose &&
    !store.domainUi.sheetFoldSim.value.open &&
    store.activeCopilotGhost.value === null
  ) {
    store.ingestTcmsBuffer(tess.binaryAttachment.buffer, false);
  }
}
