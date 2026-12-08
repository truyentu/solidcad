"""TubeScript Prompt & Spatial Context Pack Builder (0 Ground-Truth Leakage, 5 Shop-Floor DFM Rules)."""

from __future__ import annotations

import copy
import json
import os
import struct
from typing import Any, Dict, List, Optional

FORBIDDEN_LEAK_KEYS = frozenset({
    "canonical_tubescript",
    "suboptimal_tubescript",
    "canonical_transaction",
    "suboptimal_transaction",
    "mock_step_synthesizers",
    "expected_volume_mm3",
    "expected_bbox_mm",
    "faulty_initial_tubescript",
    "post_coedit_resize",
})

_TUBESCRIPT_SYSTEM_CORE = """### 1. AST Sandbox & Language Rules
- NEVER write `import`, `from ... import`, `def`, `class`, `lambda`, `while`, `try/except`, dict/set comprehensions, f-strings (`f"..."`), `open`, `eval`, `exec`, or `__dunder__` attributes.
- Allowed control flow & math: variables, plain strings, tuples/lists/dicts, slicing (`arr[:2]`), bounded list comprehensions (`[expr for x in seq]`, `<= 256` items), `list.append`/`extend`, `if/else`, inline `a if cond else b`, `in` / `not in`, `for ... in range(...)` / `enumerate(...)` / `zip(...)` loops (`<= 256` steps), `with ws.sketch(...) as sk:`, and built-in math/utility functions directly in scope (`sin`, `cos`, `tan`, `asin`, `acos`, `atan2`, `sqrt`, `hypot`, `abs`, `min`, `max`, `round`, `sum`, `radians`, `degrees`, `int`, `float`, `bool`, `len`, `list`, `tuple`, `sorted`, `reversed`, `pi`).
- Default units: lengths in millimeters (`mm`), angles in degrees (`deg`). Plain floats (`10.0`) or unit strings (`'10 mm'`, `'45 deg'`) are both valid.

### 2. Coordinate Frames Contract (CRITICAL)
- **2D Sketch Coordinates (`sk.*`) are LOCAL `(u, v)` in mm** relative to the sketch support plane's `origin`:
  - `'XY'` (`FRONT`): `origin=(0,0,0), normal=(0,0,+1), xAxis=(1,0,0), yAxis=(0,1,0)` -> `(u, v) -> (u, v, 0)`.
  - `'XZ'` (`TOP`): `origin=(0,0,0), normal=(0,+1,0), xAxis=(1,0,0), yAxis=(0,0,-1)` -> `(u, v) -> (u, 0, -v)`.
  - `'YZ'` (`RIGHT`): `origin=(0,0,0), normal=(+1,0,0), xAxis=(0,1,0), yAxis=(0,0,1)` -> `(u, v) -> (0, u, v)`.
  - Custom `pl = ws.datum_plane(name=..., origin=(ox, oy, oz), normal=...)`: `(0.0, 0.0)` inside `sk` is ALREADY at `(ox, oy, oz)`! Do NOT add `(ox, oy)` again inside `sk`.
  - Solid B-Rep Face `support='B1.F*'`: `(0.0, 0.0)` inside `sk` is automatically anchored at that planar face's `centroidMm` (from `brepWingedGraph`) with outward normal `normal`.
- **3D Feature Coordinates are WORLD `(X, Y, Z)` in mm**: `ws.datum_plane(origin=...)`, `ws.hole_wizard(points=[(wx,wy,wz)], axis=(ax,ay,az))`, `ws.bent_tube(pi_points=...)`, `ws.cut_weld_tube(start=..., end=...)`, `ws.crop_scan(...)`, and `ws.split_body(plane={'origin':..., 'normal':...})`.

### 3. Complete `TubeScript` API Reference
- **Datums & Scan Reference:**
  - `pl = ws.datum_plane(name='Deck', origin=(x, y, z), normal=(nx, ny, nz), x_axis=None)`
  - `ws.crop_scan(min_pt=(x0, y0, z0), max_pt=(x1, y1, z1), active=True)`
  - `ws.align_scan(translation=(tx, ty, tz), scale=1.0)`
- **2D Sketch Builder (`with ws.sketch(support='XY'|'XZ'|'YZ'|pl|'B1.F2', name='', flip_normal=False) as sk:`):**
  - `sk.center_rect((u, v), w=100.0, h=60.0, fillet_r=0.0, mouse_hole_r=0.0)` (`mouse_hole_r > 0` adds a concave weld-relief bite at bottom-left corner `(u - w/2, v - h/2)`)
  - `sk.corner_rect((u_min, v_min), (u_max, v_max))`
  - `sk.circle((u, v), dia=10.5)` or `sk.circle((u, v), radius=5.25)`
  - `sk.slot((u1, v1), (u2, v2), width=10.5)` (`p1` and `p2` are the two semicircular end-cap centers; total overall slot length = `hypot(u2-u1, v2-v1) + width`)
  - `sk.polygon((u, v), sides=6, across_flats=50.0, angle_deg=0.0)` (or `radius=...`)
  - `sk.closed_polyline([(u0, v0), (u1, v1), (u2, v2), ...])` (auto-closes polygon)
  - `sk.open_polyline([(u0, v0), (u1, v1), ...])` (open path for `ws.sweep` or `ws.rib`)
  - `p = sk.point((u, v), fixed=True)`, `sk.line(p1, p2)`, `sk.arc(center_uv, start_pt, end_pt)` (CCW sweep from `start_pt` to `end_pt` around `center_uv`)
- **3D Solid Features:**
  - `b = ws.extrude(sk, depth=10.0, mode='Normal'|'Symmetric'|'TwoSides'|'UpToStl'|'UpToBody', depth2=0.0, weld_gap=0.0, from_offset=0.0, merge=False, merge_target=None, flip=False, name='Part', target_body=None)`
    - For `mode='UpToStl'`: place `datum_plane` clear of the STL mesh (e.g., above at `+Z` with `normal=(0,0,1)`), set `flip=True` to extrude `-normal` (`-Z`) toward the STL mesh, and set `weld_gap` (`1.0..2.0 mm`) to stop cleanly above the scan surface.
    - For `mode='UpToBody'`: pass `target_body='B2'` or `'T1'` (or a tube handle created earlier in the script).
    - For `merge=True`: pass `merge_target=base_body_var` (or `'B1'`).
  - `ws.cut_extrude(sk, target_body='B1', depth=12.0, through_all=False, flip=True, name='Pocket')` (auto-flips inward when `sk` is hosted on an outward `'B1.F*'` face; set `flip=True` explicitly when cutting `-normal` from a datum plane)
  - `ws.revolve(sk, angle_deg=360.0, axis_mode='SketchX'|'SketchY'|'Custom', axis_origin=None, axis_dir=None, mid_plane=False, name='Revolve')`
  - `ws.combine(base='B1', tools=['B2']|['T1'], operation='Union'|'Cut'|'Intersection', keep_tools=False, name='Combine')` (cuts solid brackets directly against tube handles `'T*'`!)
  - `ws.mirror_3d(target_body='B1', plane='YZ'|'B1.F2', merge=False, scope='Bodies'|'Features', features=None, name='Mirror3D')`
  - `ws.move_copy(target_body='B1', translate=(0,0,0), rotate=(0,0,0), pivot=None, copy=False, copy_count=1, from_point=None, to_point=None, from_face=None, to_face=None, align_flip=False, name='MoveCopy')`
  - `ws.fillet(edges=['B1.E1', ...], radius=3.0, base_body=None, all_edges=False, tangent_propagation=True, name='Fillet', mode='ConstantRadius'|'FullRound', full_round_faces=None, face_loops=None)`
  - `ws.chamfer(edges=['B1.E1', ...], distance=2.0, distance2=None, base_body=None, all_edges=False, flip=False, name='Chamfer', angle_deg=None, mode=None)` (pass `angle_deg=30.0` for `DistanceAngle`)
  - `ws.hole_wizard(target_body='B1', bolt_size='M5'|'M6'|'M8'|'M10'|'M12'|'M16'|'M20', hole_type='Simple'|'Counterbore'|'Countersink'|'Tapped', points=[(wx, wy, wz)], axis=(0, 0, -1), depth=20.0, through_all=True, socket_length=50.0, name='Holes')`
  - `ws.shell(open_faces=['B1.F1', ...], thickness=3.0, target_body=None, outward=False, hollow=False, name='Shell')`
  - `ws.offset_face(face='B1.F3'|['B1.F3','B1.F4'], offset=10.0, target_body=None, name='OffsetFace', extra_faces=None)` (supports planar & cylindrical radial offsets)
  - `ws.rib(sk, target_body='B1', thickness=6.0, extrude_dir='ParallelToSketch'|'NormalToSketch', flip_material=False, name='Rib')`
  - `ws.sweep(profile_sketch=prof_sk, path_sketch=path_sk, name='Sweep', circular_diameter=None, thin_wall=0.0)`
  - `ws.loft(sketches=[sk1, sk2, ...], ruled=False, name='Loft', guides=None, start_constraint='None'|'NormalToProfile', end_constraint='None'|'NormalToProfile', merge=False, merge_target=None)`
  - `ws.split_body(target_body=blk, plane='YZ' | {'origin': (x, y, z), 'normal': (nx, ny, nz)}, clamp_gap=1.5, name='SplitClamp')`
  - `ws.pattern_3d(target_body='B1', mode='Linear'|'Circular'|'Mirror', direction=(1,0,0), spacing=25.0, count=2, mirror_plane='YZ', fuse=True, name='Pattern', axis_origin=None, axis_dir=None, axis_ref=None, total_angle=360.0, equal_spacing=True, dir2_enabled=False, dir2_direction=None, dir2_spacing=25.0, dir2_count=1, skip_indices=None, scope='Bodies'|'Features', features=None)`
- **Tube & Roll-Cage Weldment Features:**
  - `t1 = ws.bent_tube(pi_points=[(x0,y0,z0), (x1,y1,z1), ...], od=48.3, wall=3.0, clr=145.0, min_clamp=75.0, role='MainHoop'|'APillarHalo'|'DoorBar'|'CrossBar'|'GussetBrace', name='MainHoop')`
  - `t2 = ws.cut_weld_tube(start=(x0,y0,z0), end=(x1,y1,z1), od=38.0, wall=2.5, role='CrossBar', name='CrossBrace', profile='Round'|'SHS'|'RHS', width=0.0, height=0.0, corner_radius=0.0, alignment='Center'|'TopFlush'|'BottomFlush'|'LeftFlush'|'RightFlush', rotation_deg=0.0, ref_up=None)`
  - `ws.sketch_chain_tubes(sketch=sk, od=38.0, wall=2.5, profile='Round'|'SHS'|'RHS', width=40.0, height=40.0, alignment='Center', joint_mode='Miter'|'ButtFirst'|'ButtSecond', name_prefix='ChainTube')`
  - `ws.notch(branch=t2, header=t1, mode='InnerDiameter', notch_type='Cope'|'Miter', weld_gap=0.5, flip_keep=False)` (records parametric `NotchJointSpec` for live badge & auto-replay)
  - `ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)`
  - `t_mir = ws.mirror_tube(source=t1, plane='YZ'|'XZ'|'XY', name='MirroredTube')`
  - `ws.corner_gusset(tube_a=t1, tube_b=t2, leg=80.0, thickness=4.0, weld_gap=1.0, hole_dia=0.0, tab_slot=False, tab_width=20.0, tab_depth=2.5, fit_clearance=0.10, name='Gusset', chamfer_nose=0.0, tab_target='TubeA'|'TubeB'|'Both')`
  - `ws.tab_and_slot(plate='B1', receiver='T1'|'B2', tab_count=2, tab_width=18.0, tab_depth=3.0, clearance=0.10, end_inset=8.0, hint_point=None, name='TabAndSlot')`
  - `ws.welding_jig(tube_a=t1, tube_b=t2, arm_length=40.0, wall_thickness=8.0, clearance=0.30, open_slot_angle=110.0, avoid_adjacent_gussets=True, name='WeldingJig')`
  - `ws.end_cap(tube=t1, at_end='Auto'|'StartEnd'|'FinishEnd'|'BothEnds', direction='Outward'|'Inward'|'Internal', thickness=3.0, setback=1.5, name='EndCap', inset=None)` (prefer `at_end='Auto'` unless user specifies a specific end)
- **Sheet Metal Press-Brake Features (`TubeScript v3`):**
  - `ws.sheet_rule(rule_id='SS400-2.0-V16', thickness=None, radius=None, v_die=None, k_factor=None, part=None, keep_local_overrides=True)`
  - `sm = ws.base_flange(width=100.0, height=60.0, rule='SS400-2.0-V16', outer_loop=None, open_polyline=None, depth=80.0, mid_plane=True, plane=None, name='SheetPart')`
  - `ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, parent_flange=0, datum='OuterVirtualSharp'|'InnerVirtualSharp'|'TangentBend', position='MaterialInside'|'MaterialOutside'|'BendOutside', direction='Up'|'Down', auto_miter=True, miter_gap=None, auto_relief=True, end_condition='Blind'|'UpToStl', weld_gap=1.0)`
  - `ws.miter_flange(part=sm, edges=[0, 1], profile=None, height=25.0, gap=0.5)`
  - `ws.hem(part=sm, edges=[0], hem_type='Closed'|'Open'|'TearDrop'|'Rolled', length=10.0, gap=1.5, angle=180.0, radius=1.5)`
  - `ws.jog(part=sm, line_x=50.0, line_span=60.0, offset=12.0, angle=90.0, fix_projected=True)`
  - `ws.sketched_bend(part=sm, line_x=50.0, line_span=60.0, angle=45.0, direction='Up')`
  - `ws.closed_corner(part=sm, flange_a=1, flange_b=2, mode='Butt'|'Overlap'|'Underlap', gap=0.5)`, `ws.welded_corner(...)`, `ws.break_corner(part=sm, flange=0, distance=5.0, is_fillet=False)`, `ws.corner_relief(...)`
  - `ws.normal_cut(part=sm, center=(x, y), length=10.0, width=10.0, radius=5.0, kind='Polygon'|'Circle'|'Slot', host_flange=0, target_bend=-1)`
  - `ws.bend_notch(part=sm, bend_id=-1, notch_type='Triangular'|'Semicircular'|'Rectangular', width=3.0, depth=2.0)`
  - `ws.laser_etch(part=sm, text='BRK-01', origin=(20.0, 20.0), text_height=6.0, host_flange=0)`
  - `ws.sheet_tab_and_slot(plate=sm, receiver='SM2'|'T1', tab_count=3, tab_width=15.0, tab_depth=3.0, clearance=0.10)`
  - `ws.edit_bend(part=sm, bend_id=1, radius=None, k_factor=None, seq=None)`, `ws.unfold_step(step_path='...')`, `ws.export_sheet_dxf(part=sm, output_path='', force=False)`
- **Surface / Sub-D Fairing & Bodywork Features (`TubeScript v4`):**
  - `sf = ws.subd_primitive(kind='CurvedPatch'|'Plane'|'Box'|'Cylinder'|'CurvedBoxWithEVs'|'CylindricalFairing', size_x=200.0, size_y=150.0, nx=6, ny=6, bulge=18.0, thicken=False, thickness=2.5, inward=True, rim='SoftBevel', keep_open_shell=False, preset='Normal', name='SubDFairing')`
  - `sf = ws.subd_loft(profiles=None, length=220.0, start_radius=45.0, end_radius=65.0, u_spans=12, v_spans=2)`
  - `sf = ws.subd_offset_wrap(offset=12.0, target_quads=120, coverage='FullWrap'|'HalfSymmetry'|'TopHood', bounds_min=None, bounds_max=None)`
  - `ws.scan_smart_roi(mode='Box'|'PlaneCut'|'CurvedSurfaceFlood', min_pt=None, max_pt=None, preserve_holes=True)`
  - `sf = ws.auto_quad_wrap(target_faces=300, crease_angle=35.0, align_boundaries=True, pure_quad=True, synthetic_preset='')`
  - `ws.crease_edges(feature=sf, selection_mode='Boundary'|'All', crease_percent=80.0, auto_fade_darts=True)`, `ws.live_symmetry(feature=sf, plane='YZ', mode='MirrorDuplicate'|'InternalSymmetry', weld_tol=0.50)`
  - `ws.flatten_pad(feature=sf, center=(0,0,0), radius=35.0, mode='BestFit'|'WorldZ', tag_flat_pad=True)`
  - `ws.keepout_guard(feature=sf, sources=None, min_clearance=15.0, include_all_tubes=True, include_scan=False)`, `ws.wheel_arch_envelopes(feature=sf, tire_od=680.0, tire_width=245.0, bump=90.0, rebound=70.0, front_steer=35.0)`, `ws.auto_push_out(feature=sf, min_clearance=15.0, smooth_weight=0.15)`
  - `ws.shrink_wrap(feature=sf, level='L0'|'L1', max_iterations=5, samples_per_face_axis=3)`
  - `ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel'|'Rounded'|'Flat', preset='Normal', keep_open_shell=False)`
  - `tr = ws.overbuild_trim(target=sf, sketch=None, rect_min=None, rect_max=None, line_start=None, line_end=None, plane='XY')`, `sp = ws.split_panels(target=sf, line_start=None, line_end=None, panel_gap=4.0, corner_style='Round')`
  - `ws.fairing_boss(target=sf, sketch=None, boss_diameter=12.0, plane_origin=(0,0,95), embed=0.40, draft=1.5, enforce_outer_skin=True)`
- **Surface / Sub-D Wave 2 Features (`TubeScript v5`):**
  - `ws.subd_torus(major_radius=40, minor_radius=12, major_segs=16, minor_segs=10)`, `ws.subd_cone(bottom_radius=25, top_radius=0, height=50, pure_quad_cap=True)`, `ws.subd_draw_on_plane(polygon_2d, nx=4, ny=4, mode='PolygonGridFill'|'QuadPatch4Corner')`
  - `ws.subd_align_geom(feature, mode='Collinear'|'Parallel'|'Perpendicular'|'EqualLength', vertices, edges, ref_edge, explicit_length)`, `ws.subd_deform(feature, mode='Bend'|'Twist'|'Taper'|'Hinge'|'CurveDeform', origin, axis, bend_dir, angle, start_scale, end_scale, curve_points)`, `ws.subd_quadize(feature)`
  - `ws.subd_multires_lod(feature, action='SetLevel'|'EncodeDeltas'|'BakeShrinkWrap'|'Clear', level=1, deltas, max_quad_budget=8000)`, `ws.subd_g2_match(feature, target_feature, target_edge_handle, target_face_handle, border_vertices)`
  - `crv = ws.subd_3d_curve(source=sf, edges, selection_mode='Explicit'|'Boundary'|'Crease', sharp_break_deg=35.0)` (usable directly as `ws.sweep(path_sketch=crv, circular_diameter=8.0)`)
  - `ws.subd_power_shell(feature, thickness=2.5, region_thickness, face_thickness, face_regions, open_faces, max_transition_slope=0.50, enable_pinch_relief=True)`, `ws.subd_dimension_solve(feature, constraints, pin_vertices, bake_into_cage=False)`

### 3.5. Optional Read-Only Self-Measure Phase (Max 2 Rounds Before Writing `TubeScript`)
- If you need exact clearance, distance, angle, diameter, Press-Brake DFM, bend table, Surface keep-out/deviation/thicken/LOD/dimension/3D-curve/PowerShell checks, or BOM metrics before synthesizing `TubeScript`, reply with ONLY a fenced JSON tool-call block (read-only tools: `cad.measure`, `cad.cut_list_bom`, `cad.sheet_dfm`, `cad.sheet_bend_table`, `cad.surface_keepout_check`, `cad.surface_deviation_map`, `cad.surface_thicken_check`, `cad.surface_lod_info`, `cad.surface_dimension_check`, `cad.surface_curve3d_info`, `cad.surface_power_shell_check`, `scan.query_analytic`):
  ```json
  {"tool_calls": [{"tool": "cad.measure", "params": {"entityA": "B1", "entityB": "T1"}}]}
  ```
- When all needed dimensions are already known from the snapshot, skip tool calls and emit the ```python ... ``` `TubeScript` directly.

### 4. Topological Handle Rules (`"B1.F*"` / `"B1.E*"`)
- NEVER guess or fabricate topological handles! Inspect `brepWingedGraph` in the workspace snapshot:
  - Face handles (`"B1.F1"`, `"B1.F2"`, ...): match by `surf` (`"Plane"`, `"Cylinder"`, `"Cone"`), outward `normal` `[nx, ny, nz]`, `centroidMm`, and `areaMm2`.
  - Edge handles (`"B1.E1"`, `"B1.E2"`, ...): match by `curve` (`"Line"`, `"Circle"`), `convexity` (`"Convex"`, `"Concave"`, `"Smooth"`), `closed` (`true`/`false`), `axis` `[ax, ay, az]`, `lenMm`, `radiusMm`, and `centroidMm`.

### 5. Mandatory Shop-Floor DFM Rules (Checked by C++ `VerifierLoop`)
1. **4-Axis Laser Tube Notch (`InnerDiameter`):** ALWAYS use `mode='InnerDiameter'` (NEVER `'OuterDiameter'`, which gouges the inner wall and fails `DFM_LASER_INNER_GOUGE`) and notch every intersecting tube pair (`ws.notch` or `ws.auto_notch_all`).
2. **CNC Rotary Draw Bender (`min_clamp >= clr` tangent rule):** Every straight segment of `ws.bent_tube` after subtracting `clr * tan(bend_angle / 2)` at adjacent bends MUST remain `>= min_clamp` (keep end legs `>= clr + min_clamp + 20 mm`, middle spans `>= 2 * clr + min_clamp + 20 mm`, and `min_clamp >= 70 mm` for `OD 48.3`).
3. **DIN 3124 Socket Wrench & STL Scan Clearance:** Keep `hole_wizard` axes clear for DIN 3124 sockets (`M5:11.5, M6:14.0, M8:18.5, M10:22.5, M12:25.5, M16:33.0, M20:40.0 mm`) and keep all CAD solids/tubes clear of background STL meshes (`>= minRequiredStlClearanceMm`).
4. **TIG Welding Torch Access:** Maintain `>= 45 deg` tube intersection angles or stagger multi-tube nodes along the header so `<= 4` of 24 radial TIG torch approach vectors are obstructed.
5. **1:1 Flat Laser Plate (`FlatPlateDxfExporter`):** When `expectFlatPlate=True`, produce a single constant-thickness normal/symmetric extrusion with perpendicular walls (put corner fillets/holes/slots in 2D `sk.*`; do NOT add 3D edge chamfers/fillets or counterbores/countersinks on flat DXF plates).
6. **Press-Brake Sheet Metal DFM (4 Rules):** Keep every flange length `>= max(4*T + R, 0.7*V_die)` (`WARN_MIN_FLANGE_VDIE`), keep circular holes `>= 2.5*T + R` and slots `>= 4*T + R` from bend tangent lines (`WARN_HOLE_TO_BEND`/`WARN_SLOT_TO_BEND`), keep flat pattern free of self-intersections (`ERR_FLAT_SELF_INTERSECTION`), and keep `auto_relief=True` (`WARN_MISSING_RELIEF`).
7. **Surface / Sub-D Fairing DFM (5 Oracles):** Never allow 1-ring folds (`ERR_SUBD_SELF_INTERSECT`); maintain Keep-Out clearance `c_eff = d_signed - t_inward >= min_clearance` (`ERR_KEEPOUT_COLLISION` / `WARN_KEEPOUT_CLEARANCE` — repair via `ws.auto_push_out(...)`); keep `ws.fairing_boss` `embed <= min(0.40, 0.45 * wall_thickness)` so the Class-A outer skin is untouched (`ERR_BOSS_BREACHED_OUTER_SKIN`); and use `preset='Normal'` + `rim='SoftBevel'` for watertight SOLID thickening.
"""

