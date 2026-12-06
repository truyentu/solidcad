// apps/web-lite/tests/unit/W3T3_ClosedLoopRealWasm.test.ts
// W3-T3: Closed-Loop Self-Repair (<=3 rounds), Best-of-2, Scan UpToStl + probeScanHeightGrid & 3-Round Exhaustion on Real Wasm.

import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { runBrowserClosedLoop } from '../../src/copilot/BrowserCopilotOrchestrator';
import type { CandidateProposal, ICadAiProvider, VisualQaResult } from '../../src/copilot/CopilotTypes';
import { evaluateSensorVqaInMemory, MockDeterministicProvider } from '../../src/copilot/MockDeterministicProvider';
import { probeScanHeightGrid } from '../../src/copilot/PromptBuilder';
import type { IKernelTransport, KernelRpcResponse, StreamStlFinishPayload } from '../../src/protocol/IKernelTransport';
import type { CadContextSnapshotJson } from '../../src/protocol/KernelTypes';
import { decodeTcmsPacket, TcmsFlags } from '../../src/protocol/TcmsDecoder';

function buildWavyStlBytes(): Uint8Array {
  // Flat-plus-gently-wavy 120x120 STL scan surface centered at Z ~ 12..14 mm
  const tris: number[][] = [];
  const N = 6;
  const step = 20;
  for (let ix = 0; ix < N; ix++) {
    for (let iy = 0; iy < N; iy++) {
      const x0 = -60 + ix * step; const x1 = x0 + step;
      const y0 = -60 + iy * step; const y1 = y0 + step;
      const zFn = (x: number, y: number) => 12.0 + 1.5 * Math.sin(x * 0.04) * Math.cos(y * 0.04);
      const z00 = zFn(x0, y0); const z10 = zFn(x1, y0); const z11 = zFn(x1, y1); const z01 = zFn(x0, y1);
      tris.push([x0, y0, z00, x1, y0, z10, x1, y1, z11]);
      tris.push([x0, y0, z00, x1, y1, z11, x0, y1, z01]);
    }
  }
  const buf = new ArrayBuffer(84 + tris.length * 50);
  const dv = new DataView(buf);
  dv.setUint32(80, tris.length, true);
  let off = 84;
  for (const t of tris) {
    dv.setFloat32(off + 0, 0, true); dv.setFloat32(off + 4, 0, true); dv.setFloat32(off + 8, 1, true);
    for (let k = 0; k < 9; k++) dv.setFloat32(off + 12 + k * 4, t[k]!, true);
    off += 50;
  }
  return new Uint8Array(buf);
}

async function createNodeWasmTransport(): Promise<{ transport: IKernelTransport; dispose: () => void }> {
  const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
  const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
  const wasm = await modFactory();
  const inst = wasm._tc_kernel_create() >>> 0;
  const enc = new TextEncoder();
  const dec = new TextDecoder();
  let reqId = 0;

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
        id: number; result?: T; error?: { code: number; message: string; data?: { errorCode?: string } };
      };
      const bLen = wasm._tc_take_binary_frame_len(inst) >>> 0;
      let binaryAttachment: KernelRpcResponse<T>['binaryAttachment'];
      if (bLen > 0) {
        const bPtr = wasm._tc_take_binary_frame_ptr(inst) >>> 0;
        const copyBuf = wasm.HEAPU8.slice(bPtr, bPtr + bLen).buffer;
        wasm._tc_clear_binary_frame(inst);
        binaryAttachment = { kind: 'TCMS', rpcRequestId: id, buffer: copyBuf };
      }
      return { id: parsed.id, result: parsed.result, error: parsed.error, binaryAttachment };
    },
    callConflatedDrag: () => Promise.resolve(null),
    async streamStlFile(file: File): Promise<KernelRpcResponse<StreamStlFinishPayload>> {
      const buf = new Uint8Array(await file.arrayBuffer());
      const beg = await transport.call<{ streamId: number }>('scan.stream_begin', {
        totalFileBytes: buf.byteLength,
        fileName: file.name,
      });
      const streamId = beg.result!.streamId >>> 0;
      const scratchPtr = wasm._tc_alloc(24 + buf.byteLength) >>> 0;
      wasm.HEAPU8.set(buf, scratchPtr + 24);
      wasm._tc_stl_stream_push(inst, streamId, ++reqId, 0, scratchPtr, buf.byteLength);
      wasm._tc_free(scratchPtr);
      return transport.call<StreamStlFinishPayload>('scan.stream_finish', { streamId, buildBvh: true, returnStlLodTcms: false });
    },
    async dispose() { wasm._tc_kernel_destroy(inst); },
  };
  return { transport, dispose: () => wasm._tc_kernel_destroy(inst) };
}

