// apps/web-lite/tests/unit/W4T4_ByokLoopbackAndCopilotUx.test.ts
// W4-S4 TDD: Tier 1 Offline 4-Provider Loopback (Gemini/OpenAI/Anthropic/Ollama, 0 URL key, 429 retry, Wave 2 tool_calls
// -> measureObservations), ByokConnectionProbe (200/401/403/URL guard/Ollama CORS/Abort/redactApiKey), CopilotContextBuilder,
// 4 MockDeterministicProvider SM/SF presets on REAL tubecad_kernel.wasm (w3_t9-parity), + Tier 2 Opt-in Live Smoke.

import http, { type IncomingHttpHeaders, type Server } from 'node:http';
import type { AddressInfo } from 'node:net';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { isReadonlySelfMeasureTool, READONLY_SELF_MEASURE_TOOLS, runBrowserClosedLoop, WEBLITE_EXTRA_SELF_MEASURE_TOOLS } from '../../src/copilot/BrowserCopilotOrchestrator';
import { probeByokProviderConnection } from '../../src/copilot/ByokConnectionProbe';
import { redactApiKey } from '../../src/copilot/ByokKeyVault';
import { AnthropicBrowserProvider, GeminiBrowserProvider, OpenAiCompatibleBrowserProvider } from '../../src/copilot/ByokProviders';
import { buildCopilotLiveContext, buildCopilotTaskSpecFromContext, type CopilotContextSource } from '../../src/copilot/CopilotContextBuilder';
import type { ProviderKind } from '../../src/copilot/CopilotTypes';
import { MockDeterministicProvider } from '../../src/copilot/MockDeterministicProvider';
import { buildUserPrompt, selectFewShotExemplars } from '../../src/copilot/PromptBuilder';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import type { IKernelTransport, KernelBinaryAttachment, KernelRpcResponse } from '../../src/protocol/IKernelTransport';
import type { CadContextSnapshotJson } from '../../src/protocol/KernelTypes';
import { formatSelfMeasureObservation } from '../../src/ui/CopilotSelfMeasurePanel';

const ENV = (globalThis as unknown as { process?: { env?: Record<string, string | undefined> } }).process?.env ?? {};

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

async function getClosedLoopbackPort(): Promise<number> {
  const srv = http.createServer((_req, res) => { res.writeHead(200); res.end(); });
  await new Promise<void>((resolve) => srv.listen(0, '127.0.0.1', resolve));
  const port = (srv.address() as AddressInfo).port;
  await new Promise<void>((resolve) => srv.close(() => resolve()));
  return port;
}

const SIMPLE_PLATE_CODE =
  "```python\nwith ws.sketch('XY') as sk:\n    sk.center_rect((0.0, 0.0), w=44.0, h=30.0)\nws.extrude(sk, depth=6.0, name='LoopbackPlate')\n```";

