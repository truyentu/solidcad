// apps/web-lite/src/tools/SketchGeometryOps2D.ts
// Pure 2D Sketch Snapshot Builders (Corner/Center Rect, 3-Pt Arc, Segment Trim & Dimension Anchor) (<= 450 lines).

import type {
  SketchDimensionRec,
  SketchStateSnapshotJson,
} from '../protocol/KernelTypes';

export const SolveSpaceConstraintType = {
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
} as const;

// Must match C++ TubeCAD::Model::DimensionType in DimensionInfo.h (0..4)!
export const SketchDimensionType = {
  Length: 0,
  Distance: 1,
  Radius: 2,
  Diameter: 3,
  Angle: 4,
} as const;

export function cloneSketchSnapshot(s: SketchStateSnapshotJson): SketchStateSnapshotJson {
  return {
    points: s.points.map((p) => ({ ...p })),
    lines: s.lines.map((l) => ({ ...l })),
    circles: s.circles.map((c) => ({ ...c })),
    arcs: s.arcs.map((a) => ({ ...a })),
    constraints: s.constraints.map((c) => ({ ...c })),
    dimensions: s.dimensions.map((d) => ({ ...d })),
    nextEntityId: s.nextEntityId,
    nextConstraintId: s.nextConstraintId,
    nextDimensionId: s.nextDimensionId,
  };
}

export function buildCornerRectangleSnapshot(
  base: SketchStateSnapshotJson,
  u0: number,
  v0: number,
  u1: number,
  v1: number,
  construction: boolean,
  fixFirstCorner: boolean
): SketchStateSnapshotJson | null {
  if (Math.abs(u1 - u0) <= 1e-4 || Math.abs(v1 - v0) <= 1e-4) return null;
  const snap = cloneSketchSnapshot(base);
  const p0 = snap.nextEntityId++, p1 = snap.nextEntityId++, p2 = snap.nextEntityId++, p3 = snap.nextEntityId++;
  snap.points.push(
    { id: p0, x: u0, y: v0, c: false },
    { id: p1, x: u1, y: v0, c: false },
    { id: p2, x: u1, y: v1, c: false },
    { id: p3, x: u0, y: v1, c: false }
  );
  const l0 = snap.nextEntityId++, l1 = snap.nextEntityId++, l2 = snap.nextEntityId++, l3 = snap.nextEntityId++;
  snap.lines.push(
    { id: l0, s: p0, e: p1, c: construction },
    { id: l1, s: p1, e: p2, c: construction },
    { id: l2, s: p2, e: p3, c: construction },
    { id: l3, s: p3, e: p0, c: construction }
  );
  snap.constraints.push(
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Horizontal, e1: l0, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Vertical, e1: l1, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Horizontal, e1: l2, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Vertical, e1: l3, e2: -1, val: 0 }
  );
  if (fixFirstCorner) {
    snap.constraints.push({ id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Fixed, e1: p0, e2: -1, val: 0 });
  }
  return snap;
}

export function buildCenterRectangleSnapshot(
  base: SketchStateSnapshotJson,
  cu: number,
  cv: number,
  uCorner: number,
  vCorner: number,
  construction: boolean,
  fixCenter: boolean
): SketchStateSnapshotJson | null {
  const hw = Math.abs(uCorner - cu);
  const hh = Math.abs(vCorner - cv);
  if (hw <= 1e-4 || hh <= 1e-4) return null;

  const snap = cloneSketchSnapshot(base);
  const p0 = snap.nextEntityId++, p1 = snap.nextEntityId++, p2 = snap.nextEntityId++, p3 = snap.nextEntityId++;
  snap.points.push(
    { id: p0, x: cu - hw, y: cv - hh, c: false },
    { id: p1, x: cu + hw, y: cv - hh, c: false },
    { id: p2, x: cu + hw, y: cv + hh, c: false },
    { id: p3, x: cu - hw, y: cv + hh, c: false }
  );
  const l0 = snap.nextEntityId++, l1 = snap.nextEntityId++, l2 = snap.nextEntityId++, l3 = snap.nextEntityId++;
  snap.lines.push(
    { id: l0, s: p0, e: p1, c: construction },
    { id: l1, s: p1, e: p2, c: construction },
    { id: l2, s: p2, e: p3, c: construction },
    { id: l3, s: p3, e: p0, c: construction }
  );
  // Center construction point + 2 construction diagonals (matching C++ SketchFastOps::addCenterRectWithDiagonals)
  const cPt = snap.nextEntityId++;
  const d1 = snap.nextEntityId++;
  const d2 = snap.nextEntityId++;
  snap.points.push({ id: cPt, x: cu, y: cv, c: true });
  snap.lines.push(
    { id: d1, s: p0, e: p2, c: true },
    { id: d2, s: p1, e: p3, c: true }
  );
  snap.constraints.push(
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Horizontal, e1: l0, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Vertical, e1: l1, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Horizontal, e1: l2, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Vertical, e1: l3, e2: -1, val: 0 },
    { id: snap.nextConstraintId++, type: SolveSpaceConstraintType.PointOnLine, e1: cPt, e2: d1, val: 0.5 }
  );
  if (fixCenter) {
    snap.constraints.push({ id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Fixed, e1: cPt, e2: -1, val: 0 });
  }
  return snap;
}

