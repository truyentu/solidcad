// apps/web-lite/src/viewport/SelectionArbitrator.ts
// Sub-1ms 5-Tier CAD Selection Arbitrator (Gizmo > Point <=10px > Edge <=8px > Face BVH > STL BVH) + Select Other (<= 450 lines).

import * as THREE from 'three';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import {
  buildBrepFacePickResult,
  distToSegment2D,
  projectWorldToScreen,
  rayIntersectsExpandedAabb,
} from './SelectionMathHelpers';
import type { TcmsMeshBuilder } from './TcmsMeshBuilder';

export interface PickQueryContext {
  readonly screenX: number;
  readonly screenY: number;
  readonly viewportWidth: number;
  readonly viewportHeight: number;
  readonly camera: THREE.PerspectiveCamera | THREE.OrthographicCamera;
  readonly meshBuilder: TcmsMeshBuilder;
  readonly mask: number;
  readonly lockStl: boolean;
  readonly hiddenHandles: ReadonlySet<string>;
  readonly gizmoPicker?: (raycaster: THREE.Raycaster) => PickedSceneEntity | null;
  readonly cagePicker?: (
    ray: THREE.Ray, pv: ArrayLike<number>, vpW: number, vpH: number, screenX: number, screenY: number
  ) => PickedSceneEntity | null;
}

const POINT_SNAP_PX = 10.0;
const EDGE_SNAP_PX = 8.0;

export class SelectionArbitrator {
  private readonly raycaster = new THREE.Raycaster();
  private readonly projViewMat = new THREE.Matrix4();
  private readonly invScanMat = new THREE.Matrix4();
  private readonly localRay = new THREE.Ray();

  pickTop(ctx: PickQueryContext): PickedSceneEntity | null {
    return this.pickBest(ctx);
  }

  pickAllCandidates(ctx: PickQueryContext): PickedSceneEntity[] {
    return this.selectOtherByRayDepth(ctx);
  }

