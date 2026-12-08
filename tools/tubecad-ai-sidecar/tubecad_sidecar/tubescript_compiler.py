"""Safe AST-validated TubeScript -> Canonical CadTransaction JSON Compiler (0 eval/exec)."""

from __future__ import annotations

import ast
import math
import re
from dataclasses import dataclass, field
from typing import Any, Dict, List, Optional, Tuple
import sys

from . import tubescript_sheet_v3 as _sheet_v3
from . import tubescript_solid_v2 as _solid_v2
from . import tubescript_surface_v4 as _surface_v4
from . import tubescript_surface_w2_v5 as _surface_w2_v5
from . import tubescript_tube_v2 as _tube_v2


class TubeScriptCompileError(Exception):
    """Raised on syntax, type, or parameter schema errors in TubeScript."""


class TubeScriptSecurityError(TubeScriptCompileError):
    """Raised when forbidden Python AST constructs, imports, dunders, or unbounded loops are used."""


MAX_LOOP_ITERS = 256
MAX_AST_NODES = 4096

# ConstraintType ordinals matching libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/ConstraintTypes.h
CONSTRAINT_ORDINALS: Dict[str, int] = {
    "Coincident": 0,
    "Fixed": 1,
    "Horizontal": 2,
    "Vertical": 3,
    "Parallel": 4,
    "Perpendicular": 5,
    "Equal": 6,
    "PointOnLine": 7,
    "PointOnCircle": 8,
    "Tangent": 9,
    "Distance": 10,
    "Angle": 11,
    "Radius": 12,
    "Diameter": 13,
}

FORBIDDEN_BUILTINS = {
    "eval", "exec", "compile", "__import__", "open", "input",
    "getattr", "setattr", "delattr", "globals", "locals", "vars", "dir", "type", "breakpoint",
}

SAFE_MATH_FUNCS = {
    "sin": math.sin,
    "cos": math.cos,
    "tan": math.tan,
    "asin": math.asin,
    "acos": math.acos,
    "atan2": math.atan2,
    "sqrt": math.sqrt,
    "hypot": math.hypot,
    "abs": abs,
    "min": min,
    "max": max,
    "round": round,
    "radians": math.radians,
    "degrees": math.degrees,
    "int": int,
    "float": float,
    "bool": bool,
    "len": len,
}

_UNIT_SUFFIX_RE = re.compile(r"^\s*(.+?)\s*(mm|cm|m|in|inch|deg|rad)?\s*$", re.IGNORECASE)


def _eval_numeric_arith_ast(node: ast.AST) -> float:
    if isinstance(node, ast.Constant) and isinstance(node.value, (int, float)) and not isinstance(node.value, bool):
        return float(node.value)
    if isinstance(node, ast.Name):
        if node.id == "pi":
            return math.pi
        raise TubeScriptCompileError(f"Unknown numeric constant '{node.id}' in expression.")
    if isinstance(node, ast.UnaryOp):
        v = _eval_numeric_arith_ast(node.operand)
        if isinstance(node.op, ast.UAdd):
            return +v
        if isinstance(node.op, ast.USub):
            return -v
    if isinstance(node, ast.BinOp):
        lhs = _eval_numeric_arith_ast(node.left)
        rhs = _eval_numeric_arith_ast(node.right)
        if isinstance(node.op, ast.Add):
            return lhs + rhs
        if isinstance(node.op, ast.Sub):
            return lhs - rhs
        if isinstance(node.op, ast.Mult):
            return lhs * rhs
        if isinstance(node.op, ast.Div):
            if abs(rhs) <= 1e-15:
                raise TubeScriptCompileError("Division by zero in numeric expression.")
            return lhs / rhs
    raise TubeScriptCompileError("Unsupported arithmetic syntax in unit expression.")


def parse_quantity(val: Any, default_unit: str = "mm") -> Tuple[float, Optional[str]]:
    """Returns (canonical_double_mm_or_deg, preserved_expression_or_None)."""
    if isinstance(val, (int, float)) and not isinstance(val, bool):
        f = float(val)
        if not math.isfinite(f):
            raise TubeScriptCompileError("Non-finite numeric value in TubeScript.")
        return f, None
    if isinstance(val, str):
        raw = val.strip()
        m = _UNIT_SUFFIX_RE.match(raw)
        if not m:
            raise TubeScriptCompileError(f"Invalid quantity expression: '{val}'")
        expr_body, unit = m.group(1), (m.group(2) or default_unit).lower()
        try:
            parsed = ast.parse(expr_body, mode="eval")
        except SyntaxError as exc:
            raise TubeScriptCompileError(f"Invalid numeric expression '{val}': {exc}") from exc
        num = _eval_numeric_arith_ast(parsed.body)
        if default_unit == "mm":
            if unit == "cm":
                num *= 10.0
            elif unit == "m":
                num *= 1000.0
            elif unit in ("in", "inch"):
                num *= 25.4
            elif unit != "mm":
                raise TubeScriptCompileError(f"Incompatible unit '{unit}' for length parameter.")
        elif default_unit == "deg":
            if unit == "rad":
                num = math.degrees(num)
            elif unit != "deg":
                raise TubeScriptCompileError(f"Incompatible unit '{unit}' for angle parameter.")
        if not math.isfinite(num):
            raise TubeScriptCompileError(f"Non-finite quantity '{val}'.")
        return num, raw
    raise TubeScriptCompileError(f"Expected number or unit expression string, got {type(val).__name__}.")


def pv_len(val: Any) -> Dict[str, Any]:
    num, expr = parse_quantity(val, "mm")
    out: Dict[str, Any] = {"kind": "LengthMm", "val": num}
    if expr:
        out["expr"] = expr
    return out


def pv_ang(val: Any) -> Dict[str, Any]:
    num, expr = parse_quantity(val, "deg")
    out: Dict[str, Any] = {"kind": "AngleDeg", "val": num}
    if expr:
        out["expr"] = expr
    return out


def pv_int(val: int) -> Dict[str, Any]:
    return {"kind": "Integer", "val": int(val)}


def pv_bool(val: bool) -> Dict[str, Any]:
    return {"kind": "Boolean", "val": bool(val)}


def pv_str(val: str) -> Dict[str, Any]:
    return {"kind": "String", "val": str(val)}


def pv_enum(choice: str, idx: int = 0) -> Dict[str, Any]:
    return {"kind": "EnumChoice", "val": str(choice), "idx": int(idx)}


def pv_obj_ref(ref: Any) -> Dict[str, Any]:
    if isinstance(ref, ObjectRefHandle):
        return {"kind": "ObjectIdRef", "val": ref.symbolic_id}
    if isinstance(ref, str):
        return {"kind": "ObjectIdRef", "val": ref.strip()}
    return {"kind": "ObjectIdRef", "val": int(ref)}


def pv_obj_list(items: List[Any]) -> Dict[str, Any]:
    ids: List[Any] = []
    for it in items:
        if isinstance(it, ObjectRefHandle):
            ids.append(it.symbolic_id)
        elif isinstance(it, str):
            ids.append(it.strip())
        else:
            ids.append(int(it))
    return {"kind": "ObjectIdList", "val": ids}


def pv_topo_handle(handle: str) -> Dict[str, Any]:
    return {"kind": "TopoRefSlot", "val": str(handle).strip()}


def pv_topo_handle_list(handles: List[str]) -> Dict[str, Any]:
    return {"kind": "TopoRefList", "val": [str(h).strip() for h in handles]}


def pv_vec3(pt: Any) -> Dict[str, Any]:
    if not isinstance(pt, (list, tuple)) or len(pt) != 3:
        raise TubeScriptCompileError(f"Expected 3D point (x, y, z), got {pt!r}")
    return {"kind": "Vec3Mm", "val": [parse_quantity(pt[0], "mm")[0], parse_quantity(pt[1], "mm")[0], parse_quantity(pt[2], "mm")[0]]}


def pv_vec3_list(pts: List[Any]) -> Dict[str, Any]:
    return {"kind": "Vec3ListMm", "val": [pv_vec3(p)["val"] for p in pts]}


def make_plane_json(origin: Any = (0.0, 0.0, 0.0), normal: Any = (0.0, 0.0, 1.0), x_axis: Any = None) -> Dict[str, Any]:
    o = pv_vec3(origin)["val"]
    n = pv_vec3(normal)["val"]
    n_len = math.sqrt(sum(c * c for c in n))
    if n_len <= 1e-12:
        raise TubeScriptCompileError("Plane normal cannot be zero.")
    n = [c / n_len for c in n]
    if x_axis is not None:
        x = pv_vec3(x_axis)["val"]
    else:
        cand = [1.0, 0.0, 0.0] if abs(n[0]) < 0.9 else [0.0, 1.0, 0.0]
        dot = sum(cand[i] * n[i] for i in range(3))
        x = [cand[i] - dot * n[i] for i in range(3)]
    x_len = math.sqrt(sum(c * c for c in x))
    x = [c / max(1e-12, x_len) for c in x]
    return {"kind": "Plane3D", "val": {"origin": o, "normal": n, "xAxis": x}}


def parse_named_plane(spec: Any) -> Dict[str, Any]:
    if isinstance(spec, str):
        key = spec.strip().upper()
        if key in ("XY", "FRONT"):
            return make_plane_json((0, 0, 0), (0, 0, 1), (1, 0, 0))
        if key in ("XZ", "TOP"):
            return make_plane_json((0, 0, 0), (0, 1, 0), (1, 0, 0))
        if key in ("YZ", "RIGHT"):
            return make_plane_json((0, 0, 0), (1, 0, 0), (0, 1, 0))
        raise TubeScriptCompileError(f"Unknown standard plane '{spec}'.")
    if isinstance(spec, dict) and "origin" in spec and "normal" in spec:
        return make_plane_json(spec["origin"], spec["normal"], spec.get("x_axis") or spec.get("xAxis"))
    raise TubeScriptCompileError(f"Invalid plane specification: {spec!r}")


@dataclass
class ObjectRefHandle:
    kind: str
    symbolic_id: int
    name: str = ""


