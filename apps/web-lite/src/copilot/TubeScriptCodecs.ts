// apps/web-lite/src/copilot/TubeScriptCodecs.ts
// TubeScript Runtime Value Types, ParamValue JSON Codecs, Unit Quantity Parser & Positional/Keyword Binder (<= 450 lines).

import { evaluateParamExpression, type UnitDomain } from '../protocol/ParamExpressionEvaluator';
import { TubeScriptCompileError } from './TubeScriptLexer';

export interface TsTuple {
  readonly __tsKind: 'tuple';
  readonly items: readonly TsValue[];
}

export interface TsDict {
  readonly __tsKind: 'dict';
  readonly entries: Map<string, TsValue>;
}

export interface ObjectRefHandle {
  readonly __tsKind: 'ref';
  readonly kind: 'datum_plane' | 'sketch' | 'solid' | 'tube' | 'sheet' | 'surface';
  readonly symbolicId: number;
  readonly name: string;
}

export interface TsCallableTarget {
  readonly __tsKind: 'workspace' | 'sketch';
  invokeWhitelisted(method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): TsValue;
}

export type TsValue =
  | number
  | string
  | boolean
  | null
  | TsValue[]
  | TsTuple
  | TsDict
  | ObjectRefHandle
  | TsCallableTarget;

export function makeTsTuple(items: readonly TsValue[]): TsTuple {
  return { __tsKind: 'tuple', items };
}

export function makeTsDict(entries?: Map<string, TsValue>): TsDict {
  return { __tsKind: 'dict', entries: entries ?? new Map() };
}

export function isTsTuple(v: TsValue): v is TsTuple {
  return typeof v === 'object' && v !== null && !Array.isArray(v) && '__tsKind' in v && v.__tsKind === 'tuple';
}

export function isTsDict(v: TsValue): v is TsDict {
  return typeof v === 'object' && v !== null && !Array.isArray(v) && '__tsKind' in v && v.__tsKind === 'dict';
}

export function isObjectRef(v: TsValue): v is ObjectRefHandle {
  return typeof v === 'object' && v !== null && !Array.isArray(v) && '__tsKind' in v && v.__tsKind === 'ref';
}

export function isCallableTarget(v: TsValue): v is TsCallableTarget {
  return (
    typeof v === 'object' &&
    v !== null &&
    !Array.isArray(v) &&
    '__tsKind' in v &&
    (v.__tsKind === 'workspace' || v.__tsKind === 'sketch')
  );
}

export function asSequence(v: TsValue, label: string): readonly TsValue[] {
  if (Array.isArray(v)) return v;
  if (isTsTuple(v)) return v.items;
  throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: Expected list/tuple for ${label}.`);
}

export const CONSTRAINT_ORDINALS: Readonly<Record<string, number>> = {
  Coincident: 0, Fixed: 1, Horizontal: 2, Vertical: 3, Parallel: 4,
  Perpendicular: 5, Equal: 6, PointOnLine: 7, PointOnCircle: 8, Tangent: 9,
  Distance: 10, Angle: 11, Radius: 12, Diameter: 13,
};

export interface ArgSlot {
  readonly name: string;
  readonly hasDefault?: boolean;
  readonly defaultVal?: TsValue;
}

export function bindMethodArgs(
  methodName: string,
  slots: readonly ArgSlot[],
  args: readonly TsValue[],
  kwargs: ReadonlyMap<string, TsValue>
): Map<string, TsValue> {
  if (args.length > slots.length) {
    throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${methodName}() takes at most ${slots.length} positional argument(s), got ${args.length}.`);
  }
  const bound = new Map<string, TsValue>();
  const validNames = new Set(slots.map((s) => s.name));
  for (let i = 0; i < args.length; i++) bound.set(slots[i]!.name, args[i]!);
  for (const [k, v] of kwargs.entries()) {
    if (!validNames.has(k)) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${methodName}() got unexpected keyword argument '${k}'.`);
    if (bound.has(k)) throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${methodName}() got multiple values for argument '${k}'.`);
    bound.set(k, v);
  }
  for (const slot of slots) {
    if (!bound.has(slot.name)) {
      if (slot.hasDefault) bound.set(slot.name, slot.defaultVal ?? null);
      else throw new TubeScriptCompileError(`ERR_TUBESCRIPT_CALL: ${methodName}() missing required argument '${slot.name}'.`);
    }
  }
  return bound;
}

