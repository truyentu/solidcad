// apps/web-lite/src/copilot/TubeScriptTubeDsl.ts
// 10 Tube, Roll-Cage & Weldment v2 DSL Operations (SHS/RHS, SketchChain, Tab&Slot, CornerGusset v2, WeldingJig, EndCap v2) (<= 450 lines).

import {
  bindMethodArgs,
  isObjectRef,
  parseQuantity,
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjRef,
  pvStr,
  pvVec3,
  pvVec3List,
  requireStr,
  type ObjectRefHandle,
  type TsValue,
} from './TubeScriptCodecs';
import { emitSheetTabAndSlotFromArgs, isSheetHandleValue } from './TubeScriptSheetDsl';

export interface TubeOpSink {
  allocSym(): number;
  ref(kind: ObjectRefHandle['kind'], symbolicId: number, name: string): ObjectRefHandle;
  setLastSolid(h: ObjectRefHandle): void;
  readonly ops: Record<string, unknown>[];
}

export function invokeTubeDslMethod(
  sink: TubeOpSink,
  method: string,
  args: readonly TsValue[],
  kwargs: ReadonlyMap<string, TsValue>
): TsValue | undefined {
  if (method === 'bent_tube') {
    const b = bindMethodArgs('bent_tube', [
      { name: 'pi_points' }, { name: 'od', hasDefault: true, defaultVal: 48.3 },
      { name: 'wall', hasDefault: true, defaultVal: 3.0 }, { name: 'clr', hasDefault: true, defaultVal: 145.0 },
      { name: 'min_clamp', hasDefault: true, defaultVal: 75.0 }, { name: 'die_id', hasDefault: true, defaultVal: '' },
      { name: 'role', hasDefault: true, defaultVal: 'MainHoop' }, { name: 'name', hasDefault: true, defaultVal: 'BentTube' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const params: Record<string, unknown> = {
      symbolicMemberId: pvInt(sid), role: pvStr(b.get('role')!), piPoints: pvVec3List(b.get('pi_points')!),
      outerDiameterMm: pvLen(b.get('od')!), wallThicknessMm: pvLen(b.get('wall')!),
      clrMm: pvLen(b.get('clr')!), minClampLengthMm: pvLen(b.get('min_clamp')!),
    };
    const dieId = requireStr(b.get('die_id')!, 'die_id');
    if (dieId) params.dieId = pvStr(dieId);
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.bent_member', name, params });
    return sink.ref('tube', sid, name);
  }
  if (method === 'cut_weld_tube') {
    const b = bindMethodArgs('cut_weld_tube', [
      { name: 'start' }, { name: 'end' }, { name: 'od', hasDefault: true, defaultVal: 38.0 },
      { name: 'wall', hasDefault: true, defaultVal: 2.5 }, { name: 'role', hasDefault: true, defaultVal: 'CrossBar' },
      { name: 'name', hasDefault: true, defaultVal: 'CutWeldTube' },
      { name: 'profile', hasDefault: true, defaultVal: 'Round' },
      { name: 'width', hasDefault: true, defaultVal: 0.0 }, { name: 'height', hasDefault: true, defaultVal: 0.0 },
      { name: 'corner_radius', hasDefault: true, defaultVal: 0.0 },
      { name: 'alignment', hasDefault: true, defaultVal: 'Center' },
      { name: 'rotation_deg', hasDefault: true, defaultVal: 0.0 },
      { name: 'ref_up', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    const params: Record<string, unknown> = {
      symbolicMemberId: pvInt(sid), role: pvStr(b.get('role')!),
      startPoint: pvVec3(b.get('start')!), endPoint: pvVec3(b.get('end')!),
      outerDiameterMm: pvLen(b.get('od')!), wallThicknessMm: pvLen(b.get('wall')!),
    };
    const profile = requireStr(b.get('profile')!, 'profile');
    if (profile !== 'Round') params.sectionProfile = pvStr(profile);
    if (parseQuantity(b.get('width')!, 'mm')[0] > 0.0) params.sectionWidthMm = pvLen(b.get('width')!);
    if (parseQuantity(b.get('height')!, 'mm')[0] > 0.0) params.sectionHeightMm = pvLen(b.get('height')!);
    if (parseQuantity(b.get('corner_radius')!, 'mm')[0] > 0.0) params.cornerRadiusMm = pvLen(b.get('corner_radius')!);
    const alignment = requireStr(b.get('alignment')!, 'alignment');
    if (alignment !== 'Center') params.alignment = pvStr(alignment);
    if (Math.abs(parseQuantity(b.get('rotation_deg')!, 'deg')[0]) > 1e-9) params.rotationDeg = pvAng(b.get('rotation_deg')!);
    if (b.get('ref_up') !== null) params.refUpHint = pvVec3(b.get('ref_up')!);
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.cut_weld_member', name, params });
    return sink.ref('tube', sid, name);
  }
  if (method === 'sketch_chain_tubes') {
    const b = bindMethodArgs('sketch_chain_tubes', [
      { name: 'sketch' }, { name: 'od', hasDefault: true, defaultVal: 38.0 },
      { name: 'wall', hasDefault: true, defaultVal: 2.5 }, { name: 'role', hasDefault: true, defaultVal: 'CrossBar' },
      { name: 'profile', hasDefault: true, defaultVal: 'Round' },
      { name: 'width', hasDefault: true, defaultVal: 0.0 }, { name: 'height', hasDefault: true, defaultVal: 0.0 },
      { name: 'corner_radius', hasDefault: true, defaultVal: 0.0 },
      { name: 'alignment', hasDefault: true, defaultVal: 'Center' },
      { name: 'rotation_deg', hasDefault: true, defaultVal: 0.0 },
      { name: 'joint_mode', hasDefault: true, defaultVal: 'Miter' },
      { name: 'name_prefix', hasDefault: true, defaultVal: 'ChainTube' },
    ], args, kwargs);
    const prefix = requireStr(b.get('name_prefix')!, 'name_prefix');
    const params: Record<string, unknown> = {
      sketchId: pvObjRef(b.get('sketch')!), outerDiameterMm: pvLen(b.get('od')!),
      wallThicknessMm: pvLen(b.get('wall')!), role: pvStr(b.get('role')!),
      jointMode: pvStr(b.get('joint_mode')!), namePrefix: pvStr(prefix),
    };
    const profile = requireStr(b.get('profile')!, 'profile');
    if (profile !== 'Round') params.sectionProfile = pvStr(profile);
    if (parseQuantity(b.get('width')!, 'mm')[0] > 0.0) params.sectionWidthMm = pvLen(b.get('width')!);
    if (parseQuantity(b.get('height')!, 'mm')[0] > 0.0) params.sectionHeightMm = pvLen(b.get('height')!);
    if (parseQuantity(b.get('corner_radius')!, 'mm')[0] > 0.0) params.cornerRadiusMm = pvLen(b.get('corner_radius')!);
    const alignment = requireStr(b.get('alignment')!, 'alignment');
    if (alignment !== 'Center') params.alignment = pvStr(alignment);
    if (Math.abs(parseQuantity(b.get('rotation_deg')!, 'deg')[0]) > 1e-9) params.rotationDeg = pvAng(b.get('rotation_deg')!);
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.sketch_chain', name: prefix, params });
    return null;
  }
  if (method === 'tab_and_slot') {
    const b = bindMethodArgs('tab_and_slot', [
      { name: 'plate' }, { name: 'receiver' },
      { name: 'tab_count', hasDefault: true, defaultVal: 2 },
      { name: 'tab_width', hasDefault: true, defaultVal: 18.0 },
      { name: 'tab_depth', hasDefault: true, defaultVal: 3.0 },
      { name: 'clearance', hasDefault: true, defaultVal: 0.10 },
      { name: 'end_inset', hasDefault: true, defaultVal: 8.0 },
      { name: 'hint_point', hasDefault: true, defaultVal: null },
      { name: 'name', hasDefault: true, defaultVal: 'TabAndSlot' },
      { name: 'tab_flange', hasDefault: true, defaultVal: 0 },
      { name: 'tab_edge', hasDefault: true, defaultVal: 0 },
      { name: 'start_offset', hasDefault: true, defaultVal: null },
      { name: 'end_offset', hasDefault: true, defaultVal: null },
      { name: 'slot_flange', hasDefault: true, defaultVal: 0 },
    ], args, kwargs);
    if (isSheetHandleValue(b.get('plate')!)) {
      return emitSheetTabAndSlotFromArgs(
        sink, b.get('plate')!, b.get('receiver')!, b.get('tab_count')!, b.get('tab_width')!,
        b.get('tab_depth')!, b.get('clearance')!, b.get('end_inset')!, b.get('tab_flange')!,
        b.get('tab_edge')!, b.get('start_offset')!, b.get('end_offset')!, b.get('slot_flange')!, b.get('name')!
      );
    }
    const sid = sink.allocSym();
    const recv = b.get('receiver')!;
    const params: Record<string, unknown> = {
      symbolicFeatureId: pvInt(sid), plateBodyId: pvObjRef(b.get('plate')!),
      tabCount: pvInt(b.get('tab_count')!), tabWidthMm: pvLen(b.get('tab_width')!),
      tabDepthMm: pvLen(b.get('tab_depth')!), fitClearanceMm: pvLen(b.get('clearance')!),
      endInsetMm: pvLen(b.get('end_inset')!),
    };
    const isTube = (isObjectRef(recv) && recv.kind === 'tube') || (typeof recv === 'string' && recv.trim().toUpperCase().startsWith('T'));
    if (isTube) params.receiverTubeId = pvObjRef(recv);
    else params.receiverBodyId = pvObjRef(recv);
    if (b.get('hint_point') !== null) params.hintPoint = pvVec3(b.get('hint_point')!);
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.tab_and_slot', name, params });
    const h = sink.ref('solid', sid, name);
    sink.setLastSolid(h);
    return h;
  }
  if (method === 'notch') {
    const b = bindMethodArgs('notch', [
      { name: 'branch' }, { name: 'header' }, { name: 'mode', hasDefault: true, defaultVal: 'InnerDiameter' },
      { name: 'notch_type', hasDefault: true, defaultVal: 'Cope' }, { name: 'weld_gap', hasDefault: true, defaultVal: 0.0 },
      { name: 'flip_keep', hasDefault: true, defaultVal: false }, { name: 'pick_point', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const params: Record<string, unknown> = {
      branchId: pvObjRef(b.get('branch')!), headerId: pvObjRef(b.get('header')!),
      wallMode: pvStr(b.get('mode')!), notchType: pvStr(b.get('notch_type')!),
      weldGapMm: pvLen(b.get('weld_gap')!), flipKeepSide: pvBool(b.get('flip_keep')!),
    };
    if (b.get('pick_point') !== null) params.pickPoint = pvVec3(b.get('pick_point')!);
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.notch', name: 'Notch', params });
    return null;
  }
  if (method === 'auto_notch_all') {
    const b = bindMethodArgs('auto_notch_all', [
      { name: 'mode', hasDefault: true, defaultVal: 'InnerDiameter' }, { name: 'weld_gap', hasDefault: true, defaultVal: 0.0 },
    ], args, kwargs);
    sink.ops.push({
      op: 'WorkspaceDomainOp', domainTypeId: 'tube.auto_notch_all', name: 'AutoNotchAll',
      params: { wallMode: pvStr(b.get('mode')!), weldGapMm: pvLen(b.get('weld_gap')!) },
    });
    return null;
  }
  if (method === 'mirror_tube') {
    const b = bindMethodArgs('mirror_tube', [
      { name: 'source' }, { name: 'plane', hasDefault: true, defaultVal: 'YZ' },
      { name: 'name', hasDefault: true, defaultVal: 'MirroredTube' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({
      op: 'WorkspaceDomainOp', domainTypeId: 'tube.mirror', name,
      params: { symbolicMemberId: pvInt(sid), sourceMemberId: pvObjRef(b.get('source')!), planeName: pvStr(b.get('plane')!) },
    });
    return sink.ref('tube', sid, name);
  }
  if (method === 'corner_gusset') {
    const b = bindMethodArgs('corner_gusset', [
      { name: 'tube_a' }, { name: 'tube_b' }, { name: 'leg', hasDefault: true, defaultVal: 80.0 },
      { name: 'thickness', hasDefault: true, defaultVal: 4.0 }, { name: 'weld_gap', hasDefault: true, defaultVal: 1.0 },
      { name: 'hole_dia', hasDefault: true, defaultVal: 0.0 }, { name: 'flip_a', hasDefault: true, defaultVal: false },
      { name: 'flip_b', hasDefault: true, defaultVal: false }, { name: 'tab_slot', hasDefault: true, defaultVal: false },
      { name: 'tab_width', hasDefault: true, defaultVal: 20.0 }, { name: 'tab_depth', hasDefault: true, defaultVal: 2.5 },
      { name: 'fit_clearance', hasDefault: true, defaultVal: 0.10 }, { name: 'name', hasDefault: true, defaultVal: 'CornerGusset' },
      { name: 'chamfer_nose', hasDefault: true, defaultVal: 0.0 }, { name: 'tab_target', hasDefault: true, defaultVal: 'TubeA' },
    ], args, kwargs);
    const name = requireStr(b.get('name')!, 'name');
    const params: Record<string, unknown> = {
      tubeAId: pvObjRef(b.get('tube_a')!), tubeBId: pvObjRef(b.get('tube_b')!),
      legLengthMm: pvLen(b.get('leg')!), thicknessMm: pvLen(b.get('thickness')!),
      weldGapMm: pvLen(b.get('weld_gap')!), lighteningHoleDiaMm: pvLen(b.get('hole_dia')!),
      flipLegA: pvBool(b.get('flip_a')!), flipLegB: pvBool(b.get('flip_b')!),
      applyTabSlot: pvBool(b.get('tab_slot')!), tabWidthMm: pvLen(b.get('tab_width')!),
      tabDepthMm: pvLen(b.get('tab_depth')!), fitClearanceMm: pvLen(b.get('fit_clearance')!),
    };
    if (parseQuantity(b.get('chamfer_nose')!, 'mm')[0] > 0.0) params.chamferNoseMm = pvLen(b.get('chamfer_nose')!);
    const tabTarget = requireStr(b.get('tab_target')!, 'tab_target');
    if (tabTarget !== 'TubeA') params.tabTargetMode = pvStr(tabTarget);
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.corner_gusset', name, params });
    return null;
  }
  if (method === 'welding_jig') {
    const b = bindMethodArgs('welding_jig', [
      { name: 'tube_a' }, { name: 'tube_b' },
      { name: 'arm_length', hasDefault: true, defaultVal: 40.0 },
      { name: 'wall_thickness', hasDefault: true, defaultVal: 8.0 },
      { name: 'clearance', hasDefault: true, defaultVal: 0.30 },
      { name: 'open_slot_angle', hasDefault: true, defaultVal: 110.0 },
      { name: 'avoid_adjacent_gussets', hasDefault: true, defaultVal: true },
      { name: 'name', hasDefault: true, defaultVal: 'WeldingJig' },
    ], args, kwargs);
    const sid = sink.allocSym();
    const name = requireStr(b.get('name')!, 'name');
    sink.ops.push({
      op: 'WorkspaceDomainOp', domainTypeId: 'tube.welding_jig', name,
      params: {
        symbolicFeatureId: pvInt(sid), tubeAId: pvObjRef(b.get('tube_a')!), tubeBId: pvObjRef(b.get('tube_b')!),
        armLengthMm: pvLen(b.get('arm_length')!), wallThicknessMm: pvLen(b.get('wall_thickness')!),
        fdmClearanceMm: pvLen(b.get('clearance')!), openSlotAngleDeg: pvAng(b.get('open_slot_angle')!),
        avoidAdjacentSolids: pvBool(b.get('avoid_adjacent_gussets')!),
      },
    });
    const h = sink.ref('solid', sid, name);
    sink.setLastSolid(h);
    return h;
  }
  if (method === 'end_cap') {
    const b = bindMethodArgs('end_cap', [
      { name: 'tube' }, { name: 'at_end', hasDefault: true, defaultVal: 'FinishEnd' },
      { name: 'direction', hasDefault: true, defaultVal: 'Outward' }, { name: 'thickness', hasDefault: true, defaultVal: 3.0 },
      { name: 'setback', hasDefault: true, defaultVal: 1.5 }, { name: 'name', hasDefault: true, defaultVal: 'TubeEndCap' },
      { name: 'inset', hasDefault: true, defaultVal: null },
    ], args, kwargs);
    const name = requireStr(b.get('name')!, 'name');
    const params: Record<string, unknown> = {
      tubeId: pvObjRef(b.get('tube')!), endSelect: pvStr(b.get('at_end')!),
      direction: pvStr(b.get('direction')!), thicknessMm: pvLen(b.get('thickness')!),
      weldSetbackMm: pvLen(b.get('setback')!),
    };
    if (b.get('inset') !== null) params.insetDistanceMm = pvLen(b.get('inset')!);
    sink.ops.push({ op: 'WorkspaceDomainOp', domainTypeId: 'tube.end_cap', name, params });
    return null;
  }
  return undefined;
}