TUBESCRIPT_SYSTEM_PROMPT = (
    "You are the TubeCAD Dual-Native Spatial CAD Co-Pilot.\n"
    "Output ONLY a single ```python ... ``` code block containing valid `TubeScript` DSL "
    "operating on the global `ws` workspace builder.\n\n"
    + _TUBESCRIPT_SYSTEM_CORE
)

TUBESCRIPT_BATCH_JSON_SYSTEM_PROMPT = (
    "You are the TubeCAD Dual-Native Spatial CAD Co-Pilot.\n"
    "Synthesize valid `TubeScript` DSL operating on the global `ws` workspace builder for each task, "
    "returning ONLY the JSON object requested below (no markdown prose).\n\n"
    + _TUBESCRIPT_SYSTEM_CORE
)

# Synthetic exemplars with independent geometry/dimensions (0 overlap with benchmark tasks)
EXEMPLARS_BY_DOMAIN: Dict[str, str] = {
    "L1": (
        "# Exemplar (Flat Laser 1:1 DXF Plate — 2D corner fillets + stadium slot + bolt pattern):\n"
        "with ws.sketch(support='XY') as sk:\n"
        "    sk.center_rect((0.0, 0.0), w=96.0, h=62.0, fillet_r=7.0)\n"
        "    sk.slot((-14.0, 0.0), (14.0, 0.0), width=9.0)  # overall slot length = 28 + 9 = 37 mm\n"
        "    for sx in (-1, 1):\n"
        "        for sy in (-1, 1):\n"
        "            sk.circle((sx * 36.0, sy * 20.0), dia=6.6)\n"
        "ws.extrude(sk, depth=5.0, name='LaserMountPlate')\n"
    ),
    "L2": (
        "# Exemplar (Scan-Referenced Boss — datum_plane above scan + UpToStl flip=True + World-space HoleWizard):\n"
        "pl = ws.datum_plane(name='BossTop', origin=(22.0, -18.0, 52.0), normal=(0.0, 0.0, 1.0))\n"
        "with ws.sketch(support=pl) as sk:\n"
        "    sk.center_rect((0.0, 0.0), w=58.0, h=46.0, fillet_r=5.0)  # local (0,0) = world (22, -18, 52)\n"
        "boss = ws.extrude(sk, mode='UpToStl', weld_gap=1.5, flip=True, name='ScanStandoff')\n"
        "ws.hole_wizard(target_body=boss, bolt_size='M8', hole_type='Simple',\n"
        "               points=[(22.0, -18.0, 52.0)], axis=(0.0, 0.0, -1.0), through_all=True)\n"
    ),
    "L3": (
        "# Exemplar (Existing B-Rep Handle Editing — select exact B1.E* / B1.F* handles from brepWingedGraph):\n"
        "ws.fillet(edges=['B1.E3', 'B1.E7'], radius=4.5, name='SelectedEdgeFillets')\n"
        "with ws.sketch(support='B1.F2') as sk:\n"
        "    sk.center_rect((0.0, 0.0), w=36.0, h=24.0)\n"
        "ws.cut_extrude(sk, target_body='B1', depth=10.0, flip=True, name='FacePocket')\n"
    ),
    "L4": (
        "# Exemplar (Roll Cage CNC BentTube + CutWeld Brace + 4-Axis Laser InnerDiameter Notch + Gusset):\n"
        "hoop = ws.bent_tube(pi_points=[(-340.0, 0.0, 0.0), (-340.0, 0.0, 540.0), (340.0, 0.0, 540.0), (340.0, 0.0, 0.0)],\n"
        "                    od=44.5, wall=2.6, clr=125.0, min_clamp=75.0, role='MainHoop', name='CageHoop')\n"
        "brace = ws.cut_weld_tube(start=(-340.0, 0.0, 270.0), end=(340.0, 0.0, 270.0),\n"
        "                         od=38.0, wall=2.5, role='CrossBar', name='CrossBrace')\n"
        "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.4)\n"
        "ws.corner_gusset(tube_a=hoop, tube_b=brace, leg=75.0, thickness=4.0, weld_gap=1.0, hole_dia=18.0)\n"
    ),
    "SM": (
        "# Exemplar (Sheet Metal Press-Brake U-Channel — Shop Rule + Edge Flanges + Safe Normal Cut + Laser Etch):\n"
        "ws.sheet_rule('SS400-2.0-V16')\n"
        "sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='SheetUChannel')\n"
        "ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, position='MaterialInside', datum='OuterVirtualSharp')\n"
        "ws.normal_cut(part=sm, center=(60.0, 35.0), radius=6.0, kind='Circle', host_flange=0)\n"
        "ws.laser_etch(part=sm, text='SM-EX01', origin=(25.0, 35.0), text_height=6.0, host_flange=0)\n"
    ),
    "SF": (
        "# Exemplar (Sub-D Fairing — Curved Patch + ShrinkWrap L0 + Diagnostic Thicken 2.5 mm + Mounting Boss):\n"
        "sf = ws.subd_primitive(kind='CylindricalFairing', radius=120.0, size_x=120.0, size_y=120.0, nx=6, ny=6, name='FairingShell')\n"
        "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
        "ws.fairing_boss(target=sf, boss_diameter=12.0, plane_origin=(0.0, 0.0, 95.0), embed=0.40, draft=1.5, enforce_outer_skin=True)\n"
    ),
}


