// apps/web-lite/tests/unit/W4T2_SubDTriadAndShaders.test.ts
// Web-P4 W4-S2 Unit Suite: 5-Stop Heatmap LUT (+ hasTargetScan=false + Surface-only isolation),
// Draft Zone Classification & Singleton Shaders, Ray-Plane Triad Math, MoveVertices L0/L1/L2 Payloads,
// EV Star Detection & Quad Edge Loop Tracing, LOD Soft Warnings & BottomOverlayCoordinator Mutual Exclusion.

import * as THREE from 'three';
import { describe, expect, it } from 'vitest';
import type { SurfaceCagePayload } from '../../src/protocol/DomainExtensionTypes';
import { computeBrepDrawGroups, type DecodedBrepBlock } from '../../src/protocol/TcmsDecoder';
import {
  resolveActiveBottomOverlay,
  type ActiveBottomOverlayKind,
} from '../../src/ui/BottomOverlayCoordinator';
import {
  analyzeCageTopology,
  applySubDCageClickSelection,
  buildSubDLodTransaction,
  buildSubDMoveVerticesTransaction,
  buildTriadDragPlane,
  computeLodSoftWarning,
  computeTriadDragDeltaMm,
  pruneSubDCageSelection,
  resolveSelectedCageVertexIndices,
  traceQuadEdgeLoop,
} from '../../src/viewport/SubDCageTopology';
import { SubDCageOverlay } from '../../src/viewport/SubDCageOverlay';
import {
  applySurfaceHeatmapToBrepMesh,
  buildHeatmapVertexColors,
  classifyDraftZone,
  mapDeviationToRgb,
  restoreSurfaceBrepColors,
  SurfaceInspectionShaders,
} from '../../src/viewport/SurfaceInspectionShaders';
import type { TcmsMeshBuilder } from '../../src/viewport/TcmsMeshBuilder';

function buildGridCage(nx: number, ny: number): SurfaceCagePayload {
  const vertices: [number, number, number][] = [];
  for (let iy = 0; iy <= ny; iy++) {
    for (let ix = 0; ix <= nx; ix++) {
      vertices.push([ix * 20, iy * 20, 0]);
    }
  }
  const faces: number[][] = [];
  const row = nx + 1;
  for (let iy = 0; iy < ny; iy++) {
    for (let ix = 0; ix < nx; ix++) {
      const a = iy * row + ix;
      faces.push([a, a + 1, a + 1 + row, a + row]);
    }
  }
  return {
    ok: true,
    featureId: 7,
    name: 'TestGrid',
    activeEditLevel: 0,
    quadCount: faces.length,
    vertexCount: vertices.length,
    vertices,
    faces,
    edgeCreases: [[0, 1, 8.0], [1, 2, 8.0]],
    pinnedVertices: [0],
    faceRegions: new Array(faces.length).fill(0),
  };
}

function buildClosedCubeCage(): SurfaceCagePayload {
  return {
    ok: true,
    featureId: 8,
    name: 'ClosedCube',
    activeEditLevel: 0,
    quadCount: 6,
    vertexCount: 8,
    vertices: [
      [0, 0, 0], [10, 0, 0], [10, 10, 0], [0, 10, 0],
      [0, 0, 10], [10, 0, 10], [10, 10, 10], [0, 10, 10],
    ],
    faces: [
      [0, 3, 2, 1], [4, 5, 6, 7],
      [0, 1, 5, 4], [2, 3, 7, 6],
      [1, 2, 6, 5], [3, 0, 4, 7],
    ],
    edgeCreases: [],
    pinnedVertices: [],
    faceRegions: [0, 0, 0, 0, 0, 0],
  };
}

