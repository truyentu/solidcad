// apps/web-lite/src/copilot/PromptBuilder.ts
// Zero-Leakage TubeScript Prompt Builder, Token-Budget Context Compressor & 3x3 Scan Elevation Probe (<= 450 lines).

import type { KernelRpcResponse } from '../protocol/IKernelTransport';
import type {
  BoundingBox3Json,
  CadContextSnapshotJson,
  VerifyReportJson,
  WingedEntityJson,
} from '../protocol/KernelTypes';
import type { CopilotTaskSpec, RepairFeedbackPayload } from './CopilotTypes';
import {
  EXEMPLARS_BY_DOMAIN,
  FORBIDDEN_LEAK_KEYS,
  inspectHlrSvgString,
  inspectPngBase64Header,
  TUBESCRIPT_SYSTEM_PROMPT,
} from './PromptConstants';

export {
  EXEMPLARS_BY_DOMAIN,
  FORBIDDEN_LEAK_KEYS,
  inspectHlrSvgString,
  inspectPngBase64Header,
  TUBESCRIPT_SYSTEM_PROMPT,
};

export function assertZeroGroundTruthLeakage(payload: unknown): void {
  if (Array.isArray(payload)) {
    for (const item of payload) assertZeroGroundTruthLeakage(item);
    return;
  }
  if (payload && typeof payload === 'object') {
    for (const [k, v] of Object.entries(payload as Record<string, unknown>)) {
      if (FORBIDDEN_LEAK_KEYS.has(k)) throw new Error(`Ground-truth key '${k}' leaked into LLM payload!`);
      assertZeroGroundTruthLeakage(v);
    }
  }
}

export function sanitizeTaskSpecForLlm<T extends Record<string, unknown>>(taskSpec: T): Record<string, unknown> {
  const clean = (obj: unknown): unknown => {
    if (typeof obj === 'function') return undefined;
    if (Array.isArray(obj)) return obj.map(clean).filter((v) => v !== undefined);
    if (obj && typeof obj === 'object') {
      const out: Record<string, unknown> = {};
      for (const [k, v] of Object.entries(obj as Record<string, unknown>)) {
        if (FORBIDDEN_LEAK_KEYS.has(k) || typeof v === 'function') continue;
        const cv = clean(v);
        if (cv !== undefined) out[k] = cv;
      }
      return out;
    }
    return obj;
  };
  const cleaned = clean(taskSpec ?? {}) as Record<string, unknown>;
  assertZeroGroundTruthLeakage(cleaned);
  return cleaned;
}

export function selectFewShotExemplars(taskSpec: CopilotTaskSpec, snapshot: CadContextSnapshotJson): string {
  const tier = taskSpec.tier;
  if (tier && tier in EXEMPLARS_BY_DOMAIN) return EXEMPLARS_BY_DOMAIN[tier];
  const promptLow = (taskSpec.prompt ?? '').toLowerCase();
  const chosen: string[] = [];
  if (Object.keys(snapshot.brepWingedGraph ?? {}).length > 0) chosen.push(EXEMPLARS_BY_DOMAIN.L3);
  if (snapshot.globalAndScan?.scanLoaded || snapshot.analyticObservations || promptLow.includes('stl') || promptLow.includes('scan')) {
    chosen.push(EXEMPLARS_BY_DOMAIN.L2);
  }
  if (/(sub-?d|fairing|vỏ xe|yếm|shrink.?wrap|wheel arch|cowl|fender|surface shell|power.?shell|3d.?curve|g2.?match|multires|lod\s*l?[012]|torus|quadize|thicken)/i.test(promptLow)) chosen.push(EXEMPLARS_BY_DOMAIN.SF);
  if (/(sheet|flange|hem|jog|bend|press.?brake|v-?die|k-?factor|tấm|chấn|bẻ mép|trải phẳng|u-?channel|laser.?etch|normal.?cut|corner.?relief)/i.test(promptLow)) chosen.push(EXEMPLARS_BY_DOMAIN.SM);
  if (/(tube|ống|roll|cage|hoop|notch|ngàm|gusset|bản mã)/i.test(promptLow)) chosen.push(EXEMPLARS_BY_DOMAIN.L4);
  if (chosen.length === 0) chosen.push(EXEMPLARS_BY_DOMAIN.L1);
  return chosen.slice(0, 2).join('\n');
}

