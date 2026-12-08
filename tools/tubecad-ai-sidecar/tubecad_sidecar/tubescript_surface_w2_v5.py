"""Surface / Sub-D Wave 2 (TubeScript v5 — 11 ops) DSL helpers — 1:1 lockstep with TubeScriptSurfaceWave2Dsl.ts."""

from __future__ import annotations

import json
import math
from typing import Any, Dict, List, Tuple


def _norm_js(val: Any) -> Any:
    if isinstance(val, bool) or val is None:
        return val
    if isinstance(val, float):
        return int(val) if (math.isfinite(val) and val.is_integer()) else val
    if isinstance(val, list):
        return [_norm_js(x) for x in val]
    if isinstance(val, dict):
        return {k: _norm_js(v) for k, v in val.items()}
    return val


def _json_compact(val: Any) -> str:
    return json.dumps(_norm_js(val), separators=(",", ":"), ensure_ascii=True)


def _encode_edges_json(c: Any, edges: Any) -> str:
    out: List[List[int]] = []
    for e in edges:
        if not isinstance(e, (list, tuple)) or len(e) != 2:
            raise c.TubeScriptCompileError("Expected 2-int edge pair (v0, v1) in edges.")
        out.append([int(e[0]), int(e[1])])
    return _json_compact(out)


def _encode_polygon_2d_json(c: Any, pts: Any) -> str:
    out: List[List[float]] = []
    for p in pts:
        if not isinstance(p, (list, tuple)) or len(p) < 2:
            raise c.TubeScriptCompileError("Expected 2D point (u, v) in polygon_2d.")
        out.append([c.parse_quantity(p[0], "mm")[0], c.parse_quantity(p[1], "mm")[0]])
    return _json_compact(out)


def _encode_deltas_json(c: Any, deltas: Any) -> str:
    out: List[List[Any]] = []
    for d in deltas:
        if not isinstance(d, (list, tuple)) or len(d) < 4:
            raise c.TubeScriptCompileError("Expected 4-tuple (vertexIdx, du, dv, dn) in deltas.")
        out.append([
            int(d[0]),
            c.parse_quantity(d[1], "mm")[0],
            c.parse_quantity(d[2], "mm")[0],
            c.parse_quantity(d[3], "mm")[0],
        ])
    return _json_compact(out)


def _req_int(c: Any, v: Any, label: str) -> int:
    if isinstance(v, bool):
        raise c.TubeScriptCompileError(f"Expected integer for {label}, got bool.")
    try:
        if isinstance(v, str):
            s = v.strip()
            if not s or (s[0] == "-" and not s[1:].isdigit()) or (s[0] != "-" and not s.isdigit()):
                raise ValueError(f"invalid literal: {v!r}")
            return int(s)
        if isinstance(v, int):
            return v
        if isinstance(v, float) and math.isfinite(v):
            return int(v)
        raise ValueError(f"unsupported type {type(v).__name__}")
    except Exception as exc:
        raise c.TubeScriptCompileError(f"Expected integer for {label}: {exc}") from exc


def _encode_int_num_map_json(c: Any, mapping: Any, unit: str = "mm") -> str:
    pairs: List[Tuple[int, float]] = []
    if isinstance(mapping, dict):
        for k, v in mapping.items():
            ki = _req_int(c, k, "key")
            fv = float(_req_int(c, v, "val")) if unit == "int" else c.parse_quantity(v, unit)[0]
            pairs.append((ki, fv))
    else:
        for item in mapping:
            if not isinstance(item, (list, tuple)) or len(item) < 2:
                raise c.TubeScriptCompileError("Expected (intKey, value) pair in map.")
            ki = _req_int(c, item[0], "key")
            fv = float(_req_int(c, item[1], "val")) if unit == "int" else c.parse_quantity(item[1], unit)[0]
            pairs.append((ki, fv))
    pairs.sort(key=lambda kv: kv[0])
    return _json_compact([[k, int(v) if unit == "int" else v] for k, v in pairs])