export function tryTrimLineSubsegmentInSnapshot(
  base: SketchStateSnapshotJson,
  targetLineId: number,
  uClick: number,
  vClick: number
): SketchStateSnapshotJson | null {
  const ln = base.lines.find((l) => l.id === targetLineId);
  if (!ln || ln.c) return null;
  const pS = base.points.find((p) => p.id === ln.s);
  const pE = base.points.find((p) => p.id === ln.e);
  if (!pS || !pE) return null;

  const dx = pE.x - pS.x, dy = pE.y - pS.y;
  const len2 = dx * dx + dy * dy;
  if (len2 <= 1e-8) return null;

  const tClick = Math.max(0, Math.min(1, ((uClick - pS.x) * dx + (vClick - pS.y) * dy) / len2));
  const splitParams: number[] = [];

  for (const other of base.lines) {
    if (other.id === ln.id || other.c) continue;
    const qS = base.points.find((p) => p.id === other.s);
    const qE = base.points.find((p) => p.id === other.e);
    if (!qS || !qE) continue;
    const sx = qE.x - qS.x, sy = qE.y - qS.y;
    const rxs = dx * sy - dy * sx;
    if (Math.abs(rxs) <= 1e-8) continue;
    const qpx = qS.x - pS.x, qpy = qS.y - pS.y;
    const t = (qpx * sy - qpy * sx) / rxs;
    const u = (qpx * dy - qpy * dx) / rxs;
    if (t > 1e-4 && t < 1 - 1e-4 && u >= -1e-4 && u <= 1 + 1e-4) {
      splitParams.push(t);
    }
  }

  const pushCircleChordSplits = (cx: number, cy: number, r: number, arcCheck?: (ang: number) => boolean) => {
    if (r <= 1e-6) return;
    const fx = pS.x - cx, fy = pS.y - cy;
    const b = 2 * (fx * dx + fy * dy);
    const c = fx * fx + fy * fy - r * r;
    const disc = b * b - 4 * len2 * c;
    if (disc < 0) return;
    const sq = Math.sqrt(disc);
    for (const t of [(-b - sq) / (2 * len2), (-b + sq) / (2 * len2)]) {
      if (t <= 1e-4 || t >= 1 - 1e-4) continue;
      if (arcCheck) {
        const ang = Math.atan2(pS.y + t * dy - cy, pS.x + t * dx - cx);
        if (!arcCheck(ang)) continue;
      }
      splitParams.push(t);
    }
  };

  for (const cir of base.circles) {
    if (cir.c) continue;
    const cp = base.points.find((p) => p.id === cir.center);
    if (cp) pushCircleChordSplits(cp.x, cp.y, cir.r);
  }

  for (const arc of base.arcs) {
    if (arc.c) continue;
    const cp = base.points.find((p) => p.id === arc.center);
    const sp = base.points.find((p) => p.id === arc.s);
    const ep = base.points.find((p) => p.id === arc.e);
    if (!cp || !sp || !ep) continue;
    const r = Math.hypot(sp.x - cp.x, sp.y - cp.y);
    const a0 = Math.atan2(sp.y - cp.y, sp.x - cp.x);
    const a1 = Math.atan2(ep.y - cp.y, ep.x - cp.x);
    const sweep = ((a1 - a0) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI);
    pushCircleChordSplits(cp.x, cp.y, r, (ang) => {
      const rel = ((ang - a0) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI);
      return rel >= -1e-3 && rel <= sweep + 1e-3;
    });
  }

  if (splitParams.length === 0) return null;
  splitParams.sort((a, b) => a - b);
  const uniqueSplits: number[] = [];
  for (const t of splitParams) {
    if (uniqueSplits.length === 0 || Math.abs(t - uniqueSplits[uniqueSplits.length - 1]!) > 1e-3) {
      uniqueSplits.push(t);
    }
  }
  if (uniqueSplits.length === 0) return null;

  const knots = [0, ...uniqueSplits, 1];
  let segIdx = 0;
  for (let i = 0; i + 1 < knots.length; i++) {
    if (tClick >= knots[i]! && tClick <= knots[i + 1]!) {
      segIdx = i;
      break;
    }
  }

  const snap = cloneSketchSnapshot(base);
  const editLn = snap.lines.find((l) => l.id === targetLineId)!;
  // Drop any Length/Distance DimensionInfo & endpoint Distance constraint referencing shortened segment
  const droppedDimCids = new Set<number>();
  snap.dimensions = snap.dimensions.filter((d) => {
    if (d.e1 === targetLineId || d.e2 === targetLineId) {
      droppedDimCids.add(d.cid);
      return false;
    }
    return true;
  });
  snap.constraints = snap.constraints.filter((c) => {
    if (droppedDimCids.has(c.id)) return false;
    if (c.type !== SolveSpaceConstraintType.Distance) return true;
    const isLineRef = c.e1 === targetLineId || c.e2 === targetLineId;
    const isEndptSpan =
      (c.e1 === ln.s && c.e2 === ln.e) || (c.e1 === ln.e && c.e2 === ln.s);
    return !isLineRef && !isEndptSpan;
  });

  const makePtAt = (t: number) => {
    const id = snap.nextEntityId++;
    snap.points.push({ id, x: pS.x + t * dx, y: pS.y + t * dy, c: false });
    return id;
  };

  if (segIdx === 0) {
    editLn.s = makePtAt(knots[1]!);
  } else if (segIdx === knots.length - 2) {
    editLn.e = makePtAt(knots[segIdx]!);
  } else {
    const origEnd = editLn.e;
    editLn.e = makePtAt(knots[segIdx]!);
    const rightStart = makePtAt(knots[segIdx + 1]!);
    snap.lines.push({ id: snap.nextEntityId++, s: rightStart, e: origEnd, c: false });
  }
  return snap;
}

