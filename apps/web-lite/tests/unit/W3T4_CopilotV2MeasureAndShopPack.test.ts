// apps/web-lite/tests/unit/W3T4_CopilotV2MeasureAndShopPack.test.ts
// C2-S4 Verification on rebuilt tubecad_kernel.wasm: v2 Tube/Solid ops, cad.measure, cad.cut_list_bom,
// cad.export_shop_pack (TCEX_ZIP fmt=3 + Host-FS guard), Self-Measure loop, and GeminiBrowserProvider loopback.

import http, { type IncomingHttpHeaders, type Server } from 'node:http';
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { runBrowserClosedLoop } from '../../src/copilot/BrowserCopilotOrchestrator';
import { GeminiBrowserProvider } from '../../src/copilot/ByokProviders';
import type { CandidateProposal, ICadAiProvider, VisualQaResult } from '../../src/copilot/CopilotTypes';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import type { IKernelTransport, KernelBinaryAttachment, KernelRpcResponse } from '../../src/protocol/IKernelTransport';

async function createWasmDirectTransport(): Promise<{ transport: IKernelTransport; destroy: () => void }> {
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
        const dv = new DataView(ab);
        const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
        if (magic === 'TCEX') {
          const fmt = dv.getUint16(6, true);
          binaryAttachment = {
            kind: fmt === 3 ? 'TCEX_ZIP' : fmt === 2 ? 'TCEX_DXF' : 'TCEX_STEP',
            rpcRequestId: id,
            buffer: ab,
          };
        } else {
          binaryAttachment = { kind: 'TCMS', rpcRequestId: id, buffer: ab };
        }
      }
      return { id, result: parsed.result, error: parsed.error, binaryAttachment };
    },
    async callConflatedDrag() { return null; },
    async streamStlFile() { throw new Error('unused'); },
    async dispose() { wasm._tc_kernel_destroy(inst); },
  };
  return { transport, destroy: () => wasm._tc_kernel_destroy(inst) };
}

