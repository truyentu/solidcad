// apps/web-lite/tests/unit/WasmBridgeRealKernel.test.ts
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import type {
  KernelCatalogsPayload,
  SketchGetStateResult,
  SketchSolveDragResult,
  StageOrCommitResult,
} from '../../src/protocol/KernelTypes';
import { decodeTcmsPacket } from '../../src/protocol/TcmsDecoder';
import { buildCenterRectangleSnapshot } from '../../src/tools/SketchGeometryOps2D';
import {
  applyScenePickToSchemaValues,
  buildCanonicalParamBag,
  evaluateFeatureFieldVisibility,
} from '../../src/tools/SolidFeatureTools';

describe('W2-T0/W2-T1: Real tubecad_kernel.wasm Bridge + Zero-Copy TCMS v1 Decode', () => {
  it('executes workspace.get_catalogs, sketch.get_state, sketch.solve_drag (<1.5ms) & decodes real C++ TCMS packet', async () => {
    const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
    const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
    const wasm = await modFactory();
    expect(wasm._tc_abi_version() >>> 0).toBe(0x00010000);
    const inst = wasm._tc_kernel_create() >>> 0;
    expect(inst).toBeGreaterThan(0);

    const enc = new TextEncoder();
    const dec = new TextDecoder();
    let reqId = 0;

    const callWasm = <T>(method: string, params: Record<string, unknown>) => {
      const id = ++reqId;
      const bytes = enc.encode(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
      const ptr = wasm._tc_alloc(bytes.byteLength) >>> 0;
      wasm.HEAPU8.set(bytes, ptr);
      const jLen = wasm._tc_rpc_invoke(inst, ptr, bytes.byteLength) >>> 0;
      wasm._tc_free(ptr);

      const jPtr = wasm._tc_last_json_ptr(inst) >>> 0;
      const parsed = JSON.parse(dec.decode(wasm.HEAPU8.subarray(jPtr, jPtr + jLen))) as {
        result?: T;
        error?: { message: string };
      };

      const bLen = wasm._tc_take_binary_frame_len(inst) >>> 0;
      let bin: ArrayBuffer | undefined;
      if (bLen > 0) {
        const bPtr = wasm._tc_take_binary_frame_ptr(inst) >>> 0;
        bin = wasm.HEAPU8.slice(bPtr, bPtr + bLen).buffer;
        wasm._tc_clear_binary_frame(inst);
      }
      return { result: parsed.result, error: parsed.error, binary: bin };
    };

    try {
      // 1. Verify all 17 solid features + dies + bolts from real Wasm kernel
      const cat = callWasm<KernelCatalogsPayload>('workspace.get_catalogs', {});
      expect(cat.error).toBeUndefined();
      expect(cat.result!.featureSchema.featureCount).toBe(17);
      expect(cat.result!.tubeDies.length).toBeGreaterThanOrEqual(6);
      expect(cat.result!.metricBolts.length).toBeGreaterThanOrEqual(6);

      for (const feat of cat.result!.featureSchema.features) {
        const vis = evaluateFeatureFieldVisibility(feat, 'Create', {});
        expect(vis.length).toBe(feat.parameters.length);
      }

      // 2. Create Sketch + Corner Rect -> test sketch.get_state & sketch.solve_drag (< 1.5 ms) on Wasm!
      callWasm('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        returnSceneTcms: false,
        transaction: {
          actor: 'UserCard',
          ops: [
            {
              op: 'CreateSketchOp',
              sketchId: -1,
              supportKind: 'ReferencePlane',
              referencePlaneId: -1,
              plane: { kind: 'Plane3D', val: { origin: [0, 0, 0], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
              initialSnapshot: {
                points: [
                  { id: 1, x: 0, y: 0, c: false },
                  { id: 2, x: 60, y: 0, c: false },
                  { id: 3, x: 60, y: 40, c: false },
                  { id: 4, x: 0, y: 40, c: false },
                ],
                lines: [
                  { id: 5, s: 1, e: 2, c: false },
                  { id: 6, s: 2, e: 3, c: false },
                  { id: 7, s: 3, e: 4, c: false },
                  { id: 8, s: 4, e: 1, c: false },
                ],
                circles: [],
                arcs: [],
                constraints: [
                  { id: 1, type: 1, e1: 1, e2: -1, val: 0 },
                  { id: 2, type: 2, e1: 5, e2: -1, val: 0 },
                  { id: 3, type: 3, e1: 6, e2: -1, val: 0 },
                  { id: 4, type: 2, e1: 7, e2: -1, val: 0 },
                  { id: 5, type: 3, e1: 8, e2: -1, val: 0 },
                ],
                dimensions: [],
                nextEntityId: 9,
                nextConstraintId: 6,
                nextDimensionId: 1,
              },
            },
          ],
        },
      });

      const skState = callWasm<SketchGetStateResult>('sketch.get_state', { sketchId: 1 });
      expect(skState.error).toBeUndefined();
      expect(skState.result!.closedProfileCount).toBe(1);

      const drag = callWasm<SketchSolveDragResult>('sketch.solve_drag', {
        sketchId: 1,
        baseSnapshot: skState.result!.snapshot,
        movedPoints: [{ id: 3, x: 85, y: 55 }],
        returnSk2dTcms: true,
      });
      expect(drag.error).toBeUndefined();
      expect(drag.result!.solveTimeMs).toBeLessThan(1.5);
      expect(drag.binary).toBeDefined();

      const decoded = decodeTcmsPacket(drag.binary!);
      expect(decoded.sectionFourCCs).toEqual(['STRN', 'SK2D']);
      expect(decoded.sk2d!.profiles.length).toBe(1);
      expect(decoded.sk2d!.profileVertices.buffer).toBe(drag.binary!);
    } finally {
      wasm._tc_kernel_destroy(inst);
    }
  });

  it('executes multi-slot Solid Features (Loft, Shell, Split Body, Boolean) + Center Rectangle on real tubecad_kernel.wasm', async () => {
    const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
    const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
    const wasm = await modFactory();
    const inst = wasm._tc_kernel_create() >>> 0;

    const enc = new TextEncoder();
    const dec = new TextDecoder();
    let reqId = 100;
    const callWasm = <T>(method: string, params: Record<string, unknown>) => {
      const id = ++reqId;
      const bytes = enc.encode(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
      const ptr = wasm._tc_alloc(bytes.byteLength) >>> 0;
      wasm.HEAPU8.set(bytes, ptr);
      const jLen = wasm._tc_rpc_invoke(inst, ptr, bytes.byteLength) >>> 0;
      wasm._tc_free(ptr);
      const jPtr = wasm._tc_last_json_ptr(inst) >>> 0;
      const parsed = JSON.parse(dec.decode(wasm.HEAPU8.subarray(jPtr, jPtr + jLen))) as {
        result?: T;
        error?: { message: string };
      };
      wasm._tc_clear_binary_frame(inst);
      return parsed;
    };

    try {
      const cat = callWasm<KernelCatalogsPayload>('workspace.get_catalogs', {}).result!;
      const findDef = (id: string) => cat.featureSchema.features.find((f) => f.typeId === id)!;

      const emptySnap = {
        points: [],
        lines: [],
        circles: [],
        arcs: [],
        constraints: [],
        dimensions: [],
        nextEntityId: 1,
        nextConstraintId: 1,
        nextDimensionId: 1,
      };
      const sec1Snap = buildCenterRectangleSnapshot(emptySnap, 0, 0, 30, 20, false, true)!;
      const sec2Snap = buildCenterRectangleSnapshot(emptySnap, 0, 0, 20, 14, false, true)!;

      // 1. Create 2 parallel Center-Rectangle sketches at Z=0 (Sketch 1) & Z=40 (Sketch 2) -> Loft!
      callWasm('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [
            {
              op: 'CreateSketchOp',
              sketchId: -1,
              supportKind: 'Plane',
              plane: { kind: 'Plane3D', val: { origin: [0, 0, 0], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
              initialSnapshot: sec1Snap,
            },
            {
              op: 'CreateSketchOp',
              sketchId: -1,
              supportKind: 'Plane',
              plane: { kind: 'Plane3D', val: { origin: [0, 0, 40], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
              initialSnapshot: sec2Snap,
            },
          ],
        },
      });

      const loftDef = findDef('solid.loft');
      const loftSecParam = loftDef.parameters.find((p) => p.key === 'sectionSketchIds')!;
      const loftVals: Record<string, unknown> = { sectionSketchIds: [], ruled: true };
      applyScenePickToSchemaValues(
        loftSecParam,
        { tier: 4, category: 'SketchProfile', handle: 'Sketch_1:Profile_0', objectId: 1, subId: 0, label: 'S1', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 10 },
        loftVals
      );
      applyScenePickToSchemaValues(
        loftSecParam,
        { tier: 3, category: 'SketchCurve', handle: 'Sketch_2:Entity_5', objectId: 2, subId: 5, label: 'S2', pointWorld: [0, 0, 40], screenDistPx: 0, rayDepthMm: 10 },
        loftVals
      );
      const loftRes = callWasm<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [{ op: 'CreateFeatureOp', featureId: -1, typeId: 'solid.loft', name: 'Loft1', params: buildCanonicalParamBag(loftDef, loftVals, {}) }],
        },
      });
      expect(loftRes.error).toBeUndefined();
      expect(loftRes.result!.verifyReport.geometryValid).toBe(true);
      expect(Object.keys(loftRes.result!.brepWingedGraph)).toContain('B1');

      // 2. Shell B1 with open top planar face (+Z)
      const topFace = loftRes.result!.brepWingedGraph.B1!.faces!.find((f) => f.normal[2] > 0.95)!;
      const shellDef = findDef('solid.shell');
      const shellVals: Record<string, unknown> = {
        targetBodyId: 'B1',
        wallThicknessMm: 2.5,
        outward: false,
        hollowCavity: false,
        openFaceRefs: [topFace.id],
      };
      const shellRes = callWasm<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [{ op: 'CreateFeatureOp', featureId: -1, typeId: 'solid.shell', name: 'Shell1', params: buildCanonicalParamBag(shellDef, shellVals, {}) }],
        },
      });
      expect(shellRes.error).toBeUndefined();
      expect(shellRes.result!.verifyReport.geometryValid).toBe(true);

      // 3. Split Body B1 across YZ plane (X = 0) with clampGapMm = 1.0 -> produces B1 and B2!
      const splitDef = findDef('solid.split_body');
      const splitVals: Record<string, unknown> = {
        targetBodyId: 'B1',
        clampGapMm: 1.0,
        splitPlane: { origin: [0, 0, 0], normal: [1, 0, 0] },
      };
      const splitRes = callWasm<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [{ op: 'CreateFeatureOp', featureId: -1, typeId: 'solid.split_body', name: 'Split1', params: buildCanonicalParamBag(splitDef, splitVals, {}) }],
        },
      });
      expect(splitRes.error).toBeUndefined();
      expect(Object.keys(splitRes.result!.brepWingedGraph)).toEqual(expect.arrayContaining(['B1', 'B2']));

      // 4. Create bridging block spanning X in [-15, 15] & Boolean Union with first split half!
      const bridgeSnap = buildCenterRectangleSnapshot(emptySnap, 0, 0, 15, 8, false, true)!;
      callWasm('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [
            {
              op: 'CreateSketchOp',
              sketchId: -1,
              supportKind: 'Plane',
              plane: { kind: 'Plane3D', val: { origin: [0, 0, 5], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
              initialSnapshot: bridgeSnap,
            },
          ],
        },
      });
      const snapAfterBridgeSk = callWasm<{ parametricDag: { nodes: { id: number; type: string }[] } }>('workspace.capture_snapshot', { detailLevel: 'Compact' });
      const skNodes = snapAfterBridgeSk.result!.parametricDag.nodes.filter((n) => n.type === 'sketch');
      const bridgeSketchId = skNodes[skNodes.length - 1]!.id;

      const extDef = findDef('solid.extrude');
      const extRes = callWasm<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [
            {
              op: 'CreateFeatureOp',
              featureId: -1,
              typeId: 'solid.extrude',
              name: 'BridgeBoss',
              params: buildCanonicalParamBag(extDef, { sketchId: bridgeSketchId, directionMode: 'Normal', depthMm: 12, mergeResult: false }, {}),
            },
          ],
        },
      });
      expect(extRes.error).toBeUndefined();
      const bodyHandles = Object.keys(extRes.result!.brepWingedGraph).filter((h) => h.startsWith('B'));
      expect(bodyHandles.length).toBeGreaterThanOrEqual(3);

      const boolDef = findDef('solid.boolean');
      const boolVals: Record<string, unknown> = {
        firstShapeId: bodyHandles[0]!,
        secondShapeId: bodyHandles[bodyHandles.length - 1]!,
        booleanType: 'Union',
      };
      const boolRes = callWasm<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: {
          actor: 'UserCard',
          ops: [{ op: 'CreateFeatureOp', featureId: -1, typeId: 'solid.boolean', name: 'BoolUnion', params: buildCanonicalParamBag(boolDef, boolVals, {}) }],
        },
      });
      expect(boolRes.error).toBeUndefined();
      expect(boolRes.result!.verifyReport.pha1Passed).toBe(true);
      expect(boolRes.result!.verifyReport.geometryValid).toBe(true);
      expect(boolRes.result!.verifyReport.rewardTotal).toBeGreaterThanOrEqual(9.5);
      const handlesAfterUnion = Object.keys(boolRes.result!.brepWingedGraph).filter((h) => h.startsWith('B'));
      expect(handlesAfterUnion.length).toBeGreaterThanOrEqual(1);
      expect(boolRes.result!.brepWingedGraph[handlesAfterUnion[0]!]!.volumeMm3).toBeGreaterThan(
        extRes.result!.brepWingedGraph[bodyHandles[0]!]!.volumeMm3
      );
    } finally {
      wasm._tc_kernel_destroy(inst);
    }
  });
});
