"""Surface / Sub-D Wave 1 (TubeScript v4) DSL helpers — 1:1 lockstep with TubeScriptSurfaceDsl.ts."""

from __future__ import annotations

import json
import math
from typing import Any, Dict, List


def _normalize_js_json(val: Any) -> Any:
    if isinstance(val, bool) or val is None:
        return val
    if isinstance(val, float):
        if math.isfinite(val) and val.is_integer():
            return int(val)
        return val
    if isinstance(val, list):
        return [_normalize_js_json(x) for x in val]
    if isinstance(val, dict):
        return {k: _normalize_js_json(v) for k, v in val.items()}
    return val


def _json_compact(val: Any) -> str:
    return json.dumps(_normalize_js_json(val), separators=(",", ":"), ensure_ascii=True)


def _encode_profiles_json(c: Any, profiles: Any) -> str:
    loops: List[List[List[float]]] = []
    for lp in profiles:
        pts: List[List[float]] = []
        for p in lp:
            pts.append(c.pv_vec3(p)["val"])
        loops.append(pts)
    return _json_compact(loops)


def _encode_edges_json(c: Any, edges: Any) -> str:
    out: List[List[int]] = []
    for e in edges:
        if not isinstance(e, (list, tuple)) or len(e) != 2:
            raise c.TubeScriptCompileError("Expected 2-int edge pair (v0, v1) in edges.")
        out.append([int(e[0]), int(e[1])])
    return _json_compact(out)


def _encode_curves_2d_json(c: Any, curves: Any, default_closed: bool) -> str:
    out: List[Dict[str, Any]] = []
    for cv in curves:
        if isinstance(cv, dict):
            pts = [[c.parse_quantity(p[0], "mm")[0], c.parse_quantity(p[1], "mm")[0]] for p in cv.get("points", [])]
            out.append({"closed": bool(cv.get("closed", default_closed)), "points": pts})
        else:
            pts = [[c.parse_quantity(p[0], "mm")[0], c.parse_quantity(p[1], "mm")[0]] for p in cv]
            out.append({"closed": bool(default_closed), "points": pts})
    return _json_compact(out)


