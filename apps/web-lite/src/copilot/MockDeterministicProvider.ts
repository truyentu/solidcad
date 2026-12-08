// apps/web-lite/src/copilot/MockDeterministicProvider.ts
// 100% Offline Deterministic Provider (No Key, PWA Ready) & 5-Gate In-Memory Sensor VQA Checklist (<= 450 lines).

import type { CadContextSnapshotJson, VerifyReportJson } from '../protocol/KernelTypes';
import type {
  CandidateProposal,
  CopilotTaskSpec,
  ICadAiProvider,
  RepairFeedbackPayload,
  VisualQaQuestion,
  VisualQaResult,
} from './CopilotTypes';
import { inspectHlrSvgString, inspectPngBase64Header } from './PromptBuilder';

export function evaluateSensorVqaInMemory(
  taskSpec: CopilotTaskSpec,
  verifyReport: VerifyReportJson,
  options?: { readonly skipHlrCheck?: boolean }
): VisualQaResult {
  const questions: VisualQaQuestion[] = [];
  let allYes = true;

  const pngMeta = inspectPngBase64Header(verifyReport.orthoPngBase64);
  const q1Ok = pngMeta.pngExists && pngMeta.widthPx >= 256 && pngMeta.heightPx >= 256 && pngMeta.byteSize > 800;
  questions.push({
    id: 'VQA_01_ORTHO_QUAD_PNG',
    question: 'Are all 4 orthographic views rendered cleanly in the 2x2 quad sheet PNG?',
    answer: q1Ok ? 'Yes' : 'No',
  });
  allYes = allYes && q1Ok;

  const hlrInfo = inspectHlrSvgString(verifyReport.hlrSvgContent);
  const visCount = verifyReport.hlrVisibleSegmentCount ?? hlrInfo.visibleCount;
  const hidCount = verifyReport.hlrHiddenSegmentCount ?? hlrInfo.hiddenCount;
  const skipHlr = Boolean(options?.skipHlrCheck && !taskSpec.require_hidden_lines);
  const svgOk = skipHlr ? true : hlrInfo.svgExists && visCount > 0;
  questions.push({
    id: 'VQA_02_TKHLR_SILHOUETTE',
    question: skipHlr
      ? 'TKHLR skipped on heavy NURBS/Sub-D scene (verified via 2x2 Ortho SoM PNG).'
      : 'Does the OCCT TKHLR vector projection contain valid visible silhouette strokes?',
    answer: svgOk ? 'Yes' : 'No',
  });
  allYes = allYes && svgOk;

  const volOk = (verifyReport.totalVolumeMm3 ?? 0) > 1.0 && Boolean(verifyReport.geometryValid);
  questions.push({
    id: 'VQA_03_MANIFOLD_SOLID_INTENT',
    question: 'Is the resulting 3D solid closed, watertight, and consistent with the requested feature topology?',
    answer: volOk ? 'Yes' : 'No',
  });
  allYes = allYes && volOk;

  if (taskSpec.require_hidden_lines) {
    const hasHidden = hidCount > 0 || hlrInfo.hasHiddenStrokes;
    questions.push({
      id: 'VQA_04_INTERNAL_BORE_OR_CAVITY',
      question: 'Are internal holes/cavities visible as dashed hidden lines in TKHLR projection?',
      answer: hasHidden ? 'Yes' : 'No',
    });
    allYes = allYes && hasHidden;
  }

  const focusHandles = (taskSpec.focus_handles ?? []).map((h) => h.trim()).filter(Boolean);
  if (focusHandles.length > 0) {
    const placedSom = new Set<string>(verifyReport.placedSomHandles ?? []);
    let somOk = false;
    if (taskSpec.require_focus_som) {
      somOk = focusHandles.some((h) => placedSom.has(h));
    } else {
      const focusBodies = new Set(
        focusHandles
          .filter((h) => {
            const u = h.toUpperCase();
            return u.startsWith('B') || u.startsWith('T') || u.startsWith('SM');
          })
          .map((h) => h.split('.')[0]!)
      );
      somOk =
        focusHandles.some((h) => placedSom.has(h)) ||
        (placedSom.size > 0 &&
          (focusBodies.size === 0 || Array.from(placedSom).some((s) => focusBodies.has(s.split('.')[0]!))));
    }
    questions.push({
      id: 'VQA_05_ROI_SOM_LABELS',
      question: `Are requested focus handles [${focusHandles.join(', ')}] visibly labeled with Set-of-Mark pills?`,
      answer: somOk ? 'Yes' : 'No',
    });
    allYes = allYes && somOk;
  }

  return {
    passed: allYes,
    questions,
    feedback: allYes ? '' : 'Visual QA failed on orthographic PNG or TKHLR SVG sensor checks.',
    tokensUsed: 0,
  };
}

