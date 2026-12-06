"""Eval Suite v3: 10 Quantitative Sheet Metal & Press-Brake DFM Tasks (TubeScript v3, SM-S7).

Covers GB-SM-01..16 + Press-Brake DFM self-repair (GB-SM-NEG-02, GB-SM-NEG-03) +
MCP sheet tools (cad.sheet_dfm, cad.sheet_bend_table, cad.export_sheet_dxf, cad.export_shop_pack).
Zero overlap/edits to Eval v1 (40 tasks) or Eval v2 (20 tasks).
"""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List

_GOLDEN_V3_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "golden_references_v3_sheet_metal.json")


def attach_golden_refs_v3(tasks: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    if not os.path.exists(_GOLDEN_V3_PATH):
        return tasks
    with open(_GOLDEN_V3_PATH, "r", encoding="utf-8") as fp:
        refs = json.load(fp)
    for t in tasks:
        ref = refs.get(t["id"])
        if isinstance(ref, dict):
            t["expected_volume_mm3"] = float(ref["expected_volume_mm3"])
            t["expected_bbox_mm"] = dict(ref["expected_bbox_mm"])
    return tasks


def get_v3_sheet_metal_tasks() -> List[Dict[str, Any]]:
    tasks: List[Dict[str, Any]] = [
        {
            "id": "V3_SM_01_l_bracket_rule_k042",
            "tier": "SM",
            "prompt": (
                "Create an SS400-2.0-V16 (T=2.0 mm, R=2.0 mm, K=0.42) sheet metal L-bracket with a "
                "100x50 mm base flange and a 50 mm 90-deg edge flange along edge 0 (MaterialInside, OuterVirtualSharp)."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=100.0, height=50.0, rule='SS400-2.0-V16', name='LBracket100x50')\n"
                "ws.edge_flange(part=sm, edges=[0], length=50.0, angle=90.0, position='MaterialInside', datum='OuterVirtualSharp', name='Flange90')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 1, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_02_open_u_channel_sketch",
            "tier": "SM",
            "prompt": (
                "Create an SUS304-2.0-V16 open-contour U-channel base flange with 2D polyline "
                "[(0,30),(0,0),(80,0),(80,30)] extruded 120 mm mid-plane."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SUS304-2.0-V16')\n"
                "ws.base_flange(open_polyline=[(0.0, 30.0), (0.0, 0.0), (80.0, 0.0), (80.0, 30.0)], "
                "depth=120.0, mid_plane=True, rule='SUS304-2.0-V16', name='OpenUChannel')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 2, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_03_enclosure_tray_4edge_miter",
            "tier": "SM",
            "prompt": (
                "Build a 4-wall SS400-2.0-V16 sheet metal enclosure tray from a 120x80 mm base with "
                "30 mm 90-deg edge flanges on all 4 edges using auto-miter (0.5 mm corner gap)."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=120.0, height=80.0, rule='SS400-2.0-V16', name='EnclosureTray')\n"
                "ws.edge_flange(part=sm, edges=[0, 1, 2, 3], length=30.0, angle=90.0, "
                "auto_miter=True, miter_gap=0.5, position='MaterialInside', name='TrayWalls')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 4, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_04_miter_flange_and_open_hem",
            "tier": "SM",
            "prompt": (
                "Create a 120x70 mm SS400-2.0-V16 sheet metal panel with a 25 mm miter flange along edges [0, 1] "
                "and an Open safety hem (length=12 mm, gap=1.5 mm) on edge 2."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='HemmedPanel')\n"
                "ws.miter_flange(part=sm, edges=[0, 1], height=25.0, gap=0.5, name='PerimeterMiter')\n"
                "ws.hem(part=sm, edges=[2], hem_type='Open', length=12.0, gap=1.5, name='SafeEdgeHem')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 3, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_05_jog_fix_projected",
            "tier": "SM",
            "prompt": (
                "Create a 140x60 mm SS400-2.0-V16 mounting strip and add a 12 mm vertical Jog step "
                "at X=70 mm with fix_projected=True."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=140.0, height=60.0, rule='SS400-2.0-V16', name='JogStrip')\n"
                "ws.jog(part=sm, line_x=70.0, line_span=60.0, offset=12.0, angle=90.0, fix_projected=True, name='StepJog')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 2, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_06_sketched_bend_45deg_al5052",
            "tier": "SM",
            "prompt": (
                "Create a 120x60 mm AL5052-2.0-V16 aluminum bracket and fold a 45-degree sketched bend at X=60 mm."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('AL5052-2.0-V16')\n"
                "sm = ws.base_flange(width=120.0, height=60.0, rule='AL5052-2.0-V16', name='AngledTabAl')\n"
                "ws.sketched_bend(part=sm, line_x=60.0, line_span=60.0, angle=45.0, direction='Up', name='Bend45')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 1, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_07_closed_welded_break_relief_corner",
            "tier": "SM",
            "prompt": (
                "Build a 100x80 mm SS400-2.0-V16 corner box with 30 mm edge flanges on edges [0, 1], "
                "a Butt closed corner (0.5 mm gap), a 2 mm welded corner bead, a 5 mm fillet break-corner on base, "
                "and a 4.5 mm BendBulgeRelief."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=100.0, height=80.0, rule='SS400-2.0-V16', name='CornerBox')\n"
                "ws.edge_flange(part=sm, edges=[0, 1], length=30.0, angle=90.0, name='CornerWalls')\n"
                "ws.closed_corner(part=sm, flange_a=1, flange_b=2, mode='Butt', gap=0.5, name='ButtSeam')\n"
                "ws.welded_corner(part=sm, flange_a=1, flange_b=2, radius=2.0, stop_at_bend=True, name='TigWeldCorner')\n"
                "ws.break_corner(part=sm, flange=0, distance=5.0, is_fillet=True, name='SafeCornerFillet')\n"
                "ws.corner_relief(part=sm, flange_a=1, flange_b=2, kind='BendBulgeRelief', diameter=4.5, depth=4.5, name='BulgeRelief')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 2, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_08_normal_cut_notch_etch_dxf_shop_pack",
            "tier": "SM",
            "prompt": (
                "Build an SS400-2.0-V16 U-channel bracket (120x70 mm base, 30 mm flanges on edges [0, 2]), "
                "add a safe D=12 mm normal circular cut at (60, 35), triangular bend notches, laser etch 'SM-V3-08', "
                "override bend 1 radius=2.5/K=0.44, and verify 5-layer DXF + Shop Pack ZIP export."
            ),
            "canonical_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='LaserEtchBracket')\n"
                "ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, name='DualWalls')\n"
                "ws.normal_cut(part=sm, center=(60.0, 35.0), radius=6.0, kind='Circle', host_flange=0, name='CenterHole')\n"
                "ws.bend_notch(part=sm, bend_id=-1, notch_type='Triangular', width=3.0, depth=2.0, name='LaserBendNotch')\n"
                "ws.laser_etch(part=sm, text='SM-V3-08', origin=(25.0, 35.0), text_height=6.0, host_flange=0, name='PartIdEtch')\n"
                "ws.edit_bend(part=sm, bend_id=1, radius=2.5, k_factor=0.44, seq=1, name='OverrideBend1')\n"
            ),
            "verify_sheet_mcp": {"min_bends": 2, "check_dfm_clear": True, "verify_dxf_and_shop_pack": True},
        },
        {
            "id": "V3_SM_09_dfm_repair_short_flange_vdie",
            "tier": "SM",
            "prompt": (
                "Create a 100x60 mm SS400-2.0-V16 sheet metal L-bracket with a press-brake-safe edge flange "
                "on edge 0 (must satisfy V16 minimum flange >= 11.2 mm; self-repair if initially too short)."
            ),
            "faulty_initial_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=100.0, height=60.0, rule='SS400-2.0-V16', name='ShortFlangeRepair')\n"
                "ws.edge_flange(part=sm, edges=[0], length=8.0, angle=90.0, name='TooShortFlange')\n"
            ),
            "expect_self_repair": True,
            "verify_sheet_mcp": {"min_bends": 1, "check_dfm_clear": True},
        },
        {
            "id": "V3_SM_10_dfm_repair_hole_to_bend",
            "tier": "SM",
            "prompt": (
                "Create a 100x60 mm SS400-2.0-V16 L-bracket (30 mm flange on edge 0) with an 8 mm circular hole "
                "on the base flange kept safely >= 7.0 mm from the bend tangent line (self-repair WARN_HOLE_TO_BEND)."
            ),
            "faulty_initial_tubescript": (
                "ws.sheet_rule('SS400-2.0-V16')\n"
                "sm = ws.base_flange(width=100.0, height=60.0, rule='SS400-2.0-V16', name='HoleToBendRepair')\n"
                "ws.edge_flange(part=sm, edges=[0], length=30.0, angle=90.0, name='WallFlange')\n"
                "ws.normal_cut(part=sm, center=(50.0, 9.0), radius=4.0, kind='Circle', host_flange=0, name='NearBendHole')\n"
            ),
            "expect_self_repair": True,
            "verify_sheet_mcp": {"min_bends": 1, "check_dfm_clear": True},
        },
    ]
    return attach_golden_refs_v3(tasks)
