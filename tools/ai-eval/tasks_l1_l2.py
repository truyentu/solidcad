"""Tier L1 (10 Flat Laser 2D Sketch Tasks) & Tier L2 (10 Scan-Referenced 3D Bracket Tasks)."""

from __future__ import annotations

from typing import Any, Dict, List

from tasks_l3_l4 import attach_golden_refs


def get_l1_tasks() -> List[Dict[str, Any]]:
    return attach_golden_refs([
        {
            "id": "L1_01_sym_flange_4bolt",
            "tier": "L1",
            "title": "Symmetric 120x80x6mm 4-Bolt Flange Plate",
            "prompt": "Create a 120x80 mm flat laser flange plate (6 mm thick, R8 filleted corners) with 4x Ø10.5 mm M10 clearance holes.",
            "verify_options": {"expectFlatPlate": True},
            "require_hidden_lines": True,
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w='120 mm', h='80 mm', fillet_r=8.0)\n"
                "    for sx in (-1, 1):\n"
                "        for sy in (-1, 1):\n"
                "            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)\n"
                "ws.extrude(sk, depth='6 mm', name='Flange4Bolt')\n"
            ),
        },
        {
            "id": "L1_02_slotted_motor_plate",
            "tier": "L1",
            "title": "140x90x8mm Slotted Motor Adjuster Plate",
            "prompt": "Create a 140x90x8 mm flat laser motor mount plate with a central Ø36 mm bore and two 30x10.5 mm stadium slots.",
            "verify_options": {"expectFlatPlate": True},
            "require_hidden_lines": True,
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=140.0, h=90.0, fillet_r=6.0)\n"
                "    sk.circle((0.0, 0.0), dia=36.0)\n"
                "    sk.slot((-46.0, -24.0), (-26.0, -24.0), width=10.5)\n"
                "    sk.slot((26.0, 24.0), (46.0, 24.0), width=10.5)\n"
                "ws.extrude(sk, depth=8.0, name='SlottedMotorPlate')\n"
            ),
        },
        {
            "id": "L1_03_hex_sensor_boss_plate",
            "tier": "L1",
            "title": "AF60 Hexagonal Sensor Plate with Bolt Circle",
            "prompt": "Create a 5 mm thick hexagonal plate (60 mm across-flats) with an Ø18 mm center hole and 3x Ø6.5 mm mounting holes.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.polygon((0.0, 0.0), sides=6, across_flats=60.0)\n"
                "    sk.circle((0.0, 0.0), dia=18.0)\n"
                "    for i in range(3):\n"
                "        ang = radians(120.0 * i)\n"
                "        sk.circle((20.0 * cos(ang), 20.0 * sin(ang)), dia=6.5)\n"
                "ws.extrude(sk, depth=5.0, name='HexSensorPlate')\n"
            ),
        },
        {
            "id": "L1_04_weld_relief_mousehole_tab",
            "tier": "L1",
            "title": "100x75x6mm Corner Tab with R6 Weld-Relief Mouse Hole",
            "prompt": "Create a 100x75x6 mm flat weld tab with an R6 mm corner weld-relief mouse hole and 2x M8 clearance holes.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((50.0, 37.5), w=100.0, h=75.0, mouse_hole_r=8.0)\n"
                "    sk.circle((70.0, 25.0), dia=8.5)\n"
                "    sk.circle((70.0, 52.0), dia=8.5)\n"
                "ws.extrude(sk, depth=6.0, name='MouseHoleTab')\n"
            ),
        },
        {
            "id": "L1_05_clevis_lug_profile",
            "tier": "L1",
            "title": "10mm Flat Suspension Clevis Lug",
            "prompt": "Create a 10 mm thick suspension clevis lug plate with rounded top ear and Ø16.5 mm pin bore.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XZ') as sk:\n"
                "    p0 = sk.point((-35.0, 0.0), fixed=True)\n"
                "    p1 = sk.point((35.0, 0.0), fixed=True)\n"
                "    p2 = sk.point((35.0, 45.0), fixed=True)\n"
                "    p3 = sk.point((-35.0, 45.0), fixed=True)\n"
                "    sk.line(p0, p1)\n"
                "    sk.line(p1, p2)\n"
                "    sk.arc((0.0, 45.0), p2, p3)\n"
                "    sk.line(p3, p0)\n"
                "    sk.circle((0.0, 45.0), dia=16.5)\n"
                "ws.extrude(sk, depth=10.0, mode='Symmetric', name='ClevisLug')\n"
            ),
        },
        {
            "id": "L1_06_tri_bolted_collector_flange",
            "tier": "L1",
            "title": "PCD-90 Exhaust Tube Collector Flange (8mm)",
            "prompt": "Create an 8 mm thick circular collector flange (OD 124 mm, ID 48.5 mm) with 3x Ø10.5 mm bolt holes on PCD 90 mm.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.circle((0.0, 0.0), dia=124.0)\n"
                "    sk.circle((0.0, 0.0), dia=48.5)\n"
                "    for i in range(3):\n"
                "        a = radians(30.0 + 120.0 * i)\n"
                "        sk.circle((45.0 * cos(a), 45.0 * sin(a)), dia=10.5)\n"
                "ws.extrude(sk, depth=8.0, name='CollectorFlange')\n"
            ),
        },
        {
            "id": "L1_07_frame_tie_strap_slots",
            "tier": "L1",
            "title": "180x45x5mm Chassis Tie-Strap with 3 Adjustment Slots",
            "prompt": "Create a 180x45x5 mm laser-cut tie strap with R10 rounded corners and 3 stadium slots (18x8.5 mm).",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=180.0, h=45.0, fillet_r=10.0)\n"
                "    for cx in (-55.0, 0.0, 55.0):\n"
                "        sk.slot((cx - 9.0, 0.0), (cx + 9.0, 0.0), width=8.5)\n"
                "ws.extrude(sk, depth=5.0, name='TieStrap')\n"
            ),
        },
        {
            "id": "L1_08_l_shaped_flat_shim",
            "tier": "L1",
            "title": "110x90x4mm L-Shaped Flat Laser Shim",
            "prompt": "Create a 4 mm thick L-shaped laser shim (110x90 mm outer legs, 28 mm leg width) with 3x Ø8.5 mm holes.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.closed_polyline([(0,0), (110,0), (110,28), (28,28), (28,90), (0,90)])\n"
                "    sk.circle((14.0, 14.0), dia=8.5)\n"
                "    sk.circle((88.0, 14.0), dia=8.5)\n"
                "    sk.circle((14.0, 72.0), dia=8.5)\n"
                "ws.extrude(sk, depth=4.0, name='LShimPlate')\n"
            ),
        },
        {
            "id": "L1_09_lightened_bulkhead_plate",
            "tier": "L1",
            "title": "160x100x4mm Lightened Bulkhead Plate",
            "prompt": "Create a 160x100x4 mm bulkhead plate with 3 lightening bores (Ø32, Ø26, Ø32 mm) and 4x Ø6.5 mm corner holes.",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=160.0, h=100.0, fillet_r=8.0)\n"
                "    sk.circle((-46.0, 0.0), dia=32.0)\n"
                "    sk.circle((0.0, 0.0), dia=26.0)\n"
                "    sk.circle((46.0, 0.0), dia=32.0)\n"
                "    for sx in (-1, 1):\n"
                "        for sy in (-1, 1):\n"
                "            sk.circle((sx * 68.0, sy * 38.0), dia=6.5)\n"
                "ws.extrude(sk, depth=4.0, name='LightenedBulkhead')\n"
            ),
        },
        {
            "id": "L1_10_symmetric_shock_tab",
            "tier": "L1",
            "title": "90x80x6mm Tapered Shock Mount Laser Tab",
            "prompt": "Create a 6 mm thick tapered shock tab (90 mm base, 44 mm top flat at Y=80, Ø12.5 mm bolt bore at Y=58).",
            "verify_options": {"expectFlatPlate": True},
            "canonical_tubescript": (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.closed_polyline([(-45.0, 0.0), (45.0, 0.0), (22.0, 80.0), (-22.0, 80.0)])\n"
                "    sk.circle((0.0, 56.0), dia=12.5)\n"
                "ws.extrude(sk, depth=6.0, name='ShockTab')\n"
            ),
        },
    ])