def sanitize_task_spec_for_llm(task_spec: Dict[str, Any]) -> Dict[str, Any]:
    """Deep-copies task_spec while stripping all ground-truth / answer keys."""
    def _clean(obj: Any) -> Any:
        if isinstance(obj, dict):
            return {
                k: _clean(v)
                for k, v in obj.items()
                if k not in FORBIDDEN_LEAK_KEYS and not callable(v)
            }
        if isinstance(obj, list):
            return [_clean(it) for it in obj if not callable(it)]
        return copy.deepcopy(obj)

    cleaned = _clean(task_spec or {})
    assert_zero_ground_truth_leakage(cleaned)
    return cleaned


def assert_zero_ground_truth_leakage(payload: Any) -> None:
    """Raises AssertionError if any forbidden benchmark answer key remains in payload."""
    if isinstance(payload, dict):
        for k, v in payload.items():
            if k in FORBIDDEN_LEAK_KEYS:
                raise AssertionError(f"Ground-truth key '{k}' leaked into LLM payload!")
            assert_zero_ground_truth_leakage(v)
    elif isinstance(payload, (list, tuple)):
        for it in payload:
            assert_zero_ground_truth_leakage(it)


def select_few_shot_exemplars(task_spec: Dict[str, Any], snapshot: Dict[str, Any]) -> str:
    tier = str(task_spec.get("tier", "")).upper()
    if tier in EXEMPLARS_BY_DOMAIN:
        return EXEMPLARS_BY_DOMAIN[tier]

    prompt_low = str(task_spec.get("prompt", "")).lower()
    wing = snapshot.get("brepWingedGraph", {})
    gs = snapshot.get("globalAndScan", {})
    chosen: List[str] = []
    if wing:
        chosen.append(EXEMPLARS_BY_DOMAIN["L3"])
    if gs.get("scanLoaded") or snapshot.get("analyticObservations") or "stl" in prompt_low or "scan" in prompt_low:
        chosen.append(EXEMPLARS_BY_DOMAIN["L2"])
    if any(w in prompt_low for w in ("sub-d", "subd", "fairing", "vỏ xe", "yếm", "shrink wrap", "shrink_wrap", "wheel arch", "cowl", "fender", "surface shell")):
        chosen.append(EXEMPLARS_BY_DOMAIN["SF"])
    if any(w in prompt_low for w in ("sheet", "flange", "hem", "jog", "bend", "press-brake", "v-die", "k-factor", "tấm", "chấn", "bẻ mép", "trải phẳng")):
        chosen.append(EXEMPLARS_BY_DOMAIN["SM"])
    if any(w in prompt_low for w in ("tube", "ống", "roll", "cage", "hoop", "notch", "ngàm", "gusset", "bản mã")):
        chosen.append(EXEMPLARS_BY_DOMAIN["L4"])
    if not chosen:
        chosen.append(EXEMPLARS_BY_DOMAIN["L1"])
    return "\n".join(chosen[:2])