@dataclass
class SketchBuilder:
    symbolic_id: int
    name: str
    support_kind: str
    plane_pv: Dict[str, Any]
    ref_plane_id: int = 0
    ref_plane_name: str = ""
    host_face_handle: str = ""
    flip_normal: bool = False

    points: List[Dict[str, Any]] = field(default_factory=list)
    lines: List[Dict[str, Any]] = field(default_factory=list)
    circles: List[Dict[str, Any]] = field(default_factory=list)
    arcs: List[Dict[str, Any]] = field(default_factory=list)
    constraints: List[Dict[str, Any]] = field(default_factory=list)
    dimensions: List[Dict[str, Any]] = field(default_factory=list)
    _next_ent: int = 1
    _next_con: int = 1
    _next_dim: int = 1

    def _alloc_ent(self) -> int:
        eid = self._next_ent
        self._next_ent += 1
        return eid

    def _alloc_con(self) -> int:
        cid = self._next_con
        self._next_con += 1
        return cid

    def point(self, xy: Tuple[Any, Any], fixed: bool = False, construction: bool = False) -> int:
        pid = self._alloc_ent()
        x, _ = parse_quantity(xy[0], "mm")
        y, _ = parse_quantity(xy[1], "mm")
        self.points.append({"id": pid, "x": x, "y": y, "c": bool(construction)})
        if fixed:
            self.constrain("Fixed", pid)
        return pid

    def line(self, p1: Any, p2: Any, construction: bool = False, fix_endpoints: bool = False) -> int:
        s_id = p1 if isinstance(p1, int) else self.point(p1, fixed=fix_endpoints, construction=construction)
        e_id = p2 if isinstance(p2, int) else self.point(p2, fixed=fix_endpoints, construction=construction)
        lid = self._alloc_ent()
        self.lines.append({"id": lid, "s": s_id, "e": e_id, "c": bool(construction)})
        return lid

    def circle(self, center: Tuple[Any, Any] = (0.0, 0.0), dia: Any = None, radius: Any = None,
               diameter: Any = None, fixed_center: bool = True, construction: bool = False) -> int:
        dia_eff = dia if dia is not None else diameter
        if dia_eff is not None:
            r_mm = 0.5 * parse_quantity(dia_eff, "mm")[0]
        elif radius is not None:
            r_mm = parse_quantity(radius, "mm")[0]
        else:
            raise TubeScriptCompileError("sk.circle requires either dia=... or radius=...")
        if r_mm <= 1e-4:
            raise TubeScriptCompileError("Circle radius must be > 0.")
        cid_pt = center if isinstance(center, int) else self.point(center, fixed=fixed_center, construction=True)
        cir_id = self._alloc_ent()
        self.circles.append({"id": cir_id, "center": cid_pt, "r": r_mm, "c": bool(construction)})
        if fixed_center and not construction:
            self.constrain("Radius", cir_id, value=r_mm)
        return cir_id

    def arc(self, center: Any, start: Any, end: Any, construction: bool = False, fix_points: bool = True) -> int:
        c_id = center if isinstance(center, int) else self.point(center, fixed=fix_points, construction=True)
        s_id = start if isinstance(start, int) else self.point(start, fixed=fix_points, construction=construction)
        e_id = end if isinstance(end, int) else self.point(end, fixed=fix_points, construction=construction)
        aid = self._alloc_ent()
        self.arcs.append({"id": aid, "center": c_id, "s": s_id, "e": e_id, "c": bool(construction)})
        return aid

    def constrain(self, kind: str, e1: int, e2: int = -1, value: Any = 0.0) -> int:
        if kind not in CONSTRAINT_ORDINALS:
            raise TubeScriptCompileError(f"Unknown sketch constraint '{kind}'.")
        unit = "deg" if kind == "Angle" else "mm"
        v_num = parse_quantity(value, unit)[0] if value is not None else 0.0
        cid = self._alloc_con()
        self.constraints.append({"id": cid, "type": CONSTRAINT_ORDINALS[kind], "e1": int(e1), "e2": int(e2), "val": v_num})
        return cid

    def center_rect(self, center: Tuple[Any, Any] = (0.0, 0.0), w: Any = None, h: Any = None,
                    fillet_r: Any = 0.0, mouse_hole_r: Any = 0.0,
                    width: Any = None, height: Any = None) -> List[int]:
        w_eff = w if w is not None else width
        h_eff = h if h is not None else height
        if w_eff is None or h_eff is None:
            raise TubeScriptCompileError("sk.center_rect requires w=... and h=... (or width=..., height=...)")
        cx, _ = parse_quantity(center[0], "mm")
        cy, _ = parse_quantity(center[1], "mm")
        rect_w, _ = parse_quantity(w_eff, "mm")
        rect_h, _ = parse_quantity(h_eff, "mm")
        fr = parse_quantity(fillet_r, "mm")[0] if fillet_r else 0.0
        mr = parse_quantity(mouse_hole_r, "mm")[0] if mouse_hole_r else 0.0
        if rect_w <= 1e-3 or rect_h <= 1e-3:
            raise TubeScriptCompileError("Rectangle width and height must be > 0.")

        x0, x1 = cx - 0.5 * rect_w, cx + 0.5 * rect_w
        y0, y1 = cy - 0.5 * rect_h, cy + 0.5 * rect_h

        if fr > 1e-4:
            if 2.0 * fr >= min(rect_w, rect_h):
                raise TubeScriptCompileError("Rectangle fillet_r too large for width/height.")
            # 4 straight sides + 4 CCW corner arcs (0 DOF)
            pb0 = self.point((x0 + fr, y0), fixed=True)
            pb1 = self.point((x1 - fr, y0), fixed=True)
            pr0 = self.point((x1, y0 + fr), fixed=True)
            pr1 = self.point((x1, y1 - fr), fixed=True)
            pt0 = self.point((x1 - fr, y1), fixed=True)
            pt1 = self.point((x0 + fr, y1), fixed=True)
            pl0 = self.point((x0, y1 - fr), fixed=True)
            pl1 = self.point((x0, y0 + fr), fixed=True)

            l_bot = self.line(pb0, pb1)
            a_br = self.arc((x1 - fr, y0 + fr), pb1, pr0)
            l_rgt = self.line(pr0, pr1)
            a_tr = self.arc((x1 - fr, y1 - fr), pr1, pt0)
            l_top = self.line(pt0, pt1)
            a_tl = self.arc((x0 + fr, y1 - fr), pt1, pl0)
            l_lft = self.line(pl0, pl1)
            a_bl = self.arc((x0 + fr, y0 + fr), pl1, pb0)
            return [l_bot, a_br, l_rgt, a_tr, l_top, a_tl, l_lft, a_bl]

        if mr > 1e-4:
            # Corner weld-relief mouse hole on bottom-left corner (x0, y0)
            if 2.2 * mr >= min(rect_w, rect_h):
                raise TubeScriptCompileError("mouse_hole_r too large for rectangle.")
            # Concave quarter-circle relief centered at (x0, y0): sweeps CW from (x0, y0+mr) to (x0+mr, y0),
            # which in CCW SketchArc(center, start, end) is start=(x0+mr, y0) -> end=(x0, y0+mr) if exterior,
            # wait: from (x0, y0+mr) -> (x0+mr, y0) inward bite has center=(x0, y0), angle 90 deg -> 0 deg,
            # so CCW arc is start=(x0+mr, y0) [0 deg] -> end=(x0, y0+mr) [90 deg]!
            p_m_bot = self.point((x0 + mr, y0), fixed=True)
            p_br = self.point((x1, y0), fixed=True)
            p_tr = self.point((x1, y1), fixed=True)
            p_tl = self.point((x0, y1), fixed=True)
            p_m_lft = self.point((x0, y0 + mr), fixed=True)
            l0 = self.line(p_m_bot, p_br)
            l1 = self.line(p_br, p_tr)
            l2 = self.line(p_tr, p_tl)
            l3 = self.line(p_tl, p_m_lft)
            # SketchArc connects start & end topological points regardless of traversal direction in ClosedProfileFinder!
            a_mh = self.arc((x0, y0), p_m_bot, p_m_lft)
            return [l0, l1, l2, l3, a_mh]

        # Pure non-redundant SolveSpace parametric rectangle (DOF == 0!)
        p0 = self.point((x0, y0), fixed=True)
        p1 = self.point((x1, y0))
        p2 = self.point((x1, y1))
        p3 = self.point((x0, y1))
        l0 = self.line(p0, p1)
        l1 = self.line(p1, p2)
        l2 = self.line(p2, p3)
        l3 = self.line(p3, p0)
        self.constrain("Horizontal", l0)
        self.constrain("Vertical", l1)
        self.constrain("Horizontal", l2)
        self.constrain("Vertical", l3)
        self.constrain("Distance", p0, p1, rect_w)
        self.constrain("Distance", p1, p2, rect_h)
        return [l0, l1, l2, l3]

    def corner_rect(self, p_min: Tuple[Any, Any], p_max: Tuple[Any, Any]) -> List[int]:
        x0, _ = parse_quantity(p_min[0], "mm")
        y0, _ = parse_quantity(p_min[1], "mm")
        x1, _ = parse_quantity(p_max[0], "mm")
        y1, _ = parse_quantity(p_max[1], "mm")
        return self.center_rect((0.5 * (x0 + x1), 0.5 * (y0 + y1)), abs(x1 - x0), abs(y1 - y0))

    def slot(self, p1: Tuple[Any, Any], p2: Tuple[Any, Any], width: Any) -> List[int]:
        x1, _ = parse_quantity(p1[0], "mm")
        y1, _ = parse_quantity(p1[1], "mm")
        x2, _ = parse_quantity(p2[0], "mm")
        y2, _ = parse_quantity(p2[1], "mm")
        w, _ = parse_quantity(width, "mm")
        r = 0.5 * w
        dx, dy = x2 - x1, y2 - y1
        seg_len = math.hypot(dx, dy)
        if seg_len <= 1e-4 or r <= 1e-4:
            raise TubeScriptCompileError("Slot length and width must be > 0.")
        ux, uy = dx / seg_len, dy / seg_len
        nx, ny = -uy, ux

        pa_bot = self.point((x1 - nx * r, y1 - ny * r), fixed=True)
        pb_bot = self.point((x2 - nx * r, y2 - ny * r), fixed=True)
        pb_top = self.point((x2 + nx * r, y2 + ny * r), fixed=True)
        pa_top = self.point((x1 + nx * r, y1 + ny * r), fixed=True)

        l_bot = self.line(pa_bot, pb_bot)
        a_rgt = self.arc((x2, y2), pb_bot, pb_top)
        l_top = self.line(pb_top, pa_top)
        a_lft = self.arc((x1, y1), pa_top, pa_bot)
        return [l_bot, a_rgt, l_top, a_lft]

    def polygon(self, center: Tuple[Any, Any] = (0.0, 0.0), sides: int = 6, across_flats: Any = None,
                radius: Any = None, angle_deg: Any = 0.0) -> List[int]:
        n = int(sides)
        if n < 3 or n > 64:
            raise TubeScriptCompileError("Polygon sides must be in [3, 64].")
        cx, _ = parse_quantity(center[0], "mm")
        cy, _ = parse_quantity(center[1], "mm")
        ang0 = math.radians(parse_quantity(angle_deg, "deg")[0])
        if across_flats is not None:
            af, _ = parse_quantity(across_flats, "mm")
            circum_r = (0.5 * af) / math.cos(math.pi / n)
        elif radius is not None:
            circum_r, _ = parse_quantity(radius, "mm")
        else:
            raise TubeScriptCompileError("sk.polygon requires across_flats=... or radius=...")

        pts = [
            self.point((cx + circum_r * math.cos(ang0 + 2.0 * math.pi * i / n),
                        cy + circum_r * math.sin(ang0 + 2.0 * math.pi * i / n)), fixed=True)
            for i in range(n)
        ]
        return [self.line(pts[i], pts[(i + 1) % n]) for i in range(n)]

    def closed_polyline(self, vertices: List[Tuple[Any, Any]]) -> List[int]:
        if len(vertices) < 3:
            raise TubeScriptCompileError("closed_polyline requires >= 3 vertices.")
        pts = [self.point(v, fixed=True) for v in vertices]
        return [self.line(pts[i], pts[(i + 1) % len(pts)]) for i in range(len(pts))]

    def open_polyline(self, vertices: List[Tuple[Any, Any]]) -> List[int]:
        if len(vertices) < 2:
            raise TubeScriptCompileError("open_polyline requires >= 2 vertices.")
        pts = [self.point(v, fixed=True) for v in vertices]
        return [self.line(pts[i], pts[i + 1]) for i in range(len(pts) - 1)]

    def to_op_json(self) -> Dict[str, Any]:
        snap = {
            "points": self.points,
            "lines": self.lines,
            "circles": self.circles,
            "arcs": self.arcs,
            "constraints": self.constraints,
            "dimensions": self.dimensions,
            "nextEntityId": self._next_ent,
            "nextConstraintId": self._next_con,
            "nextDimensionId": self._next_dim,
        }
        op: Dict[str, Any] = {
            "op": "CreateSketchOp",
            "sketchId": self.symbolic_id,
            "name": self.name,
            "supportKind": self.support_kind,
            "plane": self.plane_pv,
            "referencePlaneId": self.ref_plane_id,
            "referencePlaneName": self.ref_plane_name,
            "hostFeatureId": -1,
            "flipNormal": self.flip_normal,
            "initialSnapshot": snap,
        }
        if self.host_face_handle:
            op["hostFaceHandle"] = self.host_face_handle
        return op