export function parseQuantity(val: TsValue, defaultUnit: UnitDomain = 'mm'): readonly [number, string | null] {
  if (typeof val === 'boolean') {
    throw new TubeScriptCompileError('ERR_TUBESCRIPT_TYPE: Boolean is not allowed for numeric/unit quantity.');
  }
  if (typeof val === 'number') {
    if (!Number.isFinite(val)) throw new TubeScriptCompileError('Non-finite numeric value in TubeScript.');
    return [val, null];
  }
  if (typeof val === 'string') {
    const res = evaluateParamExpression(val, defaultUnit);
    if (!res.ok || !Number.isFinite(res.value)) {
      throw new TubeScriptCompileError(`Invalid quantity expression '${val}': ${res.error ?? 'parse error'}`);
    }
    return [res.value, res.preservedExpr];
  }
  throw new TubeScriptCompileError(`Expected number or unit expression string, got ${typeof val}.`);
}

export function pyTruthyValue(v: TsValue): boolean {
  if (v === null || v === false) return false;
  if (typeof v === 'number') return v !== 0 && !Number.isNaN(v);
  if (typeof v === 'string') return v.length > 0;
  if (Array.isArray(v)) return v.length > 0;
  if (isTsTuple(v)) return v.items.length > 0;
  if (isTsDict(v)) return v.entries.size > 0;
  return true;
}

export function requireInt(v: TsValue, label: string): number {
  if (typeof v === 'number' && Number.isFinite(v)) return Math.trunc(v);
  if (typeof v === 'string' && /^-?\d+$/.test(v.trim())) return parseInt(v.trim(), 10);
  throw new TubeScriptCompileError(`Expected integer for ${label}.`);
}

export function requireStr(v: TsValue, label: string): string {
  if (typeof v === 'string') return v;
  if (typeof v === 'number' || typeof v === 'boolean') return String(v);
  throw new TubeScriptCompileError(`Expected string for ${label}.`);
}

export function pvLen(val: TsValue): Record<string, unknown> {
  const [num, expr] = parseQuantity(val, 'mm');
  return expr ? { kind: 'LengthMm', val: num, expr } : { kind: 'LengthMm', val: num };
}

export function pvAng(val: TsValue): Record<string, unknown> {
  const [num, expr] = parseQuantity(val, 'deg');
  return expr ? { kind: 'AngleDeg', val: num, expr } : { kind: 'AngleDeg', val: num };
}

export function pvInt(val: TsValue): Record<string, unknown> {
  return { kind: 'Integer', val: requireInt(val, 'Integer') };
}

export function pvBool(val: TsValue): Record<string, unknown> {
  return { kind: 'Boolean', val: pyTruthyValue(val) };
}

export function pvStr(val: TsValue): Record<string, unknown> {
  return { kind: 'String', val: requireStr(val, 'String') };
}

export function pvEnum(choice: TsValue, idx = 0): Record<string, unknown> {
  return { kind: 'EnumChoice', val: requireStr(choice, 'EnumChoice'), idx };
}

export function pvObjRef(ref: TsValue): Record<string, unknown> {
  if (isObjectRef(ref)) return { kind: 'ObjectIdRef', val: ref.symbolicId };
  if (typeof ref === 'string') return { kind: 'ObjectIdRef', val: ref.trim() };
  return { kind: 'ObjectIdRef', val: requireInt(ref, 'ObjectIdRef') };
}