export function computeSketchDimensionAnchorUv(
  snap: SketchStateSnapshotJson,
  dim: SketchDimensionRec
): readonly [number, number] {
  const ptMap = new Map(snap.points.map((p) => [p.id, p]));

  const entityCenter = (eid: number): [number, number, number, number] | null => {
    const pt = ptMap.get(eid);
    if (pt) return [pt.x, pt.y, 0, 1];
    const ln = snap.lines.find((l) => l.id === eid);
    if (ln) {
      const a = ptMap.get(ln.s), b = ptMap.get(ln.e);
      if (a && b) {
        const lx = b.x - a.x, ly = b.y - a.y;
        const len = Math.hypot(lx, ly) || 1;
        return [0.5 * (a.x + b.x), 0.5 * (a.y + b.y), -ly / len, lx / len];
      }
    }
    const cir = snap.circles.find((c) => c.id === eid);
    if (cir) {
      const c = ptMap.get(cir.center);
      if (c) return [c.x + cir.r * 0.707, c.y + cir.r * 0.707, 0.707, 0.707];
    }
    const arc = snap.arcs.find((a) => a.id === eid);
    if (arc) {
      const s = ptMap.get(arc.s), e = ptMap.get(arc.e);
      if (s && e) return [0.5 * (s.x + e.x), 0.5 * (s.y + e.y), 0, 1];
    }
    return null;
  };

  const c1 = entityCenter(dim.e1);
  const c2 = dim.e2 > 0 ? entityCenter(dim.e2) : null;
  if (c1 && c2) {
    return [0.5 * (c1[0] + c2[0]), 0.5 * (c1[1] + c2[1]) + 6];
  }
  if (c1) {
    return [c1[0] + c1[2] * 7, c1[1] + c1[3] * 7];
  }
  return [dim.dx || 0, dim.dy || 0];
}

