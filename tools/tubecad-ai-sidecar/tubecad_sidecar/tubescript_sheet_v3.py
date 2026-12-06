"""Sheet Metal Wave 3 (TubeScript v3) DSL helpers — 1:1 lockstep with TubeScriptSheetDsl.ts."""

from __future__ import annotations

from typing import Any, Dict, List


def _pts2d_or_3d_to_vec3_list(c: Any, pts: Any) -> Dict[str, Any]:
    if not isinstance(pts, (list, tuple)) or not pts:
        raise c.TubeScriptCompileError("Expected non-empty list of 2D/3D points.")
    out: List[List[float]] = []
    for pt in pts:
        if not isinstance(pt, (list, tuple)) or len(pt) not in (2, 3):
            raise c.TubeScriptCompileError(f"Expected 2D (x, y) or 3D (x, y, z) point, got {pt!r}")
        x = c.parse_quantity(pt[0], "mm")[0]
        y = c.parse_quantity(pt[1], "mm")[0]
        z = c.parse_quantity(pt[2], "mm")[0] if len(pt) == 3 else 0.0
        out.append([x, y, z])
    return {"kind": "Vec3ListMm", "val": out}


def _edge_indices_param(c: Any, edges: Any) -> Dict[str, Any]:
    if edges is None:
        return c.pv_obj_list([0])
    if isinstance(edges, int) and not isinstance(edges, bool):
        return c.pv_obj_list([edges])
    return c.pv_obj_list(list(edges))


def _pt2d_pv(c: Any, pt: Any, label: str) -> Any:
    if not isinstance(pt, (list, tuple)) or len(pt) not in (2, 3):
        raise c.TubeScriptCompileError(f"Expected 2D point (x, y) for {label}, got {pt!r}")
    return c.pv_len(pt[0]), c.pv_len(pt[1])


def is_sheet_handle(c: Any, val: Any) -> bool:
    if isinstance(val, c.ObjectRefHandle) and val.kind == "sheet":
        return True
    if isinstance(val, str) and val.strip().upper().startswith("SM"):
        return True
    return False


def emit_sheet_rule(
    ws: Any, c: Any, rule_id: str = "SS400-2.0-V16", thickness: Any = None, radius: Any = None,
    v_die: Any = None, k_factor: Any = None, part: Any = None, keep_local_overrides: bool = True,
    name: str = "SheetRule",
) -> None:
    params: Dict[str, Any] = {
        "ruleId": c.pv_str(rule_id),
        "keepLocalOverrides": c.pv_bool(keep_local_overrides),
    }
    if thickness is not None:
        params["thicknessMm"] = c.pv_len(thickness)
    if radius is not None:
        params["insideRadiusMm"] = c.pv_len(radius)
    if v_die is not None:
        params["vDieWidthMm"] = c.pv_len(v_die)
    if k_factor is not None:
        params["kFactor"] = c.pv_len(k_factor)
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.set_rule", "name": str(name), "params": params})


def emit_base_flange(
    ws: Any, c: Any, width: Any = 100.0, height: Any = 60.0, rule: str = "",
    outer_loop: Any = None, open_polyline: Any = None, depth: Any = 80.0,
    mid_plane: bool = True, plane: Any = None, name: str = "SheetPart",
) -> Any:
    sid = ws._alloc_sym()
    is_open = bool(open_polyline)
    params: Dict[str, Any] = {
        "symbolicPartId": c.pv_int(sid),
        "name": c.pv_str(name),
        "isOpenContour": c.pv_bool(is_open),
    }
    if str(rule):
        params["ruleId"] = c.pv_str(rule)
    if plane is not None:
        params["hostPlane"] = c.parse_named_plane(plane)
    if is_open:
        params["extrudeDepth1Mm"] = c.pv_len(depth)
        params["midPlane"] = c.pv_bool(mid_plane)
        params["openPolyline"] = _pts2d_or_3d_to_vec3_list(c, open_polyline)
    elif outer_loop:
        params["outerLoop"] = _pts2d_or_3d_to_vec3_list(c, outer_loop)
    else:
        params["widthMm"] = c.pv_len(width)
        params["heightMm"] = c.pv_len(height)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.base_flange", "name": str(name), "params": params})
    return c.ObjectRefHandle("sheet", sid, str(name))