function buildMockBrepMeshBuilder(): TcmsMeshBuilder {
  // Entity 0 = Solid B1 (verts 0..2), Entity 1 = Surface B2 (verts 3..5)
  const positions = new Float32Array([
    0, 0, 0, 10, 0, 0, 0, 10, 0,       // Solid B1
    100, 0, 0, 110, 0, 0, 100, 10, 0,  // Surface B2
  ]);
  const normals = new Float32Array([
    0, 0, 1, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 0, 0, 1, 0, 0, 1,
  ]);
  const indices = new Uint32Array([0, 1, 2, 3, 4, 5]);
  const vertexColorsRgb = new Float32Array([
    0.7, 0.7, 0.7, 0.7, 0.7, 0.7, 0.7, 0.7, 0.7,
    0.3, 0.5, 0.8, 0.3, 0.5, 0.8, 0.3, 0.5, 0.8,
  ]);
  const brep: DecodedBrepBlock = {
    entityCount: 2,
    faceSlotCount: 2,
    vertexCount: 6,
    triangleCount: 2,
    linearDeflectionMm: 0.2,
    angularDeflectionRad: 0.3,
    entities: [
      {
        handle: 'B1', name: 'SolidBracket', entityFlags: 0, isTubeMember: false,
        isSheetMetal: false, isSurfaceSubD: false, isSurfaceShell: false,
        hasClampViolation: false, isGhost: false, isCutGhost: false,
        objectId: 1, firstFaceSlot: 0, faceSlotCount: 1,
      },
      {
        handle: 'B2', name: 'FairingSubD', entityFlags: 32, isTubeMember: false,
        isSheetMetal: false, isSurfaceSubD: true, isSurfaceShell: false,
        hasClampViolation: false, isGhost: false, isCutGhost: false,
        objectId: 2, firstFaceSlot: 1, faceSlotCount: 1,
      },
    ],
    faceSlots: [
      { handle: 'B1.F1', entityIndex: 0, surfTypeEnum: 0, topoRoleEnum: 0, firstTriangle: 0, triangleCount: 1, rgba8Color: 0, colorRgba: [0.7, 0.7, 0.7, 1] },
      { handle: 'B2.F1', entityIndex: 1, surfTypeEnum: 5, topoRoleEnum: 0, firstTriangle: 1, triangleCount: 1, rgba8Color: 0, colorRgba: [0.3, 0.5, 0.8, 1] },
    ],
    positions,
    normals,
    indices,
    triToFaceSlot: new Uint32Array([0, 1]),
    vertexColorsRgb,
  };
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  geo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  geo.setAttribute('color', new THREE.BufferAttribute(vertexColorsRgb.slice(), 3));
  geo.setIndex(new THREE.BufferAttribute(indices, 1));
  const mesh = new THREE.Mesh(geo, [new THREE.MeshBasicMaterial(), new THREE.MeshBasicMaterial(), new THREE.MeshBasicMaterial()]);
  return { currentBrep: brep, brepMesh: mesh } as unknown as TcmsMeshBuilder;
}

