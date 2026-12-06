// apps/web-lite/src/copilot/TubeScriptSheetDsl.ts
// Sheet Metal Wave 3 (TubeScript v3) DSL — 1:1 lockstep with tubescript_sheet_v3.py (<= 450 lines).

import {
  asSequence, bindMethodArgs, isObjectRef, makeTsTuple, parseNamedPlane, parseQuantity,
  pvAng, pvBool, pvInt, pvLen, pvObjList, pvObjRef, pvStr, pyTruthyValue, requireInt, requireStr,
  type ArgSlot, type ObjectRefHandle, type TsValue,
} from './TubeScriptCodecs';
import { TubeScriptCompileError } from './TubeScriptLexer';

export interface SheetOpSink {
  allocSym(): number;
  ref(kind: ObjectRefHandle['kind'], symbolicId: number, name: string): ObjectRefHandle;
  readonly ops: Record<string, unknown>[];
}

export const SHEET_METAL_DSL_METHODS = [
  'sheet_rule', 'base_flange', 'edge_flange', 'miter_flange', 'hem', 'jog', 'sketched_bend',
  'closed_corner', 'welded_corner', 'break_corner', 'corner_relief', 'normal_cut',
  'bend_notch', 'laser_etch', 'sheet_tab_and_slot', 'edit_bend', 'unfold_step', 'export_sheet_dxf',
] as const;

const opt = (name: string, defaultVal: TsValue = null): ArgSlot => ({ name, hasDefault: true, defaultVal });
const req = (name: string): ArgSlot => ({ name });

function pts2dOr3dToVec3List(pts: TsValue): Record<string, unknown> {
  const seq = asSequence(pts, 'points');
  if (seq.length === 0) throw new TubeScriptCompileError('Expected non-empty list of 2D/3D points.');
  const out: [number, number, number][] = [];
  for (const pt of seq) {
    const p = asSequence(pt, '2D/3D point');
    if (p.length !== 2 && p.length !== 3) {
      throw new TubeScriptCompileError(`Expected 2D (x, y) or 3D (x, y, z) point, got length ${p.length}.`);
    }
    out.push([
      parseQuantity(p[0]!, 'mm')[0],
      parseQuantity(p[1]!, 'mm')[0],
      p.length === 3 ? parseQuantity(p[2]!, 'mm')[0] : 0.0,
    ]);
  }
  return { kind: 'Vec3ListMm', val: out };
}

function edgeIndicesParam(edges: TsValue): Record<string, unknown> {
  if (edges === null) return pvObjList([0]);
  if (typeof edges === 'number') return pvObjList([requireInt(edges, 'edge')]);
  return pvObjList(edges);
}

function pt2dPv(pt: TsValue, label: string): readonly [Record<string, unknown>, Record<string, unknown>] {
  const p = asSequence(pt, label);
  if (p.length !== 2 && p.length !== 3) {
    throw new TubeScriptCompileError(`Expected 2D point (x, y) for ${label}, got length ${p.length}.`);
  }
  return [pvLen(p[0]!), pvLen(p[1]!)];
}

export function isSheetHandleValue(v: TsValue): boolean {
  if (isObjectRef(v) && v.kind === 'sheet') return true;
  if (typeof v === 'string' && v.trim().toUpperCase().startsWith('SM')) return true;
  return false;
}

