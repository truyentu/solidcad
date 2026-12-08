// apps/web-lite/src/copilot/TubeScriptWorkspaceDsl.ts
// WorkspaceDslContext (Datum, Scan, Sketch, 13 Solid + 7 Tube DSL methods) & compileTubeScript() entry point (<= 450 lines).

import type { CadTransactionJson } from '../protocol/KernelTypes';
import {
  bindMethodArgs,
  isObjectRef,
  isTsDict,
  makePlaneJson,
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
  pvTopoHandleList,
  pvVec3,
  pvVec3List,
  pyTruthyValue,
  requireStr,
  type ObjectRefHandle,
  type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptInterpreter, type IWorkspaceDslHost } from './TubeScriptInterpreter';
import { TubeScriptCompileError } from './TubeScriptLexer';
import { parseTubeScriptAst } from './TubeScriptParser';
import { SketchBuilder } from './TubeScriptSketchDsl';
import { invokeSolidV2DslMethod, applyOffsetFaceV2, applyPattern3dV2, attachExtrudeTargetBody, isFaceHandleStr } from './TubeScriptSolidV2Dsl';
import { invokeSheetDslMethod, SHEET_METAL_DSL_METHODS } from './TubeScriptSheetDsl';
import {
  invokeSurfaceDslMethod,
  SURFACE_DSL_METHODS,
  SURFACE_WAVE2_DSL_METHODS,
  type SurfaceSoftWarning,
} from './TubeScriptSurfaceDsl';
import { invokeTubeDslMethod } from './TubeScriptTubeDsl';

export { type SurfaceSoftWarning, WEBLITE_SOFT_FACE_LIMIT, WEBLITE_SOFT_LOD_L2_QUAD_LIMIT } from './TubeScriptSurfaceDsl';

export const WORKSPACE_WHITELIST = new Set<string>([
  'datum_plane', 'crop_scan', 'align_scan',
  'extrude', 'cut_extrude', 'revolve', 'fillet', 'chamfer',
  'hole_wizard', 'shell', 'offset_face', 'rib', 'sweep',
  'loft', 'split_body', 'pattern_3d',
  'combine', 'mirror_3d', 'move_copy',
  'bent_tube', 'cut_weld_tube', 'notch', 'auto_notch_all',
  'mirror_tube', 'corner_gusset', 'end_cap',
  'sketch_chain_tubes', 'tab_and_slot', 'welding_jig',
  ...SHEET_METAL_DSL_METHODS,
  ...SURFACE_DSL_METHODS,
  ...SURFACE_WAVE2_DSL_METHODS,
]);

const PT0 = makeTsTuple([0, 0, 0]);
const Z_POS = makeTsTuple([0, 0, 1]);
const Z_NEG = makeTsTuple([0, 0, -1]);
const X_POS = makeTsTuple([1, 0, 0]);

export class WorkspaceDslContext implements IWorkspaceDslHost {
  readonly __tsKind = 'workspace' as const;
  readonly whitelistedMethods = WORKSPACE_WHITELIST;
  readonly ops: Record<string, unknown>[] = [];
  readonly softWarnings: SurfaceSoftWarning[] = [];
  readonly surfaceQuadEstimates = new Map<number, number>();
  private nextSymId = -101;
  private readonly datumNames = new Map<string, ObjectRefHandle>();
  private lastSolidHandle: ObjectRefHandle | null = null;
  private readonly sketchSupportInfo = new Map<number, readonly [string, boolean]>();

  constructor(public readonly intentSummary = 'TubeScript Macro') {}

  allocSym(): number {
    const sid = this.nextSymId;
    this.nextSymId -= 1;
    return sid;
  }

  ref(kind: ObjectRefHandle['kind'], symbolicId: number, name: string): ObjectRefHandle {
    return { __tsKind: 'ref', kind, symbolicId, name };
  }

  setLastSolid(h: ObjectRefHandle): void {
    this.lastSolidHandle = h;
  }