  pickBest(ctx: PickQueryContext): PickedSceneEntity | null {
    const vpW = Math.max(1, ctx.viewportWidth);
    const vpH = Math.max(1, ctx.viewportHeight);
    const ndcX = (ctx.screenX / vpW) * 2 - 1;
    const ndcY = -(ctx.screenY / vpH) * 2 + 1;

    ctx.camera.updateMatrixWorld();
    this.raycaster.setFromCamera(new THREE.Vector2(ndcX, ndcY), ctx.camera);
    this.projViewMat.multiplyMatrices(ctx.camera.projectionMatrix, ctx.camera.matrixWorldInverse);
    const pv = this.projViewMat.elements;
    const ray = this.raycaster.ray;

    // Tier 1: Active 3D Gizmo Handles
    if ((ctx.mask & SelectionCategoryMask.Gizmo) !== 0 && ctx.gizmoPicker) {
      const gHit = ctx.gizmoPicker(this.raycaster);
      if (gHit) return gHit;
    }
    if (ctx.cagePicker) {
      const cageHit = ctx.cagePicker(ray, pv, vpW, vpH, ctx.screenX, ctx.screenY);
      if (cageHit) return cageHit;
    }

    const skipConsumedSkIn3D = (ctx.mask & SelectionCategoryMask.SolidBody) !== 0;
    const consumedSkIds = new Set<number>();
    if (skipConsumedSkIn3D && ctx.meshBuilder.currentSk2d) {
      for (const sh of ctx.meshBuilder.currentSk2d.sketches) if (sh.isConsumed) consumedSkIds.add(sh.sketchId);
    }

    // Tier 2: Sketch Points (including Origin id=0) & Datum Points (<= 10 px)
    if ((ctx.mask & SelectionCategoryMask.VertexOrDatumPt) !== 0) {
      let bestPt: PickedSceneEntity | null = null;
      const sk2d = ctx.meshBuilder.currentSk2d;
      if (sk2d) {
        for (const pt of sk2d.points) {
          if (consumedSkIds.has(pt.sketchId) || ctx.hiddenHandles.has(`Sketch_${pt.sketchId}`)) continue;
          const pr = projectWorldToScreen(pt.worldPos[0], pt.worldPos[1], pt.worldPos[2], pv, vpW, vpH);
          if (!pr.visible) continue;
          const dPx = Math.hypot(ctx.screenX - pr.sx, ctx.screenY - pr.sy);
          if (dPx <= POINT_SNAP_PX && (!bestPt || dPx < bestPt.screenDistPx)) {
            bestPt = {
              tier: 2,
              category: 'SketchPoint',
              handle: `Sketch_${pt.sketchId}:Point_${pt.pointEntityId}`,
              objectId: pt.sketchId,
              subId: pt.pointEntityId,
              label: pt.pointEntityId === 0 ? 'Sketch Origin (0, 0)' : `Sketch Point #${pt.pointEntityId}`,
              pointWorld: pt.worldPos,
              screenDistPx: dPx,
              rayDepthMm: ray.origin.distanceTo(new THREE.Vector3(...pt.worldPos)),
            };
          }
        }
      }
      const datm = ctx.meshBuilder.currentDatm;
      if (datm) {
        for (let i = 0; i < datm.datumPoints.length; i++) {
          const dp = datm.datumPoints[i]!;
          if (!dp.visible) continue;
          const pr = projectWorldToScreen(dp.pos[0], dp.pos[1], dp.pos[2], pv, vpW, vpH);
          if (!pr.visible) continue;
          const dPx = Math.hypot(ctx.screenX - pr.sx, ctx.screenY - pr.sy);
          if (dPx <= POINT_SNAP_PX && (!bestPt || dPx < bestPt.screenDistPx)) {
            bestPt = {
              tier: 2,
              category: 'DatumPoint',
              handle: dp.name || `DatumPoint_${i + 1}`,
              label: dp.name || `DatumPoint_${i + 1}`,
              pointWorld: dp.pos,
              screenDistPx: dPx,
              rayDepthMm: ray.origin.distanceTo(new THREE.Vector3(...dp.pos)),
            };
          }
        }
      }
      if (bestPt) return bestPt;
    }

    const primaryFaceHit = this.pickBrepFaceBvh(ctx, ray);
    const faceOcclusionDepthMm = primaryFaceHit ? primaryFaceHit.rayDepthMm : Infinity;

    // Tier 3: B-Rep Topological Edges ("BEDG") & Sketch Curves (<= 8 px)
    if ((ctx.mask & SelectionCategoryMask.SolidEdge) !== 0) {
      const edgeHit = this.pickBedgEdge(ctx, ray, pv, vpW, vpH, faceOcclusionDepthMm);
      if (edgeHit) return edgeHit;
    }

    if ((ctx.mask & SelectionCategoryMask.SketchEntity) !== 0 && ctx.meshBuilder.currentSk2d) {
      const sk2d = ctx.meshBuilder.currentSk2d;
      const segs = sk2d.segmentPositions;
      const skipConstructionIn3D = (ctx.mask & SelectionCategoryMask.SolidBody) !== 0;
      let bestCurve: PickedSceneEntity | null = null;
      for (const ent of sk2d.entities) {
        if (consumedSkIds.has(ent.sketchId) || ctx.hiddenHandles.has(`Sketch_${ent.sketchId}`)) continue;
        if (skipConstructionIn3D && ent.isConstruction) continue;
        const endSeg = ent.firstSegment + ent.segmentCount;
        for (let s = ent.firstSegment; s < endSeg; s++) {
          const o = s * 6;
          const p0 = projectWorldToScreen(segs[o]!, segs[o + 1]!, segs[o + 2]!, pv, vpW, vpH);
          const p1 = projectWorldToScreen(segs[o + 3]!, segs[o + 4]!, segs[o + 5]!, pv, vpW, vpH);
          if (!p0.visible || !p1.visible) continue;
          const { distPx, t } = distToSegment2D(ctx.screenX, ctx.screenY, p0.sx, p0.sy, p1.sx, p1.sy);
          if (distPx <= EDGE_SNAP_PX && (!bestCurve || distPx < bestCurve.screenDistPx)) {
            const wx = segs[o]! + t * (segs[o + 3]! - segs[o]!);
            const wy = segs[o + 1]! + t * (segs[o + 4]! - segs[o + 1]!);
            const wz = segs[o + 2]! + t * (segs[o + 5]! - segs[o + 2]!);
            bestCurve = {
              tier: 3,
              category: 'SketchCurve',
              handle: `Sketch_${ent.sketchId}:Entity_${ent.entityId}`,
              objectId: ent.sketchId,
              subId: ent.entityId,
              label: `Sketch ${ent.sketchId} › Entity #${ent.entityId}`,
              pointWorld: [wx, wy, wz],
              screenDistPx: distPx,
              rayDepthMm: Math.hypot(wx - ray.origin.x, wy - ray.origin.y, wz - ray.origin.z),
            };
          }
        }
      }
      if (bestCurve) return bestCurve;
    }

    // Tier 4: Closed Sketch Profiles, B-Rep Faces & Reference Datum Planes
    if ((ctx.mask & SelectionCategoryMask.SketchProfile) !== 0) {
      const profHit = this.pickSketchProfile(ctx, ray);
      if (profHit && profHit.rayDepthMm <= faceOcclusionDepthMm + 0.5) return profHit;
    }

    if (primaryFaceHit && this.matchesFaceMask(primaryFaceHit, ctx.mask, ctx.meshBuilder)) {
      return primaryFaceHit;
    }

    if ((ctx.mask & SelectionCategoryMask.DatumPlane) !== 0) {
      const plHit = this.pickDatumPlane(ctx, ray);
      if (plHit) return plHit;
    }

    // Tier 5: Reference STL Scan Surface (disabled when Lock STL is ON)
    if (!ctx.lockStl && (ctx.mask & SelectionCategoryMask.StlSurface) !== 0) {
      return this.pickStlSurfaceBvh(ctx, ray);
    }

    return null;
  }