describe('W4-T2: Surface Shaders, Heatmap 5-Stop LUT, Sub-D Triad Math, EV Stars & BottomOverlayCoordinator', () => {
  it('1) maps 5-stop Heatmap LUT accurately (-2mm Blue -> 0mm Green -> +2mm Red) and isolates Surface entities from Solids', () => {
    const cNeg2 = mapDeviationToRgb(-2.0);
    const cNeg1 = mapDeviationToRgb(-1.0);
    const cZero = mapDeviationToRgb(0.0);
    const cPos1 = mapDeviationToRgb(1.0);
    const cPos2 = mapDeviationToRgb(2.0);

    expect(cNeg2[2]).toBeGreaterThan(0.85); // Blue dominant at -2mm
    expect(cNeg1[1]).toBeGreaterThan(0.65); // Cyan at -1mm
    expect(cNeg1[2]).toBeGreaterThan(0.75);
    expect(cZero[1]).toBeGreaterThan(0.7);  // Green dominant at 0mm
    expect(cPos1[0]).toBeGreaterThan(0.9);  // Amber at +1mm
    expect(cPos2[0]).toBeGreaterThan(0.9);  // Red dominant at +2mm
    expect(cPos2[1]).toBeLessThan(0.35);

    // Clamping & non-finite safety
    expect(mapDeviationToRgb(-99.0)).toEqual(cNeg2);
    expect(mapDeviationToRgb(99.0)).toEqual(cPos2);
    expect(mapDeviationToRgb(Number.NaN)).toEqual(cZero);

    const flat = buildHeatmapVertexColors([-2, 0, 2]);
    expect(flat.length).toBe(9);
    expect(flat[2]).toBeCloseTo(cNeg2[2], 3);
    expect(flat[4]).toBeCloseTo(cZero[1], 3);
    expect(flat[6]).toBeCloseTo(cPos2[0], 3);

    // Surface-only material slot 2 vs Solid slot 0
    const mockBuilder = buildMockBrepMeshBuilder();
    const groups = computeBrepDrawGroups(mockBuilder.currentBrep!, null, new Set());
    expect(groups[0]).toMatchObject({ handle: 'B1', materialIndex: 0 });
    expect(groups[1]).toMatchObject({ handle: 'B2', materialIndex: 2 });

    // hasTargetScan === false -> Surface B2 gets 0mm Green baseline, Solid B1 untouched!
    const noScanCage: SurfaceCagePayload = {
      ...buildGridCage(1, 1),
      hasTargetScan: false,
      vertexDeviationsMm: [0, 0, 0, 0],
      deviationStats: { rmsMm: 0, p95Mm: 0, p99Mm: 0, maxMm: 0 },
    };
    applySurfaceHeatmapToBrepMesh(mockBuilder, noScanCage);
    const colArr = (mockBuilder.brepMesh!.geometry.getAttribute('color') as THREE.BufferAttribute).array as Float32Array;
    expect(colArr[0]).toBeCloseTo(0.7, 3); // Solid B1 unchanged
    expect(colArr[9]).toBeCloseTo(cZero[0], 3); // Surface B2 = Green baseline
    expect(colArr[10]).toBeCloseTo(cZero[1], 3);

    // hasTargetScan === true -> Surface B2 maps signed deviations per vertex, Solid B1 still untouched!
    const scanCage: SurfaceCagePayload = {
      ok: true, featureId: 2, name: 'FairingSubD', activeEditLevel: 0, quadCount: 1, vertexCount: 3,
      vertices: [[100, 0, 0], [110, 0, 0], [100, 10, 0]],
      faces: [[0, 1, 2]], edgeCreases: [], pinnedVertices: [], faceRegions: [0],
      hasTargetScan: true,
      vertexDeviationsMm: [-2.0, 0.0, 2.0],
      deviationStats: { rmsMm: 1.63, p95Mm: 2.0, p99Mm: 2.0, maxMm: 2.0 },
    };
    applySurfaceHeatmapToBrepMesh(mockBuilder, scanCage);
    expect(colArr[0]).toBeCloseTo(0.7, 3); // Solid B1 untouched
    expect(colArr[11]).toBeCloseTo(cNeg2[2], 2); // B2 v0 (-2mm Blue)
    expect(colArr[13]).toBeCloseTo(cZero[1], 2); // B2 v1 (0mm Green)
    expect(colArr[15]).toBeCloseTo(cPos2[0], 2); // B2 v2 (+2mm Red)

    // Restore original TCMS vertex colors cleanly
    restoreSurfaceBrepColors(mockBuilder);
    expect(colArr[9]).toBeCloseTo(0.3, 3);
    expect(colArr[11]).toBeCloseTo(0.8, 3);
    mockBuilder.brepMesh!.geometry.dispose();
  });

  it('2) classifies Draft angles (+Z/+X/+Y, minDraftDeg=2.0) and manages singleton GLSL ShaderMaterials cleanly', () => {
    expect(classifyDraftZone([0, 0, 1], [0, 0, 1], 2.0)).toBe('Safe');
    expect(classifyDraftZone([0.99985, 0, 0.01745], [0, 0, 1], 2.0)).toBe('Marginal'); // ~1.0 deg < 2.0 deg
    expect(classifyDraftZone([0, 0, -0.2], [0, 0, 1], 2.0)).toBe('Undercut');
    expect(classifyDraftZone([1, 0, 0], [1, 0, 0], 2.0)).toBe('Safe');
    expect(classifyDraftZone([-0.1, 0, 0.99], [1, 0, 0], 2.0)).toBe('Undercut');

    const shaders = new SurfaceInspectionShaders();
    expect(shaders.getMaterialForMode('Smooth')).toBeNull();
    expect(shaders.getMaterialForMode('Topo')).toBeNull();
    expect(shaders.getMaterialForMode('BoxMode')).toBe(shaders.boxModeMat);
    expect(shaders.getMaterialForMode('Heatmap')).toBe(shaders.heatmapMat);
    expect(shaders.getMaterialForMode('Zebra')).toBe(shaders.zebraMat);
    expect(shaders.getMaterialForMode('Draft')).toBe(shaders.draftMat);

    shaders.setZebraParams('V', 24);
    expect(shaders.zebraMat.uniforms.uStripeDirection!.value).toBe(1.0);
    expect(shaders.zebraMat.uniforms.uStripeDensity!.value).toBe(24);
    shaders.setDraftParams('+X', 3.0);
    expect((shaders.draftMat.uniforms.uPullDir!.value as THREE.Vector3).x).toBeCloseTo(1, 5);
    shaders.dispose();
  });

  it('3) computes exact Ray-Plane Triad drag deltas (X/Y/Z axes + XY/YZ/XZ planes) and MoveVertices L0/L1/L2 payloads', () => {
    // Axis Z drag: ray looking along -Y at [10, 20, 5] shifted +15 mm in Z
    const zSpec = buildTriadDragPlane('axis-z', [10, 20, 5], [0, -1, 0]);
    const startPt = new THREE.Vector3(10, 20, 5);
    const curRay = new THREE.Ray(new THREE.Vector3(14, 120, 20), new THREE.Vector3(0, -1, 0));
    const dz = computeTriadDragDeltaMm(zSpec, startPt, curRay)!;
    expect(dz[0]).toBeCloseTo(0, 5);
    expect(dz[1]).toBeCloseTo(0, 5);
    expect(dz[2]).toBeCloseTo(15, 4);

    // Degenerate view ray collinear with axis-x still uses orthogonal fallback plane cleanly
    const xDegSpec = buildTriadDragPlane('axis-x', [0, 0, 0], [1, 0, 0]);
    expect(xDegSpec.plane.normal.length()).toBeCloseTo(1, 5);

    // Plane XY drag: ray moving from (10,20,5) to (22, 12, 5) -> [+12, -8, 0]
    const xySpec = buildTriadDragPlane('plane-xy', [10, 20, 5], [0, 0, -1]);
    const xyRay = new THREE.Ray(new THREE.Vector3(22, 12, 100), new THREE.Vector3(0, 0, -1));
    const dxy = computeTriadDragDeltaMm(xySpec, new THREE.Vector3(10, 20, 5), xyRay)!;
    expect(dxy[0]).toBeCloseTo(12, 4);
    expect(dxy[1]).toBeCloseTo(-8, 4);
    expect(dxy[2]).toBe(0);

    // MoveVertices CadTransaction payload for L0 vs L1 vs L2
    const txL0 = buildSubDMoveVerticesTransaction({ featureId: 5, vertexIndices: [12, 4, 12], deltaMm: [0, 0, 15], activeEditLevel: 0 });
    const opL0 = txL0.ops[0] as { domainTypeId: string; params: Record<string, { val: unknown }> };
    expect(opL0.domainTypeId).toBe('surface.subd_cage_edit');
    expect(opL0.params.action!.val).toBe('MoveVertices');
    expect(opL0.params.useActiveLod!.val).toBe(false);
    expect(JSON.parse(String(opL0.params.vertexDeltasJson!.val))).toEqual([[4, 0, 0, 15], [12, 0, 0, 15]]);

    const txL1 = buildSubDMoveVerticesTransaction({ featureId: 5, vertexIndices: [40], deltaMm: [1.5, -2, 6], activeEditLevel: 1 });
    expect((txL1.ops[0] as { params: Record<string, { val: unknown }> }).params.useActiveLod!.val).toBe(true);
    const txL2 = buildSubDMoveVerticesTransaction({ featureId: 5, vertexIndices: [99], deltaMm: [0, 0, 3], activeEditLevel: 2 });
    expect((txL2.ops[0] as { params: Record<string, { val: unknown }> }).params.useActiveLod!.val).toBe(true);
    const lodTx = buildSubDLodTransaction(5, 1);
    expect((lodTx.ops[0] as { domainTypeId: string }).domainTypeId).toBe('surface.subd_multires_lod');
  });

  it('4) detects Extraordinary Vertices (valence != 4), traces quad Edge Loops, supports Shift multi-select & LOD warnings', () => {
    const grid = buildGridCage(4, 4);
    const gridTopo = analyzeCageTopology(grid);
    expect(gridTopo.quadCount).toBe(16);
    expect(gridTopo.creaseCount).toBe(2);
    expect(gridTopo.extraordinaryVertices).toEqual([]); // All interior vertices have valence 4

    // Interior edge loop along row iy=2 (verts 10-11-12-13-14 -> 4 edges)
    const loop = traceQuadEdgeLoop(gridTopo, grid.faces, [11, 12]);
    expect(loop.length).toBe(4);

    // Closed cube: all 8 corners are interior with valence 3 -> 8 EV stars
    const cubeTopo = analyzeCageTopology(buildClosedCubeCage());
    expect(cubeTopo.extraordinaryVertices.length).toBe(8);

    // Shift+Click multi-selection and face-to-vertex resolution
    let sel = applySubDCageClickSelection(
      { mode: 'Vertex', vertices: [], edges: [], faces: [] },
      { tier: 2, category: 'SubDCageVertex', handle: 'SubD:V#6', subId: 6, label: 'V6', pointWorld: [0, 0, 0], screenDistPx: 1, rayDepthMm: 10 },
      false
    )!;
    sel = applySubDCageClickSelection(
      sel,
      { tier: 2, category: 'SubDCageVertex', handle: 'SubD:V#12', subId: 12, label: 'V12', pointWorld: [0, 0, 0], screenDistPx: 1, rayDepthMm: 10 },
      true
    )!;
    expect(sel.vertices).toEqual([6, 12]);
    expect(resolveSelectedCageVertexIndices({ mode: 'Face', vertices: [], edges: [], faces: [0] }, grid)).toEqual([0, 1, 5, 6]);

    // LOD soft warnings (>500q amber, L2 >2,000q orange)
    expect(computeLodSoftWarning({ featureId: 1, name: 'S', hasLod: true, activeEditLevel: 1, baseQuadCount: 16, predictedL1Quads: 64, predictedL2Quads: 256, storedDeltaCount: 0, webLiteSoftBudgetExceeded: false }).level).toBe('none');
    expect(computeLodSoftWarning({ featureId: 1, name: 'S', hasLod: true, activeEditLevel: 1, baseQuadCount: 150, predictedL1Quads: 600, predictedL2Quads: 2400, storedDeltaCount: 0, webLiteSoftBudgetExceeded: false }).level).toBe('warn500');
    expect(computeLodSoftWarning({ featureId: 1, name: 'S', hasLod: true, activeEditLevel: 2, baseQuadCount: 150, predictedL1Quads: 600, predictedL2Quads: 2400, storedDeltaCount: 0, webLiteSoftBudgetExceeded: true }).level).toBe('warn2000');
  });

  it('5) enforces strict BottomOverlayCoordinator Mutual Exclusion: CopilotGhostBanner > SheetMetalFoldSimBar > SurfaceInspectionStrip', () => {
    const table: Array<[boolean, boolean, boolean, ActiveBottomOverlayKind]> = [
      [false, false, false, 'none'],
      [false, false, true, 'surface-inspection'],
      [false, true, false, 'sheet-fold-sim'],
      [false, true, true, 'sheet-fold-sim'],
      [true, false, false, 'copilot-ghost'],
      [true, false, true, 'copilot-ghost'],
      [true, true, false, 'copilot-ghost'],
      [true, true, true, 'copilot-ghost'],
    ];
    for (const [hasCopilotGhost, hasFoldSimOpen, wantsSurfaceStrip, expected] of table) {
      expect(resolveActiveBottomOverlay({ hasCopilotGhost, hasFoldSimOpen, wantsSurfaceStrip })).toBe(expected);
    }
  });

  it('6) guards grazing-angle Triad drag, intrinsic Draft normals, ortho view vector & SubDCageOverlay zero-leak VBO/IBO disposal', () => {
    // 6a. Grazing-angle plane-xy drag (|ray.dir · plane.normal| = 0.002) must NOT explode delta to +/-thousands of mm
    const xySpec = buildTriadDragPlane('plane-xy', [10, 20, 5], [0, 0, -1]);
    const grazingDir = new THREE.Vector3(0, 1, -0.002).normalize();
    const grazingRay = new THREE.Ray(new THREE.Vector3(10, -200, 5.5), grazingDir);
    const grazingDelta = computeTriadDragDeltaMm(xySpec, new THREE.Vector3(10, 20, 5), grazingRay);
    expect(grazingDelta).toBeNull();

    // 6b. Draft shader must NOT flip intrinsic world normal Nw on !gl_FrontFacing (only view-space Nv flips for lighting)
    const shaders = new SurfaceInspectionShaders();
    expect(shaders.draftMat.fragmentShader).not.toMatch(/if\s*\(\s*!gl_FrontFacing\s*\)\s*\{[^}]*Nw\s*=\s*-Nw/);
    expect(shaders.zebraMat.vertexShader + shaders.zebraMat.fragmentShader).toContain('isOrthographic');
    expect(shaders.draftMat.vertexShader + shaders.draftMat.fragmentShader).toContain('isOrthographic');
    shaders.dispose();

    // 6c. SubDCageOverlay must dispose shared position VBO cleanly (exactly 1 owner keeps 'position' on dispose),
    //     avoid redundant requestRender() on unchanged hover, and reuse index BufferAttribute without reallocating on hover
    const scene = new THREE.Scene();
    let renders = 0;
    const overlay = new SubDCageOverlay(scene, () => { renders++; });
    const grid = buildGridCage(2, 2);
    overlay.setCage(grid);
    const wireChild = overlay.group.children[0] as THREE.LineSegments;
    const sharedPos = wireChild.geometry.getAttribute('position');
    expect(sharedPos).toBeDefined();

    // Track whether any disposed geometry still held `sharedPos` when `dispose` fired (so WebGLAttributes removes VBO!)
    let ownersHoldingPosOnDispose = 0;
    for (const child of overlay.group.children) {
      const geo = (child as THREE.Mesh).geometry;
      geo?.addEventListener('dispose', () => {
        if (geo.getAttribute('position') === sharedPos) ownersHoldingPosOnDispose++;
      });
    }

    // Hover idempotency + zero IBO reallocation
    const selEdgeLines = overlay.group.children[2] as THREE.LineSegments;
    const hovEdgeLines = overlay.group.children[3] as THREE.LineSegments;
    const initialSelIdx = selEdgeLines.geometry.getIndex();
    const initialHovIdx = hovEdgeLines.geometry.getIndex();
    overlay.setSelectionAndHover({ mode: 'Edge', vertices: [], edges: [[0, 1]], faces: [] }, { kind: 'Edge', index: 0, edgePair: [1, 2] });
    const rendersAfterFirst = renders;
    overlay.setSelectionAndHover({ mode: 'Edge', vertices: [], edges: [[0, 1]], faces: [] }, { kind: 'Edge', index: 0, edgePair: [1, 2] });
    expect(renders).toBe(rendersAfterFirst); // No redundant render when selection & hover unchanged!
    expect(selEdgeLines.geometry.getIndex()).toBe(initialSelIdx); // Reusable IBO!
    expect(hovEdgeLines.geometry.getIndex()).toBe(initialHovIdx); // Reusable IBO!

    overlay.dispose();
    expect(ownersHoldingPosOnDispose).toBe(1); // Exactly 1 owner disposes the shared GPU VBO!

    // 6d. Selection pruning on L1 -> L0 shrink drops all out-of-bounds vertices/edges/faces cleanly
    const l0Grid = buildGridCage(2, 2);
    const l0Topo = analyzeCageTopology(l0Grid);
    const pruned = pruneSubDCageSelection(
      { mode: 'Edge', vertices: [0, 55], edges: [[0, 1], [55, 56]], faces: [0, 40] },
      l0Grid,
      l0Topo
    );
    expect(pruned.vertices).toEqual([0]);
    expect(pruned.edges).toEqual([[0, 1]]);
    expect(pruned.faces).toEqual([0]);

    // 6e. Dense spatial-hash Heatmap IDW (> 64 cage verts) maps exact signed deviations cleanly
    const denseGrid = buildGridCage(10, 10); // 121 vertices -> triggers spatial hash grid!
    const denseDevs = denseGrid.vertices.map((v) => (v[0] - 100) / 50); // [-2..+2] mm along X
    const denseCage: SurfaceCagePayload = {
      ...denseGrid,
      hasTargetScan: true,
      vertexDeviationsMm: denseDevs,
      deviationStats: { rmsMm: 1.0, p95Mm: 1.9, p99Mm: 2.0, maxMm: 2.0 },
    };
    const mockB = buildMockBrepMeshBuilder();
    // Surface B2 vertices are at [100,0,0], [110,0,0], [100,10,0] -> deviations [0.0, +0.2, 0.0]
    applySurfaceHeatmapToBrepMesh(mockB, denseCage);
    const arr = (mockB.brepMesh!.geometry.getAttribute('color') as THREE.BufferAttribute).array as Float32Array;
    expect(arr[0]).toBeCloseTo(0.7, 3); // Solid B1 untouched
    expect(arr[10]).toBeGreaterThan(0.65); // B2 v0 (~0mm green)
    mockB.brepMesh!.geometry.dispose();
  });
});
