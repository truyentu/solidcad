"""Tier L3 (10 Multi-Feature Solid & TopoRef v2 Tasks) & Tier L4 (10 Roll Cage + Laser ID Notch + DFM Tasks)."""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List

_GOLDEN_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "golden_references.json")


def attach_golden_refs(tasks: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    if not os.path.exists(_GOLDEN_PATH):
        return tasks
    with open(_GOLDEN_PATH, "r", encoding="utf-8") as fp:
        refs = json.load(fp)
    for t in tasks:
        ref = refs.get(t["id"])
        if isinstance(ref, dict):
            t["expected_volume_mm3"] = float(ref["expected_volume_mm3"])
            t["expected_bbox_mm"] = dict(ref["expected_bbox_mm"])
    return tasks


def get_l3_tasks() -> List[Dict[str, Any]]:
    def _l3_01_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        concave = [e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"] if e.get("convexity") == "Concave"]
        assert concave, "Expected concave inner corner edge on L-bracket"
        return f"ws.fillet(edges={[concave[0]]!r}, radius=3.5, name='InnerFillet')\n"

    def _l3_02_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        vert_edges = [
            e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"]
            if e.get("convexity") == "Convex" and abs(e.get("axis", [0, 0, 0])[2]) > 0.9
        ]
        return f"ws.fillet(edges={vert_edges!r}, radius=6.0, name='CornerFillets')\n"

    def _l3_02_step1(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_faces = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
        ]
        return f"ws.shell(open_faces={[top_faces[0]]!r}, thickness=3.0, name='HollowEnclosure')\n"

    def _l3_03_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_f = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
        ][0]
        return (
            f"with ws.sketch(support={top_f!r}) as sk:\n"
            "    sk.center_rect((0.0, 0.0), w=44.0, h=32.0)\n"
            "ws.cut_extrude(sk, target_body='B1', depth=12.0, flip=True, name='TopPocket')\n"
        )

    def _l3_04_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        outer_rims = [
            e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"]
            if e.get("closed") and e.get("convexity") == "Convex" and e.get("radiusMm", 0.0) > 30.0
        ]
        return f"ws.chamfer(edges={[outer_rims[0]]!r}, distance=1.5, name='RimChamfer')\n"

    def _l3_05_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        caps = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and abs(f.get("normal", [0, 0, 0])[2]) > 0.95
        ]
        return f"ws.shell(open_faces={caps!r}, thickness=2.5, name='HollowLoftDuct')\n"

    def _l3_06_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        pos_x_cap = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[0] > 0.95
        ][0]
        return f"ws.offset_face(face={pos_x_cap!r}, offset=10.0, name='ExtendSweepEnd')\n"

    def _l3_08_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_long_edges = [
            e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"]
            if e.get("convexity") == "Convex" and e.get("lenMm", 0.0) > 85.0 and e.get("centroidMm", [0, 0, 0])[2] > 20.0
        ]
        return (
            f"ws.chamfer(edges={[top_long_edges[0]]!r}, distance=4.0, distance2=2.0, name='AsymChamfer')\n"
            "ws.hole_wizard(target_body='B1', bolt_size='M8', hole_type='Countersink', "
            "points=[(-24.0, 0.0, 26.0), (24.0, 0.0, 26.0)], axis=(0,0,-1), through_all=True)\n"
        )

    def _l3_09_step0(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        neg_x_edges = [
            e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"]
            if e.get("convexity") == "Convex"
            and e.get("centroidMm", [0, 0, 0])[0] < -35.0
            and e.get("centroidMm", [0, 0, 0])[2] > 25.0
        ]
        return f"ws.fillet(edges={[neg_x_edges[0]]!r}, radius=4.0, name='TopLeftFillet')\n"

    def _l3_09_step1(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        pos_x_face = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[0] > 0.95
        ][0]
        return f"ws.offset_face(face={pos_x_face!r}, offset=12.0, name='PushRightFace')\n"

    tasks: List[Dict[str, Any]] = [
        {
            "id": "L3_01_lbracket_fillet_upstream_coedit",
            "tier": "L3",
            "title": "L-Bracket Concave Fillet + Upstream Depth Co-Edit",
            "prompt": "Fillet concave inner corner of L-bracket R3.5, surviving upstream depth resize 50->68 mm.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.closed_polyline([(0,0), (80,0), (80,12), (12,12), (12,65), (0,65)])\n"
                "ws.extrude(sk, depth=50.0, name='LBracketBase')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_01_step0],
            "post_coedit_resize": {
                "summary": "Resize Upstream L-Bracket Depth",
                "after_params": {"sketchId": {"kind": "ObjectIdRef", "val": 1}, "depthMm": {"kind": "LengthMm", "val": 68.0}},
            },
        },
        {
            "id": "L3_02_hollow_shell_enclosure",
            "tier": "L3",
            "title": "Filleted Housing + 3mm Top-Open Shell",
            "prompt": "Fillet 4 vertical corners R6 on 90x70x45 housing, then shell 3 mm removing top face.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=90.0, h=70.0)\n"
                "ws.extrude(sk, depth=45.0, name='HousingBox')\n"
            ),
            "num_agent_steps": 2,
            "step_prompts": [
                "Fillet all 4 vertical convex edges of B1 with radius 6.0 mm.",
                "Shell B1 to 3.0 mm wall thickness removing the +Z top planar face.",
            ],
            "mock_step_synthesizers": [_l3_02_step0, _l3_02_step1],
        },
        {
            "id": "L3_03_host_face_pocket_coedit",
            "tier": "L3",
            "title": "Host-Face Parametric Pocket + Base Height Co-Edit",
            "prompt": "Cut a 44x32x12 mm pocket hosted on top face of B1, surviving upstream height resize 30->44 mm.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=100.0, h=80.0)\n"
                "ws.extrude(sk, depth=30.0, name='BaseBlock')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_03_step0],
            "post_coedit_resize": {
                "summary": "Grow Base Block Height",
                "after_params": {"sketchId": {"kind": "ObjectIdRef", "val": 1}, "depthMm": {"kind": "LengthMm", "val": 44.0}},
            },
        },
        {
            "id": "L3_04_revolve_flanged_bushing",
            "tier": "L3",
            "title": "360° Revolved Flanged Bushing + Rim Chamfer",
            "prompt": "Chamfer the outer circular flange rim (1.5 mm) of the revolved stepped bushing.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.closed_polyline([(14,0), (36,0), (36,10), (24,10), (24,42), (14,42)])\n"
                "ws.revolve(sk, angle_deg=360.0, axis_mode='SketchY', name='FlangedBushing')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_04_step0],
        },
        {
            "id": "L3_05_loft_transition_duct_shell",
            "tier": "L3",
            "title": "Ruled Loft Transition Duct + 2-Cap Open Shell",
            "prompt": "Shell the ruled loft transition solid to 2.5 mm wall thickness opening both +Z and -Z end caps.",
            "setup_tubescript": (
                "pl_top = ws.datum_plane(name='LoftTop', origin=(0.0, 0.0, 55.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support='XY') as sk1:\n"
                "    sk1.center_rect((0.0, 0.0), w=84.0, h=64.0)\n"
                "with ws.sketch(support=pl_top) as sk2:\n"
                "    sk2.center_rect((0.0, 0.0), w=52.0, h=40.0)\n"
                "ws.loft([sk1, sk2], ruled=True, name='TransitionDuct')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_05_step0],
        },
        {
            "id": "L3_06_sweep_bar_and_offset_face",
            "tier": "L3",
            "title": "Swept Ø18 Rod + +10mm Offset End Face",
            "prompt": "Offset the +X planar end cap of the swept Ø18 mm bar outward by +10.0 mm.",
            "setup_tubescript": (
                "with ws.sketch(support='YZ') as prof:\n"
                "    prof.circle((0.0, 0.0), dia=18.0)\n"
                "with ws.sketch(support='XY') as path:\n"
                "    path.open_polyline([(0.0, 0.0), (95.0, 0.0)])\n"
                "ws.sweep(prof, path, name='SweptBar')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_06_step0],
        },
        {
            "id": "L3_07_merged_fin_and_dual_holes",
            "tier": "L3",
            "title": "Multi-Body Merged Cooling Fin + Dual M6 Holes",
            "prompt": "Extrude 110x60x10 base plate, merge 8x52x18 raised cooling fin at X=-30, and drill 2x M6 holes at X=35.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk_base:\n"
                "    sk_base.center_rect((0.0, 0.0), w=110.0, h=60.0)\n"
                "base = ws.extrude(sk_base, depth=10.0, name='HeatsinkBase')\n"
                "pl_fin = ws.datum_plane(name='FinPlane', origin=(0.0, 0.0, 10.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl_fin) as sk_fin:\n"
                "    sk_fin.center_rect((-30.0, 0.0), w=8.0, h=52.0)\n"
                "fin1 = ws.extrude(sk_fin, depth=18.0, merge=True, merge_target=base, name='Fin1')\n"
                "ws.hole_wizard(target_body=fin1, bolt_size='M6', hole_type='Simple', points=[(35.0, -18.0, 10.0), (35.0, 18.0, 10.0)], axis=(0,0,-1), through_all=True)\n"
            ),
        },
        {
            "id": "L3_08_asymmetric_chamfer_and_csk",
            "tier": "L3",
            "title": "Asymmetric 4x2mm Chamfer + Dual M8 Countersinks",
            "prompt": "Apply 4x2 mm two-distance chamfer on top long edge of B1 and drill 2x M8 Countersink holes.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=90.0, h=65.0)\n"
                "ws.extrude(sk, depth=26.0, name='MachinedBlock')\n"
            ),
            "num_agent_steps": 1,
            "mock_step_synthesizers": [_l3_08_step0],
        },
        {
            "id": "L3_09_fillet_and_offset_face_survival",
            "tier": "L3",
            "title": "Selective Edge Fillet + Opposite Face Push-Pull",
            "prompt": "Fillet top-left -X edge R4 on B1, then offset opposite +X planar face +12 mm without dangling TopoRefs.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=75.0, h=55.0)\n"
                "ws.extrude(sk, depth=28.0, name='ClevisBody')\n"
            ),
            "num_agent_steps": 2,
            "step_prompts": [
                "Fillet the top -X convex edge of B1 with radius 4.0 mm.",
                "Offset the +X planar side face of B1 by +12.0 mm.",
            ],
            "mock_step_synthesizers": [_l3_09_step0, _l3_09_step1],
        },
        {
            "id": "L3_10_symmetric_lframe_diagonal_rib",
            "tier": "L3",
            "title": "Symmetric L-Frame + Diagonal Stiffener Rib",
            "prompt": "Fuse a 6 mm central diagonal Rib stiffener from (14, 48) to (56, 14) onto the symmetric L-frame B1.",
            "setup_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.closed_polyline([(0,0), (65,0), (65,14), (14,14), (14,55), (0,55)])\n"
                "ws.extrude(sk, depth=40.0, mode='Symmetric', name='BracketFrame')\n"
            ),
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as rib_sk:\n"
                "    rib_sk.open_polyline([(14.0, 48.0), (56.0, 14.0)])\n"
                "ws.rib(rib_sk, target_body='B1', thickness=6.0, extrude_dir='ParallelToSketch', flip_material=False, name='CenterStiffenerRib')\n"
            ),
        },
    ]
    return attach_golden_refs(tasks)