def get_l2_tasks(scan_stl_path: str) -> List[Dict[str, Any]]:
    return attach_golden_refs([
        {
            "id": "L2_01_flange_plane_fit_uptostl",
            "tier": "L2",
            "title": "Point2CAD Fit Plane + Extrude UpToStl (+1.5mm Weld Gap)",
            "prompt": "Fit scan flange plane around (35, 10, 15) and extrude a 60x50 mm mounting block UpToStl with 1.5 mm weld gap.",
            "stl_file_path": scan_stl_path,
            "analytic_queries": {
                "flange": {"query": "fit_plane", "seedPointWorld": [35.0, 10.0, 15.0], "radiusMm": 25.0}
            },
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 0.5},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='ScanTopDeck', origin=(35.0, 10.0, 42.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=60.0, h=50.0, fillet_r=5.0)\n"
                "ws.extrude(sk, mode='UpToStl', weld_gap=1.5, flip=True, name='ScanFlangeBoss')\n"
            ),
        },
        {
            "id": "L2_02_stud_m10_clearance_boss",
            "tier": "L2",
            "title": "Extract M10 Stud + Clearance Collar Boss",
            "prompt": "Extract the M10 stud at (-30, 20) from scan and build a Ø32 mm clearance collar above z=17 mm with M10 Simple hole.",
            "stl_file_path": scan_stl_path,
            "analytic_queries": {
                "stud": {"query": "extract_stud", "seedPointWorld": [-30.0, 20.0, 26.0], "radiusMm": 14.0}
            },
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 0.5},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='StudCollarBase', origin=(-30.0, 20.0, 40.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.circle((0.0, 0.0), dia=34.0)\n"
                "b = ws.extrude(sk, depth=14.0, name='StudCapBoss')\n"
                "ws.hole_wizard(target_body=b, bolt_size='M10', hole_type='Simple', points=[(-30.0, 20.0, 54.0)], axis=(0,0,-1), through_all=True)\n"
            ),
        },
        {
            "id": "L2_03_split_two_piece_tube_clamp",
            "tier": "L2",
            "title": "Scan Cylinder Fit + 2-Piece Split Tube Clamp (2mm Gap)",
            "prompt": "Fit scan chassis tube at (0, -45, 55) (R=24.15 mm) and build a 2-piece split clamp block (Ø53 mm clearance bore, 2.0 mm split gap).",
            "stl_file_path": scan_stl_path,
            "analytic_queries": {
                "tube_cyl": {"query": "fit_cylinder", "seedPointWorld": [0.0, -45.0, 79.15], "radiusMm": 30.0}
            },
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 0.5},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='ClampSide', origin=(-20.0, -45.0, 55.0), normal=(1.0, 0.0, 0.0), x_axis=(0.0, 1.0, 0.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=82.0, h=68.0, fillet_r=6.0)\n"
                "    sk.circle((0.0, 0.0), dia=53.0)\n"
                "blk = ws.extrude(sk, depth=40.0, name='ClampBlock')\n"
                "ws.split_body(target_body=blk, plane={'origin': (0.0, -45.0, 55.0), 'normal': (0.0, 0.0, 1.0)}, clamp_gap=2.0)\n"
            ),
        },
        {
            "id": "L2_04_scan_pad_and_m8_hole_din3124",
            "tier": "L2",
            "title": "Scan-Referenced Pad UpToStl + DIN 3124 M8 Hole",
            "prompt": "Extrude a 54x48 mm mounting pad UpToStl (+1.2 mm weld gap) at (42, 42) and drill a centered M8 Simple hole.",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 0.5},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='PadTop', origin=(42.0, 42.0, 36.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=54.0, h=48.0, fillet_r=5.0)\n"
                "pad = ws.extrude(sk, mode='UpToStl', weld_gap=1.2, flip=True, name='ScanPad')\n"
                "ws.hole_wizard(target_body=pad, bolt_size='M8', hole_type='Simple', points=[(42.0, 42.0, 36.0)], axis=(0,0,-1), through_all=True)\n"
            ),
        },
        {
            "id": "L2_05_scan_crop_and_raycast_boss",
            "tier": "L2",
            "title": "Crop Scan ROI + Raycast Verified Standoff Boss",
            "prompt": "Crop scan ROI to [0..85, 0..85, 0..45], raycast z=15 deck, and build a 50x50 mm standoff block clearing scan by >= 2 mm.",
            "stl_file_path": scan_stl_path,
            "analytic_queries": {
                "deck_hit": {"query": "raycast", "seedPointWorld": [45.0, 45.0, 60.0], "directionWorld": [0.0, 0.0, -1.0]}
            },
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.5},
            "canonical_tubescript": (
                "ws.crop_scan(min_pt=(0.0, 0.0, 0.0), max_pt=(85.0, 85.0, 45.0))\n"
                "pl = ws.datum_plane(name='StandoffBase', origin=(45.0, 45.0, 17.5), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=50.0, h=50.0, fillet_r=6.0)\n"
                "ws.extrude(sk, depth=22.0, name='ClearedStandoff')\n"
            ),
        },
        {
            "id": "L2_06_counterbore_m10_wrench_clear",
            "tier": "L2",
            "title": "Scan L-Mount with DIN 3124 Wrench-Cleared M10 Counterbore",
            "prompt": "Create a scan-cleared mounting block at (40, 35, 18) with an M10 Counterbore hole having full DIN 3124 socket clearance.",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.0},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='CbBase', origin=(40.0, 35.0, 18.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=64.0, h=56.0, fillet_r=6.0)\n"
                "b = ws.extrude(sk, depth=24.0, name='CounterboreBlock')\n"
                "ws.hole_wizard(target_body=b, bolt_size='M10', hole_type='Counterbore', points=[(40.0, 35.0, 42.0)], axis=(0,0,-1), through_all=True)\n"
            ),
        },
        {
            "id": "L2_07_live_section_matched_saddle",
            "tier": "L2",
            "title": "Live Section Scan Query + Cleared Arch Saddle",
            "prompt": "Slice live section at X=0 across chassis tube and build an upper saddle mount above the R=24.15 mm scan cylinder.",
            "stl_file_path": scan_stl_path,
            "analytic_queries": {
                "sec": {"query": "live_section", "seedPointWorld": [0.0, -45.0, 55.0], "directionWorld": [1.0, 0.0, 0.0]}
            },
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.0},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='SaddleTop', origin=(0.0, -45.0, 82.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=50.0, h=54.0, fillet_r=6.0)\n"
                "    sk.circle((0.0, 0.0), dia=12.5)\n"
                "ws.extrude(sk, depth=14.0, name='UpperTubeSaddle')\n"
            ),
        },
        {
            "id": "L2_08_slotted_scan_bridge_uptostl",
            "tier": "L2",
            "title": "Slotted Scan Bridge Plate Extruded UpToStl",
            "prompt": "Build an 80x44 mm slotted bridge boss at (35, 48, 38) extruded UpToStl (+2.0 mm weld gap).",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.0},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='BridgeTop', origin=(35.0, 48.0, 38.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=80.0, h=44.0, fillet_r=6.0)\n"
                "    sk.slot((-18.0, 0.0), (18.0, 0.0), width=10.5)\n"
                "ws.extrude(sk, mode='UpToStl', weld_gap=2.0, flip=True, name='SlottedScanBridge')\n"
            ),
        },
        {
            "id": "L2_09_tapped_standoff_uptostl",
            "tier": "L2",
            "title": "Cylindrical Standoff UpToStl + M12 Tapped Hole",
            "prompt": "Extrude a Ø44 mm cylindrical standoff from z=46 mm down UpToStl (+2.0 mm weld gap) at (50, 15) with a 20 mm deep M12 Tapped hole.",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.0},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='BossCap', origin=(50.0, 15.0, 46.0), normal=(0.0, 0.0, 1.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.circle((0.0, 0.0), dia=44.0)\n"
                "b = ws.extrude(sk, mode='UpToStl', weld_gap=2.0, flip=True, name='CylStandoff')\n"
                "ws.hole_wizard(target_body=b, bolt_size='M12', hole_type='Tapped', points=[(50.0, 15.0, 46.0)], axis=(0,0,-1), depth=18.0, through_all=False)\n"
            ),
        },
        {
            "id": "L2_10_split_pillow_block_mount",
            "tier": "L2",
            "title": "Scan-Cleared Split Pillow Block Housing",
            "prompt": "Build a split pillow block around scan tube (0, -45, 55) with Ø54 mm clearance bore and 1.5 mm split gap.",
            "stl_file_path": scan_stl_path,
            "verify_options": {"checkStlClearance": True, "minRequiredStlClearanceMm": 1.0},
            "canonical_tubescript": (
                "pl = ws.datum_plane(name='PillowPlane', origin=(15.0, -45.0, 55.0), normal=(1.0, 0.0, 0.0), x_axis=(0.0, 1.0, 0.0))\n"
                "with ws.sketch(support=pl) as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=88.0, h=68.0, fillet_r=6.0)\n"
                "    sk.circle((0.0, 0.0), dia=54.0)\n"
                "pb = ws.extrude(sk, depth=32.0, name='PillowBlock')\n"
                "ws.split_body(target_body=pb, plane={'origin': (0.0, -45.0, 55.0), 'normal': (0.0, 0.0, 1.0)}, clamp_gap=1.5)\n"
            ),
        },
    ])
