// apps/web-lite/src/viewport/TcmsOverlayMeshBuilder.ts
// Disposal, Edge-AABB, SK2D & DATM Overlay Layer Builders for TcmsMeshBuilder (<= 450 lines).

import * as THREE from 'three';
import type { MeshBVH } from 'three-mesh-bvh';
import { LineMaterial } from 'three/examples/jsm/lines/LineMaterial.js';
import { LineSegments2 } from 'three/examples/jsm/lines/LineSegments2.js';
import { LineSegmentsGeometry } from 'three/examples/jsm/lines/LineSegmentsGeometry.js';
import type {
  DecodedBedgBlock,
  DecodedBrepBlock,
  DecodedDatmBlock,
  DecodedSk2dBlock,
} from '../protocol/TcmsDecoder';

export type BufferGeometryWithBvh = THREE.BufferGeometry & {
  boundsTree?: MeshBVH;
  disposeBoundsTree?: () => void;
};

export function disposeObject3DTree(root: THREE.Object3D): void {
  const toRemove = [...root.children];
  for (const child of toRemove) {
    disposeObject3DTree(child);
    root.remove(child);
  }
  const maybeMesh = root as THREE.Mesh & { geometry?: BufferGeometryWithBvh };
  if (maybeMesh.geometry) {
    if (maybeMesh.userData.sharedBrepAttributes) {
      maybeMesh.geometry.deleteAttribute('position');
      maybeMesh.geometry.deleteAttribute('normal');
      maybeMesh.geometry.setIndex(null);
    }
    maybeMesh.geometry.boundsTree = undefined;
    maybeMesh.geometry.dispose();
  }
}

export function buildEdgeSlotBounds(bedg: DecodedBedgBlock): Float32Array {
  const bounds = new Float32Array(bedg.edgeSlotCount * 6);
  const segs = bedg.segmentPositions;
  for (let i = 0; i < bedg.edgeSlotCount; i++) {
    const slot = bedg.edgeSlots[i]!;
    let minX = Infinity, minY = Infinity, minZ = Infinity;
    let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
    const endSeg = slot.firstSegment + slot.segmentCount;
    for (let s = slot.firstSegment; s < endSeg; s++) {
      const o = s * 6;
      for (let p = 0; p < 6; p += 3) {
        const x = segs[o + p]!;
        const y = segs[o + p + 1]!;
        const z = segs[o + p + 2]!;
        if (x < minX) minX = x;
        if (y < minY) minY = y;
        if (z < minZ) minZ = z;
        if (x > maxX) maxX = x;
        if (y > maxY) maxY = y;
        if (z > maxZ) maxZ = z;
      }
    }
    const bOff = i * 6;
    bounds[bOff] = minX;
    bounds[bOff + 1] = minY;
    bounds[bOff + 2] = minZ;
    bounds[bOff + 3] = maxX;
    bounds[bOff + 4] = maxY;
    bounds[bOff + 5] = maxZ;
  }
  return bounds;
}

export interface SharedBedgMaterials {
  readonly solidMat: LineMaterial;
  readonly bendUpMat: LineMaterial;
  readonly bendDownMat: LineMaterial;
  readonly etchMat: LineMaterial;
  readonly surfaceCreaseMat?: LineMaterial;
  readonly surfaceKeepOutMat?: LineMaterial;
  readonly surfaceHeatmapMat?: LineMaterial;
  readonly surface3dCurveMat?: LineMaterial;
}

const surfOverlayRes = new THREE.Vector2(1280, 720);
const defaultSurfCreaseMat = new LineMaterial({ color: 0xa855f7, linewidth: 2.2, worldUnits: false, resolution: surfOverlayRes });
const defaultSurfKeepOutMat = new LineMaterial({ color: 0xef4444, linewidth: 2.0, worldUnits: false, resolution: surfOverlayRes });
const defaultSurfHeatmapMat = new LineMaterial({ color: 0x14b8a6, linewidth: 1.9, worldUnits: false, resolution: surfOverlayRes });
const defaultSurf3dCurveMat = new LineMaterial({ color: 0x06b6d4, linewidth: 2.5, worldUnits: false, resolution: surfOverlayRes });