  selectOtherByRayDepth(ctx: PickQueryContext): PickedSceneEntity[] {
    const vpW = Math.max(1, ctx.viewportWidth);
    const vpH = Math.max(1, ctx.viewportHeight);
    const ndcX = (ctx.screenX / vpW) * 2 - 1;
    const ndcY = -(ctx.screenY / vpH) * 2 + 1;

    ctx.camera.updateMatrixWorld();
    this.raycaster.setFromCamera(new THREE.Vector2(ndcX, ndcY), ctx.camera);
    this.projViewMat.multiplyMatrices(ctx.camera.projectionMatrix, ctx.camera.matrixWorldInverse);
    const ray = this.raycaster.ray;

    const results: PickedSceneEntity[] = [];
    const seen = new Set<string>();
    const pushUnique = (item: PickedSceneEntity | null) => {
      if (item && !seen.has(item.handle)) {
        seen.add(item.handle);
        results.push(item);
      }
    };

    pushUnique(this.pickBedgEdge(ctx, ray, this.projViewMat.elements, vpW, vpH, Infinity));

    const brep = ctx.meshBuilder.currentBrep;
    const bMesh = ctx.meshBuilder.brepMesh;
    if (brep && bMesh?.geometry.boundsTree) {
      for (const h of bMesh.geometry.boundsTree.raycast(ray, THREE.DoubleSide)) {
        if (h.faceIndex == null) continue;
        const slotIdx = brep.triToFaceSlot[h.faceIndex];
        if (slotIdx === undefined) continue;
        pushUnique(buildBrepFacePickResult(brep, slotIdx, [h.point.x, h.point.y, h.point.z], h.distance, ctx.hiddenHandles));
      }
    }

    pushUnique(this.pickDatumPlane(ctx, ray));
    if (!ctx.lockStl) pushUnique(this.pickStlSurfaceBvh(ctx, ray));

    results.sort((a, b) => a.rayDepthMm - b.rayDepthMm);
    return results;
  }

