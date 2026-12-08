// apps/web-lite/src/viewport/TcmsMeshBuilder.ts
// Zero-Copy 6-Layer TCMS v1 BufferGeometry Builder, MeshBVH Indexer, Multi-Material Groups & Zero-Leak Disposal (<= 450 lines).

import * as THREE from 'three';
import { MeshBVH, type MeshBVHOptions } from 'three-mesh-bvh';
import { LineMaterial } from 'three/examples/jsm/lines/LineMaterial.js';
import { LineSegments2 } from 'three/examples/jsm/lines/LineSegments2.js';
import { LineSegmentsGeometry } from 'three/examples/jsm/lines/LineSegmentsGeometry.js';
import {
  computeBrepDrawGroups,
  TcmsFlags,
  type DecodedBedgBlock,
  type DecodedBrepBlock,
  type DecodedDatmBlock,
  type DecodedGpreBlock,
  type DecodedSk2dBlock,
  type DecodedSlodBlock,
  type DecodedTcmsPacket,
} from '../protocol/TcmsDecoder';
import {
  buildEdgeSlotBounds,
  disposeObject3DTree,
  populateBedgLayerGroup,
  populateDatumLayerGroup,
  populateSketchLayerGroup,
  type BufferGeometryWithBvh,
} from './TcmsOverlayMeshBuilder';

export { buildEdgeSlotBounds, type BufferGeometryWithBvh };

export class TcmsMeshBuilder {
  readonly brepGroup = new THREE.Group();
  readonly bedgGroup = new THREE.Group();
  readonly ghostGroup = new THREE.Group();
  readonly sketchGroup = new THREE.Group();
  readonly datumGroup = new THREE.Group();
  readonly scanGroup = new THREE.Group();
  readonly highlightGroup = new THREE.Group();

  brepMesh: THREE.Mesh<BufferGeometryWithBvh, THREE.Material[]> | null = null;
  stlLodMesh: THREE.Mesh<BufferGeometryWithBvh, THREE.MeshStandardMaterial> | null = null;
  currentBrep: DecodedBrepBlock | null = null;
  currentBedg: DecodedBedgBlock | null = null;
  currentGpre: DecodedGpreBlock | null = null;
  currentSk2d: DecodedSk2dBlock | null = null;
  currentDatm: DecodedDatmBlock | null = null;
  currentSlod: DecodedSlodBlock | null = null;
  edgeSlotBounds: Float32Array = new Float32Array(0);

