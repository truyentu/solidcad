// apps/web-lite/tests/unit/SelectionArbitrator.test.ts
import * as THREE from 'three';
import { MeshBVH } from 'three-mesh-bvh';
import { describe, expect, it } from 'vitest';
import { TcmsFlags, type DecodedBedgBlock, type DecodedBrepBlock, type DecodedTcmsPacket } from '../../src/protocol/TcmsDecoder';
import { SelectionCategoryMask } from '../../src/state/InteractionStateMachine';
import { SelectionArbitrator } from '../../src/viewport/SelectionArbitrator';
import { buildEdgeSlotBounds, TcmsMeshBuilder, type BufferGeometryWithBvh } from '../../src/viewport/TcmsMeshBuilder';

function createSyntheticScene50kTrisAnd400Edges(): {
  mb: TcmsMeshBuilder;
  cam: THREE.PerspectiveCamera;
} {
  const mb = new TcmsMeshBuilder();

  // Build 25,000-tri B-Rep cube/grid front & back slabs + 25,000-tri STL LOD behind it = 50,000 triangles!
  const gridN = 112; // 112 * 112 * 2 = 25,088 triangles
  const vertCount = (gridN + 1) * (gridN + 1) + 4;
  const triCount = gridN * gridN * 2 + 2;
  const positions = new Float32Array(vertCount * 3);
  const normals = new Float32Array(vertCount * 3);
  const indices = new Uint32Array(triCount * 3);
  const triToFaceSlot = new Uint32Array(triCount);

  let vPtr = 0;
  for (let iy = 0; iy <= gridN; iy++) {
    for (let ix = 0; ix <= gridN; ix++) {
      positions[vPtr * 3] = -50 + (100 * ix) / gridN;
      positions[vPtr * 3 + 1] = -50 + (100 * iy) / gridN;
      positions[vPtr * 3 + 2] = 20; // Front planar face z = +20
      normals[vPtr * 3 + 2] = 1;
      vPtr++;
    }
  }
  // Back face quad at z = -20 (indices vPtr..vPtr+3)
  const backBase = vPtr;
  const backCoords: [number, number, number][] = [[-50, -50, -20], [50, -50, -20], [50, 50, -20], [-50, 50, -20]];
  for (const [x, y, z] of backCoords) {
    positions[vPtr * 3] = x; positions[vPtr * 3 + 1] = y; positions[vPtr * 3 + 2] = z;
    normals[vPtr * 3 + 2] = -1;
    vPtr++;
  }

  let tPtr = 0;
  for (let iy = 0; iy < gridN; iy++) {
    for (let ix = 0; ix < gridN; ix++) {
      const a = iy * (gridN + 1) + ix;
      const b = a + 1;
      const c = a + (gridN + 1);
      const d = c + 1;
      indices[tPtr * 3] = a; indices[tPtr * 3 + 1] = b; indices[tPtr * 3 + 2] = d;
      triToFaceSlot[tPtr] = 0;
      tPtr++;
      indices[tPtr * 3] = a; indices[tPtr * 3 + 1] = d; indices[tPtr * 3 + 2] = c;
      triToFaceSlot[tPtr] = 0;
      tPtr++;
    }
  }
  indices[tPtr * 3] = backBase; indices[tPtr * 3 + 1] = backBase + 1; indices[tPtr * 3 + 2] = backBase + 2;
  triToFaceSlot[tPtr++] = 1;
  indices[tPtr * 3] = backBase; indices[tPtr * 3 + 1] = backBase + 2; indices[tPtr * 3 + 2] = backBase + 3;
  triToFaceSlot[tPtr++] = 1;

  const brep: DecodedBrepBlock = {
    entityCount: 1,
    faceSlotCount: 2,
    vertexCount: vertCount,
    triangleCount: triCount,
    linearDeflectionMm: 0.25,
    angularDeflectionRad: 0.35,
    entities: [
      { handle: 'B1', name: 'Bracket', entityFlags: 0, isTubeMember: false, hasClampViolation: false, isGhost: false, isCutGhost: false, objectId: 1, firstFaceSlot: 0, faceSlotCount: 2 },
    ],
    faceSlots: [
      { handle: 'B1.F1', entityIndex: 0, surfTypeEnum: 0, topoRoleEnum: 0, firstTriangle: 0, triangleCount: triCount - 2, rgba8Color: 0x94a3b8ff, colorRgba: [0.58, 0.64, 0.72, 1] },
      { handle: 'B1.F2', entityIndex: 0, surfTypeEnum: 0, topoRoleEnum: 0, firstTriangle: triCount - 2, triangleCount: 2, rgba8Color: 0x94a3b8ff, colorRgba: [0.58, 0.64, 0.72, 1] },
    ],
    positions,
    normals,
    indices,
    triToFaceSlot,
    vertexColorsRgb: new Float32Array(vertCount * 3),
  };

  const bGeo: BufferGeometryWithBvh = new THREE.BufferGeometry();
  bGeo.setAttribute('position', new THREE.BufferAttribute(positions, 3));
  bGeo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  bGeo.setIndex(new THREE.BufferAttribute(indices, 1));
  bGeo.boundsTree = new MeshBVH(bGeo);
  mb.currentBrep = brep;
  mb.brepMesh = new THREE.Mesh(bGeo, [new THREE.MeshBasicMaterial()]);
  mb.brepMesh.updateMatrixWorld(true);

  // 400 BEDG edges: Edge 0 is visible front edge y=0 at z=+20; Edge 1 is occluded back edge y=0 at z=-20;
  // Edges 2..399 are spaced across y in [15..48] at z=+20 so y=0 tests pure front-vs-occluded edge behavior!
  const edgeSlotCount = 400;
  const segPos = new Float32Array(edgeSlotCount * 6);
  const edgeSlots = [];
  for (let i = 0; i < edgeSlotCount; i++) {
    const z = i === 1 ? -20 : 20;
    const y = i < 2 ? 0 : 15 + (33 * i) / edgeSlotCount;
    segPos[i * 6 + 0] = -40; segPos[i * 6 + 1] = y; segPos[i * 6 + 2] = z;
    segPos[i * 6 + 3] = 40;  segPos[i * 6 + 4] = y; segPos[i * 6 + 5] = z;
    edgeSlots.push({
      handle: `B1.E${i + 1}`,
      entityIndex: 0,
      curveTypeEnum: 0,
      convexityEnum: 0,
      firstSegment: i,
      segmentCount: 1,
      lengthMm: 80,
      radiusMm: 0,
      adjFaceSlot0: 0,
      adjFaceSlot1: 1,
      isClosed: false,
    });
  }
  const bedg: DecodedBedgBlock = {
    edgeSlotCount,
    segmentCount: edgeSlotCount,
    edgeSlots,
    segmentPositions: segPos,
    segToEdgeSlot: new Uint32Array(edgeSlotCount),
  };
  mb.currentBedg = bedg;
  mb.edgeSlotBounds = buildEdgeSlotBounds(bedg);

  // STL LOD surface behind B1 at z = -60 (25,088 tris)
  const stlPos = positions.slice();
  for (let i = 2; i < stlPos.length; i += 3) stlPos[i] = -60;
  const sGeo: BufferGeometryWithBvh = new THREE.BufferGeometry();
  sGeo.setAttribute('position', new THREE.BufferAttribute(stlPos, 3));
  sGeo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  sGeo.setIndex(new THREE.BufferAttribute(indices, 1));
  sGeo.boundsTree = new MeshBVH(sGeo);
  mb.stlLodMesh = new THREE.Mesh(sGeo, new THREE.MeshStandardMaterial());
  mb.stlLodMesh.updateMatrixWorld(true);

  const cam = new THREE.PerspectiveCamera(42, 1280 / 720, 1, 5000);
  cam.position.set(0, 0, 220);
  cam.lookAt(0, 0, 0);
  cam.updateProjectionMatrix();
  cam.updateMatrixWorld(true);

  return { mb, cam };
}

