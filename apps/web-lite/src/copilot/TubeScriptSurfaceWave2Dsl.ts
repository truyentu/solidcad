// apps/web-lite/src/copilot/TubeScriptSurfaceWave2Dsl.ts
// Surface / Sub-D Wave 2 (TubeScript v5 — 11 ops) DSL — 1:1 lockstep with tubescript_surface_w2_v5.py (<= 380 lines).

import {
  asSequence, bindMethodArgs, isObjectRef, isTsDict, makeTsTuple, parseQuantity,
  pvAng, pvBool, pvInt, pvLen, pvObjList, pvObjRef, pvStr, pvVec3, pvVec3List,
  pyTruthyValue, requireInt, requireStr,
  type ArgSlot, type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptCompileError } from './TubeScriptLexer';
import type { SurfaceOpSink } from './TubeScriptSurfaceDsl';

export const SURFACE_WAVE2_DSL_METHODS = [
  'subd_torus', 'subd_cone', 'subd_draw_on_plane', 'subd_align_geom',
  'subd_deform', 'subd_quadize', 'subd_multires_lod', 'subd_g2_match',
  'subd_3d_curve', 'subd_power_shell', 'subd_dimension_solve',
] as const;

export const WEBLITE_SOFT_LOD_L2_QUAD_LIMIT = 2000;

const opt = (name: string, defaultVal: TsValue = null): ArgSlot => ({ name, hasDefault: true, defaultVal });
const PT0 = makeTsTuple([0, 0, 0]);
const X_POS = makeTsTuple([1, 0, 0]);
const Y_POS = makeTsTuple([0, 1, 0]);
const Z_POS = makeTsTuple([0, 0, 1]);

function encodeEdgesJson(edges: TsValue): string {
  const out: [number, number][] = [];
  for (const e of asSequence(edges, 'edges')) {
    const pair = asSequence(e, 'edge pair');
    if (pair.length !== 2) throw new TubeScriptCompileError('Expected 2-int edge pair (v0, v1) in edges.');
    out.push([requireInt(pair[0]!, 'v0'), requireInt(pair[1]!, 'v1')]);
  }
  return JSON.stringify(out);
}

function encodePolygon2dJson(pts: TsValue): string {
  const out: [number, number][] = [];
  for (const p of asSequence(pts, 'polygon_2d')) {
    const s = asSequence(p, '2D point');
    if (s.length < 2) throw new TubeScriptCompileError('Expected 2D point (u, v) in polygon_2d.');
    out.push([parseQuantity(s[0]!, 'mm')[0], parseQuantity(s[1]!, 'mm')[0]]);
  }
  return JSON.stringify(out);
}

function encodeDeltasJson(deltas: TsValue): string {
  const out: [number, number, number, number][] = [];
  for (const d of asSequence(deltas, 'deltas')) {
    const s = asSequence(d, 'delta tuple');
    if (s.length < 4) throw new TubeScriptCompileError('Expected 4-tuple (vertexIdx, du, dv, dn) in deltas.');
    out.push([
      requireInt(s[0]!, 'vertexIdx'),
      parseQuantity(s[1]!, 'mm')[0],
      parseQuantity(s[2]!, 'mm')[0],
      parseQuantity(s[3]!, 'mm')[0],
    ]);
  }
  return JSON.stringify(out);
}

function encodeIntNumMapJson(mapping: TsValue, unit: 'mm' | 'int'): string {
  const pairs: [number, number][] = [];
  if (isTsDict(mapping)) {
    for (const [k, v] of mapping.entries.entries()) {
      const ki = requireInt(k, 'key');
      pairs.push([ki, unit === 'int' ? requireInt(v, 'val') : parseQuantity(v, 'mm')[0]]);
    }
  } else {
    for (const item of asSequence(mapping, 'map')) {
      const s = asSequence(item, 'map pair');
      if (s.length < 2) throw new TubeScriptCompileError('Expected (intKey, value) pair in map.');
      pairs.push([requireInt(s[0]!, 'key'), unit === 'int' ? requireInt(s[1]!, 'val') : parseQuantity(s[1]!, 'mm')[0]]);
    }
  }
  pairs.sort((a, b) => a[0] - b[0]);
  return JSON.stringify(pairs);
}