export function buildLineSegmentSnapshot(
  base: SketchStateSnapshotJson,
  u0: number,
  v0: number,
  u1: number,
  v1: number,
  construction: boolean,
  reuseStartPtId?: number | null,
  reuseEndPtId?: number | null
): SketchStateSnapshotJson | null {
  if (Math.hypot(u1 - u0, v1 - v0) <= 1e-4) return null;
  const snap = cloneSketchSnapshot(base);
  const sId = reuseStartPtId ?? snap.nextEntityId++;
  if (!reuseStartPtId) snap.points.push({ id: sId, x: u0, y: v0, c: false });
  const eId = reuseEndPtId ?? snap.nextEntityId++;
  if (!reuseEndPtId) snap.points.push({ id: eId, x: u1, y: v1, c: false });
  const lId = snap.nextEntityId++;
  snap.lines.push({ id: lId, s: sId, e: eId, c: construction });

  const dx = Math.abs(u1 - u0), dy = Math.abs(v1 - v0);
  if (dy <= dx * 0.05 && dx > 1.0) {
    snap.constraints.push({ id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Horizontal, e1: lId, e2: -1, val: 0 });
  } else if (dx <= dy * 0.05 && dy > 1.0) {
    snap.constraints.push({ id: snap.nextConstraintId++, type: SolveSpaceConstraintType.Vertical, e1: lId, e2: -1, val: 0 });
  }
  return snap;
}

export function buildThreePointArcSnapshot(
  base: SketchStateSnapshotJson,
  pStart: readonly [number, number],
  pEnd: readonly [number, number],
  pMid: readonly [number, number],
  construction: boolean
): SketchStateSnapshotJson | null {
  const [x1, y1] = pStart, [x2, y2] = pMid, [x3, y3] = pEnd;
  const d = 2 * (x1 * (y2 - y3) + x2 * (y3 - y1) + x3 * (y1 - y2));
  if (Math.abs(d) < 1e-6) return null;
  const ux = ((x1 * x1 + y1 * y1) * (y2 - y3) + (x2 * x2 + y2 * y2) * (y3 - y1) + (x3 * x3 + y3 * y3) * (y1 - y2)) / d;
  const uy = ((x1 * x1 + y1 * y1) * (x3 - x2) + (x2 * x2 + y2 * y2) * (x1 - x3) + (x3 * x3 + y3 * y3) * (x2 - x1)) / d;

  const snap = cloneSketchSnapshot(base);
  const cId = snap.nextEntityId++, sId = snap.nextEntityId++, eId = snap.nextEntityId++, arcId = snap.nextEntityId++;
  snap.points.push({ id: cId, x: ux, y: uy, c: true }, { id: sId, x: x1, y: y1, c: false }, { id: eId, x: x3, y: y3, c: false });
  snap.arcs.push({ id: arcId, center: cId, s: sId, e: eId, c: construction });
  return snap;
}

export function findClosestSketchEntityIdAtUv(
  snap: SketchStateSnapshotJson,
  u: number,
  v: number,
  maxDistMm = 4.0
): number {
  const ptMap = new Map(snap.points.map((p) => [p.id, p]));
  let bestDist = maxDistMm;
  let targetEntityId = -1;
  for (const ln of snap.lines) {
    const a = ptMap.get(ln.s), b = ptMap.get(ln.e);
    if (!a || !b) continue;
    const dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    const t = l2 > 1e-8 ? Math.max(0, Math.min(1, ((u - a.x) * dx + (v - a.y) * dy) / l2)) : 0;
    const d = Math.hypot(u - (a.x + t * dx), v - (a.y + t * dy));
    if (d < bestDist) { bestDist = d; targetEntityId = ln.id; }
  }
  for (const cir of snap.circles) {
    const c = ptMap.get(cir.center);
    if (!c) continue;
    const d = Math.abs(Math.hypot(u - c.x, v - c.y) - cir.r);
    if (d < bestDist) { bestDist = d; targetEntityId = cir.id; }
  }
  for (const arc of snap.arcs) {
    const c = ptMap.get(arc.center), sp = ptMap.get(arc.s), ep = ptMap.get(arc.e);
    if (!c || !sp || !ep) continue;
    const r = Math.hypot(sp.x - c.x, sp.y - c.y);
    const a0 = Math.atan2(sp.y - c.y, sp.x - c.x);
    const a1 = Math.atan2(ep.y - c.y, ep.x - c.x);
    const sweep = ((a1 - a0) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI);
    const rel = ((Math.atan2(v - c.y, u - c.x) - a0) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI);
    if (rel <= sweep + 0.05) {
      const d = Math.abs(Math.hypot(u - c.x, v - c.y) - r);
      if (d < bestDist) { bestDist = d; targetEntityId = arc.id; }
    }
  }
  return targetEntityId;
}
