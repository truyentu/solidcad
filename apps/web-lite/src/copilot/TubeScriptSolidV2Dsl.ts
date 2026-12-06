// apps/web-lite/src/copilot/TubeScriptSolidV2Dsl.ts
// AI Co-Pilot v2 Solid 3D DSL ops (combine, mirror_3d, move_copy & Stage B-2/B-3 extensions) in 1:1 lockstep with Python (<= 450 lines).

import {
  asSequence,
  bindMethodArgs,
  isObjectRef,
  makeTsTuple,
  parseNamedPlane,
  parseQuantity,
  pvAng,
  pvBool,
  pvEnum,
  pvInt,
  pvLen,
  pvObjList,
  pvObjRef,
  pvStr,
  pvTopoHandle,
  pvTopoHandleList,
  pvVec3,
  pyTruthyValue,
  requireInt,
  requireStr,
  type ObjectRefHandle,
  type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptCompileError } from './TubeScriptLexer';

export interface SolidV2OpSink {
  allocSym(): number;
  ref(kind: ObjectRefHandle['kind'], symbolicId: number, name: string): ObjectRefHandle;
  setLastSolid(h: ObjectRefHandle): void;
  readonly ops: Record<string, unknown>[];
}

const PT0 = makeTsTuple([0, 0, 0]);
const Y_POS = makeTsTuple([0, 1, 0]);

export function isFaceHandleStr(val: TsValue): boolean {
  if (typeof val !== 'string') return false;
  const s = val.trim();
  const up = s.toUpperCase();
  return s.includes('.') && (up.startsWith('B') || up.startsWith('T'));
}

function normalizeBooleanOp(op: TsValue): string {
  const k = requireStr(op, 'operation').trim().toLowerCase();
  if (k === 'cut' || k === 'subtract' || k === 'difference' || k === 'sub') return 'Cut';
  if (k === 'intersect' || k === 'intersection' || k === 'common') return 'Intersection';
  return 'Union';
}

export function attachExtrudeTargetBody(params: Record<string, unknown>, targetBody: TsValue): void {
  if (targetBody === null) return;
  if (isObjectRef(targetBody) && targetBody.kind === 'tube') {
    params.upToBodyTubeId = pvObjRef(targetBody);
  } else if (typeof targetBody === 'string') {
    params.upToBodyHandle = pvStr(targetBody.trim());
  } else {
    params.upToBodyHandle = pvStr(`B${requireInt(targetBody, 'target_body')}`);
  }
}

