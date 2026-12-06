// apps/web-lite/src/viewport/SelectionMathHelpers.ts
// Fast Allocation-Free Projection, AABB & B-Rep Face Pick Helpers for SelectionArbitrator (<= 450 lines).

import type { Vec3Tuple } from '../protocol/KernelTypes';
import type { DecodedBrepBlock } from '../protocol/TcmsDecoder';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';

export function rayIntersectsExpandedAabb(
  ox: number, oy: number, oz: number,
  invDx: number, invDy: number, invDz: number,
  minX: number, minY: number, minZ: number,
  maxX: number, maxY: number, maxZ: number,
  pad: number
): boolean {
  const t1 = (minX - pad - ox) * invDx;
  const t2 = (maxX + pad - ox) * invDx;
  const t3 = (minY - pad - oy) * invDy;
  const t4 = (maxY + pad - oy) * invDy;
  const t5 = (minZ - pad - oz) * invDz;
  const t6 = (maxZ + pad - oz) * invDz;
  const tmin = Math.max(Math.min(t1, t2), Math.min(t3, t4), Math.min(t5, t6));
  const tmax = Math.min(Math.max(t1, t2), Math.max(t3, t4), Math.max(t5, t6));
  return tmax >= Math.max(0, tmin);
}

export function projectWorldToScreen(
  wx: number,
  wy: number,
  wz: number,
  m: ArrayLike<number>,
  vpW: number,
  vpH: number
): { sx: number; sy: number; ndcZ: number; visible: boolean } {
  const clipX = m[0]! * wx + m[4]! * wy + m[8]! * wz + m[12]!;
  const clipY = m[1]! * wx + m[5]! * wy + m[9]! * wz + m[13]!;
  const clipZ = m[2]! * wx + m[6]! * wy + m[10]! * wz + m[14]!;
  const clipW = m[3]! * wx + m[7]! * wy + m[11]! * wz + m[15]!;
  if (clipW <= 1e-7) return { sx: 0, sy: 0, ndcZ: 2, visible: false };
  const invW = 1.0 / clipW;
  const ndcX = clipX * invW;
  const ndcY = clipY * invW;
  const ndcZ = clipZ * invW;
  if (ndcZ < -1.05 || ndcZ > 1.05) return { sx: 0, sy: 0, ndcZ, visible: false };
  return {
    sx: (ndcX * 0.5 + 0.5) * vpW,
    sy: (0.5 - ndcY * 0.5) * vpH,
    ndcZ,
    visible: true,
  };
}

export function distToSegment2D(
  px: number, py: number,
  ax: number, ay: number,
  bx: number, by: number
): { distPx: number; t: number } {
  const vx = bx - ax;
  const vy = by - ay;
  const lenSq = vx * vx + vy * vy;
  if (lenSq <= 1e-9) {
    return { distPx: Math.hypot(px - ax, py - ay), t: 0 };
  }
  const t = Math.max(0, Math.min(1, ((px - ax) * vx + (py - ay) * vy) / lenSq));
  return { distPx: Math.hypot(px - (ax + t * vx), py - (ay + t * vy)), t };
}

export function buildBrepFacePickResult(
  brep: DecodedBrepBlock,
  slotIdx: number,
  pt: Vec3Tuple,
  distMm: number,
  hiddenHandles: ReadonlySet<string>
): PickedSceneEntity | null {
  const fs = brep.faceSlots[slotIdx];
  if (!fs) return null;
  const ent = brep.entities[fs.entityIndex];
  if (!ent || hiddenHandles.has(ent.handle)) return null;

  const i0 = brep.indices[fs.firstTriangle * 3];
  const normal: Vec3Tuple | undefined =
    i0 !== undefined
      ? [brep.normals[i0 * 3]!, brep.normals[i0 * 3 + 1]!, brep.normals[i0 * 3 + 2]!]
      : undefined;
  const surfNames = ['Plane', 'Cylinder', 'Cone', 'Sphere', 'Torus', 'BSpline', 'Surface'];
  const surfLabel = surfNames[fs.surfTypeEnum] ?? 'Surface';
  return {
    tier: 4,
    category: ent.isTubeMember ? 'TubeFace' : 'SolidFace',
    handle: fs.handle,
    ownerHandle: ent.handle,
    objectId: ent.objectId,
    label: `${ent.isTubeMember ? 'Tube' : 'Solid'} ${ent.handle} (${ent.name}) › Face ${fs.handle} (${surfLabel})`,
    pointWorld: pt,
    normalWorld: normal,
    screenDistPx: 0,
    rayDepthMm: distMm,
    faceSlotIndex: slotIdx,
  };
}
