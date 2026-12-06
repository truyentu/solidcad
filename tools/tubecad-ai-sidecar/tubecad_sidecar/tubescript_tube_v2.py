"""AI Co-Pilot v2 Tube & Weldments DSL helpers (SHS/RHS, SketchChain, Tab&Slot, CornerGusset v2, WeldingJig, EndCap v2)."""

from __future__ import annotations

from typing import Any, Dict


def emit_cut_weld_tube(ws: Any, c: Any, start: Any, end: Any, od: Any = 38.0, wall: Any = 2.5,
                       role: str = "CrossBar", name: str = "CutWeldTube",
                       profile: str = "Round", width: Any = 0.0, height: Any = 0.0,
                       corner_radius: Any = 0.0, alignment: str = "Center",
                       rotation_deg: Any = 0.0, ref_up: Any = None) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicMemberId": c.pv_int(sid),
        "role": c.pv_str(role),
        "startPoint": c.pv_vec3(start),
        "endPoint": c.pv_vec3(end),
        "outerDiameterMm": c.pv_len(od),
        "wallThicknessMm": c.pv_len(wall),
    }
    if str(profile) != "Round":
        params["sectionProfile"] = c.pv_str(profile)
    w_num = c.parse_quantity(width, "mm")[0]
    h_num = c.parse_quantity(height, "mm")[0]
    cr_num = c.parse_quantity(corner_radius, "mm")[0]
    rot_num = c.parse_quantity(rotation_deg, "deg")[0]
    if w_num > 0.0:
        params["sectionWidthMm"] = c.pv_len(width)
    if h_num > 0.0:
        params["sectionHeightMm"] = c.pv_len(height)
    if cr_num > 0.0:
        params["cornerRadiusMm"] = c.pv_len(corner_radius)
    if str(alignment) != "Center":
        params["alignment"] = c.pv_str(alignment)
    if abs(rot_num) > 1e-9:
        params["rotationDeg"] = c.pv_ang(rotation_deg)
    if ref_up is not None:
        params["refUpHint"] = c.pv_vec3(ref_up)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.cut_weld_member", "name": name, "params": params})
    return c.ObjectRefHandle("tube", sid, name)


def emit_sketch_chain_tubes(ws: Any, c: Any, sketch: Any, od: Any = 38.0, wall: Any = 2.5,
                            role: str = "CrossBar", profile: str = "Round", width: Any = 0.0,
                            height: Any = 0.0, corner_radius: Any = 0.0, alignment: str = "Center",
                            rotation_deg: Any = 0.0, joint_mode: str = "Miter",
                            name_prefix: str = "ChainTube") -> None:
    params: Dict[str, Any] = {
        "sketchId": c.pv_obj_ref(sketch),
        "outerDiameterMm": c.pv_len(od),
        "wallThicknessMm": c.pv_len(wall),
        "role": c.pv_str(role),
        "jointMode": c.pv_str(joint_mode),
        "namePrefix": c.pv_str(name_prefix),
    }
    if str(profile) != "Round":
        params["sectionProfile"] = c.pv_str(profile)
    if c.parse_quantity(width, "mm")[0] > 0.0:
        params["sectionWidthMm"] = c.pv_len(width)
    if c.parse_quantity(height, "mm")[0] > 0.0:
        params["sectionHeightMm"] = c.pv_len(height)
    if c.parse_quantity(corner_radius, "mm")[0] > 0.0:
        params["cornerRadiusMm"] = c.pv_len(corner_radius)
    if str(alignment) != "Center":
        params["alignment"] = c.pv_str(alignment)
    if abs(c.parse_quantity(rotation_deg, "deg")[0]) > 1e-9:
        params["rotationDeg"] = c.pv_ang(rotation_deg)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.sketch_chain", "name": name_prefix, "params": params})