export function pvObjList(items: TsValue): Record<string, unknown> {
  const seq = asSequence(items, 'ObjectIdList');
  return {
    kind: 'ObjectIdList',
    val: seq.map((it) => {
      if (isObjectRef(it)) return it.symbolicId;
      if (typeof it === 'string') return it.trim();
      return requireInt(it, 'ObjectIdList item');
    }),
  };
}

export function pvTopoHandle(handle: TsValue): Record<string, unknown> {
  return { kind: 'TopoRefSlot', val: requireStr(handle, 'TopoRefSlot').trim() };
}

export function pvTopoHandleList(handles: TsValue): Record<string, unknown> {
  const seq = asSequence(handles, 'TopoRefList');
  return { kind: 'TopoRefList', val: seq.map((h) => requireStr(h, 'handle').trim()) };
}

export function pvVec3(pt: TsValue): { kind: 'Vec3Mm'; val: [number, number, number] } {
  const seq = asSequence(pt, '3D point (x, y, z)');
  if (seq.length !== 3) throw new TubeScriptCompileError(`Expected 3D point (x, y, z), got length ${seq.length}.`);
  return {
    kind: 'Vec3Mm',
    val: [parseQuantity(seq[0]!, 'mm')[0], parseQuantity(seq[1]!, 'mm')[0], parseQuantity(seq[2]!, 'mm')[0]],
  };
}

export function pvVec3List(pts: TsValue): Record<string, unknown> {
  return { kind: 'Vec3ListMm', val: asSequence(pts, 'Vec3ListMm').map((p) => pvVec3(p).val) };
}

export function makePlaneJson(
  origin: TsValue = makeTsTuple([0, 0, 0]),
  normal: TsValue = makeTsTuple([0, 0, 1]),
  xAxis: TsValue = null
): Record<string, unknown> {
  const o = pvVec3(origin).val;
  let n = pvVec3(normal).val;
  const nLen = Math.hypot(n[0], n[1], n[2]);
  if (nLen <= 1e-12) throw new TubeScriptCompileError('Plane normal cannot be zero.');
  n = [n[0] / nLen, n[1] / nLen, n[2] / nLen];
  let x: [number, number, number];
  if (xAxis !== null) {
    x = pvVec3(xAxis).val;
  } else {
    const cand: [number, number, number] = Math.abs(n[0]) < 0.9 ? [1, 0, 0] : [0, 1, 0];
    const dot = cand[0] * n[0] + cand[1] * n[1] + cand[2] * n[2];
    x = [cand[0] - dot * n[0], cand[1] - dot * n[1], cand[2] - dot * n[2]];
  }
  const xLen = Math.max(1e-12, Math.hypot(x[0], x[1], x[2]));
  x = [x[0] / xLen, x[1] / xLen, x[2] / xLen];
  return { kind: 'Plane3D', val: { origin: o, normal: n, xAxis: x } };
}

export function parseNamedPlane(spec: TsValue): Record<string, unknown> {
  if (typeof spec === 'string') {
    const key = spec.trim().toUpperCase();
    if (key === 'XY' || key === 'FRONT') return makePlaneJson(makeTsTuple([0, 0, 0]), makeTsTuple([0, 0, 1]), makeTsTuple([1, 0, 0]));
    if (key === 'XZ' || key === 'TOP') return makePlaneJson(makeTsTuple([0, 0, 0]), makeTsTuple([0, 1, 0]), makeTsTuple([1, 0, 0]));
    if (key === 'YZ' || key === 'RIGHT') return makePlaneJson(makeTsTuple([0, 0, 0]), makeTsTuple([1, 0, 0]), makeTsTuple([0, 1, 0]));
    throw new TubeScriptCompileError(`Unknown standard plane '${spec}'.`);
  }
  if (isTsDict(spec) && spec.entries.has('origin') && spec.entries.has('normal')) {
    return makePlaneJson(spec.entries.get('origin')!, spec.entries.get('normal')!, spec.entries.get('x_axis') ?? spec.entries.get('xAxis') ?? null);
  }
  throw new TubeScriptCompileError('Invalid plane specification.');
}
