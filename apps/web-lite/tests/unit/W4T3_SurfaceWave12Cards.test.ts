// apps/web-lite/tests/unit/W4T3_SurfaceWave12Cards.test.ts
// W4-S3 Unit & Real-WASM Integration Tests: 28 surface.* Tx Builders, 9 cad.surface_* RPC Wrappers,
// LOD 500q/2000q Soft Warnings, W4-S0 L0 Guard for Cage Quick Ops, 3D Curve -> Sweep, [S] Catalog & Real WASM Q3 STEP (<= 450 lines).

import { describe, expect, it, vi } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import {
  KernelTransportRouter,
  type IKernelTransport,
  type KernelBinaryAttachment,
  type KernelRpcResponse,
} from '../../src/protocol/IKernelTransport';
import type { CadContextSnapshotJson } from '../../src/protocol/KernelTypes';
import { WorkspaceStore } from '../../src/state/WorkspaceStore';
import {
  buildSubDCageQuickOpTx,
  buildSurfaceDomainOpTx,
  checkCageQuickOpLodGuard,
  computePlaneBasisFromNormal,
  executeSubDCageQuickOp,
  executeSurfaceDomainOp,
  exportSurfaceStepDownload,
  isSelectedSurfaceOrShell,
  openSweepAlong3DCurve,
  parseEdgePairsText,
  parseIntListStrict,
  parseIntNumberPairsText,
  parseStrictInt,
  parseStrictNumber,
  parseSurfaceFeatureId,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvStr,
  querySurfaceCurve3DInfo,
  querySurfaceDeviationMap,
  querySurfaceDimensionCheck,
  querySurfaceGetCage,
  querySurfaceKeepOutCheck,
  querySurfaceLodInfo,
  querySurfacePowerShellCheck,
  querySurfaceThickenCheck,
  resolveSubDNodeForBody,
  SURFACE_ALL_DOMAIN_OP_IDS,
  SURFACE_INTERACTIVE_OP_IDS,
  SURFACE_READ_RPC_METHODS,
  SURFACE_WAVE1_DOMAIN_OP_IDS,
  SURFACE_WAVE2_DOMAIN_OP_IDS,
  type SubDCageQuickAction,
} from '../../src/tools/SurfaceSubDTools';
import { buildShortcutCommandEntries } from '../../src/ui/ShortcutCommandCatalog';
import { computeLodSoftWarning } from '../../src/viewport/SubDCageTopology';

function buildFakeTcexStepBuffer(stepText: string): ArrayBuffer {
  const payload = new TextEncoder().encode(stepText);
  const buf = new ArrayBuffer(16 + payload.byteLength);
  const view = new DataView(buf);
  // "TCEX" magic
  view.setUint8(0, 0x54);
  view.setUint8(1, 0x43);
  view.setUint8(2, 0x45);
  view.setUint8(3, 0x58);
  view.setUint16(4, 1, true);
  view.setUint16(6, 1, true); // STEP format enum
  view.setUint32(8, 1, true);
  view.setUint32(12, 0, true);
  new Uint8Array(buf, 16).set(payload);
  return buf;
}

function createMockTransport(callImpl?: IKernelTransport['call']): IKernelTransport {
  return {
    kind: 'wasm-worker',
    isConnected: true,
    call: callImpl ?? (vi.fn(async () => ({ id: 1, result: { ok: true } })) as unknown as IKernelTransport['call']),
    callConflatedDrag: vi.fn(async () => ({ id: 2, result: { ok: true } })) as unknown as IKernelTransport['callConflatedDrag'],
    streamStlFile: vi.fn(async () => { throw new Error('unused'); }),
    dispose: vi.fn(async () => {}),
  };
}