export function emitSheetTabAndSlotFromArgs(
  sink: SheetOpSink, plate: TsValue, receiver: TsValue, tabCount: TsValue, tabWidth: TsValue,
  tabDepth: TsValue, clearance: TsValue, endInset: TsValue, tabFlange: TsValue, tabEdge: TsValue,
  startOffset: TsValue, endOffset: TsValue, slotFlange: TsValue, name: TsValue
): null {
  const params: Record<string, unknown> = {
    partId: pvObjRef(plate), tabFlangeId: pvInt(tabFlange), tabEdgeIndex: pvInt(tabEdge),
    instanceCount: pvInt(tabCount),
    startOffsetMm: pvLen(startOffset === null ? endInset : startOffset),
    endOffsetMm: pvLen(endOffset === null ? endInset : endOffset),
    tabLengthMm: pvLen(tabWidth), tabHeightMm: pvLen(tabDepth), slotClearanceMm: pvLen(clearance),
  };
  const isTube =
    (isObjectRef(receiver) && receiver.kind === 'tube') ||
    (typeof receiver === 'string' && receiver.trim().toUpperCase().startsWith('T'));
  if (isTube) params.targetTubeMemberId = pvObjRef(receiver);
  else { params.slotPartId = pvObjRef(receiver); params.slotHostFlangeId = pvInt(slotFlange); }
  sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'sheet.tab_and_slot', name: requireStr(name, 'name'), params });
  return null;
}

function pushOp(sink: SheetOpSink, domainTypeId: string, name: TsValue, params: Record<string, unknown>): null {
  sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId, name: requireStr(name, 'name'), params });
  return null;
}