  private matchesFaceMask(hit: PickedSceneEntity, mask: number, mb: TcmsMeshBuilder): boolean {
    if (hit.category === 'TubeFace') {
      return (mask & (SelectionCategoryMask.TubeMember | SelectionCategoryMask.AnyFace | SelectionCategoryMask.PlanarFace)) !== 0;
    }
    const fs = hit.faceSlotIndex !== undefined ? mb.currentBrep?.faceSlots[hit.faceSlotIndex] : undefined;
    if ((mask & (SelectionCategoryMask.AnyFace | SelectionCategoryMask.SolidBody)) !== 0) return true;
    return fs?.surfTypeEnum === 0 && (mask & SelectionCategoryMask.PlanarFace) !== 0;
  }

  private pickBedgEdge(
    ctx: PickQueryContext,
    ray: THREE.Ray,
    pv: ArrayLike<number>,
    vpW: number,
    vpH: number,
    occlusionDepthMm: number
  ): PickedSceneEntity | null {
    const bedg = ctx.meshBuilder.currentBedg;
    const brep = ctx.meshBuilder.currentBrep;
    if (!bedg || bedg.edgeSlotCount === 0) return null;

    let worldPerPx = 1.0;
    if ((ctx.camera as THREE.PerspectiveCamera).isPerspectiveCamera) {
      const persp = ctx.camera as THREE.PerspectiveCamera;
      const refDist = Number.isFinite(occlusionDepthMm) ? occlusionDepthMm : persp.position.length();
      worldPerPx = (2 * Math.max(10, refDist) * Math.tan(THREE.MathUtils.degToRad(persp.fov) * 0.5)) / vpH;
    } else {
      const ortho = ctx.camera as THREE.OrthographicCamera;
      worldPerPx = (ortho.top - ortho.bottom) / vpH;
    }
    const worldPad = Math.max(2.0, worldPerPx * (EDGE_SNAP_PX + 3.0));
    const depthBias = Math.max(1.5, worldPerPx * 6.0);

    const ox = ray.origin.x, oy = ray.origin.y, oz = ray.origin.z;
    const invDx = Math.abs(ray.direction.x) > 1e-12 ? 1 / ray.direction.x : 1e12;
    const invDy = Math.abs(ray.direction.y) > 1e-12 ? 1 / ray.direction.y : 1e12;
    const invDz = Math.abs(ray.direction.z) > 1e-12 ? 1 / ray.direction.z : 1e12;

    const bounds = ctx.meshBuilder.edgeSlotBounds;
    const segs = bedg.segmentPositions;
    let bestEdge: PickedSceneEntity | null = null;

    for (let eIdx = 0; eIdx < bedg.edgeSlotCount; eIdx++) {
      const slot = bedg.edgeSlots[eIdx]!;
      const ownerEnt = brep?.entities[slot.entityIndex];
      if (ownerEnt && ctx.hiddenHandles.has(ownerEnt.handle)) continue;

      const bOff = eIdx * 6;
      if (
        !rayIntersectsExpandedAabb(
          ox, oy, oz, invDx, invDy, invDz,
          bounds[bOff]!, bounds[bOff + 1]!, bounds[bOff + 2]!,
          bounds[bOff + 3]!, bounds[bOff + 4]!, bounds[bOff + 5]!,
          worldPad
        )
      ) continue;

      const endSeg = slot.firstSegment + slot.segmentCount;
      for (let s = slot.firstSegment; s < endSeg; s++) {
        const o = s * 6;
        const p0 = projectWorldToScreen(segs[o]!, segs[o + 1]!, segs[o + 2]!, pv, vpW, vpH);
        const p1 = projectWorldToScreen(segs[o + 3]!, segs[o + 4]!, segs[o + 5]!, pv, vpW, vpH);
        if (!p0.visible || !p1.visible) continue;
        const { distPx, t } = distToSegment2D(ctx.screenX, ctx.screenY, p0.sx, p0.sy, p1.sx, p1.sy);
        if (distPx > EDGE_SNAP_PX) continue;

        const wx = segs[o]! + t * (segs[o + 3]! - segs[o]!);
        const wy = segs[o + 1]! + t * (segs[o + 4]! - segs[o + 1]!);
        const wz = segs[o + 2]! + t * (segs[o + 5]! - segs[o + 2]!);
        const depthMm = Math.hypot(wx - ox, wy - oy, wz - oz);
        if (depthMm > occlusionDepthMm + depthBias) continue;

        if (!bestEdge || distPx < bestEdge.screenDistPx) {
          bestEdge = {
            tier: 3,
            category: 'SolidEdge',
            handle: slot.handle,
            ownerHandle: ownerEnt?.handle,
            objectId: ownerEnt?.objectId,
            label: `${ownerEnt?.handle ?? 'Body'} › Edge ${slot.handle} (${slot.lengthMm.toFixed(1)} mm)`,
            pointWorld: [wx, wy, wz],
            screenDistPx: distPx,
            rayDepthMm: depthMm,
            edgeSlotIndex: eIdx,
          };
        }
      }
    }
    return bestEdge;
  }