function computeClearOffsetX(snapshot: CadContextSnapshotJson, halfWidthMm: number): number {
  const bodies = snapshot.parametricDag?.activeBodies ?? [];
  if (bodies.length === 0) return 0.0;
  const bbox = snapshot.globalAndScan?.worldBBoxMm;
  const maxX = bbox ? bbox.max[0] : Math.max(...bodies.map((b) => b.comMm[0])) + 120.0;
  return Math.round((maxX + halfWidthMm + 60.0) * 10) / 10;
}

function synthesizeFromNlPrompt(prompt: string, snapshot: CadContextSnapshotJson): string {
  const low = prompt.toLowerCase();
  const wing = snapshot.brepWingedGraph ?? {};
  const sel = snapshot.globalAndScan?.activeUserSelection ?? [];

  if ((low.includes('fillet') || low.includes('bo tròn') || low.includes('bo cạnh')) && wing.B1) {
    const edges = wing.B1.edges ?? [];
    let candEdges = sel.map((s) => s.handle).filter((h) => h.includes('.E'));
    if (candEdges.length === 0) {
      candEdges = edges
        .filter((e) => e.convexity === 'Convex' && e.lenMm >= 8.0)
        .slice(0, 2)
        .map((e) => e.id);
    }
    if (candEdges.length > 0) {
      const rMatch = /r\s*=?\s*(\d+(?:\.\d+)?)/i.exec(low);
      const rVal = rMatch ? Number(rMatch[1]) : 3.0;
      const listLiteral = candEdges.map((e) => `'${e}'`).join(', ');
      return `ws.fillet(edges=[${listLiteral}], radius=${rVal})\n`;
    }
  }

  if (/(wave.?2|power.?shell|3d.?curve|variable.?t|multires|lod\s*l[12]|pierced)/i.test(low)) {
    const cx = computeClearOffsetX(snapshot, 85.0);
    const centerArg = cx !== 0 ? `, center=(${cx.toFixed(1)}, 0.0, 0.0)` : '';
    return (
      `sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0${centerArg}, name='Wave2Fairing')\n` +
      "ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}, {'id': 2, 'kind': 'VertexDistanceMm', 'vA': 0, 'vB': 4, 'targetValue': 168.0}])\n" +
      "ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.0), (1, 0.0, 0.0, 1.2)])\n" +
      "ws.subd_power_shell(feature=sf, thickness=2.5, inward=True, face_regions=[(0, 1), (1, 1), (14, 2), (15, 2)], region_thickness=[(1, 3.5), (2, 1.8)], open_faces=[6], enable_pinch_relief=True)\n" +
      "crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='Wave2TrimCurve')\n" +
      "ws.sweep(path_sketch=crv, circular_diameter=8.0, name='Wave2TrimSweep')\n"
    );
  }

  if (/(sub-?d|fairing|vỏ xe|yếm xe|shrink.?wrap|cowl|fender|surface shell)/i.test(low)) {
    const cx = computeClearOffsetX(snapshot, 115.0);
    const centerArg = cx !== 0 ? `, center=(${cx.toFixed(1)}, 0.0, 0.0)` : '';
    return (
      `sf = ws.subd_primitive(kind='CurvedPatch', size_x=220.0, size_y=160.0, nx=6, ny=4, bulge=20.0${centerArg}, name='SubDFairing')\n` +
      "ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0, auto_fade_darts=True)\n" +
      "ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')\n"
    );
  }

  if (/\bhem\b|safety\s+hem|bẻ\s+mép\s+gập/i.test(low)) {
    const ox = computeClearOffsetX(snapshot, 80.0);
    const planeArg = ox !== 0 ? `, plane={'origin': (${ox.toFixed(1)}, 0.0, 0.0), 'normal': (0.0, 0.0, 1.0)}` : '';
    return (
      "ws.sheet_rule('SS400-2.0-V16')\n" +
      `sm = ws.base_flange(width=150.0, height=80.0, rule='SS400-2.0-V16'${planeArg}, name='SheetHemPanel')\n` +
      "ws.edge_flange(part=sm, edges=[0], length=28.0, angle=90.0, position='MaterialInside', auto_relief=True)\n" +
      "ws.hem(part=sm, edges=[2], hem_type='Open', length=14.0, gap=2.0, radius=2.0)\n" +
      "ws.normal_cut(part=sm, center=(50.0, 40.0), radius=5.0, kind='Circle', host_flange=0)\n" +
      "ws.normal_cut(part=sm, center=(100.0, 40.0), radius=5.0, kind='Circle', host_flange=0)\n"
    );
  }

  if (/(sheet.?metal|kim loại tấm|press.?brake|chấn|edge flange|bẻ mép|u-?channel|\bjog\b)/i.test(low)) {
    const ox = computeClearOffsetX(snapshot, 65.0);
    const planeArg = ox !== 0 ? `, plane={'origin': (${ox.toFixed(1)}, 0.0, 0.0), 'normal': (0.0, 0.0, 1.0)}` : '';
    return (
      "ws.sheet_rule('SS400-2.0-V16')\n" +
      `sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16'${planeArg}, name='SheetUChannel')\n` +
      "ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, position='MaterialInside', auto_relief=True)\n" +
      "ws.normal_cut(part=sm, center=(60.0, 35.0), radius=5.0, kind='Circle', host_flange=0)\n" +
      "ws.laser_etch(part=sm, text='SM-AI01', origin=(25.0, 35.0), text_height=6.0, host_flange=0)\n"
    );
  }

  if (low.includes('ống') || low.includes('tube') || low.includes('notch') || low.includes('roll cage')) {
    return (
      't1 = ws.bent_tube(pi_points=[(-260.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 260.0, 0.0)],\n' +
      "                  od=48.3, wall=3.0, clr=110.0, min_clamp=70.0, role='MainHoop', name='MainHoop')\n" +
      't2 = ws.cut_weld_tube(start=(-130.0, 0.0, 0.0), end=(-130.0, 200.0, 0.0),\n' +
      "                      od=38.0, wall=2.5, role='CrossBar', name='CrossBrace')\n" +
      "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n" +
      'ws.corner_gusset(tube_a=t1, tube_b=t2, leg=75.0, thickness=4.0, weld_gap=1.0, hole_dia=20.0)\n'
    );
  }

  if (low.includes('slot') || low.includes('rãnh')) {
    return (
      "with ws.sketch(support='XY') as sk:\n" +
      "    sk.center_rect((0.0, 0.0), w='130 mm', h='80 mm', fillet_r=8.0)\n" +
      '    sk.slot((-32.0, 0.0), (32.0, 0.0), width=11.0)\n' +
      "ws.extrude(sk, depth='6 mm', name='SlottedBracketPlate')\n"
    );
  }

  if (snapshot.globalAndScan?.scanLoaded && (low.includes('stl') || low.includes('scan') || low.includes('uptostl'))) {
    const grid = (snapshot.analyticObservations?.autoScanElevationGrid ?? []) as { x?: number; y?: number; zSurfaceMm?: number }[];
    const maxZ = grid.length > 0 ? Math.max(...grid.map((g) => Number(g.zSurfaceMm ?? 0))) : 20.0;
    const deckZ = Math.round((maxZ + 35.0) * 10) / 10;
    return (
      `pl = ws.datum_plane(name='ScanDeck', origin=(0.0, 0.0, ${deckZ}), normal=(0.0, 0.0, 1.0))\n` +
      'with ws.sketch(support=pl) as sk:\n' +
      '    sk.center_rect((0.0, 0.0), w=60.0, h=48.0, fillet_r=5.0)\n' +
      "boss = ws.extrude(sk, mode='UpToStl', weld_gap=1.5, flip=True, name='ScanStandoff')\n" +
      `ws.hole_wizard(target_body=boss, bolt_size='M8', hole_type='Simple', points=[(0.0, 0.0, ${deckZ})], axis=(0.0, 0.0, -1.0), through_all=True)\n`
    );
  }

  const thMatch = /(\d+(?:\.\d+)?)\s*mm/i.exec(low);
  const parsedTh = thMatch ? Number(thMatch[1]) : NaN;
  const thickness = Number.isFinite(parsedTh) && parsedTh >= 2.0 && parsedTh <= 30.0 ? parsedTh : 10.0;
  let support = "'XY'";
  for (const s of sel) {
    if (s.handle.includes('.F')) {
      support = `'${s.handle}'`;
      break;
    }
  }
  return (
    `with ws.sketch(support=${support}) as sk:\n` +
    "    sk.center_rect((0.0, 0.0), w='120 mm', h='80 mm', fillet_r=8.0)\n" +
    '    for sx in (-1, 1):\n' +
    '        for sy in (-1, 1):\n' +
    '            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)\n' +
    `ws.extrude(sk, depth='${thickness} mm', name='FlangeBracket')\n`
  );
}