  createSketchBuilderFromArgs(
    args: readonly TsValue[],
    kwargs: ReadonlyMap<string, TsValue>
  ): readonly [SketchBuilder, ObjectRefHandle] {
    const b = bindMethodArgs('sketch', [
      { name: 'support', hasDefault: true, defaultVal: 'XY' },
      { name: 'name', hasDefault: true, defaultVal: '' },
      { name: 'flip_normal', hasDefault: true, defaultVal: false },
    ], args, kwargs);
    const support = b.get('support')!;
    const rawName = requireStr(b.get('name')!, 'name');
    const flipNormal = pyTruthyValue(b.get('flip_normal')!);
    const sid = this.allocSym();
    const skName = rawName || `Sketch_${Math.abs(sid)}`;
    let supportKind = 'Plane';
    let planePv = makePlaneJson(PT0, Z_POS, X_POS);
    let refId = 0; let refName = ''; let faceHandle = '';

    if (isObjectRef(support) && support.kind === 'datum_plane') {
      supportKind = 'ReferencePlane'; refId = support.symbolicId; refName = support.name;
    } else if (typeof support === 'string') {
      const s = support.trim();
      const up = s.toUpperCase();
      if (s.includes('.') && up.startsWith('B')) { supportKind = 'SolidFace'; faceHandle = s; }
      else if (this.datumNames.has(s)) { supportKind = 'ReferencePlane'; refId = this.datumNames.get(s)!.symbolicId; refName = s; }
      else if (s.startsWith('DatumPlane_')) { supportKind = 'ReferencePlane'; refName = s; }
      else if (up === 'XY' || up === 'XZ' || up === 'YZ' || up === 'FRONT' || up === 'TOP' || up === 'RIGHT') {
        supportKind = 'Plane'; planePv = parseNamedPlane(s);
      } else { supportKind = 'ReferencePlane'; refName = s; }
    } else if (isTsDict(support)) {
      planePv = parseNamedPlane(support);
    }

    const builder = new SketchBuilder(sid, skName, supportKind, planePv, refId, refName, faceHandle, flipNormal);
    this.sketchSupportInfo.set(sid, [supportKind, flipNormal]);
    return [builder, this.ref('sketch', sid, skName)];
  }

  invokeWhitelisted(method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): TsValue {
    const sheetRes = invokeSheetDslMethod(this, method, args, kwargs);
    if (sheetRes !== undefined) return sheetRes;
    const surfRes = invokeSurfaceDslMethod(this, method, args, kwargs);
    if (surfRes !== undefined) return surfRes;
    const tubeRes = invokeTubeDslMethod(this, method, args, kwargs);
    if (tubeRes !== undefined) return tubeRes;
    const solidV2Res = invokeSolidV2DslMethod(this, method, args, kwargs);
    if (solidV2Res !== undefined) return solidV2Res;
    switch (method) {
      case 'datum_plane': return this.datumPlane(args, kwargs);
      case 'crop_scan': return this.cropScan(args, kwargs);
      case 'align_scan': return this.alignScan(args, kwargs);
      case 'extrude': return this.extrude(args, kwargs);
      case 'cut_extrude': return this.cutExtrude(args, kwargs);
      case 'revolve': return this.revolve(args, kwargs);
      case 'fillet': return this.fillet(args, kwargs);
      case 'chamfer': return this.chamfer(args, kwargs);
      case 'hole_wizard': return this.holeWizard(args, kwargs);
      case 'shell': return this.shell(args, kwargs);
      case 'offset_face': return this.offsetFace(args, kwargs);
      case 'rib': return this.rib(args, kwargs);
      case 'sweep': return this.sweep(args, kwargs);
      case 'loft': return this.loft(args, kwargs);
      case 'split_body': return this.splitBody(args, kwargs);
      case 'pattern_3d': return this.pattern3d(args, kwargs);
      default: throw new TubeScriptCompileError(`Unknown workspace method '${method}'.`);
    }
  }

