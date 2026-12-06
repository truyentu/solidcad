// apps/web-lite/src/tools/ScanAndDatumTools.ts
// Tab 1 (Scan Prep), Tab 2 (Datum & Slice) & Tab 5 (3D Measure) Interactive Controllers (<= 450 lines).

import type { ParamBagJson, Vec3Tuple } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export interface FitPlaneQueryResult {
  readonly valid: boolean;
  readonly originWorld?: Vec3Tuple;
  readonly normalWorld?: Vec3Tuple;
  readonly rmsErrorMm?: number;
  readonly inlierCount?: number;
  readonly errorMessage?: string;
}

export interface FitCylinderQueryResult {
  readonly valid: boolean;
  readonly axisPointWorld?: Vec3Tuple;
  readonly axisDirWorld?: Vec3Tuple;
  readonly radiusMm?: number;
  readonly rmsErrorMm?: number;
  readonly inlierCount?: number;
}

export interface ExtractStudQueryResult {
  readonly valid: boolean;
  readonly basePointWorld?: Vec3Tuple;
  readonly axisDirWorld?: Vec3Tuple;
  readonly estimatedDiameterMm?: number;
  readonly suggestedMetricBolt?: string;
  readonly heightMm?: number;
}

function pvBool(val: boolean) {
  return { kind: 'Boolean' as const, val };
}
function pvLen(val: number) {
  return { kind: 'LengthMm' as const, val };
}
function pvInt(val: number) {
  return { kind: 'Integer' as const, val };
}
function pvVec3(v: Vec3Tuple) {
  return { kind: 'Vec3Mm' as const, val: [v[0], v[1], v[2]] };
}
function pvStr(val: string) {
  return { kind: 'String' as const, val };
}
function pvEnum(val: string) {
  return { kind: 'EnumChoice' as const, val, idx: 0 };
}

export async function queryExactStlRaycast(
  store: WorkspaceStore,
  rayOriginWorld: Vec3Tuple,
  rayDirWorld: Vec3Tuple
): Promise<{ valid: boolean; pointWorld?: Vec3Tuple; normalWorld?: Vec3Tuple }> {
  const resp = await store.router.call<{
    valid: boolean;
    hit?: boolean;
    originOrPointMm?: Vec3Tuple;
    normalOrAxis?: Vec3Tuple;
  }>('scan.query_analytic', {
    queryType: 'scan.raycast',
    seedPointWorld: [...rayOriginWorld],
    directionWorld: [...rayDirWorld],
  });
  if (!resp.result?.valid || resp.result.hit === false) return { valid: false };
  return {
    valid: true,
    pointWorld: resp.result.originOrPointMm,
    normalWorld: resp.result.normalOrAxis,
  };
}

export async function fitPlaneAtSeedAndPreview(
  store: WorkspaceStore,
  seedPointWorld: Vec3Tuple,
  searchRadiusMm = 35.0
): Promise<FitPlaneQueryResult> {
  const resp = await store.router.call<{
    valid: boolean;
    originOrPointMm?: Vec3Tuple;
    normalOrAxis?: Vec3Tuple;
    rmsErrorMm?: number;
    inlierCount?: number;
    errorCode?: string;
  }>('scan.query_analytic', {
    queryType: 'scan.fit_plane',
    seedPointWorld: [...seedPointWorld],
    radiusMm: searchRadiusMm,
  });

  const r = resp.result;
  if (resp.error || !r?.valid || !r.originOrPointMm || !r.normalOrAxis) {
    return { valid: false, errorMessage: resp.error?.message ?? r?.errorCode ?? 'Plane fit failed at seed.' };
  }

  await store.stageGhostTransaction({
    actor: 'UserCard',
    intentSummary: 'Preview Fitted Datum Plane',
    ops: [
      {
        op: 'CreateDatumPlaneOp',
        planeId: -1,
        name: 'ScanDatumPlane',
        plane: {
          kind: 'Plane3D',
          val: { origin: [...r.originOrPointMm], normal: [...r.normalOrAxis] },
        },
      },
    ],
  });

  return {
    valid: true,
    originWorld: r.originOrPointMm,
    normalWorld: r.normalOrAxis,
    rmsErrorMm: r.rmsErrorMm,
    inlierCount: r.inlierCount,
  };
}

