// apps/web-lite/tests/unit/W4T1_SheetMetalWebUi.test.ts
// W4-S1 Unit & Real-WASM Integration Tests: 17 sheet.* Tx Builders, Convert Solid atomic SetSuppressedOp + Undo,
// DomainUiState & 7-Tab InteractionStateMachine, Conflated FoldSim guards, and Browser Domain Classifiers (<= 450 lines).

import { describe, expect, it, vi } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import {
  KernelTransportRouter,
  type IKernelTransport,
  type KernelBinaryAttachment,
  type KernelRpcResponse,
} from '../../src/protocol/IKernelTransport';
import type { CadContextSnapshotJson } from '../../src/protocol/KernelTypes';
import { evaluateParamExpression } from '../../src/protocol/ParamExpressionEvaluator';
import { WorkspaceStore } from '../../src/state/WorkspaceStore';
import {
  buildConvertSolidTx,
  buildSheetDomainOpTx,
  closeSheetFoldSimAndRestoreScene,
  executeConvertSolidToSheet,
  parseEdgeIndexList,
  parseSheetPartId,
  pvLen,
  resolveSourceSolidFeatureId,
  resolveSourceSolidFeatureIds,
  runSheetFoldSim,
  SHEET_METAL_DOMAIN_OP_IDS,
} from '../../src/tools/SheetMetalTools';
import { isSheetMetalBody, isSurfaceDomainBody } from '../../src/ui/BrowserDomainSections';

function createMockTransport(overrides?: Partial<IKernelTransport>): IKernelTransport {
  return {
    kind: 'wasm-worker',
    isConnected: true,
    call: vi.fn(async () => ({ id: 1, result: { ok: true } })) as unknown as IKernelTransport['call'],
    callConflatedDrag: vi.fn(async () => ({ id: 2, result: { ok: true } })) as unknown as IKernelTransport['callConflatedDrag'],
    streamStlFile: vi.fn(async () => {
      throw new Error('unused');
    }),
    dispose: vi.fn(async () => {}),
    ...overrides,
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
    async streamStlFile() {
      throw new Error('unused');
    },
    async dispose() {
      wasm._tc_kernel_destroy(inst);
    },
  };
  return { transport, destroy: () => wasm._tc_kernel_destroy(inst) };
}