export function invokeSolidV2DslMethod(
  sink: SolidV2OpSink,
  method: string,
  args: readonly TsValue[],
  kwargs: ReadonlyMap<string, TsValue>
): TsValue | undefined {
  if (method === 'combine') {
    const b = bindMethodArgs('combine', [
      { name: 'base' }, { name: 'tools' },
      { name: 'operation', hasDefault: true, defaultVal: 'Union' },
      { name: 'keep_tools', hasDefault: true, defaultVal: false },
      { name: 'name', hasDefault: true, defaultVal: 'Combine' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const rawTools = b.get('tools')!;
    const toolList: TsValue[] = Array.isArray(rawTools) || (typeof rawTools === 'object' && rawTools !== null && '__tsKind' in rawTools && rawTools.__tsKind === 'tuple')
      ? [...asSequence(rawTools, 'tools')]
      : [rawTools];
    const solidTools: TsValue[] = [];
    const tubeSymIds: TsValue[] = [];
    const tubeHandles: string[] = [];
    for (const t of toolList) {
      if (isObjectRef(t) && t.kind === 'tube') tubeSymIds.push(t);
      else if (typeof t === 'string' && /^T\d+$/i.test(t.trim())) tubeSymIds.push(Number.parseInt(t.trim().slice(1), 10));
      else if (typeof t === 'string' && t.trim().toUpperCase().startsWith('T')) tubeHandles.push(t.trim());
      else solidTools.push(t);
    }
    const params: Record<string, unknown> = {
      firstShapeId: pvObjRef(b.get('base')!),
      booleanType: pvEnum(normalizeBooleanOp(b.get('operation')!)),
      keepToolBodies: pvBool(b.get('keep_tools')!),
    };
    if (solidTools.length > 0) {
      params.secondShapeId = pvObjRef(solidTools[0]!);
      if (solidTools.length > 1) params.extraToolFeatureIds = pvObjList(solidTools.slice(1));
    }
    if (tubeSymIds.length > 0) params.externalTubeMemberIds = pvObjList(tubeSymIds);
    if (tubeHandles.length > 0) params.externalToolHandles = pvTopoHandleList(tubeHandles);
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.boolean', name, params });
    const h = sink.ref('solid', sid, name);
    sink.setLastSolid(h);
    return h;
  }

  if (method === 'mirror_3d') {
    const b = bindMethodArgs('mirror_3d', [
      { name: 'target_body', hasDefault: true, defaultVal: 'B1' },
      { name: 'plane', hasDefault: true, defaultVal: 'YZ' },
      { name: 'merge', hasDefault: true, defaultVal: false },
      { name: 'scope', hasDefault: true, defaultVal: 'Bodies' },
      { name: 'features', hasDefault: true, defaultVal: null },
      { name: 'name', hasDefault: true, defaultVal: 'Mirror3D' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const planeVal = b.get('plane')!;
    const params: Record<string, unknown> = {
      targetBodyId: pvObjRef(b.get('target_body')!),
      mode: pvEnum('Mirror'),
      fuseWithParent: pvBool(b.get('merge')!),
    };
    if (isFaceHandleStr(planeVal)) {
      params.mirrorPlane = parseNamedPlane('YZ');
      params.mirrorFaceRef = pvTopoHandle(planeVal);
    } else {
      params.mirrorPlane = parseNamedPlane(planeVal);
    }
    const scope = requireStr(b.get('scope')!, 'scope');
    if (scope !== 'Bodies') params.scope = pvEnum(scope);
    if (pyTruthyValue(b.get('features')!)) params.seedFeatureIds = pvObjList(b.get('features')!);
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.pattern_3d', name, params });
    const h = sink.ref('solid', sid, name);
    sink.setLastSolid(h);
    return h;
  }

  if (method === 'move_copy') {
    const b = bindMethodArgs('move_copy', [
      { name: 'target_body', hasDefault: true, defaultVal: 'B1' },
      { name: 'translate', hasDefault: true, defaultVal: PT0 },
      { name: 'rotate', hasDefault: true, defaultVal: PT0 },
      { name: 'pivot', hasDefault: true, defaultVal: null },
      { name: 'copy', hasDefault: true, defaultVal: false },
      { name: 'copy_count', hasDefault: true, defaultVal: 1 },
      { name: 'from_point', hasDefault: true, defaultVal: null },
      { name: 'to_point', hasDefault: true, defaultVal: null },
      { name: 'from_face', hasDefault: true, defaultVal: null },
      { name: 'to_face', hasDefault: true, defaultVal: null },
      { name: 'align_flip', hasDefault: true, defaultVal: false },
      { name: 'name', hasDefault: true, defaultVal: 'MoveCopy' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const effCount = Math.max(1, requireInt(b.get('copy_count')!, 'copy_count'));
    const params: Record<string, unknown> = {
      targetBodyId: pvObjRef(b.get('target_body')!),
      translateMm: pvVec3(b.get('translate')!),
      rotateDeg: pvVec3(b.get('rotate')!),
      copyBody: pvBool(pyTruthyValue(b.get('copy')!) || effCount > 1),
      copyCount: pvInt(effCount),
    };
    if (b.get('pivot') !== null) params.pivotMm = pvVec3(b.get('pivot')!);
    if (b.get('from_point') !== null && b.get('to_point') !== null) {
      params.fromPoint = pvVec3(b.get('from_point')!);
      params.toPoint = pvVec3(b.get('to_point')!);
      params.pointToPointEnabled = pvBool(true);
    }
    if (b.get('from_face') !== null && b.get('to_face') !== null) {
      params.fromFaceRef = pvTopoHandle(b.get('from_face')!);
      params.toFaceRef = pvTopoHandle(b.get('to_face')!);
      params.alignEnabled = pvBool(true);
      params.alignFlip = pvBool(b.get('align_flip')!);
    }
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.transform_body', name, params });
    const h = sink.ref('solid', sid, name);
    sink.setLastSolid(h);
    return h;
  }

  return undefined;
}

export function applyOffsetFaceV2(
  faceVal: TsValue,
  extraFacesVal: TsValue,
  params: Record<string, unknown>
): void {
  const isSeq = Array.isArray(faceVal) || (typeof faceVal === 'object' && faceVal !== null && '__tsKind' in faceVal && faceVal.__tsKind === 'tuple');
  const extras: TsValue[] = pyTruthyValue(extraFacesVal) ? [...asSequence(extraFacesVal, 'extra_faces')] : [];
  if (isSeq) {
    const seq = asSequence(faceVal, 'face');
    if (seq.length === 0) throw new TubeScriptCompileError('offset_face requires at least one face handle.');
    params.faceRef = pvTopoHandle(seq[0]!);
    const combined = [...seq.slice(1), ...extras];
    if (combined.length > 0) params.extraFaceRefs = pvTopoHandleList(combined);
  } else {
    params.faceRef = pvTopoHandle(faceVal);
    if (extras.length > 0) params.extraFaceRefs = pvTopoHandleList(extras);
  }
}

export function applyPattern3dV2(b: Map<string, TsValue>, params: Record<string, unknown>): void {
  const mp = b.get('mirror_plane')!;
  if (isFaceHandleStr(mp)) params.mirrorFaceRef = pvTopoHandle(mp);
  if (b.get('axis_origin') !== null) params.axisOrigin = pvVec3(b.get('axis_origin')!);
  if (b.get('axis_dir') !== null) params.axisDirection = pvVec3(b.get('axis_dir')!);
  if (b.get('axis_ref') !== null) params.axisTopoRef = pvTopoHandle(b.get('axis_ref')!);
  const modeStr = requireStr(b.get('mode')!, 'mode');
  const totAng = parseQuantity(b.get('total_angle')!, 'deg')[0];
  if (modeStr === 'Circular' || Math.abs(totAng - 360.0) > 1e-9) params.totalAngleDeg = pvAng(b.get('total_angle')!);
  const eqSp = pyTruthyValue(b.get('equal_spacing')!);
  if (modeStr === 'Circular' || !eqSp) params.equalSpacing = pvBool(eqSp);
  if (pyTruthyValue(b.get('dir2_enabled')!)) {
    params.dir2Enabled = pvBool(true);
    params.linearDirection2 = pvVec3(b.get('dir2_direction')! !== null ? b.get('dir2_direction')! : Y_POS);
    params.linearSpacing2Mm = pvLen(b.get('dir2_spacing')!);
    params.count2 = pvInt(b.get('dir2_count')!);
  }
  if (pyTruthyValue(b.get('skip_indices')!)) params.skippedIndices = pvObjList(b.get('skip_indices')!);
  const scope = requireStr(b.get('scope')!, 'scope');
  if (scope !== 'Bodies') params.scope = pvEnum(scope);
  if (pyTruthyValue(b.get('features')!)) params.seedFeatureIds = pvObjList(b.get('features')!);
}