  private datumPlane(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('datum_plane', [
      { name: 'name', hasDefault: true, defaultVal: '' }, { name: 'origin', hasDefault: true, defaultVal: PT0 },
      { name: 'normal', hasDefault: true, defaultVal: Z_POS }, { name: 'x_axis', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym();
    const plName = requireStr(b.get('name')!, 'name').trim() || `DatumPlane_${Math.abs(sid)}`;
    const h = this.ref('datum_plane', sid, plName);
    this.datumNames.set(plName, h);
    this.ops.push({ op: 'CreateDatumPlaneOp', planeId: sid, name: plName, plane: makePlaneJson(b.get('origin')!, b.get('normal')!, b.get('x_axis')!) });
    return h;
  }

  private cropScan(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): null {
    const b = bindMethodArgs('crop_scan', [{ name: 'min_pt' }, { name: 'max_pt' }, { name: 'active', hasDefault: true, defaultVal: true }], args, kwargs);
    this.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'scan.crop_box', name: 'CropScan', params: { minMm: pvVec3(b.get('min_pt')!), maxMm: pvVec3(b.get('max_pt')!), active: pvBool(b.get('active')!) } });
    return null;
  }

  private alignScan(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): null {
    const b = bindMethodArgs('align_scan', [{ name: 'translation', hasDefault: true, defaultVal: PT0 }, { name: 'scale', hasDefault: true, defaultVal: 1.0 }], args, kwargs);
    this.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'scan.set_transform', name: 'AlignScan', params: { translationMm: pvVec3(b.get('translation')!), scale: pvLen(b.get('scale')!) } });
    return null;
  }

  private extrude(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('extrude', [
      { name: 'sketch' }, { name: 'depth', hasDefault: true, defaultVal: 10.0 },
      { name: 'mode', hasDefault: true, defaultVal: 'Normal' }, { name: 'depth2', hasDefault: true, defaultVal: 0.0 },
      { name: 'weld_gap', hasDefault: true, defaultVal: 0.0 }, { name: 'from_offset', hasDefault: true, defaultVal: 0.0 },
      { name: 'merge', hasDefault: true, defaultVal: false }, { name: 'merge_target', hasDefault: true, defaultVal: null },
      { name: 'flip', hasDefault: true, defaultVal: false }, { name: 'name', hasDefault: true, defaultVal: 'Extrude' },
      { name: 'target_body', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym();
    const merge = pyTruthyValue(b.get('merge')!);
    let effTarget = b.get('merge_target')!;
    if (merge && effTarget === null) effTarget = this.lastSolidHandle ?? 'B1';
    const params: Record<string, unknown> = {
      sketchId: pvObjRef(b.get('sketch')!), directionMode: pvEnum(b.get('mode')!),
      depthMm: pvLen(b.get('depth')!), depth2Mm: pvLen(b.get('depth2')!),
      fromOffsetMm: pvLen(b.get('from_offset')!), weldOffsetGapMm: pvLen(b.get('weld_gap')!),
      mergeResult: pvBool(merge), flipDirection: pvBool(b.get('flip')!),
    };
    if (effTarget !== null) params.mergeTargetFeatureId = pvObjRef(effTarget);
    attachExtrudeTargetBody(params, b.get('target_body')!);
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.extrude', name, params });
    const h = this.ref('solid', sid, name);
    this.lastSolidHandle = h;
    return h;
  }

  private cutExtrude(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('cut_extrude', [
      { name: 'sketch' }, { name: 'target_body', hasDefault: true, defaultVal: 'B1' },
      { name: 'depth', hasDefault: true, defaultVal: 10.0 }, { name: 'through_all', hasDefault: true, defaultVal: false },
      { name: 'flip', hasDefault: true, defaultVal: null }, { name: 'name', hasDefault: true, defaultVal: 'CutExtrude' },
    ], args, kwargs);
    const sid = this.allocSym();
    const sk = b.get('sketch')!;
    const rawFlip = b.get('flip')!;
    const effFlip = rawFlip === null
      ? Boolean(isObjectRef(sk) && this.sketchSupportInfo.get(sk.symbolicId)?.[0] === 'SolidFace' && !this.sketchSupportInfo.get(sk.symbolicId)?.[1])
      : pyTruthyValue(rawFlip);
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({
      op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.cut_extrude', name,
      params: { sketchId: pvObjRef(sk), targetBodyId: pvObjRef(b.get('target_body')!), depthMm: pvLen(b.get('depth')!), throughAll: pvBool(b.get('through_all')!), flipDirection: pvBool(effFlip) },
    });
    const h = this.ref('solid', sid, name);
    this.lastSolidHandle = h;
    return h;
  }

  private revolve(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('revolve', [
      { name: 'sketch' }, { name: 'angle_deg', hasDefault: true, defaultVal: 360.0 },
      { name: 'axis_mode', hasDefault: true, defaultVal: 'SketchX' }, { name: 'axis_origin', hasDefault: true, defaultVal: null },
      { name: 'axis_dir', hasDefault: true, defaultVal: null }, { name: 'mid_plane', hasDefault: true, defaultVal: false },
      { name: 'name', hasDefault: true, defaultVal: 'Revolve' },
    ], args, kwargs);
    const sid = this.allocSym();
    const params: Record<string, unknown> = { sketchId: pvObjRef(b.get('sketch')!), angleDeg: pvAng(b.get('angle_deg')!), midPlane: pvBool(b.get('mid_plane')!), axisMode: pvEnum(b.get('axis_mode')!) };
    if (b.get('axis_origin') !== null && b.get('axis_dir') !== null) {
      params.axisMode = pvEnum('Custom', 4); params.customAxisOrigin = pvVec3(b.get('axis_origin')!); params.customAxisDir = pvVec3(b.get('axis_dir')!);
    }
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.revolve', name, params });
    return this.ref('solid', sid, name);
  }

  private fillet(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('fillet', [
      { name: 'edges', hasDefault: true, defaultVal: null }, { name: 'radius', hasDefault: true, defaultVal: 2.0 },
      { name: 'base_body', hasDefault: true, defaultVal: null }, { name: 'all_edges', hasDefault: true, defaultVal: false },
      { name: 'tangent_propagation', hasDefault: true, defaultVal: true }, { name: 'name', hasDefault: true, defaultVal: 'Fillet' },
      { name: 'mode', hasDefault: true, defaultVal: 'ConstantRadius' },
      { name: 'full_round_faces', hasDefault: true, defaultVal: null },
      { name: 'face_loops', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym();
    const params: Record<string, unknown> = { radiusMm: pvLen(b.get('radius')!), tangentPropagation: pvBool(b.get('tangent_propagation')!), filletAllEdges: pvBool(b.get('all_edges')!) };
    if (b.get('base_body') !== null) params.baseFeatureId = pvObjRef(b.get('base_body')!);
    if (pyTruthyValue(b.get('edges')!)) params.edgeRefs = pvTopoHandleList(b.get('edges')!);
    const effMode = pyTruthyValue(b.get('full_round_faces')!) ? 'FullRound' : requireStr(b.get('mode')!, 'mode');
    if (effMode !== 'ConstantRadius') params.filletMode = pvEnum(effMode);
    if (pyTruthyValue(b.get('full_round_faces')!)) params.fullRoundFaceRefs = pvTopoHandleList(b.get('full_round_faces')!);
    if (pyTruthyValue(b.get('face_loops')!)) params.faceLoopRefs = pvTopoHandleList(b.get('face_loops')!);
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.fillet', name, params });
    return this.ref('solid', sid, name);
  }

  private chamfer(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('chamfer', [
      { name: 'edges', hasDefault: true, defaultVal: null }, { name: 'distance', hasDefault: true, defaultVal: 2.0 },
      { name: 'distance2', hasDefault: true, defaultVal: null }, { name: 'base_body', hasDefault: true, defaultVal: null },
      { name: 'all_edges', hasDefault: true, defaultVal: false }, { name: 'flip', hasDefault: true, defaultVal: false },
      { name: 'name', hasDefault: true, defaultVal: 'Chamfer' },
      { name: 'angle_deg', hasDefault: true, defaultVal: null }, { name: 'mode', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym();
    const d1 = pvLen(b.get('distance')!); const d2Val = b.get('distance2')!;
    const params: Record<string, unknown> = { distanceMm: d1, distance2Mm: d2Val !== null ? pvLen(d2Val) : d1, hasExplicitDistance2: pvBool(d2Val !== null), flipFaces: pvBool(b.get('flip')!), chamferAllEdges: pvBool(b.get('all_edges')!) };
    if (b.get('base_body') !== null) params.baseFeatureId = pvObjRef(b.get('base_body')!);
    if (pyTruthyValue(b.get('edges')!)) params.edgeRefs = pvTopoHandleList(b.get('edges')!);
    const modeVal = b.get('mode')!; const angVal = b.get('angle_deg')!;
    const mLow = modeVal !== null ? requireStr(modeVal, 'mode').trim().toLowerCase() : '';
    if (angVal !== null || mLow === 'distanceangle' || mLow === 'distangle') {
      params.chamferMode = pvEnum('DistanceAngle');
      params.angleDeg = pvAng(angVal !== null ? angVal : 45.0);
    } else if (modeVal !== null) {
      params.chamferMode = pvEnum(modeVal);
    }
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.chamfer', name, params });
    return this.ref('solid', sid, name);
  }

  private holeWizard(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('hole_wizard', [
      { name: 'target_body', hasDefault: true, defaultVal: 'B1' }, { name: 'bolt_size', hasDefault: true, defaultVal: 'M10' },
      { name: 'hole_type', hasDefault: true, defaultVal: 'Simple' }, { name: 'points', hasDefault: true, defaultVal: null },
      { name: 'axis', hasDefault: true, defaultVal: Z_NEG }, { name: 'depth', hasDefault: true, defaultVal: 20.0 },
      { name: 'through_all', hasDefault: true, defaultVal: true }, { name: 'socket_length', hasDefault: true, defaultVal: 50.0 },
      { name: 'name', hasDefault: true, defaultVal: 'HoleWizard' },
    ], args, kwargs);
    const sid = this.allocSym();
    const ptsVal = pyTruthyValue(b.get('points')!) ? b.get('points')! : [PT0];
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({
      op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.hole_wizard', name,
      params: { targetBodyId: pvObjRef(b.get('target_body')!), boltSize: pvEnum(b.get('bolt_size')!), holeType: pvEnum(b.get('hole_type')!), depthMm: pvLen(b.get('depth')!), throughAll: pvBool(b.get('through_all')!), entryPointsWorld: pvVec3List(ptsVal), holeAxis: pvVec3(b.get('axis')!), socketLengthMm: pvLen(b.get('socket_length')!) },
    });
    return this.ref('solid', sid, name);
  }

  private shell(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('shell', [
      { name: 'open_faces', hasDefault: true, defaultVal: null }, { name: 'thickness', hasDefault: true, defaultVal: 3.0 },
      { name: 'target_body', hasDefault: true, defaultVal: null }, { name: 'outward', hasDefault: true, defaultVal: false },
      { name: 'hollow', hasDefault: true, defaultVal: false }, { name: 'name', hasDefault: true, defaultVal: 'Shell' },
    ], args, kwargs);
    const sid = this.allocSym();
    const params: Record<string, unknown> = { wallThicknessMm: pvLen(b.get('thickness')!), outward: pvBool(b.get('outward')!), hollowCavity: pvBool(b.get('hollow')!) };
    if (b.get('target_body') !== null) params.targetBodyId = pvObjRef(b.get('target_body')!);
    if (pyTruthyValue(b.get('open_faces')!)) params.openFaceRefs = pvTopoHandleList(b.get('open_faces')!);
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.shell', name, params });
    return this.ref('solid', sid, name);
  }

  private offsetFace(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('offset_face', [
      { name: 'face' }, { name: 'offset' }, { name: 'target_body', hasDefault: true, defaultVal: null },
      { name: 'name', hasDefault: true, defaultVal: 'OffsetFace' }, { name: 'extra_faces', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym();
    const params: Record<string, unknown> = {};
    applyOffsetFaceV2(b.get('face')!, b.get('extra_faces')!, params);
    const extraRefs = params.extraFaceRefs;
    delete params.extraFaceRefs;
    params.offsetMm = pvLen(b.get('offset')!);
    if (b.get('target_body') !== null) params.targetBodyId = pvObjRef(b.get('target_body')!);
    if (extraRefs !== undefined) params.extraFaceRefs = extraRefs;
    const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.offset_face', name, params });
    return this.ref('solid', sid, name);
  }

  private rib(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('rib', [{ name: 'sketch' }, { name: 'target_body', hasDefault: true, defaultVal: 'B1' }, { name: 'thickness', hasDefault: true, defaultVal: 6.0 }, { name: 'extrude_dir', hasDefault: true, defaultVal: 'ParallelToSketch' }, { name: 'flip_material', hasDefault: true, defaultVal: false }, { name: 'name', hasDefault: true, defaultVal: 'Rib' }], args, kwargs);
    const sid = this.allocSym(); const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.rib', name, params: { sketchId: pvObjRef(b.get('sketch')!), targetBodyId: pvObjRef(b.get('target_body')!), thicknessMm: pvLen(b.get('thickness')!), extrudeDir: pvEnum(b.get('extrude_dir')!), flipMaterialSide: pvBool(b.get('flip_material')!) } });
    return this.ref('solid', sid, name);
  }

  private sweep(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('sweep', [
      { name: 'profile_sketch', hasDefault: true, defaultVal: null }, { name: 'path_sketch', hasDefault: true, defaultVal: null },
      { name: 'name', hasDefault: true, defaultVal: 'Sweep' },
      { name: 'circular_diameter', hasDefault: true, defaultVal: null }, { name: 'thin_wall', hasDefault: true, defaultVal: 0.0 },
    ], args, kwargs);
    const sid = this.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const params: Record<string, unknown> = {};
    if (b.get('circular_diameter') !== null) {
      params.profileMode = pvEnum('CircularProfile');
      params.pathSketchId = pvObjRef(b.get('path_sketch')!);
      params.circularDiameterMm = pvLen(b.get('circular_diameter')!);
    } else {
      params.profileSketchId = pvObjRef(b.get('profile_sketch')!);
      params.pathSketchId = pvObjRef(b.get('path_sketch')!);
    }
    if (parseQuantity(b.get('thin_wall')!, 'mm')[0] > 0.0) params.thinWallMm = pvLen(b.get('thin_wall')!);
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.sweep', name, params });
    return this.ref('solid', sid, name);
  }

  private loft(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('loft', [
      { name: 'sketches' }, { name: 'ruled', hasDefault: true, defaultVal: false },
      { name: 'name', hasDefault: true, defaultVal: 'Loft' }, { name: 'guides', hasDefault: true, defaultVal: null },
      { name: 'start_constraint', hasDefault: true, defaultVal: 'None' }, { name: 'end_constraint', hasDefault: true, defaultVal: 'None' },
      { name: 'merge', hasDefault: true, defaultVal: false }, { name: 'merge_target', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const params: Record<string, unknown> = { sectionSketchIds: pvObjList(b.get('sketches')!), ruled: pvBool(b.get('ruled')!) };
    if (pyTruthyValue(b.get('guides')!)) params.guideSketchIds = pvObjList(b.get('guides')!);
    if (requireStr(b.get('start_constraint')!, 'start_constraint') !== 'None') params.startConstraint = pvEnum(b.get('start_constraint')!);
    if (requireStr(b.get('end_constraint')!, 'end_constraint') !== 'None') params.endConstraint = pvEnum(b.get('end_constraint')!);
    if (pyTruthyValue(b.get('merge')!)) params.mergeResult = pvBool(true);
    if (b.get('merge_target') !== null) params.mergeTargetFeatureId = pvObjRef(b.get('merge_target')!);
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.loft', name, params });
    return this.ref('solid', sid, name);
  }

  private splitBody(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('split_body', [{ name: 'target_body', hasDefault: true, defaultVal: 'B1' }, { name: 'plane', hasDefault: true, defaultVal: 'YZ' }, { name: 'clamp_gap', hasDefault: true, defaultVal: 0.0 }, { name: 'name', hasDefault: true, defaultVal: 'SplitBody' }], args, kwargs);
    const sid = this.allocSym(); const name = requireStr(b.get('name')!, 'name');
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.split_body', name, params: { targetBodyId: pvObjRef(b.get('target_body')!), splitPlane: parseNamedPlane(b.get('plane')!), clampGapMm: pvLen(b.get('clamp_gap')!) } });
    return this.ref('solid', sid, name);
  }

  private pattern3d(args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>): ObjectRefHandle {
    const b = bindMethodArgs('pattern_3d', [
      { name: 'target_body', hasDefault: true, defaultVal: 'B1' }, { name: 'mode', hasDefault: true, defaultVal: 'Linear' },
      { name: 'direction', hasDefault: true, defaultVal: X_POS }, { name: 'spacing', hasDefault: true, defaultVal: 25.0 },
      { name: 'count', hasDefault: true, defaultVal: 2 }, { name: 'mirror_plane', hasDefault: true, defaultVal: 'YZ' },
      { name: 'fuse', hasDefault: true, defaultVal: true }, { name: 'name', hasDefault: true, defaultVal: 'Pattern3D' },
      { name: 'axis_origin', hasDefault: true, defaultVal: null }, { name: 'axis_dir', hasDefault: true, defaultVal: null },
      { name: 'axis_ref', hasDefault: true, defaultVal: null }, { name: 'total_angle', hasDefault: true, defaultVal: 360.0 },
      { name: 'equal_spacing', hasDefault: true, defaultVal: true }, { name: 'dir2_enabled', hasDefault: true, defaultVal: false },
      { name: 'dir2_direction', hasDefault: true, defaultVal: null }, { name: 'dir2_spacing', hasDefault: true, defaultVal: 25.0 },
      { name: 'dir2_count', hasDefault: true, defaultVal: 1 }, { name: 'skip_indices', hasDefault: true, defaultVal: null },
      { name: 'scope', hasDefault: true, defaultVal: 'Bodies' }, { name: 'features', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = this.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const mp = b.get('mirror_plane')!;
    const params: Record<string, unknown> = {
      targetBodyId: pvObjRef(b.get('target_body')!), mode: pvEnum(b.get('mode')!),
      linearDirection: pvVec3(b.get('direction')!), linearSpacingMm: pvLen(b.get('spacing')!),
      count: pvInt(b.get('count')!), mirrorPlane: parseNamedPlane(isFaceHandleStr(mp) ? 'YZ' : mp),
      fuseWithParent: pvBool(b.get('fuse')!),
    };
    applyPattern3dV2(b, params);
    this.ops.push({ op: 'CreateFeatureOp', featureId: sid, typeId: 'solid.pattern_3d', name, params });
    return this.ref('solid', sid, name);
  }

  toTransaction(): CadTransactionJson {
    return { schemaVersion: 1, actor: 'MacroTubeScript', intentSummary: this.intentSummary, dragCoalesced: false, ops: this.ops };
  }
}

export function compileTubeScriptWithWarnings(
  sourceCode: string,
  intentSummary = 'TubeScript Macro'
): { readonly transaction: CadTransactionJson; readonly warnings: readonly SurfaceSoftWarning[] } {
  const stmts = parseTubeScriptAst(sourceCode);
  const ws = new WorkspaceDslContext(intentSummary);
  new TubeScriptInterpreter(ws).executeModule(stmts);
  if (ws.ops.length === 0) throw new TubeScriptCompileError('ERR_TUBESCRIPT_EMPTY: Script produced 0 CAD operations.');
  return { transaction: ws.toTransaction(), warnings: ws.softWarnings };
}

export function compileTubeScript(sourceCode: string, intentSummary = 'TubeScript Macro'): CadTransactionJson {
  return compileTubeScriptWithWarnings(sourceCode, intentSummary).transaction;
}