describe('W2-T1: Sub-1ms 5-Tier SelectionArbitrator, Occlusion Culling & Select-Other', () => {
  it('picks 50k-tri + 400-edge scene in < 1.0 ms with strict Edge > Face > STL priority & back-edge occlusion', () => {
    const { mb, cam } = createSyntheticScene50kTrisAnd400Edges();
    const arb = new SelectionArbitrator();

    // 1. Center (640, 360) projects directly onto visible front Edge B1.E1 (z=+20) AND occluded B1.E2 (z=-20)!
    // Must pick visible B1.E1 (<=8px snap beats Face B1.F1) and NEVER pick occluded back-edge B1.E2!
    const centerHit = arb.pickBest({
      screenX: 640,
      screenY: 360,
      viewportWidth: 1280,
      viewportHeight: 720,
      camera: cam,
      meshBuilder: mb,
      mask: SelectionCategoryMask.AllIdle,
      lockStl: false,
      hiddenHandles: new Set(),
    });
    expect(centerHit?.category).toBe('SolidEdge');
    expect(centerHit?.handle).toBe('B1.E1');

    // 2. If only occluded back-edge B1.E2 existed at y=0 (simulate by moving B1.E1 away), center click hits Face B1.F1, NOT back-edge B1.E2!
    mb.currentBedg!.segmentPositions[1] = 48;
    mb.currentBedg!.segmentPositions[4] = 48;
    mb.edgeSlotBounds = buildEdgeSlotBounds(mb.currentBedg!);

    const faceHit = arb.pickBest({
      screenX: 640,
      screenY: 360,
      viewportWidth: 1280,
      viewportHeight: 720,
      camera: cam,
      meshBuilder: mb,
      mask: SelectionCategoryMask.AllIdle,
      lockStl: false,
      hiddenHandles: new Set(),
    });
    expect(faceHit?.category).toBe('SolidFace');
    expect(faceHit?.handle).toBe('B1.F1');

    // 3. Hiding B1 skips B1 faces/edges and falls through to STL scan surface; Lock STL then blocks STL too!
    const stlHit = arb.pickBest({
      screenX: 640,
      screenY: 360,
      viewportWidth: 1280,
      viewportHeight: 720,
      camera: cam,
      meshBuilder: mb,
      mask: SelectionCategoryMask.AllIdle,
      lockStl: false,
      hiddenHandles: new Set(['B1']),
    });
    expect(stlHit?.category).toBe('StlSurface');

    const lockedHit = arb.pickBest({
      screenX: 640,
      screenY: 360,
      viewportWidth: 1280,
      viewportHeight: 720,
      camera: cam,
      meshBuilder: mb,
      mask: SelectionCategoryMask.AllIdle,
      lockStl: true,
      hiddenHandles: new Set(['B1']),
    });
    expect(lockedHit).toBeNull();

    // 4. Select Other returns depth-ordered hits [B1.F1 (z=+20), B1.E2 (z=-20), B1.F2 (z=-20), SCAN_ROOT (z=-60)]
    const depthHits = arb.selectOtherByRayDepth({
      screenX: 640,
      screenY: 360,
      viewportWidth: 1280,
      viewportHeight: 720,
      camera: cam,
      meshBuilder: mb,
      mask: SelectionCategoryMask.AllIdle,
      lockStl: false,
      hiddenHandles: new Set(),
    });
    expect(depthHits.length).toBeGreaterThanOrEqual(3);
    expect(depthHits[0]!.handle).toBe('B1.F1');
    expect(depthHits[depthHits.length - 1]!.handle).toBe('SCAN_ROOT');

    // 5. Latency benchmark across 200 queries on 50k-tri + 400-edge scene
    const samplesMs: number[] = [];
    for (let i = 0; i < 200; i++) {
      const sx = 500 + (i % 25) * 10;
      const sy = 260 + Math.floor(i / 25) * 20;
      const t0 = performance.now();
      arb.pickBest({
        screenX: sx,
        screenY: sy,
        viewportWidth: 1280,
        viewportHeight: 720,
        camera: cam,
        meshBuilder: mb,
        mask: SelectionCategoryMask.AllIdle,
        lockStl: false,
        hiddenHandles: new Set(),
      });
      samplesMs.push(performance.now() - t0);
    }
    samplesMs.sort((a, b) => a - b);
    const p50 = samplesMs[Math.floor(samplesMs.length * 0.5)]!;
    const avg = samplesMs.reduce((s, v) => s + v, 0) / samplesMs.length;
    expect(p50).toBeLessThan(0.5);
    expect(avg).toBeLessThan(1.0);
  });

  it('preserves exact brep.indices & triToFaceSlot across multi-entity T1 + T2 via indirect MeshBVH', () => {
    const mb = new TcmsMeshBuilder();
    // Interleaved X coordinates (T1 spans x in [-60, 60], T2 sits at x in [10, 30]) that would scramble under in-place BVH sort
    const positions = new Float32Array([
      -60, -10, 0,  -40, -10, 0,  -40, 10, 0,  -60, 10, 0, // T1 left quad (verts 0..3)
       40, -10, 0,   60, -10, 0,   60, 10, 0,   40, 10, 0, // T1 right quad (verts 4..7)
       10, -10, 0,   30, -10, 0,   30, 10, 0,   10, 10, 0, // T2 middle quad (verts 8..11)
    ]);
    const normals = new Float32Array(12 * 3);
    for (let i = 2; i < normals.length; i += 3) normals[i] = 1;
    const origIndices = new Uint32Array([
      0, 1, 2,  0, 2, 3,
      4, 5, 6,  4, 6, 7,
      8, 9, 10, 8, 10, 11,
    ]);
    const indices = origIndices.slice();
    const triToFaceSlot = new Uint32Array([0, 0, 0, 0, 1, 1]);
    const brep: DecodedBrepBlock = {
      entityCount: 2,
      faceSlotCount: 2,
      vertexCount: 12,
      triangleCount: 6,
      linearDeflectionMm: 0.1,
      angularDeflectionRad: 0.2,
      entities: [
        { handle: 'T1', name: 'Hoop', entityFlags: 1, isTubeMember: true, hasClampViolation: false, isGhost: false, isCutGhost: false, objectId: 1, firstFaceSlot: 0, faceSlotCount: 1 },
        { handle: 'T2', name: 'Brace', entityFlags: 1, isTubeMember: true, hasClampViolation: false, isGhost: false, isCutGhost: false, objectId: 2, firstFaceSlot: 1, faceSlotCount: 1 },
      ],
      faceSlots: [
        { handle: 'T1.F1', entityIndex: 0, surfTypeEnum: 1, topoRoleEnum: 0, firstTriangle: 0, triangleCount: 4, rgba8Color: 0x60a5faff, colorRgba: [0.38, 0.65, 0.98, 1] },
        { handle: 'T2.F1', entityIndex: 1, surfTypeEnum: 1, topoRoleEnum: 0, firstTriangle: 4, triangleCount: 2, rgba8Color: 0x60a5faff, colorRgba: [0.38, 0.65, 0.98, 1] },
      ],
      positions,
      normals,
      indices,
      triToFaceSlot,
      vertexColorsRgb: new Float32Array(12 * 3),
    };
    const pkt: DecodedTcmsPacket = {
      versionMajor: 1,
      versionMinor: 0,
      flags: TcmsFlags.HasBrep,
      sectionFourCCs: ['BREP'],
      rpcRequestId: 1,
      workspaceStateHash64Hex: '0000000000000001',
      sceneBBoxMinMm: [-60, -10, 0],
      sceneBBoxMaxMm: [60, 10, 0],
      hasValidSceneBounds: true,
      strings: [],
      brep,
      bedg: null,
      gpre: null,
      sk2d: null,
      datm: null,
      slod: null,
    };
    mb.applyPacket(pkt, new Set());
    expect(Array.from(brep.indices)).toEqual(Array.from(origIndices));

    const cam = new THREE.OrthographicCamera(-100, 100, 50, -50, 1, 1000);
    cam.position.set(0, 0, 100);
    cam.lookAt(0, 0, 0);
    cam.updateProjectionMatrix();
    cam.updateMatrixWorld(true);

    const arb = new SelectionArbitrator();
    // x = +20 in [-100..+100] -> screenX = ((20 + 100) / 200) * 1000 = 600 -> MUST hit T2!
    const hitT2 = arb.pickBest({
      screenX: 600, screenY: 250, viewportWidth: 1000, viewportHeight: 500,
      camera: cam, meshBuilder: mb, mask: SelectionCategoryMask.TubeMember, lockStl: false, hiddenHandles: new Set(),
    });
    expect(hitT2?.ownerHandle).toBe('T2');

    // x = -50 -> screenX = 250 -> MUST hit T1!
    const hitT1 = arb.pickBest({
      screenX: 250, screenY: 250, viewportWidth: 1000, viewportHeight: 500,
      camera: cam, meshBuilder: mb, mask: SelectionCategoryMask.TubeMember, lockStl: false, hiddenHandles: new Set(),
    });
    expect(hitT1?.ownerHandle).toBe('T1');
  });
});