export async function commitDatumPlane(
  store: WorkspaceStore,
  name: string,
  origin: Vec3Tuple,
  normal: Vec3Tuple
): Promise<boolean> {
  const res = await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: `Create Datum Plane ${name}`,
    ops: [
      {
        op: 'CreateDatumPlaneOp',
        planeId: -1,
        name,
        plane: {
          kind: 'Plane3D',
          val: { origin: [...origin], normal: [...normal] },
        },
      },
    ],
  });
  return res.ok;
}

export async function fitCylinderAxisAndCommit(
  store: WorkspaceStore,
  seedPointWorld: Vec3Tuple,
  searchRadiusMm = 30.0
): Promise<FitCylinderQueryResult> {
  const resp = await store.router.call<{
    valid: boolean;
    originOrPointMm?: Vec3Tuple;
    normalOrAxis?: Vec3Tuple;
    radiusMm?: number;
    rmsErrorMm?: number;
    inlierCount?: number;
  }>('scan.query_analytic', {
    queryType: 'scan.fit_cylinder',
    seedPointWorld: [...seedPointWorld],
    radiusMm: searchRadiusMm,
  });
  const r = resp.result;
  if (!r?.valid || !r.originOrPointMm || !r.normalOrAxis) {
    return { valid: false };
  }
  const p0 = r.originOrPointMm;
  const d = r.normalOrAxis;
  const p1: Vec3Tuple = [p0[0] - d[0] * 40, p0[1] - d[1] * 40, p0[2] - d[2] * 40];
  const p2: Vec3Tuple = [p0[0] + d[0] * 40, p0[1] + d[1] * 40, p0[2] + d[2] * 40];
  const params: ParamBagJson = {
    datumKind: pvEnum('Axis'),
    axisP1Mm: pvVec3(p1),
    axisP2Mm: pvVec3(p2),
    visible: pvBool(true),
  };
  await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: 'Extract Cylinder Datum Axis',
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId: 'scan.add_datum', name: 'CylAxis', params }],
  });
  return {
    valid: true,
    axisPointWorld: p0,
    axisDirWorld: d,
    radiusMm: r.radiusMm,
    rmsErrorMm: r.rmsErrorMm,
    inlierCount: r.inlierCount,
  };
}

export async function extractStudBoltAndCommit(
  store: WorkspaceStore,
  seedPointWorld: Vec3Tuple,
  searchRadiusMm = 25.0
): Promise<ExtractStudQueryResult> {
  const resp = await store.router.call<{
    valid: boolean;
    originOrPointMm?: Vec3Tuple;
    normalOrAxis?: Vec3Tuple;
    nominalDiaMm?: number;
    suggestedThread?: string;
    lengthMm?: number;
  }>('scan.query_analytic', {
    queryType: 'scan.extract_stud',
    seedPointWorld: [...seedPointWorld],
    radiusMm: searchRadiusMm,
  });
  const r = resp.result;
  if (!r?.valid || !r.originOrPointMm || !r.normalOrAxis) {
    return { valid: false };
  }
  const b = r.originOrPointMm;
  const d = r.normalOrAxis;
  const h = Math.max(25, r.lengthMm ?? 35);
  const tip: Vec3Tuple = [b[0] + d[0] * h, b[1] + d[1] * h, b[2] + d[2] * h];
  const label = r.suggestedThread ? `Stud_${r.suggestedThread}` : 'StudDatum';
  const params: ParamBagJson = {
    datumKind: pvEnum('PointAndAxis'),
    pointMm: pvVec3(b),
    axisP1Mm: pvVec3(b),
    axisP2Mm: pvVec3(tip),
    visible: pvBool(true),
  };
  await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: `Extract Stud (${label})`,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId: 'scan.add_datum', name: label, params }],
  });
  return {
    valid: true,
    basePointWorld: b,
    axisDirWorld: d,
    estimatedDiameterMm: r.nominalDiaMm,
    suggestedMetricBolt: r.suggestedThread,
    heightMm: r.lengthMm,
  };
}

