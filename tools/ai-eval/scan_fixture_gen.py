"""Deterministic synthetic multi-primitive binary STL generator for AI-CAD Eval Suite (L2 & L4)."""

from __future__ import annotations

import math
import os
import struct
from typing import List, Tuple

Vec3 = Tuple[float, float, float]


def _cross_norm(a: Vec3, b: Vec3, c: Vec3) -> Vec3:
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    nx = uy * vz - uz * vy
    ny = uz * vx - ux * vz
    nz = ux * vy - uy * vx
    ln = math.sqrt(nx * nx + ny * ny + nz * nz)
    if ln <= 1e-12:
        return (0.0, 0.0, 1.0)
    return (nx / ln, ny / ln, nz / ln)


def _push_quad(tris: List[Tuple[Vec3, Vec3, Vec3]], p0: Vec3, p1: Vec3, p2: Vec3, p3: Vec3) -> None:
    tris.append((p0, p1, p2))
    tris.append((p0, p2, p3))


def ensure_eval_scan_fixture(stl_path: str) -> str:
    """Writes deterministic binary STL with flange z=15, M10 stud (-30,20), and R=24.15 tube (y=-45,z=55)."""
    header_magic = b"TubeCAD AI-Eval Synthetic Scan Fixture v2"
    if os.path.exists(stl_path) and os.path.getsize(stl_path) > 10000:
        with open(stl_path, "rb") as chk:
            if chk.read(len(header_magic)) == header_magic:
                return stl_path
    os.makedirs(os.path.dirname(os.path.abspath(stl_path)), exist_ok=True)

    tris: List[Tuple[Vec3, Vec3, Vec3]] = []
    stud_cx, stud_cy, stud_r = -30.0, 20.0, 5.0
    grid_n = 32
    for ix in range(grid_n):
        x0 = -90.0 + 180.0 * (ix / grid_n)
        x1 = -90.0 + 180.0 * ((ix + 1) / grid_n)
        for iy in range(grid_n):
            y0 = -90.0 + 180.0 * (iy / grid_n)
            y1 = -90.0 + 180.0 * ((iy + 1) / grid_n)
            mx, my = 0.5 * (x0 + x1), 0.5 * (y0 + y1)
            if math.hypot(mx - stud_cx, my - stud_cy) < stud_r + 0.6:
                continue
            _push_quad(tris, (x0, y0, 15.0), (x1, y0, 15.0), (x1, y1, 15.0), (x0, y1, 15.0))

    # M10 stud cylinder at (-30, 20), R=5.0, z in [15, 38]
    n_theta, n_z = 36, 10
    for iz in range(n_z):
        z0 = 15.0 + 23.0 * (iz / n_z)
        z1 = 15.0 + 23.0 * ((iz + 1) / n_z)
        for it in range(n_theta):
            a0 = 2.0 * math.pi * (it / n_theta)
            a1 = 2.0 * math.pi * ((it + 1) / n_theta)
            _push_quad(
                tris,
                (stud_cx + stud_r * math.cos(a0), stud_cy + stud_r * math.sin(a0), z0),
                (stud_cx + stud_r * math.cos(a1), stud_cy + stud_r * math.sin(a1), z0),
                (stud_cx + stud_r * math.cos(a1), stud_cy + stud_r * math.sin(a1), z1),
                (stud_cx + stud_r * math.cos(a0), stud_cy + stud_r * math.sin(a0), z1),
            )

    # Chassis cylinder along X at (y=-45, z=55), R=24.15, x in [-80, 80]
    cyl_y, cyl_z, cyl_r = -45.0, 55.0, 24.15
    for ix in range(20):
        x0 = -80.0 + 160.0 * (ix / 20)
        x1 = -80.0 + 160.0 * ((ix + 1) / 20)
        for it in range(36):
            a0 = 2.0 * math.pi * (it / 36)
            a1 = 2.0 * math.pi * ((it + 1) / 36)
            _push_quad(
                tris,
                (x0, cyl_y + cyl_r * math.cos(a0), cyl_z + cyl_r * math.sin(a0)),
                (x0, cyl_y + cyl_r * math.cos(a1), cyl_z + cyl_r * math.sin(a1)),
                (x1, cyl_y + cyl_r * math.cos(a1), cyl_z + cyl_r * math.sin(a1)),
                (x1, cyl_y + cyl_r * math.cos(a0), cyl_z + cyl_r * math.sin(a0)),
            )

    header = header_magic.ljust(80, b"\x00")
    with open(stl_path, "wb") as fp:
        fp.write(header)
        fp.write(struct.pack("<I", len(tris)))
        for p0, p1, p2 in tris:
            n = _cross_norm(p0, p1, p2)
            fp.write(struct.pack("<12fH", *n, *p0, *p1, *p2, 0))
    return stl_path