describe('W4-T4 Tier 1: Offline 4-Provider Loopback, Connection Probe, Context Sync & 4 SM/SF Presets on Real WASM', () => {
  let server: Server;
  let baseUrl = '';
  const reqLog: { readonly method: string; readonly url: string; readonly headers: IncomingHttpHeaders }[] = [];
  const routeCounters = new Map<string, number>();

  beforeAll(async () => {
    const bump = (k: string): number => {
      const n = (routeCounters.get(k) ?? 0) + 1;
      routeCounters.set(k, n);
      return n;
    };
    server = http.createServer((req, res) => {
      req.on('data', () => {});
      req.on('end', () => {
        const url = req.url ?? '/';
        reqLog.push({ method: req.method ?? 'GET', url, headers: req.headers });

        if (req.method === 'GET') {
          if (url.startsWith('/probe-slow/')) {
            globalThis.setTimeout(() => { try { res.writeHead(200); res.end('{}'); } catch { /* aborted */ } }, 2500);
            return;
          }
          if (url.startsWith('/probe-401/')) {
            const leakKey = String(req.headers.authorization ?? req.headers['x-goog-api-key'] ?? req.headers['x-api-key'] ?? '');
            res.writeHead(401, { 'Content-Type': 'application/json' });
            res.end(JSON.stringify({ error: `Rejected raw=${leakKey} enc=${encodeURIComponent(leakKey.replace(/^Bearer\s+/i, ''))}` }));
            return;
          }
          if (url.startsWith('/probe-403/')) {
            const leakKey = String(req.headers['x-api-key'] ?? req.headers.authorization ?? '');
            res.writeHead(403, { 'Content-Type': 'text/plain' });
            res.end('X'.repeat(210) + ` Forbidden for ${leakKey}`);
            return;
          }
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(url.includes('/v1beta/models/')
            ? JSON.stringify({ name: 'models/gemini-2.5-pro' })
            : JSON.stringify({ data: [{ id: 'model-1' }, { id: 'model-2' }] }));
          return;
        }

        if (url.includes(':generateContent')) {
          const hit = bump('gemini');
          if (hit === 1) { res.writeHead(429, { 'Retry-After': '0.01' }); res.end('rate limit'); return; }
          const reply = hit === 2
            ? '```json\n' + JSON.stringify({ tool_calls: [
                { tool: 'cad.surface_lod_info', params: {} }, { tool: 'cad.surface_power_shell_check', params: {} },
                { tool: 'cad.surface_curve3d_info', params: {} }, { tool: 'cad.surface_dimension_check', params: {} },
                { tool: 'cad.surface_get_cage', params: {} },
              ] }) + '\n```'
            : SIMPLE_PLATE_CODE;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ candidates: [{ content: { parts: [{ text: reply }] } }], usageMetadata: { totalTokenCount: 55 } }));
          return;
        }
        if (url.startsWith('/anthropic/v1/messages')) {
          const hit = bump('anthropic');
          if (hit === 1) { res.writeHead(429, { 'Retry-After': '0.01' }); res.end('slow down'); return; }
          const reply = hit === 2 ? '```json\n{"tool_calls":[{"tool":"cad.surface_curve3d_info","params":{}},{"tool":"cad.surface_dimension_check","params":{}}]}\n```' : SIMPLE_PLATE_CODE;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ content: [{ type: 'text', text: reply }], usage: { input_tokens: 20, output_tokens: 15 } }));
          return;
        }
        if (url.startsWith('/openai/v1/chat/completions')) {
          const hit = bump('openai');
          if (hit === 1) { res.writeHead(429, { 'Retry-After': '0.01' }); res.end('rate limit'); return; }
          const reply = hit === 2 ? '```json\n{"tool_calls":[{"tool":"cad.surface_power_shell_check","params":{}},{"tool":"cad.surface_lod_info","params":{}}]}\n```' : SIMPLE_PLATE_CODE;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ choices: [{ message: { content: reply } }], usage: { prompt_tokens: 25, completion_tokens: 18 } }));
          return;
        }
        if (url.startsWith('/ollama/v1/chat/completions')) {
          const hit = bump('ollama');
          const reply = hit === 1 ? '```json\n{"tool_calls":[{"tool":"cad.sheet_dfm","params":{}},{"tool":"cad.sheet_bend_table","params":{"includeCsv":false}}]}\n```' : SIMPLE_PLATE_CODE;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ choices: [{ message: { content: reply } }], usage: { prompt_tokens: 18, completion_tokens: 12 } }));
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

  it('verifies all 4 providers (Gemini/OpenAI/Anthropic/Ollama): headers, 0 URL key, 429 retry & Wave 2 measureObservations on real WASM', async () => {
    expect(READONLY_SELF_MEASURE_TOOLS.size).toBe(12);
    expect(WEBLITE_EXTRA_SELF_MEASURE_TOOLS.has('cad.surface_get_cage')).toBe(true);
    expect(isReadonlySelfMeasureTool('cad.surface_get_cage')).toBe(true);
    expect(isReadonlySelfMeasureTool('workspace.stage_or_commit')).toBe(false);
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      const seedTx = compileTubeScript(
        `ws.sheet_rule('SS400-2.0-V16')
sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='SeedSheet')
ws.edge_flange(part=sm, edges=[0, 2], length=28.0, angle=90.0, position='MaterialInside')
sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0, name='SeedWave2')
ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}])
ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.0), (1, 0.0, 0.0, 1.2)])
ws.subd_power_shell(feature=sf, thickness=2.5, inward=True, face_regions=[(0, 1), (15, 2)], region_thickness=[(1, 3.5), (2, 1.8)], open_faces=[6], enable_pinch_relief=True)
ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='SeedCurve')
`,
        'W4T4_SEED'
      );
      const seeded = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: seedTx as unknown as Record<string, unknown>,
      });
      expect(seeded.result?.committed).toBe(true);

      const ac = new AbortController();
      reqLog.length = 0;
      routeCounters.clear();

      const gemKey = 'AIza-w4s4-gemini-secret-999';
      const gem = new GeminiBrowserProvider('gemini-2.5-pro', baseUrl, gemKey, false);
      const gemOut = await runBrowserClosedLoop(transport, gem, { prompt: 'Inspect Wave 2 then build plate' }, { enableVisualQa: false, stageGhost: false, signal: ac.signal });
      expect(gemOut.passed).toBe(true);
      expect((gemOut.measureObservations ?? []).map((o) => String(o.tool))).toEqual([
        'cad.surface_lod_info', 'cad.surface_power_shell_check', 'cad.surface_curve3d_info', 'cad.surface_dimension_check', 'cad.surface_get_cage',
      ]);
      for (const o of gemOut.measureObservations ?? []) { expect(o.error).toBeUndefined(); expect((o.result as { ok?: boolean })?.ok).toBe(true); }
      const gemReqs = reqLog.filter((r) => r.url.includes(':generateContent'));
      expect(gemReqs.length).toBe(3);
      expect(gemReqs.every((r) => r.headers['x-goog-api-key'] === gemKey && !r.url.includes('key=') && !r.url.includes(gemKey))).toBe(true);

      const oaiKey = 'sk-w4s4-openai-secret-111';
      const oaiOut = await runBrowserClosedLoop(transport, new OpenAiCompatibleBrowserProvider('openai', 'gpt-4.1', `${baseUrl}/openai/v1`, oaiKey, false), { prompt: 'Inspect PowerShell & LOD then build plate' }, { enableVisualQa: false, stageGhost: false, signal: ac.signal });
      expect(oaiOut.passed && oaiOut.measureObservations?.length === 2).toBe(true);
      const oaiReqs = reqLog.filter((r) => r.url.startsWith('/openai/'));
      expect(oaiReqs.length === 3 && oaiReqs[0]!.headers.authorization === `Bearer ${oaiKey}` && oaiReqs.every((r) => !r.url.includes(oaiKey))).toBe(true);

      const antKey = 'sk-ant-w4s4-secret-222';
      const antOut = await runBrowserClosedLoop(transport, new AnthropicBrowserProvider('claude-sonnet-4-5', `${baseUrl}/anthropic`, antKey, false), { prompt: 'Inspect 3D Curve & Dims then build plate' }, { enableVisualQa: false, stageGhost: false, signal: ac.signal });
      expect(antOut.passed && antOut.measureObservations?.length === 2).toBe(true);
      const antReqs = reqLog.filter((r) => r.url.startsWith('/anthropic/'));
      expect(antReqs.length).toBe(3);
      expect(antReqs[0]!.headers['x-api-key']).toBe(antKey);
      expect(antReqs[0]!.headers['anthropic-version']).toBe('2023-06-01');
      expect(antReqs[0]!.headers['anthropic-dangerous-direct-browser-access']).toBe('true');
      expect(antReqs.every((r) => !r.url.includes(antKey))).toBe(true);

      const ollOut = await runBrowserClosedLoop(transport, new OpenAiCompatibleBrowserProvider('ollama', 'qwen2.5-coder:14b', `${baseUrl}/ollama/v1`, '', false), { prompt: 'Inspect Sheet DFM then build plate' }, { enableVisualQa: false, stageGhost: false, signal: ac.signal });
      expect(ollOut.passed && ollOut.measureObservations?.length === 2).toBe(true);
      const ollReqs = reqLog.filter((r) => r.url.startsWith('/ollama/'));
      expect(ollReqs.length === 2 && ollReqs[0]!.headers.authorization === undefined).toBe(true);
    } finally {
      destroy();
    }
  });

  it('hardens ByokConnectionProbe across 200 OK, 401/403 key redaction, public HTTP blocking, Ollama CORS & AbortSignal', async () => {
    reqLog.length = 0;

    const mockRes = await probeByokProviderConnection({ providerKind: 'mock-deterministic', modelId: 'mock', baseUrl: '', apiKey: '' });
    expect(mockRes.ok).toBe(true);
    expect(reqLog.length).toBe(0);

    // 200 OK across Gemini, OpenAI, OpenRouter, Anthropic, Ollama
    const gemProbe = await probeByokProviderConnection({ providerKind: 'gemini', modelId: 'gemini-2.5-pro', baseUrl, apiKey: 'AIza-probe-ok-1234' });
    expect(gemProbe.ok && gemProbe.statusCode === 200).toBe(true);
    const gemReq = reqLog[reqLog.length - 1]!;
    expect(gemReq.headers['x-goog-api-key']).toBe('AIza-probe-ok-1234');
    expect(!gemReq.url.includes('key=') && !gemReq.url.includes('AIza-probe-ok-1234')).toBe(true);

    expect((await probeByokProviderConnection({ providerKind: 'openai', modelId: 'gpt-4.1', baseUrl: `${baseUrl}/v1`, apiKey: 'sk-probe-ok-5678' })).ok).toBe(true);
    expect(reqLog[reqLog.length - 1]!.headers.authorization).toBe('Bearer sk-probe-ok-5678');

    expect((await probeByokProviderConnection({ providerKind: 'openrouter', modelId: 'claude', baseUrl: `${baseUrl}/v1`, apiKey: 'sk-or-probe-1234' })).ok).toBe(true);
    expect(reqLog[reqLog.length - 1]!.headers['x-title']).toBe('TubeCAD Web Lite');

    expect((await probeByokProviderConnection({ providerKind: 'anthropic', modelId: 'claude-sonnet-4-5', baseUrl, apiKey: 'sk-ant-probe-9999' })).ok).toBe(true);
    const antReq = reqLog[reqLog.length - 1]!;
    expect(antReq.headers['x-api-key']).toBe('sk-ant-probe-9999');
    expect(antReq.headers['anthropic-version']).toBe('2023-06-01');
    expect(antReq.headers['anthropic-dangerous-direct-browser-access']).toBe('true');

    expect((await probeByokProviderConnection({ providerKind: 'ollama', modelId: 'qwen', baseUrl: `${baseUrl}/v1`, apiKey: '' })).ok).toBe(true);
    expect(reqLog[reqLog.length - 1]!.headers.authorization).toBeUndefined();

    // 401 & 403 echoing raw + URL-encoded + boundary-sliced secret -> 100% redacted
    const secret401 = 'sk-w4s4-echo-401-secret+key/99';
    const r401 = await probeByokProviderConnection({ providerKind: 'openai', modelId: 'gpt-4.1', baseUrl: `${baseUrl}/probe-401`, apiKey: secret401 });
    expect(r401.ok).toBe(false);
    expect(r401.statusCode).toBe(401);
    expect(r401.message).toContain('***REDACTED***');
    expect(r401.message.includes(secret401) || r401.message.includes(encodeURIComponent(secret401))).toBe(false);

    const secret403 = 'sk-ant-boundary-403-secret-8888';
    const r403 = await probeByokProviderConnection({ providerKind: 'anthropic', modelId: 'claude-sonnet-4-5', baseUrl: `${baseUrl}/probe-403`, apiKey: secret403 });
    expect(r403.ok).toBe(false);
    expect(r403.statusCode).toBe(403);
    expect(r403.message.includes('sk-ant-boundary') || r403.message.includes('403-secret-8888')).toBe(false);

    // Public plain HTTP blocked before hitting network
    const beforeBlock = reqLog.length;
    expect((await probeByokProviderConnection({ providerKind: 'openai', modelId: 'gpt-4.1', baseUrl: 'http://api.openai.com/v1', apiKey: 'sk-block-1234' })).message).toContain('ERR_BYOK_URL');
    expect((await probeByokProviderConnection({ providerKind: 'ollama', modelId: 'qwen', baseUrl: 'http://8.8.8.8:11434/v1', apiKey: '' })).message).toContain('ERR_BYOK_URL');
    expect(reqLog.length).toBe(beforeBlock);

    // Unreachable Ollama loopback port -> CORS help command
    const closedPort = await getClosedLoopbackPort();
    const ollDown = await probeByokProviderConnection({
      providerKind: 'ollama', modelId: 'qwen', baseUrl: `http://127.0.0.1:${closedPort}/v1`, apiKey: '',
    }, { timeoutMs: 1500 });
    expect(ollDown.ok).toBe(false);
    expect(ollDown.corsHelpCommand).toContain('OLLAMA_ORIGINS');

    // AbortSignal cancels slow probe cleanly
    const ac = new AbortController();
    const slowP = probeByokProviderConnection({
      providerKind: 'openai', modelId: 'gpt-4.1', baseUrl: `${baseUrl}/probe-slow`, apiKey: 'sk-slow-abort-1234',
    }, { signal: ac.signal, timeoutMs: 5000 });
    globalThis.setTimeout(() => ac.abort(), 40);
    const slowRes = await slowP;
    expect(slowRes.ok).toBe(false);
    expect(slowRes.aborted).toBe(true);

    // Standalone redactApiKey check (raw + URL-encoded + multi-key)
    const red = redactApiKey(`q=${encodeURIComponent(secret401)} b=${secret403} r=${secret401}`, [secret401, secret403]);
    expect(red.includes(secret401) || red.includes(encodeURIComponent(secret401)) || red.includes(secret403)).toBe(false);
  });

  it('builds dynamic SM/SF/SubDEditMode context chip, infers tier for PromptBuilder & formats 6+ Self-Measure tools', () => {
    const mockSnap: CadContextSnapshotJson = {
      schemaVersion: 'cad_context_snapshot.v1',
      detailLevel: 'Standard',
      globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
      parametricDag: {
        rollbackIndex: -1, stateHash: 'h1',
        nodes: [
          { id: 1, name: 'BracketSM', handle: 'SM1', type: 'sheet.part', bendCount: 2, ruleId: 'SS400-2.0-V16' },
          { id: 3, name: 'FairingW2', type: 'SubDSurfaceFeature', quadCount: 16 },
          { id: 4, name: 'TrimCrv', type: 'SubD3DCurveFeature' },
        ],
        activeBodies: [
          { bodyHandle: 'SM1', name: 'BracketSM', isTubeMember: false, isSheetMetal: true, volumeMm3: 15000, comMm: [0, 0, 0] },
          { bodyHandle: 'B1', name: 'FairingW2', isTubeMember: false, isSurfaceShell: true, volumeMm3: 22000, comMm: [0, 0, 0] },
          { bodyHandle: 'B2', name: 'TrimSweep', isTubeMember: false, volumeMm3: 4000, comMm: [0, 0, 0] },
          { bodyHandle: 'T1', name: 'MainHoop', isTubeMember: true, volumeMm3: 9000, comMm: [0, 0, 0] },
        ],
      },
      brepWingedGraph: {},
      structuredDiagnostics: [],
    };

    const baseSrc: CopilotContextSource = {
      snapshot: mockSnap, latestTcms: null,
      selectedEntity: { tier: 4, category: 'SolidBody', handle: 'SM1', ownerHandle: 'SM1', objectId: 1, label: 'SM1', pointWorld: [0, 0, 0], screenDistPx: 0, rayDepthMm: 0 },
      activeTab: 'SheetMetal', mode: 'Idle3D', activeSubDFeatureId: 3, activeSubDLodLevel: 1,
      subdCageSelection: { mode: 'Vertex', vertices: [], edges: [], faces: [] }, foldSimOpen: false,
    };

    const smCtx = buildCopilotLiveContext(baseSrc);
    expect(smCtx.counts).toEqual({ solids: 1, sheetMetal: 1, surfaces: 1, curves3D: 1, tubes: 1 });
    expect(smCtx.chipText).toContain('SheetMetal');
    expect(smCtx.chipText).toContain('Selected: SM1');
    expect(smCtx.chipText).toContain('1 Solids · 1 Sheet · 1 Surfaces · 1 3D Curves · 1 Tubes');
    const smSpec = buildCopilotTaskSpecFromContext(baseSrc, 'Add safety flange on selected sheet');
    expect(smSpec.tier).toBe('SM');
    expect(smSpec.focus_handles).toEqual(['SM1']);
    expect(selectFewShotExemplars(smSpec, mockSnap)).toContain('ws.base_flange');

    const subdSrc: CopilotContextSource = {
      ...baseSrc, activeTab: 'SurfaceSubD', mode: 'SubDEditMode', selectedEntity: null,
      subdCageSelection: { mode: 'Vertex', vertices: [2, 5], edges: [], faces: [] },
    };
    const sfCtx = buildCopilotLiveContext(subdSrc);
    expect(sfCtx.chipText).toContain('SubDEditMode L1');
    expect(sfCtx.chipText).toContain('SubD V#2,V#5');
    const sfSpec = buildCopilotTaskSpecFromContext(subdSrc, 'Tune Power Shell variable thickness');
    expect(sfSpec.tier).toBe('SF');
    expect(sfSpec.focus_handles).toEqual(['SURF3.V2', 'SURF3.V5']);
    const sfPrompt = buildUserPrompt(sfSpec, mockSnap);
    expect(sfPrompt).toContain('ws.subd_power_shell');
    expect(sfPrompt).toContain('ws.subd_3d_curve');

    // Cross-domain prompt (SM1 selected, Wave 2 prompt) -> tier SF & no stale SM1 focus handle
    const crossSpec = buildCopilotTaskSpecFromContext(baseSrc, 'Create Wave 2 PowerShell and 3D Curve Sweep');
    expect(crossSpec.tier).toBe('SF');
    expect(crossSpec.focus_handles).toBeUndefined();

    // Formatters for all 6 live tools + cad.surface_get_cage + error
    expect(formatSelfMeasureObservation({ tool: 'cad.surface_lod_info', result: { ok: true, featureCount: 1, maxActiveEditLevel: 1, totalStoredDeltaCount: 2, webLiteSoftBudgetExceeded: false, features: [] } }).summary).toContain('maxLOD=L1');
    expect(formatSelfMeasureObservation({ tool: 'cad.surface_dimension_check', result: { ok: true, totalConstraintCount: 2, maxDistResidualMm: 0.002, maxAngleResidualDeg: 0.01 } }).summary).toContain('2 cons');
    expect(formatSelfMeasureObservation({ tool: 'cad.surface_curve3d_info', result: { ok: true, curveCount: 1, totalLengthMm: 155.4, maxDeviationMm: 0.003, curves: [] } }).summary).toContain('1 curve(s)');
    expect(formatSelfMeasureObservation({ tool: 'cad.surface_power_shell_check', result: { ok: true, featureCount: 1, piercedFaceCount: 1, relievedVertexCount: 4, maxOuterSkinDriftMm: 0.005, maxTransitionSlopeMeasuredMm: 0.25, features: [] } }).summary).toContain('pierced=1');
    expect(formatSelfMeasureObservation({ tool: 'cad.sheet_dfm', result: { ok: true, allClear: true, partCount: 1, totalBendCount: 2, totalVolumeMm3: 24000, violationCodes: [] } }).summary).toContain('All Clear');
    expect(formatSelfMeasureObservation({ tool: 'cad.sheet_bend_table', result: { ok: true, partCount: 1, totalBendCount: 2, parts: [{ handle: 'SM1', ruleId: 'SS400-2.0-V16', blankLengthMm: 175.2, blankWidthMm: 70.0, bendCount: 2 }] } }).detail).toContain('Blank 175.2');
    expect(formatSelfMeasureObservation({ tool: 'cad.surface_get_cage', result: { ok: true, featureId: 3, activeEditLevel: 0, quadCount: 16, vertexCount: 25, pinnedVertices: [0] } }).summary).toContain('16q / 25v');
    expect(formatSelfMeasureObservation({ tool: 'cad.sheet_dfm', error: 'No part' }).ok).toBe(false);
  });

  it('compiles & passes C++ VerifierLoop + VQA on real WASM for all 4 new MockDeterministicProvider presets (w3_t9-parity)', async () => {
    const presets = [
      { name: 'Sheet U-Channel + Etch', prompt: 'Create a Sheet Metal U-channel bracket (SS400-2.0-V16) with 90 deg edge flanges, safe normal cut hole, and laser etch marking', expectContains: 'ws.laser_etch' },
      { name: 'Sheet Hem & DFM Safe', prompt: 'Create a DFM-safe Sheet Metal flange panel with open safety hem (SS400-2.0-V16), corner relief, and centered mounting holes', expectContains: 'ws.hem' },
      { name: 'Sub-D Fairing + Thicken', prompt: 'Create a Sub-D curved fairing bodywork panel with boundary creases and 2.5 mm inward diagnostic thicken', expectContains: 'ws.subd_thicken' },
      { name: 'Wave 2 PowerShell + 3D Curve Sweep', prompt: 'Create a Wave 2 Sub-D fairing with parametric dimensions, Multi-Res LOD L1, Power Shell 5.0 variable thickness + pierced face, and 3D Curve Sweep', expectContains: 'ws.subd_power_shell', verifyWave2Parity: true },
    ];

    const mockProvider = new MockDeterministicProvider();
    for (const p of presets) {
      const { transport, destroy } = await createWasmDirectTransport();
      try {
        const out = await runBrowserClosedLoop(transport, mockProvider, { prompt: p.prompt }, {
          enableVisualQa: true, stageGhost: true, signal: new AbortController().signal,
        });
        expect(out.passed, `${p.name} failed: ${JSON.stringify(out.verifyReport?.diagnostics ?? out.errorMessage)}`).toBe(true);
        expect(out.bestTubeScript).toContain(p.expectContains);
        expect(out.verifyReport?.pha1Passed).toBe(true);
        expect(out.verifyReport?.rewardTotal).toBe(10.0);
        expect(out.vqaResult.passed).toBe(true);
        expect(out.stagedTcmsBuffer?.byteLength ?? 0).toBeGreaterThan(64);

        if (p.verifyWave2Parity && out.resolvedTransaction) {
          const committed = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
            stageMode: 'CommitUndoable', transaction: out.resolvedTransaction as unknown as Record<string, unknown>,
          });
          expect(committed.result?.committed).toBe(true);
          const lod = await transport.call<{ ok: boolean; maxActiveEditLevel: number; totalStoredDeltaCount: number }>('cad.surface_lod_info', {});
          const dim = await transport.call<{ ok: boolean; totalConstraintCount: number; maxDistResidualMm: number }>('cad.surface_dimension_check', {});
          const crv = await transport.call<{ ok: boolean; curveCount: number; maxDeviationMm: number }>('cad.surface_curve3d_info', {});
          const ps = await transport.call<{ ok: boolean; piercedFaceCount: number; maxOuterSkinDriftMm: number }>('cad.surface_power_shell_check', {});
          expect(lod.result?.maxActiveEditLevel).toBe(1);
          expect(lod.result?.totalStoredDeltaCount).toBe(2);
          expect(dim.result?.totalConstraintCount).toBe(2);
          expect(dim.result?.maxDistResidualMm ?? 99).toBeLessThanOrEqual(0.015);
          expect(crv.result?.curveCount).toBe(1);
          expect(crv.result?.maxDeviationMm ?? 99).toBeLessThanOrEqual(0.015);
          expect(ps.result?.piercedFaceCount ?? 0).toBeGreaterThanOrEqual(1);
          expect(ps.result?.maxOuterSkinDriftMm ?? 99).toBeLessThanOrEqual(0.025);
        }
      } finally {
        destroy();
      }
    }
  }, 60000);
});

describe.runIf(ENV.TUBECAD_LIVE_BYOK_SMOKE === '1')('W4-T4 Tier 2: Opt-in Live BYOK Smoke (Zero Key Print)', () => {
  it('probes configured live provider endpoint without leaking any key characters', async () => {
    const rawKind = (ENV.TUBECAD_LIVE_PROVIDER ?? 'ollama').trim() as ProviderKind;
    const rawKey = ENV.TUBECAD_LIVE_API_KEY ?? '';
    const res = await probeByokProviderConnection(
      { providerKind: rawKind, modelId: ENV.TUBECAD_LIVE_MODEL ?? '', baseUrl: ENV.TUBECAD_LIVE_BASE_URL ?? '', apiKey: rawKey },
      { timeoutMs: 12000, activeKeys: rawKey ? [rawKey] : [] }
    );
    if (rawKey.trim().length >= 4) expect(res.message.includes(rawKey.trim())).toBe(false);
    expect(res.ok).toBe(true);
  }, 20000);
});
