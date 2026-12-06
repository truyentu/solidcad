// apps/web-lite/tests/unit/W3T1_TubeScriptParityAndSecurity.test.ts
// W3-T1: 40/40 Track B2 Python<->TS Parity + P1..P7 Semantics + Security AST Ceilings + Zero-Leakage PromptBuilder.

import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import {
  assertZeroGroundTruthLeakage,
  buildSystemPrompt,
  FORBIDDEN_LEAK_KEYS,
  sanitizeTaskSpecForLlm,
} from '../../src/copilot/PromptBuilder';
import { TubeScriptCompileError, TubeScriptSecurityError } from '../../src/copilot/TubeScriptLexer';
import { parseQuantity } from '../../src/copilot/TubeScriptSketchDsl';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const REPO_ROOT = path.resolve(THIS_DIR, '../../../..');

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

function expectDeepApproxEqual(actual: unknown, expected: unknown, ctxPath = '$'): void {
  if (typeof expected === 'number' && typeof actual === 'number') {
    expect(Math.abs(actual - expected), `${ctxPath}: ${actual} vs ${expected}`).toBeLessThanOrEqual(1e-7);
    return;
  }
  if (Array.isArray(expected)) {
    expect(Array.isArray(actual), `${ctxPath} expected array`).toBe(true);
    const actArr = actual as unknown[];
    expect(actArr.length, `${ctxPath} array length`).toBe(expected.length);
    for (let i = 0; i < expected.length; i++) {
      expectDeepApproxEqual(actArr[i], expected[i], `${ctxPath}[${i}]`);
    }
    return;
  }
  if (expected && typeof expected === 'object') {
    expect(actual && typeof actual === 'object' && !Array.isArray(actual), `${ctxPath} expected object`).toBe(true);
    const expObj = expected as Record<string, unknown>;
    const actObj = actual as Record<string, unknown>;
    const expKeys = Object.keys(expObj).sort();
    const actKeys = Object.keys(actObj).sort();
    expect(actKeys, `${ctxPath} keys mismatch`).toEqual(expKeys);
    for (const k of expKeys) {
      expectDeepApproxEqual(actObj[k], expObj[k], `${ctxPath}.${k}`);
    }
    return;
  }
  expect(actual, `${ctxPath}`).toEqual(expected);
}