export class MockDeterministicProvider implements ICadAiProvider {
  readonly kind = 'mock-deterministic' as const;
  readonly supportsVision = false;

  constructor(public readonly modelId = 'mock-deterministic') {}

  async generateCandidates(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    nCandidates: number,
    repairFeedback: RepairFeedbackPayload | null,
    signal: AbortSignal
  ): Promise<readonly CandidateProposal[]> {
    if (signal.aborted) {
      throw new DOMException('Aborted', 'AbortError');
    }

    if (!repairFeedback && taskSpec.faulty_initial_tubescript) {
      return [
        {
          kind: 'tubescript',
          payload: taskSpec.faulty_initial_tubescript,
          rationale: 'Initial unverified candidate prior to DFM feedback.',
          promptTokens: 180,
          completionTokens: 95,
        },
      ];
    }

    if (repairFeedback && taskSpec.faulty_initial_tubescript) {
      let script = repairFeedback.failedTubeScript || taskSpec.faulty_initial_tubescript;
      const diagText = repairFeedback.diagnostics
        .map((d) => `${d.code ?? ''} ${d.message ?? ''}`)
        .join(' ')
        .toUpperCase();
      const dfm = (repairFeedback.dfmSummary ?? {}) as Record<string, unknown>;
      const maxPen = Number(dfm.maxLaserInnerPenetrationMm ?? 0);
      if (script.includes('OuterDiameter') || maxPen > 1e-4 || diagText.includes('LASER')) {
        script = script.split('OuterDiameter').join('InnerDiameter');
      }
      const bentViol = Number(dfm.bentTubeViolationCount ?? 0);
      if (bentViol > 0 || /(CLAMP|STRAIGHT|CLR|TANGENT|OVERLAP)/.test(diagText)) {
        script = script.replace(/min_clamp\s*=\s*\d+(?:\.\d+)?/g, 'min_clamp=60.0');
        script = script.split('(-90.0, 0.0, 0.0)').join('(-280.0, 0.0, 0.0)');
      }
      if (diagText.includes('MIN_FLANGE_VDIE')) {
        let reqMin = 12.0;
        for (const d of repairFeedback.diagnostics) {
          if (d.code === 'WARN_MIN_FLANGE_VDIE') {
            const det = (d as { details?: { requiredValueMm?: number } }).details;
            if (det && typeof det.requiredValueMm === 'number') reqMin = Math.max(reqMin, det.requiredValueMm);
          }
        }
        const safeLen = Math.round(Math.max(15.0, reqMin + 3.0) * 10) / 10;
        script = script.replace(/length\s*=\s*(\d+(?:\.\d+)?)/g, (m, v) => (Number(v) < reqMin ? `length=${safeLen.toFixed(1)}` : m));
      }
      if (diagText.includes('HOLE_TO_BEND') || diagText.includes('SLOT_TO_BEND')) {
        script = script.replace(
          /center\s*=\s*\(\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*\)/g,
          (_m, sx, sy) => {
            const cx = Number(sx);
            const cy = Number(sy);
            const nx = cx < 25.0 ? Math.max(cx + 22.0, 45.0) : cx > 75.0 ? Math.min(cx - 22.0, 55.0) : cx;
            const ny = cy < 20.0 ? Math.max(cy + 18.0, 30.0) : cy > 45.0 ? Math.min(cy - 18.0, 35.0) : cy;
            return `center=(${nx.toFixed(1)}, ${ny.toFixed(1)})`;
          }
        );
      }
      if (diagText.includes('MISSING_RELIEF')) {
        script = script.split('auto_relief=False').join('auto_relief=True');
        script = script.replace(/forced_relief_depth\s*=\s*\d+(?:\.\d+)?/g, 'forced_relief_depth=5.0');
      }
      if (diagText.includes('FLAT_SELF_INTERSECTION')) {
        script = script.split('auto_miter=False').join('auto_miter=True');
        script = script.replace(/miter_gap\s*=\s*\d+(?:\.\d+)?/g, 'miter_gap=1.0');
      }
      if (diagText.includes('KEEPOUT')) {
        const mThk = /thickness\s*=\s*(\d+(?:\.\d+)?)/.exec(script);
        const thkArg = mThk ? `, include_thickness=True, inward_thickness=${Number(mThk[1]).toFixed(2)}` : '';
        if (!script.includes('auto_push_out')) {
          const mVar = /([a-zA-Z_][a-zA-Z0-9_]*)\s*=\s*ws\.(?:subd_primitive|subd_offset_wrap|auto_quad_wrap|subd_loft)\(/.exec(script);
          const sfArg = mVar ? `feature=${mVar[1]}, ` : '';
          const mClr = /min_clearance\s*=\s*(\d+(?:\.\d+)?)/.exec(script);
          const clrVal = mClr ? Number(mClr[1]) : 15.0;
          const pushLine = `ws.auto_push_out(${sfArg}min_clearance=${clrVal.toFixed(1)}${thkArg}, smooth_weight=0.15, max_iterations=16)\n`;
          if (script.includes('ws.subd_thicken(')) {
            script = script.replace('ws.subd_thicken(', pushLine + 'ws.subd_thicken(');
          } else {
            script = `${script.trimEnd()}\n${pushLine}`;
          }
        } else {
          script = script.replace(/ws\.auto_push_out\(([^)]*)\)/, (_m, inner: string) => {
            let body = inner.replace(/min_clearance\s*=\s*(\d+(?:\.\d+)?)/, (_m2, v: string) => `min_clearance=${(Number(v) + 1.5).toFixed(1)}`);
            body = body.replace(/smooth_weight\s*=\s*\d+(?:\.\d+)?/, 'smooth_weight=0.05');
            if (thkArg && !body.includes('inward_thickness')) body = body.trimEnd() + thkArg;
            return `ws.auto_push_out(${body})`;
          });
        }
      }
      if (diagText.includes('BREACHED_OUTER_SKIN')) {
        script = script.replace(/embed\s*=\s*\d+(?:\.\d+)?/g, 'embed=0.15');
      }
      if (diagText.includes('SUBD_SELF_INTERSECT')) {
        script = script.split('inject_fold=True').join('inject_fold=False');
      }
      return [
        {
          kind: 'tubescript',
          payload: script,
          rationale: 'Repaired DFM violations from C++ VerifierLoop diagnostics.',
          promptTokens: 240,
          completionTokens: 100,
        },
      ];
    }

    if (taskSpec.canonical_tubescript) {
      const cands: CandidateProposal[] = [
        {
          kind: 'tubescript',
          payload: taskSpec.canonical_tubescript,
          rationale: 'Canonical TubeScript macro.',
          promptTokens: 150,
          completionTokens: 80,
        },
      ];
      if (nCandidates >= 2 && taskSpec.suboptimal_tubescript) {
        cands.unshift({
          kind: 'tubescript',
          payload: taskSpec.suboptimal_tubescript,
          rationale: 'Suboptimal candidate for Best-of-N selection.',
          promptTokens: 150,
          completionTokens: 75,
        });
      }
      return cands;
    }

    const code = synthesizeFromNlPrompt(taskSpec.prompt || 'Create mounting flange bracket', snapshot);
    return [
      {
        kind: 'tubescript',
        payload: code,
        rationale: 'Offline deterministic TubeScript synthesized from workspace snapshot & selection.',
        promptTokens: 0,
        completionTokens: 0,
      },
    ];
  }

  async visualQaVerify(
    taskSpec: CopilotTaskSpec,
    _snapshot: CadContextSnapshotJson,
    verifyReport: VerifyReportJson,
    signal: AbortSignal
  ): Promise<VisualQaResult> {
    if (signal.aborted) {
      throw new DOMException('Aborted', 'AbortError');
    }
    return evaluateSensorVqaInMemory(taskSpec, verifyReport);
  }
}