export function buildSystemPrompt(includeExemplars = false, tierHint?: 'L1' | 'L2' | 'L3' | 'L4' | 'SM' | 'SF'): string {
  if (!includeExemplars) return TUBESCRIPT_SYSTEM_PROMPT;
  const ex = tierHint ? EXEMPLARS_BY_DOMAIN[tierHint] : Object.values(EXEMPLARS_BY_DOMAIN).join('\n');
  return `${TUBESCRIPT_SYSTEM_PROMPT}\n### Reference Syntax Exemplars\n\`\`\`python\n${ex}\`\`\`\n`;
}

export function compactWingedGraph(
  wing: Record<string, WingedEntityJson> | undefined,
  snapshot?: CadContextSnapshotJson,
  focusHandles: readonly string[] = [],
  maxChars = 24000
): Record<string, unknown> {
  if (!wing) return {};
  const comMap = new Map<string, readonly [number, number, number]>();
  for (const ab of snapshot?.parametricDag?.activeBodies ?? []) comMap.set(ab.bodyHandle, ab.comMm);
  const focusSet = new Set<string>(focusHandles);
  for (const sel of snapshot?.globalAndScan?.activeUserSelection ?? []) if (sel.handle) focusSet.add(sel.handle);
  const focusBodies = new Set<string>(Array.from(focusSet).map((h) => h.split('.')[0]!));

  const entries = Object.entries(wing).sort(([a], [b]) => {
    return (focusBodies.has(a) ? 0 : 1) - (focusBodies.has(b) ? 0 : 1) || a.localeCompare(b);
  });

  const buildCompact = (maxEdgesSec: number, maxFacesSec: number): Record<string, unknown> => {
    const out: Record<string, unknown> = {};
    for (const [bodyId, bdata] of entries) {
      const isFocused = focusBodies.size === 0 || focusBodies.has(bodyId);
      const rawFaces = bdata.faces ?? [];
      const rawEdges = bdata.edges ?? [];
      const keptFaces = isFocused
        ? rawFaces
        : [...rawFaces].sort((x, y) => (focusSet.has(y.id) ? 1 : 0) - (focusSet.has(x.id) ? 1 : 0) || y.areaMm2 - x.areaMm2).slice(0, maxFacesSec);
      const keptEdges = isFocused
        ? rawEdges
        : [...rawEdges].sort((x, y) => (focusSet.has(y.id) ? 1 : 0) - (focusSet.has(x.id) ? 1 : 0) || y.lenMm - x.lenMm).slice(0, maxEdgesSec);
      out[bodyId] = {
        name: bdata.name || bodyId,
        isTubeMember: Boolean(bdata.isTubeMember),
        isSheetMetal: Boolean(bdata.isSheetMetal),
        volumeMm3: bdata.volumeMm3 ?? 0,
        centerOfMassMm: bdata.centerOfMassMm ?? bdata.comMm ?? comMap.get(bodyId) ?? [],
        faces: keptFaces.map((f) => ({
          id: f.id, surf: f.surf, normal: f.normal, areaMm2: f.areaMm2,
          ...(f.centroidMm ? { centroidMm: f.centroidMm } : {}),
          ...(f.radiusMm !== undefined ? { radiusMm: f.radiusMm } : {}),
          ...(f.innerLoops !== undefined ? { innerLoops: f.innerLoops } : {}),
        })),
        edges: keptEdges.map((e) => ({
          id: e.id, curve: e.curve, convexity: e.convexity, lenMm: e.lenMm, faces: e.faces,
          ...(e.closed !== undefined ? { closed: e.closed } : {}),
          ...(e.radiusMm !== undefined ? { radiusMm: e.radiusMm } : {}),
          ...(e.axis ? { axis: e.axis } : {}),
          ...(e.centroidMm ? { centroidMm: e.centroidMm } : {}),
        })),
      };
    }
    return out;
  };

  let compact = buildCompact(Number.MAX_SAFE_INTEGER, Number.MAX_SAFE_INTEGER);
  if (JSON.stringify(compact).length > maxChars) compact = buildCompact(24, 24);
  if (JSON.stringify(compact).length > maxChars) compact = buildCompact(10, 10);
  return compact;
}

