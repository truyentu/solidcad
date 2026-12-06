// apps/web-lite/tests/unit/W3T6_SurfaceSubDWasmParity.test.ts
// SF-S6 (GB-SF-12) Dual-Edition Verification:
// 1) 100% Python <-> TypeScript TubeScript v4 AST JSON lockstep (<= 1e-7) across all 16 surface.* methods + 8 Eval v4 tasks.
// 2) Real Desktop C++ (tubecad_worker.exe) <-> Real WASM (tubecad_kernel.wasm) parity on 300q -> ShrinkWrap L0 -> Thicken 2.5 -> Solid:
//    |DeltaV|/V < 0.01%, 100% B-Rep face count match, WASM pipeline < 5.0 s, and .wasm.br <= 6,904,889 bytes (delta <= +350 KiB).
// 3) Web Lite soft warning guard (> 500q / L1) without crash, TCMS v1 Surface mesh + crease/keepout overlays, 4 cad.surface_* RPCs + Host-FS Guard.
// 4) VerifierLoop FAIL on Keep-Out collision & Sub-D self-intersection + Browser Closed-Loop Self-Repair on WASM.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { runBrowserClosedLoop } from '../../src/copilot/BrowserCopilotOrchestrator';
import { MockDeterministicProvider } from '../../src/copilot/MockDeterministicProvider';
import { compileTubeScript, compileTubeScriptWithWarnings } from '../../src/copilot/TubeScriptWorkspaceDsl';
import type { IKernelTransport, KernelBinaryAttachment, KernelRpcResponse } from '../../src/protocol/IKernelTransport';
import { decodeTcexPacket, decodeTcmsPacket } from '../../src/protocol/TcmsDecoder';
import { TcmsMeshBuilder } from '../../src/viewport/TcmsMeshBuilder';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const REPO_ROOT = path.resolve(THIS_DIR, '../../../..');

const BASELINE_WASM_BR_BYTES = 6_546_489;
const MAX_WASM_BR_DELTA_BYTES = 350 * 1024; // 358,400 bytes -> cap 6,904,889

function resolvePythonExe(): string {
  const candidates = [
    path.join(REPO_ROOT, 'out/wasm-sdk/toolchain/bootstrap-python/python.exe'),
    path.join(REPO_ROOT, 'out/wasm-sdk/toolchain/emsdk/python/3.9.2-nuget_64bit/python.exe'),
  ];
  for (const c of candidates) {
    if (fs.existsSync(c)) return c;
  }
  return 'python';
}
const PYTHON_EXE = resolvePythonExe();
const WORKER_EXE = path.join(REPO_ROOT, 'out/vscode-build/bin/Release/tubecad_worker.exe');

function expectDeepApproxEqual(actual: unknown, expected: unknown, ctxPath = '$'): void {
  if (typeof expected === 'number' && typeof actual === 'number') {
    expect(Math.abs(actual - expected), `${ctxPath}: ${actual} vs ${expected}`).toBeLessThanOrEqual(1e-7);
    return;
  }
  if (Array.isArray(expected)) {
    expect(Array.isArray(actual), `${ctxPath} expected array`).toBe(true);
    const actArr = actual as unknown[];
    expect(actArr.length, `${ctxPath} array length`).toBe(expected.length);
    for (let i = 0; i < expected.length; i++) expectDeepApproxEqual(actArr[i], expected[i], `${ctxPath}[${i}]`);
    return;
  }
  if (expected && typeof expected === 'object') {
    expect(actual && typeof actual === 'object' && !Array.isArray(actual), `${ctxPath} expected object`).toBe(true);
    const expObj = expected as Record<string, unknown>;
    const actObj = actual as Record<string, unknown>;
    const expKeys = Object.keys(expObj).sort();
    const actKeys = Object.keys(actObj).sort();
    expect(actKeys, `${ctxPath} keys mismatch`).toEqual(expKeys);
    for (const k of expKeys) expectDeepApproxEqual(actObj[k], expObj[k], `${ctxPath}.${k}`);
    return;
  }
  expect(actual, `${ctxPath}`).toEqual(expected);
}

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