class WorkspaceDslContext:
    """Collects TubeScript workspace operations into a single canonical CadTransaction."""

    def __init__(self, intent_summary: str = "TubeScript Macro") -> None:
        self.intent_summary = intent_summary
        self.ops: List[Dict[str, Any]] = []
        self._next_sym_id = -101
        self._datum_names: Dict[str, ObjectRefHandle] = {}
        self._last_solid_handle: Optional[ObjectRefHandle] = None
        self._sketch_support_info: Dict[int, Tuple[str, bool]] = {}

    def _alloc_sym(self) -> int:
        sid = self._next_sym_id
        self._next_sym_id -= 1
        return sid

    def datum_plane(self, name: str = "", origin: Any = (0, 0, 0), normal: Any = (0, 0, 1), x_axis: Any = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        pl_name = str(name).strip() if name else f"DatumPlane_{abs(sid)}"
        h = ObjectRefHandle("datum_plane", sid, pl_name)
        self._datum_names[pl_name] = h
        self.ops.append({
            "op": "CreateDatumPlaneOp",
            "planeId": sid,
            "name": pl_name,
            "plane": make_plane_json(origin, normal, x_axis),
        })
        return h

    def crop_scan(self, min_pt: Any, max_pt: Any, active: bool = True) -> None:
        self.ops.append({
            "op": "WorkspaceDomainOp",
            "domainTypeId": "scan.crop_box",
            "name": "CropScan",
            "params": {"minMm": pv_vec3(min_pt), "maxMm": pv_vec3(max_pt), "active": pv_bool(active)},
        })

    def align_scan(self, translation: Any = (0, 0, 0), scale: float = 1.0) -> None:
        self.ops.append({
            "op": "WorkspaceDomainOp",
            "domainTypeId": "scan.set_transform",
            "name": "AlignScan",
            "params": {"translationMm": pv_vec3(translation), "scale": pv_len(scale)},
        })

    def create_sketch_builder(self, support: Any = "XY", name: str = "", flip_normal: bool = False) -> Tuple[SketchBuilder, ObjectRefHandle]:
        sid = self._alloc_sym()
        sk_name = name or f"Sketch_{abs(sid)}"
        support_kind = "Plane"
        plane_pv = make_plane_json((0, 0, 0), (0, 0, 1), (1, 0, 0))
        ref_id = 0
        ref_name = ""
        face_handle = ""

        if isinstance(support, ObjectRefHandle) and support.kind == "datum_plane":
            support_kind = "ReferencePlane"
            ref_id = support.symbolic_id
            ref_name = support.name
        elif isinstance(support, str):
            s = support.strip()
            if "." in s and s[0].upper() == "B":
                support_kind = "SolidFace"
                face_handle = s
            elif s in self._datum_names:
                support_kind = "ReferencePlane"
                ref_id = self._datum_names[s].symbolic_id
                ref_name = s
            elif s.startswith("DatumPlane_"):
                support_kind = "ReferencePlane"
                ref_name = s
            elif s.upper() in ("XY", "XZ", "YZ", "FRONT", "TOP", "RIGHT"):
                support_kind = "Plane"
                plane_pv = parse_named_plane(s)
            else:
                support_kind = "ReferencePlane"
                ref_name = s
        elif isinstance(support, dict):
            plane_pv = parse_named_plane(support)

        builder = SketchBuilder(
            symbolic_id=sid,
            name=sk_name,
            support_kind=support_kind,
            plane_pv=plane_pv,
            ref_plane_id=ref_id,
            ref_plane_name=ref_name,
            host_face_handle=face_handle,
            flip_normal=flip_normal,
        )
        self._sketch_support_info[sid] = (support_kind, bool(flip_normal))
        return builder, ObjectRefHandle("sketch", sid, sk_name)

    def extrude(self, sketch: Any, depth: Any = 10.0, mode: str = "Normal", depth2: Any = 0.0,
                weld_gap: Any = 0.0, from_offset: Any = 0.0, merge: bool = False,
                merge_target: Any = None, flip: bool = False, name: str = "Extrude",
                target_body: Any = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        eff_merge_target = merge_target
        if merge and eff_merge_target is None:
            eff_merge_target = self._last_solid_handle if self._last_solid_handle is not None else "B1"
        params: Dict[str, Any] = {
            "sketchId": pv_obj_ref(sketch),
            "directionMode": pv_enum(mode),
            "depthMm": pv_len(depth),
            "depth2Mm": pv_len(depth2),
            "fromOffsetMm": pv_len(from_offset),
            "weldOffsetGapMm": pv_len(weld_gap),
            "mergeResult": pv_bool(merge),
            "flipDirection": pv_bool(flip),
        }
        if eff_merge_target is not None:
            params["mergeTargetFeatureId"] = pv_obj_ref(eff_merge_target)
        if target_body is not None:
            if isinstance(target_body, ObjectRefHandle) and target_body.kind == "tube":
                params["upToBodyTubeId"] = pv_obj_ref(target_body)
            elif isinstance(target_body, str):
                params["upToBodyHandle"] = pv_str(target_body.strip())
            else:
                params["upToBodyHandle"] = pv_str(f"B{int(target_body)}")
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.extrude", "name": name, "params": params})
        res = ObjectRefHandle("solid", sid, name)
        self._last_solid_handle = res
        return res

    def cut_extrude(self, sketch: Any, target_body: Any = "B1", depth: Any = 10.0,
                    through_all: bool = False, flip: Optional[bool] = None, name: str = "CutExtrude") -> ObjectRefHandle:
        sid = self._alloc_sym()
        if flip is None:
            sk_info = (
                self._sketch_support_info.get(sketch.symbolic_id)
                if isinstance(sketch, ObjectRefHandle)
                else None
            )
            eff_flip = bool(sk_info and sk_info[0] == "SolidFace" and not sk_info[1])
        else:
            eff_flip = bool(flip)
        params = {
            "sketchId": pv_obj_ref(sketch),
            "targetBodyId": pv_obj_ref(target_body),
            "depthMm": pv_len(depth),
            "throughAll": pv_bool(through_all),
            "flipDirection": pv_bool(eff_flip),
        }
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.cut_extrude", "name": name, "params": params})
        res = ObjectRefHandle("solid", sid, name)
        self._last_solid_handle = res
        return res

    def revolve(self, sketch: Any, angle_deg: Any = 360.0, axis_mode: str = "SketchX",
                axis_origin: Any = None, axis_dir: Any = None, mid_plane: bool = False, name: str = "Revolve") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {
            "sketchId": pv_obj_ref(sketch),
            "angleDeg": pv_ang(angle_deg),
            "midPlane": pv_bool(mid_plane),
            "axisMode": pv_enum(axis_mode),
        }
        if axis_origin is not None and axis_dir is not None:
            params["axisMode"] = pv_enum("Custom", 4)
            params["customAxisOrigin"] = pv_vec3(axis_origin)
            params["customAxisDir"] = pv_vec3(axis_dir)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.revolve", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def fillet(self, edges: List[str] = None, radius: Any = 2.0, base_body: Any = None,
               all_edges: bool = False, tangent_propagation: bool = True, name: str = "Fillet",
               mode: str = "ConstantRadius", full_round_faces: List[str] = None,
               face_loops: List[str] = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {
            "radiusMm": pv_len(radius),
            "tangentPropagation": pv_bool(tangent_propagation),
            "filletAllEdges": pv_bool(all_edges),
        }
        if base_body is not None:
            params["baseFeatureId"] = pv_obj_ref(base_body)
        if edges:
            params["edgeRefs"] = pv_topo_handle_list(edges)
        eff_mode = "FullRound" if full_round_faces else str(mode)
        if eff_mode != "ConstantRadius":
            params["filletMode"] = pv_enum(eff_mode)
        if full_round_faces:
            params["fullRoundFaceRefs"] = pv_topo_handle_list(full_round_faces)
        if face_loops:
            params["faceLoopRefs"] = pv_topo_handle_list(face_loops)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.fillet", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def chamfer(self, edges: List[str] = None, distance: Any = 2.0, distance2: Any = None,
                base_body: Any = None, all_edges: bool = False, flip: bool = False, name: str = "Chamfer",
                angle_deg: Any = None, mode: Optional[str] = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        d1 = pv_len(distance)
        params: Dict[str, Any] = {
            "distanceMm": d1,
            "distance2Mm": pv_len(distance2) if distance2 is not None else d1,
            "hasExplicitDistance2": pv_bool(distance2 is not None),
            "flipFaces": pv_bool(flip),
            "chamferAllEdges": pv_bool(all_edges),
        }
        if base_body is not None:
            params["baseFeatureId"] = pv_obj_ref(base_body)
        if edges:
            params["edgeRefs"] = pv_topo_handle_list(edges)
        m_low = str(mode or "").strip().lower()
        if angle_deg is not None or m_low in ("distanceangle", "distangle"):
            params["chamferMode"] = pv_enum("DistanceAngle")
            params["angleDeg"] = pv_ang(45.0 if angle_deg is None else angle_deg)
        elif mode is not None:
            params["chamferMode"] = pv_enum(mode)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.chamfer", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def hole_wizard(self, target_body: Any = "B1", bolt_size: str = "M10", hole_type: str = "Simple",
                    points: List[Any] = None, axis: Any = (0, 0, -1), depth: Any = 20.0,
                    through_all: bool = True, socket_length: Any = 50.0, name: str = "HoleWizard") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params = {
            "targetBodyId": pv_obj_ref(target_body),
            "boltSize": pv_enum(bolt_size),
            "holeType": pv_enum(hole_type),
            "depthMm": pv_len(depth),
            "throughAll": pv_bool(through_all),
            "entryPointsWorld": pv_vec3_list(points or [(0, 0, 0)]),
            "holeAxis": pv_vec3(axis),
            "socketLengthMm": pv_len(socket_length),
        }
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.hole_wizard", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def shell(self, open_faces: List[str] = None, thickness: Any = 3.0, target_body: Any = None,
              outward: bool = False, hollow: bool = False, name: str = "Shell") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {
            "wallThicknessMm": pv_len(thickness),
            "outward": pv_bool(outward),
            "hollowCavity": pv_bool(hollow),
        }
        if target_body is not None:
            params["targetBodyId"] = pv_obj_ref(target_body)
        if open_faces:
            params["openFaceRefs"] = pv_topo_handle_list(open_faces)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.shell", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def offset_face(self, face: Any, offset: Any, target_body: Any = None, name: str = "OffsetFace",
                    extra_faces: List[str] = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        if isinstance(face, (list, tuple)):
            if not face:
                raise TubeScriptCompileError("offset_face requires at least one face handle.")
            primary_face = face[0]
            all_extra = list(face[1:]) + (list(extra_faces) if extra_faces else [])
        else:
            primary_face = face
            all_extra = list(extra_faces) if extra_faces else []
        params: Dict[str, Any] = {"faceRef": pv_topo_handle(primary_face), "offsetMm": pv_len(offset)}
        if target_body is not None:
            params["targetBodyId"] = pv_obj_ref(target_body)
        if all_extra:
            params["extraFaceRefs"] = pv_topo_handle_list(all_extra)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.offset_face", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def rib(self, sketch: Any, target_body: Any = "B1", thickness: Any = 6.0,
            extrude_dir: str = "ParallelToSketch", flip_material: bool = False, name: str = "Rib") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params = {
            "sketchId": pv_obj_ref(sketch),
            "targetBodyId": pv_obj_ref(target_body),
            "thicknessMm": pv_len(thickness),
            "extrudeDir": pv_enum(extrude_dir),
            "flipMaterialSide": pv_bool(flip_material),
        }
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.rib", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def sweep(self, profile_sketch: Any = None, path_sketch: Any = None, name: str = "Sweep",
              circular_diameter: Any = None, thin_wall: Any = 0.0) -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {}
        if circular_diameter is not None:
            params["profileMode"] = pv_enum("CircularProfile")
            params["pathSketchId"] = pv_obj_ref(path_sketch)
            params["circularDiameterMm"] = pv_len(circular_diameter)
        else:
            params["profileSketchId"] = pv_obj_ref(profile_sketch)
            params["pathSketchId"] = pv_obj_ref(path_sketch)
        if parse_quantity(thin_wall, "mm")[0] > 0.0:
            params["thinWallMm"] = pv_len(thin_wall)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.sweep", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def loft(self, sketches: List[Any], ruled: bool = False, name: str = "Loft",
             guides: List[Any] = None, start_constraint: str = "None", end_constraint: str = "None",
             merge: bool = False, merge_target: Any = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {"sectionSketchIds": pv_obj_list(sketches), "ruled": pv_bool(ruled)}
        if guides:
            params["guideSketchIds"] = pv_obj_list(guides)
        if str(start_constraint) != "None":
            params["startConstraint"] = pv_enum(start_constraint)
        if str(end_constraint) != "None":
            params["endConstraint"] = pv_enum(end_constraint)
        if merge:
            params["mergeResult"] = pv_bool(True)
        if merge_target is not None:
            params["mergeTargetFeatureId"] = pv_obj_ref(merge_target)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.loft", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def split_body(self, target_body: Any = "B1", plane: Any = "YZ", clamp_gap: Any = 0.0, name: str = "SplitBody") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params = {
            "targetBodyId": pv_obj_ref(target_body),
            "splitPlane": parse_named_plane(plane),
            "clampGapMm": pv_len(clamp_gap),
        }
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.split_body", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def pattern_3d(self, target_body: Any = "B1", mode: str = "Linear", direction: Any = (1, 0, 0),
                   spacing: Any = 25.0, count: int = 2, mirror_plane: Any = "YZ",
                   fuse: bool = True, name: str = "Pattern3D",
                   axis_origin: Any = None, axis_dir: Any = None, axis_ref: Any = None,
                   total_angle: Any = 360.0, equal_spacing: bool = True,
                   dir2_enabled: bool = False, dir2_direction: Any = None,
                   dir2_spacing: Any = 25.0, dir2_count: int = 1,
                   skip_indices: List[int] = None, scope: str = "Bodies",
                   features: List[Any] = None) -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {
            "targetBodyId": pv_obj_ref(target_body),
            "mode": pv_enum(mode),
            "linearDirection": pv_vec3(direction),
            "linearSpacingMm": pv_len(spacing),
            "count": pv_int(count),
            "mirrorPlane": parse_named_plane("YZ") if _solid_v2.is_face_handle_str(mirror_plane) else parse_named_plane(mirror_plane),
            "fuseWithParent": pv_bool(fuse),
        }
        if _solid_v2.is_face_handle_str(mirror_plane):
            params["mirrorFaceRef"] = pv_topo_handle(mirror_plane)
        if axis_origin is not None:
            params["axisOrigin"] = pv_vec3(axis_origin)
        if axis_dir is not None:
            params["axisDirection"] = pv_vec3(axis_dir)
        if axis_ref is not None:
            params["axisTopoRef"] = pv_topo_handle(axis_ref)
        if str(mode) == "Circular" or abs(parse_quantity(total_angle, "deg")[0] - 360.0) > 1e-9:
            params["totalAngleDeg"] = pv_ang(total_angle)
        if str(mode) == "Circular" or not equal_spacing:
            params["equalSpacing"] = pv_bool(equal_spacing)
        if dir2_enabled:
            params["dir2Enabled"] = pv_bool(True)
            params["linearDirection2"] = pv_vec3(dir2_direction if dir2_direction is not None else (0, 1, 0))
            params["linearSpacing2Mm"] = pv_len(dir2_spacing)
            params["count2"] = pv_int(dir2_count)
        if skip_indices:
            params["skippedIndices"] = pv_obj_list(skip_indices)
        if str(scope) != "Bodies":
            params["scope"] = pv_enum(scope)
        if features:
            params["seedFeatureIds"] = pv_obj_list(features)
        self.ops.append({"op": "CreateFeatureOp", "featureId": sid, "typeId": "solid.pattern_3d", "name": name, "params": params})
        return ObjectRefHandle("solid", sid, name)

    def combine(self, base: Any, tools: Any, operation: str = "Union",
                keep_tools: bool = False, name: str = "Combine") -> ObjectRefHandle:
        return _solid_v2.emit_combine(self, sys.modules[__name__], base, tools, operation, keep_tools, name)

    def mirror_3d(self, target_body: Any = "B1", plane: Any = "YZ", merge: bool = False,
                  scope: str = "Bodies", features: List[Any] = None, name: str = "Mirror3D") -> ObjectRefHandle:
        return _solid_v2.emit_mirror_3d(self, sys.modules[__name__], target_body, plane, merge, scope, features, name)

    def move_copy(self, target_body: Any = "B1", translate: Any = (0, 0, 0), rotate: Any = (0, 0, 0),
                  pivot: Any = None, copy: bool = False, copy_count: int = 1,
                  from_point: Any = None, to_point: Any = None, from_face: Any = None,
                  to_face: Any = None, align_flip: bool = False, name: str = "MoveCopy") -> ObjectRefHandle:
        return _solid_v2.emit_move_copy(
            self, sys.modules[__name__], target_body, translate, rotate, pivot, copy,
            copy_count, from_point, to_point, from_face, to_face, align_flip, name,
        )

    def bent_tube(self, pi_points: List[Any], od: Any = 48.3, wall: Any = 3.0, clr: Any = 145.0,
                  min_clamp: Any = 75.0, die_id: str = "", role: str = "MainHoop", name: str = "BentTube") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params: Dict[str, Any] = {
            "symbolicMemberId": pv_int(sid),
            "role": pv_str(role),
            "piPoints": pv_vec3_list(pi_points),
            "outerDiameterMm": pv_len(od),
            "wallThicknessMm": pv_len(wall),
            "clrMm": pv_len(clr),
            "minClampLengthMm": pv_len(min_clamp),
        }
        if die_id:
            params["dieId"] = pv_str(die_id)
        self.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.bent_member", "name": name, "params": params})
        return ObjectRefHandle("tube", sid, name)

    def cut_weld_tube(self, start: Any, end: Any, od: Any = 38.0, wall: Any = 2.5,
                      role: str = "CrossBar", name: str = "CutWeldTube",
                      profile: str = "Round", width: Any = 0.0, height: Any = 0.0,
                      corner_radius: Any = 0.0, alignment: str = "Center",
                      rotation_deg: Any = 0.0, ref_up: Any = None) -> ObjectRefHandle:
        return _tube_v2.emit_cut_weld_tube(
            self, sys.modules[__name__], start, end, od, wall, role, name,
            profile, width, height, corner_radius, alignment, rotation_deg, ref_up,
        )

    def sketch_chain_tubes(self, sketch: Any, od: Any = 38.0, wall: Any = 2.5,
                           role: str = "CrossBar", profile: str = "Round", width: Any = 0.0,
                           height: Any = 0.0, corner_radius: Any = 0.0, alignment: str = "Center",
                           rotation_deg: Any = 0.0, joint_mode: str = "Miter",
                           name_prefix: str = "ChainTube") -> None:
        _tube_v2.emit_sketch_chain_tubes(
            self, sys.modules[__name__], sketch, od, wall, role, profile,
            width, height, corner_radius, alignment, rotation_deg, joint_mode, name_prefix,
        )

    def tab_and_slot(self, plate: Any, receiver: Any, tab_count: int = 2,
                     tab_width: Any = 18.0, tab_depth: Any = 3.0, clearance: Any = 0.10,
                     end_inset: Any = 8.0, hint_point: Any = None, name: str = "TabAndSlot",
                     tab_flange: int = 0, tab_edge: int = 0, start_offset: Any = None,
                     end_offset: Any = None, slot_flange: int = 0) -> Optional[ObjectRefHandle]:
        if _sheet_v3.is_sheet_handle(sys.modules[__name__], plate):
            _sheet_v3.emit_sheet_tab_and_slot(
                self, sys.modules[__name__], plate, receiver, tab_count, tab_width,
                tab_depth, clearance, end_inset, tab_flange, tab_edge, start_offset,
                end_offset, slot_flange, name,
            )
            return None
        return _tube_v2.emit_tab_and_slot(
            self, sys.modules[__name__], plate, receiver, tab_count, tab_width,
            tab_depth, clearance, end_inset, hint_point, name,
        )

    def welding_jig(self, tube_a: Any, tube_b: Any, arm_length: Any = 40.0,
                    wall_thickness: Any = 8.0, clearance: Any = 0.30, open_slot_angle: Any = 110.0,
                    avoid_adjacent_gussets: bool = True, name: str = "WeldingJig") -> ObjectRefHandle:
        return _tube_v2.emit_welding_jig(
            self, sys.modules[__name__], tube_a, tube_b, arm_length, wall_thickness,
            clearance, open_slot_angle, avoid_adjacent_gussets, name,
        )

    def notch(self, branch: Any, header: Any, mode: str = "InnerDiameter", notch_type: str = "Cope",
              weld_gap: Any = 0.0, flip_keep: bool = False, pick_point: Any = None) -> None:
        params: Dict[str, Any] = {
            "branchId": pv_obj_ref(branch),
            "headerId": pv_obj_ref(header),
            "wallMode": pv_str(mode),
            "notchType": pv_str(notch_type),
            "weldGapMm": pv_len(weld_gap),
            "flipKeepSide": pv_bool(flip_keep),
        }
        if pick_point is not None:
            params["pickPoint"] = pv_vec3(pick_point)
        self.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.notch", "name": "Notch", "params": params})

    def auto_notch_all(self, mode: str = "InnerDiameter", weld_gap: Any = 0.0) -> None:
        self.ops.append({
            "op": "WorkspaceDomainOp",
            "domainTypeId": "tube.auto_notch_all",
            "name": "AutoNotchAll",
            "params": {"wallMode": pv_str(mode), "weldGapMm": pv_len(weld_gap)},
        })

    def mirror_tube(self, source: Any, plane: str = "YZ", name: str = "MirroredTube") -> ObjectRefHandle:
        sid = self._alloc_sym()
        params = {
            "symbolicMemberId": pv_int(sid),
            "sourceMemberId": pv_obj_ref(source),
            "planeName": pv_str(plane),
        }
        self.ops.append({"op": "WorkspaceDomainOp", "domainTypeId": "tube.mirror", "name": name, "params": params})
        return ObjectRefHandle("tube", sid, name)

    def corner_gusset(self, tube_a: Any, tube_b: Any, leg: Any = 80.0, thickness: Any = 4.0,
                      weld_gap: Any = 1.0, hole_dia: Any = 0.0, flip_a: bool = False, flip_b: bool = False,
                      tab_slot: bool = False, tab_width: Any = 20.0, tab_depth: Any = 2.5,
                      fit_clearance: Any = 0.10, name: str = "CornerGusset",
                      chamfer_nose: Any = 0.0, tab_target: str = "TubeA") -> None:
        _tube_v2.emit_corner_gusset(
            self, sys.modules[__name__], tube_a, tube_b, leg, thickness, weld_gap, hole_dia,
            flip_a, flip_b, tab_slot, tab_width, tab_depth, fit_clearance, name, chamfer_nose, tab_target,
        )

    def end_cap(self, tube: Any, at_end: str = "FinishEnd", direction: str = "Outward",
                thickness: Any = 3.0, setback: Any = 1.5, name: str = "TubeEndCap",
                inset: Any = None) -> None:
        _tube_v2.emit_end_cap(self, sys.modules[__name__], tube, at_end, direction, thickness, setback, name, inset)

    # --- Sheet Metal Wave 3 (TubeScript v3) DSL ---
    def sheet_rule(self, rule_id: str = "SS400-2.0-V16", thickness: Any = None, radius: Any = None,
                   v_die: Any = None, k_factor: Any = None, part: Any = None,
                   keep_local_overrides: bool = True, name: str = "SheetRule") -> None:
        _sheet_v3.emit_sheet_rule(
            self, sys.modules[__name__], rule_id, thickness, radius, v_die, k_factor,
            part, keep_local_overrides, name,
        )

    def base_flange(self, width: Any = 100.0, height: Any = 60.0, rule: str = "",
                    outer_loop: Any = None, open_polyline: Any = None, depth: Any = 80.0,
                    mid_plane: bool = True, plane: Any = None, name: str = "SheetPart") -> ObjectRefHandle:
        return _sheet_v3.emit_base_flange(
            self, sys.modules[__name__], width, height, rule, outer_loop, open_polyline,
            depth, mid_plane, plane, name,
        )

    def edge_flange(self, part: Any = None, edges: Any = None, length: Any = 30.0, angle: Any = 90.0,
                    parent_flange: int = 0, datum: str = "OuterVirtualSharp", position: str = "MaterialInside",
                    direction: str = "Up", auto_miter: bool = True, miter_gap: Any = None,
                    auto_relief: bool = True, start_inset: Any = None, end_inset: Any = None,
                    forced_relief_depth: Any = None, end_condition: str = "Blind",
                    weld_gap: Any = 1.0, name: str = "EdgeFlange") -> None:
        _sheet_v3.emit_edge_flange(
            self, sys.modules[__name__], part, edges, length, angle, parent_flange, datum,
            position, direction, auto_miter, miter_gap, auto_relief, start_inset, end_inset,
            forced_relief_depth, end_condition, weld_gap, name,
        )

    def miter_flange(self, part: Any = None, edges: Any = None, profile: Any = None, height: Any = 25.0,
                     parent_flange: int = 0, position: str = "MaterialInside", direction: str = "Up",
                     gap: Any = None, start_offset: Any = 0.0, end_offset: Any = 0.0,
                     name: str = "MiterFlange") -> None:
        _sheet_v3.emit_miter_flange(
            self, sys.modules[__name__], part, edges, profile, height, parent_flange,
            position, direction, gap, start_offset, end_offset, name,
        )

    def hem(self, part: Any = None, edges: Any = None, hem_type: str = "Open", length: Any = 10.0,
            gap: Any = 1.5, angle: Any = 180.0, radius: Any = 1.5, parent_flange: int = 0,
            position: str = "MaterialInside", direction: str = "Up", miter_gap: Any = 0.5,
            name: str = "Hem") -> None:
        _sheet_v3.emit_hem(
            self, sys.modules[__name__], part, edges, hem_type, length, gap, angle, radius,
            parent_flange, position, direction, miter_gap, name,
        )

    def jog(self, part: Any = None, line_x: Any = 50.0, line_span: Any = 60.0, offset: Any = 12.0,
            angle: Any = 90.0, host_flange: int = 0, fix_projected: bool = True,
            direction: str = "Up", dimension_mode: str = "OutsideOffset", name: str = "Jog") -> None:
        _sheet_v3.emit_jog(
            self, sys.modules[__name__], part, line_x, line_span, offset, angle, host_flange,
            fix_projected, direction, dimension_mode, name,
        )

    def sketched_bend(self, part: Any = None, line_x: Any = 50.0, line_span: Any = 60.0, angle: Any = 45.0,
                      host_flange: int = 0, direction: str = "Up", name: str = "SketchedBend") -> None:
        _sheet_v3.emit_sketched_bend(
            self, sys.modules[__name__], part, line_x, line_span, angle, host_flange, direction, name,
        )

    def closed_corner(self, part: Any = None, flange_a: int = 1, flange_b: int = 2, mode: str = "Butt",
                      gap: Any = 0.5, overlap_ratio: Any = 1.0, name: str = "ClosedCorner") -> None:
        _sheet_v3.emit_closed_corner(
            self, sys.modules[__name__], part, flange_a, flange_b, mode, gap, overlap_ratio, name,
        )

    def welded_corner(self, part: Any = None, flange_a: int = 1, flange_b: int = 2, radius: Any = 2.0,
                      stop_at_bend: bool = True, name: str = "WeldedCorner") -> None:
        _sheet_v3.emit_welded_corner(
            self, sys.modules[__name__], part, flange_a, flange_b, radius, stop_at_bend, name,
        )

    def break_corner(self, part: Any = None, flange: int = 0, distance: Any = 5.0,
                     is_fillet: bool = False, vertex_index: Any = None, name: str = "BreakCorner") -> None:
        _sheet_v3.emit_break_corner(
            self, sys.modules[__name__], part, flange, distance, is_fillet, vertex_index, name,
        )

    def corner_relief(self, part: Any = None, flange_a: int = 1, flange_b: int = 2,
                      kind: str = "BendBulgeRelief", diameter: Any = 4.5, depth: Any = 4.5,
                      name: str = "CornerRelief") -> None:
        _sheet_v3.emit_corner_relief(
            self, sys.modules[__name__], part, flange_a, flange_b, kind, diameter, depth, name,
        )

    def normal_cut(self, part: Any = None, center: Any = (40.0, 30.0), length: Any = 10.0,
                   width: Any = 10.0, radius: Any = 5.0, kind: str = "Polygon", host_flange: int = 0,
                   target_bend: int = -1, name: str = "NormalCut") -> None:
        _sheet_v3.emit_normal_cut(
            self, sys.modules[__name__], part, center, length, width, radius, kind,
            host_flange, target_bend, name,
        )

    def bend_notch(self, part: Any = None, bend_id: int = -1, notch_type: str = "Triangular",
                   width: Any = 3.0, depth: Any = 2.0, name: str = "BendNotch") -> None:
        _sheet_v3.emit_bend_notch(
            self, sys.modules[__name__], part, bend_id, notch_type, width, depth, name,
        )

    def laser_etch(self, part: Any = None, text: str = "BRK-01", origin: Any = (20.0, 20.0),
                   text_height: Any = 6.0, host_flange: int = 0, name: str = "LaserEtch") -> None:
        _sheet_v3.emit_laser_etch(
            self, sys.modules[__name__], part, text, origin, text_height, host_flange, name,
        )

    def sheet_tab_and_slot(self, plate: Any, receiver: Any, tab_count: int = 3, tab_width: Any = 15.0,
                           tab_depth: Any = 3.0, clearance: Any = 0.10, end_inset: Any = 10.0,
                           tab_flange: int = 0, tab_edge: int = 0, start_offset: Any = None,
                           end_offset: Any = None, slot_flange: int = 0, name: str = "SheetTabAndSlot") -> None:
        _sheet_v3.emit_sheet_tab_and_slot(
            self, sys.modules[__name__], plate, receiver, tab_count, tab_width, tab_depth,
            clearance, end_inset, tab_flange, tab_edge, start_offset, end_offset, slot_flange, name,
        )

    def edit_bend(self, part: Any = None, bend_id: int = 1, radius: Any = None,
                  k_factor: Any = None, seq: Any = None, name: str = "EditBend") -> None:
        _sheet_v3.emit_edit_bend(
            self, sys.modules[__name__], part, bend_id, radius, k_factor, seq, name,
        )

    def unfold_step(self, step_path: str, name: str = "UnfoldedStep") -> ObjectRefHandle:
        return _sheet_v3.emit_unfold_step(self, sys.modules[__name__], step_path, name)

    def export_sheet_dxf(self, part: Any = None, output_path: str = "", force: bool = False,
                         name: str = "ExportSheetDxf") -> None:
        _sheet_v3.emit_export_sheet_dxf(self, sys.modules[__name__], part, output_path, force, name)

    # --- Surface / Sub-D Wave 1 (TubeScript v4 — 16 methods lockstep with TubeScriptSurfaceDsl.ts) ---
    def subd_primitive(
        self, kind: str = "CurvedPatch", size_x: Any = 200.0, size_y: Any = 150.0, size_z: Any = 80.0,
        nx: int = 6, ny: int = 6, nz: int = 2, bulge: Any = 18.0, radius: Any = 120.0, height: Any = 160.0,
        radial_segs: int = 12, height_segs: int = 4, capped: bool = False, center: Any = (0, 0, 0),
        thicken: bool = False, thickness: Any = 2.5, inward: bool = True, rim: str = "SoftBevel",
        mold_clearance: Any = 0.0, keep_open_shell: bool = False, preset: str = "Normal",
        draft_check: bool = False, draft_pull_dir: Any = (0, 0, 1), min_draft_deg: Any = 2.0,
        inject_fold: bool = False, name: str = "SubDFairing",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_subd_primitive(
            self, sys.modules[__name__], kind, size_x, size_y, size_z, nx, ny, nz, bulge, radius, height,
            radial_segs, height_segs, capped, center, thicken, thickness, inward, rim, mold_clearance,
            keep_open_shell, preset, draft_check, draft_pull_dir, min_draft_deg, inject_fold, name,
        )

    def subd_loft(
        self, profiles: Any = None, length: Any = 220.0, start_radius: Any = 45.0, end_radius: Any = 65.0,
        u_spans: int = 12, v_spans: int = 2, closed_loop: bool = False, align_seams: bool = True,
        keep_open_shell: bool = True, name: str = "SubDLoft",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_subd_loft(
            self, sys.modules[__name__], profiles, length, start_radius, end_radius,
            u_spans, v_spans, closed_loop, align_seams, keep_open_shell, name,
        )

    def subd_offset_wrap(
        self, offset: Any = 12.0, target_quads: int = 120, coverage: str = "FullWrap", use_symmetry: bool = False,
        bounds_min: Any = None, bounds_max: Any = None, synthetic_preset: str = "",
        keep_open_shell: bool = False, name: str = "SubDOffsetWrap",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_subd_offset_wrap(
            self, sys.modules[__name__], offset, target_quads, coverage, use_symmetry,
            bounds_min, bounds_max, synthetic_preset, keep_open_shell, name,
        )

    def scan_smart_roi(
        self, mode: str = "Box", min_pt: Any = None, max_pt: Any = None, plane_origin: Any = None,
        plane_normal: Any = None, seed_point: Any = None, max_dihedral_deg: Any = 18.0,
        preserve_holes: bool = True, feature: Any = None, name: str = "ScanSmartRoi",
    ) -> None:
        _surface_v4.emit_scan_smart_roi(
            self, sys.modules[__name__], mode, min_pt, max_pt, plane_origin, plane_normal,
            seed_point, max_dihedral_deg, preserve_holes, feature, name,
        )

    def auto_quad_wrap(
        self, target_faces: int = 300, crease_angle: Any = 35.0, align_boundaries: bool = True,
        pure_quad: bool = True, use_symmetry_guide: bool = False, synthetic_preset: str = "",
        size_x: Any = 240.0, size_y: Any = 180.0, bulge: Any = 22.0, grid_u: int = 24, grid_v: int = 20,
        center: Any = (0, 0, 0), keep_open_shell: bool = True, preset: str = "Normal", name: str = "AutoQuadWrap",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_auto_quad_wrap(
            self, sys.modules[__name__], target_faces, crease_angle, align_boundaries, pure_quad,
            use_symmetry_guide, synthetic_preset, size_x, size_y, bulge, grid_u, grid_v, center,
            keep_open_shell, preset, name,
        )

    def crease_edges(
        self, feature: Any = None, edges: Any = None, selection_mode: str = "Boundary",
        crease_percent: Any = 80.0, auto_fade_darts: bool = True, name: str = "CreaseEdges",
    ) -> None:
        _surface_v4.emit_crease_edges(
            self, sys.modules[__name__], feature, edges, selection_mode, crease_percent, auto_fade_darts, name,
        )

    def live_symmetry(
        self, feature: Any = None, plane: str = "YZ", origin: Any = (0, 0, 0), normal: Any = None,
        mode: str = "MirrorDuplicate", weld_tol: Any = 0.50, lock_g1: bool = True, name: str = "LiveSymmetry",
    ) -> None:
        _surface_v4.emit_live_symmetry(
            self, sys.modules[__name__], feature, plane, origin, normal, mode, weld_tol, lock_g1, name,
        )

    def flatten_pad(
        self, feature: Any = None, faces: Any = None, center: Any = (0, 0, 0), radius: Any = 35.0,
        mode: str = "BestFit", plane_origin: Any = None, plane_normal: Any = None,
        tag_flat_pad: bool = True, name: str = "FlattenPad",
    ) -> None:
        _surface_v4.emit_flatten_pad(
            self, sys.modules[__name__], feature, faces, center, radius, mode, plane_origin, plane_normal,
            tag_flat_pad, name,
        )

    def keepout_guard(
        self, feature: Any = None, sources: Any = None, min_clearance: Any = 15.0,
        include_all_tubes: bool = False, include_scan: bool = False, replace: bool = False,
        name: str = "KeepOutGuard",
    ) -> None:
        _surface_v4.emit_keepout_guard(
            self, sys.modules[__name__], feature, sources, min_clearance, include_all_tubes,
            include_scan, replace, name,
        )

    def wheel_arch_envelopes(
        self, feature: Any = None, tire_od: Any = 680.0, tire_width: Any = 245.0, bump: Any = 90.0,
        rebound: Any = 70.0, front_steer: Any = 35.0, rear_steer: Any = 0.0, wheelbase: Any = 2600.0,
        track_front: Any = 1580.0, track_rear: Any = 1600.0, hub_z: Any = 340.0,
        chassis_origin: Any = (0, 0, 0), name: str = "WheelArchEnvelopes",
    ) -> None:
        _surface_v4.emit_wheel_arch_envelopes(
            self, sys.modules[__name__], feature, tire_od, tire_width, bump, rebound, front_steer,
            rear_steer, wheelbase, track_front, track_rear, hub_z, chassis_origin, name,
        )

    def auto_push_out(
        self, feature: Any = None, min_clearance: Any = None, include_thickness: bool = True,
        inward_thickness: Any = None, smooth_weight: Any = 0.15, max_iterations: int = 12,
        name: str = "AutoPushOut",
    ) -> None:
        _surface_v4.emit_auto_push_out(
            self, sys.modules[__name__], feature, min_clearance, include_thickness, inward_thickness,
            smooth_weight, max_iterations, name,
        )

    def shrink_wrap(
        self, feature: Any = None, level: str = "L0", max_iterations: int = 5, samples_per_face_axis: int = 3,
        max_normal_angle: Any = 60.0, max_search_dist: Any = 25.0, level1_iterations: int = 4,
        smooth_fit_ratio: Any = None, respect_pin: bool = True, synthetic_preset: str = "",
        size_x: Any = 240.0, size_y: Any = 180.0, bulge: Any = 22.0, grid_u: int = 24, grid_v: int = 20,
        center: Any = (0, 0, 0), name: str = "ShrinkWrap",
    ) -> None:
        _surface_v4.emit_shrink_wrap(
            self, sys.modules[__name__], feature, level, max_iterations, samples_per_face_axis,
            max_normal_angle, max_search_dist, level1_iterations, smooth_fit_ratio, respect_pin,
            synthetic_preset, size_x, size_y, bulge, grid_u, grid_v, center, name,
        )

    def subd_thicken(
        self, feature: Any = None, thickness: Any = 2.5, inward: bool = True, rim: str = "SoftBevel",
        mold_clearance: Any = 0.0, clamp_warn_ratio: Any = 0.70, keep_open_shell: bool = False,
        enabled: Any = None, preset: str = "Normal", draft_check: Any = None, draft_pull_dir: Any = None,
        min_draft_deg: Any = None, name: str = "SubDThicken",
    ) -> None:
        _surface_v4.emit_subd_thicken(
            self, sys.modules[__name__], feature, thickness, inward, rim, mold_clearance, clamp_warn_ratio,
            keep_open_shell, enabled, preset, draft_check, draft_pull_dir, min_draft_deg, name,
        )

    def overbuild_trim(
        self, target: Any = None, sketch: Any = None, curves: Any = None, line_start: Any = None,
        line_end: Any = None, rect_min: Any = None, rect_max: Any = None, plane: Any = "XY",
        projection_mode: str = "Bidirectional", custom_dir: Any = None, trim_action: str = "KeepSelected",
        selection_points: Any = None, keep_side_positive: bool = True, check_boundary_span: bool = True,
        name: str = "OverbuildTrim",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_overbuild_trim(
            self, sys.modules[__name__], target, sketch, curves, line_start, line_end, rect_min, rect_max,
            plane, projection_mode, custom_dir, trim_action, selection_points, keep_side_positive,
            check_boundary_span, name,
        )

    def split_panels(
        self, target: Any = None, sketch: Any = None, curves: Any = None, line_start: Any = None,
        line_end: Any = None, plane: Any = "XY", panel_gap: Any = 4.0, corner_style: str = "Round",
        projection_mode: str = "Bidirectional", name: str = "SplitPanels",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_split_panels(
            self, sys.modules[__name__], target, sketch, curves, line_start, line_end, plane, panel_gap,
            corner_style, projection_mode, name,
        )

    def fairing_boss(
        self, target: Any = None, sketch: Any = None, boss_diameter: Any = 12.0, plane_origin: Any = (0, 0, 95),
        plane_normal: Any = (0, 0, 1), offset_x: Any = 0.0, offset_y: Any = 0.0, embed: Any = 0.40,
        draft: Any = 1.5, draft_outward: bool = False, flip_direction: bool = False, merge: bool = True,
        enforce_outer_skin: bool = True, name: str = "FairingBoss",
    ) -> ObjectRefHandle:
        return _surface_v4.emit_fairing_boss(
            self, sys.modules[__name__], target, sketch, boss_diameter, plane_origin, plane_normal,
            offset_x, offset_y, embed, draft, draft_outward, flip_direction, merge, enforce_outer_skin, name,
        )

    # --- Surface / Sub-D Wave 2 (TubeScript v5 — 11 methods lockstep with TubeScriptSurfaceWave2Dsl.ts) ---
    def subd_torus(
        self, major_radius: Any = 40.0, minor_radius: Any = 12.0, major_segs: int = 16, minor_segs: int = 10,
        center: Any = (0, 0, 0), axis: Any = (0, 0, 1), compensate_limit_radius: bool = True,
        boundary_group: int = 0, keep_open_shell: bool = False, preset: str = "Normal", name: str = "SubDTorus",
    ) -> ObjectRefHandle:
        return _surface_w2_v5.emit_subd_torus(
            self, sys.modules[__name__], major_radius, minor_radius, major_segs, minor_segs, center, axis,
            compensate_limit_radius, boundary_group, keep_open_shell, preset, name,
        )

    def subd_cone(
        self, bottom_radius: Any = 25.0, top_radius: Any = 0.0, height: Any = 50.0, radial_segs: int = 12,
        height_segs: int = 4, capped: bool = True, pure_quad_cap: bool = True, crease_cap_rims: bool = True,
        compensate_limit_radius: bool = True, base_center: Any = (0, 0, 0), axis: Any = (0, 0, 1),
        keep_open_shell: Any = None, preset: str = "Normal", name: str = "SubDCone",
    ) -> ObjectRefHandle:
        return _surface_w2_v5.emit_subd_cone(
            self, sys.modules[__name__], bottom_radius, top_radius, height, radial_segs, height_segs, capped,
            pure_quad_cap, crease_cap_rims, compensate_limit_radius, base_center, axis, keep_open_shell, preset, name,
        )

    def subd_draw_on_plane(
        self, polygon_2d: Any, plane_origin: Any = (0, 0, 0), plane_u: Any = (1, 0, 0), plane_v: Any = (0, 1, 0),
        nx: int = 4, ny: int = 4, mode: str = "PolygonGridFill", boundary_group: int = 0,
        keep_open_shell: bool = True, preset: str = "Normal", name: str = "SubDDrawOnPlane",
    ) -> ObjectRefHandle:
        return _surface_w2_v5.emit_subd_draw_on_plane(
            self, sys.modules[__name__], polygon_2d, plane_origin, plane_u, plane_v, nx, ny, mode,
            boundary_group, keep_open_shell, preset, name,
        )

    def subd_align_geom(
        self, feature: Any = None, mode: str = "Collinear", vertices: Any = None, edges: Any = None,
        ref_edge: Any = None, use_endpoints_line: bool = False, uniform_spacing: bool = False,
        equal_length_mode: str = "Mean", explicit_length: Any = 0.0, respect_pinned: bool = True,
        pin_vertices: Any = None, max_iterations: int = 25, dist_tol: Any = 0.01, angle_tol: Any = 0.01,
        name: str = "SubDAlignGeom",
    ) -> None:
        _surface_w2_v5.emit_subd_align_geom(
            self, sys.modules[__name__], feature, mode, vertices, edges, ref_edge, use_endpoints_line,
            uniform_spacing, equal_length_mode, explicit_length, respect_pinned, pin_vertices, max_iterations,
            dist_tol, angle_tol, name,
        )

    def subd_deform(
        self, feature: Any = None, mode: str = "Bend", origin: Any = (0, 0, 0), axis: Any = (1, 0, 0),
        bend_dir: Any = (0, 0, 1), angle: Any = 90.0, start_scale: Any = 1.0, end_scale: Any = 0.6,
        use_bounds: bool = False, min_bound: Any = 0.0, max_bound: Any = 100.0, smooth_falloff: bool = False,
        face_indices: Any = None, hinge_p0: Any = (0, 0, 0), hinge_p1: Any = (0, 1, 0), steps: int = 3,
        rotate_only: bool = False, curve_points: Any = None, source_up: Any = (0, 0, 1),
        fit_full_curve_length: bool = True, start_offset: Any = 0.0, respect_pinned: bool = True,
        name: str = "SubDDeform",
    ) -> None:
        _surface_w2_v5.emit_subd_deform(
            self, sys.modules[__name__], feature, mode, origin, axis, bend_dir, angle, start_scale, end_scale,
            use_bounds, min_bound, max_bound, smooth_falloff, face_indices, hinge_p0, hinge_p1, steps,
            rotate_only, curve_points, source_up, fit_full_curve_length, start_offset, respect_pinned, name,
        )

    def subd_quadize(
        self, feature: Any = None, allow_break_hard_creases: bool = False,
        allow_cross_boundary_groups: bool = False, max_dihedral_angle: Any = 45.0,
        min_quad_angle: Any = 20.0, name: str = "SubDQuadize",
    ) -> None:
        _surface_w2_v5.emit_subd_quadize(
            self, sys.modules[__name__], feature, allow_break_hard_creases, allow_cross_boundary_groups,
            max_dihedral_angle, min_quad_angle, name,
        )

    def subd_multires_lod(
        self, feature: Any = None, action: str = "SetLevel", level: int = 1, clear_from_level: int = 1,
        max_quad_budget: int = 8000, deltas: Any = None, max_iterations: int = 4, samples_per_face_axis: int = 2,
        max_normal_angle: Any = 60.0, max_search_dist: Any = 25.0, synthetic_preset: str = "",
        size_x: Any = 240.0, size_y: Any = 180.0, bulge: Any = 22.0, grid_u: int = 24, grid_v: int = 20,
        center: Any = (0, 0, 0), name: str = "SubDMultiResLod",
    ) -> None:
        _surface_w2_v5.emit_subd_multires_lod(
            self, sys.modules[__name__], feature, action, level, clear_from_level, max_quad_budget, deltas,
            max_iterations, samples_per_face_axis, max_normal_angle, max_search_dist, synthetic_preset,
            size_x, size_y, bulge, grid_u, grid_v, center, name,
        )

    def subd_g2_match(
        self, feature: Any = None, target_feature: Any = None, target_edge_handle: str = "",
        target_face_handle: str = "", border_vertices: Any = None, g0_tol: Any = 0.05, g1_tol: Any = 0.5,
        g2_rel_tol: Any = 0.05, g2_abs_tol: Any = 0.002, samples_per_edge: int = 5, max_iterations: int = 24,
        flip_tangent: bool = False, respect_pinned: bool = True, name: str = "SubDG2Match",
    ) -> None:
        _surface_w2_v5.emit_subd_g2_match(
            self, sys.modules[__name__], feature, target_feature, target_edge_handle, target_face_handle,
            border_vertices, g0_tol, g1_tol, g2_rel_tol, g2_abs_tol, samples_per_edge, max_iterations,
            flip_tangent, respect_pinned, name,
        )

    def subd_3d_curve(
        self, source: Any = None, edges: Any = None, selection_mode: str = "Explicit", samples_per_edge: int = 9,
        approx_tol: Any = 0.005, max_allowed_deviation: Any = 0.01, hard_crease_threshold: Any = 10.0,
        sharp_break_deg: Any = 35.0, use_active_lod_cage: bool = False, name: str = "SubD3DCurve",
    ) -> ObjectRefHandle:
        return _surface_w2_v5.emit_subd_3d_curve(
            self, sys.modules[__name__], source, edges, selection_mode, samples_per_edge, approx_tol,
            max_allowed_deviation, hard_crease_threshold, sharp_break_deg, use_active_lod_cage, name,
        )

    def subd_power_shell(
        self, feature: Any = None, thickness: Any = 2.5, inward: bool = True, rim: str = "SoftBevel",
        mold_clearance: Any = 0.0, clamp_warn_ratio: Any = 0.70, region_thickness: Any = None,
        face_thickness: Any = None, face_regions: Any = None, open_faces: Any = None,
        max_transition_slope: Any = 0.50, enable_pinch_relief: bool = True, max_pinch_relief_passes: int = 6,
        enabled: bool = True, preset: str = "Normal", name: str = "SubDPowerShell",
    ) -> None:
        _surface_w2_v5.emit_subd_power_shell(
            self, sys.modules[__name__], feature, thickness, inward, rim, mold_clearance, clamp_warn_ratio,
            region_thickness, face_thickness, face_regions, open_faces, max_transition_slope,
            enable_pinch_relief, max_pinch_relief_passes, enabled, preset, name,
        )

    def subd_dimension_solve(
        self, feature: Any = None, constraints: Any = None, pin_vertices: Any = None, max_iterations: int = 30,
        dist_tol: Any = 0.01, angle_tol: Any = 0.05, w_laplacian: Any = 0.01, w_anchor: Any = 0.0001,
        lm_damping: Any = 0.00001, respect_pinned: bool = True, bake_into_cage: bool = False,
        enabled: bool = True, name: str = "SubDDimensionSolve",
    ) -> None:
        _surface_w2_v5.emit_subd_dimension_solve(
            self, sys.modules[__name__], feature, constraints, pin_vertices, max_iterations, dist_tol, angle_tol,
            w_laplacian, w_anchor, lm_damping, respect_pinned, bake_into_cage, enabled, name,
        )

    def to_transaction(self) -> Dict[str, Any]:
        return {
            "schemaVersion": 1,
            "actor": "MacroTubeScript",
            "intentSummary": self.intent_summary,
            "dragCoalesced": False,
            "ops": self.ops,
        }


ALLOWED_AST_TYPES = (
    ast.Module, ast.Assign, ast.AnnAssign, ast.AugAssign, ast.Expr, ast.Pass,
    ast.With, ast.withitem, ast.For, ast.If, ast.IfExp,
    ast.BoolOp, ast.And, ast.Or, ast.UnaryOp, ast.UAdd, ast.USub, ast.Not,
    ast.BinOp, ast.Add, ast.Sub, ast.Mult, ast.Div, ast.FloorDiv, ast.Mod, ast.Pow,
    ast.Compare, ast.Eq, ast.NotEq, ast.Lt, ast.LtE, ast.Gt, ast.GtE, ast.In, ast.NotIn,
    ast.Call, ast.Attribute, ast.Subscript, ast.Slice,
    ast.ListComp, ast.comprehension,
    ast.Name, ast.Load, ast.Store, ast.Constant,
    ast.Tuple, ast.List, ast.Dict, ast.keyword,
)


def _validate_ast_tree(tree: ast.AST) -> None:
    nodes = list(ast.walk(tree))
    if len(nodes) > MAX_AST_NODES:
        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_AST_LIMIT: Exceeded {MAX_AST_NODES} AST nodes.")
    for node in nodes:
        if not isinstance(node, ALLOWED_AST_TYPES):
            raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SECURITY: Forbidden AST construct '{type(node).__name__}'.")
        if isinstance(node, ast.Name) and (node.id.startswith("__") or node.id in FORBIDDEN_BUILTINS):
            raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SECURITY: Forbidden identifier '{node.id}'.")
        if isinstance(node, ast.Attribute) and node.attr.startswith("_"):
            raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SECURITY: Private/dunder attribute '{node.attr}' is forbidden.")


class _SafeInterpreter:
    def __init__(self, ws: WorkspaceDslContext) -> None:
        self.ws = ws
        self.env: Dict[str, Any] = {"ws": ws, "pi": math.pi, "True": True, "False": False, "None": None}
        self._total_loop_steps = 0

    def eval_expr(self, node: ast.AST) -> Any:
        if isinstance(node, ast.Constant):
            return node.value
        if isinstance(node, ast.Name):
            if node.id in self.env:
                return self.env[node.id]
            if node.id in SAFE_MATH_FUNCS:
                return SAFE_MATH_FUNCS[node.id]
            raise TubeScriptCompileError(f"Undefined variable '{node.id}'.")
        if isinstance(node, ast.Tuple):
            return tuple(self.eval_expr(e) for e in node.elts)
        if isinstance(node, ast.List):
            return [self.eval_expr(e) for e in node.elts]
        if isinstance(node, ast.Dict):
            return {self.eval_expr(k): self.eval_expr(v) for k, v in zip(node.keys, node.values)}
        if isinstance(node, ast.Slice):
            lo = self.eval_expr(node.lower) if node.lower is not None else None
            hi = self.eval_expr(node.upper) if node.upper is not None else None
            st = self.eval_expr(node.step) if node.step is not None else None
            return slice(lo, hi, st)
        if isinstance(node, ast.ListComp):
            return self._eval_listcomp(node)
        if isinstance(node, ast.Subscript):
            tgt = self.eval_expr(node.value)
            idx = self.eval_expr(node.slice)
            try:
                return tgt[idx]
            except (IndexError, KeyError, TypeError) as exc:
                raise TubeScriptCompileError(f"ERR_TUBESCRIPT_SUBSCRIPT: {exc}") from exc
        if isinstance(node, ast.UnaryOp):
            v = self.eval_expr(node.operand)
            try:
                if isinstance(node.op, ast.UAdd):
                    return +v
                if isinstance(node.op, ast.USub):
                    return -v
                if isinstance(node.op, ast.Not):
                    return not v
            except TypeError as exc:
                raise TubeScriptCompileError(f"ERR_TUBESCRIPT_UNARY: {exc}") from exc
        if isinstance(node, ast.BinOp):
            a, b = self.eval_expr(node.left), self.eval_expr(node.right)
            return self._apply_binop(node.op, a, b)
        if isinstance(node, ast.IfExp):
            return self.eval_expr(node.body) if self.eval_expr(node.test) else self.eval_expr(node.orelse)
        if isinstance(node, ast.BoolOp):
            if isinstance(node.op, ast.And):
                res = True
                for v in node.values:
                    res = self.eval_expr(v)
                    if not res:
                        return res
                return res
            res = False
            for v in node.values:
                res = self.eval_expr(v)
                if res:
                    return res
            return res
        if isinstance(node, ast.Compare):
            cur = self.eval_expr(node.left)
            for op, comp in zip(node.ops, node.comparators):
                nxt = self.eval_expr(comp)
                ok = (
                    (isinstance(op, ast.Eq) and cur == nxt) or
                    (isinstance(op, ast.NotEq) and cur != nxt) or
                    (isinstance(op, ast.Lt) and cur < nxt) or
                    (isinstance(op, ast.LtE) and cur <= nxt) or
                    (isinstance(op, ast.Gt) and cur > nxt) or
                    (isinstance(op, ast.GtE) and cur >= nxt) or
                    (isinstance(op, ast.In) and (cur in nxt)) or
                    (isinstance(op, ast.NotIn) and (cur not in nxt))
                )
                if not ok:
                    return False
                cur = nxt
            return True
        if isinstance(node, ast.Call):
            args = [self.eval_expr(a) for a in node.args]
            kwargs = {kw.arg: self.eval_expr(kw.value) for kw in node.keywords if kw.arg}
            if isinstance(node.func, ast.Name):
                fname = node.func.id
                if fname == "range":
                    try:
                        r = range(*args)
                    except TypeError as exc:
                        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_CALL: range() {exc}") from exc
                    if len(r) > MAX_LOOP_ITERS:
                        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: range() length {len(r)} exceeds {MAX_LOOP_ITERS}.")
                    return list(r)
                if fname == "enumerate":
                    if not (1 <= len(args) <= 2):
                        raise TubeScriptCompileError("ERR_TUBESCRIPT_CALL: enumerate() expects 1 or 2 arguments.")
                    seq = list(args[0])
                    if len(seq) > MAX_LOOP_ITERS:
                        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: enumerate() length exceeds {MAX_LOOP_ITERS}.")
                    start_idx = int(args[1]) if len(args) == 2 else int(kwargs.get("start", 0))
                    return list(enumerate(seq, start=start_idx))
                if fname == "zip":
                    seqs = [list(a) for a in args]
                    if any(len(s) > MAX_LOOP_ITERS for s in seqs):
                        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: zip() length exceeds {MAX_LOOP_ITERS}.")
                    return list(zip(*seqs))
                if fname in ("sum", "list", "tuple", "reversed", "sorted"):
                    fn_map = {"sum": sum, "list": list, "tuple": tuple, "reversed": lambda x: list(reversed(x)), "sorted": sorted}
                    try:
                        out_v = fn_map[fname](*args, **kwargs)
                    except (TypeError, ValueError) as exc:
                        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_CALL: {fname}() {exc}") from exc
                    if isinstance(out_v, (list, tuple)) and len(out_v) > MAX_LOOP_ITERS:
                        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: {fname}() length exceeds {MAX_LOOP_ITERS}.")
                    return out_v
                if fname in SAFE_MATH_FUNCS:
                    try:
                        return SAFE_MATH_FUNCS[fname](*args, **kwargs)
                    except (TypeError, ValueError, ZeroDivisionError, OverflowError) as exc:
                        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_MATH: {fname}() {exc}") from exc
                raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SECURITY: Disallowed call '{fname}'.")
            if isinstance(node.func, ast.Attribute):
                receiver = self.eval_expr(node.func.value)
                attr = node.func.attr
                if isinstance(receiver, list) and attr in ("append", "extend"):
                    if attr == "append":
                        if len(args) != 1 or kwargs:
                            raise TubeScriptCompileError("ERR_TUBESCRIPT_CALL: list.append() expects 1 argument.")
                        if len(receiver) + 1 > MAX_LOOP_ITERS:
                            raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SEQ_LIMIT: list exceeds {MAX_LOOP_ITERS}.")
                        receiver.append(args[0])
                        return None
                    if len(args) != 1 or kwargs:
                        raise TubeScriptCompileError("ERR_TUBESCRIPT_CALL: list.extend() expects 1 iterable argument.")
                    ext_items = list(args[0])
                    if len(receiver) + len(ext_items) > MAX_LOOP_ITERS:
                        raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SEQ_LIMIT: list exceeds {MAX_LOOP_ITERS}.")
                    receiver.extend(ext_items)
                    return None
                if isinstance(receiver, (WorkspaceDslContext, SketchBuilder)) and hasattr(receiver, attr) and not attr.startswith("_"):
                    try:
                        return getattr(receiver, attr)(*args, **kwargs)
                    except TubeScriptCompileError:
                        raise
                    except (TypeError, ValueError, ZeroDivisionError, OverflowError, KeyError, IndexError) as exc:
                        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_CALL: {attr}() {exc}") from exc
                raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SECURITY: Disallowed method '{attr}' on {type(receiver).__name__}.")
        raise TubeScriptCompileError(f"Unsupported expression '{type(node).__name__}'.")

    def _apply_binop(self, op: ast.operator, a: Any, b: Any) -> Any:
        if isinstance(op, ast.Mult) and (isinstance(a, (str, list, tuple)) or isinstance(b, (str, list, tuple))):
            seq_len = len(a) if isinstance(a, (str, list, tuple)) else len(b)
            rep_n = b if isinstance(a, (str, list, tuple)) else a
            if isinstance(rep_n, int) and seq_len * max(0, rep_n) > MAX_LOOP_ITERS:
                raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_SEQ_LIMIT: Sequence repetition exceeds {MAX_LOOP_ITERS}.")
        if isinstance(op, ast.Pow):
            if isinstance(b, (int, float)) and abs(b) > 64:
                raise TubeScriptSecurityError("ERR_TUBESCRIPT_POW_LIMIT: Exponent magnitude exceeds 64.")
        try:
            if isinstance(op, ast.Add):
                return a + b
            if isinstance(op, ast.Sub):
                return a - b
            if isinstance(op, ast.Mult):
                return a * b
            if isinstance(op, ast.Div):
                return a / b
            if isinstance(op, ast.FloorDiv):
                return a // b
            if isinstance(op, ast.Mod):
                return a % b
            if isinstance(op, ast.Pow):
                return a ** b
        except (ZeroDivisionError, OverflowError, TypeError, ValueError) as exc:
            raise TubeScriptCompileError(f"ERR_TUBESCRIPT_ARITH: {exc}") from exc
        raise TubeScriptCompileError(f"Unsupported binary operator '{type(op).__name__}'.")

    def _eval_listcomp(self, node: ast.ListComp) -> List[Any]:
        saved_env = dict(self.env)
        results: List[Any] = []

        def run_gen(gen_idx: int) -> None:
            if gen_idx >= len(node.generators):
                if len(results) >= MAX_LOOP_ITERS:
                    raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: ListComp exceeds {MAX_LOOP_ITERS} items.")
                results.append(self.eval_expr(node.elt))
                return
            comp = node.generators[gen_idx]
            iterable = list(self.eval_expr(comp.iter))
            if len(iterable) > MAX_LOOP_ITERS:
                raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: ListComp generator exceeds {MAX_LOOP_ITERS}.")
            for item in iterable:
                self._total_loop_steps += 1
                if self._total_loop_steps > MAX_LOOP_ITERS * 4:
                    raise TubeScriptSecurityError("ERR_TUBESCRIPT_LOOP_LIMIT: Cumulative loop budget exceeded.")
                self._assign_target(comp.target, item)
                if all(bool(self.eval_expr(cond)) for cond in comp.ifs):
                    run_gen(gen_idx + 1)

        try:
            run_gen(0)
        finally:
            self.env = saved_env
        return results

    def _assign_target(self, target: ast.AST, val: Any) -> None:
        if isinstance(target, ast.Name):
            if target.id == "ws":
                raise TubeScriptCompileError("Cannot overwrite reserved 'ws' handle.")
            self.env[target.id] = val
        elif isinstance(target, (ast.Tuple, ast.List)):
            vals = list(val)
            if len(vals) != len(target.elts):
                raise TubeScriptCompileError("Tuple unpacking length mismatch.")
            for elt, v in zip(target.elts, vals):
                self._assign_target(elt, v)
        else:
            raise TubeScriptCompileError("Unsupported assignment target.")

    def exec_stmt(self, stmt: ast.stmt) -> None:
        if isinstance(stmt, ast.Pass):
            return
        if isinstance(stmt, ast.Expr):
            # Ignore module/block docstrings
            if isinstance(stmt.value, ast.Constant) and isinstance(stmt.value.value, str):
                return
            self.eval_expr(stmt.value)
            return
        if isinstance(stmt, ast.Assign):
            val = self.eval_expr(stmt.value)
            for tgt in stmt.targets:
                self._assign_target(tgt, val)
            return
        if isinstance(stmt, ast.AnnAssign):
            if stmt.value is not None:
                self._assign_target(stmt.target, self.eval_expr(stmt.value))
            return
        if isinstance(stmt, ast.AugAssign):
            if not isinstance(stmt.target, ast.Name):
                raise TubeScriptCompileError("Unsupported augmented assignment target.")
            var_id = stmt.target.id
            if var_id == "ws":
                raise TubeScriptCompileError("Cannot overwrite reserved 'ws' handle.")
            if var_id not in self.env:
                raise TubeScriptCompileError(f"Undefined variable '{var_id}' in augmented assignment.")
            cur = self.env[var_id]
            rhs = self.eval_expr(stmt.value)
            self.env[var_id] = self._apply_binop(stmt.op, cur, rhs)
            return
        if isinstance(stmt, ast.If):
            branch = stmt.body if self.eval_expr(stmt.test) else stmt.orelse
            for s in branch:
                self.exec_stmt(s)
            return
        if isinstance(stmt, ast.For):
            iterable = list(self.eval_expr(stmt.iter))
            if len(iterable) > MAX_LOOP_ITERS:
                raise TubeScriptSecurityError(f"ERR_TUBESCRIPT_LOOP_LIMIT: Loop length {len(iterable)} exceeds {MAX_LOOP_ITERS}.")
            for item in iterable:
                self._total_loop_steps += 1
                if self._total_loop_steps > MAX_LOOP_ITERS * 4:
                    raise TubeScriptSecurityError("ERR_TUBESCRIPT_LOOP_LIMIT: Cumulative loop budget exceeded.")
                self._assign_target(stmt.target, item)
                for s in stmt.body:
                    self.exec_stmt(s)
            return
        if isinstance(stmt, ast.With):
            if len(stmt.items) != 1:
                raise TubeScriptCompileError("Only single 'with ws.sketch(...) as sk:' context is supported.")
            ctx_call = stmt.items[0].context_expr
            if not (isinstance(ctx_call, ast.Call) and isinstance(ctx_call.func, ast.Attribute) and ctx_call.func.attr == "sketch"):
                raise TubeScriptCompileError("Only 'with ws.sketch(...) as sk:' is supported in with-blocks.")
            recv = self.eval_expr(ctx_call.func.value)
            if not isinstance(recv, WorkspaceDslContext):
                raise TubeScriptCompileError("'sketch(...)' must be invoked on 'ws'.")
            args = [self.eval_expr(a) for a in ctx_call.args]
            kwargs = {kw.arg: self.eval_expr(kw.value) for kw in ctx_call.keywords if kw.arg}
            sk_builder, sk_handle = recv.create_sketch_builder(*args, **kwargs)
            var_name = None
            if stmt.items[0].optional_vars and isinstance(stmt.items[0].optional_vars, ast.Name):
                var_name = stmt.items[0].optional_vars.id
                self.env[var_name] = sk_builder
            for s in stmt.body:
                self.exec_stmt(s)
            recv.ops.append(sk_builder.to_op_json())
            if var_name:
                self.env[var_name] = sk_handle
            return
        raise TubeScriptCompileError(f"Unsupported statement '{type(stmt).__name__}'.")


def compile_tubescript(source_code: str, intent_summary: str = "TubeScript Macro") -> Dict[str, Any]:
    """Parses, AST-validates, and deterministically compiles TubeScript into a CadTransaction JSON dict."""
    try:
        tree = ast.parse(source_code, mode="exec")
    except SyntaxError as exc:
        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_SYNTAX: {exc}") from exc

    _validate_ast_tree(tree)
    ws = WorkspaceDslContext(intent_summary=intent_summary)
    interp = _SafeInterpreter(ws)
    try:
        for stmt in tree.body:
            interp.exec_stmt(stmt)
    except TubeScriptCompileError:
        raise
    except (TypeError, ValueError, ZeroDivisionError, OverflowError, KeyError, IndexError) as exc:
        raise TubeScriptCompileError(f"ERR_TUBESCRIPT_RUNTIME: {exc}") from exc
    if not ws.ops:
        raise TubeScriptCompileError("ERR_TUBESCRIPT_EMPTY: Script produced 0 CAD operations.")
    return ws.to_transaction()