def build_system_prompt(
    include_exemplars: bool = False,
    tier_hint: str = "",
    batch_json_mode: bool = False,
) -> str:
    base = TUBESCRIPT_BATCH_JSON_SYSTEM_PROMPT if batch_json_mode else TUBESCRIPT_SYSTEM_PROMPT
    if not include_exemplars:
        return base
    ex = EXEMPLARS_BY_DOMAIN.get(tier_hint.upper(), "\n".join(EXEMPLARS_BY_DOMAIN.values()))
    return f"{base}\n### Reference Syntax Exemplars\n```python\n{ex}```\n"


def _compact_winged_graph(wing: Dict[str, Any]) -> Dict[str, Any]:
    out: Dict[str, Any] = {}
    for body_id, bdata in (wing or {}).items():
        if not isinstance(bdata, dict):
            continue
        faces_compact = []
        for f in bdata.get("faces", []):
            faces_compact.append({
                k: f[k] for k in ("id", "surf", "normal", "centroidMm", "areaMm2", "radiusMm", "innerLoops")
                if k in f
            })
        edges_compact = []
        for e in bdata.get("edges", []):
            edges_compact.append({
                k: e[k] for k in ("id", "curve", "convexity", "closed", "lenMm", "radiusMm", "axis", "centroidMm", "faces")
                if k in e
            })
        com_val = bdata.get("centerOfMassMm") or bdata.get("comMm", [])
        out[body_id] = {
            "name": bdata.get("name", body_id),
            "isTubeMember": bdata.get("isTubeMember", False),
            "isSheetMetal": bdata.get("isSheetMetal", False),
            "volumeMm3": bdata.get("volumeMm3", 0.0),
            "centerOfMassMm": com_val,
            "faces": faces_compact,
            "edges": edges_compact,
        }
    return out


