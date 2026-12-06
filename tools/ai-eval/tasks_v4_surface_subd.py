"""Eval Suite v4: 8 Surface / Sub-D Wave 1 Benchmark Tasks (UC1/UC2/UC3 + Keep-Out & Boss Self-Repair)."""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List

_GOLDEN_V4_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "golden_references_v4_surface.json")


def _load_golden_v4() -> Dict[str, Any]:
    if os.path.exists(_GOLDEN_V4_PATH):
        try:
            with open(_GOLDEN_V4_PATH, "r", encoding="utf-8") as fp:
                data = json.load(fp)
            if isinstance(data, dict):
                return data
        except Exception:
            pass
    return {}


def get_v4_surface_subd_tasks() -> List[Dict[str, Any]]:
    golden = _load_golden_v4()
    tasks: List[Dict[str, Any]] = [
        {
            "id": "SF_T01_UC1_300q_ShrinkWrap_Thicken_Solid",
            "tier": "SF",
            "title": "UC1 300-Quad Sub-D Fairing -> ShrinkWrap L0 -> Thicken 2.5 mm Solid",
            "prompt": (
                "Create a 300-quad (20x15) curved Sub-D motorcycle fairing patch 240x180 mm with 16 mm bulge, "
                "ShrinkWrap L0 to a 22 mm curved fairing dome target, and thicken inward by 2.5 mm (SoftBevel, Normal) into a watertight solid."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=180.0, nx=20, ny=15, bulge=16.0, name='Fairing300q')\n"
                "ws.shrink_wrap(feature=sf, level='L0', max_iterations=4, samples_per_face_axis=2, synthetic_preset='CurvedDome', size_x=240.0, size_y=180.0, bulge=22.0)\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_surface_mcp": {"check_thicken": True, "verify_step": True},
        },
        {
            "id": "SF_T02_UC1_AutoQuadWrap_Crease_Thicken",
            "tier": "SF",
            "title": "UC1 Smart ROI -> AutoQuadWrap -> Boundary Crease -> Thicken Solid",
            "prompt": (
                "Define a Smart ROI box, run InstantMeshes AutoQuadWrap on a curved fairing dome (80 quads), "
                "paint 80% boundary creases with auto-fade dart tips, and thicken 2.5 mm inward."
            ),
            "canonical_tubescript": (
                "ws.scan_smart_roi(mode='Box', min_pt=(-150.0, -120.0, -40.0), max_pt=(150.0, 120.0, 80.0), preserve_holes=True)\n"
                "sf = ws.auto_quad_wrap(target_faces=80, crease_angle=35.0, synthetic_preset='CurvedDome', size_x=160.0, size_y=120.0, bulge=18.0, grid_u=16, grid_v=14, keep_open_shell=True, name='WrappedFairing')\n"
                "ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0, auto_fade_darts=True)\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_surface_mcp": {"check_deviation": True, "check_thicken": True},
        },
        {
            "id": "SF_T03_UC2_Chassis_KeepOut_WheelArch_Fender",
            "tier": "SF",
            "title": "UC2 Chassis Tube Keep-Out + 4-Wheel Arch Envelopes + Thickened Fender",
            "prompt": (
                "Route an OD38x2.5 chassis rail tube at Z=480 mm, create a curved Sub-D fender above it at Z=560 mm, "
                "attach 15 mm Keep-Out guard and 4-wheel arch envelopes (680 mm tire OD, 35 deg front steer), and thicken 2.5 mm inward."
            ),
            "canonical_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 480.0), end=(200.0, 0.0, 480.0), od=38.0, wall=2.5, role='CrossBar', name='FrameRail')\n"
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=160.0, nx=6, ny=5, bulge=18.0, center=(0.0, 0.0, 560.0), name='ChassisFender')\n"
                "ws.keepout_guard(feature=sf, sources=[t1], min_clearance=15.0)\n"
                "ws.wheel_arch_envelopes(feature=sf, tire_od=680.0, tire_width=245.0, bump=90.0, rebound=70.0, front_steer=35.0, wheelbase=2600.0, track_front=1580.0, track_rear=1600.0, hub_z=340.0)\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_surface_mcp": {"check_keepout_clear": True, "check_thicken": True},
        },
        {
            "id": "SF_T04_UC2_SelfRepair_KeepOut_Violation",
            "tier": "SF",
            "title": "UC2 Self-Repair: Keep-Out Collision -> Auto Push-Out >= 15 mm",
            "prompt": (
                "Build a Sub-D fairing over an OD38 chassis rail tube with >= 15 mm effective clearance after 2.5 mm inward wall thickness; "
                "self-repair any ERR_KEEPOUT_COLLISION / WARN_KEEPOUT_CLEARANCE using ws.auto_push_out."
            ),
            "expect_self_repair": True,
            "faulty_initial_tubescript": (
                "t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=38.0, wall=2.5, role='CrossBar', name='ChassisTube')\n"
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=200.0, size_y=140.0, nx=6, ny=5, bulge=12.0, center=(0.0, 0.0, 18.0), name='LowFairing')\n"
                "ws.keepout_guard(feature=sf, sources=[t1], min_clearance=15.0)\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_surface_mcp": {"check_keepout_clear": True},
        },
        {
            "id": "SF_T05_UC3_Fairing_Boss_OuterSkinUntouched",
            "tier": "SF",
            "title": "UC3 Cylindrical Fairing (R=120, t=2.5) + Up-to-Body Mounting Boss (OuterSkinUntouched)",
            "prompt": (
                "Build a cylindrical fairing patch (R=120 mm, 120x120 mm, 6x6 quads), thicken inward by 2.5 mm, "
                "and fuse an inner Ø12 mm UpToBody mounting boss from Z=95 mm with embed=+0.40 mm and 1.5 deg draft leaving the Class-A outer skin untouched."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CylindricalFairing', radius=120.0, size_x=120.0, size_y=120.0, nx=6, ny=6, name='FairingR120')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
                "pl = ws.datum_plane(name='BossPlane', origin=(0.0, 0.0, 95.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl, name='BossSk') as sk:\n"
                "    sk.circle((0.0, 0.0), dia=12.0)\n"
                "ws.fairing_boss(target=sf, sketch=sk, embed=0.40, draft=1.5, enforce_outer_skin=True, name='MountingBoss')\n"
            ),
            "verify_surface_mcp": {"verify_step": True},
        },
        {
            "id": "SF_T06_UC3_SelfRepair_Boss_Breached_OuterSkin",
            "tier": "SF",
            "title": "UC3 Self-Repair: ERR_BOSS_BREACHED_OUTER_SKIN (t=0.5, embed=0.40 -> 0.15 mm)",
            "prompt": (
                "Fuse an inner Ø12 mm mounting boss onto a thin 0.50 mm cylindrical fairing without breaching the Class-A outer skin; "
                "self-repair ERR_BOSS_BREACHED_OUTER_SKIN by reducing boss embed depth to 0.15 mm."
            ),
            "expect_self_repair": True,
            "faulty_initial_tubescript": (
                "sf = ws.subd_primitive(kind='CylindricalFairing', radius=120.0, size_x=120.0, size_y=120.0, nx=6, ny=6, name='ThinFairing')\n"
                "ws.subd_thicken(feature=sf, thickness=0.50, inward=True, rim='SoftBevel', preset='Normal')\n"
                "pl = ws.datum_plane(name='BossPlane', origin=(0.0, 0.0, 95.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl, name='BossSk') as sk:\n"
                "    sk.circle((0.0, 0.0), dia=12.0)\n"
                "ws.fairing_boss(target=sf, sketch=sk, embed=0.40, draft=1.5, enforce_outer_skin=True, name='ThinBoss')\n"
            ),
            "verify_surface_mcp": {"verify_step": True},
        },
        {
            "id": "SF_T07_UC2_Overbuild_Trim_And_SplitPanels",
            "tier": "SF",
            "title": "UC2 Overbuild & Trim + Multi-Panel Split (4.0 mm Round Gap)",
            "prompt": (
                "Build a thickened 220x160 mm curved Sub-D master fairing, trim it to a 170x120 mm rectangle via OverbuildTrim, "
                "and split it along X=0 into 2 independent body panels with a 4.0 mm Round panel gap."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=220.0, size_y=160.0, nx=6, ny=6, bulge=16.0, name='MasterFairing')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
                "tr = ws.overbuild_trim(target=sf, rect_min=(-85.0, -60.0, 0.0), rect_max=(85.0, 60.0, 0.0), plane='XY', name='TrimmedFairing')\n"
                "ws.split_panels(target=tr, line_start=(0.0, -90.0, 0.0), line_end=(0.0, 90.0, 0.0), plane='XY', panel_gap=4.0, corner_style='Round', name='SplitPanels')\n"
            ),
            "verify_surface_mcp": {"verify_step": True},
        },
        {
            "id": "SF_T08_UC1_LiveSymmetry_FlattenPad_OffsetWrap",
            "tier": "SF",
            "title": "UC1 Live Symmetry YZ + Flatten Mounting Pad + Thicken Solid + STEP",
            "prompt": (
                "Create a right-half curved cowl (X in [0, 120]), mirror-weld across YZ with Live Symmetry (G1 locked), "
                "flatten a central 35 mm mounting pad (SubDFlatPad), and thicken 2.5 mm inward for STEP export."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=120.0, size_y=140.0, nx=4, ny=4, bulge=14.0, center=(60.0, 0.0, 0.0), name='HalfCowl')\n"
                "ws.live_symmetry(feature=sf, plane='YZ', origin=(0.0, 0.0, 0.0), mode='MirrorDuplicate', weld_tol=1.0, lock_g1=True)\n"
                "ws.flatten_pad(feature=sf, center=(0.0, 0.0, 14.0), radius=35.0, mode='BestFit', tag_flat_pad=True)\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_surface_mcp": {"check_thicken": True, "verify_step": True},
        },
    ]

    for t in tasks:
        g = golden.get(t["id"])
        if isinstance(g, dict):
            if "expected_volume_mm3" in g:
                t["expected_volume_mm3"] = g["expected_volume_mm3"]
            if "expected_bbox_mm" in g:
                t["expected_bbox_mm"] = g["expected_bbox_mm"]
    return tasks