  private pickBrepFaceBvh(ctx: PickQueryContext, ray: THREE.Ray): PickedSceneEntity | null {
    const brep = ctx.meshBuilder.currentBrep;
    const bMesh = ctx.meshBuilder.brepMesh;
    if (!brep || !bMesh?.geometry.boundsTree) return null;

    if (ctx.hiddenHandles.size === 0) {
      const hit = bMesh.geometry.boundsTree.raycastFirst(ray, THREE.DoubleSide);
      if (!hit || hit.faceIndex == null) return null;
      const slotIdx = brep.triToFaceSlot[hit.faceIndex];
      return slotIdx !== undefined
        ? buildBrepFacePickResult(brep, slotIdx, [hit.point.x, hit.point.y, hit.point.z], hit.distance, ctx.hiddenHandles)
        : null;
    }

    const hits = bMesh.geometry.boundsTree.raycast(ray, THREE.DoubleSide);
    hits.sort((a, b) => a.distance - b.distance);
    for (const h of hits) {
      if (h.faceIndex == null) continue;
      const slotIdx = brep.triToFaceSlot[h.faceIndex];
      if (slotIdx === undefined) continue;
      const built = buildBrepFacePickResult(brep, slotIdx, [h.point.x, h.point.y, h.point.z], h.distance, ctx.hiddenHandles);
      if (built) return built;
    }
    return null;
  }

  private pickSketchProfile(ctx: PickQueryContext, ray: THREE.Ray): PickedSceneEntity | null {
    const sk2d = ctx.meshBuilder.currentSk2d;
    if (!sk2d || sk2d.profiles.length === 0) return null;
    const verts = sk2d.profileVertices;
    const idx = sk2d.profileIndices;
    const vA = new THREE.Vector3(), vB = new THREE.Vector3(), vC = new THREE.Vector3(), hitPt = new THREE.Vector3();
    let best: PickedSceneEntity | null = null;

    const allowConsumed = (ctx.mask & SelectionCategoryMask.SolidBody) === 0;
    for (const prof of sk2d.profiles) {
      const hdr = sk2d.sketches.find((s) => s.sketchId === prof.sketchId);
      if (!hdr || (hdr.isConsumed && !allowConsumed) || ctx.hiddenHandles.has(`Sketch_${prof.sketchId}`)) continue;
      const endTri = prof.firstTri + prof.triCount;
      for (let t = prof.firstTri; t < endTri; t++) {
        const i0 = idx[t * 3]! * 3, i1 = idx[t * 3 + 1]! * 3, i2 = idx[t * 3 + 2]! * 3;
        vA.set(verts[i0]!, verts[i0 + 1]!, verts[i0 + 2]!);
        vB.set(verts[i1]!, verts[i1 + 1]!, verts[i1 + 2]!);
        vC.set(verts[i2]!, verts[i2 + 1]!, verts[i2 + 2]!);
        if (ray.intersectTriangle(vA, vB, vC, false, hitPt)) {
          const d = ray.origin.distanceTo(hitPt);
          if (!best || d < best.rayDepthMm) {
            best = {
              tier: 4,
              category: 'SketchProfile',
              handle: `Sketch_${prof.sketchId}:Profile_${prof.profileIndex}`,
              objectId: prof.sketchId,
              subId: prof.profileIndex,
              label: `${hdr.name} › Closed Profile #${prof.profileIndex + 1}`,
              pointWorld: [hitPt.x, hitPt.y, hitPt.z],
              normalWorld: hdr.normal,
              screenDistPx: 0,
              rayDepthMm: d,
            };
          }
        }
      }
    }
    return best;
  }