export function formatSpatialContext(
  taskSpec: Record<string, unknown>,
  snapshot: CadContextSnapshotJson,
  maxContextChars = 24000
): string {
  const sections: string[] = [];
  const constraints: Record<string, unknown> = {};
  if (taskSpec.verify_options) constraints.verifyOptions = taskSpec.verify_options;
  if (taskSpec.require_hidden_lines) constraints.requireInternalHiddenLines = true;
  if (taskSpec.roi_box_mm) constraints.roiBoxMm = taskSpec.roi_box_mm;
  const focusHandles = Array.isArray(taskSpec.focus_handles) ? (taskSpec.focus_handles as string[]) : [];
  if (focusHandles.length > 0) constraints.focusHandles = focusHandles;
  if (typeof taskSpec.domain_hint === 'string' && taskSpec.domain_hint) constraints.domainHint = taskSpec.domain_hint;
  if (Object.keys(constraints).length > 0) sections.push(`### Verification & ROI Constraints\n${JSON.stringify(constraints)}`);

  const gs = snapshot.globalAndScan;
  const scanCtx: Record<string, unknown> = {};
  if (gs.scanLoaded) scanCtx.scanLoaded = true;
  if (gs.scanTriangleCount > 0) scanCtx.scanTriangleCount = gs.scanTriangleCount;
  if (gs.worldBBoxMm) scanCtx.worldBBoxMm = gs.worldBBoxMm;
  if (gs.activeCropBoxMm) scanCtx.activeCropBoxMm = gs.activeCropBoxMm;
  if (gs.extractedDatums?.length) scanCtx.extractedDatums = gs.extractedDatums;
  if (gs.liveSectionPolylines2D?.length) scanCtx.liveSectionPolylines2D = gs.liveSectionPolylines2D;
  if (gs.activeUserSelection?.length) {
    scanCtx.activeUserSelection = gs.activeUserSelection;
  } else if (Array.isArray(taskSpec.active_user_selection) && taskSpec.active_user_selection.length > 0) {
    scanCtx.activeUserSelection = taskSpec.active_user_selection;
  }
  if (gs.lastMeasureResult && Object.keys(gs.lastMeasureResult).length > 0) scanCtx.lastMeasureResult = gs.lastMeasureResult;
  if (Object.keys(scanCtx).length > 0) sections.push(`### Global Workspace, Selection & Scan State\n${JSON.stringify(scanCtx)}`);

  if (snapshot.analyticObservations && Object.keys(snapshot.analyticObservations).length > 0) {
    sections.push(`### Point2CAD Analytic Scan Observations (\`scan.query_analytic\`)\n${JSON.stringify(snapshot.analyticObservations)}`);
  }

  const dag = snapshot.parametricDag;
  if (dag.nodes.length > 0 || dag.activeBodies.length > 0) {
    const dagView: Record<string, unknown> = { rollbackIndex: dag.rollbackIndex, activeBodies: dag.activeBodies, nodes: dag.nodes };
    if (snapshot.structuredDiagnostics.length > 0) dagView.structuredDiagnostics = snapshot.structuredDiagnostics;
    sections.push(`### Parametric Feature DAG\n${JSON.stringify(dagView)}`);
  }

  const wingBudget = Math.max(4000, maxContextChars - sections.join('\n\n').length);
  const wing = compactWingedGraph(snapshot.brepWingedGraph, snapshot, focusHandles, wingBudget);
  sections.push(
    Object.keys(wing).length > 0
      ? `### B-Rep Winged Topology Graph (\`B*.F*\` Faces & \`B*.E*\` Edges)\n${JSON.stringify(wing)}`
      : '### B-Rep Winged Topology Graph\n(Empty CAD workspace — create base sketch/datum/tube features.)'
  );
  if (snapshot.measureObservations && snapshot.measureObservations.length > 0) {
    sections.push(`### Self-Measure Observations (\`cad.measure\` / \`cad.sheet_dfm\` / \`cad.sheet_bend_table\` / \`cad.surface_get_cage\` / \`cad.surface_lod_info\` / \`cad.surface_dimension_check\` / \`cad.surface_curve3d_info\` / \`cad.surface_power_shell_check\`)\n${JSON.stringify(snapshot.measureObservations)}`);
  }
  if (snapshot.forceTubeScriptOutput) {
    sections.push('### FINAL SYNTHESIS REQUIRED\nRead-only measurement budget exhausted. Output the final ```python ... ``` `TubeScript` block now (no more tool_calls).');
  }
  return sections.join('\n\n');
}