def _encode_dim_constraints_json(c: Any, constraints: Any) -> str:
    out: List[Dict[str, Any]] = []
    for item in constraints:
        if not isinstance(item, dict):
            raise c.TubeScriptCompileError("Each dimension constraint must be a dict.")
        kind = str(item.get("kind", "EdgeLengthMm"))
        is_ang = kind.lower() in ("edgeangledeg", "edgeangle")
        entry: Dict[str, Any] = {}
        if "id" in item and item["id"] is not None:
            entry["id"] = int(item["id"])
        entry["kind"] = kind
        for ck, sk in (("vA", "v_a"), ("vB", "v_b"), ("vC", "v_c"), ("vD", "v_d")):
            raw = item.get(ck, item.get(sk))
            if raw is not None:
                entry[ck] = int(raw)
        vis = item.get("vertexIndices", item.get("vertex_indices"))
        if vis is not None:
            entry["vertexIndices"] = [int(x) for x in vis]
        po = item.get("planeOrigin", item.get("plane_origin"))
        if po is not None:
            entry["planeOrigin"] = c.pv_vec3(po)["val"]
        pn = item.get("planeNormal", item.get("plane_normal"))
        if pn is not None:
            entry["planeNormal"] = c.pv_vec3(pn)["val"]
        tv = item.get("targetValue", item.get("target_value", item.get("value")))
        if tv is None:
            raise c.TubeScriptCompileError("Dimension constraint missing targetValue.")
        entry["targetValue"] = c.parse_quantity(tv, "deg" if is_ang else "mm")[0]
        if "weight" in item and item["weight"] is not None:
            entry["weight"] = float(c.parse_quantity(item["weight"], "mm")[0])
        out.append(entry)
    return _json_compact(out)