  private pickDatumPlane(ctx: PickQueryContext, ray: THREE.Ray): PickedSceneEntity | null {
    const datm = ctx.meshBuilder.currentDatm;
    if (!datm) return null;
    let best: PickedSceneEntity | null = null;
    const hit = new THREE.Vector3();

    for (const pl of datm.planes) {
      const handle = `DatumPlane_${pl.planeId}`;
      if (!pl.isVisible || ctx.hiddenHandles.has(handle) || (pl.isDefault && ctx.hiddenHandles.has('DEFAULT_PLANES'))) continue;
      const n = new THREE.Vector3(...pl.normal);
      const o = new THREE.Vector3(...pl.origin);
      if (!ray.intersectPlane(new THREE.Plane().setFromNormalAndCoplanarPoint(n, o), hit)) continue;
      const rel = hit.clone().sub(o);
      const ext = pl.isDefault ? 65 : Math.max(60, pl.halfExtentMm);
      if (Math.abs(rel.dot(new THREE.Vector3(...pl.uAxis))) <= ext && Math.abs(rel.dot(new THREE.Vector3(...pl.vAxis))) <= ext) {
        const d = ray.origin.distanceTo(hit);
        if (!best || d < best.rayDepthMm) {
          best = {
            tier: 4,
            category: 'DatumPlane',
            handle,
            objectId: pl.planeId,
            label: `Reference Plane › ${pl.name}`,
            pointWorld: [hit.x, hit.y, hit.z],
            normalWorld: pl.normal,
            screenDistPx: 0,
            rayDepthMm: d,
          };
        }
      }
    }
    return best;
  }

  private pickStlSurfaceBvh(ctx: PickQueryContext, ray: THREE.Ray): PickedSceneEntity | null {
    const sMesh = ctx.meshBuilder.stlLodMesh;
    if (!sMesh || !sMesh.visible || !sMesh.geometry.boundsTree) return null;

    this.invScanMat.copy(sMesh.matrixWorld).invert();
    this.localRay.copy(ray).applyMatrix4(this.invScanMat);
    const hit = sMesh.geometry.boundsTree.raycastFirst(this.localRay, THREE.DoubleSide);
    if (!hit) return null;

    const worldPt = hit.point.clone().applyMatrix4(sMesh.matrixWorld);
    const nrmMat = new THREE.Matrix3().getNormalMatrix(sMesh.matrixWorld);
    const worldN = (hit.face?.normal ? hit.face.normal.clone() : new THREE.Vector3(0, 1, 0)).applyMatrix3(nrmMat).normalize();

    return {
      tier: 5,
      category: 'StlSurface',
      handle: 'SCAN_ROOT',
      label: `STL Scan Surface (${worldPt.x.toFixed(1)}, ${worldPt.y.toFixed(1)}, ${worldPt.z.toFixed(1)} mm)`,
      pointWorld: [worldPt.x, worldPt.y, worldPt.z],
      normalWorld: [worldN.x, worldN.y, worldN.z],
      screenDistPx: 0,
      rayDepthMm: ray.origin.distanceTo(worldPt),
    };
  }
}