def emit_edge_flange(
    ws: Any, c: Any, part: Any = None, edges: Any = None, length: Any = 30.0, angle: Any = 90.0,
    parent_flange: int = 0, datum: str = "OuterVirtualSharp", position: str = "MaterialInside",
    direction: str = "Up", auto_miter: bool = True, miter_gap: Any = None, auto_relief: bool = True,
    start_inset: Any = None, end_inset: Any = None, forced_relief_depth: Any = None,
    end_condition: str = "Blind", weld_gap: Any = 1.0, name: str = "EdgeFlange",
) -> None:
    params: Dict[str, Any] = {
        "parentFlangeId": c.pv_int(parent_flange),
        "edgeIndices": _edge_indices_param(c, edges),
        "angleDeg": c.pv_ang(angle),
        "lengthMm": c.pv_len(length),
        "lengthDatum": c.pv_str(datum),
        "flangePosition": c.pv_str(position),
        "direction": c.pv_str(direction),
        "autoMiter": c.pv_bool(auto_miter),
        "autoReliefEnabled": c.pv_bool(auto_relief),
        "endCondition": c.pv_str(end_condition),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    if miter_gap is not None:
        params["miterGapMm"] = c.pv_len(miter_gap)
    if start_inset is not None:
        params["startInsetMm"] = c.pv_len(start_inset)
    if end_inset is not None:
        params["endInsetMm"] = c.pv_len(end_inset)
    if forced_relief_depth is not None:
        params["forcedReliefDepthMm"] = c.pv_len(forced_relief_depth)
    if str(end_condition).lower() == "uptostl":
        params["weldGapMm"] = c.pv_len(weld_gap)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.edge_flange", "name": str(name), "params": params})


def emit_miter_flange(
    ws: Any, c: Any, part: Any = None, edges: Any = None, profile: Any = None, height: Any = 25.0,
    parent_flange: int = 0, position: str = "MaterialInside", direction: str = "Up",
    gap: Any = None, start_offset: Any = 0.0, end_offset: Any = 0.0, name: str = "MiterFlange",
) -> None:
    params: Dict[str, Any] = {
        "parentFlangeId": c.pv_int(parent_flange),
        "edgeIndices": _edge_indices_param(c, edges),
        "flangePosition": c.pv_str(position),
        "direction": c.pv_str(direction),
        "startOffsetMm": c.pv_len(start_offset),
        "endOffsetMm": c.pv_len(end_offset),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    if gap is not None:
        params["gapDistanceMm"] = c.pv_len(gap)
    if profile:
        params["profilePolyline"] = _pts2d_or_3d_to_vec3_list(c, profile)
    else:
        params["heightMm"] = c.pv_len(height)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.miter_flange", "name": str(name), "params": params})


def emit_hem(
    ws: Any, c: Any, part: Any = None, edges: Any = None, hem_type: str = "Open", length: Any = 10.0,
    gap: Any = 1.5, angle: Any = 180.0, radius: Any = 1.5, parent_flange: int = 0,
    position: str = "MaterialInside", direction: str = "Up", miter_gap: Any = 0.5, name: str = "Hem",
) -> None:
    params: Dict[str, Any] = {
        "parentFlangeId": c.pv_int(parent_flange),
        "edgeIndices": _edge_indices_param(c, edges),
        "hemType": c.pv_str(hem_type),
        "lengthMm": c.pv_len(length),
        "gapMm": c.pv_len(gap),
        "angleDeg": c.pv_ang(angle),
        "radiusMm": c.pv_len(radius),
        "flangePosition": c.pv_str(position),
        "direction": c.pv_str(direction),
        "miterGapMm": c.pv_len(miter_gap),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.hem", "name": str(name), "params": params})


def emit_jog(
    ws: Any, c: Any, part: Any = None, line_x: Any = 50.0, line_span: Any = 60.0, offset: Any = 12.0,
    angle: Any = 90.0, host_flange: int = 0, fix_projected: bool = True, direction: str = "Up",
    dimension_mode: str = "OutsideOffset", name: str = "Jog",
) -> None:
    params: Dict[str, Any] = {
        "hostFlangeId": c.pv_int(host_flange),
        "jogLineXLocalMm": c.pv_len(line_x),
        "lineSpanMm": c.pv_len(line_span),
        "offsetHeightMm": c.pv_len(offset),
        "angleDeg": c.pv_ang(angle),
        "fixProjectedLength": c.pv_bool(fix_projected),
        "direction": c.pv_str(direction),
        "dimensionMode": c.pv_str(dimension_mode),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.jog", "name": str(name), "params": params})


def emit_sketched_bend(
    ws: Any, c: Any, part: Any = None, line_x: Any = 50.0, line_span: Any = 60.0, angle: Any = 45.0,
    host_flange: int = 0, direction: str = "Up", name: str = "SketchedBend",
) -> None:
    params: Dict[str, Any] = {
        "hostFlangeId": c.pv_int(host_flange),
        "bendLineXLocalMm": c.pv_len(line_x),
        "lineSpanMm": c.pv_len(line_span),
        "angleDeg": c.pv_ang(angle),
        "direction": c.pv_str(direction),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.sketched_bend", "name": str(name), "params": params})


def emit_closed_corner(
    ws: Any, c: Any, part: Any = None, flange_a: int = 1, flange_b: int = 2, mode: str = "Butt",
    gap: Any = 0.5, overlap_ratio: Any = 1.0, name: str = "ClosedCorner",
) -> None:
    params: Dict[str, Any] = {
        "flangeAId": c.pv_int(flange_a),
        "flangeBId": c.pv_int(flange_b),
        "mode": c.pv_str(mode),
        "gapDistanceMm": c.pv_len(gap),
        "overlapRatio": c.pv_len(overlap_ratio),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.closed_corner", "name": str(name), "params": params})


def emit_welded_corner(
    ws: Any, c: Any, part: Any = None, flange_a: int = 1, flange_b: int = 2, radius: Any = 2.0,
    stop_at_bend: bool = True, name: str = "WeldedCorner",
) -> None:
    params: Dict[str, Any] = {
        "flangeAId": c.pv_int(flange_a),
        "flangeBId": c.pv_int(flange_b),
        "weldRadiusMm": c.pv_len(radius),
        "stopAtBend": c.pv_bool(stop_at_bend),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.welded_corner", "name": str(name), "params": params})


def emit_break_corner(
    ws: Any, c: Any, part: Any = None, flange: int = 0, distance: Any = 5.0,
    is_fillet: bool = False, vertex_index: Any = None, name: str = "BreakCorner",
) -> None:
    params: Dict[str, Any] = {
        "flangeId": c.pv_int(flange),
        "distanceMm": c.pv_len(distance),
        "isFillet": c.pv_bool(is_fillet),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    if vertex_index is not None:
        params["vertexIndex"] = c.pv_int(vertex_index)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.break_corner", "name": str(name), "params": params})


def emit_corner_relief(
    ws: Any, c: Any, part: Any = None, flange_a: int = 1, flange_b: int = 2,
    kind: str = "BendBulgeRelief", diameter: Any = 4.5, depth: Any = 4.5, name: str = "CornerRelief",
) -> None:
    params: Dict[str, Any] = {
        "flangeAId": c.pv_int(flange_a),
        "flangeBId": c.pv_int(flange_b),
        "kind": c.pv_str(kind),
        "diameterOrWidthMm": c.pv_len(diameter),
        "depthMm": c.pv_len(depth),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.corner_relief", "name": str(name), "params": params})


def emit_normal_cut(
    ws: Any, c: Any, part: Any = None, center: Any = (40.0, 30.0), length: Any = 10.0,
    width: Any = 10.0, radius: Any = 5.0, kind: str = "Polygon", host_flange: int = 0,
    target_bend: int = -1, name: str = "NormalCut",
) -> None:
    cx, cy = _pt2d_pv(c, center, "center")
    k_low = str(kind).strip().lower()
    params: Dict[str, Any] = {
        "hostFlangeId": c.pv_int(host_flange),
        "targetBendId": c.pv_int(target_bend),
        "centerX": cx,
        "centerY": cy,
        "lengthMm": c.pv_len(length),
        "widthMm": c.pv_len(width),
        "radiusMm": c.pv_len(radius),
        "isCircle": c.pv_bool(k_low == "circle"),
        "isSlot": c.pv_bool(k_low == "slot"),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.normal_cut", "name": str(name), "params": params})


def emit_bend_notch(
    ws: Any, c: Any, part: Any = None, bend_id: int = -1, notch_type: str = "Triangular",
    width: Any = 3.0, depth: Any = 2.0, name: str = "BendNotch",
) -> None:
    params: Dict[str, Any] = {
        "bendId": c.pv_int(bend_id),
        "notchType": c.pv_str(notch_type),
        "widthMm": c.pv_len(width),
        "depthMm": c.pv_len(depth),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.bend_notch", "name": str(name), "params": params})


def emit_laser_etch(
    ws: Any, c: Any, part: Any = None, text: str = "BRK-01", origin: Any = (20.0, 20.0),
    text_height: Any = 6.0, host_flange: int = 0, name: str = "LaserEtch",
) -> None:
    ox, oy = _pt2d_pv(c, origin, "origin")
    params: Dict[str, Any] = {
        "hostFlangeId": c.pv_int(host_flange),
        "text": c.pv_str(text),
        "originX": ox,
        "originY": oy,
        "textHeightMm": c.pv_len(text_height),
    }
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.laser_etch", "name": str(name), "params": params})


def emit_sheet_tab_and_slot(
    ws: Any, c: Any, plate: Any, receiver: Any, tab_count: int = 3, tab_width: Any = 15.0,
    tab_depth: Any = 3.0, clearance: Any = 0.10, end_inset: Any = 10.0, tab_flange: int = 0,
    tab_edge: int = 0, start_offset: Any = None, end_offset: Any = None, slot_flange: int = 0,
    name: str = "SheetTabAndSlot",
) -> None:
    so = end_inset if start_offset is None else start_offset
    eo = end_inset if end_offset is None else end_offset
    params: Dict[str, Any] = {
        "partId": c.pv_obj_ref(plate),
        "tabFlangeId": c.pv_int(tab_flange),
        "tabEdgeIndex": c.pv_int(tab_edge),
        "instanceCount": c.pv_int(tab_count),
        "startOffsetMm": c.pv_len(so),
        "endOffsetMm": c.pv_len(eo),
        "tabLengthMm": c.pv_len(tab_width),
        "tabHeightMm": c.pv_len(tab_depth),
        "slotClearanceMm": c.pv_len(clearance),
    }
    is_tube = (isinstance(receiver, c.ObjectRefHandle) and receiver.kind == "tube") or (
        isinstance(receiver, str) and receiver.strip().upper().startswith("T")
    )
    if is_tube:
        params["targetTubeMemberId"] = c.pv_obj_ref(receiver)
    else:
        params["slotPartId"] = c.pv_obj_ref(receiver)
        params["slotHostFlangeId"] = c.pv_int(slot_flange)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.tab_and_slot", "name": str(name), "params": params})


def emit_edit_bend(
    ws: Any, c: Any, part: Any = None, bend_id: int = 1, radius: Any = None,
    k_factor: Any = None, seq: Any = None, name: str = "EditBend",
) -> None:
    params: Dict[str, Any] = {"bendId": c.pv_int(bend_id)}
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    if radius is not None:
        params["insideRadiusMm"] = c.pv_len(radius)
    if k_factor is not None:
        params["kFactor"] = c.pv_len(k_factor)
    if seq is not None:
        params["sequenceOrder"] = c.pv_int(seq)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.edit_bend", "name": str(name), "params": params})


def emit_unfold_step(ws: Any, c: Any, step_path: str, name: str = "UnfoldedStep") -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicPartId": c.pv_int(sid),
        "stepFilePath": c.pv_str(step_path),
    }
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.unfold_step", "name": str(name), "params": params})
    return c.ObjectRefHandle("sheet", sid, str(name))


def emit_export_sheet_dxf(
    ws: Any, c: Any, part: Any = None, output_path: str = "", force: bool = False,
    name: str = "ExportSheetDxf",
) -> None:
    params: Dict[str, Any] = {"forceExport": c.pv_bool(force)}
    if part is not None:
        params["partId"] = c.pv_obj_ref(part)
    if str(output_path):
        params["outputPath"] = c.pv_str(output_path)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "sheet.export_dxf", "name": str(name), "params": params})