export function populateBedgLayerGroup(
  targetGroup: THREE.Group,
  bedg: DecodedBedgBlock | null,
  brep: DecodedBrepBlock | null,
  hiddenHandles: ReadonlySet<string>,
  mats: SharedBedgMaterials,
  baseRenderOrder = 0
): void {
  if (!bedg || bedg.segmentCount === 0) return;
  if (mats.solidMat.resolution) surfOverlayRes.copy(mats.solidMat.resolution);

  const solidFloats: number[] = [];
  const bendUpFloats: number[] = [];
  const bendDownFloats: number[] = [];
  const etchFloats: number[] = [];
  const surfCreaseFloats: number[] = [];
  const surfKeepOutFloats: number[] = [];
  const surfHeatmapFloats: number[] = [];
  const surf3dCurveFloats: number[] = [];

  for (const slot of bedg.edgeSlots) {
    if (hiddenHandles.size > 0 && brep) {
      const ent = brep.entities[slot.entityIndex];
      if (ent && hiddenHandles.has(ent.handle)) continue;
    }
    const bucket = slot.isSurface3DCurve
      ? surf3dCurveFloats
      : slot.isSurfaceKeepOut
        ? surfKeepOutFloats
        : slot.isSurfaceCrease
          ? surfCreaseFloats
          : slot.isSurfaceHeatmap
            ? surfHeatmapFloats
            : slot.isSheetEtch
              ? etchFloats
              : slot.isSheetBendUp
                ? bendUpFloats
                : slot.isSheetBendDown
                  ? bendDownFloats
                  : solidFloats;
    const start = slot.firstSegment * 6;
    const end = (slot.firstSegment + slot.segmentCount) * 6;
    for (let k = start; k < end; k++) bucket.push(bedg.segmentPositions[k]!);
  }

  const addBucket = (floats: number[], mat: LineMaterial, kind: string, order: number) => {
    if (floats.length < 6) return;
    const lGeo = new LineSegmentsGeometry();
    lGeo.setPositions(new Float32Array(floats));
    const lines = new LineSegments2(lGeo, mat);
    lines.frustumCulled = false;
    lines.renderOrder = order;
    lines.userData.bedgBucket = kind;
    targetGroup.add(lines);
  };

  addBucket(solidFloats, mats.solidMat, 'solid', baseRenderOrder);
  addBucket(bendUpFloats, mats.bendUpMat, 'bend_up', baseRenderOrder + 3);
  addBucket(bendDownFloats, mats.bendDownMat, 'bend_down', baseRenderOrder + 3);
  addBucket(etchFloats, mats.etchMat, 'etch', baseRenderOrder + 3);
  addBucket(surfCreaseFloats, mats.surfaceCreaseMat ?? defaultSurfCreaseMat, 'surf_crease', baseRenderOrder + 4);
  addBucket(surfKeepOutFloats, mats.surfaceKeepOutMat ?? defaultSurfKeepOutMat, 'surf_keepout', baseRenderOrder + 4);
  addBucket(surfHeatmapFloats, mats.surfaceHeatmapMat ?? defaultSurfHeatmapMat, 'surf_heatmap', baseRenderOrder + 4);
  addBucket(surf3dCurveFloats, mats.surface3dCurveMat ?? defaultSurf3dCurveMat, 'surf_3d_curve', baseRenderOrder + 5);
}

export interface SharedSketchMaterials {
  readonly lineMat: LineMaterial;
  readonly profileMat: THREE.MeshBasicMaterial;
  readonly pointsMat: THREE.PointsMaterial;
}