def format_spatial_context(task_spec: Dict[str, Any], snapshot: Dict[str, Any]) -> str:
    sections: List[str] = []
    vopts = task_spec.get("verify_options") or {}
    roi_task = task_spec.get("roi_box_mm")
    focus_handles = task_spec.get("focus_handles") or []

    constraints_info: Dict[str, Any] = {}
    if vopts:
        constraints_info["verifyOptions"] = vopts
    if task_spec.get("require_hidden_lines"):
        constraints_info["requireInternalHiddenLines"] = True
    if roi_task:
        constraints_info["roiBoxMm"] = roi_task
    if focus_handles:
        constraints_info["focusHandles"] = focus_handles
    if constraints_info:
        sections.append(f"### Verification & ROI Constraints\n{json.dumps(constraints_info, ensure_ascii=False)}")

    gs = snapshot.get("globalAndScan") or {}
    scan_ctx: Dict[str, Any] = {}
    for key in (
        "scanLoaded", "scanTriangleCount", "worldBBoxMm", "activeCropBoxMm",
        "extractedDatums", "liveSectionPolylines2D", "activeUserSelection", "lastMeasureResult",
    ):
        val = gs.get(key)
        if val not in (None, [], {}, False):
            scan_ctx[key] = val
    if scan_ctx:
        sections.append(f"### Global Workspace, Selection & Scan State\n{json.dumps(scan_ctx, ensure_ascii=False)}")

    obs = snapshot.get("analyticObservations") or {}
    if obs:
        sections.append(f"### Point2CAD Analytic Scan Observations (`scan.query_analytic`)\n{json.dumps(obs, ensure_ascii=False)}")

    dag = snapshot.get("parametricDag") or {}
    if dag.get("nodes") or dag.get("activeBodies"):
        dag_view = {
            "rollbackIndex": dag.get("rollbackIndex", -1),
            "activeBodies": dag.get("activeBodies", []),
            "nodes": dag.get("nodes", []),
        }
        if snapshot.get("structuredDiagnostics"):
            dag_view["structuredDiagnostics"] = snapshot["structuredDiagnostics"]
        sections.append(f"### Parametric Feature DAG\n{json.dumps(dag_view, ensure_ascii=False)}")

    wing = _compact_winged_graph(snapshot.get("brepWingedGraph") or {})
    if wing:
        sections.append(f"### B-Rep Winged Topology Graph (`B*.F*` Faces & `B*.E*` Edges)\n{json.dumps(wing, ensure_ascii=False)}")
    else:
        sections.append("### B-Rep Winged Topology Graph\n(Empty CAD workspace — create base sketch/datum/tube features.)")

    if snapshot.get("measureObservations"):
        sections.append(f"### Self-Measure Observations (`cad.measure` / `cad.cut_list_bom` / `cad.sheet_dfm` / `cad.sheet_bend_table`)\n{json.dumps(snapshot['measureObservations'], ensure_ascii=False)}")
    if snapshot.get("forceTubeScriptOutput"):
        sections.append("### FINAL SYNTHESIS REQUIRED\nRead-only measurement budget exhausted. Output the final ```python ... ``` `TubeScript` block now (no more tool_calls).")

    return "\n\n".join(sections)


