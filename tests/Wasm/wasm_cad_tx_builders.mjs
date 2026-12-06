// tests/Wasm/wasm_cad_tx_builders.mjs
// Pure-JS CadTransaction AST & Synthetic Binary STL Builders for Web-P1 Symmetry Acceptance Tests (W1-T1..W1-T6).

// TubeCAD::Solver::ConstraintType enum values (matches ConstraintTypes.h 1:1)
export const ConstraintType = Object.freeze({
  Coincident: 0,
  Fixed: 1,
  Horizontal: 2,
  Vertical: 3,
  Parallel: 4,
  Perpendicular: 5,
  Equal: 6,
  PointOnLine: 7,
  PointOnCircle: 8,
  Tangent: 9,
  Distance: 10,
  Angle: 11,
  Radius: 12,
  Diameter: 13,
});

export const pv = {
  len: (val) => ({ kind: 'LengthMm', val }),
  ang: (val) => ({ kind: 'AngleDeg', val }),
  int: (val) => ({ kind: 'Integer', val }),
  bool: (val) => ({ kind: 'Boolean', val }),
  str: (val) => ({ kind: 'String', val }),
  enm: (val, idx = 0) => ({ kind: 'EnumChoice', val, idx }),
  objRef: (val) => ({ kind: 'ObjectIdRef', val }),
  objList: (val) => ({ kind: 'ObjectIdList', val }),
  topoSlot: (handle) => ({ kind: 'TopoRefSlot', val: handle }),
  topoList: (handles) => ({ kind: 'TopoRefList', val: handles }),
  vec3: (x, y, z) => ({ kind: 'Vec3Mm', val: [x, y, z] }),
  vec3List: (pts) => ({ kind: 'Vec3ListMm', val: pts }),
  plane: (origin, normal, xAxis) => ({ kind: 'Plane3D', val: { origin, normal, xAxis } }),
};

export function make37DegObliquePlane(origin = [15.0, -25.0, 40.0]) {
  const rad = (37.0 * Math.PI) / 180.0;
  return {
    origin,
    normal: [0.0, -Math.sin(rad), Math.cos(rad)],
    xAxis: [1.0, 0.0, 0.0],
  };
}

// Fully constrained (DOF === 0) oblique 37° Sketch with chamfered bracket contour + inner bolt circle
export function buildOblique37ConstrainedSketchSnapshot({ includeConflict = false } = {}) {
  const points = [
    { id: 1, x: 0.0, y: 0.0, c: false },
    { id: 2, x: 80.4, y: 0.2, c: false },
    { id: 3, x: 80.2, y: 34.7, c: false },
    { id: 4, x: 58.3, y: 50.2, c: false },
    { id: 5, x: -0.2, y: 49.9, c: false },
    { id: 6, x: 24.8, y: 20.3, c: false }, // Bolt hole center
  ];
  const lines = [
    { id: 7, s: 1, e: 2, c: false },  // Bottom
    { id: 8, s: 2, e: 3, c: false },  // Right
    { id: 9, s: 3, e: 4, c: false },  // Chamfer
    { id: 10, s: 4, e: 5, c: false }, // Top
    { id: 11, s: 5, e: 1, c: false }, // Left
  ];
  const circles = [{ id: 12, center: 6, r: 5.8, c: false }];

  // 6 points * 2 + 1 circle radius = 13 scalar unknowns -> Fixed(2) + 11 scalar constraints = 13 -> DOF === 0!
  const constraints = [
    { id: 1, type: ConstraintType.Fixed, e1: 1, e2: -1, val: 0.0 },
    { id: 2, type: ConstraintType.Horizontal, e1: 7, e2: -1, val: 0.0 },
    { id: 3, type: ConstraintType.Vertical, e1: 11, e2: -1, val: 0.0 },
    { id: 4, type: ConstraintType.Perpendicular, e1: 7, e2: 8, val: 0.0 },
    { id: 5, type: ConstraintType.Parallel, e1: 10, e2: 7, val: 0.0 },
    { id: 6, type: ConstraintType.Distance, e1: 1, e2: 2, val: 80.0 },
    { id: 7, type: ConstraintType.Distance, e1: 1, e2: 5, val: 50.0 },
    { id: 8, type: ConstraintType.Distance, e1: 2, e2: 3, val: 35.0 },
    { id: 9, type: ConstraintType.Angle, e1: 10, e2: 9, val: 35.0 },
    { id: 10, type: ConstraintType.Distance, e1: 6, e2: 11, val: 25.0 },
    { id: 11, type: ConstraintType.Distance, e1: 6, e2: 7, val: 20.0 },
    { id: 12, type: ConstraintType.Radius, e1: 12, e2: -1, val: 6.0 },
  ];

  if (includeConflict) {
    // Contradicts constraint #6 (Distance(p1, p2) == 80.0 vs 115.0)
    constraints.push({ id: 13, type: ConstraintType.Distance, e1: 1, e2: 2, val: 115.0 });
  }

  return {
    points,
    lines,
    circles,
    arcs: [],
    constraints,
    dimensions: [],
    nextEntityId: 13,
    nextConstraintId: includeConflict ? 14 : 13,
    nextDimensionId: 1,
  };
}