export async function executeScanDomainCommand(
  store: WorkspaceStore,
  domainTypeId: string,
  name: string,
  rawParams: Record<string, unknown>,
  stageOnly = false
): Promise<boolean> {
  const bag: ParamBagJson = {};
  for (const [k, v] of Object.entries(rawParams)) {
    if (typeof v === 'boolean') bag[k] = pvBool(v);
    else if (typeof v === 'number') {
      bag[k] = k.toLowerCase().includes('triangles') || k.toLowerCase().includes('iterations') ? pvInt(v) : pvLen(v);
    } else if (typeof v === 'string') {
      bag[k] = k === 'datumKind' ? pvEnum(v) : pvStr(v);
    } else if (Array.isArray(v) && v.length === 3) {
      bag[k] = pvVec3([Number(v[0]), Number(v[1]), Number(v[2])]);
    }
  }

  const modifiesSlod =
    domainTypeId === 'scan.crop_box' ||
    domainTypeId === 'scan.clean_islands' ||
    domainTypeId === 'scan.set_transform' ||
    domainTypeId === 'scan.caliper_scale' ||
    domainTypeId === 'scan.align_321';

  const tx = {
    actor: 'UserCard' as const,
    intentSummary: name,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId, name, params: bag }],
  };

  if (stageOnly) {
    const res = await store.stageGhostTransaction(tx, modifiesSlod);
    return res.ok;
  }
  const res = await store.commitTransaction(tx, modifiesSlod);
  return res.ok;
}

export function computeMeasure3D(points: readonly Vec3Tuple[]): {
  summary: string;
  distanceMm?: number;
  dx?: number;
  dy?: number;
  dz?: number;
  angleDeg?: number;
  circleDiaMm?: number;
} {
  if (points.length < 2) {
    return { summary: 'Click Point 1 and Point 2 on any B-Rep Face, Edge, or STL Surface to measure.' };
  }
  const pA = points[0]!;
  const pB = points[1]!;
  const dx = pB[0] - pA[0];
  const dy = pB[1] - pA[1];
  const dz = pB[2] - pA[2];
  const dist = Math.hypot(dx, dy, dz);

  if (points.length === 2) {
    return {
      summary: `L = ${dist.toFixed(3)} mm  (ΔX=${dx.toFixed(2)}, ΔY=${dy.toFixed(2)}, ΔZ=${dz.toFixed(2)} mm) — Click a 3rd point for Angle / Ø Circle.`,
      distanceMm: dist,
      dx,
      dy,
      dz,
    };
  }

  const pC = points[2]!;
  const u = [pA[0] - pB[0], pA[1] - pB[1], pA[2] - pB[2]] as const;
  const v = [pC[0] - pB[0], pC[1] - pB[1], pC[2] - pB[2]] as const;
  const lu = Math.hypot(u[0], u[1], u[2]);
  const lv = Math.hypot(v[0], v[1], v[2]);
  const cosAng = lu > 1e-9 && lv > 1e-9 ? Math.max(-1, Math.min(1, (u[0] * v[0] + u[1] * v[1] + u[2] * v[2]) / (lu * lv))) : 1;
  const angleDeg = (Math.acos(cosAng) * 180) / Math.PI;

  // Circumcircle diameter through (pA, pB, pC): D = |AC| / sin(angleABC)
  const ac = Math.hypot(pC[0] - pA[0], pC[1] - pA[1], pC[2] - pA[2]);
  const sinB = Math.sqrt(Math.max(0, 1 - cosAng * cosAng));
  const circleDiaMm = sinB > 1e-4 ? ac / sinB : undefined;

  return {
    summary: `L12 = ${dist.toFixed(2)} mm | ∠ABC = ${angleDeg.toFixed(2)}°${circleDiaMm ? ` | 3-Pt Ø = ${circleDiaMm.toFixed(2)} mm` : ''}`,
    distanceMm: dist,
    dx,
    dy,
    dz,
    angleDeg,
    circleDiaMm,
  };
}