def format_repair_feedback(repair_feedback: Dict[str, Any]) -> str:
    lines = [
        "### SELF-REPAIR REQUIRED — Previous attempt failed C++ VerifierLoop / Visual QA",
        "Fix every geometry, topological handle, syntax, or shop-floor DFM error listed below and output the complete corrected `TubeScript`.",
    ]
    failed_code = str(repair_feedback.get("failedTubeScript", "")).strip()
    if failed_code:
        lines.append(f"#### Failed `TubeScript` from Previous Round\n```python\n{failed_code}\n```")

    diags = repair_feedback.get("diagnostics") or []
    if diags:
        lines.append(f"#### C++ VerifierLoop / Compiler Diagnostics\n{json.dumps(diags, ensure_ascii=False, indent=2)}")

    dfm_keys = (
        "rewardTotal", "geometryValid", "dfmAllClear", "bentTubeViolationCount",
        "unnotchedIntersectionCount", "maxLaserInnerPenetrationMm", "minStlClearanceMm",
        "stlCollisionCount", "wrenchCollisionCount", "tigBlockedJunctionCount",
        "flatPlateValid", "danglingTopoRefCount", "solveSpaceConflictCount",
    )
    summary = {k: repair_feedback[k] for k in dfm_keys if k in repair_feedback}
    if repair_feedback.get("dfmSummary"):
        summary.update(repair_feedback["dfmSummary"])
    if summary:
        lines.append(f"#### Quantitative Verifier Metrics\n{json.dumps(summary, ensure_ascii=False)}")
    return "\n\n".join(lines)