function encodeDimConstraintsJson(constraints: TsValue): string {
  const out: Record<string, unknown>[] = [];
  for (const item of asSequence(constraints, 'constraints')) {
    if (!isTsDict(item)) throw new TubeScriptCompileError('Each dimension constraint must be a dict.');
    const m = item.entries;
    const kind = m.has('kind') ? requireStr(m.get('kind')!, 'kind') : 'EdgeLengthMm';
    const isAng = kind.toLowerCase() === 'edgeangledeg' || kind.toLowerCase() === 'edgeangle';
    const entry: Record<string, unknown> = {};
    if (m.has('id') && m.get('id') !== null) entry.id = requireInt(m.get('id')!, 'id');
    entry.kind = kind;
    for (const [ck, sk] of [['vA', 'v_a'], ['vB', 'v_b'], ['vC', 'v_c'], ['vD', 'v_d']] as const) {
      const raw = m.has(ck) ? m.get(ck) : m.get(sk);
      if (raw !== undefined && raw !== null) entry[ck] = requireInt(raw, ck);
    }
    const vis = m.has('vertexIndices') ? m.get('vertexIndices') : m.get('vertex_indices');
    if (vis !== undefined && vis !== null) entry.vertexIndices = asSequence(vis, 'vertexIndices').map((x) => requireInt(x, 'vi'));
    const po = m.has('planeOrigin') ? m.get('planeOrigin') : m.get('plane_origin');
    if (po !== undefined && po !== null) entry.planeOrigin = pvVec3(po).val;
    const pn = m.has('planeNormal') ? m.get('planeNormal') : m.get('plane_normal');
    if (pn !== undefined && pn !== null) entry.planeNormal = pvVec3(pn).val;
    const tv = m.has('targetValue') ? m.get('targetValue') : (m.has('target_value') ? m.get('target_value') : m.get('value'));
    if (tv === undefined || tv === null) throw new TubeScriptCompileError('Dimension constraint missing targetValue.');
    entry.targetValue = parseQuantity(tv, isAng ? 'deg' : 'mm')[0];
    if (m.has('weight') && m.get('weight') !== null) entry.weight = parseQuantity(m.get('weight')!, 'mm')[0];
    out.push(entry);
  }
  return JSON.stringify(out);
}

function pushOp(sink: SurfaceOpSink, domainTypeId: string, name: TsValue, params: Record<string, unknown>): null {
  sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId, name: requireStr(name, 'name'), params });
  return null;
}

