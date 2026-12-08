"""Eval Suite v5: 6 Surface / Sub-D Wave 2 Benchmark Tasks (SF-02/10/22/24/28/31 + Wave 2 MCP Tools)."""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List

_GOLDEN_V5_PATH = os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "golden_references_v5_surface_wave2.json"
)


def _load_golden_v5() -> Dict[str, Any]:
    if os.path.exists(_GOLDEN_V5_PATH):
        try:
            with open(_GOLDEN_V5_PATH, "r", encoding="utf-8") as fp:
                data = json.load(fp)
            if isinstance(data, dict):
                return data
        except Exception:
            pass
    return {}


def get_v5_surface_wave2_tasks() -> List[Dict[str, Any]]:
    golden = _load_golden_v5()
    tasks: List[Dict[str, Any]] = [
        {
            "id": "W2_01_SF02_Torus_Cone_DrawOnPlane_Primitives",
            "tier": "SF",
            "group": "SF-02",
            "title": "SF-02 Sub-D Torus + Pure-Quad Cone Frustum + Draw-on-Plane Thickened Patch",
            "prompt": (
                "Create a Wave 2 Sub-D Torus (R=40 mm, r=12 mm, 16x10) at (-80, 0, 0), a capped pure-quad Cone frustum "
                "(bottom R=28 mm, top R=10 mm, H=55 mm) at (20, 0, 0), and a 4x4 Draw-on-Plane quad patch at (110, 0, 0) "
                "thickened 2.5 mm inward into a watertight solid."
            ),
            "canonical_tubescript": (
                "tor = ws.subd_torus(major_radius=40.0, minor_radius=12.0, major_segs=16, minor_segs=10, center=(-80.0, 0.0, 0.0), name='Wave2Torus')\n"
                "con = ws.subd_cone(bottom_radius=28.0, top_radius=10.0, height=55.0, radial_segs=12, height_segs=4, capped=True, pure_quad_cap=True, base_center=(20.0, 0.0, 0.0), name='Wave2Frustum')\n"
                "plp = ws.subd_draw_on_plane(polygon_2d=[(-30.0, -25.0), (30.0, -25.0), (35.0, 25.0), (-35.0, 25.0)], plane_origin=(110.0, 0.0, 0.0), nx=4, ny=4, mode='PolygonGridFill', keep_open_shell=False, name='Wave2PlanarPatch')\n"
                "ws.subd_thicken(feature=plp, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_wave2_mcp": {"verify_step": True},
        },
        {
            "id": "W2_02_SF10_Geometric_Alignment_Collinear_EqualLength",
            "tier": "SF",
            "group": "SF-10",
            "title": "SF-10 Sub-D Geometric Alignment (Collinear + EqualLength 40 mm + Thicken Solid)",
            "prompt": (
                "Create a 4x4 curved Sub-D patch (160x120 mm, bulge 14 mm), align bottom-edge vertices [0..4] collinearly "
                "with uniform spacing, enforce equal 40 mm edge spans along (0,1)..(3,4) pinned at v0, and thicken 2.5 mm inward."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=14.0, name='AlignedFairing')\n"
                "ws.subd_align_geom(feature=sf, mode='Collinear', vertices=[0, 1, 2, 3, 4], use_endpoints_line=True, uniform_spacing=True, name='AlignBottomEdge')\n"
                "ws.subd_align_geom(feature=sf, mode='EqualLength', edges=[(0, 1), (1, 2), (2, 3), (3, 4)], equal_length_mode='TargetMm', explicit_length=40.0, pin_vertices=[0], name='EqualSpans')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_wave2_mcp": {"check_thicken": True, "verify_step": True},
        },
        {
            "id": "W2_03_SF22_Deformers_Bend_Taper_Quadize",
            "tier": "SF",
            "group": "SF-22",
            "title": "SF-22 Sub-D Cage Deformers (35 deg Bend + Z Taper) + Quadize Guard",
            "prompt": (
                "Create a Sub-D Torus (R=45 mm, r=12 mm, 16x10), deform it with a 35 deg Bend along X toward +Z, "
                "apply a Z-axis Taper (1.0 -> 0.88), and run Quadize verification."
            ),
            "canonical_tubescript": (
                "tor = ws.subd_torus(major_radius=45.0, minor_radius=12.0, major_segs=16, minor_segs=10, center=(0.0, 0.0, 0.0), name='DeformedTorus')\n"
                "ws.subd_deform(feature=tor, mode='Bend', origin=(0.0, 0.0, 0.0), axis=(1.0, 0.0, 0.0), bend_dir=(0.0, 0.0, 1.0), angle=35.0, name='BendTorus')\n"
                "ws.subd_deform(feature=tor, mode='Taper', origin=(0.0, 0.0, -12.0), axis=(0.0, 0.0, 1.0), start_scale=1.0, end_scale=0.88, name='TaperTorus')\n"
                "ws.subd_quadize(feature=tor, allow_break_hard_creases=False, max_dihedral_angle=45.0, name='QuadizeCheck')\n"
            ),
            "verify_wave2_mcp": {"verify_step": True},
        },
        {
            "id": "W2_04_SF24_MultiRes_LOD_L1_L2_Darboux_Detail",
            "tier": "SF",
            "group": "SF-24",
            "title": "SF-24 Multi-Res Local-Frame Darboux LOD (L1 Sparse Deltas -> L2 Reconstruction + Thicken)",
            "prompt": (
                "Create a 4x3 curved Sub-D fairing patch (180x140 mm, bulge 16 mm), encode 3 local-frame Darboux normal "
                "deltas at LOD L1, activate LOD L2 (192 quads <= 2000 Web Lite budget), and thicken 2.5 mm inward."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=180.0, size_y=140.0, nx=4, ny=3, bulge=16.0, name='MultiResFairing')\n"
                "ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.2), (1, 0.0, 0.0, 1.5), (2, 0.0, 0.0, 1.2)], name='EncodeL1Details')\n"
                "ws.subd_multires_lod(feature=sf, action='SetLevel', level=2, name='ActivateL2')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_wave2_mcp": {"check_lod": {"minActiveLevel": 2, "minDeltas": 3}, "check_thicken": True, "verify_step": True},
        },
        {
            "id": "W2_05_SF28_G2_Match_And_3DCurve_To_Sweep",
            "tier": "SF",
            "group": "SF-28",
            "title": "SF-28 Sub-D G2 Curvature Match to CAD Slab + Native SubD3DCurve -> Sweep Ø8 mm Trim Bead",
            "prompt": (
                "Extrude a 100x80x10 mm CAD reference slab on XY, create an adjacent 4x4 curved Sub-D patch on X in [50, 150] "
                "at Z=10 mm, run G2 curvature match along border vertices [0, 5, 10, 15, 20], extract a C2 SubD3DCurve along "
                "the center ridge (10..14), sweep an 8 mm circular trim bead along the curve, and thicken the fairing 2.5 mm."
            ),
            "canonical_tubescript": (
                "with ws.sketch(support='XY', name='SlabSk') as sk:\n"
                "    sk.center_rect((0.0, 0.0), w=100.0, h=80.0)\n"
                "slab = ws.extrude(sk, depth=10.0, name='RefCadSlab')\n"
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=100.0, size_y=80.0, nx=4, ny=4, bulge=8.0, center=(100.0, 0.0, 10.0), name='G2Fairing')\n"
                "ws.subd_g2_match(feature=sf, target_feature=slab, border_vertices=[0, 5, 10, 15, 20], g0_tol=0.05, g1_tol=0.5, g2_rel_tol=0.05, name='MatchG2ToSlab')\n"
                "crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='TrimBeadCurve')\n"
                "ws.sweep(path_sketch=crv, circular_diameter=8.0, name='TrimBeadSweep')\n"
                "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
            ),
            "verify_wave2_mcp": {"check_curve3d": {"minCurves": 1, "maxDeviationMm": 0.01}, "verify_step": True},
        },
        {
            "id": "W2_06_SF31_DimensionDriven_And_PowerShell_VariableT",
            "tier": "SF",
            "group": "SF-31",
            "title": "SF-31 Dimension-Driven Sub-D Constraints + Power Shell 5.0 Variable-t (3.5/1.8 mm) + Open Face Piercing",
            "prompt": (
                "Create a 4x4 curved Sub-D fairing patch (160x120 mm, bulge 16 mm), solve parametric edge-length (42 mm) and "
                "span (168 mm) constraints pinned at v0, then apply Power Shell 5.0 with variable regions (Region 1 = 3.5 mm, "
                "Region 2 = 1.8 mm), pierce open window face [6], and enable local pinch relief."
            ),
            "canonical_tubescript": (
                "sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0, name='PowerShellFairing')\n"
                "ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}, {'id': 2, 'kind': 'VertexDistanceMm', 'vA': 0, 'vB': 4, 'targetValue': 168.0}], name='ParametricDims')\n"
                "ws.subd_power_shell(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', face_regions=[(0, 1), (1, 1), (4, 1), (5, 1), (10, 2), (11, 2), (14, 2), (15, 2)], region_thickness=[(1, 3.5), (2, 1.8)], open_faces=[6], max_transition_slope=0.50, enable_pinch_relief=True, name='VarThickShell')\n"
            ),
            "verify_wave2_mcp": {
                "check_dimension": {"maxDistResidualMm": 0.01},
                "check_power_shell": {"minPierced": 1, "maxOuterSkinDriftMm": 0.02},
                "verify_step": True,
            },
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