describe('W3-T3: Closed-Loop Self-Repair, Best-of-2 & Scan UpToStl on Real tubecad_kernel.wasm', () => {
  it('self-repairs Roll Cage MinClamp + OuterDiameter notch in 2 rounds (R=10.0, VQA 5/5, HasGhost TCMS)', async () => {
    const { transport, dispose } = await createNodeWasmTransport();
    try {
      const faultyScript = `
t1 = ws.bent_tube(pi_points=[(-90.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 280.0, 0.0)],
                  od=48.3, wall=3.0, clr=110.0, min_clamp=85.0, role='MainHoop', name='MainHoop')
t2 = ws.cut_weld_tube(start=(-130.0, 0.0, 0.0), end=(-130.0, 200.0, 0.0),
                      od=38.0, wall=2.5, role='CrossBar', name='CrossBrace')
ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.5)
`;
      const prov = new MockDeterministicProvider();
      const out = await runBrowserClosedLoop(
        transport,
        prov,
        {
          prompt: 'Build roll cage hoop with cross brace and Laser ID notch',
          faulty_initial_tubescript: faultyScript,
          focus_handles: ['T1'],
        },
        { nCandidates: 1, maxRepairRounds: 3, enableVisualQa: true, stageGhost: true, signal: new AbortController().signal }
      );

      expect(out.passed).toBe(true);
      expect(out.iterationsUsed).toBe(2);
      expect(out.history[0]!.pha1Passed).toBe(false);
      expect(out.bestRewardTotal).toBe(10.0);
      expect(out.verifyReport!.dfmSummary!.maxLaserInnerPenetrationMm).toBeLessThanOrEqual(1e-3);
      expect(out.vqaResult.passed).toBe(true);
      expect(out.orthoPngBase64).toBeDefined();
      expect(out.hlrSvgContent).toContain('<svg');
      expect(out.stagedTcmsBuffer).toBeDefined();
      const pkt = decodeTcmsPacket(out.stagedTcmsBuffer!);
      expect((pkt.flags & TcmsFlags.HasGhost) !== 0).toBe(true);
    } finally {
      dispose();
    }
  }, 60000);

  it('ranks Best-of-2 candidates strictly by (pha1Passed, rewardTotal) and selects the DFM-valid candidate', async () => {
    const { transport, dispose } = await createNodeWasmTransport();
    try {
      const subopt = `
t1 = ws.cut_weld_tube(start=(-200,0,0), end=(200,0,0), od=48.3, wall=3.0)
t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,180,0), od=38.0, wall=2.5)
ws.notch(branch=t2, header=t1, mode='OuterDiameter')
`;
      const optimal = `
t1 = ws.cut_weld_tube(start=(-200,0,0), end=(200,0,0), od=48.3, wall=3.0)
t2 = ws.cut_weld_tube(start=(0,0,0), end=(0,180,0), od=38.0, wall=2.5)
ws.notch(branch=t2, header=t1, mode='InnerDiameter')
`;
      const prov = new MockDeterministicProvider();
      const out = await runBrowserClosedLoop(
        transport,
        prov,
        { prompt: 'T-junction tube', suboptimal_tubescript: subopt, canonical_tubescript: optimal },
        { nCandidates: 2, maxRepairRounds: 1, enableVisualQa: true, stageGhost: false, signal: new AbortController().signal }
      );
      expect(out.passed).toBe(true);
      expect(out.iterationsUsed).toBe(1);
      expect(out.bestRewardTotal).toBe(10.0);
      expect(out.bestTubeScript).toContain('InnerDiameter');
    } finally {
      dispose();
    }
  }, 45000);

  it('probes 3x3 scan elevation grid & verifies UpToStl + M8 HoleWizard with 0 STL/wrench collisions', async () => {
    const { transport, dispose } = await createNodeWasmTransport();
    try {
      const stl = buildWavyStlBytes();
      const stlFile = new File([stl.buffer as ArrayBuffer], 'wavy_test.stl', { type: 'application/octet-stream' });
      const fin = await transport.streamStlFile(stlFile);
      expect(fin.error).toBeUndefined();

      const snap = await transport.call<CadContextSnapshotJson>('workspace.capture_snapshot', { detailLevel: 'Standard' });
      const hits = await probeScanHeightGrid((m, p) => transport.call(m, p), snap.result!);
      expect(hits.length).toBe(9);

      const prov = new MockDeterministicProvider();
      const out = await runBrowserClosedLoop(
        transport,
        prov,
        { prompt: 'Build scan-referenced UpToStl boss with M8 hole above STL surface' },
        { nCandidates: 1, maxRepairRounds: 2, enableVisualQa: true, stageGhost: false, signal: new AbortController().signal }
      );
      expect(out.passed).toBe(true);
      expect(out.bestRewardTotal).toBe(10.0);
      expect(out.verifyReport!.dfmSummary!.stlCollisionCount).toBe(0);
      expect(out.verifyReport!.dfmSummary!.wrenchCollisionCount).toBe(0);
    } finally {
      dispose();
    }
  }, 45000);

  it('stops cleanly after 3-round exhaustion without mutating baseline workspace stateHash', async () => {
    const { transport, dispose } = await createNodeWasmTransport();
    try {
      const hashBefore = (await transport.call<CadContextSnapshotJson>('workspace.capture_snapshot', { detailLevel: 'Compact' }))
        .result!.parametricDag.stateHash;

      const brokenProvider: ICadAiProvider = {
        kind: 'openai',
        modelId: 'broken-mock',
        supportsVision: false,
        async generateCandidates(): Promise<readonly CandidateProposal[]> {
          return [{ kind: 'tubescript', payload: "ws.fillet(edges=['B99.E99'], radius=5.0)", rationale: 'always bad', promptTokens: 5, completionTokens: 5 }];
        },
        async visualQaVerify(spec, _snap, rep): Promise<VisualQaResult> {
          return evaluateSensorVqaInMemory(spec, rep);
        },
      };

      const out = await runBrowserClosedLoop(
        transport,
        brokenProvider,
        { prompt: 'Impossible fillet' },
        { nCandidates: 1, maxRepairRounds: 3, enableVisualQa: true, stageGhost: true, signal: new AbortController().signal }
      );
      expect(out.passed).toBe(false);
      expect(out.iterationsUsed).toBe(3);

      const hashAfter = (await transport.call<CadContextSnapshotJson>('workspace.capture_snapshot', { detailLevel: 'Compact' }))
        .result!.parametricDag.stateHash;
      expect(hashAfter).toBe(hashBefore);
    } finally {
      dispose();
    }
  }, 30000);

  it('clears C++ m_stagedPreview if AbortSignal fires while GhostPreview stage_or_commit is in flight', async () => {
    const { transport, dispose } = await createNodeWasmTransport();
    try {
      const abortCtrl = new AbortController();
      const interceptedTransport: IKernelTransport = {
        ...transport,
        async call<T = unknown>(method: string, params: Record<string, unknown> = {}): Promise<KernelRpcResponse<T>> {
          const res = await transport.call<T>(method, params);
          if (method === 'workspace.stage_or_commit' && params.stageMode === 'GhostPreview') {
            abortCtrl.abort(); // Simulate user pressing Esc/Cancel while stage_or_commit is in flight
          }
          return res;
        },
      };

      const prov = new MockDeterministicProvider();
      const out = await runBrowserClosedLoop(
        interceptedTransport,
        prov,
        { prompt: 'Create a 6 mm slotted mounting bracket plate' },
        { nCandidates: 1, maxRepairRounds: 1, enableVisualQa: false, stageGhost: true, signal: abortCtrl.signal }
      );
      expect(out.cancelled).toBe(true);
      expect(out.passed).toBe(false);

      // Follow-up tessellate_scene MUST NOT resurrect the cancelled GhostPreview!
      const after = await transport.call('workspace.tessellate_scene', {});
      const flags = decodeTcmsPacket(after.binaryAttachment!.buffer).flags;
      expect((flags & TcmsFlags.HasGhost) === 0).toBe(true);
    } finally {
      dispose();
    }
  }, 30000);
});