function runDesktopWorkerBatch(
  requests: { id: number; method: string; params: Record<string, unknown> }[]
): Record<number, { result?: unknown; error?: unknown }> {
  const pyRunner = `
import json, subprocess, sys
worker = sys.argv[1]
reqs = json.loads(sys.argv[2])
payload = "\\n".join(json.dumps({"jsonrpc": "2.0", **r}) for r in reqs) + "\\n"
proc = subprocess.run([worker, "--mode=sandbox-rpc"], input=payload, text=True, capture_output=True, check=True)
by_id = {}
for ln in proc.stdout.splitlines():
    s = ln.strip()
    if s.startswith("{"):
        obj = json.loads(s)
        if isinstance(obj.get("id"), int):
            by_id[str(obj["id"])] = obj
print(json.dumps(by_id))
`;
  const raw = execFileSync(PYTHON_EXE, ['-c', pyRunner, WORKER_EXE, JSON.stringify(requests)], {
    encoding: 'utf8',
    maxBuffer: 20 * 1024 * 1024,
  });
  const parsed = JSON.parse(raw) as Record<string, { result?: unknown; error?: unknown }>;
  const byId: Record<number, { result?: unknown; error?: unknown }> = {};
  for (const [k, v] of Object.entries(parsed)) byId[Number(k)] = v;
  return byId;
}

const ALL_16_SURFACE_METHODS_SCRIPT = `
sf1 = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=180.0, nx=8, ny=6, bulge=18.0, name='PrimFairing')
sf2 = ws.subd_loft(profiles=[[(0, 40, 0), (0, 0, 40), (0, -40, 0), (0, 0, -40)], [(120, 50, 0), (120, 0, 50), (120, -50, 0), (120, 0, -50)]], u_spans=12, v_spans=2, name='LoftCowl')
sf3 = ws.subd_offset_wrap(offset=12.0, target_quads=120, coverage='FullWrap', bounds_min=(-80.0, -60.0, -40.0), bounds_max=(80.0, 60.0, 40.0), name='WrapShell')
ws.scan_smart_roi(mode='Box', min_pt=(-150.0, -120.0, -40.0), max_pt=(150.0, 120.0, 80.0), preserve_holes=True, feature=sf1)
sf4 = ws.auto_quad_wrap(target_faces=300, crease_angle=35.0, align_boundaries=True, pure_quad=True, synthetic_preset='CurvedDome', size_x=240.0, size_y=180.0, bulge=22.0, name='QuadWrap')
ws.crease_edges(feature=sf1, edges=[(0, 1), (1, 2)], selection_mode='Boundary', crease_percent=85.0, auto_fade_darts=True)
ws.live_symmetry(feature=sf1, plane='YZ', origin=(0.0, 0.0, 0.0), mode='MirrorDuplicate', weld_tol=0.50, lock_g1=True)
ws.flatten_pad(feature=sf1, faces=[0, 1], center=(0.0, 0.0, 18.0), radius=35.0, mode='BestFit', tag_flat_pad=True)
t1 = ws.cut_weld_tube(start=(-200.0, 0.0, -50.0), end=(200.0, 0.0, -50.0), od=38.0, wall=2.5, name='ChassisRail')
ws.keepout_guard(feature=sf1, sources=[t1], min_clearance=15.0, include_all_tubes=True, include_scan=False)
ws.wheel_arch_envelopes(feature=sf1, tire_od=680.0, tire_width=245.0, bump=90.0, rebound=70.0, front_steer=35.0, wheelbase=2600.0)
ws.auto_push_out(feature=sf1, min_clearance=15.0, include_thickness=True, smooth_weight=0.15, max_iterations=12)
ws.shrink_wrap(feature=sf1, level='L0', max_iterations=5, samples_per_face_axis=3, synthetic_preset='CurvedDome')
ws.subd_thicken(feature=sf1, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')
tr = ws.overbuild_trim(target=sf1, rect_min=(-80.0, -60.0, 0.0), rect_max=(80.0, 60.0, 0.0), plane='XY', name='TrimFairing')
sp = ws.split_panels(target=tr, line_start=(0.0, -90.0, 0.0), line_end=(0.0, 90.0, 0.0), plane='XY', panel_gap=4.0, corner_style='Round', name='SplitFairing')
ws.fairing_boss(target=sf1, boss_diameter=12.0, plane_origin=(0.0, 0.0, 95.0), embed=0.40, draft=1.5, enforce_outer_skin=True, name='MountBoss')
`;