// Fully constrained rectangular plate with 1 bolt hole (DOF === 0)
export function buildConstrainedRectPlateSnapshot(widthMm = 100.0, heightMm = 60.0, holeRadiusMm = 6.0) {
  return {
    points: [
      { id: 1, x: 0.0, y: 0.0, c: false },
      { id: 2, x: widthMm, y: 0.0, c: false },
      { id: 3, x: widthMm, y: heightMm, c: false },
      { id: 4, x: 0.0, y: heightMm, c: false },
      ...(holeRadiusMm > 0 ? [{ id: 5, x: widthMm * 0.5, y: heightMm * 0.5, c: false }] : []),
    ],
    lines: [
      { id: 6, s: 1, e: 2, c: false },
      { id: 7, s: 2, e: 3, c: false },
      { id: 8, s: 3, e: 4, c: false },
      { id: 9, s: 4, e: 1, c: false },
    ],
    circles: holeRadiusMm > 0 ? [{ id: 10, center: 5, r: holeRadiusMm, c: false }] : [],
    arcs: [],
    constraints: [
      { id: 1, type: ConstraintType.Fixed, e1: 1, e2: -1, val: 0.0 },
      { id: 2, type: ConstraintType.Horizontal, e1: 6, e2: -1, val: 0.0 },
      { id: 3, type: ConstraintType.Vertical, e1: 7, e2: -1, val: 0.0 },
      { id: 4, type: ConstraintType.Horizontal, e1: 8, e2: -1, val: 0.0 },
      { id: 5, type: ConstraintType.Vertical, e1: 9, e2: -1, val: 0.0 },
      { id: 6, type: ConstraintType.Distance, e1: 1, e2: 2, val: widthMm },
      { id: 7, type: ConstraintType.Distance, e1: 2, e2: 3, val: heightMm },
      ...(holeRadiusMm > 0
        ? [
            { id: 8, type: ConstraintType.Fixed, e1: 5, e2: -1, val: 0.0 },
            { id: 9, type: ConstraintType.Radius, e1: 10, e2: -1, val: holeRadiusMm },
          ]
        : []),
    ],
    dimensions: [],
    nextEntityId: 11,
    nextConstraintId: 10,
    nextDimensionId: 1,
  };
}

// Deterministic wavy Binary STL buffer for W1-T2 Extrude UpToStl
export function buildWavyBinaryStlBuffer(nx = 36, ny = 36) {
  const triCount = nx * ny * 2;
  const buf = Buffer.alloc(84 + 50 * triCount, 0);
  buf.write('TubeCAD_W1_T2_Wavy_STL', 0, 'ascii');
  buf.writeUInt32LE(triCount, 80);

  const zAt = (x, y) => 55.0 + 4.5 * Math.sin(0.035 * x) * Math.cos(0.035 * y);

  let off = 84;
  const writeTri = (p0, p1, p2) => {
    const ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2];
    const vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
    let nxv = uy * vz - uz * vy;
    let nyv = uz * vx - ux * vz;
    let nzv = ux * vy - uy * vx;
    const len = Math.hypot(nxv, nyv, nzv) || 1.0;
    nxv /= len; nyv /= len; nzv /= len;

    const floats = [nxv, nyv, nzv, p0[0], p0[1], p0[2], p1[0], p1[1], p1[2], p2[0], p2[1], p2[2]];
    for (let i = 0; i < 12; i++) {
      buf.writeFloatLE(floats[i], off + i * 4);
    }
    off += 50;
  };

  for (let ix = 0; ix < nx; ix++) {
    const x0 = -60.0 + (220.0 * ix) / nx;
    const x1 = -60.0 + (220.0 * (ix + 1)) / nx;
    for (let iy = 0; iy < ny; iy++) {
      const y0 = -60.0 + (220.0 * iy) / ny;
      const y1 = -60.0 + (220.0 * (iy + 1)) / ny;
      const p00 = [x0, y0, zAt(x0, y0)];
      const p10 = [x1, y0, zAt(x1, y0)];
      const p11 = [x1, y1, zAt(x1, y1)];
      const p01 = [x0, y1, zAt(x0, y1)];
      writeTri(p00, p10, p11);
      writeTri(p00, p11, p01);
    }
  }
  return buf;
}