export function populateSketchLayerGroup(
  sketchGroup: THREE.Group,
  sk2d: DecodedSk2dBlock | null,
  hiddenHandles: ReadonlySet<string>,
  mats: SharedSketchMaterials
): void {
  disposeObject3DTree(sketchGroup);
  if (!sk2d || sk2d.sketches.length === 0) return;

  const hiddenSkIds = new Set<number>();
  for (const sh of sk2d.sketches) {
    if (hiddenHandles.has(`Sketch_${sh.sketchId}`) || sh.isConsumed) {
      hiddenSkIds.add(sh.sketchId);
    }
  }

  if (sk2d.segmentPositions.length >= 6) {
    const segColors = new Float32Array(sk2d.segmentPositions.length);
    for (const ent of sk2d.entities) {
      if (hiddenSkIds.has(ent.sketchId)) continue;
      const [r, g, b] = ent.colorRgba;
      const start = ent.firstSegment * 6;
      const end = (ent.firstSegment + ent.segmentCount) * 6;
      for (let k = start; k < end; k += 3) {
        segColors[k] = r;
        segColors[k + 1] = g;
        segColors[k + 2] = b;
      }
    }
    const lGeo = new LineSegmentsGeometry();
    lGeo.setPositions(sk2d.segmentPositions);
    lGeo.setColors(segColors);
    const sLines = new LineSegments2(lGeo, mats.lineMat);
    sLines.renderOrder = 6;
    sketchGroup.add(sLines);
  }

  if (sk2d.profileIndices.length >= 3 && sk2d.profileVertices.length >= 9) {
    const pGeo = new THREE.BufferGeometry();
    pGeo.setAttribute('position', new THREE.BufferAttribute(sk2d.profileVertices, 3));
    pGeo.setIndex(new THREE.BufferAttribute(sk2d.profileIndices, 1));
    const pMesh = new THREE.Mesh(pGeo, mats.profileMat);
    pMesh.renderOrder = 5;
    sketchGroup.add(pMesh);
  }

  if (sk2d.points.length > 0) {
    const ptsPos = new Float32Array(sk2d.points.length * 3);
    const ptsCol = new Float32Array(sk2d.points.length * 3);
    for (let i = 0; i < sk2d.points.length; i++) {
      const pt = sk2d.points[i]!;
      ptsPos[i * 3] = pt.worldPos[0];
      ptsPos[i * 3 + 1] = pt.worldPos[1];
      ptsPos[i * 3 + 2] = pt.worldPos[2];
      const isOrigin = pt.pointEntityId === 0;
      ptsCol[i * 3] = isOrigin ? 0.94 : 0.15;
      ptsCol[i * 3 + 1] = isOrigin ? 0.22 : 0.39;
      ptsCol[i * 3 + 2] = isOrigin ? 0.27 : 0.92;
    }
    const ptGeo = new THREE.BufferGeometry();
    ptGeo.setAttribute('position', new THREE.BufferAttribute(ptsPos, 3));
    ptGeo.setAttribute('color', new THREE.BufferAttribute(ptsCol, 3));
    const ptsObj = new THREE.Points(ptGeo, mats.pointsMat);
    ptsObj.renderOrder = 8;
    sketchGroup.add(ptsObj);
  }
}

export function populateDatumLayerGroup(
  datumGroup: THREE.Group,
  datm: DecodedDatmBlock | null,
  hiddenHandles: ReadonlySet<string>,
  liveSectionMat: LineMaterial
): void {
  disposeObject3DTree(datumGroup);
  if (!datm) return;

  for (const pl of datm.planes) {
    const handle = `DatumPlane_${pl.planeId}`;
    if (!pl.isVisible || hiddenHandles.has(handle) || (pl.isDefault && hiddenHandles.has('DEFAULT_PLANES'))) continue;
    const ext = pl.isDefault ? 65 : Math.max(60, pl.halfExtentMm);
    const o = new THREE.Vector3(...pl.origin);
    const u = new THREE.Vector3(...pl.uAxis).multiplyScalar(ext);
    const v = new THREE.Vector3(...pl.vAxis).multiplyScalar(ext);
    const c0 = o.clone().sub(u).sub(v);
    const c1 = o.clone().add(u).sub(v);
    const c2 = o.clone().add(u).add(v);
    const c3 = o.clone().sub(u).add(v);

    const qGeo = new THREE.BufferGeometry();
    qGeo.setAttribute(
      'position',
      new THREE.Float32BufferAttribute([c0.x, c0.y, c0.z, c1.x, c1.y, c1.z, c2.x, c2.y, c2.z, c3.x, c3.y, c3.z], 3)
    );
    qGeo.setIndex([0, 1, 2, 0, 2, 3]);
    const qMat = new THREE.MeshBasicMaterial({
      color: pl.isDefault ? 0x64748b : 0xf59e0b,
      transparent: true,
      opacity: pl.isDefault ? 0.06 : 0.14,
      side: THREE.DoubleSide,
      depthWrite: false,
    });
    const quad = new THREE.Mesh(qGeo, qMat);
    quad.userData.datumPlaneHandle = handle;
    datumGroup.add(quad);

    const borderGeo = new THREE.BufferGeometry().setFromPoints([c0, c1, c2, c3, c0]);
    const borderMat = new THREE.LineBasicMaterial({
      color: pl.isDefault ? 0x94a3b8 : 0xf59e0b,
      transparent: true,
      opacity: pl.isDefault ? 0.35 : 0.78,
    });
    datumGroup.add(new THREE.Line(borderGeo, borderMat));
  }

  for (const da of datm.datumAxes) {
    if (!da.visible) continue;
    const aGeo = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(...da.p1), new THREE.Vector3(...da.p2)]);
    datumGroup.add(new THREE.Line(aGeo, new THREE.LineBasicMaterial({ color: 0x22d3ee })));
  }

  if (datm.liveSectionSegments.length >= 6) {
    const lsGeo = new LineSegmentsGeometry();
    lsGeo.setPositions(datm.liveSectionSegments);
    const lsObj = new LineSegments2(lsGeo, liveSectionMat);
    lsObj.renderOrder = 7;
    datumGroup.add(lsObj);
  }
}