async function createRealWasmTransport(): Promise<{ transport: IKernelTransport; destroy: () => void }> {
  const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
  const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
  const wasm = await modFactory();
  const inst = wasm._tc_kernel_create() >>> 0;
  const enc = new TextEncoder();
  const dec = new TextDecoder();
  let reqId = 1;

  const transport: IKernelTransport = {
    kind: 'wasm-worker',
    isConnected: true,
    async call<T = unknown>(method: string, params: Record<string, unknown> = {}): Promise<KernelRpcResponse<T>> {
      const id = ++reqId;
      const bytes = enc.encode(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
      const ptr = wasm._tc_alloc(bytes.byteLength) >>> 0;
      wasm.HEAPU8.set(bytes, ptr);
      const jLen = wasm._tc_rpc_invoke(inst, ptr, bytes.byteLength) >>> 0;
      wasm._tc_free(ptr);
      const jPtr = wasm._tc_last_json_ptr(inst) >>> 0;
      const parsed = JSON.parse(dec.decode(wasm.HEAPU8.subarray(jPtr, jPtr + jLen))) as {
        result?: T;
        error?: { code: number; message: string; data?: { errorCode?: string } };
      };
      let binaryAttachment: KernelBinaryAttachment | undefined;
      const binLen = wasm._tc_take_binary_frame_len(inst) >>> 0;
      if (binLen > 0) {
        const binPtr = wasm._tc_take_binary_frame_ptr(inst) >>> 0;
        const ab = wasm.HEAPU8.slice(binPtr, binPtr + binLen).buffer;
        wasm._tc_clear_binary_frame(inst);
        binaryAttachment = { kind: 'TCMS', rpcRequestId: id, buffer: ab };
      }
      return { id, result: parsed.result, error: parsed.error, binaryAttachment };
    },
    async callConflatedDrag<T = unknown>(_ch: string, method: string, params: Record<string, unknown>) {
      return transport.call<T>(method, params);
    },
    async streamStlFile() { throw new Error('unused'); },
    async dispose() { wasm._tc_kernel_destroy(inst); },
  };
  return { transport, destroy: () => wasm._tc_kernel_destroy(inst) };
}

describe('W4-T3 (W4-S3): Surface Wave 1 + Wave 2 Tools, 28 Ops / 9 RPCs, LOD Guard & 3D Curve -> Sweep', () => {
  it('1) exposes exact 28 unique surface.* ops (16 W1 + 11 W2 + 1 Interactive) and builds canonical CadTransactions', () => {
    expect(SURFACE_WAVE1_DOMAIN_OP_IDS.length).toBe(16);
    expect(SURFACE_WAVE2_DOMAIN_OP_IDS.length).toBe(11);
    expect(SURFACE_INTERACTIVE_OP_IDS.length).toBe(1);
    expect(SURFACE_ALL_DOMAIN_OP_IDS.length).toBe(28);
    expect(new Set(SURFACE_ALL_DOMAIN_OP_IDS).size).toBe(28);
    expect(SURFACE_READ_RPC_METHODS.length).toBe(9);
    expect(new Set(SURFACE_READ_RPC_METHODS).size).toBe(9);

    for (const opId of SURFACE_ALL_DOMAIN_OP_IDS) {
      const tx = buildSurfaceDomainOpTx(opId, 'TestSurf', { thicknessMm: pvLen(2.5) });
      expect(tx.schemaVersion).toBe(1);
      expect(tx.actor).toBe('UserCard');
      expect(tx.ops.length).toBe(1);
      expect(tx.ops[0]).toMatchObject({ op: 'WorkspaceDomainOp', domainTypeId: opId, name: 'TestSurf' });
    }
  });

  it('2) wraps all 9 cad.surface_* RPC methods with canonical payloads and Q3 TCEX STEP decoding', async () => {
    const called: { method: string; params: Record<string, unknown> }[] = [];
    const transport = createMockTransport(async <T>(method: string, params: Record<string, unknown> = {}) => {
      called.push({ method, params });
      if (method === 'cad.surface_export_step') {
        const ab = buildFakeTcexStepBuffer('ISO-10303-21;\nHEADER;\nEND-ISO-10303-21;');
        return {
          id: called.length,
          result: {
            ok: true, exportedBodyCount: 1, exportedShellCount: 1, totalVolumeMm3: 0,
            warningCode: '', byteLength: 40, quasiUniformSixPoleCount: 0, hasBinaryAttachment: true,
          } as T,
          binaryAttachment: { kind: 'TCEX_STEP' as const, rpcRequestId: called.length, buffer: ab },
        };
      }
      return { id: called.length, result: { ok: true, features: [], curves: [] } as T };
    });
    const store = new WorkspaceStore(new KernelTransportRouter(transport));

    await querySurfaceKeepOutCheck(store, { featureId: 3, minClearanceMm: 12 });
    await querySurfaceDeviationMap(store, { featureId: 3, samplesPerFaceAxis: 3, syntheticPreset: 'CurvedPatch' });
    await querySurfaceThickenCheck(store, { featureId: 3, thicknessMm: 2.5, inward: true });
    const stepOut = await exportSurfaceStepDownload(store, { allowSurfaceShells: true, triggerDownload: false });
    await querySurfaceLodInfo(store, 3);
    await querySurfaceDimensionCheck(store, 3);
    await querySurfaceCurve3DInfo(store, 4);
    await querySurfacePowerShellCheck(store, 3);
    await querySurfaceGetCage(store, { featureId: 3, useActiveLod: true, includeDeviationMap: true });

    expect(called.map((c) => c.method)).toEqual([...SURFACE_READ_RPC_METHODS]);
    expect(stepOut.ok).toBe(true);
    expect(stepOut.hasIsoHeader).toBe(true);
    expect(stepOut.result?.quasiUniformSixPoleCount).toBe(0);
    expect(stepOut.result?.exportedShellCount).toBe(1);
    const stepCall = called.find((c) => c.method === 'cad.surface_export_step');
    expect(stepCall?.params).toMatchObject({ returnBinaryTcex: true, allowSurfaceShells: true, unit: 'MM' });
  });

  it('3) enforces LOD soft warning thresholds (>500q yellow, L2 >2,000q orange) including exact boundaries', () => {
    const mk = (activeEditLevel: number, baseQuadCount: number, l1: number, l2: number, exceeded = false) => ({
      featureId: 1, name: 'T', hasLod: activeEditLevel > 0, activeEditLevel,
      baseQuadCount, predictedL1Quads: l1, predictedL2Quads: l2, storedDeltaCount: 0,
      webLiteSoftBudgetExceeded: exceeded,
    });
    expect(computeLodSoftWarning(mk(0, 160, 640, 2560)).level).toBe('none');
    expect(computeLodSoftWarning(mk(0, 500, 2000, 8000)).level).toBe('none');
    expect(computeLodSoftWarning(mk(0, 501, 2004, 8016)).level).toBe('warn500');
    expect(computeLodSoftWarning(mk(1, 160, 640, 2560)).level).toBe('warn500');
    expect(computeLodSoftWarning(mk(2, 125, 500, 2000, false)).level).toBe('warn500');
    expect(computeLodSoftWarning(mk(2, 160, 640, 2560, true)).level).toBe('warn2000');
    expect(computeLodSoftWarning(mk(2, 126, 504, 2016, false)).level).toBe('warn2000');
  });

  it('4) enforces W4-S0 L0 guard for all 6 cage quick ops and blocks non-L0 calls before transport', async () => {
    const actions: SubDCageQuickAction[] = [
      'PinVertices', 'UnpinVertices', 'ExtrudeFaces', 'Subdivide', 'DeleteFaces', 'SetFaceRegion',
    ];
    for (const act of actions) {
      expect(checkCageQuickOpLodGuard(act, 0).allowed).toBe(true);
      const g1 = checkCageQuickOpLodGuard(act, 1);
      expect(g1.allowed).toBe(false);
      expect(g1.requiresL0).toBe(true);
      expect(checkCageQuickOpLodGuard(act, 2).allowed).toBe(false);
    }

    const callSpy = vi.fn(async () => ({ id: 1, result: { ok: true } })) as unknown as IKernelTransport['call'];
    const store = new WorkspaceStore(new KernelTransportRouter(createMockTransport(callSpy)));
    const blocked = await executeSubDCageQuickOp(store, { featureId: 1, action: 'PinVertices', vertexIndices: [0, 1] }, 1);
    expect(blocked.ok).toBe(false);
    expect(blocked.error).toContain('L0');
    expect(callSpy).not.toHaveBeenCalled();

    const txReg = buildSubDCageQuickOpTx({ featureId: 2, action: 'SetFaceRegion', faceIndices: [0, 1, 0], regionId: 2 });
    expect(txReg.ops[0]).toMatchObject({
      op: 'WorkspaceDomainOp',
      domainTypeId: 'surface.subd_cage_edit',
      params: {
        action: { kind: 'String', val: 'SetFaceRegion' },
        featureId: { kind: 'Integer', val: 2 },
        faceIndices: { kind: 'ObjectIdList', val: [0, 1] },
        regionId: { kind: 'Integer', val: 2 },
      },
    });
  });

  it('5) opens solid.sweep with CircularProfile + pathSketchId via openSweepAlong3DCurve & validates parsers/catalog', () => {
    const store = new WorkspaceStore(new KernelTransportRouter(createMockTransport()));
    store.fsm.enterSubDEditMode('SubDFairing');
    expect(openSweepAlong3DCurve(store, 0)).toBe(false);
    expect(openSweepAlong3DCurve(store, -3)).toBe(false);

    expect(openSweepAlong3DCurve(store, 7, 8.0)).toBe(true);
    expect(store.fsm.mode.value).toBe('Idle3D');
    expect(store.activeCard.value).toMatchObject({
      mode: 'Create',
      typeId: 'solid.sweep',
      initialParams: {
        profileMode: 'CircularProfile',
        circularDiameterMm: 8.0,
        pathSketchId: 7,
      },
    });

    expect(parseSurfaceFeatureId('SURF12')).toBe(12);
    expect(parseSurfaceFeatureId('CURVE3D_9')).toBe(9);
    expect(parseSurfaceFeatureId('B4')).toBe(4);
    expect(parseSurfaceFeatureId('')).toBeUndefined();
    expect(parseIntListStrict('0, 2; 5')).toEqual([0, 2, 5]);
    expect(parseIntListStrict('')).toEqual([]);
    expect(parseEdgePairsText('10-11, 11-12')).toEqual([[10, 11], [11, 12]]);
    expect(parseEdgePairsText('[[0,1],[1,2]]')).toEqual([[0, 1], [1, 2]]);
    expect(parseIntNumberPairsText('0:1, 14:2.5')).toEqual([[0, 1], [14, 2.5]]);
    const basis = computePlaneBasisFromNormal([0, 0, 1]);
    expect(Math.abs(basis.u[0] * basis.v[0] + basis.u[1] * basis.v[1] + basis.u[2] * basis.v[2])).toBeLessThan(1e-9);

    expect(parseStrictInt('')).toBeNull();
    expect(parseStrictInt(' 14 ')).toBe(14);
    expect(parseStrictInt('1.5')).toBeNull();
    expect(parseStrictNumber('')).toBeNull();
    expect(parseStrictNumber('0.15')).toBeCloseTo(0.15, 6);

    // Duplicate surface name disambiguation: B1 -> feature 1, B2 -> feature 2
    const dupSnap: CadContextSnapshotJson = {
      schemaVersion: '1', detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: {
        rollbackIndex: -1, stateHash: 'h2',
        nodes: [
          { id: 1, name: 'SubDTorus', type: 'surface.subd', status: 'OK', quadCount: 160 },
          { id: 2, name: 'SubDTorus', type: 'surface.subd', status: 'OK', quadCount: 160 },
        ],
        activeBodies: [
          { bodyHandle: 'B1', name: 'SubDTorus', isTubeMember: false, isSurfaceShell: false, volumeMm3: 100, comMm: [-220, 0, 0] },
          { bodyHandle: 'B2', name: 'SubDTorus', isTubeMember: false, isSurfaceShell: false, volumeMm3: 100, comMm: [220, 0, 0] },
        ],
      },
      brepWingedGraph: {}, structuredDiagnostics: [],
    };
    expect(resolveSubDNodeForBody(dupSnap, null, dupSnap.parametricDag.activeBodies[0]!)?.id).toBe(1);
    expect(resolveSubDNodeForBody(dupSnap, null, dupSnap.parametricDag.activeBodies[1]!)?.id).toBe(2);

    // Check isSelectedSurfaceOrShell for Tab 7 STEP Q3 auto-routing
    store.snapshot.value = {
      schemaVersion: '1', detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: {
        rollbackIndex: -1, stateHash: 'h',
        nodes: [{ id: 1, name: 'SubDFairing', type: 'SubDSurfaceFeature', status: 'OK', quadCount: 16 }],
        activeBodies: [{ bodyHandle: 'B1', name: 'SubDFairing', isTubeMember: false, isSurfaceShell: true, volumeMm3: 0, comMm: [0, 0, 0] }],
      },
      brepWingedGraph: {}, structuredDiagnostics: [],
    } satisfies CadContextSnapshotJson;
    expect(isSelectedSurfaceOrShell(store)).toBe(true);

    // Verify [S] command catalog contains Sheet Metal + Surface Wave 1-2 commands
    const entries = buildShortcutCommandEntries(
      store,
      { createAndEnterSketchOnTarget: vi.fn() } as never,
      { activate: vi.fn() } as never,
      { onOpenCustomCard: vi.fn() }
    );
    const ids = new Set(entries.map((e) => e.id));
    for (const reqId of [
      'sheet.base_flange', 'sheet.bend_table', 'sheet.fold_sim', 'sheet.export_dxf',
      'surface.subd_primitive', 'surface.subd_torus', 'surface.edit_cage',
      'surface.shrink_wrap_lod', 'surface.auto_push_out', 'surface.subd_thicken',
      'surface.subd_power_shell', 'surface.subd_dimension_solve',
      'surface.subd_3d_curve', 'surface.export_step_q3',
    ]) {
      expect(ids.has(reqId), `Missing [S] command entry: ${reqId}`).toBe(true);
    }
  });

  it('6) runs real WASM Wave 1–2 pipeline via SurfaceSubDTools (Pin/Region -> LOD -> Dim -> PowerShell -> 3DCurve -> STEP Q3)', async () => {
    const { transport, destroy } = await createRealWasmTransport();
    try {
      const store = new WorkspaceStore(new KernelTransportRouter(transport));
      await store.initializeSession();

      // Create CurvedPatch 4x4
      const c1 = await executeSurfaceDomainOp(store, 'surface.subd_primitive', 'UnitPatch', {
        primitiveKind: pvStr('CurvedPatch'), sizeXMm: pvLen(160), sizeYMm: pvLen(120),
        nx: pvInt(4), ny: pvInt(4), bulgeMm: pvLen(16), keepOpenShell: pvBool(true),
      });
      expect(c1.ok).toBe(true);

      // Pin vertex 0 + assign faces 0,1 -> Region #1 via W4-S0 quick op
      const p1 = await executeSubDCageQuickOp(store, { action: 'PinVertices', vertexIndices: [0] }, 0);
      expect(p1.ok).toBe(true);
      const r1 = await executeSubDCageQuickOp(store, { action: 'SetFaceRegion', faceIndices: [0, 1], regionId: 1 }, 0);
      expect(r1.ok).toBe(true);
      const cage = await querySurfaceGetCage(store, { useActiveLod: true });
      expect(cage.ok).toBe(true);
      expect(cage.result?.pinnedVertices).toContain(0);
      expect(cage.result?.faceRegions[0]).toBe(1);

      // Dimensions solve + check (<= 0.015 mm)
      const dimOp = await executeSurfaceDomainOp(store, 'surface.subd_dimension_solve', 'UnitDim', {
        enabled: pvBool(true),
        constraintsJson: pvStr(JSON.stringify([{ id: 1, kind: 'EdgeLengthMm', vA: 0, vB: 1, targetValue: 42.0 }])),
        pinVertices: pvObjList([0]),
        bakeIntoCage: pvBool(false),
      });
      expect(dimOp.ok).toBe(true);
      const dimChk = await querySurfaceDimensionCheck(store);
      expect(dimChk.ok).toBe(true);
      expect(dimChk.result?.maxDistResidualMm).toBeLessThanOrEqual(0.015);

      // Power Shell 5.0 (Variable-t + open face 6) + check
      const psOp = await executeSurfaceDomainOp(store, 'surface.subd_power_shell', 'UnitPS', {
        enabled: pvBool(true), thicknessMm: pvLen(2.5), inward: pvBool(true),
        faceRegionsJson: pvStr(JSON.stringify([[14, 2], [15, 2]])),
        regionThicknessJson: pvStr(JSON.stringify([[1, 3.5], [2, 1.8]])),
        openFaceIndices: pvObjList([6]),
        enableLocalPinchRelief: pvBool(true),
      });
      expect(psOp.ok).toBe(true);
      const psChk = await querySurfacePowerShellCheck(store);
      expect(psChk.ok).toBe(true);
      expect(psChk.result?.piercedFaceCount).toBeGreaterThanOrEqual(1);
      expect(psChk.result?.maxOuterSkinDriftMm).toBeLessThanOrEqual(0.025);

      // Extract 3D Curve + check + Q3 STEP Export (0 6-pole knots + ISO-10303-21)
      const crvOp = await executeSurfaceDomainOp(store, 'surface.subd_3d_curve', 'UnitCurve3D', {
        selectionMode: pvStr('Explicit'),
        edgesJson: pvStr(JSON.stringify([[10, 11], [11, 12], [12, 13], [13, 14]])),
        samplesPerEdge: pvInt(9),
      });
      expect(crvOp.ok).toBe(true);
      const crvChk = await querySurfaceCurve3DInfo(store);
      expect(crvChk.ok).toBe(true);
      expect(crvChk.result?.curveCount).toBe(1);
      expect(crvChk.result?.maxDeviationMm).toBeLessThanOrEqual(0.015);

      const lodChk = await querySurfaceLodInfo(store);
      expect(lodChk.ok).toBe(true);
      const koChk = await querySurfaceKeepOutCheck(store);
      expect(koChk.ok).toBe(true);
      const devChk = await querySurfaceDeviationMap(store, { syntheticPreset: 'CurvedPatch' });
      expect(devChk.ok).toBe(true);
      const thkChk = await querySurfaceThickenCheck(store);
      expect(thkChk.ok).toBe(true);

      const stepOut = await exportSurfaceStepDownload(store, { allowSurfaceShells: true, triggerDownload: false });
      expect(stepOut.ok).toBe(true);
      expect(stepOut.hasIsoHeader).toBe(true);
      expect(stepOut.byteLength).toBeGreaterThan(500);
      expect(stepOut.result?.quasiUniformSixPoleCount).toBe(0);
    } finally {
      destroy();
    }
  });
});
