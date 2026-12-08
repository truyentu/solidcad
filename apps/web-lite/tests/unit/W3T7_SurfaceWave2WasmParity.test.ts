// apps/web-lite/tests/unit/W3T7_SurfaceWave2WasmParity.test.ts
// Wave 2 W2-S5 (GB-SF-W2-12) Dual-Edition Verification:
// 1) 100% Python <-> TypeScript TubeScript v5 AST JSON lockstep (<= 1e-7) across all 11 Wave 2 methods + 6 Eval v5 tasks.
// 2) Compressed WASM bundle ceiling (.wasm.br <= 6,904,889 B AND Wave 2 delta <= +120 KiB over 6,769,335 B).
// 3) Real Desktop C++ (tubecad_worker.exe) <-> Real WASM (tubecad_kernel.wasm) geometric parity (|DeltaV|/V < 0.01%):
//    - Torus + Bend + Taper (SF-02/22)
//    - G2 Curvature Match (Desktop SparseLU vs WASM CG) + SubD3DCurve -> Sweep Ø8 mm (SF-28)
//    - MultiRes LOD L1 + Dimension-Driven Sub-D + Power Shell 5.0 Variable-t & Open Face (SF-24/31)
// 4) TCMS v1 isSurface3DCurve bit7 (128U) -> surf_3d_curve bucket, 4 Wave 2 RPC tools, Web Lite LOD L2 > 2,000q soft warning & negative guards.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { READONLY_SELF_MEASURE_TOOLS } from '../../src/copilot/BrowserCopilotOrchestrator';
import {
  compileTubeScript,
  compileTubeScriptWithWarnings,
  WEBLITE_SOFT_LOD_L2_QUAD_LIMIT,
} from '../../src/copilot/TubeScriptWorkspaceDsl';
import type { IKernelTransport, KernelBinaryAttachment, KernelRpcResponse } from '../../src/protocol/IKernelTransport';
import { decodeTcexPacket, decodeTcmsPacket } from '../../src/protocol/TcmsDecoder';
import { TcmsMeshBuilder } from '../../src/viewport/TcmsMeshBuilder';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const REPO_ROOT = path.resolve(THIS_DIR, '../../../..');

const HARD_WASM_BR_CEILING_BYTES = 6_904_889;
const WAVE1_BASELINE_WASM_BR_BYTES = 6_769_335;
const MAX_WAVE2_WASM_BR_DELTA_BYTES = 120 * 1024; // +120 KiB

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

const ALL_11_WAVE2_METHODS_SCRIPT = `
tor = ws.subd_torus(major_radius=40.0, minor_radius=12.0, major_segs=16, minor_segs=10, center=(-80.0, 0.0, 0.0), name='TorW2')
con = ws.subd_cone(bottom_radius=25.0, top_radius=8.0, height=50.0, radial_segs=12, height_segs=4, capped=True, pure_quad_cap=True, base_center=(20.0, 0.0, 0.0), name='ConeW2')
plp = ws.subd_draw_on_plane(polygon_2d=[(-30.0, -25.0), (30.0, -25.0), (35.0, 25.0), (-35.0, 25.0)], plane_origin=(100.0, 0.0, 0.0), nx=4, ny=4, mode='PolygonGridFill', name='DrawW2')
ws.subd_align_geom(feature=plp, mode='EqualLength', edges=[(0, 1), (1, 2)], equal_length_mode='TargetMm', explicit_length=15.0, pin_vertices=[0])
ws.subd_deform(feature=tor, mode='Bend', origin=(-80.0, 0.0, 0.0), axis=(1.0, 0.0, 0.0), bend_dir=(0.0, 0.0, 1.0), angle=35.0)
ws.subd_quadize(feature=tor, allow_break_hard_creases=False, max_dihedral_angle=45.0)
ws.subd_multires_lod(feature=plp, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.2), (1, 0.0, 0.0, 1.5)])
ws.subd_g2_match(feature=plp, target_feature=con, border_vertices=[0, 1, 2, 3, 4], g0_tol=0.05, g1_tol=0.5, g2_rel_tol=0.05)
crv = ws.subd_3d_curve(source=plp, edges=[(0, 1), (1, 2), (2, 3)], samples_per_edge=9, sharp_break_deg=35.0, name='CrvW2')
ws.subd_power_shell(feature=plp, thickness=2.5, inward=True, face_regions={0: 1, 1: 1, 14: 2}, region_thickness={2: 1.8, 1: 3.5}, open_faces=[6], max_transition_slope=0.50)
ws.subd_dimension_solve(feature=plp, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 20.0}, {'id': 2, 'kind': 'PlaneOffsetMm', 'vertexIndices': [0, 1], 'planeOrigin': (0.0, 0.0, 0.0), 'planeNormal': (0.0, 0.0, 1.0), 'targetValue': 5.0}])
`;