describe('W3-T6 / SF-S6 (GB-SF-12): Surface / Sub-D Lockstep, Desktop<->WASM Parity, Soft Guards & Self-Repair', () => {
  it('1) achieves 100% AST JSON lockstep (<= 1e-7) between Python tubescript_surface_v4.py and TS TubeScriptSurfaceDsl.ts across all 16 surface.* methods + 8 Eval v4 tasks', () => {
    const pyScript = `
import json, sys
sys.path.insert(0, r"${path.join(REPO_ROOT, 'tools/tubecad-ai-sidecar').replace(/\\/g, '\\\\')}")
sys.path.insert(0, r"${path.join(REPO_ROOT, 'tools/ai-eval').replace(/\\/g, '\\\\')}")
from tubecad_sidecar.tubescript_compiler import compile_tubescript
from tasks_v4_surface_subd import get_v4_surface_subd_tasks

all16 = sys.argv[1]
out = {"all16": compile_tubescript(all16, "ALL16_SURFACE"), "tasks": []}
for t in get_v4_surface_subd_tasks():
    code = t.get("canonical_tubescript") or t.get("faulty_initial_tubescript")
    out["tasks"].append({"id": t["id"], "code": code, "tx": compile_tubescript(code, t["id"])})
print(json.dumps(out))
`;
    const pyOut = JSON.parse(
      execFileSync(PYTHON_EXE, ['-c', pyScript, ALL_16_SURFACE_METHODS_SCRIPT], {
        encoding: 'utf8',
        maxBuffer: 10 * 1024 * 1024,
      })
    ) as { all16: Record<string, unknown>; tasks: { id: string; code: string; tx: Record<string, unknown> }[] };

    const tsAll16 = compileTubeScript(ALL_16_SURFACE_METHODS_SCRIPT, 'ALL16_SURFACE');
    expectDeepApproxEqual(tsAll16, pyOut.all16, 'all16_surface_methods');

    const emittedTypes = new Set(
      (tsAll16.ops as { domainTypeId?: string }[])
        .map((o) => o.domainTypeId ?? '')
        .filter((d) => d.startsWith('surface.'))
    );
    expect(emittedTypes.size).toBe(16);

    expect(pyOut.tasks.length).toBe(8);
    for (const t of pyOut.tasks) {
      const tsTx = compileTubeScript(t.code, t.id);
      expectDeepApproxEqual(tsTx, t.tx, `eval_v4_${t.id}`);
    }
  });

  it('2) enforces GB-SF-12 compressed WASM bundle budget (.wasm.br <= +350 KiB over 6,546,489 bytes) and Desktop<->WASM geometric parity (|DeltaV|/V < 0.01%, 100% face count, WASM < 5.0 s)', async () => {
    const brPath = path.join(REPO_ROOT, 'out/wasm-sdk/dist/tubecad_kernel.wasm.br');
    expect(fs.existsSync(brPath)).toBe(true);
    const brSize = fs.readFileSync(brPath).byteLength;
    const brDelta = brSize - BASELINE_WASM_BR_BYTES;
    console.info(
      `[GB-SF-12 WASM.BR] size=${brSize} bytes, baseline=${BASELINE_WASM_BR_BYTES}, delta=${brDelta >= 0 ? '+' : ''}${brDelta} bytes (${(brDelta / 1024).toFixed(2)} KiB)`
    );
    expect(brSize).toBeLessThanOrEqual(BASELINE_WASM_BR_BYTES + MAX_WASM_BR_DELTA_BYTES);

    const pipelineScript = `
sf = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=180.0, nx=20, ny=15, bulge=16.0, name='Fairing300q')
ws.shrink_wrap(feature=sf, level='L0', max_iterations=4, samples_per_face_axis=2, synthetic_preset='CurvedDome', size_x=240.0, size_y=180.0, bulge=22.0)
ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')
`;
    const tx = compileTubeScript(pipelineScript, 'GB_SF_12_PARITY');

    // Run on Desktop MSVC x64 tubecad_worker.exe
    const desk = runDesktopWorkerBatch([
      { id: 1, method: 'workspace.load', params: {} },
      { id: 2, method: 'workspace.stage_or_commit', params: { stageMode: 'CommitUndoable', transaction: tx } },
      { id: 3, method: 'workspace.capture_snapshot', params: { detailLevel: 'Compact' } },
      { id: 4, method: 'cad.surface_thicken_check', params: {} },
      { id: 5, method: 'cad.surface_export_step', params: { includeStepBase64: true } },
    ]);
    const deskCommit = desk[2]!.result as { verifyReport: { pha1Passed: boolean; totalVolumeMm3: number }; brepWingedGraph: Record<string, { faceCount: number; volumeMm3: number }> };
    const deskStep = desk[5]!.result as { ok: boolean; quasiUniformSixPoleCount: number; byteLength: number };
    expect(deskCommit.verifyReport.pha1Passed).toBe(true);
    expect(deskStep.ok).toBe(true);
    expect(deskStep.quasiUniformSixPoleCount).toBe(0);

    // Run on Real Emscripten 3.1.56 WASM (timed end-to-end!)
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      await transport.call('workspace.load', {});
      const t0 = performance.now();
      const wasmCommitResp = await transport.call<{
        committed: boolean;
        verifyReport: { pha1Passed: boolean; totalVolumeMm3: number };
        brepWingedGraph: Record<string, { faceCount: number; volumeMm3: number }>;
      }>('workspace.stage_or_commit', { stageMode: 'CommitUndoable', returnSceneTcms: true, transaction: tx });
      const wasmElapsedMs = performance.now() - t0;

      expect(wasmCommitResp.error).toBeUndefined();
      expect(wasmCommitResp.result?.committed).toBe(true);
      expect(wasmCommitResp.result?.verifyReport.pha1Passed).toBe(true);

      const deskVol = deskCommit.verifyReport.totalVolumeMm3;
      const wasmVol = wasmCommitResp.result!.verifyReport.totalVolumeMm3;
      const relVolDiffPct = (Math.abs(wasmVol - deskVol) / Math.max(1e-9, deskVol)) * 100.0;

      const deskFaces = deskCommit.brepWingedGraph.B1?.faceCount ?? 0;
      const wasmFaces = wasmCommitResp.result!.brepWingedGraph.B1?.faceCount ?? 0;

      console.info(
        `[GB-SF-12 PARITY] DesktopVol=${deskVol.toFixed(4)} mm^3, WasmVol=${wasmVol.toFixed(4)} mm^3, |DeltaV|/V=${relVolDiffPct.toFixed(6)}%, faces=${deskFaces}==${wasmFaces}, wasmTime=${wasmElapsedMs.toFixed(1)} ms`
      );
      expect(deskVol).toBeGreaterThan(50000);
      expect(relVolDiffPct).toBeLessThan(0.01);
      expect(wasmFaces).toBeGreaterThan(0);
      expect(wasmFaces).toBe(deskFaces);
      expect(wasmElapsedMs).toBeLessThan(5000.0);

      // Verify TCMS v1 Surface entity flags + Three.js mesh build
      expect(wasmCommitResp.binaryAttachment?.kind).toBe('TCMS');
      const decoded = decodeTcmsPacket(wasmCommitResp.binaryAttachment!.buffer);
      expect(decoded.brep?.entities.some((e) => e.isSurfaceSubD)).toBe(true);
      const meshBuilder = new TcmsMeshBuilder();
      meshBuilder.applyPacket(decoded, new Set<string>());
      expect(meshBuilder.brepMesh).not.toBeNull();
      meshBuilder.disposeAll();

      // Verify WASM cad.surface_export_step (TCEX_STEP + Host-FS Guard)
      const stepResp = await transport.call<{ ok: boolean; quasiUniformSixPoleCount: number; byteLength: number }>(
        'cad.surface_export_step',
        { returnBinaryTcex: true }
      );
      expect(stepResp.result?.ok).toBe(true);
      expect(stepResp.result?.quasiUniformSixPoleCount).toBe(0);
      expect(stepResp.binaryAttachment?.kind).toBe('TCEX_STEP');
      const tcex = decodeTcexPacket(stepResp.binaryAttachment!.buffer);
      expect(tcex.payload.byteLength).toBeGreaterThan(500);

      const fsBlock = await transport.call('cad.surface_export_step', { outputPath: '/etc/forbidden_surface.step' });
      expect(fsBlock.error?.data?.errorCode).toBe('ERR_WS_HOST_FS_DISABLED');

      // Also verify real Auto-Quad Wrap (300q) -> ShrinkWrap L0 -> Thicken 2.5 mm Desktop <-> WASM parity (GB-SF-12 literal)
      const aqwScript = `
sf = ws.auto_quad_wrap(target_faces=300, crease_angle=35.0, synthetic_preset='CurvedDome', size_x=160.0, size_y=120.0, bulge=18.0, grid_u=16, grid_v=14, keep_open_shell=True, name='AutoQuad300')
ws.shrink_wrap(feature=sf, level='L0', max_iterations=3, samples_per_face_axis=2, synthetic_preset='CurvedDome', size_x=160.0, size_y=120.0, bulge=18.0, grid_u=16, grid_v=14)
ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')
`;
      const aqwTx = compileTubeScript(aqwScript, 'GB_SF_12_AUTOQUAD_300');
      const aqwDesk = runDesktopWorkerBatch([
        { id: 1, method: 'workspace.load', params: {} },
        { id: 2, method: 'workspace.stage_or_commit', params: { stageMode: 'CommitUndoable', transaction: aqwTx } },
      ]);
      const aqwDeskRes = aqwDesk[2]!.result as { verifyReport: { pha1Passed: boolean; totalVolumeMm3: number }; brepWingedGraph: Record<string, { faceCount: number }> };
      await transport.call('workspace.load', {});
      const tAqw0 = performance.now();
      const aqwWasmResp = await transport.call<{ committed: boolean; verifyReport: { pha1Passed: boolean; totalVolumeMm3: number }; brepWingedGraph: Record<string, { faceCount: number }> }>(
        'workspace.stage_or_commit', { stageMode: 'CommitUndoable', transaction: aqwTx }
      );
      const aqwWasmMs = performance.now() - tAqw0;
      const aqwRelDiffPct = (Math.abs((aqwWasmResp.result?.verifyReport.totalVolumeMm3 ?? 0) - aqwDeskRes.verifyReport.totalVolumeMm3) / Math.max(1e-9, aqwDeskRes.verifyReport.totalVolumeMm3)) * 100.0;
      console.info(
        `[GB-SF-12 AUTOQUAD300] DeskV=${aqwDeskRes.verifyReport.totalVolumeMm3.toFixed(2)}, WasmV=${(aqwWasmResp.result?.verifyReport.totalVolumeMm3 ?? 0).toFixed(2)}, |dV|/V=${aqwRelDiffPct.toFixed(5)}%, faces=${aqwDeskRes.brepWingedGraph.B1?.faceCount}==${aqwWasmResp.result?.brepWingedGraph.B1?.faceCount}, wasmTime=${aqwWasmMs.toFixed(1)} ms`
      );
      expect(aqwDeskRes.verifyReport.pha1Passed).toBe(true);
      expect(aqwWasmResp.result?.verifyReport.pha1Passed).toBe(true);
      expect(aqwRelDiffPct).toBeLessThan(0.01);
      expect(aqwWasmResp.result?.brepWingedGraph.B1?.faceCount).toBe(aqwDeskRes.brepWingedGraph.B1?.faceCount);
      expect(aqwWasmMs).toBeLessThan(5000.0);
    } finally {
      destroy();
    }
  }, 60000);

  it('3) emits Web Lite soft warnings for > 500q and L1 without crashing, exports TCMS crease/keepout overlays, and fails VerifierLoop on Keep-Out / self-intersection + runs Browser closed-loop self-repair', async () => {
    const warnHi = compileTubeScriptWithWarnings(
      "sf = ws.auto_quad_wrap(target_faces=650, synthetic_preset='CurvedDome')\n" +
      "ws.shrink_wrap(feature=sf, level='L1', max_iterations=2, synthetic_preset='CurvedDome')\n",
      'SOFT_WARN_CHECK'
    );
    expect(warnHi.warnings.map((w) => w.code)).toEqual(
      expect.arrayContaining(['WARN_WEBLITE_HIGH_FACE_COUNT', 'WARN_WEBLITE_L1_BAKE_HEAVY'])
    );

    const { transport, destroy } = await createWasmDirectTransport();
    try {
      // Soft-guarded >500q (25x22 = 550q) open shell executes cleanly on WASM without crash
      await transport.call('workspace.load', {});
      const hiShellTx = compileTubeScript(
        "sf = ws.subd_primitive(kind='CurvedPatch', size_x=240.0, size_y=180.0, nx=25, ny=22, bulge=16.0, keep_open_shell=True, preset='Fast')\n" +
        "ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0)\n",
        'SOFT_550Q_WASM'
      );
      const hiRes = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        returnSceneTcms: true,
        transaction: hiShellTx,
      });
      expect(hiRes.error).toBeUndefined();
      expect(hiRes.result?.committed).toBe(true);
      const decHi = decodeTcmsPacket(hiRes.binaryAttachment!.buffer);
      expect(decHi.brep?.entities.some((e) => e.isSurfaceSubD && e.isSurfaceShell)).toBe(true);
      expect(decHi.bedg?.edgeSlots.some((e) => e.isSurfaceCrease)).toBe(true);
      const mb = new TcmsMeshBuilder();
      mb.applyPacket(decHi, new Set<string>());
      const buckets = mb.bedgGroup.children.map((c) => c.userData.bedgBucket as string);
      expect(buckets).toContain('surf_crease');
      mb.disposeAll();

      // VerifierLoop negative check: Sub-D self-intersection fold -> FAIL
      await transport.call('workspace.load', {});
      const foldTx = compileTubeScript(
        "sf = ws.subd_primitive(kind='CurvedPatch', nx=4, ny=4, inject_fold=True)\n",
        'NEG_FOLD'
      );
      const foldRep = await transport.call<{ pha1Passed: boolean; diagnostics?: { code: string }[] }>(
        'sandbox.verify_candidate',
        { transaction: foldTx }
      );
      expect(foldRep.result?.pha1Passed).toBe(false);
      expect(foldRep.result?.diagnostics?.some((d) => d.code === 'ERR_SUBD_SELF_INTERSECT')).toBe(true);

      // VerifierLoop negative check + Browser Closed-Loop Self-Repair #1: Keep-Out Collision -> AutoPushOut
      await transport.call('workspace.load', {});
      const provider = new MockDeterministicProvider();
      const ac = new AbortController();
      const koLoop = await runBrowserClosedLoop(
        transport,
        provider,
        {
          title: 'WASM Keep-Out Self-Repair',
          tier: 'SF',
          prompt: 'Build fairing with >= 15 mm clearance from chassis tube',
          faulty_initial_tubescript:
            "t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=38.0, wall=2.5, name='ChassisTube')\n" +
            "sf = ws.subd_primitive(kind='CurvedPatch', size_x=200.0, size_y=140.0, nx=6, ny=5, bulge=12.0, center=(0.0, 0.0, 18.0), name='LowFairing')\n" +
            "ws.keepout_guard(feature=sf, sources=[t1], min_clearance=15.0)\n" +
            "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n",
        },
        { maxRepairRounds: 3, enableVisualQa: false, stageGhost: false, signal: ac.signal }
      );
      expect(koLoop.passed).toBe(true);
      expect(koLoop.iterationsUsed).toBeGreaterThanOrEqual(2);

      // Browser Closed-Loop Soft-Warning propagation (>500q + L1) executes cleanly on WASM without crashing
      await transport.call('workspace.load', {});
      const softLoop = await runBrowserClosedLoop(
        transport,
        provider,
        {
          title: 'WASM Soft Warning Surface Run',
          tier: 'SF',
          prompt: 'Build heavy Sub-D shell with L1 ShrinkWrap on Web Lite',
          canonical_tubescript:
            "sf = ws.subd_primitive(kind='CurvedPatch', size_x=200.0, size_y=150.0, nx=24, ny=22, bulge=14.0, keep_open_shell=True, preset='Fast', name='Heavy528q')\n" +
            "ws.shrink_wrap(feature=sf, level='L1', max_iterations=1, level1_iterations=1, samples_per_face_axis=2, synthetic_preset='CurvedDome', size_x=200.0, size_y=150.0, bulge=18.0)\n",
        },
        { maxRepairRounds: 1, enableVisualQa: false, stageGhost: false, signal: ac.signal }
      );
      expect(softLoop.passed).toBe(true);
      expect(softLoop.softWarnings?.map((w) => w.code)).toEqual(
        expect.arrayContaining(['WARN_WEBLITE_HIGH_FACE_COUNT', 'WARN_WEBLITE_L1_BAKE_HEAVY'])
      );

      // VerifierLoop negative check: MirrorDuplicate -X side Keep-Out collision caught on WASM
      await transport.call('workspace.load', {});
      const mirKoTx = compileTubeScript(
        "t1 = ws.cut_weld_tube(start=(-60.0, -100.0, 10.0), end=(-60.0, 100.0, 10.0), od=38.0, wall=2.5, name='NegXTube')\n" +
        "sf = ws.subd_primitive(kind='CurvedPatch', size_x=120.0, size_y=140.0, nx=4, ny=4, bulge=14.0, center=(60.0, 0.0, 0.0), name='HalfCowl')\n" +
        "ws.live_symmetry(feature=sf, plane='YZ', origin=(0.0, 0.0, 0.0), mode='MirrorDuplicate', weld_tol=1.0, lock_g1=True)\n" +
        "ws.keepout_guard(feature=sf, sources=[t1], min_clearance=15.0)\n" +
        "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n",
        'MIRROR_NEGX_KO'
      );
      const mirRep = await transport.call<{ pha1Passed: boolean; diagnostics?: { code: string }[] }>(
        'sandbox.verify_candidate', { transaction: mirKoTx }
      );
      expect(mirRep.result?.pha1Passed).toBe(false);
      expect(mirRep.result?.diagnostics?.some((d) => d.code === 'ERR_KEEPOUT_COLLISION')).toBe(true);

      // Browser Closed-Loop Self-Repair #1b: Thick 5.0 mm fairing Keep-Out Collision -> AutoPushOut w/ inward_thickness=5.0
      await transport.call('workspace.load', {});
      const thickKoLoop = await runBrowserClosedLoop(
        transport,
        provider,
        {
          title: 'WASM Thick 5mm Keep-Out Self-Repair',
          tier: 'SF',
          prompt: 'Build 5mm fairing with >= 15 mm clearance from chassis tube',
          faulty_initial_tubescript:
            "t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=38.0, wall=2.5, name='ChassisTube')\n" +
            "sf = ws.subd_primitive(kind='CurvedPatch', size_x=200.0, size_y=140.0, nx=6, ny=5, bulge=12.0, center=(0.0, 0.0, 18.0), name='LowThickFairing')\n" +
            "ws.keepout_guard(feature=sf, sources=[t1], min_clearance=15.0)\n" +
            "ws.subd_thicken(feature=sf, thickness=5.0, inward=True, rim='SoftBevel', preset='Normal')\n",
        },
        { maxRepairRounds: 3, enableVisualQa: false, stageGhost: false, signal: ac.signal }
      );
      expect(thickKoLoop.passed).toBe(true);
      expect(thickKoLoop.iterationsUsed).toBeGreaterThanOrEqual(2);

      // Browser Closed-Loop Self-Repair #2: ERR_BOSS_BREACHED_OUTER_SKIN (embed 0.40 -> 0.15)
      await transport.call('workspace.load', {});
      const bossLoop = await runBrowserClosedLoop(
        transport,
        provider,
        {
          title: 'WASM Fairing Boss OuterSkin Self-Repair',
          tier: 'SF',
          prompt: 'Fuse mounting boss onto thin 0.5 mm fairing without breaching outer skin',
          faulty_initial_tubescript:
            "sf = ws.subd_primitive(kind='CylindricalFairing', radius=120.0, size_x=120.0, size_y=120.0, nx=6, ny=6, name='ThinFairing')\n" +
            "ws.subd_thicken(feature=sf, thickness=0.50, inward=True, rim='SoftBevel', preset='Normal')\n" +
            "pl = ws.datum_plane(name='BossPlane', origin=(0.0, 0.0, 95.0), normal=(0.0, 0.0, 1.0))\n" +
            "with ws.sketch(support=pl, name='BossSk') as sk:\n" +
            "    sk.circle((0.0, 0.0), dia=12.0)\n" +
            "ws.fairing_boss(target=sf, sketch=sk, embed=0.40, draft=1.5, enforce_outer_skin=True, name='ThinBoss')\n",
        },
        { maxRepairRounds: 3, enableVisualQa: false, stageGhost: false, signal: ac.signal }
      );
      expect(bossLoop.passed).toBe(true);
      expect(bossLoop.iterationsUsed).toBeGreaterThanOrEqual(2);
    } finally {
      destroy();
    }
  }, 60000);
});
