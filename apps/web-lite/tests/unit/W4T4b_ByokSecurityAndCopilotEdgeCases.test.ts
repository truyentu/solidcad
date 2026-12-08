// apps/web-lite/tests/unit/W4T4b_ByokSecurityAndCopilotEdgeCases.test.ts
// Independent Skeptical Review TDD: BYOK Security Hardening (redactApiKey encodings, URL query/fragment rejection),
// Base URL Subpath Normalization (/v1beta, /v1, bare Ollama root), CORS fetch error, CopilotContextBuilder cross-domain
// surface/cage guards, Self-Measure empty-workspace & defensive formatters, and sequential 4-preset real WASM stress.

import http, { type IncomingHttpHeaders, type Server } from 'node:http';
import type { AddressInfo } from 'node:net';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { runBrowserClosedLoop, shouldSkipHeavyHlrForScene } from '../../src/copilot/BrowserCopilotOrchestrator';
import { CopilotController } from '../../src/copilot/CopilotController';
import { probeByokProviderConnection } from '../../src/copilot/ByokConnectionProbe';
import { validateProviderBaseUrl } from '../../src/copilot/ByokHttpTransport';
import { redactApiKey } from '../../src/copilot/ByokKeyVault';
import { AnthropicBrowserProvider, GeminiBrowserProvider, OpenAiCompatibleBrowserProvider } from '../../src/copilot/ByokProviders';
import { buildCopilotLiveContext, buildCopilotTaskSpecFromContext, type CopilotContextSource } from '../../src/copilot/CopilotContextBuilder';
import { MockDeterministicProvider } from '../../src/copilot/MockDeterministicProvider';
import { KernelTransportRouter, type IKernelTransport, type KernelBinaryAttachment, type KernelRpcResponse } from '../../src/protocol/IKernelTransport';
import type { CadContextSnapshotJson } from '../../src/protocol/KernelTypes';
import { WorkspaceStore } from '../../src/state/WorkspaceStore';
import { formatSelfMeasureObservation, LIVE_SELF_MEASURE_BUTTONS } from '../../src/ui/CopilotSelfMeasurePanel';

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
        result?: T; error?: { code: number; message: string; data?: { errorCode?: string } };
      };
      let binaryAttachment: KernelBinaryAttachment | undefined;
      const binLen = wasm._tc_take_binary_frame_len(inst) >>> 0;
      if (binLen > 0) {
        const binPtr = wasm._tc_take_binary_frame_ptr(inst) >>> 0;
        binaryAttachment = { kind: 'TCMS', rpcRequestId: id, buffer: wasm.HEAPU8.slice(binPtr, binPtr + binLen).buffer };
        wasm._tc_clear_binary_frame(inst);
      }
      return { id, result: parsed.result, error: parsed.error, binaryAttachment };
    },
    async callConflatedDrag() { return null; },
    async streamStlFile() { throw new Error('unused'); },
    async dispose() { wasm._tc_kernel_destroy(inst); },
  };
  return { transport, destroy: () => wasm._tc_kernel_destroy(inst) };
}

const MINIMAL_SNAP: CadContextSnapshotJson = {
  schemaVersion: 'cad_context_snapshot.v1',
  detailLevel: 'Standard',
  globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
  parametricDag: { rollbackIndex: -1, stateHash: 'h0', nodes: [], activeBodies: [] },
  brepWingedGraph: {},
  structuredDiagnostics: [],
};