def emit_tab_and_slot(ws: Any, c: Any, plate: Any, receiver: Any, tab_count: int = 2,
                      tab_width: Any = 18.0, tab_depth: Any = 3.0, clearance: Any = 0.10,
                      end_inset: Any = 8.0, hint_point: Any = None, name: str = "TabAndSlot") -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "plateBodyId": c.pv_obj_ref(plate),
        "tabCount": c.pv_int(tab_count),
        "tabWidthMm": c.pv_len(tab_width),
        "tabDepthMm": c.pv_len(tab_depth),
        "fitClearanceMm": c.pv_len(clearance),
        "endInsetMm": c.pv_len(end_inset),
    }
    is_tube = (isinstance(receiver, c.ObjectRefHandle) and receiver.kind == "tube") or (
        isinstance(receiver, str) and receiver.strip().upper().startswith("T")
    )
    if is_tube:
        params["receiverTubeId"] = c.pv_obj_ref(receiver)
    else:
        params["receiverBodyId"] = c.pv_obj_ref(receiver)
    if hint_point is not None:
        params["hintPoint"] = c.pv_vec3(hint_point)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.tab_and_slot", "name": name, "params": params})
    res = c.ObjectRefHandle("solid", sid, name)
    ws._last_solid_handle = res
    return res


def emit_corner_gusset(ws: Any, c: Any, tube_a: Any, tube_b: Any, leg: Any = 80.0, thickness: Any = 4.0,
                       weld_gap: Any = 1.0, hole_dia: Any = 0.0, flip_a: bool = False, flip_b: bool = False,
                       tab_slot: bool = False, tab_width: Any = 20.0, tab_depth: Any = 2.5,
                       fit_clearance: Any = 0.10, name: str = "CornerGusset",
                       chamfer_nose: Any = 0.0, tab_target: str = "TubeA") -> None:
    params: Dict[str, Any] = {
        "tubeAId": c.pv_obj_ref(tube_a),
        "tubeBId": c.pv_obj_ref(tube_b),
        "legLengthMm": c.pv_len(leg),
        "thicknessMm": c.pv_len(thickness),
        "weldGapMm": c.pv_len(weld_gap),
        "lighteningHoleDiaMm": c.pv_len(hole_dia),
        "flipLegA": c.pv_bool(flip_a),
        "flipLegB": c.pv_bool(flip_b),
        "applyTabSlot": c.pv_bool(tab_slot),
        "tabWidthMm": c.pv_len(tab_width),
        "tabDepthMm": c.pv_len(tab_depth),
        "fitClearanceMm": c.pv_len(fit_clearance),
    }
    if c.parse_quantity(chamfer_nose, "mm")[0] > 0.0:
        params["chamferNoseMm"] = c.pv_len(chamfer_nose)
    if str(tab_target) != "TubeA":
        params["tabTargetMode"] = c.pv_str(tab_target)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.corner_gusset", "name": name, "params": params})


def emit_welding_jig(ws: Any, c: Any, tube_a: Any, tube_b: Any, arm_length: Any = 40.0,
                     wall_thickness: Any = 8.0, clearance: Any = 0.30, open_slot_angle: Any = 110.0,
                     avoid_adjacent_gussets: bool = True, name: str = "WeldingJig") -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "tubeAId": c.pv_obj_ref(tube_a),
        "tubeBId": c.pv_obj_ref(tube_b),
        "armLengthMm": c.pv_len(arm_length),
        "wallThicknessMm": c.pv_len(wall_thickness),
        "fdmClearanceMm": c.pv_len(clearance),
        "openSlotAngleDeg": c.pv_ang(open_slot_angle),
        "avoidAdjacentSolids": c.pv_bool(avoid_adjacent_gussets),
    }
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.welding_jig", "name": name, "params": params})
    res = c.ObjectRefHandle("solid", sid, name)
    ws._last_solid_handle = res
    return res


def emit_end_cap(ws: Any, c: Any, tube: Any, at_end: str = "FinishEnd", direction: str = "Outward",
                 thickness: Any = 3.0, setback: Any = 1.5, name: str = "TubeEndCap",
                 inset: Any = None) -> None:
    params: Dict[str, Any] = {
        "tubeId": c.pv_obj_ref(tube),
        "endSelect": c.pv_str(at_end),
        "direction": c.pv_str(direction),
        "thicknessMm": c.pv_len(thickness),
        "weldSetbackMm": c.pv_len(setback),
    }
    if inset is not None:
        params["insetDistanceMm"] = c.pv_len(inset)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.end_cap", "name": name, "params": params})