def emit_subd_primitive(
    ws: Any, c: Any, kind: str = "CurvedPatch", size_x: Any = 200.0, size_y: Any = 150.0, size_z: Any = 80.0,
    nx: int = 6, ny: int = 6, nz: int = 2, bulge: Any = 18.0, radius: Any = 120.0, height: Any = 160.0,
    radial_segs: int = 12, height_segs: int = 4, capped: bool = False, center: Any = (0, 0, 0),
    thicken: bool = False, thickness: Any = 2.5, inward: bool = True, rim: str = "SoftBevel",
    mold_clearance: Any = 0.0, keep_open_shell: bool = False, preset: str = "Normal",
    draft_check: bool = False, draft_pull_dir: Any = (0, 0, 1), min_draft_deg: Any = 2.0,
    inject_fold: bool = False, name: str = "SubDFairing",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "primitiveKind": c.pv_str(kind),
        "sizeXMm": c.pv_len(size_x),
        "sizeYMm": c.pv_len(size_y),
        "sizeZMm": c.pv_len(size_z),
        "nx": c.pv_int(nx),
        "ny": c.pv_int(ny),
        "nz": c.pv_int(nz),
        "bulgeMm": c.pv_len(bulge),
        "radiusMm": c.pv_len(radius),
        "heightMm": c.pv_len(height),
        "radialSegs": c.pv_int(radial_segs),
        "heightSegs": c.pv_int(height_segs),
        "capped": c.pv_bool(capped),
        "center": c.pv_vec3(center),
        "thickenEnabled": c.pv_bool(thicken),
        "thicknessMm": c.pv_len(thickness),
        "inward": c.pv_bool(inward),
        "rimProfile": c.pv_str(rim),
        "moldClearanceOffsetMm": c.pv_len(mold_clearance),
        "keepOpenShell": c.pv_bool(keep_open_shell),
        "preset": c.pv_str(preset),
        "draftCheckEnabled": c.pv_bool(draft_check),
        "draftPullDir": c.pv_vec3(draft_pull_dir),
        "minDraftDeg": c.pv_ang(min_draft_deg),
    }
    if inject_fold:
        params["injectSelfIntersectFold"] = c.pv_bool(True)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_primitive", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_loft(
    ws: Any, c: Any, profiles: Any = None, length: Any = 220.0, start_radius: Any = 45.0,
    end_radius: Any = 65.0, u_spans: int = 12, v_spans: int = 2, closed_loop: bool = False,
    align_seams: bool = True, keep_open_shell: bool = True, name: str = "SubDLoft",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "lengthMm": c.pv_len(length),
        "startRadiusMm": c.pv_len(start_radius),
        "endRadiusMm": c.pv_len(end_radius),
        "uSpans": c.pv_int(u_spans),
        "vSpansPerSeg": c.pv_int(v_spans),
        "closedLoop": c.pv_bool(closed_loop),
        "alignSeams": c.pv_bool(align_seams),
        "keepOpenShell": c.pv_bool(keep_open_shell),
    }
    if profiles:
        params["profilesJson"] = c.pv_str(_encode_profiles_json(c, profiles))
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_loft", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_offset_wrap(
    ws: Any, c: Any, offset: Any = 12.0, target_quads: int = 120, coverage: str = "FullWrap",
    use_symmetry: bool = False, bounds_min: Any = None, bounds_max: Any = None,
    synthetic_preset: str = "", keep_open_shell: bool = False, name: str = "SubDOffsetWrap",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "offsetMm": c.pv_len(offset),
        "targetQuads": c.pv_int(target_quads),
        "coverage": c.pv_str(coverage),
        "useSymmetryPlane": c.pv_bool(use_symmetry),
        "keepOpenShell": c.pv_bool(keep_open_shell),
    }
    if bounds_min is not None:
        params["boundsMin"] = c.pv_vec3(bounds_min)
    if bounds_max is not None:
        params["boundsMax"] = c.pv_vec3(bounds_max)
    if str(synthetic_preset):
        params["syntheticPreset"] = c.pv_str(synthetic_preset)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_offset_wrap", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_scan_smart_roi(
    ws: Any, c: Any, mode: str = "Box", min_pt: Any = None, max_pt: Any = None,
    plane_origin: Any = None, plane_normal: Any = None, seed_point: Any = None,
    max_dihedral_deg: Any = 18.0, preserve_holes: bool = True, feature: Any = None,
    name: str = "ScanSmartRoi",
) -> None:
    params: Dict[str, Any] = {
        "mode": c.pv_str(mode),
        "maxDihedralDeg": c.pv_ang(max_dihedral_deg),
        "preserveHoles": c.pv_bool(preserve_holes),
    }
    if min_pt is not None:
        params["minMm"] = c.pv_vec3(min_pt)
    if max_pt is not None:
        params["maxMm"] = c.pv_vec3(max_pt)
    if plane_origin is not None:
        params["planeOrigin"] = c.pv_vec3(plane_origin)
    if plane_normal is not None:
        params["planeNormal"] = c.pv_vec3(plane_normal)
    if seed_point is not None:
        params["seedPoint"] = c.pv_vec3(seed_point)
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.scan_smart_roi", "name": str(name), "params": params})