describe('W4-T4b: BYOK Security Hardening, URL Subpath Normalization, Context Cross-Domain & Sequential Real WASM', () => {
  let server: Server;
  let baseUrl = '';
  const hits: { method: string; url: string; headers: IncomingHttpHeaders }[] = [];

  beforeAll(async () => {
    server = http.createServer((req, res) => {
      req.on('data', () => {});
      req.on('end', () => {
        const url = req.url ?? '/';
        hits.push({ method: req.method ?? 'GET', url, headers: req.headers });

        // Reject duplicated /v1beta/v1beta or /v1/v1 paths (mirrors real Gemini/Anthropic APIs)
        if (url.includes('/v1beta/v1beta/') || url.includes('/v1/v1/')) {
          res.writeHead(404, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ error: `Duplicate version path: ${url}` }));
          return;
        }
        // Real Ollama does NOT serve bare /models or /chat/completions at root without /v1
        if (url === '/models' || url === '/chat/completions') {
          res.writeHead(404, { 'Content-Type': 'text/plain' });
          res.end('404 page not found');
          return;
        }
        if (req.method === 'GET') {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(url.includes('/v1beta/models/')
            ? JSON.stringify({ name: 'models/gemini-2.5-pro' })
            : JSON.stringify({ data: [{ id: 'm1' }] }));
          return;
        }
        if (url === '/v1beta/models/gemini-2.5-pro:generateContent') {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ candidates: [{ content: { parts: [{ text: "```python\nws.fillet(edges=['B1.E1'], radius=2)\n```" }] } }] }));
          return;
        }
        if (url === '/anthropic/v1/messages' || url === '/v1/messages') {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ content: [{ type: 'text', text: "```python\nws.fillet(edges=['B1.E1'], radius=2)\n```" }] }));
          return;
        }
        if (url === '/v1/chat/completions') {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ choices: [{ message: { content: "```python\nws.fillet(edges=['B1.E1'], radius=2)\n```" } }] }));
          return;
        }
        res.writeHead(404);
        res.end('Not found');
      });
    });
    await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
    baseUrl = `http://127.0.0.1:${(server.address() as AddressInfo).port}`;
  });

  afterAll(async () => {
    await new Promise<void>((resolve) => server.close(() => resolve()));
  });

  it('redacts raw, uppercase/lowercase percent-encoded, JSON-escaped & regex-special API keys and blocks query/fragment in Base URL', () => {
    const specialKey = 'sk-test+key/abc?x=$1*[9](a)';
    const upperEnc = encodeURIComponent(specialKey);
    const lowerEnc = upperEnc.replace(/%[0-9A-F]{2}/g, (m) => m.toLowerCase());
    const jsonEsc = specialKey.replace(/\//g, '\\/');
    const sample = `raw=${specialKey} upper=${upperEnc} lower=${lowerEnc} json=${jsonEsc}`;

    const red = redactApiKey(sample, [specialKey]);
    expect(red).not.toContain(specialKey);
    expect(red).not.toContain(upperEnc);
    expect(red).not.toContain(lowerEnc);
    expect(red).not.toContain(jsonEsc);
    expect(red).toContain('***REDACTED***');

    // validateProviderBaseUrl MUST reject query string (?key=...) and fragment (#...) without echoing secret!
    const qUrl = validateProviderBaseUrl('gemini', 'https://generativelanguage.googleapis.com?key=AIzaLeakSecret999');
    expect(qUrl.ok).toBe(false);
    expect(qUrl.error ?? '').toContain('ERR_BYOK_URL');
    expect(qUrl.error ?? '').not.toContain('AIzaLeakSecret999');

    const hUrl = validateProviderBaseUrl('openai', 'https://api.openai.com/v1#sk-frag-secret-888');
    expect(hUrl.ok).toBe(false);
    expect(hUrl.error ?? '').not.toContain('sk-frag-secret-888');

    const badUrl = validateProviderBaseUrl('openai', 'ht!tp://bad host?key=sk-malformed-777');
    expect(badUrl.ok).toBe(false);
    expect(badUrl.error ?? '').not.toContain('sk-malformed-777');
  });

  it('normalizes trailing /v1beta (Gemini), /v1 (Anthropic), bare root (Ollama) & handles CORS TypeError cleanly', async () => {
    hits.length = 0;

    // 1. Gemini with /v1beta and /v1beta/
    const gemProbe = await probeByokProviderConnection({
      providerKind: 'gemini', modelId: 'gemini-2.5-pro', baseUrl: `${baseUrl}/v1beta/`, apiKey: 'AIza-subpath-1234',
    });
    expect(gemProbe.ok, gemProbe.message).toBe(true);
    expect(hits[hits.length - 1]!.url).toBe('/v1beta/models/gemini-2.5-pro');

    const gemProv = new GeminiBrowserProvider('gemini-2.5-pro', `${baseUrl}/v1beta/`, 'AIza-subpath-1234', false);
    const gemCands = await gemProv.generateCandidates({ prompt: 'fillet' }, MINIMAL_SNAP, 1, null, new AbortController().signal);
    expect(String(gemCands[0]!.payload)).toContain('ws.fillet');
    expect(hits[hits.length - 1]!.url).toBe('/v1beta/models/gemini-2.5-pro:generateContent');

    // 2. Anthropic with /v1 and /anthropic/v1/
    const antProbe = await probeByokProviderConnection({
      providerKind: 'anthropic', modelId: 'claude-sonnet-4-5', baseUrl: `${baseUrl}/anthropic/v1/`, apiKey: 'sk-ant-subpath-1234',
    });
    expect(antProbe.ok, antProbe.message).toBe(true);
    expect(hits[hits.length - 1]!.url).toBe('/anthropic/v1/models');

    const antProv = new AnthropicBrowserProvider('claude-sonnet-4-5', `${baseUrl}/anthropic/v1/`, 'sk-ant-subpath-1234', false);
    const antCands = await antProv.generateCandidates({ prompt: 'fillet' }, MINIMAL_SNAP, 1, null, new AbortController().signal);
    expect(String(antCands[0]!.payload)).toContain('ws.fillet');
    expect(hits[hits.length - 1]!.url).toBe('/anthropic/v1/messages');

    // 3. Ollama with bare root http://127.0.0.1:PORT (no /v1) -> normalizes to /v1/models & /v1/chat/completions
    const ollProbe = await probeByokProviderConnection({
      providerKind: 'ollama', modelId: 'qwen2.5-coder:14b', baseUrl: `${baseUrl}/`, apiKey: '',
    });
    expect(ollProbe.ok, ollProbe.message).toBe(true);
    expect(hits[hits.length - 1]!.url).toBe('/v1/models');

    const ollProv = new OpenAiCompatibleBrowserProvider('ollama', 'qwen2.5-coder:14b', `${baseUrl}/`, '', false);
    const ollCands = await ollProv.generateCandidates({ prompt: 'fillet' }, MINIMAL_SNAP, 1, null, new AbortController().signal);
    expect(String(ollCands[0]!.payload)).toContain('ws.fillet');
    expect(hits[hits.length - 1]!.url).toBe('/v1/chat/completions');

    // 4. Simulated browser CORS failure (TypeError: Failed to fetch) on Anthropic & Ollama
    const corsSecret = 'sk-ant-cors-secret-5555';
    const antCors = await probeByokProviderConnection(
      { providerKind: 'anthropic', modelId: 'claude-sonnet-4-5', baseUrl: 'https://api.anthropic.com/v1', apiKey: corsSecret },
      { fetchImpl: async () => { throw new TypeError(`Failed to fetch with ${corsSecret}`); } }
    );
    expect(antCors.ok).toBe(false);
    expect(antCors.message).toContain('Network/CORS');
    expect(antCors.message).not.toContain(corsSecret);
    expect(antCors.corsHelpCommand).toBeUndefined();

    const ollCors = await probeByokProviderConnection(
      { providerKind: 'ollama', modelId: 'qwen', baseUrl: 'http://127.0.0.1:11434/v1', apiKey: '' },
      { fetchImpl: async () => { throw new TypeError('Failed to fetch'); } }
    );
    expect(ollCors.ok).toBe(false);
    expect(ollCors.corsHelpCommand).toContain('OLLAMA_ORIGINS');
  });

  it('prevents cross-domain focus_handles leaks for Surface B1 & SubDEditMode cage selections, counts mixed surfaces accurately & guards Self-Measure formatters', () => {
    const snap: CadContextSnapshotJson = {
      schemaVersion: 'cad_context_snapshot.v1',
      detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: {
        rollbackIndex: -1, stateHash: 'h2',
        nodes: [
          { id: 1, name: 'FairingThick', type: 'surface.subd', quadCount: 16 },
          { id: 2, name: 'FairingOpen', type: 'surface.subd', quadCount: 24 },
          { id: 3, name: 'BracketSM', handle: 'SM1', type: 'sheet.part', bendCount: 2 },
        ],
        activeBodies: [
          { bodyHandle: 'B1', name: 'FairingThick', isTubeMember: false, isSurfaceShell: true, volumeMm3: 12000, comMm: [0, 0, 0] },
          { bodyHandle: 'SM1', name: 'BracketSM', isTubeMember: false, isSheetMetal: true, volumeMm3: 8000, comMm: [200, 0, 0] },
        ],
      },
      brepWingedGraph: {},
      structuredDiagnostics: [],
    };

    // Mixed surfaces: 1 thickened body B1 + 1 unthickened Sub-D node FairingOpen -> counts.surfaces MUST be 2
    const surfBodySrc: CopilotContextSource = {
      snapshot: snap, latestTcms: null,
      selectedEntity: { tier: 4, category: 'SolidBody', handle: 'B1', ownerHandle: 'B1', objectId: 1, label: 'Surface B1', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 0 },
      activeTab: 'SurfaceSubD', mode: 'Idle3D', activeSubDFeatureId: 1, activeSubDLodLevel: 0,
      subdCageSelection: { mode: 'Vertex', vertices: [], edges: [], faces: [] }, foldSimOpen: false,
    };
    const surfCtx = buildCopilotLiveContext(surfBodySrc);
    expect(surfCtx.counts.surfaces).toBe(2);

    // Selecting Surface body B1 then asking for Sheet Metal -> MUST NOT leak B1 into focus_handles
    const smFromSurf = buildCopilotTaskSpecFromContext(surfBodySrc, 'Create a Sheet Metal U-channel bracket with edge flanges');
    expect(smFromSurf.tier).toBe('SM');
    expect(smFromSurf.focus_handles).toBeUndefined();
    expect(smFromSurf.active_user_selection).toEqual([]);

    // SubDEditMode with cage vertices selected (selectedEntity === null) + Sheet Metal prompt -> MUST NOT leak SURF1.V0
    const editCageSrc: CopilotContextSource = {
      ...surfBodySrc, mode: 'SubDEditMode', selectedEntity: null,
      subdCageSelection: { mode: 'Vertex', vertices: [0, 3], edges: [], faces: [] },
    };
    const smFromCage = buildCopilotTaskSpecFromContext(editCageSrc, 'Create a Sheet Metal Hem panel');
    expect(smFromCage.tier).toBe('SM');
    expect(smFromCage.focus_handles).toBeUndefined();
    expect(smFromCage.active_user_selection).toEqual([]);

    // Defensive Self-Measure formatters: partial nested fields must not throw & unknown tool ok:false respected
    expect(() => formatSelfMeasureObservation({ tool: 'cad.surface_power_shell_check', result: { ok: true, features: [{}] } })).not.toThrow();
    expect(() => formatSelfMeasureObservation({ tool: 'cad.sheet_bend_table', result: { ok: true, parts: [{}] } })).not.toThrow();
    expect(formatSelfMeasureObservation({ tool: 'cad.measure', result: { ok: false, error: 'Entity not found' } }).ok).toBe(false);
  });

  it('runs all 6 Live Diagnostics cleanly on empty WASM workspace & passes all 4 SM/SF presets sequentially on the SAME WASM workspace', async () => {
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      // 1. All 6 live self-measure RPCs on EMPTY workspace must not throw and format cleanly
      for (const btn of LIVE_SELF_MEASURE_BUTTONS) {
        const resp = await transport.call<Record<string, unknown>>(btn.tool, btn.params);
        const obs = resp.error ? { tool: btn.tool, error: resp.error.message } : { tool: btn.tool, result: resp.result };
        const fmt = formatSelfMeasureObservation(obs);
        expect(fmt.tool).toBe(btn.tool);
        expect(fmt.summary.length).toBeGreaterThan(2);
      }

      // 2. Run ALL 4 SM/SF presets sequentially on the SAME workspace (validating computeClearOffsetX + VerifierLoop + VQA)
      const provider = new MockDeterministicProvider();
      const prompts = [
        'Create a Sheet Metal U-channel bracket (SS400-2.0-V16) with 90 deg edge flanges, safe normal cut hole, and laser etch marking',
        'Create a DFM-safe Sheet Metal flange panel with open safety hem (SS400-2.0-V16), corner relief, and centered mounting holes',
        'Create a Sub-D curved fairing bodywork panel with boundary creases and 2.5 mm inward diagnostic thicken',
        'Create a Wave 2 Sub-D fairing with parametric dimensions, Multi-Res LOD L1, Power Shell 5.0 variable thickness + pierced face, and 3D Curve Sweep',
      ];
      for (const prompt of prompts) {
        const out = await runBrowserClosedLoop(transport, provider, { prompt }, {
          enableVisualQa: true, stageGhost: true, signal: new AbortController().signal,
        });
        expect(out.passed, `Sequential preset failed [${prompt.slice(0, 32)}]: ${JSON.stringify(out.verifyReport?.diagnostics ?? out.errorMessage)}`).toBe(true);
        expect(out.verifyReport?.rewardTotal).toBe(10.0);
        const committed = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
          stageMode: 'CommitUndoable',
          transaction: out.resolvedTransaction as unknown as Record<string, unknown>,
        });
        expect(committed.result?.committed).toBe(true);
      }
    } finally {
      destroy();
    }
  }, 60000);

  it('skips slow O(N^2) TKHLR on heavy NURBS/Sub-D scenes (keeping fast 2x2 Ortho SoM) and records explicit cancel trace on cancelActiveRun()', async () => {
    // 1. Unit contract for shouldSkipHeavyHlrForScene
    const emptySnap: CadContextSnapshotJson = {
      schemaVersion: '1', detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: { rollbackIndex: -1, stateHash: 'h0', nodes: [], activeBodies: [] },
      brepWingedGraph: {}, structuredDiagnostics: [],
    };
    const solidTx = { actor: 'AiCoPilot' as const, intentSummary: 'Solid', ops: [{ op: 'CreateFeatureOp', featureType: 'Extrude' }] };
    const surfTx = { actor: 'AiCoPilot' as const, intentSummary: 'SubD', ops: [{ op: 'DomainOp', domainTypeId: 'surface.subd_primitive' }] };
    expect(shouldSkipHeavyHlrForScene(emptySnap, solidTx, { prompt: 'bracket' })).toBe(false);
    expect(shouldSkipHeavyHlrForScene(emptySnap, surfTx, { prompt: 'fairing' })).toBe(true);
    // Explicit require_hidden_lines must NEVER skip TKHLR
    expect(shouldSkipHeavyHlrForScene(emptySnap, surfTx, { prompt: 'cavity', require_hidden_lines: true })).toBe(false);
    const heavySnap: CadContextSnapshotJson = {
      ...emptySnap,
      parametricDag: {
        ...emptySnap.parametricDag,
        nodes: [{ id: 1, type: 'SurfaceAutoQuadWrap', name: 'AutoQuadWrap', quadCount: 192 }],
        activeBodies: [{ bodyHandle: 'B1', name: 'AutoQuadWrap', isTubeMember: false, isSurfaceShell: true, volumeMm3: 0, comMm: [0, 0, 0] }],
      },
    };
    expect(shouldSkipHeavyHlrForScene(heavySnap, solidTx, { prompt: 'bracket' })).toBe(true);

    // 2. Real WASM timing proof: commit 192q AutoQuadWrap NURBS dome FIRST, then run Sub-D Fairing + Thicken w/ Visual QA ON
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      const wrapResp = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: {
          schemaVersion: 1,
          actor: 'UserCard',
          intentSummary: 'Seed 192q AutoQuadWrap NURBS',
          ops: [{
            op: 'WorkspaceDomainOp',
            domainTypeId: 'surface.auto_quad_wrap',
            name: 'AutoQuadWrap',
            params: {
              syntheticPreset: { kind: 'String', val: 'CurvedPatch' },
              targetFaces: { kind: 'Integer', val: 180 },
              pureQuad: { kind: 'Boolean', val: true },
            },
          }],
        },
      });
      expect(wrapResp.result?.committed).toBe(true);

      const events: string[] = [];
      const out = await runBrowserClosedLoop(
        transport,
        new MockDeterministicProvider(),
        { prompt: 'Create a Sub-D curved fairing bodywork panel with boundary creases and 2.5 mm inward diagnostic thicken' },
        {
          enableVisualQa: true,
          stageGhost: true,
          signal: new AbortController().signal,
          onEvent: (ev) => events.push(ev.message),
        }
      );
      expect(out.passed, `Failed on 192q NURBS workspace: ${JSON.stringify(out.verifyReport?.diagnostics ?? out.errorMessage)}`).toBe(true);
      expect(out.vqaResult.passed).toBe(true);
      expect((out.orthoPngBase64 ?? '').length).toBeGreaterThan(800);
      expect(out.latencyMs).toBeLessThan(15000);
      expect(events.some((m) => m.includes('TKHLR skipped for NURBS/Sub-D'))).toBe(true);

      // 3. cancelActiveRun() must visibly append 'Cancelled by user.' to roundEvents & clear copilotBusy
      const store = new WorkspaceStore(new KernelTransportRouter(transport));
      const ctrl = new CopilotController(store);
      const pending = ctrl.submitCtrlKPrompt('Create a Sub-D fairing');
      ctrl.cancelActiveRun();
      expect(store.copilotBusy.value).toBe(false);
      expect(ctrl.roundEvents.value.some((e) => e.phase === 'cancelled' && e.message.includes('Cancelled by user'))).toBe(true);
      await pending;
    } finally {
      destroy();
    }
  }, 45000);
});
