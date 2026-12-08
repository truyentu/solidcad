// apps/web-lite/src/copilot/TubeScriptSurfaceDsl.ts
// Surface / Sub-D Wave 1 (TubeScript v4) DSL — 1:1 lockstep with tubescript_surface_v4.py + Web Lite soft warnings (<= 450 lines).

import {
  asSequence, bindMethodArgs, isTsDict, makeTsTuple, parseNamedPlane, parseQuantity,
  pvAng, pvBool, pvInt, pvLen, pvObjList, pvObjRef, pvStr, pvVec3, pvVec3List,
  pyTruthyValue, requireInt, requireStr,
  type ArgSlot, type ObjectRefHandle, type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptCompileError } from './TubeScriptLexer';
import { invokeSurfaceWave2DslMethod, SURFACE_WAVE2_DSL_METHODS, WEBLITE_SOFT_LOD_L2_QUAD_LIMIT } from './TubeScriptSurfaceWave2Dsl';

export { SURFACE_WAVE2_DSL_METHODS, WEBLITE_SOFT_LOD_L2_QUAD_LIMIT };

export interface SurfaceSoftWarning {
  readonly code: 'WARN_WEBLITE_HIGH_FACE_COUNT' | 'WARN_WEBLITE_L1_BAKE_HEAVY' | 'WARN_WEBLITE_LOD_L2_HEAVY';
  readonly method: string;
  readonly message: string;
}

export interface SurfaceOpSink {
  allocSym(): number;
  ref(kind: ObjectRefHandle['kind'], symbolicId: number, name: string): ObjectRefHandle;
  readonly ops: Record<string, unknown>[];
  readonly softWarnings?: SurfaceSoftWarning[];
  readonly surfaceQuadEstimates?: Map<number, number>;
}

export const SURFACE_DSL_METHODS = [
  'subd_primitive', 'subd_loft', 'subd_offset_wrap', 'scan_smart_roi',
  'auto_quad_wrap', 'crease_edges', 'live_symmetry', 'flatten_pad',
  'keepout_guard', 'wheel_arch_envelopes', 'auto_push_out', 'shrink_wrap',
  'subd_thicken', 'overbuild_trim', 'split_panels', 'fairing_boss',
] as const;

export const WEBLITE_SOFT_FACE_LIMIT = 500;

const opt = (name: string, defaultVal: TsValue = null): ArgSlot => ({ name, hasDefault: true, defaultVal });
const PT0 = makeTsTuple([0, 0, 0]);
const Z_POS = makeTsTuple([0, 0, 1]);
const BOSS_ORIGIN = makeTsTuple([0, 0, 95]);

function encodeProfilesJson(profiles: TsValue): string {
  const loops: [number, number, number][][] = [];
  for (const lp of asSequence(profiles, 'profiles')) {
    const pts: [number, number, number][] = [];
    for (const p of asSequence(lp, 'profile loop')) pts.push(pvVec3(p).val);
    loops.push(pts);
  }
  return JSON.stringify(loops);
}

function encodeEdgesJson(edges: TsValue): string {
  const out: [number, number][] = [];
  for (const e of asSequence(edges, 'edges')) {
    const pair = asSequence(e, 'edge pair');
    if (pair.length !== 2) throw new TubeScriptCompileError('Expected 2-int edge pair (v0, v1) in edges.');
    out.push([requireInt(pair[0]!, 'v0'), requireInt(pair[1]!, 'v1')]);
  }
  return JSON.stringify(out);
}