def emit_subd_torus(
    ws: Any, c: Any, major_radius: Any = 40.0, minor_radius: Any = 12.0, major_segs: int = 16,
    minor_segs: int = 10, center: Any = (0, 0, 0), axis: Any = (0, 0, 1),
    compensate_limit_radius: bool = True, boundary_group: int = 0, keep_open_shell: bool = False,
    preset: str = "Normal", name: str = "SubDTorus",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "majorRadiusMm": c.pv_len(major_radius),
        "minorRadiusMm": c.pv_len(minor_radius),
        "majorSegs": c.pv_int(major_segs),
        "minorSegs": c.pv_int(minor_segs),
        "center": c.pv_vec3(center),
        "axis": c.pv_vec3(axis),
        "compensateLimitRadius": c.pv_bool(compensate_limit_radius),
        "boundaryGroupTag": c.pv_int(boundary_group),
        "keepOpenShell": c.pv_bool(keep_open_shell),
        "preset": c.pv_str(preset),
    }
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_torus", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_cone(
    ws: Any, c: Any, bottom_radius: Any = 25.0, top_radius: Any = 0.0, height: Any = 50.0,
    radial_segs: int = 12, height_segs: int = 4, capped: bool = True, pure_quad_cap: bool = True,
    crease_cap_rims: bool = True, compensate_limit_radius: bool = True, base_center: Any = (0, 0, 0),
    axis: Any = (0, 0, 1), keep_open_shell: Any = None, preset: str = "Normal", name: str = "SubDCone",
) -> Any:
    sid = ws._alloc_sym()
    eff_open = (not bool(capped)) if keep_open_shell is None else bool(keep_open_shell)
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "bottomRadiusMm": c.pv_len(bottom_radius),
        "topRadiusMm": c.pv_len(top_radius),
        "heightMm": c.pv_len(height),
        "radialSegs": c.pv_int(radial_segs),
        "heightSegs": c.pv_int(height_segs),
        "capped": c.pv_bool(capped),
        "pureQuadCap": c.pv_bool(pure_quad_cap),
        "creaseCapRims": c.pv_bool(crease_cap_rims),
        "compensateLimitRadius": c.pv_bool(compensate_limit_radius),
        "baseCenter": c.pv_vec3(base_center),
        "axis": c.pv_vec3(axis),
        "keepOpenShell": c.pv_bool(eff_open),
        "preset": c.pv_str(preset),
    }
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_cone", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_draw_on_plane(
    ws: Any, c: Any, polygon_2d: Any, plane_origin: Any = (0, 0, 0), plane_u: Any = (1, 0, 0),
    plane_v: Any = (0, 1, 0), nx: int = 4, ny: int = 4, mode: str = "PolygonGridFill",
    boundary_group: int = 0, keep_open_shell: bool = True, preset: str = "Normal",
    name: str = "SubDDrawOnPlane",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "polygon2dJson": c.pv_str(_encode_polygon_2d_json(c, polygon_2d)),
        "planeOrigin": c.pv_vec3(plane_origin),
        "planeU": c.pv_vec3(plane_u),
        "planeV": c.pv_vec3(plane_v),
        "nx": c.pv_int(nx),
        "ny": c.pv_int(ny),
        "mode": c.pv_str(mode),
        "boundaryGroupTag": c.pv_int(boundary_group),
        "keepOpenShell": c.pv_bool(keep_open_shell),
        "preset": c.pv_str(preset),
    }
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_draw_on_plane", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_align_geom(
    ws: Any, c: Any, feature: Any = None, mode: str = "Collinear", vertices: Any = None,
    edges: Any = None, ref_edge: Any = None, use_endpoints_line: bool = False,
    uniform_spacing: bool = False, equal_length_mode: str = "Mean", explicit_length: Any = 0.0,
    respect_pinned: bool = True, pin_vertices: Any = None, max_iterations: int = 25,
    dist_tol: Any = 0.01, angle_tol: Any = 0.01, name: str = "SubDAlignGeom",
) -> None:
    params: Dict[str, Any] = {
        "mode": c.pv_str(mode),
        "useEndpointsLine": c.pv_bool(use_endpoints_line),
        "uniformSpacing": c.pv_bool(uniform_spacing),
        "equalLengthMode": c.pv_str(equal_length_mode),
        "explicitLengthMm": c.pv_len(explicit_length),
        "respectPinned": c.pv_bool(respect_pinned),
        "maxIterations": c.pv_int(max_iterations),
        "distTolMm": c.pv_len(dist_tol),
        "angleTolDeg": c.pv_ang(angle_tol),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if vertices:
        params["vertices"] = c.pv_obj_list(vertices)
    if edges:
        params["edgesJson"] = c.pv_str(_encode_edges_json(c, edges))
    if ref_edge:
        params["refEdge"] = c.pv_obj_list(ref_edge)
    if pin_vertices:
        params["pinVertices"] = c.pv_obj_list(pin_vertices)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_align_geom", "name": str(name), "params": params})


def emit_subd_deform(
    ws: Any, c: Any, feature: Any = None, mode: str = "Bend", origin: Any = (0, 0, 0),
    axis: Any = (1, 0, 0), bend_dir: Any = (0, 0, 1), angle: Any = 90.0, start_scale: Any = 1.0,
    end_scale: Any = 0.6, use_bounds: bool = False, min_bound: Any = 0.0, max_bound: Any = 100.0,
    smooth_falloff: bool = False, face_indices: Any = None, hinge_p0: Any = (0, 0, 0),
    hinge_p1: Any = (0, 1, 0), steps: int = 3, rotate_only: bool = False, curve_points: Any = None,
    source_up: Any = (0, 0, 1), fit_full_curve_length: bool = True, start_offset: Any = 0.0,
    respect_pinned: bool = True, name: str = "SubDDeform",
) -> None:
    params: Dict[str, Any] = {
        "mode": c.pv_str(mode),
        "origin": c.pv_vec3(origin),
        "axis": c.pv_vec3(axis),
        "bendDir": c.pv_vec3(bend_dir),
        "angleDeg": c.pv_ang(angle),
        "startScale": c.pv_len(start_scale),
        "endScale": c.pv_len(end_scale),
        "useBounds": c.pv_bool(use_bounds),
        "minBoundMm": c.pv_len(min_bound),
        "maxBoundMm": c.pv_len(max_bound),
        "smoothFalloff": c.pv_bool(smooth_falloff),
        "hingeP0": c.pv_vec3(hinge_p0),
        "hingeP1": c.pv_vec3(hinge_p1),
        "steps": c.pv_int(steps),
        "rotateOnly": c.pv_bool(rotate_only),
        "sourceUp": c.pv_vec3(source_up),
        "fitFullCurveLength": c.pv_bool(fit_full_curve_length),
        "startOffsetMm": c.pv_len(start_offset),
        "respectPinned": c.pv_bool(respect_pinned),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if face_indices:
        params["faceIndices"] = c.pv_obj_list(face_indices)
    if curve_points:
        params["curvePoints"] = c.pv_vec3_list(curve_points)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_deform", "name": str(name), "params": params})


def emit_subd_quadize(
    ws: Any, c: Any, feature: Any = None, allow_break_hard_creases: bool = False,
    allow_cross_boundary_groups: bool = False, max_dihedral_angle: Any = 45.0,
    min_quad_angle: Any = 20.0, name: str = "SubDQuadize",
) -> None:
    params: Dict[str, Any] = {
        "allowBreakHardCreases": c.pv_bool(allow_break_hard_creases),
        "allowCrossBoundaryGroups": c.pv_bool(allow_cross_boundary_groups),
        "maxDihedralAngleDeg": c.pv_ang(max_dihedral_angle),
        "minQuadAngleDeg": c.pv_ang(min_quad_angle),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_quadize", "name": str(name), "params": params})


def emit_subd_multires_lod(
    ws: Any, c: Any, feature: Any = None, action: str = "SetLevel", level: int = 1,
    clear_from_level: int = 1, max_quad_budget: int = 8000, deltas: Any = None,
    max_iterations: int = 4, samples_per_face_axis: int = 2, max_normal_angle: Any = 60.0,
    max_search_dist: Any = 25.0, synthetic_preset: str = "", size_x: Any = 240.0,
    size_y: Any = 180.0, bulge: Any = 22.0, grid_u: int = 24, grid_v: int = 20,
    center: Any = (0, 0, 0), name: str = "SubDMultiResLod",
) -> None:
    params: Dict[str, Any] = {
        "action": c.pv_str(action),
        "level": c.pv_int(level),
        "clearFromLevel": c.pv_int(clear_from_level),
        "maxQuadBudget": c.pv_int(max_quad_budget),
        "maxIterations": c.pv_int(max_iterations),
        "samplesPerFaceAxis": c.pv_int(samples_per_face_axis),
        "maxNormalAngleDeg": c.pv_ang(max_normal_angle),
        "maxSearchDistMm": c.pv_len(max_search_dist),
        "sizeXMm": c.pv_len(size_x),
        "sizeYMm": c.pv_len(size_y),
        "bulgeMm": c.pv_len(bulge),
        "gridU": c.pv_int(grid_u),
        "gridV": c.pv_int(grid_v),
        "center": c.pv_vec3(center),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if deltas:
        params["deltasJson"] = c.pv_str(_encode_deltas_json(c, deltas))
    if str(synthetic_preset):
        params["syntheticPreset"] = c.pv_str(synthetic_preset)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_multires_lod", "name": str(name), "params": params})


def emit_subd_g2_match(
    ws: Any, c: Any, feature: Any = None, target_feature: Any = None, target_edge_handle: str = "",
    target_face_handle: str = "", border_vertices: Any = None, g0_tol: Any = 0.05,
    g1_tol: Any = 0.5, g2_rel_tol: Any = 0.05, g2_abs_tol: Any = 0.002, samples_per_edge: int = 5,
    max_iterations: int = 24, flip_tangent: bool = False, respect_pinned: bool = True,
    name: str = "SubDG2Match",
) -> None:
    params: Dict[str, Any] = {
        "g0TolMm": c.pv_len(g0_tol),
        "g1TolDeg": c.pv_ang(g1_tol),
        "g2RelTol": c.pv_len(g2_rel_tol),
        "g2AbsTolInvMm": c.pv_len(g2_abs_tol),
        "samplesPerEdge": c.pv_int(samples_per_edge),
        "maxIterations": c.pv_int(max_iterations),
        "flipTangent": c.pv_bool(flip_tangent),
        "respectPinned": c.pv_bool(respect_pinned),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if target_feature is not None:
        params["targetFeatureId"] = c.pv_obj_ref(target_feature)
    if str(target_edge_handle):
        params["targetEdgeHandle"] = c.pv_str(target_edge_handle)
    if str(target_face_handle):
        params["targetFaceHandle"] = c.pv_str(target_face_handle)
    if border_vertices:
        params["borderVertices"] = c.pv_obj_list(border_vertices)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_g2_match", "name": str(name), "params": params})


def emit_subd_3d_curve(
    ws: Any, c: Any, source: Any = None, edges: Any = None, selection_mode: str = "Explicit",
    samples_per_edge: int = 9, approx_tol: Any = 0.005, max_allowed_deviation: Any = 0.01,
    hard_crease_threshold: Any = 10.0, sharp_break_deg: Any = 35.0,
    use_active_lod_cage: bool = False, name: str = "SubD3DCurve",
) -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "symbolicFeatureId": c.pv_int(sid),
        "selectionMode": c.pv_str(selection_mode),
        "samplesPerEdge": c.pv_int(samples_per_edge),
        "approxTolMm": c.pv_len(approx_tol),
        "maxAllowedDeviationMm": c.pv_len(max_allowed_deviation),
        "hardCreaseThreshold": c.pv_len(hard_crease_threshold),
        "sharpBreakDeg": c.pv_ang(sharp_break_deg),
        "useActiveLodCage": c.pv_bool(use_active_lod_cage),
    }
    if source is not None:
        params["sourceFeatureId"] = c.pv_obj_ref(source)
    if edges:
        params["edgesJson"] = c.pv_str(_encode_edges_json(c, edges))
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_3d_curve", "name": str(name), "params": params})
    return c.ObjectRefHandle("surface", sid, str(name))


def emit_subd_power_shell(
    ws: Any, c: Any, feature: Any = None, thickness: Any = 2.5, inward: bool = True,
    rim: str = "SoftBevel", mold_clearance: Any = 0.0, clamp_warn_ratio: Any = 0.70,
    region_thickness: Any = None, face_thickness: Any = None, face_regions: Any = None,
    open_faces: Any = None, max_transition_slope: Any = 0.50, enable_pinch_relief: bool = True,
    max_pinch_relief_passes: int = 6, enabled: bool = True, preset: str = "Normal",
    name: str = "SubDPowerShell",
) -> None:
    params: Dict[str, Any] = {
        "enabled": c.pv_bool(enabled),
        "thicknessMm": c.pv_len(thickness),
        "inward": c.pv_bool(inward),
        "rimProfile": c.pv_str(rim),
        "moldClearanceOffsetMm": c.pv_len(mold_clearance),
        "clampWarnRatio": c.pv_len(clamp_warn_ratio),
        "maxTransitionSlopeMmPerEdge": c.pv_len(max_transition_slope),
        "enableLocalPinchRelief": c.pv_bool(enable_pinch_relief),
        "maxPinchReliefPasses": c.pv_int(max_pinch_relief_passes),
        "preset": c.pv_str(preset),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if region_thickness:
        params["regionThicknessJson"] = c.pv_str(_encode_int_num_map_json(c, region_thickness, "mm"))
    if face_thickness:
        params["faceThicknessJson"] = c.pv_str(_encode_int_num_map_json(c, face_thickness, "mm"))
    if face_regions:
        params["faceRegionsJson"] = c.pv_str(_encode_int_num_map_json(c, face_regions, "int"))
    if open_faces:
        params["openFaceIndices"] = c.pv_obj_list(open_faces)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_power_shell", "name": str(name), "params": params})


def emit_subd_dimension_solve(
    ws: Any, c: Any, feature: Any = None, constraints: Any = None, pin_vertices: Any = None,
    max_iterations: int = 30, dist_tol: Any = 0.01, angle_tol: Any = 0.05,
    w_laplacian: Any = 0.01, w_anchor: Any = 0.0001, lm_damping: Any = 0.00001,
    respect_pinned: bool = True, bake_into_cage: bool = False, enabled: bool = True,
    name: str = "SubDDimensionSolve",
) -> None:
    params: Dict[str, Any] = {
        "enabled": c.pv_bool(enabled),
        "maxIterations": c.pv_int(max_iterations),
        "distTolMm": c.pv_len(dist_tol),
        "angleTolDeg": c.pv_ang(angle_tol),
        "wLaplacian": c.pv_len(w_laplacian),
        "wAnchor": c.pv_len(w_anchor),
        "lmDamping": c.pv_len(lm_damping),
        "respectPinned": c.pv_bool(respect_pinned),
        "bakeIntoCage": c.pv_bool(bake_into_cage),
    }
    if feature is not None:
        params["featureId"] = c.pv_obj_ref(feature)
    if constraints:
        params["constraintsJson"] = c.pv_str(_encode_dim_constraints_json(c, constraints))
    if pin_vertices:
        params["pinVertices"] = c.pv_obj_list(pin_vertices)
    ws.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "surface.subd_dimension_solve", "name": str(name), "params": params})