describe('W3-T7 / W2-S5 (GB-SF-W2-12): Surface Wave 2 Lockstep v5, WASM Budget & Desktop<->WASM Parity', () => {
  it('1) achieves 100% AST JSON lockstep (<= 1e-7) between Python tubescript_surface_w2_v5.py and TS TubeScriptSurfaceWave2Dsl.ts across all 11 Wave 2 methods + 6 Eval v5 tasks', () => {
    const pyScript = `
import json, sys
sys.path.insert(0, r"${path.join(REPO_ROOT, 'tools/tubecad-ai-sidecar').replace(/\\/g, '\\\\')}")
sys.path.insert(0, r"${path.join(REPO_ROOT, 'tools/ai-eval').replace(/\\/g, '\\\\')}")
from tubecad_sidecar.orchestrator import READONLY_SELF_MEASURE_TOOLS
from tubecad_sidecar.tubescript_compiler import compile_tubescript
from tasks_v5_surface_wave2 import get_v5_surface_wave2_tasks

all11 = sys.argv[1]
out = {"all11": compile_tubescript(all11, "ALL11_WAVE2"), "readonlyTools": sorted(READONLY_SELF_MEASURE_TOOLS), "tasks": []}
for t in get_v5_surface_wave2_tasks():
    code = t["canonical_tubescript"]
    out["tasks"].append({"id": t["id"], "code": code, "tx": compile_tubescript(code, t["id"])})
print(json.dumps(out))
`;
    const pyOut = JSON.parse(
      execFileSync(PYTHON_EXE, ['-c', pyScript, ALL_11_WAVE2_METHODS_SCRIPT], {
        encoding: 'utf8',
        maxBuffer: 10 * 1024 * 1024,
      })
    ) as { all11: Record<string, unknown>; readonlyTools: string[]; tasks: { id: string; code: string; tx: Record<string, unknown> }[] };

    const tsAll11 = compileTubeScript(ALL_11_WAVE2_METHODS_SCRIPT, 'ALL11_WAVE2');
    expectDeepApproxEqual(tsAll11, pyOut.all11, 'all11_wave2_methods');

    // Lockstep Self-Measure read-only tool allowlist (Python Sidecar <-> Web Lite BrowserCopilotOrchestrator)
    const expectedW2Rpcs = [
      'cad.surface_lod_info',
      'cad.surface_dimension_check',
      'cad.surface_curve3d_info',
      'cad.surface_power_shell_check',
    ];
    for (const rpc of expectedW2Rpcs) {
      expect(pyOut.readonlyTools, `Python allowlist missing ${rpc}`).toContain(rpc);
      expect(READONLY_SELF_MEASURE_TOOLS.has(rpc), `Web Lite allowlist missing ${rpc}`).toBe(true);
    }
    expect(Array.from(READONLY_SELF_MEASURE_TOOLS).sort()).toEqual(pyOut.readonlyTools);

    // Strict int-key validation parity: reject '1abc' in TS just like Python int()
    expect(() =>
      compileTubeScript("sf=ws.subd_primitive(nx=4,ny=4)\nws.subd_power_shell(feature=sf, region_thickness={'1abc': 3.5})")
    ).toThrow();

    const emittedWave2 = new Set(
      (tsAll11.ops as { domainTypeId?: string }[])
        .map((o) => o.domainTypeId ?? '')
        .filter((d) => d.startsWith('surface.'))
    );
    expect(emittedWave2.size).toBe(11);

    expect(pyOut.tasks.length).toBe(6);
    for (const t of pyOut.tasks) {
      const tsTx = compileTubeScript(t.code, t.id);
      expectDeepApproxEqual(tsTx, t.tx, `eval_v5_${t.id}`);
    }
  });

  it('2) enforces .wasm.br <= 6,904,889 B and Wave 2 delta <= +120 KiB, and proves Desktop<->WASM parity (|DeltaV|/V < 0.01%) on Torus+Deform, G2 Match+3DCurve->Sweep & PowerShell+LOD+Dims', async () => {
    const brPath = path.join(REPO_ROOT, 'out/wasm-sdk/dist/tubecad_kernel.wasm.br');
    expect(fs.existsSync(brPath)).toBe(true);
    const brSize = fs.readFileSync(brPath).byteLength;
    const w2Delta = brSize - WAVE1_BASELINE_WASM_BR_BYTES;
    console.info(
      `[W2-S5 WASM.BR] size=${brSize} B (ceiling=${HARD_WASM_BR_CEILING_BYTES} B), Wave2 delta=${w2Delta >= 0 ? '+' : ''}${w2Delta} B (${(w2Delta / 1024).toFixed(2)} KiB / max +120 KiB)`
    );
    expect(brSize).toBeLessThanOrEqual(HARD_WASM_BR_CEILING_BYTES);
    expect(w2Delta).toBeLessThanOrEqual(MAX_WAVE2_WASM_BR_DELTA_BYTES);

    const cases: { name: string; script: string; checkCurveTcms?: boolean; checkAll4Rpcs?: boolean; maxWasmMs?: number }[] = [
      {
        name: 'Torus_Bend_Taper',
        script: `
tor = ws.subd_torus(major_radius=45.0, minor_radius=12.0, major_segs=16, minor_segs=10, name='DeformedTorus')
ws.subd_deform(feature=tor, mode='Bend', origin=(0.0, 0.0, 0.0), axis=(1.0, 0.0, 0.0), bend_dir=(0.0, 0.0, 1.0), angle=35.0)
ws.subd_deform(feature=tor, mode='Taper', origin=(0.0, 0.0, -12.0), axis=(0.0, 0.0, 1.0), start_scale=1.0, end_scale=0.88)
`,
      },
      {
        name: 'G2Match_3DCurve_Sweep',
        checkCurveTcms: true,
        script: `
with ws.sketch(support='XY', name='SlabSk') as sk:
    sk.center_rect((0.0, 0.0), w=100.0, h=80.0)
slab = ws.extrude(sk, depth=10.0, name='RefCadSlab')
sf = ws.subd_primitive(kind='CurvedPatch', size_x=100.0, size_y=80.0, nx=4, ny=4, bulge=8.0, center=(100.0, 0.0, 10.0), name='G2Fairing')
ws.subd_g2_match(feature=sf, target_feature=slab, border_vertices=[0, 5, 10, 15, 20], g0_tol=0.05, g1_tol=0.5, g2_rel_tol=0.05)
crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='TrimBeadCurve')
ws.sweep(path_sketch=crv, circular_diameter=8.0, name='TrimBeadSweep')
ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')
`,
      },
      {
        name: 'LOD_Dims_PowerShell_Curve',
        checkCurveTcms: true,
        checkAll4Rpcs: true,
        script: `
sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0, name='FullW2Fairing')
ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}, {'id': 2, 'kind': 'VertexDistanceMm', 'vA': 0, 'vB': 4, 'targetValue': 168.0}])
ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.0), (1, 0.0, 0.0, 1.2)])
ws.subd_power_shell(feature=sf, thickness=2.5, inward=True, face_regions={0: 1, 1: 1, 14: 2, 15: 2}, region_thickness={1: 3.5, 2: 1.8}, open_faces=[6], enable_pinch_relief=True)
crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='RidgeCurve')
ws.sweep(path_sketch=crv, circular_diameter=8.0, name='RidgeSweep')
`,
      },
      {
        name: 'CurvedG2_Cyl_R15_SparseLU_vs_CG',
        script: `
with ws.sketch(support='XY', name='CylSk15') as sk:
    sk.circle((0.0, 0.0), radius=15.0)
cyl = ws.extrude(sk, depth=40.0, name='TargetCyl15')
sf = ws.subd_primitive(kind='Cylinder', radius=16.0, height=40.0, radial_segs=12, height_segs=4, capped=False, center=(0.0, 0.0, 60.0), keep_open_shell=False, name='G2CylExt15')
ws.subd_g2_match(feature=sf, target_feature=cyl, border_vertices=[0,1,2,3,4,5,6,7,8,9,10,11,0], g0_tol=0.05, g1_tol=0.5, g2_rel_tol=0.05)
ws.subd_thicken(feature=sf, thickness=2.0, inward=True, rim='SoftBevel', preset='Normal')
`,
      },
      {
        name: 'AutoPick_ClosedBoundary_3DCurve_Sweep',
        checkCurveTcms: true,
        maxWasmMs: 20000.0,
        script: `
sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=14.0, name='AutoCrvFairing')
crv = ws.subd_3d_curve(source=sf, selection_mode='Boundary', samples_per_edge=9, name='AutoBoundaryCurve')
ws.sweep(path_sketch=crv, circular_diameter=6.0, name='AutoSweep')
ws.subd_thicken(feature=sf, thickness=2.5, inward=True)
`,
      },
      {
        name: 'Twist_CurveDeform_BakeLod_AlignPP',
        script: `
con = ws.subd_cone(bottom_radius=25.0, top_radius=0.0, height=55.0, radial_segs=12, height_segs=4, capped=True, pure_quad_cap=True, base_center=(-80.0, 0.0, 0.0), name='PointedTwistCone')
ws.subd_deform(feature=con, mode='Twist', origin=(-80.0, 0.0, 0.0), axis=(0.0, 0.0, 1.0), angle=45.0, smooth_falloff=True)
bx = ws.subd_primitive(kind='Box', size_x=80.0, size_y=20.0, size_z=20.0, nx=6, ny=2, nz=2, center=(60.0, 0.0, 0.0), name='RmfBox')
ws.subd_deform(feature=bx, mode='CurveDeform', origin=(20.0, 0.0, 0.0), axis=(1.0, 0.0, 0.0), source_up=(0.0, 0.0, 1.0), curve_points=[(20,0,0),(40,12,4),(60,0,8),(80,-12,4),(100,0,0)])
sf = ws.subd_primitive(kind='CurvedPatch', size_x=140.0, size_y=100.0, nx=4, ny=4, bulge=10.0, center=(0.0, 120.0, 0.0), name='BakeAlignFairing')
ws.subd_align_geom(feature=sf, mode='Parallel', ref_edge=[0, 1], edges=[(5, 6)], pin_vertices=[0, 1])
ws.subd_multires_lod(feature=sf, action='BakeShrinkWrap', level=1, synthetic_preset='CurvedDome', size_x=140.0, size_y=100.0, bulge=18.0, center=(0.0, 120.0, 0.0), max_iterations=4)
ws.subd_thicken(feature=sf, thickness=2.5, inward=True)
`,
      },
    ];

    const { transport, destroy } = await createWasmDirectTransport();
    try {
      for (const tc of cases) {
        const tx = compileTubeScript(tc.script, `W2_PARITY_${tc.name}`);
        const desk = runDesktopWorkerBatch([
          { id: 1, method: 'workspace.load', params: {} },
          { id: 2, method: 'workspace.stage_or_commit', params: { stageMode: 'CommitUndoable', transaction: tx } },
        ]);
        const deskCommit = desk[2]!.result as {
          committed: boolean;
          verifyReport: { pha1Passed: boolean; totalVolumeMm3: number };
          brepWingedGraph: Record<string, { faceCount: number }>;
        };
        expect(deskCommit.committed, `${tc.name} desktop commit`).toBe(true);
        expect(deskCommit.verifyReport.pha1Passed, `${tc.name} desktop pha1`).toBe(true);

        await transport.call('workspace.load', {});
        const t0 = performance.now();
        const wasmResp = await transport.call<{
          committed: boolean;
          verifyReport: { pha1Passed: boolean; totalVolumeMm3: number };
          brepWingedGraph: Record<string, { faceCount: number }>;
        }>('workspace.stage_or_commit', { stageMode: 'CommitUndoable', returnSceneTcms: true, transaction: tx });
        const wasmMs = performance.now() - t0;

        expect(wasmResp.error, `${tc.name} wasm error`).toBeUndefined();
        expect(wasmResp.result?.committed, `${tc.name} wasm commit`).toBe(true);
        expect(wasmResp.result?.verifyReport.pha1Passed, `${tc.name} wasm pha1`).toBe(true);

        const deskV = deskCommit.verifyReport.totalVolumeMm3;
        const wasmV = wasmResp.result!.verifyReport.totalVolumeMm3;
        const relDiffPct = (Math.abs(wasmV - deskV) / Math.max(1e-9, deskV)) * 100.0;
        console.info(
          `[W2-S5 PARITY ${tc.name}] DeskV=${deskV.toFixed(3)}, WasmV=${wasmV.toFixed(3)}, |dV|/V=${relDiffPct.toFixed(6)}%, wasmTime=${wasmMs.toFixed(1)} ms`
        );
        expect(deskV).toBeGreaterThan(5000);
        expect(relDiffPct).toBeLessThan(0.01);
        expect(wasmMs).toBeLessThan(tc.maxWasmMs ?? 5000.0);
        for (const bodyKey of Object.keys(deskCommit.brepWingedGraph)) {
          expect(wasmResp.result!.brepWingedGraph[bodyKey]?.faceCount).toBe(deskCommit.brepWingedGraph[bodyKey]?.faceCount);
        }

        if (tc.checkCurveTcms) {
          expect(wasmResp.binaryAttachment?.kind).toBe('TCMS');
          const decoded = decodeTcmsPacket(wasmResp.binaryAttachment!.buffer);
          expect(decoded.bedg?.edgeSlots.some((e) => e.isSurface3DCurve && e.handle.startsWith('CURVE3D_'))).toBe(true);
          const mb = new TcmsMeshBuilder();
          mb.applyPacket(decoded, new Set<string>());
          const buckets = mb.bedgGroup.children.map((c) => c.userData.bedgBucket as string);
          expect(buckets).toContain('surf_3d_curve');
          mb.disposeAll();
        }

        if (tc.checkAll4Rpcs) {
          const lod = await transport.call<{ ok: boolean; maxActiveEditLevel: number; totalStoredDeltaCount: number }>('cad.surface_lod_info', {});
          const dim = await transport.call<{ ok: boolean; totalConstraintCount: number; maxDistResidualMm: number }>('cad.surface_dimension_check', {});
          const crv = await transport.call<{ ok: boolean; curveCount: number; maxDeviationMm: number }>('cad.surface_curve3d_info', {});
          const ps = await transport.call<{ ok: boolean; piercedFaceCount: number; maxOuterSkinDriftMm: number }>('cad.surface_power_shell_check', {});
          const step = await transport.call<{ ok: boolean; quasiUniformSixPoleCount: number; byteLength: number }>('cad.surface_export_step', { returnBinaryTcex: true });

          expect(lod.result?.ok).toBe(true);
          expect(lod.result?.maxActiveEditLevel).toBe(1);
          expect(lod.result?.totalStoredDeltaCount).toBe(2);
          expect(dim.result?.ok).toBe(true);
          expect(dim.result?.maxDistResidualMm).toBeLessThanOrEqual(0.015);
          expect(crv.result?.ok).toBe(true);
          expect(crv.result?.curveCount).toBe(1);
          expect(crv.result?.maxDeviationMm).toBeLessThanOrEqual(0.015);
          expect(ps.result?.ok).toBe(true);
          expect(ps.result?.piercedFaceCount).toBeGreaterThanOrEqual(1);
          expect(ps.result?.maxOuterSkinDriftMm).toBeLessThanOrEqual(0.025);
          expect(step.result?.ok).toBe(true);
          expect(step.result?.quasiUniformSixPoleCount).toBe(0);
          expect(step.binaryAttachment?.kind).toBe('TCEX_STEP');
          expect(decodeTcexPacket(step.binaryAttachment!.buffer).payload.byteLength).toBeGreaterThan(500);
        }
      }
    } finally {
      destroy();
    }
  }, 150000);

  it('3) emits Web Lite soft warning WARN_WEBLITE_LOD_L2_HEAVY when LOD L2 > 2,000q and enforces negative Wave 2 guards cleanly on WASM', async () => {
    expect(WEBLITE_SOFT_LOD_L2_QUAD_LIMIT).toBe(2000);
    const heavy = compileTubeScriptWithWarnings(
      "sf = ws.subd_primitive(kind='CurvedPatch', nx=15, ny=10, name='Heavy150q')\n" +
      "ws.subd_multires_lod(feature=sf, action='SetLevel', level=2)\n",
      'LOD_L2_HEAVY'
    );
    expect(heavy.warnings.map((w) => w.code)).toContain('WARN_WEBLITE_LOD_L2_HEAVY');

    const heavyLoft = compileTubeScriptWithWarnings(
      "lf = ws.subd_loft(u_spans=20, v_spans=8, name='HeavyLoft160q')\n" +
      "ws.subd_multires_lod(feature=lf, action='SetLevel', level=2)\n",
      'LOD_L2_HEAVY_LOFT'
    );
    expect(heavyLoft.warnings.map((w) => w.code)).toContain('WARN_WEBLITE_LOD_L2_HEAVY');

    const light = compileTubeScriptWithWarnings(
      "sf = ws.subd_primitive(kind='CurvedPatch', nx=4, ny=3, name='Light12q')\n" +
      "ws.subd_multires_lod(feature=sf, action='SetLevel', level=2)\n",
      'LOD_L2_LIGHT'
    );
    expect(light.warnings.map((w) => w.code)).not.toContain('WARN_WEBLITE_LOD_L2_HEAVY');

    const { transport, destroy } = await createWasmDirectTransport();
    try {
      await transport.call('workspace.load', {});
      const badTorus = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: compileTubeScript('ws.subd_torus(major_radius=10.0, minor_radius=15.0)', 'BAD_TORUS'),
      });
      expect(badTorus.error).toBeDefined();

      const badLod = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: compileTubeScript(
          "sf = ws.subd_primitive(kind='CurvedPatch', nx=4, ny=4)\nws.subd_multires_lod(feature=sf, action='SetLevel', level=3)\n",
          'BAD_LOD3'
        ),
      });
      expect(badLod.error).toBeDefined();

      const badDim = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: compileTubeScript(
          "sf = ws.subd_primitive(kind='CurvedPatch', nx=4, ny=4)\n" +
          "ws.subd_dimension_solve(feature=sf, constraints=[{'id':1,'kind':'EdgeLengthMm','vA':0,'vB':1,'targetValue':30.0},{'id':2,'kind':'EdgeLengthMm','vA':0,'vB':1,'targetValue':80.0}])\n",
          'BAD_DIM'
        ),
      });
      expect(badDim.error).toBeDefined();
    } finally {
      destroy();
    }
  }, 45000);
});
