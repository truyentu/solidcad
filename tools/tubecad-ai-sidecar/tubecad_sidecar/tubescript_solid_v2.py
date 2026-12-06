"""AI Co-Pilot v2 Solid 3D DSL helpers for WorkspaceDslContext (Combine, Mirror3D, MoveCopy, v2 Solid extensions)."""

from __future__ import annotations

from typing import Any, Dict, List


def normalize_boolean_op(op: str) -> str:
    k = str(op or "Union").strip().lower()
    if k in ("cut", "subtract", "difference", "sub"):
        return "Cut"
    if k in ("intersect", "intersection", "common"):
        return "Intersection"
    return "Union"


def is_face_handle_str(val: Any) -> bool:
    return isinstance(val, str) and "." in val.strip() and val.strip().upper().startswith(("B", "T"))


def is_tube_ref_or_handle(val: Any, ref_cls: type) -> bool:
    if isinstance(val, ref_cls) and getattr(val, "kind", "") == "tube":
        return True
    return isinstance(val, str) and val.strip().upper().startswith("T")


def emit_combine(ws: Any, c: Any, base: Any, tools: Any, operation: str = "Union",
                 keep_tools: bool = False, name: str = "Combine") -> Any:
    sid = ws._alloc_sym()
    tool_list = list(tools) if isinstance(tools, (list, tuple)) else [tools]
    solid_tools: List[Any] = []
    tube_sym_ids: List[Any] = []
    tube_handles: List[str] = []
    for t in tool_list:
        if isinstance(t, c.ObjectRefHandle) and t.kind == "tube":
            tube_sym_ids.append(t)
        elif isinstance(t, str) and t.strip().upper().startswith("T") and t.strip()[1:].isdigit():
            tube_sym_ids.append(int(t.strip()[1:]))
        elif isinstance(t, str) and t.strip().upper().startswith("T"):
            tube_handles.append(t.strip())
        else:
            solid_tools.append(t)

    params: Dict[str, Any] = {
        "firstShapeId": c.pv_obj_ref(base),
        "booleanType": c.pv_enum(normalize_boolean_op(operation)),
        "keepToolBodies": c.pv_bool(keep_tools),
    }
    if solid_tools:
        params["secondShapeId"] = c.pv_obj_ref(solid_tools[0])
        if len(solid_tools) > 1:
            params["extraToolFeatureIds"] = c.pv_obj_list(solid_tools[1:])
    if tube_sym_ids:
        params["externalTubeMemberIds"] = c.pv_obj_list(tube_sym_ids)
    if tube_handles:
        params["externalToolHandles"] = c.pv_topo_handle_list(tube_handles)

    ws.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.boolean", "name": name, "params": params})
    res = c.ObjectRefHandle("solid", sid, name)
    ws._last_solid_handle = res
    return res


def emit_mirror_3d(ws: Any, c: Any, target_body: Any = "B1", plane: Any = "YZ", merge: bool = False,
                   scope: str = "Bodies", features: Any = None, name: str = "Mirror3D") -> Any:
    sid = ws._alloc_sym()
    params: Dict[str, Any] = {
        "targetBodyId": c.pv_obj_ref(target_body),
        "mode": c.pv_enum("Mirror"),
        "fuseWithParent": c.pv_bool(merge),
    }
    if is_face_handle_str(plane):
        params["mirrorPlane"] = c.parse_named_plane("YZ")
        params["mirrorFaceRef"] = c.pv_topo_handle(plane)
    else:
        params["mirrorPlane"] = c.parse_named_plane(plane)
    if str(scope) != "Bodies":
        params["scope"] = c.pv_enum(scope)
    if features:
        params["seedFeatureIds"] = c.pv_obj_list(list(features))
    ws.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.pattern_3d", "name": name, "params": params})
    res = c.ObjectRefHandle("solid", sid, name)
    ws._last_solid_handle = res
    return res


def emit_move_copy(ws: Any, c: Any, target_body: Any = "B1", translate: Any = (0, 0, 0), rotate: Any = (0, 0, 0),
                   pivot: Any = None, copy: bool = False, copy_count: int = 1, from_point: Any = None,
                   to_point: Any = None, from_face: Any = None, to_face: Any = None,
                   align_flip: bool = False, name: str = "MoveCopy") -> Any:
    sid = ws._alloc_sym()
    eff_count = max(1, int(copy_count))
    params: Dict[str, Any] = {
        "targetBodyId": c.pv_obj_ref(target_body),
        "translateMm": c.pv_vec3(translate),
        "rotateDeg": c.pv_vec3(rotate),
        "copyBody": c.pv_bool(bool(copy) or eff_count > 1),
        "copyCount": c.pv_int(eff_count),
    }
    if pivot is not None:
        params["pivotMm"] = c.pv_vec3(pivot)
    if from_point is not None and to_point is not None:
        params["fromPoint"] = c.pv_vec3(from_point)
        params["toPoint"] = c.pv_vec3(to_point)
        params["pointToPointEnabled"] = c.pv_bool(True)
    if from_face is not None and to_face is not None:
        params["fromFaceRef"] = c.pv_topo_handle(from_face)
        params["toFaceRef"] = c.pv_topo_handle(to_face)
        params["alignEnabled"] = c.pv_bool(True)
        params["alignFlip"] = c.pv_bool(align_flip)
    ws.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.transform_body", "name": name, "params": params})
    res = c.ObjectRefHandle("solid", sid, name)
    ws._last_solid_handle = res
    return res