def probe_scan_height_grid(
    rpc_call_fn: Any,
    snapshot: Dict[str, Any],
    roi_box_mm: Optional[Dict[str, Any]] = None,
) -> List[Dict[str, float]]:
    """General-purpose 3x3 bidirectional (-Z/+Z) BVH raycast elevation grid (< 0.2 ms, exposes arch undercuts)."""
    gs = snapshot.get("globalAndScan") or {}
    if not gs.get("scanLoaded"):
        return []
    bbox = roi_box_mm or gs.get("activeCropBoxMm") or gs.get("worldBBoxMm") or {}
    mn, mx = bbox.get("min"), bbox.get("max")
    if not (isinstance(mn, list) and isinstance(mx, list) and len(mn) == 3 and len(mx) == 3):
        return []
    dx = float(mx[0]) - float(mn[0])
    dy = float(mx[1]) - float(mn[1])
    z_top_seed = float(mx[2]) + 50.0
    z_bot_seed = float(mn[2]) - 50.0
    hits: List[Dict[str, float]] = []
    for fx in (0.2, 0.5, 0.8):
        for fy in (0.2, 0.5, 0.8):
            sx = round(float(mn[0]) + fx * dx, 2)
            sy = round(float(mn[1]) + fy * dy, 2)
            try:
                res_top = rpc_call_fn(
                    "scan.query_analytic",
                    {"query": "raycast", "seedPointWorld": [sx, sy, z_top_seed], "directionWorld": [0.0, 0.0, -1.0]},
                )
                if not (res_top.get("valid") and res_top.get("hit")):
                    continue
                pt_top = res_top.get("originOrPointMm", [sx, sy, 0.0])
                z_top_val = round(float(pt_top[2]), 2)
                entry: Dict[str, float] = {
                    "x": round(float(pt_top[0]), 2),
                    "y": round(float(pt_top[1]), 2),
                    "zSurfaceMm": z_top_val,
                }
                res_bot = rpc_call_fn(
                    "scan.query_analytic",
                    {"query": "raycast", "seedPointWorld": [sx, sy, z_bot_seed], "directionWorld": [0.0, 0.0, 1.0]},
                )
                if res_bot.get("valid") and res_bot.get("hit"):
                    z_bot_val = round(float(res_bot.get("originOrPointMm", [sx, sy, z_top_val])[2]), 2)
                    entry["zBottomMm"] = z_bot_val
                    if abs(z_top_val - z_bot_val) > 0.05:
                        entry["zUndersideMm"] = z_bot_val
                hits.append(entry)
            except Exception:
                continue
    return hits