def emit_auto_quad_wrap(
    ws: Any, c: Any, target_faces: int = 300, crease_angle: Any = 35.0, align_boundaries: bool = True,
    pure_quad: bool = True, use_symmetry_guide: bool = False, synthetic_preset: str = "",
    size_x: Any = 240.0, size_y: Any = 180.0, bulge: Any = 22.0, grid_u: int = 24, grid_v: int = 20,
    center: Any = (0, 0, 0), keep_open_shell: bool = True, preset: str = "Normal", name: str = "AutoQuadWrap",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "targetFaces": c.pv_int(target_faces),
        "creaseAngleDeg": c.pv_ang(crease_angle),
        "alignToBoundaries": c.pv_bool(align_boundaries),
        "pureQuad": c.pv_bool(pure_quad),
        "useSymmetryGuide": c.pv_bool(use_symmetry_guide),
        "sizeXMm": c.pv_len(size_x),
        "sizeYMm": c.pv_len(size_y),
        "bulgeMm": c.pv_len(bulge),
        "gridU": c.pv_int(grid_u),
        "gridV": c.pv_int(grid_v),
        "center": c.pv_vec3(center),
        "keepOpenShell": c.pv_bool(keep_open_shell),
        "preset": c.pv_str(preset),
    }
    if str(synthetic_preset):
        params["syntheticPreset"] = c.pv_str(synthetic_preset)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.auto_quad_wrap", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_crease_edges(
    ws: Any, c: Any, feature: Any = None, edges: Any = None, selection_mode: str = "Boundary",
    crease_percent: Any = 80.0, auto_fade_darts: bool = True, name: str = "CreaseEdges",
) -> None:
    params: Dict[str, Any] = {
        "selectionMode": c.pv_str(selection_mode),
        "creasePercent": c.pv_len(crease_percent),
        "autoFadeDartTips": c.pv_bool(auto_fade_darts),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if edges:
        params["edgesJson"] = c.pv_str(_encode_edges_json(c, edges))
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.crease_edges", "name": str(name), "params": params})


def emit_live_symmetry(
    ws: Any, c: Any, feature: Any = None, plane: str = "YZ", origin: Any = (0, 0, 0),
    normal: Any = None, mode: str = "MirrorDuplicate", weld_tol: Any = 0.50,
    lock_g1: bool = True, name: str = "LiveSymmetry",
) -> None:
    params: Dict[str, Any] = {
        "planeName": c.pv_str(plane),
        "origin": c.pv_vec3(origin),
        "mode": c.pv_str(mode),
        "weldToleranceMm": c.pv_len(weld_tol),
        "lockG1Tangent": c.pv_bool(lock_g1),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if normal is not None:
        params["normal"] = c.pv_vec3(normal)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.live_symmetry", "name": str(name), "params": params})


def emit_flatten_pad(
    ws: Any, c: Any, feature: Any = None, faces: Any = None, center: Any = (0, 0, 0),
    radius: Any = 35.0, mode: str = "BestFit", plane_origin: Any = None, plane_normal: Any = None,
    tag_flat_pad: bool = True, name: str = "FlattenPad",
) -> None:
    params: Dict[str, Any] = {
        "regionCenter": c.pv_vec3(center),
        "regionRadiusMm": c.pv_len(radius),
        "mode": c.pv_str(mode),
        "tagAsSubDFlatPad": c.pv_bool(tag_flat_pad),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if faces:
        params["faceIndices"] = c.pv_obj_list(faces)
    if plane_origin is not None:
        params["planeOrigin"] = c.pv_vec3(plane_origin)
    if plane_normal is not None:
        params["planeNormal"] = c.pv_vec3(plane_normal)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.flatten_pad", "name": str(name), "params": params})


def emit_keepout_guard(
    ws: Any, c: Any, feature: Any = None, sources: Any = None, min_clearance: Any = 15.0,
    include_all_tubes: bool = False, include_scan: bool = False, replace: bool = False,
    name: str = "KeepOutGuard",
) -> None:
    params: Dict[str, Any] = {
        "minClearanceMm": c.pv_len(min_clearance),
        "includeAllTubes": c.pv_bool(include_all_tubes),
        "includeScan": c.pv_bool(include_scan),
        "replaceExisting": c.pv_bool(replace),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if sources:
        params["sourceObjectIds"] = c.pv_obj_list(sources)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.keepout_guard", "name": str(name), "params": params})


def emit_wheel_arch_envelopes(
    ws: Any, c: Any, feature: Any = None, tire_od: Any = 680.0, tire_width: Any = 245.0,
    bump: Any = 90.0, rebound: Any = 70.0, front_steer: Any = 35.0, rear_steer: Any = 0.0,
    wheelbase: Any = 2600.0, track_front: Any = 1580.0, track_rear: Any = 1600.0,
    hub_z: Any = 340.0, chassis_origin: Any = (0, 0, 0), name: str = "WheelArchEnvelopes",
) -> None:
    params: Dict[str, Any] = {
        "tireOdMm": c.pv_len(tire_od),
        "tireWidthMm": c.pv_len(tire_width),
        "bumpMm": c.pv_len(bump),
        "reboundMm": c.pv_len(rebound),
        "frontSteerDeg": c.pv_ang(front_steer),
        "rearSteerDeg": c.pv_ang(rear_steer),
        "wheelbaseMm": c.pv_len(wheelbase),
        "trackFrontMm": c.pv_len(track_front),
        "trackRearMm": c.pv_len(track_rear),
        "hubZMm": c.pv_len(hub_z),
        "chassisOrigin": c.pv_vec3(chassis_origin),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.wheel_arch_envelopes", "name": str(name), "params": params})


def emit_auto_push_out(
    ws: Any, c: Any, feature: Any = None, min_clearance: Any = None, include_thickness: bool = True,
    inward_thickness: Any = None, smooth_weight: Any = 0.15, max_iterations: int = 12,
    name: str = "AutoPushOut",
) -> None:
    params: Dict[str, Any] = {
        "includeThickness": c.pv_bool(include_thickness),
        "smoothWeight": c.pv_len(smooth_weight),
        "maxIterations": c.pv_int(max_iterations),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if min_clearance is not None:
        params["minClearanceMm"] = c.pv_len(min_clearance)
    if inward_thickness is not None:
        params["inwardThicknessMm"] = c.pv_len(inward_thickness)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.auto_push_out", "name": str(name), "params": params})


def emit_shrink_wrap(
    ws: Any, c: Any, feature: Any = None, level: str = "L0", max_iterations: int = 5,
    samples_per_face_axis: int = 3, max_normal_angle: Any = 60.0, max_search_dist: Any = 25.0,
    level1_iterations: int = 4, smooth_fit_ratio: Any = None, respect_pin: bool = True,
    synthetic_preset: str = "", size_x: Any = 240.0, size_y: Any = 180.0, bulge: Any = 22.0,
    grid_u: int = 24, grid_v: int = 20, center: Any = (0, 0, 0), name: str = "ShrinkWrap",
) -> None:
    params: Dict[str, Any] = {
        "level": c.pv_str(level),
        "maxIterations": c.pv_int(max_iterations),
        "samplesPerFaceAxis": c.pv_int(samples_per_face_axis),
        "maxNormalAngleDeg": c.pv_ang(max_normal_angle),
        "maxSearchDistMm": c.pv_len(max_search_dist),
        "bakeLevel1Offset": c.pv_bool(str(level).upper() == "L1"),
        "level1Iterations": c.pv_int(level1_iterations),
        "respectPinFreePull": c.pv_bool(respect_pin),
        "sizeXMm": c.pv_len(size_x),
        "sizeYMm": c.pv_len(size_y),
        "bulgeMm": c.pv_len(bulge),
        "gridU": c.pv_int(grid_u),
        "gridV": c.pv_int(grid_v),
        "center": c.pv_vec3(center),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if smooth_fit_ratio is not None:
        params["smoothFitRatio"] = c.pv_len(smooth_fit_ratio)
    if str(synthetic_preset):
        params["syntheticPreset"] = c.pv_str(synthetic_preset)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.shrink_wrap", "name": str(name), "params": params})


def emit_subd_thicken(
    ws: Any, c: Any, feature: Any = None, thickness: Any = 2.5, inward: bool = True,
    rim: str = "SoftBevel", mold_clearance: Any = 0.0, clamp_warn_ratio: Any = 0.70,
    keep_open_shell: bool = False, enabled: Any = None, preset: str = "Normal",
    draft_check: Any = None, draft_pull_dir: Any = None, min_draft_deg: Any = None,
    name: str = "SubDThicken",
) -> None:
    params: Dict[str, Any] = {
        "thicknessMm": c.pv_len(thickness),
        "inward": c.pv_bool(inward),
        "rimProfile": c.pv_str(rim),
        "moldClearanceOffsetMm": c.pv_len(mold_clearance),
        "clampWarnRatio": c.pv_len(clamp_warn_ratio),
        "keepOpenShell": c.pv_bool(keep_open_shell),
        "preset": c.pv_str(preset),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if enabled is not None:
        params["enabled"] = c.pv_bool(enabled)
    if draft_check is not None:
        params["draftCheckEnabled"] = c.pv_bool(draft_check)
    if draft_pull_dir is not None:
        params["draftPullDir"] = c.pv_vec3(draft_pull_dir)
    if min_draft_deg is not None:
        params["minDraftDeg"] = c.pv_ang(min_draft_deg)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_thicken", "name": str(name), "params": params})


def emit_overbuild_trim(
    ws: Any, c: Any, target: Any = None, sketch: Any = None, curves: Any = None,
    line_start: Any = None, line_end: Any = None, rect_min: Any = None, rect_max: Any = None,
    plane: Any = "XY", projection_mode: str = "Bidirectional", custom_dir: Any = None,
    trim_action: str = "KeepSelected", selection_points: Any = None, keep_side_positive: bool = True,
    check_boundary_span: bool = True, name: str = "OverbuildTrim",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "plane": c.parse_named_plane(plane),
        "projectionMode": c.pv_str(projection_mode),
        "trimAction": c.pv_str(trim_action),
        "keepSidePositive2D": c.pv_bool(keep_side_positive),
        "checkBoundarySpan": c.pv_bool(check_boundary_span),
    }
    if target is not None:
        params["targetFeatureId"] = c.pv_obj_ref(target)
    if sketch is not None:
        params["sketchId"] = c.pv_obj_ref(sketch)
    if curves:
        params["curvesJson"] = c.pv_str(_encode_curves_2d_json(c, curves, True))
    if line_start is not None:
        params["lineStart"] = c.pv_vec3(line_start)
    if line_end is not None:
        params["lineEnd"] = c.pv_vec3(line_end)
    if rect_min is not None:
        params["rectMin"] = c.pv_vec3(rect_min)
    if rect_max is not None:
        params["rectMax"] = c.pv_vec3(rect_max)
    if custom_dir is not None:
        params["customDirection"] = c.pv_vec3(custom_dir)
    if selection_points:
        params["selectionPoints"] = c.pv_vec3_list(selection_points)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.overbuild_trim", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_split_panels(
    ws: Any, c: Any, target: Any = None, sketch: Any = None, curves: Any = None,
    line_start: Any = None, line_end: Any = None, plane: Any = "XY", panel_gap: Any = 4.0,
    corner_style: str = "Round", projection_mode: str = "Bidirectional", name: str = "SplitPanels",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "plane": c.parse_named_plane(plane),
        "panelGapMm": c.pv_len(panel_gap),
        "cornerJoinStyle": c.pv_str(corner_style),
        "projectionMode": c.pv_str(projection_mode),
    }
    if target is not None:
        params["targetFeatureId"] = c.pv_obj_ref(target)
    if sketch is not None:
        params["sketchId"] = c.pv_obj_ref(sketch)
    if curves:
        params["curvesJson"] = c.pv_str(_encode_curves_2d_json(c, curves, False))
    if line_start is not None:
        params["lineStart"] = c.pv_vec3(line_start)
    if line_end is not None:
        params["lineEnd"] = c.pv_vec3(line_end)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.split_panels", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_fairing_boss(
    ws: Any, c: Any, target: Any = None, sketch: Any = None, boss_diameter: Any = 12.0,
    plane_origin: Any = (0, 0, 95), plane_normal: Any = (0, 0, 1), offset_x: Any = 0.0,
    offset_y: Any = 0.0, embed: Any = 0.40, draft: Any = 1.5, draft_outward: bool = False,
    flip_direction: bool = False, merge: bool = True, enforce_outer_skin: bool = True,
    name: str = "FairingBoss",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "bossDiameterMm": c.pv_len(boss_diameter),
        "planeOrigin": c.pv_vec3(plane_origin),
        "planeNormal": c.pv_vec3(plane_normal),
        "offsetXMm": c.pv_len(offset_x),
        "offsetYMm": c.pv_len(offset_y),
        "upToBodyEmbedMm": c.pv_len(embed),
        "draftAngleDeg": c.pv_ang(draft),
        "draftOutward": c.pv_bool(draft_outward),
        "flipDirection": c.pv_bool(flip_direction),
        "mergeResult": c.pv_bool(merge),
        "enforceOuterSkinUntouched": c.pv_bool(enforce_outer_skin),
    }
    if target is not None:
        params["targetFeatureId"] = c.pv_obj_ref(target)
    if sketch is not None:
        params["sketchId"] = c.pv_obj_ref(sketch)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.fairing_boss", "name": str(name), "params": params})
    return c.ObjectRefHandle("solid", sid, str(name))