export function formatRepairFeedback(repairFeedback: RepairFeedbackPayload): string {
  const lines = [
    '### SELF-REPAIR REQUIRED — Previous attempt failed C++ VerifierLoop / Visual QA',
    'Fix every geometry, topological handle, syntax, or shop-floor DFM error listed below and output the complete corrected `TubeScript`.',
  ];
  const failed = repairFeedback.failedTubeScript.trim();
  if (failed) lines.push(`#### Failed \`TubeScript\` from Previous Round\n\`\`\`python\n${failed}\n\`\`\``);
  if (repairFeedback.diagnostics.length > 0) {
    lines.push(`#### C++ VerifierLoop / Compiler Diagnostics\n${JSON.stringify(repairFeedback.diagnostics, null, 2)}`);
  }
  const summary: Record<string, unknown> = { ...(repairFeedback.dfmSummary ?? {}) };
  if (repairFeedback.rewardTotal !== undefined) summary.rewardTotal = repairFeedback.rewardTotal;
  if (repairFeedback.geometryValid !== undefined) summary.geometryValid = repairFeedback.geometryValid;
  if (repairFeedback.dfmAllClear !== undefined) summary.dfmAllClear = repairFeedback.dfmAllClear;
  if (repairFeedback.danglingTopoRefCount !== undefined) summary.danglingTopoRefCount = repairFeedback.danglingTopoRefCount;
  if (repairFeedback.solveSpaceConflictCount !== undefined) summary.solveSpaceConflictCount = repairFeedback.solveSpaceConflictCount;
  if (Object.keys(summary).length > 0) lines.push(`#### Quantitative Verifier Metrics\n${JSON.stringify(summary)}`);
  return lines.join('\n\n');
}

export function buildUserPrompt(
  taskSpec: CopilotTaskSpec,
  snapshot: CadContextSnapshotJson,
  repairFeedback: RepairFeedbackPayload | null = null,
  includeExemplars = true,
  maxContextChars = 24000
): string {
  const cleanSpec = sanitizeTaskSpecForLlm(taskSpec as unknown as Record<string, unknown>);
  const title = String(cleanSpec.title ?? '').trim();
  const goal = String(cleanSpec.prompt ?? '').trim();
  const stepIdx = cleanSpec.current_step_index;
  let header = `### Engineering Design Goal${typeof stepIdx === 'number' ? ` (Step ${stepIdx + 1})` : ''}\n`;
  if (title && title.toLowerCase() !== goal.toLowerCase()) header += `**Title:** ${title}\n`;
  header += `**Instruction:** ${goal}`;

  const parts = [header, formatSpatialContext(cleanSpec, snapshot, maxContextChars)];
  if (includeExemplars) {
    parts.push(`### Domain Pattern Exemplar (Syntax & DFM Reference Only)\n\`\`\`python\n${selectFewShotExemplars(cleanSpec as unknown as CopilotTaskSpec, snapshot)}\`\`\``);
  }
  if (repairFeedback) parts.push(formatRepairFeedback(repairFeedback));
  parts.push('Return ONLY the executable ```python ... ``` `TubeScript` block.');
  return parts.join('\n\n');
}

export interface ScanElevationHit {
  readonly x: number;
  readonly y: number;
  readonly zSurfaceMm: number;
  readonly zBottomMm?: number;
  readonly zUndersideMm?: number;
}