describe('W3-T4: AI Co-Pilot v2 Live WASM Kernel (Measure, BOM, TCEX_ZIP, Self-Measure, Gemini Loopback)', () => {
  it('runs RHS Box-Cope, Combine-by-Tube, cad.measure, cad.cut_list_bom, and TCEX_ZIP + Host-FS Guard on real tubecad_kernel.wasm', async () => {
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      // 1. RHS 60x40x3 frame + Box-Cope + Auto EndCap + CornerGusset(Both) verified on WASM -> rewardTotal == 10.0!
      const rhsScript = `
t1 = ws.cut_weld_tube((0, 0, 0), (300, 0, 0), profile='RHS', width=60, height=40, wall=3, alignment='TopFlush', name='RhsHeader')
t2 = ws.cut_weld_tube((150, 0, 0), (150, 260, 0), profile='RHS', width=60, height=40, wall=3, alignment='TopFlush', name='RhsBranch')
ws.notch(t2, t1, weld_gap=1.0)
ws.corner_gusset(t1, t2, leg=85, thickness=4, weld_gap=1.0, chamfer_nose=10, tab_slot=True, tab_target='Both', name='RhsGusset')
ws.end_cap(t2, at_end='Auto', name='AutoEndCap')
`;
      const txRhs = compileTubeScript(rhsScript, 'WASM_RHS_V2');
      const vRep = await transport.call<{ pha1Passed: boolean; rewardTotal: number }>('sandbox.verify_candidate', {
        transaction: txRhs as unknown as Record<string, unknown>,
      });
      expect(vRep.error).toBeUndefined();
      expect(vRep.result!.pha1Passed).toBe(true);
      expect(vRep.result!.rewardTotal).toBe(10.0);

      // Commit RHS frame + plate for Measure, BOM & Shop Pack tests
      const commit1 = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: txRhs as unknown as Record<string, unknown>,
      });
      expect(commit1.result!.committed).toBe(true);

      // 2. cad.measure on WASM: single RHS tube T1 (length == 300 mm) & T1 <-> T2
      const mT1 = await transport.call<{ valid: boolean; lengthMm: number }>('cad.measure', { entityA: 'T1' });
      expect(mT1.result!.valid).toBe(true);
      expect(Math.abs(mT1.result!.lengthMm - 300.0)).toBeLessThanOrEqual(0.01);

      const mNoStl = await transport.call('cad.measure', { entityA: 'T1', entityB: 'STL' });
      expect(mNoStl.error?.data?.errorCode).toBe('ERR_NO_STL_SCAN');

      // 3. cad.cut_list_bom on WASM (strict DEC-SC-004: 0 CutWeld rows in ybcCsv)
      const bom = await transport.call<{
        totalTubeCount: number;
        totalPlateCount: number;
        plateRows: unknown[];
        nonFlatRows: unknown[];
        grandTotalMassKg: number;
        ybcCsv: string;
      }>(
        'cad.cut_list_bom',
        { includeCsv: true }
      );
      expect(bom.result!.totalTubeCount).toBe(2);
      expect(bom.result!.totalPlateCount).toBeGreaterThanOrEqual(1); // AutoEndCap laser-flat DXF
      expect(bom.result!.plateRows.length + bom.result!.nonFlatRows.length).toBeGreaterThanOrEqual(2); // AutoEndCap + RhsGusset
      expect(bom.result!.grandTotalMassKg).toBeGreaterThan(0.5);
      expect(bom.result!.ybcCsv).not.toContain('RhsHeader');

      // 4. cad.export_shop_pack in-memory TCEX_ZIP (formatEnum == 3)
      const sp = await transport.call<{ ok: boolean; inMemory: boolean; tcexFormatEnum: number; tubeStepCount: number; flatPlateDxfCount: number }>(
        'cad.export_shop_pack',
        { packName: 'WasmShopPack', inMemoryZip: true, returnBinaryTcex: true }
      );
      expect(sp.error).toBeUndefined();
      expect(sp.result!.ok).toBe(true);
      expect(sp.result!.inMemory).toBe(true);
      expect(sp.result!.tcexFormatEnum).toBe(3);
      expect(sp.result!.tubeStepCount).toBe(2);
      expect(sp.result!.flatPlateDxfCount).toBeGreaterThanOrEqual(1);
      expect(sp.binaryAttachment?.kind).toBe('TCEX_ZIP');
      const payloadU8 = new Uint8Array(sp.binaryAttachment!.buffer);
      expect(payloadU8[16]).toBe(0x50); // 'P'
      expect(payloadU8[17]).toBe(0x4b); // 'K'
      expect(payloadU8[18]).toBe(0x03);
      expect(payloadU8[19]).toBe(0x04);

      // 5. Host-FS guard inside WASM blocks disk outputDir with -32000 / ERR_WS_HOST_FS_DISABLED
      const blocked = await transport.call('cad.export_shop_pack', { outputDir: '../../evil_escape' });
      expect(blocked.error?.code).toBe(-32000);
      expect(blocked.error?.data?.errorCode).toBe('ERR_WS_HOST_FS_DISABLED');
    } finally {
      destroy();
    }
  });

  it('executes Self-Measure read-only loop (<= 2 rounds, rejects mutate tools) & GeminiBrowserProvider loopback HTTP mock', async () => {
    const { transport, destroy } = await createWasmDirectTransport();
    let server: Server | null = null;
    try {
      // Seed a plate B1 (height 10 mm) + RHS tube T1 at Z=40 (gap = 20 mm)
      const seedTx = compileTubeScript(`
with ws.sketch('XY') as sk:
    sk.center_rect((0, 0), w=80, h=40)
ws.extrude(sk, depth=10.0, name='BasePlate')
ws.cut_weld_tube((-40, 0, 40), (40, 0, 40), profile='RHS', width=40, height=20, wall=2.5, name='TopRail')
`, 'Seed');
      await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: seedTx as unknown as Record<string, unknown>,
      });

      // 1. Self-Measure loop via Mock tool-calling provider: Round 1 requests cad.measure + forbidden mutate tool; Round 2 emits TubeScript using measured gap!
      let callIdx = 0;
      const selfMeasureProvider: ICadAiProvider = {
        kind: 'mock-deterministic',
        modelId: 'self-measure-mock',
        supportsVision: false,
        async generateCandidates(_spec, snapshot): Promise<readonly CandidateProposal[]> {
          callIdx += 1;
          if (callIdx === 1) {
            return [{
              kind: 'tool_call',
              payload: [
                { tool: 'cad.measure', params: { entityA: 'B1', entityB: 'T1' } },
                { tool: 'workspace.stage_or_commit', params: {} }, // MUST be blocked!
              ],
              rationale: 'Measure clearance before extrude',
              promptTokens: 10,
              completionTokens: 10,
            }];
          }
          const obs = snapshot.measureObservations ?? [];
          expect(obs.length).toBe(2);
          const dist = ((obs[0] as { result?: { minDistanceMm?: number } }).result?.minDistanceMm) ?? 0;
          expect(Math.abs(dist - 20.0)).toBeLessThanOrEqual(0.01);
          expect(String((obs[1] as { error?: string }).error)).toContain('ERR_TOOL_NOT_ALLOWED_IN_MEASURE_PHASE');
          return [{
            kind: 'tubescript',
            payload: `
with ws.sketch('XY') as sk:
    sk.center_rect((0, 0), w=30, h=30)
ws.extrude(sk, depth=${dist.toFixed(2)}, from_offset=10.0, name='MeasuredSpacer')
`,
            rationale: 'Synthesized from cad.measure observation',
            promptTokens: 12,
            completionTokens: 12,
          }];
        },
        async visualQaVerify(): Promise<VisualQaResult> {
          return { passed: true, questions: [], feedback: '', tokensUsed: 0 };
        },
      };

      const ac = new AbortController();
      const loopOut = await runBrowserClosedLoop(transport, selfMeasureProvider, { prompt: 'Build spacer between B1 and T1' }, {
        enableVisualQa: false,
        stageGhost: false,
        signal: ac.signal,
      });
      expect(loopOut.passed).toBe(true);
      expect(callIdx).toBe(2);

      // 2. GeminiBrowserProvider loopback HTTP mock: verifies x-goog-api-key, systemInstruction, retry 429, and multi-turn tool_call -> tubescript
      let httpHits = 0;
      const seenHeaders: IncomingHttpHeaders[] = [];
      const seenBodies: Record<string, unknown>[] = [];
      server = http.createServer((req, res) => {
        let body = '';
        req.on('data', (chunk) => { body += String(chunk); });
        req.on('end', () => {
          httpHits += 1;
          seenHeaders.push(req.headers);
          seenBodies.push(JSON.parse(body) as Record<string, unknown>);
          if (httpHits === 1) {
            res.writeHead(429, { 'Content-Type': 'application/json', 'Retry-After': '0' });
            res.end(JSON.stringify({ error: { message: 'rate limit' } }));
            return;
          }
          const replyText = httpHits === 2
            ? '```json\n{"tool_calls": [{"tool": "cad.measure", "params": {"entityA": "B1", "entityB": "T1"}}]}\n```'
            : '```python\nwith ws.sketch("XY") as sk:\n    sk.center_rect((0,0), w=24, h=24)\nws.extrude(sk, depth=12.0, name="GeminiSpacer")\n```';
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            candidates: [{ content: { parts: [{ text: replyText }] } }],
            usageMetadata: { totalTokenCount: 42 },
          }));
        });
      });
      await new Promise<void>((resolve) => server!.listen(0, '127.0.0.1', () => resolve()));
      const port = (server.address() as { port: number }).port;

      // Test GeminiBrowserProvider directly with loopback (note: ByokHttpTransport permits https or localhost/127.0.0.1 — let's test if allowed!)
      const gemini = new GeminiBrowserProvider('gemini-2.5-pro', `http://127.0.0.1:${port}`, 'TEST_FAKE_KEY_999', false);
      const gemLoop = await runBrowserClosedLoop(transport, gemini, { prompt: 'Measure then extrude spacer' }, {
        enableVisualQa: false,
        stageGhost: false,
        signal: ac.signal,
      });
      expect(gemLoop.passed).toBe(true);
      expect(httpHits).toBe(3); // 1x 429 retry + 1x tool_call + 1x final tubescript
      expect(seenHeaders[1]?.['x-goog-api-key']).toBe('TEST_FAKE_KEY_999');
      expect(seenBodies[1]?.systemInstruction).toBeDefined();
    } finally {
      if (server) await new Promise<void>((resolve) => server!.close(() => resolve()));
      destroy();
    }
  });
});