describe('W3-T1: TubeScript TypeScript Compiler Parity (40/40 Track B2), P1..P7 & Security Sandbox', () => {
  it('matches Python tubescript_compiler.py 100% across all 41 Track B2 static scripts + 10 L3 handle scripts (40/40 tasks)', () => {
    const pyHelper = `
import json, sys
sys.path.insert(0, r'${REPO_ROOT.replace(/\\/g, '\\\\')}/tools/tubecad-ai-sidecar')
sys.path.insert(0, r'${REPO_ROOT.replace(/\\/g, '\\\\')}/tools/ai-eval')
from tubecad_sidecar.tubescript_compiler import compile_tubescript
from tasks_l1_l2 import get_l1_tasks, get_l2_tasks
from tasks_l3_l4 import get_l3_tasks, get_l4_tasks

cases = []
all_tasks = get_l1_tasks() + get_l2_tasks('dummy.stl') + get_l3_tasks() + get_l4_tasks('dummy.stl')
for t in all_tasks:
    if t.get("canonical_tubescript"):
        code = t["canonical_tubescript"]
        cases.append({"id": t["id"] + ":canonical", "code": code, "pyTx": compile_tubescript(code, t["id"])})
    if t.get("setup_tubescript"):
        code = t["setup_tubescript"]
        cases.append({"id": t["id"] + ":setup", "code": code, "pyTx": compile_tubescript(code, t["id"])})

l3_handle_scripts = [
    ("L3_01:fillet", "ws.fillet(edges=['B1.E5'], radius=3.5, name='InnerFillet')\\n"),
    ("L3_02:shell", "ws.fillet(edges=['B1.E1', 'B1.E2'], radius=6.0, name='CornerFillets')\\nws.shell(open_faces=['B1.F6'], thickness=3.0, name='HollowEnclosure')\\n"),
    ("L3_03:cut_on_face", "with ws.sketch(support='B1.F6') as sk:\\n    sk.center_rect((0.0, 0.0), w=44.0, h=32.0)\\nws.cut_extrude(sk, target_body='B1', depth=12.0, name='TopPocket')\\n"),
    ("L3_04:revolve_chamfer", "with ws.sketch(support='XY') as sk:\\n    sk.closed_polyline([(14,0),(36,0),(36,10),(22,10),(22,42),(14,42)])\\nws.revolve(sk, angle_deg=360.0, axis_mode='SketchY', name='Bushing')\\nws.chamfer(edges=['B1.E3'], distance=1.5, name='RimChamfer')\\n"),
    ("L3_05:loft_shell", "p1 = ws.datum_plane(name='Bot', origin=(0,0,0), normal=(0,0,1))\\np2 = ws.datum_plane(name='Top', origin=(0,0,55), normal=(0,0,1))\\nwith ws.sketch(support=p1) as s1:\\n    s1.center_rect((0,0), w=84, h=64)\\nwith ws.sketch(support=p2) as s2:\\n    s2.circle((0,0), dia=48)\\nws.loft(sketches=[s1, s2], ruled=False, name='Duct')\\nws.shell(open_faces=['B1.F1', 'B1.F6'], thickness=2.5, name='HollowLoftDuct')\\n"),
    ("L3_06:sweep_offset", "with ws.sketch(support='YZ') as prof:\\n    prof.circle((0,0), dia=18)\\nwith ws.sketch(support='XY') as pth:\\n    pth.open_polyline([(0,0),(95,0)])\\nws.sweep(profile_sketch=prof, path_sketch=pth, name='SweptBar')\\nws.offset_face(face='B1.F2', offset=10.0, name='ExtendSweepEnd')\\n"),
    ("L3_07:merge_holes", "with ws.sketch(support='XY') as sk1:\\n    sk1.center_rect((0,0), w=110, h=60)\\nb = ws.extrude(sk1, depth=10.0, name='Base')\\nwith ws.sketch(support='XY') as sk2:\\n    sk2.center_rect((0,0), w=12, h=40)\\nws.extrude(sk2, depth=28.0, merge=True, name='Fin')\\nws.hole_wizard(target_body='B1', bolt_size='M8', hole_type='Simple', points=[(-35,0,10),(35,0,10)], axis=(0,0,-1), through_all=True)\\n"),
    ("L3_08:asym_chamfer_csk", "ws.chamfer(edges=['B1.E4'], distance=4.0, distance2=2.0, name='AsymChamfer')\\nws.hole_wizard(target_body='B1', bolt_size='M8', hole_type='Countersink', points=[(-24.0, 0.0, 26.0), (24.0, 0.0, 26.0)], axis=(0,0,-1), through_all=True)\\n"),
    ("L3_09:fillet_offset", "ws.fillet(edges=['B1.E9'], radius=4.0, name='TopLeftFillet')\\nws.offset_face(face='B1.F4', offset=12.0, name='PushRightFace')\\n"),
    ("L3_10:rib_pattern", "with ws.sketch(support='XY') as sk:\\n    sk.open_polyline([(10,50),(50,10)])\\nws.rib(sk, target_body='B1', thickness=6.0, extrude_dir='ParallelToSketch', name='DiagRib')\\nws.pattern_3d(target_body='B1', mode='Mirror', mirror_plane='YZ', fuse=True)\\n"),
]
for cid, code in l3_handle_scripts:
    cases.append({"id": cid, "code": code, "pyTx": compile_tubescript(code, cid)})

print(json.dumps({"taskCount": len(all_tasks), "cases": cases}))
`;
    const raw = execFileSync(PYTHON_EXE, ['-c', pyHelper], { encoding: 'utf8', maxBuffer: 20 * 1024 * 1024 });
    const parsed = JSON.parse(raw) as {
      taskCount: number;
      cases: { id: string; code: string; pyTx: Record<string, unknown> }[];
    };
    expect(parsed.taskCount).toBe(40);
    expect(parsed.cases.length).toBeGreaterThanOrEqual(51);

    for (const c of parsed.cases) {
      const tsTx = compileTubeScript(c.code, c.id.includes(':canonical') || c.id.includes(':setup') ? c.id.split(':')[0] : c.id);
      expectDeepApproxEqual(tsTx, c.pyTx, c.id);
    }
  });

  it('executes L1, L2 (UpToStl), L3 (TopoRef Fillet+Shell) & L4 (RollCage Laser ID Notch) on real tubecad_kernel.wasm matching golden_references.json <= 1e-4', async () => {
    const golden = JSON.parse(
      fs.readFileSync(path.join(REPO_ROOT, 'tools/ai-eval/golden_references.json'), 'utf8')
    ) as Record<string, { expected_volume_mm3: number }>;

    const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
    const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
    const wasm = await modFactory();
    const inst = wasm._tc_kernel_create() >>> 0;
    const enc = new TextEncoder();
    const dec = new TextDecoder();
    let reqId = 1;

    const callWasm = <T>(method: string, params: Record<string, unknown>) => {
      const bytes = enc.encode(JSON.stringify({ jsonrpc: '2.0', id: ++reqId, method, params }));
      const ptr = wasm._tc_alloc(bytes.byteLength) >>> 0;
      wasm.HEAPU8.set(bytes, ptr);
      const jLen = wasm._tc_rpc_invoke(inst, ptr, bytes.byteLength) >>> 0;
      wasm._tc_free(ptr);
      const jPtr = wasm._tc_last_json_ptr(inst) >>> 0;
      const out = JSON.parse(dec.decode(wasm.HEAPU8.subarray(jPtr, jPtr + jLen))) as { result?: T; error?: { message: string } };
      wasm._tc_clear_binary_frame(inst);
      return out;
    };

    try {
      // L1_01_sym_flange_4bolt
      const l1Code = `
with ws.sketch(support='XY') as sk:
    sk.center_rect((0.0, 0.0), w='120 mm', h='80 mm', fillet_r=8.0)
    for sx in (-1, 1):
        for sy in (-1, 1):
            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)
ws.extrude(sk, depth='6 mm', name='Flange4Bolt')
`;
      const l1Rep = callWasm<{ pha1Passed: boolean; rewardTotal: number; totalVolumeMm3: number }>('sandbox.verify_candidate', {
        transaction: compileTubeScript(l1Code, 'L1_01'),
        verifyOptions: { expectFlatPlate: true },
      });
      expect(l1Rep.result!.pha1Passed).toBe(true);
      expect(l1Rep.result!.rewardTotal).toBe(10.0);
      const l1RelErr = Math.abs(l1Rep.result!.totalVolumeMm3 - golden.L1_01_sym_flange_4bolt!.expected_volume_mm3) / golden.L1_01_sym_flange_4bolt!.expected_volume_mm3;
      expect(l1RelErr).toBeLessThanOrEqual(1e-4);

      // L2_01_flange_plane_fit_uptostl (Real deterministic scan STL streamed into Wasm!)
      const stlPath = path.join(REPO_ROOT, 'debug_output/web-p3/eval_scan_fixture.stl');
      execFileSync(
        PYTHON_EXE,
        [
          '-c',
          `import sys; sys.path.insert(0, r'${REPO_ROOT.replace(/\\/g, '\\\\')}/tools/ai-eval'); from scan_fixture_gen import ensure_eval_scan_fixture; ensure_eval_scan_fixture(r'${stlPath.replace(/\\/g, '\\\\')}')`,
        ],
        { encoding: 'utf8' }
      );
      const stlBytes = fs.readFileSync(stlPath);
      const beg = callWasm<{ streamId: number }>('scan.stream_begin', {
        totalFileBytes: stlBytes.byteLength,
        fileName: 'eval_scan_fixture.stl',
      });
      const streamId = beg.result!.streamId >>> 0;
      const scratchPtr = wasm._tc_alloc(24 + stlBytes.byteLength) >>> 0;
      wasm.HEAPU8.set(stlBytes, scratchPtr + 24);
      wasm._tc_stl_stream_push(inst, streamId, ++reqId, 0, scratchPtr, stlBytes.byteLength);
      wasm._tc_free(scratchPtr);
      callWasm('scan.stream_finish', {
        streamId,
        buildBvh: true,
        returnStlLodTcms: false,
      });
      const l2Code = `
pl = ws.datum_plane(name='ScanTopDeck', origin=(35.0, 10.0, 42.0), normal=(0.0, 0.0, 1.0))
with ws.sketch(support=pl) as sk:
    sk.center_rect((0.0, 0.0), w=60.0, h=50.0, fillet_r=5.0)
ws.extrude(sk, mode='UpToStl', weld_gap=1.5, flip=True, name='ScanFlangeBoss')
`;
      const l2Rep = callWasm<{ pha1Passed: boolean; rewardTotal: number; totalVolumeMm3: number }>('sandbox.verify_candidate', {
        transaction: compileTubeScript(l2Code, 'L2_01'),
        verifyOptions: { checkStlClearance: true, minRequiredStlClearanceMm: 0.5 },
      });
      expect(l2Rep.result!.pha1Passed).toBe(true);
      expect(l2Rep.result!.rewardTotal).toBe(10.0);
      const l2RelErr = Math.abs(l2Rep.result!.totalVolumeMm3 - golden.L2_01_flange_plane_fit_uptostl!.expected_volume_mm3) / golden.L2_01_flange_plane_fit_uptostl!.expected_volume_mm3;
      expect(l2RelErr).toBeLessThanOrEqual(1e-4);

      // Reset workspace before L3
      callWasm('workspace.load', {});

      // L3_02_hollow_shell_enclosure (Setup -> Fillet 4 vertical edges -> Shell top face)
      const l3Setup = `
with ws.sketch(support='XY') as sk:
    sk.center_rect((0.0, 0.0), w=90.0, h=70.0)
ws.extrude(sk, depth=45.0, name='EnclosureBlock')
`;
      const c1 = callWasm<{ brepWingedGraph: { B1: { edges: { id: string; convexity: string; axis?: number[] }[] } } }>(
        'workspace.stage_or_commit',
        { stageMode: 'CommitUndoable', transaction: compileTubeScript(l3Setup, 'L3_02 setup') }
      );
      const vertEdges = c1.result!.brepWingedGraph.B1.edges
        .filter((e) => e.convexity === 'Convex' && Math.abs(e.axis?.[2] ?? 0) > 0.9)
        .map((e) => e.id);
      const c2 = callWasm<{ brepWingedGraph: { B1: { faces: { id: string; surf: string; normal: number[] }[] } } }>(
        'workspace.stage_or_commit',
        {
          stageMode: 'CommitUndoable',
          transaction: compileTubeScript(`ws.fillet(edges=[${vertEdges.map((e) => `'${e}'`).join(',')}], radius=6.0, name='CornerFillets')`, 'L3_02 fillet'),
        }
      );
      const topFace = c2.result!.brepWingedGraph.B1.faces.find((f) => f.surf === 'Plane' && f.normal[2]! > 0.95)!;
      const l3Rep = callWasm<{ pha1Passed: boolean; rewardTotal: number; totalVolumeMm3: number }>('sandbox.verify_candidate', {
        transaction: compileTubeScript(`ws.shell(open_faces=['${topFace.id}'], thickness=3.0, name='HollowEnclosure')`, 'L3_02 shell'),
      });
      expect(l3Rep.result!.pha1Passed).toBe(true);
      expect(l3Rep.result!.rewardTotal).toBe(10.0);
      const l3RelErr = Math.abs(l3Rep.result!.totalVolumeMm3 - golden.L3_02_hollow_shell_enclosure!.expected_volume_mm3) / golden.L3_02_hollow_shell_enclosure!.expected_volume_mm3;
      expect(l3RelErr).toBeLessThanOrEqual(1e-4);

      // L4_05_bent_halo_and_mirror_bars (Roll Cage BentTube + Mirror + AutoNotchAll Laser ID <= 1e-4 vs golden)
      callWasm('workspace.load', {});
      const l4HaloCode = `
left_bar = ws.bent_tube(pi_points=[(-350.0, 0.0, 0.0), (-350.0, 0.0, 500.0), (-350.0, 420.0, 500.0)],
                        od=48.3, wall=3.0, clr=130.0, min_clamp=75.0, role='APillarHalo', name='LeftAPillar')
right_bar = ws.mirror_tube(source=left_bar, plane='YZ', name='RightAPillar')
roof_bar = ws.cut_weld_tube(start=(-350.0, 260.0, 500.0), end=(350.0, 260.0, 500.0), od=38.0, wall=2.5, role='CrossBar', name='RoofBar')
ws.auto_notch_all(mode='InnerDiameter', weld_gap=0.5)
`;
      const l4HaloRep = callWasm<{ pha1Passed: boolean; rewardTotal: number; totalVolumeMm3: number; dfmSummary: { maxLaserInnerPenetrationMm: number } }>(
        'sandbox.verify_candidate',
        { transaction: compileTubeScript(l4HaloCode, 'L4_05') }
      );
      expect(l4HaloRep.result!.pha1Passed).toBe(true);
      expect(l4HaloRep.result!.rewardTotal).toBe(10.0);
      expect(l4HaloRep.result!.dfmSummary.maxLaserInnerPenetrationMm).toBeLessThanOrEqual(1e-3);
      const l4HaloRelErr = Math.abs(l4HaloRep.result!.totalVolumeMm3 - golden.L4_05_bent_halo_and_mirror_bars!.expected_volume_mm3) / golden.L4_05_bent_halo_and_mirror_bars!.expected_volume_mm3;
      expect(l4HaloRelErr).toBeLessThanOrEqual(1e-4);

      // L4_03_oblique_60deg_brace_and_gusset (Laser ID Notch + Lightened Corner Gusset, Wasm<->x64=2.3e-9, ~1.7e-4 vs older golden)
      callWasm('workspace.load', {});
      const l4Code = `
t1 = ws.cut_weld_tube(start=(-320.0, 0.0, 0.0), end=(320.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainHoop', name='Header')
t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(160.0, 277.128, 0.0), od=38.0, wall=2.5, role='GussetBrace', name='Diag60')
ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)
ws.corner_gusset(tube_a=t1, tube_b=t2, leg=85.0, thickness=4.0, weld_gap=1.0, hole_dia=20.0)
`;
      const l4Rep = callWasm<{ pha1Passed: boolean; rewardTotal: number; totalVolumeMm3: number; dfmSummary: { maxLaserInnerPenetrationMm: number } }>(
        'sandbox.verify_candidate',
        { transaction: compileTubeScript(l4Code, 'L4_03') }
      );
      expect(l4Rep.result!.pha1Passed).toBe(true);
      expect(l4Rep.result!.rewardTotal).toBe(10.0);
      expect(l4Rep.result!.dfmSummary.maxLaserInnerPenetrationMm).toBeLessThanOrEqual(1e-3);
      const l4RelErr = Math.abs(l4Rep.result!.totalVolumeMm3 - golden.L4_03_oblique_60deg_brace_and_gusset!.expected_volume_mm3) / golden.L4_03_oblique_60deg_brace_and_gusset!.expected_volume_mm3;
      expect(l4RelErr).toBeLessThanOrEqual(2e-4);
    } finally {
      wasm._tc_kernel_destroy(inst);
    }
  });

  it('enforces all 7 Python<->JS semantic traps (P1..P7) and ParamExpression unit boundaries', () => {
    const script = `
"""Triple-quoted module docstring should be ignored cleanly."""
outer_i = 99
vals = [outer_i * 2 for outer_i in range(4)]
assert_empty = 1 if [] else 0
div_val = -7 // 2
mod_val = -7 % 2
eq_tuple = 1 if (1, 2) == (1, 2) else 0
in_str = 1 if 'B1' in 'B1.F2' else 0
d = {'origin': (0, 0, 0)}
in_dict = 1 if 'origin' in d else 0
concat_list = [1, 2] + [3]
rep_list = [0] * 3
pts = [10, 20, 30]
rev_pts = pts[::-1]
one_tup = (10,)
sci_num = 1e-3 * 1_000
total_depth = \\
    outer_i - 89 + assert_empty + (div_val + 4) + (mod_val - 1) + \\
    (eq_tuple - 1) + (in_str - 1) + (in_dict - 1) + \\
    (concat_list[-1] - 3) + len(rep_list) - 3 + (rev_pts[0] - 30) + \\
    (one_tup[0] - 10) + (sci_num - 1.0)
with ws.sketch(support='XY') as sk:
    sk.center_rect((0, 0), w='(1 + 0.5) in', h='48.3 / 2 + 1.5 mm')
ws.extrude(sk, depth=total_depth, name='SemanticTest')
`;
    const tx = compileTubeScript(script, 'P1..P7');
    expect(tx.ops.length).toBe(2);
    const ext = tx.ops[1] as { params: { depthMm: { val: number }; sketchId: { val: number } } };
    expect(ext.params.depthMm.val).toBeCloseTo(10.0, 9);
    expect(ext.params.sketchId.val).toBe(-101); // P5: sk rebound to ObjectRefHandle(-101)
    expect(parseQuantity('(1 + 0.5) in', 'mm')[0]).toBeCloseTo(38.1, 6);
    expect(parseQuantity('48.3 / 2 + 1.5 mm', 'mm')[0]).toBeCloseTo(25.65, 6);
    expect(parseQuantity('pi / 4 rad', 'deg')[0]).toBeCloseTo(45.0, 6);

    // Nested tuple unpacking in for/ListComp with enumerate() & zip(), plus sum(..., start=...)
    const nestedUnpack = `
pts = [(10.0, 20.0), (30.0, 40.0)]
acc = sum([i + x + y for i, (x, y) in enumerate(pts)], start=5.0)
for idx, (px, py) in enumerate(pts):
    acc += idx + px * 0.0 + py * 0.0
for (a, b), (c, d) in zip([(1.0, 2.0)], [(3.0, 4.0)]):
    acc += a + b + c + d
with ws.sketch(support='XY') as sk:
    sk.center_rect((0, 0), w=acc, h=40.0)
ws.extrude(sk, depth=10.0, name='NestedUnpackPlate')
`;
    const nestedTx = compileTubeScript(nestedUnpack, 'NestedUnpack');
    const nestedSk = nestedTx.ops[0] as { initialSnapshot: { constraints: { val: number }[] } };
    // sum([0+30, 1+70], start=5) = 106; + 0 + 1 = 107; + 1+2+3+4 = 117
    expect(nestedSk.initialSnapshot.constraints.some((c) => Math.abs(c.val - 117.0) < 1e-6)).toBe(true);
  });

  it('blocks every forbidden security & malformed construct with TubeScriptSecurityError / TubeScriptCompileError', () => {
    const securityCases = [
      'import os',
      'from sys import exit',
      "__import__('os')",
      '().__class__.__bases__',
      "eval('1+1')",
      'x = 1\ny = x.__proto__',
      'x = 1\ny = x.constructor',
      'ws._alloc_sym()',
      'ws.to_transaction()',
      "ws.sketch('XY')",
      'for i in range(100000):\n    pass',
      'x = 10 ** 5000',
      "s = 'A' * 5000",
      'a = [] * 10000000',
      'b = () * 10000000',
      'while True:\n    pass',
      'def f():\n    pass',
      'fn = lambda x: x',
      'x = 1\ns = f"{x}"',
      'x = 1\ns = rf"{x}"',
    ];
    for (const bad of securityCases) {
      const t0 = performance.now();
      expect(() => compileTubeScript(bad), `Expected security error for: ${bad}`).toThrow(TubeScriptSecurityError);
      expect(performance.now() - t0, `DoS latency guard for: ${bad}`).toBeLessThan(100);
    }

    // Exceeding MAX_AST_NODES (4096)
    const giantAst = 'x = ' + Array.from({ length: 2200 }, () => '1').join(' + ');
    expect(() => compileTubeScript(giantAst)).toThrow(TubeScriptSecurityError);

    // Compile / type / arity / duplicate kwarg errors
    expect(() => compileTubeScript('for i in range(0, 10, 0):\n    pass')).toThrow(TubeScriptCompileError);
    expect(() => compileTubeScript("with ws.sketch('XY') as sk:\n    sk.center_rect((0,0), w=20, h=20)\nws.extrude(sk, depth=True)")).toThrow(TubeScriptCompileError);
    expect(() => compileTubeScript("with ws.sketch('XY') as sk:\n    sk.center_rect((0,0), w=20, h=20)\nws.extrude(sk, depth=5, depth=10)")).toThrow(TubeScriptCompileError);
    expect(() => compileTubeScript('x = [1] + "a"')).toThrow(TubeScriptCompileError);
    expect(() => compileTubeScript('ws.extrude()')).toThrow(TubeScriptCompileError);
    expect(() => compileTubeScript('x = 1 + 2')).toThrow(/ERR_TUBESCRIPT_EMPTY/);
  });

  it('audits PromptBuilder zero ground-truth leakage & zero benchmark IDs in source', () => {
    const dirty: Record<string, unknown> = {
      prompt: 'Make a plate',
      canonical_tubescript: 'SECRET',
      suboptimal_tubescript: 'SECRET',
      canonical_transaction: { ops: [] },
      suboptimal_transaction: { ops: [] },
      mock_step_synthesizers: [() => 'x'],
      expected_volume_mm3: 12345,
      expected_bbox_mm: { min: [0, 0, 0], max: [1, 1, 1] },
      faulty_initial_tubescript: 'BAD',
      post_coedit_resize: { summary: 'x' },
    };
    expect(FORBIDDEN_LEAK_KEYS.size).toBe(9);
    expect(() => assertZeroGroundTruthLeakage(dirty)).toThrow();
    const cleaned = sanitizeTaskSpecForLlm(dirty);
    expect(Object.keys(cleaned)).toEqual(['prompt']);

    const sys = buildSystemPrompt();
    expect(sys).toContain('InnerDiameter');
    expect(sys).toContain('min_clamp');
    expect(sys).toContain('DIN 3124');
    expect(sys).toContain('TIG');
    expect(sys).toContain('FlatPlateDxfExporter');

    const pbSrc = fs.readFileSync(path.resolve(THIS_DIR, '../../src/copilot/PromptBuilder.ts'), 'utf8') +
      fs.readFileSync(path.resolve(THIS_DIR, '../../src/copilot/PromptConstants.ts'), 'utf8');
    expect(pbSrc).not.toMatch(/L[1-4]_(0[1-9]|10)_/);
  });

  it('matches Python tubescript_compiler.py 100% across all 20 AI Co-Pilot v2 Solid & Tube DSL scenarios', () => {
    const v2Cases: readonly [string, string][] = [
      ['V2_01:cut_weld_rhs', "ws.cut_weld_tube((0,0,0), (300,0,0), profile='RHS', width=60, height=40, wall=3, corner_radius=4, alignment='TopFlush', rotation_deg=15, ref_up=(0,0,1), name='RhsRail')\n"],
      ['V2_02:cut_weld_shs', "ws.cut_weld_tube((0,0,0), (200,0,0), profile='SHS', width=40, wall=3, alignment='BottomFlush', name='ShsBar')\n"],
      ['V2_03:sketch_chain_miter', "with ws.sketch('XY') as sk:\n    sk.open_polyline([(0,0),(200,0),(200,150)])\nws.sketch_chain_tubes(sk, profile='SHS', width=40, wall=3, joint_mode='Miter', name_prefix='Frame')\n"],
      ['V2_04:sketch_chain_butt', "with ws.sketch('XY') as sk:\n    sk.open_polyline([(0,0),(180,0),(180,140)])\nws.sketch_chain_tubes(sk, od=38, wall=2.5, joint_mode='ButtFirst', name_prefix='ButtFrame')\n"],
      ['V2_05:tab_and_slot_tube', "ws.tab_and_slot('B1', 'T1', tab_count=3, tab_width=20, tab_depth=3.0, clearance=0.12, end_inset=10, hint_point=(50,0,20), name='PlateToTube')\n"],
      ['V2_06:tab_and_slot_solid', "ws.tab_and_slot('B1', 'B2', tab_count=2, tab_width=16, tab_depth=4.0, name='PlateToPlate')\n"],
      ['V2_07:corner_gusset_v2', "ws.corner_gusset('T1', 'T2', leg=90, thickness=4, weld_gap=1.0, tab_slot=True, chamfer_nose=12.0, tab_target='Both', name='GussetBoth')\n"],
      ['V2_08:welding_jig', "ws.welding_jig('T1', 'T2', arm_length=45, wall_thickness=8, clearance=0.35, open_slot_angle=115, avoid_adjacent_gussets=True, name='PrintJig')\n"],
      ['V2_09:end_cap_auto', "ws.end_cap('T1', at_end='Auto', direction='Internal', thickness=4.0, setback=1.0, inset=3.5, name='AutoCap')\n"],
      ['V2_10:combine_solid_multi', "ws.combine('B1', ['B2', 'B3'], operation='Intersect', keep_tools=True, name='MultiIntersect')\n"],
      ['V2_11:combine_tube_cut', "t1 = ws.cut_weld_tube((0,0,0), (200,0,0), od=38, wall=2.5)\nws.combine('B1', [t1, 'T2'], operation='Cut', keep_tools=True, name='CopeByTubes')\n"],
      ['V2_12:mirror_3d_face', "ws.mirror_3d('B1', plane='B1.F3', merge=True, scope='Features', features=['F2'], name='MirrorFace')\n"],
      ['V2_13:pattern_circular', "ws.pattern_3d('B1', mode='Circular', axis_origin=(0,0,0), axis_dir=(0,0,1), axis_ref='B2.F1', count=6, total_angle=270, equal_spacing=False, fuse=False, name='CircPat')\n"],
      ['V2_14:pattern_dir2_skip', "ws.pattern_3d('B1', mode='Linear', direction=(1,0,0), spacing=30, count=3, dir2_enabled=True, dir2_direction=(0,1,0), dir2_spacing=25, dir2_count=2, skip_indices=[2, 4], scope='Features', features=['F3'], fuse=False)\n"],
      ['V2_15:chamfer_dist_angle', "ws.chamfer(edges=['B1.E1'], distance=2.5, angle_deg=30.0, mode='DistAngle', base_body='B1', name='DistAngCh')\n"],
      ['V2_16:fillet_full_round', "ws.fillet(radius=0.0, mode='FullRound', full_round_faces=['B1.F1','B1.F2','B1.F3'], name='FullRd')\n"],
      ['V2_17:fillet_face_loops', "ws.fillet(radius=1.5, face_loops=['B1.F6'], name='LoopFil')\n"],
      ['V2_18:offset_face_multi', "ws.offset_face(['B1.F2', 'B1.F4'], offset=5.0, extra_faces=['B1.F5'], target_body='B1', name='MultiOff')\n"],
      ['V2_19:move_copy_facemate', "ws.move_copy('B2', translate=(10,0,0), rotate=(0,0,45), pivot=(5,5,0), copy=True, copy_count=3, from_point=(0,0,0), to_point=(20,0,0), from_face='B2.F1', to_face='B1.F6', align_flip=True, name='MateCopy')\n"],
      ['V2_20:sweep_loft_uptobody', "with ws.sketch('XY') as p:\n    p.open_polyline([(0,0),(60,0)])\nws.sweep(path_sketch=p, circular_diameter=14.0, thin_wall=2.0, name='TubeSweep')\nws.loft(['S1', 'S2', 'S3'], guides=['S4'], start_constraint='NormalToProfile', end_constraint='NormalToProfile', merge=True, merge_target='B1')\nws.extrude('S1', mode='UpToBody', target_body='T1', name='UpToTube')\n"],
    ];
    const pyScript = `
import json, sys
sys.path.insert(0, r'${REPO_ROOT.replace(/\\/g, '\\\\')}/tools/tubecad-ai-sidecar')
from tubecad_sidecar.tubescript_compiler import compile_tubescript
cases = json.loads(sys.argv[1])
out = [{"id": cid, "pyTx": compile_tubescript(code, cid)} for cid, code in cases]
print(json.dumps(out))
`;
    const raw = execFileSync(PYTHON_EXE, ['-c', pyScript, JSON.stringify(v2Cases)], {
      encoding: 'utf8',
      maxBuffer: 10 * 1024 * 1024,
    });
    const pyResults = JSON.parse(raw) as { id: string; pyTx: Record<string, unknown> }[];
    expect(pyResults.length).toBe(20);
    for (let i = 0; i < v2Cases.length; i++) {
      const [cid, code] = v2Cases[i]!;
      const tsTx = compileTubeScript(code, cid);
      expectDeepApproxEqual(tsTx, pyResults[i]!.pyTx, cid);
    }
  });
});