function encodeCurves2dJson(curves: TsValue, defaultClosed: boolean): string {
  const out: { closed: boolean; points: [number, number][] }[] = [];
  for (const cv of asSequence(curves, 'curves')) {
    if (isTsDict(cv)) {
      const closedVal = cv.entries.has('closed') ? pyTruthyValue(cv.entries.get('closed')!) : defaultClosed;
      const ptsVal = cv.entries.get('points') ?? [];
      const pts: [number, number][] = asSequence(ptsVal, 'curve points').map((p) => {
        const s = asSequence(p, '2D point');
        return [parseQuantity(s[0]!, 'mm')[0], parseQuantity(s[1]!, 'mm')[0]];
      });
      out.push({ closed: closedVal, points: pts });
    } else {
      const pts: [number, number][] = asSequence(cv, 'curve points').map((p) => {
        const s = asSequence(p, '2D point');
        return [parseQuantity(s[0]!, 'mm')[0], parseQuantity(s[1]!, 'mm')[0]];
      });
      out.push({ closed: defaultClosed, points: pts });
    }
  }
  return JSON.stringify(out);
}

function pushOp(sink: SurfaceOpSink, domainTypeId: string, name: TsValue, params: Record<string, unknown>): null {
  sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId, name: requireStr(name, 'name'), params });
  return null;
}

function warnSoft(sink: SurfaceOpSink, w: SurfaceSoftWarning): void {
  sink.softWarnings?.push(w);
}