export function invokeSurfaceWave2DslMethod(
  sink: SurfaceOpSink, method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>
): TsValue | undefined {
  if (method === 'subd_torus') {
    const b = bindMethodArgs(method, [
      opt('major_radius', 40.0), opt('minor_radius', 12.0), opt('major_segs', 16), opt('minor_segs', 10),
      opt('center', PT0), opt('axis', Z_POS), opt('compensate_limit_radius', true), opt('boundary_group', 0),
      opt('keep_open_shell', false), opt('preset', 'Normal'), opt('name', 'SubDTorus'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const majS = requireInt(b.get('major_segs')!, 'major_segs');
    const minS = requireInt(b.get('minor_segs')!, 'minor_segs');
    sink.surfaceQuadEstimates?.set(sid, majS * minS);
    pushOp(sink, 'surface.subd_torus', name, {
      symbolicFeatureId: pvInt(sid), majorRadiusMm: pvLen(b.get('major_radius')!), minorRadiusMm: pvLen(b.get('minor_radius')!),
      majorSegs: pvInt(majS), minorSegs: pvInt(minS), center: pvVec3(b.get('center')!), axis: pvVec3(b.get('axis')!),
      compensateLimitRadius: pvBool(b.get('compensate_limit_radius')!), boundaryGroupTag: pvInt(b.get('boundary_group')!),
      keepOpenShell: pvBool(b.get('keep_open_shell')!), preset: pvStr(b.get('preset')!),
    });
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_cone') {
    const b = bindMethodArgs(method, [
      opt('bottom_radius', 25.0), opt('top_radius', 0.0), opt('height', 50.0), opt('radial_segs', 12),
      opt('height_segs', 4), opt('capped', true), opt('pure_quad_cap', true), opt('crease_cap_rims', true),
      opt('compensate_limit_radius', true), opt('base_center', PT0), opt('axis', Z_POS),
      opt('keep_open_shell', null), opt('preset', 'Normal'), opt('name', 'SubDCone'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const capped = pyTruthyValue(b.get('capped')!);
    const effOpen = b.get('keep_open_shell') === null ? !capped : pyTruthyValue(b.get('keep_open_shell')!);
    const rSegs = requireInt(b.get('radial_segs')!, 'radial_segs');
    const hSegs = requireInt(b.get('height_segs')!, 'height_segs');
    sink.surfaceQuadEstimates?.set(sid, rSegs * hSegs + (capped ? rSegs : 0));
    pushOp(sink, 'surface.subd_cone', name, {
      symbolicFeatureId: pvInt(sid), bottomRadiusMm: pvLen(b.get('bottom_radius')!), topRadiusMm: pvLen(b.get('top_radius')!),
      heightMm: pvLen(b.get('height')!), radialSegs: pvInt(rSegs), heightSegs: pvInt(hSegs), capped: pvBool(capped),
      pureQuadCap: pvBool(b.get('pure_quad_cap')!), creaseCapRims: pvBool(b.get('crease_cap_rims')!),
      compensateLimitRadius: pvBool(b.get('compensate_limit_radius')!), baseCenter: pvVec3(b.get('base_center')!),
      axis: pvVec3(b.get('axis')!), keepOpenShell: pvBool(effOpen), preset: pvStr(b.get('preset')!),
    });
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_draw_on_plane') {
    const b = bindMethodArgs(method, [
      { name: 'polygon_2d', hasDefault: false }, opt('plane_origin', PT0), opt('plane_u', X_POS),
      opt('plane_v', Y_POS), opt('nx', 4), opt('ny', 4), opt('mode', 'PolygonGridFill'),
      opt('boundary_group', 0), opt('keep_open_shell', true), opt('preset', 'Normal'), opt('name', 'SubDDrawOnPlane'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const nx = requireInt(b.get('nx')!, 'nx'); const ny = requireInt(b.get('ny')!, 'ny');
    sink.surfaceQuadEstimates?.set(sid, nx * ny);
    pushOp(sink, 'surface.subd_draw_on_plane', name, {
      symbolicFeatureId: pvInt(sid), polygon2dJson: pvStr(encodePolygon2dJson(b.get('polygon_2d')!)),
      planeOrigin: pvVec3(b.get('plane_origin')!), planeU: pvVec3(b.get('plane_u')!), planeV: pvVec3(b.get('plane_v')!),
      nx: pvInt(nx), ny: pvInt(ny), mode: pvStr(b.get('mode')!), boundaryGroupTag: pvInt(b.get('boundary_group')!),
      keepOpenShell: pvBool(b.get('keep_open_shell')!), preset: pvStr(b.get('preset')!),
    });
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_align_geom') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('mode', 'Collinear'), opt('vertices'), opt('edges'), opt('ref_edge'),
      opt('use_endpoints_line', false), opt('uniform_spacing', false), opt('equal_length_mode', 'Mean'),
      opt('explicit_length', 0.0), opt('respect_pinned', true), opt('pin_vertices'), opt('max_iterations', 25),
      opt('dist_tol', 0.01), opt('angle_tol', 0.01), opt('name', 'SubDAlignGeom'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      mode: pvStr(b.get('mode')!), useEndpointsLine: pvBool(b.get('use_endpoints_line')!),
      uniformSpacing: pvBool(b.get('uniform_spacing')!), equalLengthMode: pvStr(b.get('equal_length_mode')!),
      explicitLengthMm: pvLen(b.get('explicit_length')!), respectPinned: pvBool(b.get('respect_pinned')!),
      maxIterations: pvInt(b.get('max_iterations')!), distTolMm: pvLen(b.get('dist_tol')!),
      angleTolDeg: pvAng(b.get('angle_tol')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('vertices')!)) p.vertices = pvObjList(b.get('vertices')!);
    if (pyTruthyValue(b.get('edges')!)) p.edgesJson = pvStr(encodeEdgesJson(b.get('edges')!));
    if (pyTruthyValue(b.get('ref_edge')!)) p.refEdge = pvObjList(b.get('ref_edge')!);
    if (pyTruthyValue(b.get('pin_vertices')!)) p.pinVertices = pvObjList(b.get('pin_vertices')!);
    return pushOp(sink, 'surface.subd_align_geom', b.get('name')!, p);
  }
  if (method === 'subd_deform') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('mode', 'Bend'), opt('origin', PT0), opt('axis', X_POS), opt('bend_dir', Z_POS),
      opt('angle', 90.0), opt('start_scale', 1.0), opt('end_scale', 0.6), opt('use_bounds', false),
      opt('min_bound', 0.0), opt('max_bound', 100.0), opt('smooth_falloff', false), opt('face_indices'),
      opt('hinge_p0', PT0), opt('hinge_p1', Y_POS), opt('steps', 3), opt('rotate_only', false),
      opt('curve_points'), opt('source_up', Z_POS), opt('fit_full_curve_length', true),
      opt('start_offset', 0.0), opt('respect_pinned', true), opt('name', 'SubDDeform'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      mode: pvStr(b.get('mode')!), origin: pvVec3(b.get('origin')!), axis: pvVec3(b.get('axis')!),
      bendDir: pvVec3(b.get('bend_dir')!), angleDeg: pvAng(b.get('angle')!),
      startScale: pvLen(b.get('start_scale')!), endScale: pvLen(b.get('end_scale')!),
      useBounds: pvBool(b.get('use_bounds')!), minBoundMm: pvLen(b.get('min_bound')!),
      maxBoundMm: pvLen(b.get('max_bound')!), smoothFalloff: pvBool(b.get('smooth_falloff')!),
      hingeP0: pvVec3(b.get('hinge_p0')!), hingeP1: pvVec3(b.get('hinge_p1')!),
      steps: pvInt(b.get('steps')!), rotateOnly: pvBool(b.get('rotate_only')!),
      sourceUp: pvVec3(b.get('source_up')!), fitFullCurveLength: pvBool(b.get('fit_full_curve_length')!),
      startOffsetMm: pvLen(b.get('start_offset')!), respectPinned: pvBool(b.get('respect_pinned')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('face_indices')!)) p.faceIndices = pvObjList(b.get('face_indices')!);
    if (pyTruthyValue(b.get('curve_points')!)) p.curvePoints = pvVec3List(b.get('curve_points')!);
    return pushOp(sink, 'surface.subd_deform', b.get('name')!, p);
  }
  if (method === 'subd_quadize') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('allow_break_hard_creases', false), opt('allow_cross_boundary_groups', false),
      opt('max_dihedral_angle', 45.0), opt('min_quad_angle', 20.0), opt('name', 'SubDQuadize'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      allowBreakHardCreases: pvBool(b.get('allow_break_hard_creases')!),
      allowCrossBoundaryGroups: pvBool(b.get('allow_cross_boundary_groups')!),
      maxDihedralAngleDeg: pvAng(b.get('max_dihedral_angle')!), minQuadAngleDeg: pvAng(b.get('min_quad_angle')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    return pushOp(sink, 'surface.subd_quadize', b.get('name')!, p);
  }
  if (method === 'subd_multires_lod') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('action', 'SetLevel'), opt('level', 1), opt('clear_from_level', 1),
      opt('max_quad_budget', 8000), opt('deltas'), opt('max_iterations', 4), opt('samples_per_face_axis', 2),
      opt('max_normal_angle', 60.0), opt('max_search_dist', 25.0), opt('synthetic_preset', ''),
      opt('size_x', 240.0), opt('size_y', 180.0), opt('bulge', 22.0), opt('grid_u', 24), opt('grid_v', 20),
      opt('center', PT0), opt('name', 'SubDMultiResLod'),
    ], args, kwargs);
    const act = requireStr(b.get('action')!, 'action');
    const lvl = requireInt(b.get('level')!, 'level');
    if (act.toLowerCase() !== 'clear' && lvl >= 2 && sink.surfaceQuadEstimates) {
      const fArg = b.get('feature')!;
      let baseQ = 0;
      if (isObjectRef(fArg)) baseQ = sink.surfaceQuadEstimates.get(fArg.symbolicId) ?? 0;
      else for (const v of sink.surfaceQuadEstimates.values()) baseQ = Math.max(baseQ, v);
      const predL2 = baseQ * 16;
      if (predL2 > WEBLITE_SOFT_LOD_L2_QUAD_LIMIT) {
        sink.softWarnings?.push({
          code: 'WARN_WEBLITE_LOD_L2_HEAVY', method,
          message: `Web Lite soft warning: Multi-Res LOD L2 (${predL2} predicted quads) exceeds ${WEBLITE_SOFT_LOD_L2_QUAD_LIMIT}q interactive recommendation (Desktop recommended).`,
        });
      }
    }
    const p: Record<string, unknown> = {
      action: pvStr(act), level: pvInt(lvl), clearFromLevel: pvInt(b.get('clear_from_level')!),
      maxQuadBudget: pvInt(b.get('max_quad_budget')!), maxIterations: pvInt(b.get('max_iterations')!),
      samplesPerFaceAxis: pvInt(b.get('samples_per_face_axis')!), maxNormalAngleDeg: pvAng(b.get('max_normal_angle')!),
      maxSearchDistMm: pvLen(b.get('max_search_dist')!), sizeXMm: pvLen(b.get('size_x')!),
      sizeYMm: pvLen(b.get('size_y')!), bulgeMm: pvLen(b.get('bulge')!), gridU: pvInt(b.get('grid_u')!),
      gridV: pvInt(b.get('grid_v')!), center: pvVec3(b.get('center')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('deltas')!)) p.deltasJson = pvStr(encodeDeltasJson(b.get('deltas')!));
    if (requireStr(b.get('synthetic_preset')!, 'synthetic_preset')) p.syntheticPreset = pvStr(b.get('synthetic_preset')!);
    return pushOp(sink, 'surface.subd_multires_lod', b.get('name')!, p);
  }
  if (method === 'subd_g2_match') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('target_feature'), opt('target_edge_handle', ''), opt('target_face_handle', ''),
      opt('border_vertices'), opt('g0_tol', 0.05), opt('g1_tol', 0.5), opt('g2_rel_tol', 0.05),
      opt('g2_abs_tol', 0.002), opt('samples_per_edge', 5), opt('max_iterations', 24),
      opt('flip_tangent', false), opt('respect_pinned', true), opt('name', 'SubDG2Match'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      g0TolMm: pvLen(b.get('g0_tol')!), g1TolDeg: pvAng(b.get('g1_tol')!), g2RelTol: pvLen(b.get('g2_rel_tol')!),
      g2AbsTolInvMm: pvLen(b.get('g2_abs_tol')!), samplesPerEdge: pvInt(b.get('samples_per_edge')!),
      maxIterations: pvInt(b.get('max_iterations')!), flipTangent: pvBool(b.get('flip_tangent')!),
      respectPinned: pvBool(b.get('respect_pinned')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (b.get('target_feature') !== null) p.targetFeatureId = pvObjRef(b.get('target_feature')!);
    if (requireStr(b.get('target_edge_handle')!, 'target_edge_handle')) p.targetEdgeHandle = pvStr(b.get('target_edge_handle')!);
    if (requireStr(b.get('target_face_handle')!, 'target_face_handle')) p.targetFaceHandle = pvStr(b.get('target_face_handle')!);
    if (pyTruthyValue(b.get('border_vertices')!)) p.borderVertices = pvObjList(b.get('border_vertices')!);
    return pushOp(sink, 'surface.subd_g2_match', b.get('name')!, p);
  }
  if (method === 'subd_3d_curve') {
    const b = bindMethodArgs(method, [
      opt('source'), opt('edges'), opt('selection_mode', 'Explicit'), opt('samples_per_edge', 9),
      opt('approx_tol', 0.005), opt('max_allowed_deviation', 0.01), opt('hard_crease_threshold', 10.0),
      opt('sharp_break_deg', 35.0), opt('use_active_lod_cage', false), opt('name', 'SubD3DCurve'),
    ], args, kwargs);
    const sid = sink.allocSym(); const name = requireStr(b.get('name')!, 'name');
    const p: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), selectionMode: pvStr(b.get('selection_mode')!),
      samplesPerEdge: pvInt(b.get('samples_per_edge')!), approxTolMm: pvLen(b.get('approx_tol')!),
      maxAllowedDeviationMm: pvLen(b.get('max_allowed_deviation')!),
      hardCreaseThreshold: pvLen(b.get('hard_crease_threshold')!),
      sharpBreakDeg: pvAng(b.get('sharp_break_deg')!), useActiveLodCage: pvBool(b.get('use_active_lod_cage')!),
    };
    if (b.get('source') !== null) p.sourceFeatureId = pvObjRef(b.get('source')!);
    if (pyTruthyValue(b.get('edges')!)) p.edgesJson = pvStr(encodeEdgesJson(b.get('edges')!));
    pushOp(sink, 'surface.subd_3d_curve', name, p);
    return sink.ref('surface', sid, name);
  }
  if (method === 'subd_power_shell') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('thickness', 2.5), opt('inward', true), opt('rim', 'SoftBevel'),
      opt('mold_clearance', 0.0), opt('clamp_warn_ratio', 0.70), opt('region_thickness'), opt('face_thickness'),
      opt('face_regions'), opt('open_faces'), opt('max_transition_slope', 0.50),
      opt('enable_pinch_relief', true), opt('max_pinch_relief_passes', 6), opt('enabled', true),
      opt('preset', 'Normal'), opt('name', 'SubDPowerShell'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      enabled: pvBool(b.get('enabled')!), thicknessMm: pvLen(b.get('thickness')!), inward: pvBool(b.get('inward')!),
      rimProfile: pvStr(b.get('rim')!), moldClearanceOffsetMm: pvLen(b.get('mold_clearance')!),
      clampWarnRatio: pvLen(b.get('clamp_warn_ratio')!),
      maxTransitionSlopeMmPerEdge: pvLen(b.get('max_transition_slope')!),
      enableLocalPinchRelief: pvBool(b.get('enable_pinch_relief')!),
      maxPinchReliefPasses: pvInt(b.get('max_pinch_relief_passes')!), preset: pvStr(b.get('preset')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('region_thickness')!)) p.regionThicknessJson = pvStr(encodeIntNumMapJson(b.get('region_thickness')!, 'mm'));
    if (pyTruthyValue(b.get('face_thickness')!)) p.faceThicknessJson = pvStr(encodeIntNumMapJson(b.get('face_thickness')!, 'mm'));
    if (pyTruthyValue(b.get('face_regions')!)) p.faceRegionsJson = pvStr(encodeIntNumMapJson(b.get('face_regions')!, 'int'));
    if (pyTruthyValue(b.get('open_faces')!)) p.openFaceIndices = pvObjList(b.get('open_faces')!);
    return pushOp(sink, 'surface.subd_power_shell', b.get('name')!, p);
  }
  if (method === 'subd_dimension_solve') {
    const b = bindMethodArgs(method, [
      opt('feature'), opt('constraints'), opt('pin_vertices'), opt('max_iterations', 30), opt('dist_tol', 0.01),
      opt('angle_tol', 0.05), opt('w_laplacian', 0.01), opt('w_anchor', 0.0001), opt('lm_damping', 0.00001),
      opt('respect_pinned', true), opt('bake_into_cage', false), opt('enabled', true),
      opt('name', 'SubDDimensionSolve'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      enabled: pvBool(b.get('enabled')!), maxIterations: pvInt(b.get('max_iterations')!),
      distTolMm: pvLen(b.get('dist_tol')!), angleTolDeg: pvAng(b.get('angle_tol')!),
      wLaplacian: pvLen(b.get('w_laplacian')!), wAnchor: pvLen(b.get('w_anchor')!),
      lmDamping: pvLen(b.get('lm_damping')!), respectPinned: pvBool(b.get('respect_pinned')!),
      bakeIntoCage: pvBool(b.get('bake_into_cage')!),
    };
    if (b.get('feature') !== null) p.featureId = pvObjRef(b.get('feature')!);
    if (pyTruthyValue(b.get('constraints')!)) p.constraintsJson = pvStr(encodeDimConstraintsJson(b.get('constraints')!));
    if (pyTruthyValue(b.get('pin_vertices')!)) p.pinVertices = pvObjList(b.get('pin_vertices')!);
    return pushOp(sink, 'surface.subd_dimension_solve', b.get('name')!, p);
  }
  return undefined;
}