  private readonly resolution = new THREE.Vector2(1280, 720);
  private readonly opaqueCadMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    metalness: 0.24,
    roughness: 0.42,
    polygonOffset: true,
    polygonOffsetFactor: 1.0,
    polygonOffsetUnits: 1.0,
    side: THREE.DoubleSide,
  });
  private readonly ghostSupersededMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    metalness: 0.15,
    roughness: 0.55,
    transparent: true,
    opacity: 0.18,
    depthWrite: false,
    polygonOffset: true,
    polygonOffsetFactor: 1.0,
    polygonOffsetUnits: 1.0,
    side: THREE.DoubleSide,
  });
  private readonly ghostPreviewMat = new THREE.MeshStandardMaterial({
    vertexColors: true,
    metalness: 0.18,
    roughness: 0.38,
    transparent: true,
    opacity: 0.58,
    depthWrite: false,
    side: THREE.DoubleSide,
  });
  private readonly stlScanMat = new THREE.MeshStandardMaterial({
    color: 0x8b5cf6,
    metalness: 0.08,
    roughness: 0.68,
    transparent: true,
    opacity: 0.72,
    side: THREE.DoubleSide,
  });
  private readonly bedgMat = new LineMaterial({
    color: 0x0f172a,
    linewidth: 1.35,
    worldUnits: false,
    resolution: this.resolution,
  });
  private readonly sheetBendUpMat = new LineMaterial({
    color: 0x16a34a,
    linewidth: 2.1,
    worldUnits: false,
    resolution: this.resolution,
  });
  private readonly sheetBendDownMat = new LineMaterial({
    color: 0xf59e0b,
    linewidth: 2.1,
    worldUnits: false,
    resolution: this.resolution,
  });
  private readonly sheetEtchMat = new LineMaterial({
    color: 0xc026d3,
    linewidth: 2.0,
    worldUnits: false,
    resolution: this.resolution,
  });
  private readonly ghostEdgeMat = new LineMaterial({
    color: 0x38bdf8,
    linewidth: 1.65,
    worldUnits: false,
    transparent: true,
    opacity: 0.88,
    resolution: this.resolution,
  });
  private readonly liveSectionMat = new LineMaterial({
    color: 0xf97316,
    linewidth: 2.2,
    worldUnits: false,
    resolution: this.resolution,
  });
  private readonly faceHoverMat = new THREE.MeshBasicMaterial({
    color: 0xff8c00,
    transparent: true,
    opacity: 0.34,
    depthWrite: false,
    polygonOffset: true,
    polygonOffsetFactor: -1.0,
    polygonOffsetUnits: -1.0,
    side: THREE.DoubleSide,
  });
  private readonly faceSelectMat = new THREE.MeshBasicMaterial({
    color: 0x0095ff,
    transparent: true,
    opacity: 0.42,
    depthWrite: false,
    polygonOffset: true,
    polygonOffsetFactor: -1.5,
    polygonOffsetUnits: -1.5,
    side: THREE.DoubleSide,
  });
  private readonly edgeHoverMat = new LineMaterial({
    color: 0xff8c00,
    linewidth: 3.4,
    worldUnits: false,
    depthTest: false,
    resolution: this.resolution,
  });
  private readonly edgeSelectMat = new LineMaterial({
    color: 0x0095ff,
    linewidth: 3.8,
    worldUnits: false,
    depthTest: false,
    resolution: this.resolution,
  });
  private readonly sharedSketchMats = {
    lineMat: new LineMaterial({ vertexColors: true, linewidth: 2.1, worldUnits: false, resolution: this.resolution }),
    profileMat: new THREE.MeshBasicMaterial({ color: 0x38bdf8, transparent: true, opacity: 0.22, side: THREE.DoubleSide, depthWrite: false }),
    pointsMat: new THREE.PointsMaterial({ size: 6.5, sizeAttenuation: false, vertexColors: true, depthTest: false }),
  };

  private faceHoverMesh: THREE.Mesh | null = null;
  private faceSelectMesh: THREE.Mesh | null = null;
  private edgeHoverLine: LineSegments2 | null = null;
  private edgeSelectLine: LineSegments2 | null = null;
  private surfaceMat: THREE.Material = this.opaqueCadMat;

  setSurfaceMaterial(mat: THREE.Material | null): void {
    this.surfaceMat = mat ?? this.opaqueCadMat;
    if (this.brepMesh) this.brepMesh.material[2] = this.surfaceMat;
  }

  updateResolution(widthPx: number, heightPx: number): void {
    this.resolution.set(Math.max(1, widthPx), Math.max(1, heightPx));
  }

  setThemeColors(darkSky: boolean): void {
    this.bedgMat.color.setHex(darkSky ? 0x0b1120 : 0x1e293b);
    this.stlScanMat.color.setHex(darkSky ? 0x9b6ef3 : 0x8b5cf6);
  }

  setStlOpacity(opacity: number): void {
    const clamped = Math.max(0.05, Math.min(1.0, opacity));
    this.stlScanMat.opacity = clamped;
    this.stlScanMat.transparent = clamped < 0.995;
    this.stlScanMat.needsUpdate = true;
  }

  setSectionClipPlanes(cadClip: THREE.Plane | null, stlForegroundClip: THREE.Plane | null): void {
    const cadPlanes = cadClip ? [cadClip] : [];
    this.opaqueCadMat.clippingPlanes = cadPlanes;
    this.ghostSupersededMat.clippingPlanes = cadPlanes;
    this.stlScanMat.clippingPlanes = stlForegroundClip ? [stlForegroundClip] : [];
  }

  applyPacket(pkt: DecodedTcmsPacket, hiddenHandles: ReadonlySet<string>, clearSlodIfAbsent = false): void {
    const isSk2dOnlyDrag =
      (pkt.flags & TcmsFlags.HasSk2d) !== 0 &&
      (pkt.flags & (TcmsFlags.HasBrep | TcmsFlags.HasBedg | TcmsFlags.HasDatm | TcmsFlags.HasSlod | TcmsFlags.HasGhost)) === 0;

    if (isSk2dOnlyDrag) {
      this.currentSk2d = pkt.sk2d;
      populateSketchLayerGroup(this.sketchGroup, pkt.sk2d, hiddenHandles, this.sharedSketchMats);
      return;
    }

    if ((pkt.flags & TcmsFlags.HasBrep) !== 0) {
      this.rebuildBrepAndHighlightLayers(pkt.brep, pkt.gpre, hiddenHandles);
    }
    if ((pkt.flags & TcmsFlags.HasBedg) !== 0) {
      this.rebuildBedgLayer(pkt.bedg, pkt.brep, hiddenHandles);
    }
    this.rebuildGhostLayer((pkt.flags & TcmsFlags.HasGhost) !== 0 ? pkt.gpre : null);
    if ((pkt.flags & TcmsFlags.HasSk2d) !== 0) {
      this.currentSk2d = pkt.sk2d;
      populateSketchLayerGroup(this.sketchGroup, pkt.sk2d, hiddenHandles, this.sharedSketchMats);
    }
    if ((pkt.flags & TcmsFlags.HasDatm) !== 0) {
      this.currentDatm = pkt.datm;
      populateDatumLayerGroup(this.datumGroup, pkt.datm, hiddenHandles, this.liveSectionMat);
    }
    if ((pkt.flags & TcmsFlags.HasSlod) !== 0) {
      this.rebuildScanLayer(pkt.slod, hiddenHandles);
    } else if (clearSlodIfAbsent) {
      this.rebuildScanLayer(null, hiddenHandles);
    }
  }

  applyVisibilityMask(hiddenHandles: ReadonlySet<string>): void {
    if (this.brepMesh && this.currentBrep) {
      const geo = this.brepMesh.geometry;
      geo.clearGroups();
      for (const g of computeBrepDrawGroups(this.currentBrep, this.currentGpre, hiddenHandles)) {
        geo.addGroup(g.startIndex, g.indexCount, g.materialIndex);
      }
    }
    if (this.currentBedg) {
      this.rebuildBedgLayer(this.currentBedg, this.currentBrep, hiddenHandles);
    }
    if (this.stlLodMesh) {
      this.stlLodMesh.visible = !hiddenHandles.has('SCAN_ROOT');
    }
  }

  private rebuildBrepAndHighlightLayers(
    brep: DecodedBrepBlock | null,
    gpre: DecodedGpreBlock | null,
    hiddenHandles: ReadonlySet<string>
  ): void {
    disposeObject3DTree(this.highlightGroup);
    disposeObject3DTree(this.brepGroup);
    this.faceHoverMesh = null;
    this.faceSelectMesh = null;
    this.edgeHoverLine = null;
    this.edgeSelectLine = null;
    this.brepMesh = null;
    this.currentBrep = brep;
    this.currentGpre = gpre;

    if (!brep || brep.triangleCount === 0 || brep.vertexCount === 0) return;

    const geo: BufferGeometryWithBvh = new THREE.BufferGeometry();
    const posAttr = new THREE.BufferAttribute(brep.positions, 3);
    const nrmAttr = new THREE.BufferAttribute(brep.normals, 3);
    const colAttr = new THREE.BufferAttribute(brep.vertexColorsRgb.slice(), 3);
    const idxAttr = new THREE.BufferAttribute(brep.indices, 1);

    geo.setAttribute('position', posAttr);
    geo.setAttribute('normal', nrmAttr);
    geo.setAttribute('color', colAttr);
    geo.setIndex(idxAttr);
    // CRITICAL: indirect=true prevents MeshBVH from sorting brep.indices in place,
    // preserving exact 1:1 alignment with faceSlots[firstTriangle] & triToFaceSlot[faceIndex]!
    geo.boundsTree = new MeshBVH(geo, { indirect: true } as MeshBVHOptions);

    geo.clearGroups();
    for (const g of computeBrepDrawGroups(brep, gpre, hiddenHandles)) {
      geo.addGroup(g.startIndex, g.indexCount, g.materialIndex);
    }

    const mesh = new THREE.Mesh(geo, [this.opaqueCadMat, this.ghostSupersededMat, this.surfaceMat]);
    mesh.frustumCulled = false;
    this.brepMesh = mesh;
    this.brepGroup.add(mesh);

    const makeSharedFaceOverlay = (mat: THREE.Material): THREE.Mesh => {
      const hGeo = new THREE.BufferGeometry();
      hGeo.setAttribute('position', posAttr);
      hGeo.setAttribute('normal', nrmAttr);
      hGeo.setIndex(idxAttr);
      hGeo.setDrawRange(0, 0);
      const m = new THREE.Mesh(hGeo, mat);
      m.visible = false;
      m.frustumCulled = false;
      m.userData.sharedBrepAttributes = true;
      this.highlightGroup.add(m);
      return m;
    };
    this.faceHoverMesh = makeSharedFaceOverlay(this.faceHoverMat);
    this.faceSelectMesh = makeSharedFaceOverlay(this.faceSelectMat);
  }

  private rebuildBedgLayer(
    bedg: DecodedBedgBlock | null,
    brep: DecodedBrepBlock | null,
    hiddenHandles: ReadonlySet<string>
  ): void {
    disposeObject3DTree(this.bedgGroup);
    this.currentBedg = bedg;
    if (!bedg || bedg.segmentCount === 0) {
      this.edgeSlotBounds = new Float32Array(0);
      return;
    }
    this.edgeSlotBounds = buildEdgeSlotBounds(bedg);
    populateBedgLayerGroup(
      this.bedgGroup,
      bedg,
      brep,
      hiddenHandles,
      {
        solidMat: this.bedgMat,
        bendUpMat: this.sheetBendUpMat,
        bendDownMat: this.sheetBendDownMat,
        etchMat: this.sheetEtchMat,
      },
      0
    );
  }

  private rebuildGhostLayer(gpre: DecodedGpreBlock | null): void {
    disposeObject3DTree(this.ghostGroup);
    this.currentGpre = gpre;
    if (!gpre || gpre.brep.triangleCount === 0) return;

    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(gpre.brep.positions, 3));
    geo.setAttribute('normal', new THREE.BufferAttribute(gpre.brep.normals, 3));
    geo.setAttribute('color', new THREE.BufferAttribute(gpre.brep.vertexColorsRgb, 3));
    geo.setIndex(new THREE.BufferAttribute(gpre.brep.indices, 1));
    const gMesh = new THREE.Mesh(geo, this.ghostPreviewMat);
    gMesh.renderOrder = 4;
    this.ghostGroup.add(gMesh);

    if (gpre.bedg.segmentCount > 0) {
      populateBedgLayerGroup(
        this.ghostGroup,
        gpre.bedg,
        gpre.brep,
        new Set<string>(),
        {
          solidMat: this.ghostEdgeMat,
          bendUpMat: this.sheetBendUpMat,
          bendDownMat: this.sheetBendDownMat,
          etchMat: this.sheetEtchMat,
        },
        5
      );
    }
  }

  private rebuildScanLayer(slod: DecodedSlodBlock | null, hiddenHandles: ReadonlySet<string>): void {
    disposeObject3DTree(this.scanGroup);
    this.stlLodMesh = null;
    this.currentSlod = slod;
    if (!slod || slod.lodTriangleCount === 0 || slod.lodVertexCount === 0) return;

    const geo: BufferGeometryWithBvh = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(slod.positions, 3));
    geo.setAttribute('normal', new THREE.BufferAttribute(slod.normals, 3));
    geo.setIndex(new THREE.BufferAttribute(slod.indices, 1));
    geo.boundsTree = new MeshBVH(geo, { indirect: true } as MeshBVHOptions);

    const mesh = new THREE.Mesh(geo, this.stlScanMat);
    mesh.matrixAutoUpdate = false;
    mesh.matrix.fromArray(slod.scanTransformColMajor4x4);
    mesh.updateMatrixWorld(true);
    mesh.visible = !hiddenHandles.has('SCAN_ROOT');
    this.stlLodMesh = mesh;
    this.scanGroup.add(mesh);
  }

  updateHoverAndSelectionHighlight(
    hoverFaceSlot: number | null,
    selectFaceSlot: number | null,
    hoverEdgeSlot: number | null,
    selectEdgeSlot: number | null
  ): void {
    const applyFaceRange = (mesh: THREE.Mesh | null, slotIdx: number | null) => {
      if (!mesh || !this.currentBrep || slotIdx === null || slotIdx < 0) {
        if (mesh) mesh.visible = false;
        return;
      }
      const fs = this.currentBrep.faceSlots[slotIdx];
      if (!fs || fs.triangleCount === 0) {
        mesh.visible = false;
        return;
      }
      mesh.geometry.setDrawRange(fs.firstTriangle * 3, fs.triangleCount * 3);
      mesh.visible = true;
    };
    applyFaceRange(this.faceHoverMesh, hoverFaceSlot);
    applyFaceRange(this.faceSelectMesh, selectFaceSlot);

    const updateEdgeOverlay = (existing: LineSegments2 | null, slotIdx: number | null, mat: LineMaterial) => {
      if (existing) {
        this.highlightGroup.remove(existing);
        existing.geometry.dispose();
      }
      if (!this.currentBedg || slotIdx === null || slotIdx < 0) return null;
      const es = this.currentBedg.edgeSlots[slotIdx];
      if (!es || es.segmentCount === 0) return null;
      const sub = this.currentBedg.segmentPositions.subarray(
        es.firstSegment * 6,
        (es.firstSegment + es.segmentCount) * 6
      );
      const lGeo = new LineSegmentsGeometry();
      lGeo.setPositions(sub);
      const line = new LineSegments2(lGeo, mat);
      line.renderOrder = 9;
      this.highlightGroup.add(line);
      return line;
    };
    this.edgeHoverLine = updateEdgeOverlay(this.edgeHoverLine, hoverEdgeSlot, this.edgeHoverMat);
    this.edgeSelectLine = updateEdgeOverlay(this.edgeSelectLine, selectEdgeSlot, this.edgeSelectMat);
  }

  disposeAll(): void {
    for (const g of [
      this.highlightGroup,
      this.brepGroup,
      this.bedgGroup,
      this.ghostGroup,
      this.sketchGroup,
      this.datumGroup,
      this.scanGroup,
    ]) {
      disposeObject3DTree(g);
    }
  }
}