def build_user_prompt(
    task_spec: Dict[str, Any],
    snapshot: Dict[str, Any],
    repair_feedback: Optional[Dict[str, Any]] = None,
    include_exemplars: bool = True,
    include_footer: bool = True,
) -> str:
    clean_spec = sanitize_task_spec_for_llm(task_spec)
    title = str(clean_spec.get("title", "")).strip()
    goal = str(clean_spec.get("prompt", "")).strip()
    step_idx = clean_spec.get("current_step_index")
    header = f"### Engineering Design Goal{f' (Step {int(step_idx) + 1})' if step_idx is not None else ''}\n"
    if title and title.lower() != goal.lower():
        header += f"**Title:** {title}\n"
    header += f"**Instruction:** {goal}"

    parts = [header, format_spatial_context(clean_spec, snapshot)]
    if include_exemplars:
        exemplar_code = select_few_shot_exemplars(clean_spec, snapshot)
        parts.append(f"### Domain Pattern Exemplar (Syntax & DFM Reference Only)\n```python\n{exemplar_code}```")
    if repair_feedback:
        parts.append(format_repair_feedback(repair_feedback))
    if include_footer:
        parts.append("Return ONLY the executable ```python ... ``` `TubeScript` block.")
    return "\n\n".join(parts)


def inspect_hlr_svg(hlr_svg_path: str) -> Dict[str, Any]:
    info = {"svgExists": False, "hasVisibleStrokes": False, "hasHiddenStrokes": False, "visibleCount": 0, "hiddenCount": 0}
    if hlr_svg_path and os.path.exists(hlr_svg_path):
        with open(hlr_svg_path, "r", encoding="utf-8", errors="replace") as fp:
            svg_txt = fp.read()
        info["svgExists"] = "<svg" in svg_txt
        info["visibleCount"] = svg_txt.count("hlr-visible")
        info["hiddenCount"] = svg_txt.count("hlr-hidden")
        info["hasVisibleStrokes"] = info["visibleCount"] > 0
        info["hasHiddenStrokes"] = info["hiddenCount"] > 0
    return info


def inspect_ortho_png(ortho_png_path: str) -> Dict[str, Any]:
    info = {"pngExists": False, "byteSize": 0, "widthPx": 0, "heightPx": 0}
    if ortho_png_path and os.path.exists(ortho_png_path):
        info["byteSize"] = os.path.getsize(ortho_png_path)
        with open(ortho_png_path, "rb") as fp:
            hdr = fp.read(24)
        if len(hdr) >= 24 and hdr[:8] == b"\x89PNG\r\n\x1a\n":
            w, h = struct.unpack(">II", hdr[16:24])
            info["pngExists"] = w > 0 and h > 0 and info["byteSize"] > 100
            info["widthPx"] = int(w)
            info["heightPx"] = int(h)
    return info


def build_vqa_prompt(
    task_spec: Dict[str, Any],
    snapshot: Dict[str, Any],
    hlr_svg_path: str,
    verify_report: Dict[str, Any],
    ortho_png_path: str = "",
    batch_json_mode: bool = False,
) -> str:
    clean_spec = sanitize_task_spec_for_llm(task_spec)
    hlr_info = inspect_hlr_svg(hlr_svg_path)
    eff_ortho_png = ortho_png_path or str(
        verify_report.get("orthoPngPath") or verify_report.get("orthoQuadPngPath") or ""
    )
    png_info = inspect_ortho_png(eff_ortho_png)
    som_handles = verify_report.get("placedSomHandles", [])
    cad_bbox = verify_report.get("cadBBoxMm") or snapshot.get("globalAndScan", {}).get("worldBBoxMm", {})
    vol = verify_report.get("totalVolumeMm3", 0.0)
    req_hidden = bool(clean_spec.get("require_hidden_lines", False))
    focus_handles = clean_spec.get("focus_handles", [])
    wing_summary = _compact_winged_graph(snapshot.get("brepWingedGraph") or {})

    body = (
        f"CADCodeVerify Visual QA Inspection for task: '{clean_spec.get('prompt', '')}'\n"
        f"- Orthographic 2x2 Quad Sheet sensor status: {json.dumps(png_info)}\n"
        f"- OCCT TKHLR vector projection report: {json.dumps(hlr_info)}\n"
        f"- Verified B-Rep metrics: volumeMm3={vol}, cadBBoxMm={json.dumps(cad_bbox)}, "
        f"dfmAllClear={bool(verify_report.get('dfmAllClear', False))}, "
        f"placedSomHandles={json.dumps(som_handles)}, requireHiddenLines={req_hidden}, focusHandles={json.dumps(focus_handles)}.\n"
        f"- Resulting B-Rep topology summary: {json.dumps(wing_summary)}\n\n"
        "Evaluate the binary checklist:\n"
        "1) VQA_01_ORTHO_QUAD_PNG: Are all 4 orthographic views cleanly rendered (pngExists=true, widthPx>0) and matching the requested geometry?\n"
        "2) VQA_02_TKHLR_SILHOUETTE: Are visible silhouettes complete and dashed TKHLR hidden lines present whenever internal bores/cavities are required?\n"
        "3) VQA_03_MANIFOLD_SOLID_INTENT: Does the 3D solid/frame topology and bounding box match the engineering prompt?\n"
    )
    if batch_json_mode:
        return body
    return (
        body
        + "Reply strictly with JSON:\n"
        + '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}, {"id": "VQA_02", "answer": "Yes"}, {"id": "VQA_03", "answer": "Yes"}], "feedback": ""}'
    )