export function invokeSheetDslMethod(
  sink: SheetOpSink, method: string, args: readonly TsValue[], kwargs: ReadonlyMap<string, TsValue>
): TsValue | undefined {
  if (method === 'sheet_rule') {
    const b = bindMethodArgs(method, [
      opt('rule_id', 'SS400-2.0-V16'), opt('thickness'), opt('radius'), opt('v_die'),
      opt('k_factor'), opt('part'), opt('keep_local_overrides', true), opt('name', 'SheetRule'),
    ], args, kwargs);
    const p: Record<string, unknown> = { ruleId: pvStr(b.get('rule_id')!), keepLocalOverrides: pvBool(b.get('keep_local_overrides')!) };
    if (b.get('thickness') !== null) p.thicknessMm = pvLen(b.get('thickness')!);
    if (b.get('radius') !== null) p.insideRadiusMm = pvLen(b.get('radius')!);
    if (b.get('v_die') !== null) p.vDieWidthMm = pvLen(b.get('v_die')!);
    if (b.get('k_factor') !== null) p.kFactor = pvLen(b.get('k_factor')!);
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.set_rule', b.get('name')!, p);
  }
  if (method === 'base_flange') {
    const b = bindMethodArgs(method, [
      opt('width', 100.0), opt('height', 60.0), opt('rule', ''), opt('outer_loop'),
      opt('open_polyline'), opt('depth', 80.0), opt('mid_plane', true), opt('plane'), opt('name', 'SheetPart'),
    ], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    const isOpen = pyTruthyValue(b.get('open_polyline')!);
    const p: Record<string, unknown> = { symbolicPartId: pvInt(sid), name: pvStr(name), isOpenContour: pvBool(isOpen) };
    const rule = requireStr(b.get('rule')!, 'rule');
    if (rule) p.ruleId = pvStr(rule);
    if (b.get('plane') !== null) p.hostPlane = parseNamedPlane(b.get('plane')!);
    if (isOpen) {
      p.extrudeDepth1Mm = pvLen(b.get('depth')!);
      p.midPlane = pvBool(b.get('mid_plane')!);
      p.openPolyline = pts2dOr3dToVec3List(b.get('open_polyline')!);
    } else if (pyTruthyValue(b.get('outer_loop')!)) {
      p.outerLoop = pts2dOr3dToVec3List(b.get('outer_loop')!);
    } else {
      p.widthMm = pvLen(b.get('width')!);
      p.heightMm = pvLen(b.get('height')!);
    }
    pushOp(sink, 'sheet.base_flange', name, p);
    return sink.ref('sheet', sid, name);
  }
  if (method === 'edge_flange') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('edges'), opt('length', 30.0), opt('angle', 90.0), opt('parent_flange', 0),
      opt('datum', 'OuterVirtualSharp'), opt('position', 'MaterialInside'), opt('direction', 'Up'),
      opt('auto_miter', true), opt('miter_gap'), opt('auto_relief', true), opt('start_inset'),
      opt('end_inset'), opt('forced_relief_depth'), opt('end_condition', 'Blind'),
      opt('weld_gap', 1.0), opt('name', 'EdgeFlange'),
    ], args, kwargs);
    const endCond = requireStr(b.get('end_condition')!, 'end_condition');
    const p: Record<string, unknown> = {
      parentFlangeId: pvInt(b.get('parent_flange')!), edgeIndices: edgeIndicesParam(b.get('edges')!),
      angleDeg: pvAng(b.get('angle')!), lengthMm: pvLen(b.get('length')!),
      lengthDatum: pvStr(b.get('datum')!), flangePosition: pvStr(b.get('position')!),
      direction: pvStr(b.get('direction')!), autoMiter: pvBool(b.get('auto_miter')!),
      autoReliefEnabled: pvBool(b.get('auto_relief')!), endCondition: pvStr(endCond),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    if (b.get('miter_gap') !== null) p.miterGapMm = pvLen(b.get('miter_gap')!);
    if (b.get('start_inset') !== null) p.startInsetMm = pvLen(b.get('start_inset')!);
    if (b.get('end_inset') !== null) p.endInsetMm = pvLen(b.get('end_inset')!);
    if (b.get('forced_relief_depth') !== null) p.forcedReliefDepthMm = pvLen(b.get('forced_relief_depth')!);
    if (endCond.toLowerCase() === 'uptostl') p.weldGapMm = pvLen(b.get('weld_gap')!);
    return pushOp(sink, 'sheet.edge_flange', b.get('name')!, p);
  }
  if (method === 'miter_flange') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('edges'), opt('profile'), opt('height', 25.0), opt('parent_flange', 0),
      opt('position', 'MaterialInside'), opt('direction', 'Up'), opt('gap'),
      opt('start_offset', 0.0), opt('end_offset', 0.0), opt('name', 'MiterFlange'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      parentFlangeId: pvInt(b.get('parent_flange')!), edgeIndices: edgeIndicesParam(b.get('edges')!),
      flangePosition: pvStr(b.get('position')!), direction: pvStr(b.get('direction')!),
      startOffsetMm: pvLen(b.get('start_offset')!), endOffsetMm: pvLen(b.get('end_offset')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    if (b.get('gap') !== null) p.gapDistanceMm = pvLen(b.get('gap')!);
    if (pyTruthyValue(b.get('profile')!)) p.profilePolyline = pts2dOr3dToVec3List(b.get('profile')!);
    else p.heightMm = pvLen(b.get('height')!);
    return pushOp(sink, 'sheet.miter_flange', b.get('name')!, p);
  }
  if (method === 'hem') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('edges'), opt('hem_type', 'Open'), opt('length', 10.0), opt('gap', 1.5),
      opt('angle', 180.0), opt('radius', 1.5), opt('parent_flange', 0), opt('position', 'MaterialInside'),
      opt('direction', 'Up'), opt('miter_gap', 0.5), opt('name', 'Hem'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      parentFlangeId: pvInt(b.get('parent_flange')!), edgeIndices: edgeIndicesParam(b.get('edges')!),
      hemType: pvStr(b.get('hem_type')!), lengthMm: pvLen(b.get('length')!), gapMm: pvLen(b.get('gap')!),
      angleDeg: pvAng(b.get('angle')!), radiusMm: pvLen(b.get('radius')!),
      flangePosition: pvStr(b.get('position')!), direction: pvStr(b.get('direction')!), miterGapMm: pvLen(b.get('miter_gap')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.hem', b.get('name')!, p);
  }
  if (method === 'jog') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('line_x', 50.0), opt('line_span', 60.0), opt('offset', 12.0), opt('angle', 90.0),
      opt('host_flange', 0), opt('fix_projected', true), opt('direction', 'Up'),
      opt('dimension_mode', 'OutsideOffset'), opt('name', 'Jog'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      hostFlangeId: pvInt(b.get('host_flange')!), jogLineXLocalMm: pvLen(b.get('line_x')!),
      lineSpanMm: pvLen(b.get('line_span')!), offsetHeightMm: pvLen(b.get('offset')!),
      angleDeg: pvAng(b.get('angle')!), fixProjectedLength: pvBool(b.get('fix_projected')!),
      direction: pvStr(b.get('direction')!), dimensionMode: pvStr(b.get('dimension_mode')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.jog', b.get('name')!, p);
  }
  if (method === 'sketched_bend') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('line_x', 50.0), opt('line_span', 60.0), opt('angle', 45.0),
      opt('host_flange', 0), opt('direction', 'Up'), opt('name', 'SketchedBend'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      hostFlangeId: pvInt(b.get('host_flange')!), bendLineXLocalMm: pvLen(b.get('line_x')!),
      lineSpanMm: pvLen(b.get('line_span')!), angleDeg: pvAng(b.get('angle')!), direction: pvStr(b.get('direction')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.sketched_bend', b.get('name')!, p);
  }
  if (method === 'closed_corner') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('flange_a', 1), opt('flange_b', 2), opt('mode', 'Butt'),
      opt('gap', 0.5), opt('overlap_ratio', 1.0), opt('name', 'ClosedCorner'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      flangeAId: pvInt(b.get('flange_a')!), flangeBId: pvInt(b.get('flange_b')!),
      mode: pvStr(b.get('mode')!), gapDistanceMm: pvLen(b.get('gap')!), overlapRatio: pvLen(b.get('overlap_ratio')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.closed_corner', b.get('name')!, p);
  }
  if (method === 'welded_corner') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('flange_a', 1), opt('flange_b', 2), opt('radius', 2.0),
      opt('stop_at_bend', true), opt('name', 'WeldedCorner'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      flangeAId: pvInt(b.get('flange_a')!), flangeBId: pvInt(b.get('flange_b')!),
      weldRadiusMm: pvLen(b.get('radius')!), stopAtBend: pvBool(b.get('stop_at_bend')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.welded_corner', b.get('name')!, p);
  }
  if (method === 'break_corner') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('flange', 0), opt('distance', 5.0), opt('is_fillet', false),
      opt('vertex_index'), opt('name', 'BreakCorner'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      flangeId: pvInt(b.get('flange')!), distanceMm: pvLen(b.get('distance')!), isFillet: pvBool(b.get('is_fillet')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    if (b.get('vertex_index') !== null) p.vertexIndex = pvInt(b.get('vertex_index')!);
    return pushOp(sink, 'sheet.break_corner', b.get('name')!, p);
  }
  if (method === 'corner_relief') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('flange_a', 1), opt('flange_b', 2), opt('kind', 'BendBulgeRelief'),
      opt('diameter', 4.5), opt('depth', 4.5), opt('name', 'CornerRelief'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      flangeAId: pvInt(b.get('flange_a')!), flangeBId: pvInt(b.get('flange_b')!),
      kind: pvStr(b.get('kind')!), diameterOrWidthMm: pvLen(b.get('diameter')!), depthMm: pvLen(b.get('depth')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.corner_relief', b.get('name')!, p);
  }
  if (method === 'normal_cut') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('center', makeTsTuple([40.0, 30.0])), opt('length', 10.0), opt('width', 10.0),
      opt('radius', 5.0), opt('kind', 'Polygon'), opt('host_flange', 0), opt('target_bend', -1), opt('name', 'NormalCut'),
    ], args, kwargs);
    const [cx, cy] = pt2dPv(b.get('center')!, 'center');
    const kLow = requireStr(b.get('kind')!, 'kind').trim().toLowerCase();
    const p: Record<string, unknown> = {
      hostFlangeId: pvInt(b.get('host_flange')!), targetBendId: pvInt(b.get('target_bend')!),
      centerX: cx, centerY: cy, lengthMm: pvLen(b.get('length')!), widthMm: pvLen(b.get('width')!),
      radiusMm: pvLen(b.get('radius')!), isCircle: pvBool(kLow === 'circle'), isSlot: pvBool(kLow === 'slot'),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.normal_cut', b.get('name')!, p);
  }
  if (method === 'bend_notch') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('bend_id', -1), opt('notch_type', 'Triangular'), opt('width', 3.0), opt('depth', 2.0), opt('name', 'BendNotch'),
    ], args, kwargs);
    const p: Record<string, unknown> = {
      bendId: pvInt(b.get('bend_id')!), notchType: pvStr(b.get('notch_type')!),
      widthMm: pvLen(b.get('width')!), depthMm: pvLen(b.get('depth')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.bend_notch', b.get('name')!, p);
  }
  if (method === 'laser_etch') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('text', 'BRK-01'), opt('origin', makeTsTuple([20.0, 20.0])),
      opt('text_height', 6.0), opt('host_flange', 0), opt('name', 'LaserEtch'),
    ], args, kwargs);
    const [ox, oy] = pt2dPv(b.get('origin')!, 'origin');
    const p: Record<string, unknown> = {
      hostFlangeId: pvInt(b.get('host_flange')!), text: pvStr(b.get('text')!),
      originX: ox, originY: oy, textHeightMm: pvLen(b.get('text_height')!),
    };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    return pushOp(sink, 'sheet.laser_etch', b.get('name')!, p);
  }
  if (method === 'sheet_tab_and_slot') {
    const b = bindMethodArgs(method, [
      req('plate'), req('receiver'), opt('tab_count', 3), opt('tab_width', 15.0), opt('tab_depth', 3.0),
      opt('clearance', 0.10), opt('end_inset', 10.0), opt('tab_flange', 0), opt('tab_edge', 0),
      opt('start_offset'), opt('end_offset'), opt('slot_flange', 0), opt('name', 'SheetTabAndSlot'),
    ], args, kwargs);
    return emitSheetTabAndSlotFromArgs(
      sink, b.get('plate')!, b.get('receiver')!, b.get('tab_count')!, b.get('tab_width')!,
      b.get('tab_depth')!, b.get('clearance')!, b.get('end_inset')!, b.get('tab_flange')!,
      b.get('tab_edge')!, b.get('start_offset')!, b.get('end_offset')!, b.get('slot_flange')!, b.get('name')!
    );
  }
  if (method === 'edit_bend') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('bend_id', 1), opt('radius'), opt('k_factor'), opt('seq'), opt('name', 'EditBend'),
    ], args, kwargs);
    const p: Record<string, unknown> = { bendId: pvInt(b.get('bend_id')!) };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    if (b.get('radius') !== null) p.insideRadiusMm = pvLen(b.get('radius')!);
    if (b.get('k_factor') !== null) p.kFactor = pvLen(b.get('k_factor')!);
    if (b.get('seq') !== null) p.sequenceOrder = pvInt(b.get('seq')!);
    return pushOp(sink, 'sheet.edit_bend', b.get('name')!, p);
  }
  if (method === 'unfold_step') {
    const b = bindMethodArgs(method, [req('step_path'), opt('name', 'UnfoldedStep')], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    pushOp(sink, 'sheet.unfold_step', name, { symbolicPartId: pvInt(sid), stepFilePath: pvStr(b.get('step_path')!) });
    return sink.ref('sheet', sid, name);
  }
  if (method === 'export_sheet_dxf') {
    const b = bindMethodArgs(method, [
      opt('part'), opt('output_path', ''), opt('force', false), opt('name', 'ExportSheetDxf'),
    ], args, kwargs);
    const p: Record<string, unknown> = { forceExport: pvBool(b.get('force')!) };
    if (b.get('part') !== null) p.partId = pvObjRef(b.get('part')!);
    const outPath = requireStr(b.get('output_path')!, 'output_path');
    if (outPath) p.outputPath = pvStr(outPath);
    return pushOp(sink, 'sheet.export_dxf', b.get('name')!, p);
  }
  return undefined;
}