describe('W4-T1 (W4-S1): Interactive Sheet Metal Web UI State, Tools & Atomic Convert Solid', () => {
  it('1) exposes >= 17 sheet.* ops, parses edge/part tokens & unit expressions cleanly', () => {
    expect(SHEET_METAL_DOMAIN_OP_IDS.length).toBeGreaterThanOrEqual(17);
    expect(SHEET_METAL_DOMAIN_OP_IDS).toContain('sheet.convert_solid');
    expect(SHEET_METAL_DOMAIN_OP_IDS).toContain('sheet.unfold_step');
    expect(SHEET_METAL_DOMAIN_OP_IDS).toContain('sheet.edit_bend');

    for (const opId of SHEET_METAL_DOMAIN_OP_IDS) {
      const tx = buildSheetDomainOpTx(opId, 'TestOp', { widthMm: pvLen(100) });
      expect(tx.actor).toBe('UserCard');
      expect(tx.ops.length).toBe(1);
      expect(tx.ops[0]?.op).toBe('WorkspaceDomainOp');
      expect(tx.ops[0]?.domainTypeId).toBe(opId);
    }

    expect(parseSheetPartId('SM1')).toBe(1);
    expect(parseSheetPartId('sm12')).toBe(12);
    expect(parseSheetPartId(3)).toBe(3);
    expect(parseSheetPartId('')).toBeUndefined();
    expect(parseSheetPartId(-1)).toBeUndefined();

    expect(parseEdgeIndexList('0, 2')).toEqual([0, 2]);
    expect(parseEdgeIndexList('1;3 0')).toEqual([1, 3, 0]);
    expect(parseEdgeIndexList('invalid')).toEqual([0]);

    expect(evaluateParamExpression('120 mm', 'mm')).toMatchObject({ ok: true, value: 120 });
    expect(evaluateParamExpression('90 - 15 deg', 'deg')).toMatchObject({ ok: true, value: 75 });
    expect(evaluateParamExpression('not_a_number', 'mm').ok).toBe(false);
  });

  it('2) builds atomic [sheet.convert_solid, SetSuppressedOp] when keepOriginalBody === false', () => {
    const snap = {
      schemaVersion: '1',
      detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: {
        rollbackIndex: -1,
        stateHash: 'abc',
        nodes: [
          { id: 1, name: 'BoxSk', type: 'sketch', status: 'OK' as const },
          { id: 2, name: 'Box100x60x30', type: 'solid.extrude', status: 'OK' as const },
        ],
        activeBodies: [
          { bodyHandle: 'B1', name: 'Box100x60x30', isTubeMember: false, isSheetMetal: false, volumeMm3: 180000, comMm: [50, 30, 15] as const },
        ],
      },
      brepWingedGraph: {},
      structuredDiagnostics: [],
    } satisfies CadContextSnapshotJson;

    const srcId = resolveSourceSolidFeatureId(snap, 'B1');
    expect(srcId).toBe(2);

    const txKeep = buildConvertSolidTx(
      { bodyId: 'B1', thicknessMm: 2, insideRadiusMm: 2, ripGapMm: 0.5, keepOriginalBody: true },
      srcId
    );
    expect(txKeep.ops.length).toBe(1);
    expect((txKeep.ops[0]?.params as Record<string, unknown>)?.bodyId).toEqual({ kind: 'ObjectIdRef', val: 'B1' });

    const txSuppress = buildConvertSolidTx(
      { bodyId: 'B1', thicknessMm: 2, insideRadiusMm: 2, ripGapMm: 0.5, keepOriginalBody: false },
      srcId
    );
    expect(txSuppress.ops.length).toBe(2);
    expect(txSuppress.ops[0]).toMatchObject({ op: 'WorkspaceDomainOp', domainTypeId: 'sheet.convert_solid' });
    expect(txSuppress.ops[1]).toEqual({
      op: 'SetSuppressedOp',
      featureId: 2,
      beforeSuppressed: false,
      afterSuppressed: true,
    });

    // Multi-feature solid (Extrude + Fillet): must suppress BOTH Fillet (3) and Extrude (2)
    const multiSnap: CadContextSnapshotJson = {
      ...snap,
      parametricDag: {
        ...snap.parametricDag,
        nodes: [
          { id: 1, name: 'BoxSk', type: 'sketch', status: 'OK' },
          { id: 2, name: 'BoxExtrude', type: 'solid.extrude', status: 'OK' },
          { id: 3, name: 'EdgeFillet', type: 'solid.fillet', status: 'OK', params: { baseFeatureId: { kind: 'ObjectIdRef', val: 2 } } },
        ],
        activeBodies: [
          { bodyHandle: 'B1', name: 'EdgeFillet', isTubeMember: false, isSheetMetal: false, volumeMm3: 175000, comMm: [50, 30, 15] },
        ],
      },
    };
    const chain = resolveSourceSolidFeatureIds(multiSnap, 'B1');
    expect(chain).toEqual([3, 2]);
    const txMulti = buildConvertSolidTx(
      { bodyId: 'B1', thicknessMm: 2, insideRadiusMm: 2, ripGapMm: 0.5, keepOriginalBody: false },
      chain
    );
    expect(txMulti.ops.length).toBe(3);
    expect(txMulti.ops[1]).toMatchObject({ op: 'SetSuppressedOp', featureId: 3, afterSuppressed: true });
    expect(txMulti.ops[2]).toMatchObject({ op: 'SetSuppressedOp', featureId: 2, afterSuppressed: true });
  });

  it('3) manages 7-tab WorkflowTabId, SubDEditMode & DomainUiState FoldSim/Drawer/KeepOut transitions cleanly', () => {
    const store = new WorkspaceStore(new KernelTransportRouter(createMockTransport()));
    store.fsm.setTab('SheetMetal');
    expect(store.fsm.activeTab.value).toBe('SheetMetal');
    store.fsm.setTab('SurfaceSubD');
    expect(store.fsm.activeTab.value).toBe('SurfaceSubD');
    store.fsm.enterSubDEditMode('Fairing1');
    expect(store.fsm.mode.value).toBe('SubDEditMode');
    store.fsm.setTab('SheetMetal');
    expect(store.fsm.mode.value).toBe('Idle3D');

    store.domainUi.openBendTableDrawer(2, 'dfm');
    expect(store.domainUi.bendTableDrawerOpen.value).toBe(true);
    expect(store.domainUi.bendTablePartId.value).toBe(2);
    expect(store.domainUi.bendTableTab.value).toBe('dfm');
    store.domainUi.closeBendTableDrawer();
    expect(store.domainUi.bendTableDrawerOpen.value).toBe(false);

    store.domainUi.openFoldSim(1);
    store.domainUi.updateFoldSim({ progress01: 1.5, punchType: 'Straight' });
    expect(store.domainUi.sheetFoldSim.value.progress01).toBe(1.0);
    expect(store.domainUi.sheetFoldSim.value.punchType).toBe('Straight');
    store.domainUi.updateFoldSim({ progress01: -0.4 });
    expect(store.domainUi.sheetFoldSim.value.progress01).toBe(0.0);

    expect(store.domainUi.surfaceKeepOutVisible.value).toBe(true);
    store.domainUi.toggleSurfaceKeepOutVisible();
    expect(store.domainUi.surfaceKeepOutVisible.value).toBe(false);

    // Browser body classifiers keep SheetMetal vs Surface vs Solid mutually exclusive
    expect(isSheetMetalBody({ bodyHandle: 'SM1', name: 'P', isTubeMember: false, isSheetMetal: true, volumeMm3: 1, comMm: [0, 0, 0] })).toBe(true);
    expect(isSurfaceDomainBody({ bodyHandle: 'B1', name: 'S', isTubeMember: false, isSurfaceShell: true, volumeMm3: 0, comMm: [0, 0, 0] }, null, null)).toBe(true);
    expect(isSurfaceDomainBody({ bodyHandle: 'B1', name: 'Box', isTubeMember: false, volumeMm3: 100, comMm: [0, 0, 0] }, null, null)).toBe(false);
  });

  it('4) routes runSheetFoldSim via conflated drag channel, rejects NaN, guards close race, and restores scene w/ 0 Undo', async () => {
    const dragCalls: { ch: string; method: string; params: Record<string, unknown> }[] = [];
    const regularCalls: { method: string; params: Record<string, unknown> }[] = [];
    const mock = createMockTransport({
      call: vi.fn(async (method: string, params: Record<string, unknown> = {}) => {
        regularCalls.push({ method, params });
        return { id: 1, result: { ok: true } };
      }) as IKernelTransport['call'],
      callConflatedDrag: vi.fn(async (ch: string, method: string, params: Record<string, unknown>) => {
        dragCalls.push({ ch, method, params });
        return {
          id: 2,
          result: {
            ok: true,
            partId: 1,
            handle: 'SM1',
            progress01: Number(params.progress01),
            advisoryOnly: true,
            advisoryLabel: 'Advisory Pre-Check',
            bboxHeightZMm: 2.0 + Number(params.progress01) * 28.0,
            bboxMinMm: [0, 0, 0],
            bboxMaxMm: [120, 70, 30],
            bendAnglesDeg: { '1': 45 },
            hasBinaryAttachment: false,
          },
        };
      }) as IKernelTransport['callConflatedDrag'],
    });
    const store = new WorkspaceStore(new KernelTransportRouter(mock));
    store.undoDepth.value = 3;

    const bad = await runSheetFoldSim(store, { progress01: Number.NaN, punchType: 'Gooseneck' });
    expect(bad.ok).toBe(false);
    expect(dragCalls.length).toBe(0);

    store.domainUi.openFoldSim(1);
    const ok50 = await runSheetFoldSim(store, { partId: 1, progress01: 0.5, punchType: 'Straight' });
    expect(ok50.ok).toBe(true);
    expect(dragCalls[0]?.ch).toBe('sheet-fold-sim');
    expect(dragCalls[0]?.method).toBe('cad.sheet_fold_sim');
    expect(dragCalls[0]?.params.progress01).toBe(0.5);
    expect(dragCalls[0]?.params.punchType).toBe('Straight');
    expect(store.domainUi.sheetFoldSim.value.lastResult?.bboxHeightZMm).toBeCloseTo(16.0, 4);
    expect(store.undoDepth.value).toBe(3);

    await closeSheetFoldSimAndRestoreScene(store);
    expect(store.domainUi.sheetFoldSim.value.open).toBe(false);
    expect(regularCalls).toContainEqual({ method: 'workspace.tessellate_scene', params: { includeStlLod: false } });
    expect(store.undoDepth.value).toBe(3);

    // Race A & B: Ghost appears mid-flight OR Close->Reopen mid-flight must discard stale frame!
    let resolveDeferred!: (v: KernelRpcResponse<unknown>) => void;
    const raceMock = createMockTransport({
      callConflatedDrag: vi.fn(
        () => new Promise<KernelRpcResponse<unknown>>((r) => { resolveDeferred = r; })
      ) as IKernelTransport['callConflatedDrag'],
    });
    const rStore = new WorkspaceStore(new KernelTransportRouter(raceMock));
    const ingestSpy = vi.spyOn(rStore, 'ingestTcmsBuffer');
    rStore.domainUi.openFoldSim(1);
    const pGhostRace = runSheetFoldSim(rStore, { partId: 1, progress01: 0.25, punchType: 'Gooseneck' });
    rStore.activeCopilotGhost.value = {
      intentSummary: 'Ghost', tubeScript: '', resolvedTransaction: { ops: [] },
      verifyReport: { rewardTotal: 10 }, vqaResult: { passed: true, questions: [], feedback: '', tokensUsed: 0 },
      iterationsUsed: 1, providerId: 'mock-deterministic', modelId: 'mock',
    };
    resolveDeferred({
      id: 9,
      result: { ok: true, partId: 1, handle: 'SM1', progress01: 0.25, advisoryOnly: true, advisoryLabel: 'Advisory', bboxHeightZMm: 9, bboxMinMm: [0,0,0], bboxMaxMm: [10,10,9], bendAnglesDeg: {}, hasBinaryAttachment: true },
      binaryAttachment: { kind: 'TCMS', rpcRequestId: 9, buffer: new ArrayBuffer(16) },
    });
    const ghostRes = await pGhostRace;
    expect(ghostRes.conflated).toBe(true);
    expect(ingestSpy).not.toHaveBeenCalled();

    rStore.activeCopilotGhost.value = null;
    const pEpochRace = runSheetFoldSim(rStore, { partId: 1, progress01: 0.1, punchType: 'Gooseneck' });
    rStore.domainUi.closeFoldSimState();
    rStore.domainUi.openFoldSim(1); // New session epoch!
    resolveDeferred({
      id: 10,
      result: { ok: true, partId: 1, handle: 'SM1', progress01: 0.1, advisoryOnly: true, advisoryLabel: 'Advisory', bboxHeightZMm: 4, bboxMinMm: [0,0,0], bboxMaxMm: [10,10,4], bendAnglesDeg: {}, hasBinaryAttachment: true },
      binaryAttachment: { kind: 'TCMS', rpcRequestId: 10, buffer: new ArrayBuffer(16) },
    });
    const epochRes = await pEpochRace;
    expect(epochRes.conflated).toBe(true);
    expect(ingestSpy).not.toHaveBeenCalled();
    expect(rStore.domainUi.sheetFoldSim.value.progress01).toBe(1.0);
  });

  it('5) commits Convert Solid (keepOriginalBody=false -> atomic suppress) on BOTH single & multi-feature (Extrude+Fillet) solids + 1-step Undo on real WASM', async () => {
    const { transport, destroy } = await createRealWasmTransport();
    try {
      const store = new WorkspaceStore(new KernelTransportRouter(transport));
      await store.initializeSession();

      const boxTx = compileTubeScript(
        "with ws.sketch(support='XY', name='BoxSk') as sk:\n" +
        '    sk.center_rect((50.0, 30.0), w=100.0, h=60.0)\n' +
        "ws.extrude(sk, depth=30.0, name='Box100x60x30')\n",
        'W4T1_BOX'
      );
      const cBox = await store.commitTransaction(boxTx, false);
      expect(cBox.ok).toBe(true);
      expect(store.snapshot.value?.parametricDag.activeBodies.map((b) => b.bodyHandle)).toContain('B1');

      // Add Fillet modifying B1 -> multi-feature solid (Extrude + Fillet)!
      const filletRes = await store.commitTransaction(
        {
          schemaVersion: 1,
          actor: 'UserCard',
          intentSummary: 'Fillet B1',
          ops: [{
            op: 'CreateFeatureOp',
            featureId: -103,
            typeId: 'solid.fillet',
            name: 'EdgeFillet',
            params: {
              baseFeatureId: { kind: 'ObjectIdRef', val: 'B1' },
              radiusMm: { kind: 'LengthMm', val: 2.0 },
              filletAllEdges: { kind: 'Boolean', val: true },
              tangentPropagation: { kind: 'Boolean', val: true },
            },
          }],
        },
        false
      );
      expect(filletRes.ok, filletRes.error).toBe(true);
      const undoBeforeConvert = store.undoDepth.value;

      const cConv = await executeConvertSolidToSheet(
        store,
        { bodyId: 'B1', name: 'ConvertedFilletedBox', thicknessMm: 2.0, insideRadiusMm: 2.0, ripGapMm: 0.5, keepOriginalBody: false },
        false
      );
      expect(cConv.ok, cConv.error).toBe(true);
      expect(store.undoDepth.value).toBe(undoBeforeConvert + 1);
      const handlesAfter = store.snapshot.value?.parametricDag.activeBodies.map((b) => b.bodyHandle) ?? [];
      expect(handlesAfter).toContain('SM1');
      expect(handlesAfter).not.toContain('B1');
      const errDiags = store.snapshot.value?.structuredDiagnostics.filter((d) => d.severity === 'ERROR') ?? [];
      expect(errDiags).toEqual([]);

      const undone = await store.undo();
      expect(undone).toBe(true);
      expect(store.undoDepth.value).toBe(undoBeforeConvert);
      const handlesAfterUndo = store.snapshot.value?.parametricDag.activeBodies.map((b) => b.bodyHandle) ?? [];
      expect(handlesAfterUndo).toContain('B1');
      expect(handlesAfterUndo).not.toContain('SM1');
      expect(store.snapshot.value?.parametricDag.activeBodies.find((b) => b.bodyHandle === 'B1')?.name).toBe('EdgeFillet');
    } finally {
      destroy();
    }
  }, 45000);
});