export async function probeScanHeightGrid(
  rpcCall: <T = unknown>(method: string, params?: Record<string, unknown>) => Promise<KernelRpcResponse<T>>,
  snapshot: CadContextSnapshotJson,
  roiBoxMm?: BoundingBox3Json
): Promise<ScanElevationHit[]> {
  const gs = snapshot.globalAndScan;
  if (!gs?.scanLoaded) return [];
  const bbox = roiBoxMm ?? gs.activeCropBoxMm ?? gs.worldBBoxMm;
  if (!bbox) return [];
  const dx = bbox.max[0] - bbox.min[0];
  const dy = bbox.max[1] - bbox.min[1];
  const zTopSeed = bbox.max[2] + 50.0;
  const zBotSeed = bbox.min[2] - 50.0;
  const hits: ScanElevationHit[] = [];

  for (const fx of [0.2, 0.5, 0.8]) {
    for (const fy of [0.2, 0.5, 0.8]) {
      const sx = Math.round((bbox.min[0] + fx * dx) * 100) / 100;
      const sy = Math.round((bbox.min[1] + fy * dy) * 100) / 100;
      try {
        const resTop = await rpcCall<{ valid?: boolean; hit?: boolean; originOrPointMm?: number[] }>(
          'scan.query_analytic', { query: 'raycast', seedPointWorld: [sx, sy, zTopSeed], directionWorld: [0, 0, -1] }
        );
        const top = resTop.result;
        if (!top?.valid || !top.hit || !top.originOrPointMm) continue;
        const zTopVal = Math.round((top.originOrPointMm[2] ?? 0) * 100) / 100;
        const entry: { x: number; y: number; zSurfaceMm: number; zBottomMm?: number; zUndersideMm?: number } = {
          x: Math.round((top.originOrPointMm[0] ?? sx) * 100) / 100,
          y: Math.round((top.originOrPointMm[1] ?? sy) * 100) / 100,
          zSurfaceMm: zTopVal,
        };
        const resBot = await rpcCall<{ valid?: boolean; hit?: boolean; originOrPointMm?: number[] }>(
          'scan.query_analytic', { query: 'raycast', seedPointWorld: [sx, sy, zBotSeed], directionWorld: [0, 0, 1] }
        );
        const bot = resBot.result;
        if (bot?.valid && bot.hit && bot.originOrPointMm) {
          const zBotVal = Math.round((bot.originOrPointMm[2] ?? zTopVal) * 100) / 100;
          entry.zBottomMm = zBotVal;
          if (Math.abs(zTopVal - zBotVal) > 0.05) entry.zUndersideMm = zBotVal;
        }
        hits.push(entry);
      } catch {
        continue;
      }
    }
  }
  return hits;
}

export function buildVqaPrompt(
  taskSpec: CopilotTaskSpec,
  snapshot: CadContextSnapshotJson,
  verifyReport: VerifyReportJson
): string {
  const cleanSpec = sanitizeTaskSpecForLlm(taskSpec as unknown as Record<string, unknown>);
  const pngInfo = inspectPngBase64Header(verifyReport.orthoPngBase64);
  const hlrInfo = inspectHlrSvgString(verifyReport.hlrSvgContent);
  const cadBBox = verifyReport.cadBBoxMm ?? snapshot.globalAndScan.worldBBoxMm ?? {};
  const wingSummary = compactWingedGraph(snapshot.brepWingedGraph, snapshot, [], 8000);
  return (
    `CADCodeVerify Visual QA Inspection for task: '${String(cleanSpec.prompt ?? '')}'\n` +
    `- Orthographic 2x2 Quad Sheet sensor status: ${JSON.stringify(pngInfo)}\n` +
    `- OCCT TKHLR vector projection report: ${JSON.stringify(hlrInfo)}\n` +
    `- Verified B-Rep metrics: volumeMm3=${verifyReport.totalVolumeMm3 ?? 0}, cadBBoxMm=${JSON.stringify(cadBBox)}, ` +
    `dfmAllClear=${Boolean(verifyReport.dfmAllClear)}, placedSomHandles=${JSON.stringify(verifyReport.placedSomHandles ?? [])}, ` +
    `requireHiddenLines=${Boolean(cleanSpec.require_hidden_lines)}, focusHandles=${JSON.stringify(cleanSpec.focus_handles ?? [])}.\n` +
    `- Resulting B-Rep topology summary: ${JSON.stringify(wingSummary)}\n\n` +
    'Evaluate the binary checklist:\n' +
    '1) VQA_01_ORTHO_QUAD_PNG: Are all 4 orthographic views cleanly rendered and matching the requested geometry?\n' +
    '2) VQA_02_TKHLR_SILHOUETTE: Are visible silhouettes complete and dashed TKHLR hidden lines present whenever internal bores/cavities are required?\n' +
    '3) VQA_03_MANIFOLD_SOLID_INTENT: Does the 3D solid/frame topology and bounding box match the engineering prompt?\n' +
    'Reply strictly with JSON:\n' +
    '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}, {"id": "VQA_02", "answer": "Yes"}, {"id": "VQA_03", "answer": "Yes"}], "feedback": ""}'
  );
}
