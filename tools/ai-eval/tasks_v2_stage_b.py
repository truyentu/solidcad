"""Eval Suite v2: 20 Stage B-2/B-3/B-4 AI Co-Pilot v2 Tasks (SHS/RHS, Weldments, Solid 3D v2, Self-Measure, BOM/ShopPack).

Zero overlap/edits to the 40 Eval v1 tasks (tasks_l1_l2.py, tasks_l3_l4.py).
"""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List

_GOLDEN_V2_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "golden_references_v2.json")


def attach_golden_refs_v2(tasks: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    if not os.path.exists(_GOLDEN_V2_PATH):
        return tasks
    with open(_GOLDEN_V2_PATH, "r", encoding="utf-8") as fp:
        refs = json.load(fp)
    for t in tasks:
        ref = refs.get(t["id"])
        if isinstance(ref, dict):
            t["expected_volume_mm3"] = float(ref["expected_volume_mm3"])
            t["expected_bbox_mm"] = dict(ref["expected_bbox_mm"])
    return tasks


def get_v2_stage_b_tasks() -> List[Dict[str, Any]]:
    def _v2_10_mirror_face(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        neg_x = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[0] < -0.95
        ]
        assert neg_x, "Expected -X planar face on asymmetric bracket"
        return f"ws.mirror_3d(target_body='B1', plane={neg_x[0]!r}, merge=True, name='MirrorFaceBracket')\n"

    def _v2_13_chamfer_dist_angle(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_e = [
            e["id"] for e in snap["brepWingedGraph"]["B1"]["edges"]
            if e.get("convexity") == "Convex" and e.get("centroidMm", [0, 0, 0])[2] > 18.0 and e.get("lenMm", 0.0) > 60.0
        ]
        assert top_e, "Expected top long convex edge for DistAngle chamfer"
        return f"ws.chamfer(edges={[top_e[0]]!r}, distance=4.0, angle_deg=30.0, mode='DistanceAngle', name='DistAngleChamfer')\n"

    def _v2_14_full_round_fillet(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        faces = snap["brepWingedGraph"]["B1"]["faces"]
        f_neg_y = [f["id"] for f in faces if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[1] < -0.95][0]
        f_top = [f["id"] for f in faces if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95][0]
        f_pos_y = [f["id"] for f in faces if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[1] > 0.95][0]
        return f"ws.fillet(full_round_faces={[f_neg_y, f_top, f_pos_y]!r}, name='FullRoundTop')\n"

    def _v2_15_face_loop_fillet(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_f = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
        ][0]
        return f"ws.fillet(face_loops={[top_f]!r}, radius=2.5, name='TopFaceLoopFillet')\n"

    def _v2_16_offset_cyl_bore(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        cyl_f = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Cylinder"
        ]
        assert cyl_f, "Expected cylindrical bore face on holed plate"
        return f"ws.offset_face(face={cyl_f[0]!r}, offset=2.0, name='EnlargeBoreRadial')\n"

    def _v2_18_face_mate(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        f_b1_pos_x = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[0] > 0.95
        ][0]
        f_b2_neg_x = [
            f["id"] for f in snap["brepWingedGraph"]["B2"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[0] < -0.95
        ][0]
        return (
            f"ws.move_copy(target_body='B2', from_face={f_b2_neg_x!r}, to_face={f_b1_pos_x!r}, "
            "align_flip=True, copy=False, name='FaceMateBlocks')\n"
        )

    def _v2_20_up_to_body_tube(snap: Dict[str, Any], _obs: Dict[str, Any]) -> str:
        top_f = [
            f["id"] for f in snap["brepWingedGraph"]["B1"]["faces"]
            if f.get("surf") == "Plane" and f.get("normal", [0, 0, 0])[2] > 0.95
        ][0]
        return (
            f"with ws.sketch(support={top_f!r}, name='LegSk') as sk:\n"
            "    sk.center_rect((0.0, 0.0), w=36.0, h=30.0)\n"
            "ws.extrude(sk, depth=50.0, mode='UpToBody', target_body='T1', merge=True, merge_target='B1', name='UpToTubeLeg')\n"
        )

    tasks: List[Dict[str, Any]] = [
        {
            "id": "V2_01_shs_rhs_box_frame",
            "tier": "V2_TUBE",
            "prompt": "Create an RHS 60x40x3 main frame beam (TopFlush) and a 45-degree rotated SHS 40x40x3 cross tube.",
            "canonical_tubescript": (
                "ws.cut_weld_tube(start=(-150, 0, 0), end=(150, 0, 0), profile='RHS', width=60.0, height=40.0, wall=3.0, alignment='TopFlush', name='MainRhs')\n"
                "ws.cut_weld_tube(start=(0, 80, 0), end=(0, 260, 0), profile='SHS', width=40.0, wall=3.0, rotation_deg=45.0, name='CrossShs45')\n"
            ),
        },
        {
            "id": "V2_02_sketch_chain_miter",
            "tier": "V2_TUBE",
            "prompt": "Build a closed 320x220 mm rectangular RHS 50x30x2.5 chassis sub-frame using sketch_chain_tubes with Miter corners.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='FrameSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=320.0, h=220.0)\n"
                "ws.sketch_chain_tubes(sk, profile='RHS', width=50.0, height=30.0, wall=2.5, joint_mode='Miter', name_prefix='MiterRhs')\n"
            ),
        },
        {
            "id": "V2_03_sketch_chain_butt",
            "tier": "V2_TUBE",
            "prompt": "Build an open 3-segment U-frame from SHS 40x40x3 tubing using sketch_chain_tubes with ButtFirst corners.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='UFrameSk') as sk:\n"
                "    p1 = sk.point((-150.0, 120.0), fixed=True)\n"
                "    p2 = sk.point((-150.0, 0.0), fixed=True)\n"
                "    p3 = sk.point((150.0, 0.0), fixed=True)\n"
                "    p4 = sk.point((150.0, 120.0), fixed=True)\n"
                "    sk.line(p1, p2)\n"
                "    sk.line(p2, p3)\n"
                "    sk.line(p3, p4)\n"
                "ws.sketch_chain_tubes(sk, profile='SHS', width=40.0, wall=3.0, joint_mode='ButtFirst', name_prefix='ButtShs')\n"
            ),
        },
        {
            "id": "V2_04_rhs_box_od_cope_and_endcap_auto",
            "tier": "V2_TUBE",
            "prompt": "Create intersecting RHS 60x40x3 T-joint, apply Box OD Cope with 1.0 mm weld gap, and seal open branch end with Auto EndCap.",
            "canonical_tubescript": (
                "h = ws.cut_weld_tube(start=(-180, 0, 0), end=(180, 0, 0), profile='RHS', width=60.0, height=40.0, wall=3.0, name='RhsHeader')\n"
                "b = ws.cut_weld_tube(start=(0, 0, 0), end=(0, 200, 0), profile='RHS', width=60.0, height=40.0, wall=3.0, name='RhsBranch')\n"
                "ws.notch(b, h, mode='OuterDiameter', weld_gap=1.0)\n"
                "ws.end_cap(b, at_end='Auto', direction='Outward', thickness=4.0, setback=1.0, name='RhsAutoCap')\n"
            ),
        },
        {
            "id": "V2_05_corner_gusset_both_chamfer",
            "tier": "V2_TUBE",
            "prompt": "Create intersecting 42x3 mm round tubes, laser-ID notch, and weld a 4 mm Corner Gusset with 12 mm nose chamfer and Both-leg Tab & Slot.",
            "canonical_tubescript": (
                "h = ws.cut_weld_tube(start=(-180, 0, 0), end=(180, 0, 0), od=42.0, wall=3.0, name='Header42')\n"
                "b = ws.cut_weld_tube(start=(0, 0, 0), end=(0, 220, 0), od=42.0, wall=3.0, name='Branch42')\n"
                "ws.notch(b, h, mode='InnerDiameter', weld_gap=1.0)\n"
                "ws.corner_gusset(h, b, leg=75.0, thickness=4.0, weld_gap=1.0, hole_dia=16.0, chamfer_nose=12.0, "
                "tab_slot=True, tab_target='Both', tab_width=18.0, tab_depth=2.5, fit_clearance=0.10, name='GussetBoth')\n"
            ),
        },
        {
            "id": "V2_06_standalone_tab_and_slot_plate_tube",
            "tier": "V2_TUBE",
            "prompt": "Attach a 4 mm flat mounting plate to an SHS 40x40x3 rail using standalone tab_and_slot with 2 laser-fit interlocking tabs.",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-160, 0, 0), end=(160, 0, 0), profile='SHS', width=40.0, wall=3.0, name='ShsRail')\n"
                "with ws.sketch(support='XY', name='PlateSk') as sk:\n"
                "    sk.center_rect((0.0, 45.0), w=100.0, h=50.0)\n"
                "plate = ws.extrude(sk, depth=4.0, mode='MidPlane', name='MountPlate')\n"
                "ws.tab_and_slot(plate, t1, tab_count=2, tab_width=16.0, tab_depth=3.0, clearance=0.10, end_inset=8.0, name='PlateTubeTabSlot')\n"
            ),
        },
        {
            "id": "V2_07_welding_jig_avoid_gusset",
            "tier": "V2_TUBE",
            "prompt": "Build a notched 38x2.5 mm T-joint with corner gusset and generate a 3D-printable welding jig avoiding adjacent gussets.",
            "verify_options": {"maxAllowedTigBlockedPoints": 24},
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-180, 0, 0), end=(180, 0, 0), od=38.0, wall=2.5, name='JigHeader')\n"
                "t2 = ws.cut_weld_tube(start=(0, 0, 0), end=(0, 200, 0), od=38.0, wall=2.5, name='JigBranch')\n"
                "ws.notch(t2, t1, mode='InnerDiameter', weld_gap=0.5)\n"
                "ws.corner_gusset(t1, t2, leg=65.0, thickness=4.0, weld_gap=1.0, name='AdjacentGusset')\n"
                "ws.welding_jig(t1, t2, arm_length=45.0, wall_thickness=8.0, clearance=0.30, avoid_adjacent_gussets=True, name='FixtureJig')\n"
            ),
        },
        {
            "id": "V2_08_combine_solid_tube_saddle",
            "tier": "V2_SOLID",
            "prompt": "Subtract a 38 mm round tube from a solid mounting clamp block using multi-domain ws.combine Cut.",
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-120, 0, 15), end=(120, 0, 15), od=38.0, wall=2.5, name='SaddleTube')\n"
                "with ws.sketch(support='XY', name='ClampSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=60.0, h=70.0)\n"
                "blk = ws.extrude(sk, depth=22.0, name='ClampBlock')\n"
                "ws.combine(blk, [t1], operation='Cut', keep_tools=True, name='SaddleCut')\n"
            ),
        },
        {
            "id": "V2_09_combine_solid_union",
            "tier": "V2_SOLID",
            "prompt": "Merge two separate overlapping mounting solid bodies using ws.combine Union.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='BaseSk') as sk1:\n"
                "    sk1.center_rect((0.0, 0.0), w=80.0, h=40.0)\n"
                "b1 = ws.extrude(sk1, depth=12.0, merge=False, name='BasePlate')\n"
                "with ws.sketch(support='XY', name='BossSk') as sk2:\n"
                "    sk2.center_rect((20.0, 0.0), w=30.0, h=30.0)\n"
                "b2 = ws.extrude(sk2, depth=28.0, merge=False, name='BossBlock')\n"
                "ws.combine(b1, [b2], operation='Union', name='UnifiedBracket')\n"
            ),
        },
        {
            "id": "V2_10_mirror_3d_solid_face",
            "tier": "V2_SOLID",
            "prompt": "Mirror body B1 across its -X planar face and fuse into a symmetric bracket.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='HalfSk') as sk:\n"
                "    sk.center_rect((25.0, 0.0), w=50.0, h=40.0)\n"
                "ws.extrude(sk, depth=16.0, name='HalfBracket')\n"
            ),
            "mock_step_synthesizers": [_v2_10_mirror_face],
        },
        {
            "id": "V2_11_pattern_3d_circular",
            "tier": "V2_SOLID",
            "prompt": "Create a circular flange ring and array 6 radial mounting lugs around Z using Circular pattern_3d.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='RingSk') as sk1:\n"
                "    sk1.circle((0.0, 0.0), dia=90.0)\n"
                "    sk1.circle((0.0, 0.0), dia=50.0)\n"
                "ws.extrude(sk1, depth=10.0, name='FlangeRing')\n"
                "with ws.sketch(support='XY', name='LugSk') as sk2:\n"
                "    sk2.center_rect((48.0, 0.0), w=16.0, h=14.0)\n"
                "lug = ws.extrude(sk2, depth=10.0, merge=False, name='SeedLug')\n"
                "ws.pattern_3d(target_body=lug, mode='Circular', axis_origin=(0, 0, 0), axis_dir=(0, 0, 1), "
                "count=6, total_angle=360.0, equal_spacing=True, fuse=False, name='RadialLugs')\n"
            ),
        },
        {
            "id": "V2_12_pattern_3d_dir2_skip_features",
            "tier": "V2_SOLID",
            "prompt": "Create a base plate with one boss and build a 3x2 Dir2 feature-scope linear pattern skipping instance 4.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='GridPlateSk') as sk1:\n"
                "    sk1.center_rect((30.0, 18.0), w=100.0, h=80.0)\n"
                "plate = ws.extrude(sk1, depth=8.0, name='GridPlate')\n"
                "with ws.sketch(support='XY', name='BossSeedSk') as sk2:\n"
                "    sk2.circle((5.0, 5.0), dia=10.0)\n"
                "boss = ws.extrude(sk2, depth=14.0, merge=True, merge_target=plate, name='SeedBoss')\n"
                "ws.pattern_3d(target_body=plate, mode='Linear', direction=(1, 0, 0), spacing=25.0, count=3, "
                "dir2_enabled=True, dir2_direction=(0, 1, 0), dir2_spacing=25.0, dir2_count=2, "
                "skip_indices=[4], scope='Features', features=[boss], fuse=True, name='GridBosses')\n"
            ),
        },
        {
            "id": "V2_13_chamfer_distance_angle",
            "tier": "V2_SOLID",
            "prompt": "Apply a 4 mm x 30 deg DistanceAngle chamfer to a top long edge of body B1.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='BlockSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=80.0, h=50.0)\n"
                "ws.extrude(sk, depth=20.0, name='ChamferBlock')\n"
            ),
            "mock_step_synthesizers": [_v2_13_chamfer_dist_angle],
        },
        {
            "id": "V2_14_fillet_full_round",
            "tier": "V2_SOLID",
            "prompt": "Apply a 3-face Full-Round fillet across the top and two Y side faces of body B1.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='LugSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=80.0, h=30.0)\n"
                "ws.extrude(sk, depth=20.0, name='RoundLug')\n"
            ),
            "mock_step_synthesizers": [_v2_14_full_round_fillet],
        },
        {
            "id": "V2_15_fillet_face_loop",
            "tier": "V2_SOLID",
            "prompt": "Apply a 2.5 mm Face-Loop fillet around the entire top planar face of body B1.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='LoopSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=70.0, h=50.0)\n"
                "ws.extrude(sk, depth=20.0, name='LoopBlock')\n"
            ),
            "mock_step_synthesizers": [_v2_15_face_loop_fillet],
        },
        {
            "id": "V2_16_offset_face_cylindrical_radial",
            "tier": "V2_SOLID",
            "prompt": "Radially offset the cylindrical bore face of body B1 by +2.0 mm using ws.offset_face.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='BorePlateSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=70.0, h=70.0)\n"
                "    sk.circle((0.0, 0.0), dia=20.0)\n"
                "ws.extrude(sk, depth=20.0, name='BorePlate')\n"
            ),
            "mock_step_synthesizers": [_v2_16_offset_cyl_bore],
        },
        {
            "id": "V2_17_move_copy_p2p_and_copy_n",
            "tier": "V2_SOLID",
            "prompt": "Create a 40x30x6 mm bracket seed and duplicate it twice via Point-to-Point Move/Copy (+60 mm X).",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='SeedSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=40.0, h=30.0)\n"
                "b = ws.extrude(sk, depth=6.0, name='BracketSeed')\n"
                "ws.move_copy(target_body=b, from_point=(0, 0, 0), to_point=(60, 0, 0), copy=True, copy_count=2, name='CopyBrackets')\n"
            ),
        },
        {
            "id": "V2_18_move_copy_face_mate",
            "tier": "V2_SOLID",
            "prompt": "Mate body B2's -X face flush against body B1's +X face using Face-Mate ws.move_copy.",
            "setup_tubescript": (
                "with ws.sketch(support='XY', name='B1Sk') as s1:\n"
                "    s1.center_rect((20.0, 20.0), w=40.0, h=40.0)\n"
                "ws.extrude(s1, depth=20.0, merge=False, name='BlockOne')\n"
                "with ws.sketch(support='XY', name='B2Sk') as s2:\n"
                "    s2.center_rect((100.0, 20.0), w=40.0, h=40.0)\n"
                "ws.extrude(s2, depth=20.0, merge=False, name='BlockTwo')\n"
            ),
            "mock_step_synthesizers": [_v2_18_face_mate],
        },
        {
            "id": "V2_19_sweep_circular_and_loft_3_profiles",
            "tier": "V2_SOLID",
            "prompt": "Build a CircularProfile hollow pipe sweep (OD 20, wall 2) alongside a 3-profile Normal-to-Profile loft.",
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='SweepPathSk') as psk:\n"
                "    p1 = psk.point((0.0, 0.0), fixed=True)\n"
                "    p2 = psk.point((80.0, 0.0), fixed=True)\n"
                "    psk.line(p1, p2)\n"
                "ws.sweep(path_sketch=psk, circular_diameter=20.0, thin_wall=2.0, name='CircularPipeSweep')\n"
                "p_mid = ws.datum_plane(origin=(0, 0, 30), normal=(0, 0, 1), name='LoftMid')\n"
                "p_top = ws.datum_plane(origin=(0, 0, 60), normal=(0, 0, 1), name='LoftTop')\n"
                "with ws.sketch(support='XY', name='Loft1') as s1:\n"
                "    s1.center_rect((0.0, 80.0), w=50.0, h=50.0)\n"
                "with ws.sketch(support=p_mid, name='Loft2') as s2:\n"
                "    s2.center_rect((0.0, 80.0), w=40.0, h=32.0)\n"
                "with ws.sketch(support=p_top, name='Loft3') as s3:\n"
                "    s3.center_rect((0.0, 80.0), w=30.0, h=20.0)\n"
                "ws.loft([s1, s2, s3], start_constraint='NormalToProfile', end_constraint='NormalToProfile', name='ThreeSecLoft')\n"
            ),
        },
        {
            "id": "V2_20_extrude_up_to_body_and_self_measure",
            "tier": "V2_MCP",
            "prompt": "Measure clearance between base plate B1 and overhead RHS tube T1, then extrude a mounting leg UpToBody onto T1 and verify Cut-List & Shop Pack.",
            "setup_tubescript": (
                "ws.cut_weld_tube(start=(-150, 0, 40), end=(150, 0, 40), profile='RHS', width=60.0, height=40.0, wall=3.0, name='OverheadRhs')\n"
                "with ws.sketch(support='XY', name='BasePlateSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=80.0, h=60.0)\n"
                "ws.extrude(sk, depth=8.0, name='MountBase')\n"
            ),
            "mock_step_synthesizers": [_v2_20_up_to_body_tube],
            "verify_mcp_tools": True,
        },
    ]
    return attach_golden_refs_v2(tasks)