export function invokeSurfaceDslMethod(
  sink: SurfaceOpSink, method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>
): TsValue | undefined {
  if (method === 'subd_primitive') {
    const b = bindMethodArgs(method, [
      opt('kind', 'CurvedPatch'), opt('size_x', 200.0), opt('size_y', 150.0), opt('size_z', 80.0),
      opt('nx', 6), opt('ny', 6), opt('nz', 2), opt('bulge', 18.0), opt('radius', 120.0), opt('height', 160.0),
      opt('radial_segs', 12), opt('height_segs', 4), opt('capped', false), opt('center', PT0),
      opt('thicken', false), opt('thickness', 2.5), opt('inward', true), opt('rim', 'SoftBevel'),
      opt('mold_clearance', 0.0), opt('keep_open_shell', false), opt('preset', 'Normal'),
      opt('draft_check', false), opt('draft_pull_dir', Z_POS), opt('min_draft_deg', 2.0),
      opt('inject_fold', false), opt('name', 'SubDFairing'),
    ], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    const kindStr = requireStr(b.get('kind')!, 'kind');
    const nx = requireInt(b.get('nx')!, 'nx');
    const ny = requireInt(b.get('ny')!, 'ny');
    const nz = requireInt(b.get('nz')!, 'nz');
    const rSegs = requireInt(b.get('radial_segs')!, 'radial_segs');
    const hSegs = requireInt(b.get('height_segs')!, 'height_segs');
    const capped = pyTruthyValue(b.get('capped')!);
    const estFaces = kindStr.toLowerCase() === 'box'
      ? 2 * (nx * ny + ny * nz + nx * nz)
      : kindStr.toLowerCase() === 'cylinder'
        ? rSegs * hSegs + (capped ? rSegs : 0)
        : nx * ny;
    sink.surfaceQuadEstimates?.set(sid, estFaces);
    if (estFaces > WEBLITE_SOFT_FACE_LIMIT) {
      warnSoft(sink, {
        code: 'WARN_WEBLITE_HIGH_FACE_COUNT', method,
        message: `Web Lite soft warning: Sub-D ${kindStr} (${estFaces} faces) exceeds ${WEBLITE_SOFT_FACE_LIMIT}q interactive recommendation (Desktop recommended).`,
      });
    }
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), primitiveKind: pvStr(b.get('kind')!),
      sizeXMm: pvLen(b.get('size_x')!), sizeYMm: pvLen(b.get('size_y')!), sizeZMm: pvLen(b.get('size_z')!),
      nx: pvInt(nx), ny: pvInt(ny), nz: pvInt(b.get('nz')!), bulgeMm: pvLen(b.get('bulge')!),
      radiusMm: pvLen(b.get('radius')!), heightMm: pvLen(b.get('height')!),
      radialSegs: pvInt(b.get('radial_segs')!), heightSegs: pvInt(b.get('height_segs')!),
      capped: pvBool(b.get('capped')!), center: pvVec3(b.get('center')!),
      thickenEnabled: pvBool(b.get('thicken')!), thicknessMm: pvLen(b.get('thickness')!),
      inward: pvBool(b.get('inward')!), rimProfile: pvStr(b.get('rim')!),
      moldClearanceOffsetMm: pvLen(b.get('mold_clearance')!), keepOpenShell: pvBool(b.get('keep_open_shell')!),
      preset: pvStr(b.get('preset')!), draftCheckEnabled: pvBool(b.get('draft_check')!),
      draftPullDir: pvVec3(b.get('draft_pull_dir')!), minDraftDeg: pvAng(b.get('min_draft_deg')!),
    };
    if (pyTruthyValue(b.get('inject_fold')!)) p.injectSelfIntersectFold = pvBool(true);
    pushOp(sink, 'surface.subd_primitive', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_loft') {
    const b = bindMethodArgs(method, [
      opt('profiles'), opt('length', 220.0), opt('start_radius', 45.0), opt('end_radius', 65.0),
      opt('u_spans', 12), opt('v_spans', 2), opt('closed_loop', false), opt('align_seams', true),
      opt('keep_open_shell', true), opt('name', 'SubDLoft'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const uSpans = requireInt(b.get('u_spans')!, 'u_spans');
    const vSpans = requireInt(b.get('v_spans')!, 'v_spans');
    const profVal = b.get('profiles')!;
    const segCount = pyTruthyValue(profVal) ? Math.max(1, asSequence(profVal, 'profiles').length - 1) : 1;
    sink.surfaceQuadEstimates?.set(sid, uSpans * vSpans * segCount);
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), lengthMm: pvLen(b.get('length')!),
      startRadiusMm: pvLen(b.get('start_radius')!), endRadiusMm: pvLen(b.get('end_radius')!),
      uSpans: pvInt(uSpans), vSpansPerSeg: pvInt(vSpans),
      closedLoop: pvBool(b.get('closed_loop')!), alignSeams: pvBool(b.get('align_seams')!),
      keepOpenShell: pvBool(b.get('keep_open_shell')!),
    };
    if (pyTruthyValue(profVal)) p.profilesJson = pvStr(encodeProfilesJson(profVal));
    pushOp(sink, 'surface.subd_loft', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_offset_wrap') {
    const b = bindMethodArgs(method, [
      opt('offset', 12.0), opt('target_quads', 120), opt('coverage', 'FullWrap'), opt('use_symmetry', false),
      opt('bounds_min'), opt('bounds_max'), opt('synthetic_preset', ''), opt('keep_open_shell', false),
      opt('name', 'SubDOffsetWrap'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const tq = requireInt(b.get('target_quads')!, 'target_quads');
    sink.surfaceQuadEstimates?.set(sid, tq);
    if (tq > WEBLITE_SOFT_FACE_LIMIT) {
      warnSoft(sink, {
        code: 'WARN_WEBLITE_HIGH_FACE_COUNT', method,
        message: `Web Lite soft warning: target_quads=${tq} exceeds ${WEBLITE_SOFT_FACE_LIMIT}q interactive recommendation.`,
      });
    }
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), offsetMm: pvLen(b.get('offset')!), targetQuads: pvInt(tq),
      coverage: pvStr(b.get('coverage')!), useSymmetryPlane: pvBool(b.get('use_symmetry')!),
      keepOpenShell: pvBool(b.get('keep_open_shell')!),
    };
    if (b.get('bounds_min') !== null) p.boundsMin = pvVec3(b.get('bounds_min')!);
    if (b.get('bounds_max') !== null) p.boundsMax = pvVec3(b.get('bounds_max')!);
    const sp = requireStr(b.get('synthetic_preset')!, 'synthetic_preset');
    if (sp) p.syntheticPreset = pvStr(sp);
    pushOp(sink, 'surface.subd_offset_wrap', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'scan_smart_roi') {
    const b = bindMethodArgs(method, [
      opt('mode', 'Box'), opt('min_pt'), opt('max_pt'), opt('plane_origin'), opt('plane_normal'),
      opt('seed_point'), opt('max_dihedral_deg', 18.0), opt('preserve_holes', true), opt('feature'),
      opt('name', 'ScanSmartRoi'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      mode: pvStr(b.get('mode')!), maxDihedralDeg: pvAng(b.get('max_dihedral_deg')!),
      preserveHoles: pvBool(b.get('preserve_holes')!),
    };
    if (b.get('min_pt') !== null) p.minMm = pvVec3(b.get('min_pt')!);
    if (b.get('max_pt') !== null) p.maxMm = pvVec3(b.get('max_pt')!);
    if (b.get('plane_origin') !== null) p.planeOrigin = pvVec3(b.get('plane_origin')!);
    if (b.get('plane_normal') !== null) p.planeNormal = pvVec3(b.get('plane_normal')!);
    if (b.get('seed_point') !== null) p.seedPoint = pvVec3(b.get('seed_point')!);
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    return pushOp(sink, 'surface.scan_smart_roi', b.get('name')!, p);
  }
  if (method === 'auto_quad_wrap') {
    const b = bindMethodArgs(method, [
      opt('target_faces', 300), opt('crease_angle', 35.0), opt('align_boundaries', true), opt('pure_quad', true),
      opt('use_symmetry_guide', false), opt('synthetic_preset', ''), opt('size_x', 240.0), opt('size_y', 180.0),
      opt('bulge', 22.0), opt('grid_u', 24), opt('grid_v', 20), opt('center', PT0),
      opt('keep_open_shell', true), opt('preset', 'Normal'), opt('name', 'AutoQuadWrap'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const tf = requireInt(b.get('target_faces')!, 'target_faces');
    sink.surfaceQuadEstimates?.set(sid, tf);
    if (tf > WEBLITE_SOFT_FACE_LIMIT) {
      warnSoft(sink, {
        code: 'WARN_WEBLITE_HIGH_FACE_COUNT', method,
        message: `Web Lite soft warning: target_faces=${tf} exceeds ${WEBLITE_SOFT_FACE_LIMIT}q interactive limit; WASM will proceed conservatively.`,
      });
    }
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), targetFaces: pvInt(tf), creaseAngleDeg: pvAng(b.get('crease_angle')!),
      alignToBoundaries: pvBool(b.get('align_boundaries')!), pureQuad: pvBool(b.get('pure_quad')!),
      useSymmetryGuide: pvBool(b.get('use_symmetry_guide')!),
      sizeXMm: pvLen(b.get('size_x')!), sizeYMm: pvLen(b.get('size_y')!), bulgeMm: pvLen(b.get('bulge')!),
      gridU: pvInt(b.get('grid_u')!), gridV: pvInt(b.get('grid_v')!), center: pvVec3(b.get('center')!),
      keepOpenShell: pvBool(b.get('keep_open_shell')!), preset: pvStr(b.get('preset')!),
    };
    const sp = requireStr(b.get('synthetic_preset')!, 'synthetic_preset');
    if (sp) p.syntheticPreset = pvStr(sp);
    pushOp(sink, 'surface.auto_quad_wrap', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'crease_edges') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('edges'), opt('selection_mode', 'Boundary'),
      opt('crease_percent', 80.0), opt('auto_fade_darts', true), opt('name', 'CreaseEdges'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      selectionMode: pvStr(b.get('selection_mode')!), creasePercent: pvLen(b.get('crease_percent')!),
      autoFadeDartTips: pvBool(b.get('auto_fade_darts')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('edges')!)) p.edgesJson = pvStr(encodeEdgesJson(b.get('edges')!));
    return pushOp(sink, 'surface.crease_edges', b.get('name')!, p);
  }
  if (method === 'live_symmetry') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('plane', 'YZ'), opt('origin', PT0), opt('normal'),
      opt('mode', 'MirrorDuplicate'), opt('weld_tol', 0.50), opt('lock_g1', true), opt('name', 'LiveSymmetry'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      planeName: pvStr(b.get('plane')!), origin: pvVec3(b.get('origin')!), mode: pvStr(b.get('mode')!),
      weldToleranceMm: pvLen(b.get('weld_tol')!), lockG1Tangent: pvBool(b.get('lock_g1')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (b.get('normal') !== null) p.normal = pvVec3(b.get('normal')!);
    return pushOp(sink, 'surface.live_symmetry', b.get('name')!, p);
  }
  if (method === 'flatten_pad') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('faces'), opt('center', PT0), opt('radius', 35.0), opt('mode', 'BestFit'),
      opt('plane_origin'), opt('plane_normal'), opt('tag_flat_pad', true), opt('name', 'FlattenPad'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      regionCenter: pvVec3(b.get('center')!), regionRadiusMm: pvLen(b.get('radius')!),
      mode: pvStr(b.get('mode')!), tagAsSubDFlatPad: pvBool(b.get('tag_flat_pad')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('faces')!)) p.faceIndices = pvObjList(b.get('faces')!);
    if (b.get('plane_origin') !== null) p.planeOrigin = pvVec3(b.get('plane_origin')!);
    if (b.get('plane_normal') !== null) p.planeNormal = pvVec3(b.get('plane_normal')!);
    return pushOp(sink, 'surface.flatten_pad', b.get('name')!, p);
  }
  if (method === 'keepout_guard') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('sources'), opt('min_clearance', 15.0),
      opt('include_all_tubes', false), opt('include_scan', false), opt('replace', false), opt('name', 'KeepOutGuard'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      minClearanceMm: pvLen(b.get('min_clearance')!), includeAllTubes: pvBool(b.get('include_all_tubes')!),
      includeScan: pvBool(b.get('include_scan')!), replaceExisting: pvBool(b.get('replace')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('sources')!)) p.sourceObjectIds = pvObjList(b.get('sources')!);
    return pushOp(sink, 'surface.keepout_guard', b.get('name')!, p);
  }
  if (method === 'wheel_arch_envelopes') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('tire_od', 680.0), opt('tire_width', 245.0), opt('bump', 90.0), opt('rebound', 70.0),
      opt('front_steer', 35.0), opt('rear_steer', 0.0), opt('wheelbase', 2600.0),
      opt('track_front', 1580.0), opt('track_rear', 1600.0), opt('hub_z', 340.0),
      opt('chassis_origin', PT0), opt('name', 'WheelArchEnvelopes'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      tireOdMm: pvLen(b.get('tire_od')!), tireWidthMm: pvLen(b.get('tire_width')!),
      bumpMm: pvLen(b.get('bump')!), reboundMm: pvLen(b.get('rebound')!),
      frontSteerDeg: pvAng(b.get('front_steer')!), rearSteerDeg: pvAng(b.get('rear_steer')!),
      wheelbaseMm: pvLen(b.get('wheelbase')!), trackFrontMm: pvLen(b.get('track_front')!),
      trackRearMm: pvLen(b.get('track_rear')!), hubZMm: pvLen(b.get('hub_z')!),
      chassisOrigin: pvVec3(b.get('chassis_origin')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    return pushOp(sink, 'surface.wheel_arch_envelopes', b.get('name')!, p);
  }
  if (method === 'auto_push_out') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('min_clearance'), opt('include_thickness', true), opt('inward_thickness'),
      opt('smooth_weight', 0.15), opt('max_iterations', 12), opt('name', 'AutoPushOut'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      includeThickness: pvBool(b.get('include_thickness')!),
      smoothWeight: pvLen(b.get('smooth_weight')!), maxIterations: pvInt(b.get('max_iterations')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (b.get('min_clearance') !== null) p.minClearanceMm = pvLen(b.get('min_clearance')!);
    if (b.get('inward_thickness') !== null) p.inwardThicknessMm = pvLen(b.get('inward_thickness')!);
    return pushOp(sink, 'surface.auto_push_out', b.get('name')!, p);
  }
  if (method === 'shrink_wrap') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('level', 'L0'), opt('max_iterations', 5), opt('samples_per_face_axis', 3),
      opt('max_normal_angle', 60.0), opt('max_search_dist', 25.0), opt('level1_iterations', 4),
      opt('smooth_fit_ratio'), opt('respect_pin', true), opt('synthetic_preset', ''),
      opt('size_x', 240.0), opt('size_y', 180.0), opt('bulge', 22.0),
      opt('grid_u', 24), opt('grid_v', 20), opt('center', PT0), opt('name', 'ShrinkWrap'),
    ], args, kwargs);
    const lvl = requireStr(b.get('level')!, 'level');
    const isL1 = lvl.toUpperCase() === 'L1';
    if (isL1) {
      warnSoft(sink, {
        code: 'WARN_WEBLITE_L1_BAKE_HEAVY', method,
        message: 'Web Lite soft warning: ShrinkWrap L1 detail bake is heavy in single-thread WASM; L0 is recommended interactively.',
      });
    }
    const p: Record<string, unknown> = {
      level: pvStr(lvl), maxIterations: pvInt(b.get('max_iterations')!),
      samplesPerFaceAxis: pvInt(b.get('samples_per_face_axis')!),
      maxNormalAngleDeg: pvAng(b.get('max_normal_angle')!), maxSearchDistMm: pvLen(b.get('max_search_dist')!),
      bakeLevel1Offset: pvBool(isL1), level1Iterations: pvInt(b.get('level1_iterations')!),
      respectPinFreePull: pvBool(b.get('respect_pin')!),
      sizeXMm: pvLen(b.get('size_x')!), sizeYMm: pvLen(b.get('size_y')!), bulgeMm: pvLen(b.get('bulge')!),
      gridU: pvInt(b.get('grid_u')!), gridV: pvInt(b.get('grid_v')!), center: pvVec3(b.get('center')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (b.get('smooth_fit_ratio') !== null) p.smoothFitRatio = pvLen(b.get('smooth_fit_ratio')!);
    const sp = requireStr(b.get('synthetic_preset')!, 'synthetic_preset');
    if (sp) p.syntheticPreset = pvStr(sp);
    return pushOp(sink, 'surface.shrink_wrap', b.get('name')!, p);
  }
  if (method === 'subd_thicken') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('thickness', 2.5), opt('inward', true), opt('rim', 'SoftBevel'),
      opt('mold_clearance', 0.0), opt('clamp_warn_ratio', 0.70), opt('keep_open_shell', false),
      opt('enabled'), opt('preset', 'Normal'), opt('draft_check'), opt('draft_pull_dir'),
      opt('min_draft_deg'), opt('name', 'SubDThicken'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      thicknessMm: pvLen(b.get('thickness')!), inward: pvBool(b.get('inward')!),
      rimProfile: pvStr(b.get('rim')!), moldClearanceOffsetMm: pvLen(b.get('mold_clearance')!),
      clampWarnRatio: pvLen(b.get('clamp_warn_ratio')!), keepOpenShell: pvBool(b.get('keep_open_shell')!),
      preset: pvStr(b.get('preset')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (b.get('enabled') !== null) p.enabled = pvBool(b.get('enabled')!);
    if (b.get('draft_check') !== null) p.draftCheckEnabled = pvBool(b.get('draft_check')!);
    if (b.get('draft_pull_dir') !== null) p.draftPullDir = pvVec3(b.get('draft_pull_dir')!);
    if (b.get('min_draft_deg') !== null) p.minDraftDeg = pvAng(b.get('min_draft_deg')!);
    return pushOp(sink, 'surface.subd_thicken', b.get('name')!, p);
  }
  if (method === 'overbuild_trim') {
    const b = bindMethodArgs(method, [
      opt('target'), opt('sketch'), opt('curves'), opt('line_start'), opt('line_end'),
      opt('rect_min'), opt('rect_max'), opt('plane', 'XY'), opt('projection_mode', 'Bidirectional'),
      opt('custom_dir'), opt('trim_action', 'KeepSelected'), opt('selection_points'),
      opt('keep_side_positive', true), opt('check_boundary_span', true), opt('name', 'OverbuildTrim'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), plane: parseNamedPlane(b.get('plane')!),
      projectionMode: pvStr(b.get('projection_mode')!), trimAction: pvStr(b.get('trim_action')!),
      keepSidePositive2D: pvBool(b.get('keep_side_positive')!), checkBoundarySpan: pvBool(b.get('check_boundary_span')!),
    };
    if (b.get('target') !== null) p.targetFeatureId = pvObjRef(b.get('target')!);
    if (b.get('sketch') !== null) p.sketchId = pvObjRef(b.get('sketch')!);
    if (pyTruthyValue(b.get('curves')!)) p.curvesJson = pvStr(encodeCurves2dJson(b.get('curves')!, true));
    if (b.get('line_start') !== null) p.lineStart = pvVec3(b.get('line_start')!);
    if (b.get('line_end') !== null) p.lineEnd = pvVec3(b.get('line_end')!);
    if (b.get('rect_min') !== null) p.rectMin = pvVec3(b.get('rect_min')!);
    if (b.get('rect_max') !== null) p.rectMax = pvVec3(b.get('rect_max')!);
    if (b.get('custom_dir') !== null) p.customDirection = pvVec3(b.get('custom_dir')!);
    if (pyTruthyValue(b.get('selection_points')!)) p.selectionPoints = pvVec3List(b.get('selection_points')!);
    pushOp(sink, 'surface.overbuild_trim', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'split_panels') {
    const b = bindMethodArgs(method, [
      opt('target'), opt('sketch'), opt('curves'), opt('line_start'), opt('line_end'), opt('plane', 'XY'),
      opt('panel_gap', 4.0), opt('corner_style', 'Round'), opt('projection_mode', 'Bidirectional'),
      opt('name', 'SplitPanels'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), plane: parseNamedPlane(b.get('plane')!),
      panelGapMm: pvLen(b.get('panel_gap')!), cornerJoinStyle: pvStr(b.get('corner_style')!),
      projectionMode: pvStr(b.get('projection_mode')!),
    };
    if (b.get('target') !== null) p.targetFeatureId = pvObjRef(b.get('target')!);
    if (b.get('sketch') !== null) p.sketchId = pvObjRef(b.get('sketch')!);
    if (pyTruthyValue(b.get('curves')!)) p.curvesJson = pvStr(encodeCurves2dJson(b.get('curves')!, false));
    if (b.get('line_start') !== null) p.lineStart = pvVec3(b.get('line_start')!);
    if (b.get('line_end') !== null) p.lineEnd = pvVec3(b.get('line_end')!);
    pushOp(sink, 'surface.split_panels', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'fairing_boss') {
    const b = bindMethodArgs(method, [
      opt('target'), opt('sketch'), opt('boss_diameter', 12.0), opt('plane_origin', BOSS_ORIGIN),
      opt('plane_normal', Z_POS), opt('offset_x', 0.0), opt('offset_y', 0.0), opt('embed', 0.40),
      opt('draft', 1.5), opt('draft_outward', false), opt('flip_direction', false),
      opt('merge', true), opt('enforce_outer_skin', true), opt('name', 'FairingBoss'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), bossDiameterMm: pvLen(b.get('boss_diameter')!),
      planeOrigin: pvVec3(b.get('plane_origin')!), planeNormal: pvVec3(b.get('plane_normal')!),
      offsetXMm: pvLen(b.get('offset_x')!), offsetYMm: pvLen(b.get('offset_y')!),
      upToBodyEmbedMm: pvLen(b.get('embed')!), draftAngleDeg: pvAng(b.get('draft')!),
      draftOutward: pvBool(b.get('draft_outward')!), flipDirection: pvBool(b.get('flip_direction')!),
      mergeResult: pvBool(b.get('merge')!), enforceOuterSkinUntouched: pvBool(b.get('enforce_outer_skin')!),
    };
    if (b.get('target') !== null) p.targetFeatureId = pvObjRef(b.get('target')!);
    if (b.get('sketch') !== null) p.sketchId = pvObjRef(b.get('sketch')!);
    pushOp(sink, 'surface.fairing_boss', name, p);
    return sink.ref('solid', sid, name);
  }
  return invokeSurfaceWave2DslMethod(sink, method, args, kwargs);
}