def get_l4_tasks(scan_stl_path: str) -> List[Dict[str, Any]]:
    return attach_golden_refs([
        {
            "id": "L4_01_main_hoop_clr_valid",
            "tier": "L4",
            "title": "4-Point Symmetric BentTube Main Hoop (OD 48.3x3.0, CLR 145)",
            "prompt": "Route a symmetric 4-point Main Hoop BentTube (OD 48.3x3.0 mm, CLR 145 mm, min clamp >= 75 mm) passing BentTubeValidator.",
            "canonical_tubescript": (
                "ws.bent_tube(pi_points=[(-450.0, 0.0, 0.0), (-450.0, 0.0, 650.0), (450.0, 0.0, 650.0), (450.0, 0.0, 0.0)],\n"
                "             od=48.3, wall=3.0, clr=145.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
            ),
        },
        {
            "id": "L4_02_t_junction_laser_id_notch",
            "tier": "L4",
            "title": "90° T-Junction 4-Axis Laser ID Notch (pen == 0.000 mm)",
            "prompt": "Build OD 48.3x3.0 header and 90 deg OD 38.0x2.5 cross-bar notched with Laser InnerDiameter mode (0.000 mm inner gouge).",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-300.0, 0.0, 0.0), end=(300.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainHoop', name='Header')\n"
                "t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 280.0, 0.0), od=38.0, wall=2.5, role='CrossBar', name='Branch90')\n"
                "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.0)\n"
            ),
        },
        {
            "id": "L4_03_oblique_60deg_brace_and_gusset",
            "tier": "L4",
            "title": "60° Diagonal Brace Laser ID Notch + Lightened Corner Gusset",
            "prompt": "Notch a 60 deg diagonal brace (OD 38x2.5) into an OD 48.3x3.0 header (Laser ID, 0.5 mm gap) and add an 85 mm lightened Corner Gusset.",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-320.0, 0.0, 0.0), end=(320.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainHoop', name='Header')\n"
                "t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(160.0, 277.128, 0.0), od=38.0, wall=2.5, role='GussetBrace', name='Diag60')\n"
                "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
                "ws.corner_gusset(tube_a=t1, tube_b=t2, leg=85.0, thickness=4.0, weld_gap=1.0, hole_dia=20.0)\n"
            ),
        },
        {
            "id": "L4_04_gusset_with_tab_and_slot",
            "tier": "L4",
            "title": "90° Tube Node + Interlocking Tab & Slot Corner Gusset",
            "prompt": "Build 90 deg tube joint with Laser ID notch and a 90 mm Corner Gusset featuring interlocking Tab & Slot (0.10 mm clearance).",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-100.0, 0.0, 0.0), end=(320.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainHoop', name='TubeA')\n"
                "t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 320.0, 0.0), od=48.3, wall=3.0, role='CrossBar', name='TubeB')\n"
                "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
                "ws.corner_gusset(tube_a=t1, tube_b=t2, leg=90.0, thickness=4.0, weld_gap=1.0, tab_slot=True, tab_width=20.0, fit_clearance=0.10)\n"
            ),
        },
        {
            "id": "L4_05_bent_halo_and_mirror_bars",
            "tier": "L4",
            "title": "BentTube A-Pillar + YZ Mirror + Notched Roof Crossbar",
            "prompt": "Create left BentTube A-Pillar, mirror across YZ plane, and connect with a Laser ID notched roof crossbar.",
            "canonical_tubescript": (
                "left_bar = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 500.0), (-350.0, 420.0, 500.0)],\n"
                "                        od=48.3, wall=3.0, clr=130.0, min_clamp=75.0, role='APillarHalo', name='LeftAPillar')\n"
                "right_bar = ws.mirror_tube(source=left_bar, plane='YZ', name='RightAPillar')\n"
                "roof_bar = ws.cut_weld_tube(start=(-350.0, 260.0, 500.0), end=(350.0, 260.0, 500.0), od=38.0, wall=2.5, role='CrossBar', name='RoofBar')\n"
                "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
            ),
        },
        {
            "id": "L4_06_miter_corner_and_end_caps",
            "tier": "L4",
            "title": "90° Mitered Frame Corner (1.0mm Gap) + Laser End Caps",
            "prompt": "Join two equal-OD 42.4x2.6 mm frame tubes with a 90 deg Miter cut (1.0 mm weld gap) and cap the open end.",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(280.0, 0.0, 0.0), od=42.4, wall=2.6, role='CrossBar', name='LegX')\n"
                "t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 280.0, 0.0), od=42.4, wall=2.6, role='CrossBar', name='LegY')\n"
                "ws.notch(branch=t2, header=t1, notch_type='Miter', mode='InnerDiameter', weld_gap=1.0)\n"
                "ws.end_cap(tube=t1, at_end='FinishEnd', direction='Outward', thickness=3.0)\n"
            ),
        },
        {
            "id": "L4_07_auto_notch_tri_node_frame",
            "tier": "L4",
            "title": "3-Member Roll Cage Frame via 3-Tier AutoNotchSolver",
            "prompt": "Assemble MainHoop pillar with staggered DoorBar (z=180) and CrossBar (z=360) for full TIG torch clearance and solve all notches automatically with Laser ID mode.",
            "canonical_tubescript": (
                "ws.cut_weld_tube(start=(0.0, 0.0, -50.0), end=(0.0, 0.0, 550.0), od=48.3, wall=3.0, role='MainHoop', name='Pillar')\n"
                "ws.cut_weld_tube(start=(0.0, 0.0, 180.0), end=(380.0, 0.0, 180.0), od=42.4, wall=2.6, role='DoorBar', name='DoorBar')\n"
                "ws.cut_weld_tube(start=(0.0, 0.0, 360.0), end=(0.0, 320.0, 360.0), od=38.0, wall=2.5, role='CrossBar', name='LateralBar')\n"
                "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
            ),
        },
        {
            "id": "L4_08_scan_cleared_roll_bar_strut",
            "tier": "L4",
            "title": "Scan-Cleared Overhead Roll Bar & Notched Strut (0 STL Collisions)",
            "prompt": "Route an overhead hoop and notched rear strut above the STL scan reference with >= 10 mm STL clearance and TIG torch access.",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 10.0},
            "canonical_tubescript": (
                "t1 = ws.bent_tube(pi_points=[(-180.0, 0.0, 120.0), (-180.0, 0.0, 420.0), (180.0, 0.0, 420.0), (180.0, 0.0, 120.0)],\n"
                "                  od=48.3, wall=3.0, clr=110.0, min_clamp=70.0, role='MainHoop', name='ScanClearedHoop')\n"
                "t2 = ws.cut_weld_tube(start=(0.0, 0.0, 420.0), end=(0.0, 260.0, 220.0), od=38.0, wall=2.5, role='CrossBar', name='RearStrut')\n"
                "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
            ),
        },
        {
            "id": "L4_09_u_bend_hoop_with_dual_caps",
            "tier": "L4",
            "title": "CNC Bent Bull-Bar Hoop + Dual Weldment End Caps",
            "prompt": "Build a CNC BentTube bull-bar hoop (OD 48.3x3.0, CLR 145 mm, min clamp >= 80 mm) with Start and Finish outward end caps.",
            "canonical_tubescript": (
                "b = ws.bent_tube(pi_points=[(-280.0, 0.0, 0.0), (-280.0, 320.0, 0.0), (280.0, 320.0, 0.0), (280.0, 0.0, 0.0)],\n"
                "                 od=48.3, wall=3.0, clr=145.0, min_clamp=80.0, role='MainHoop', name='BullBar')\n"
                "ws.end_cap(tube=b, at_end='StartEnd', direction='Outward', thickness=4.0)\n"
                "ws.end_cap(tube=b, at_end='FinishEnd', direction='Outward', thickness=4.0)\n"
            ),
        },
        {
            "id": "L4_10_full_cage_bay_bracket_combo",
            "tier": "L4",
            "title": "Hybrid Roll Cage Bay + Laser ID Notch + Gusset + Base Foot Plate",
            "prompt": "Build complete MainHoop + notched CrossBar + Corner Gusset + bolted 120x120x8 mm foot mounting plate passing all 5 DFM Oracles.",
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='FootDeck', origin=(-400.0, 0.0, -8.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=120.0, h=120.0, fillet_r=10.0)\n"
                "    for sx in (-1, 1):\n"
                "        for sy in (-1, 1):\n"
                "            sk.circle((sx * 42.0, sy * 42.0), dia=10.5)\n"
                "ws.extrude(sk, depth=8.0, name='FootPlate')\n"
                "t1 = ws.bent_tube(pi_points=[(-400.0, 0.0, 0.0), (-400.0, 0.0, 620.0), (400.0, 0.0, 620.0), (400.0, 0.0, 0.0)],\n"
                "                  od=48.3, wall=3.0, clr=145.0, min_clamp=75.0, role='MainHoop', name='MainHoop')\n"
                "t2 = ws.cut_weld_tube(start=(-400.0, 0.0, 300.0), end=(400.0, 0.0, 300.0), od=38.0, wall=2.5, role='CrossBar', name='HarnessBar')\n"
                "ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)\n"
                "ws.corner_gusset(tube_a=t1, tube_b=t2, leg=80.0, thickness=4.0, weld_gap=1.0, hole_dia=20.0)\n"
            ),
        },
    ])
