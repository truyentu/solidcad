// apps/web-lite/src/copilot/BrowserCopilotOrchestrator.ts
// Zero-Backend 2-Phase Closed-Loop Self-Repair Orchestrator (Phase 1 C++ VerifierLoop + Phase 2 VQA + Best-of-N) (<= 450 lines).

import type { IKernelTransport } from '../protocol/IKernelTransport';
import type { CadContextSnapshotJson, CadTransactionJson, StageOrCommitResult, VerifyDiagnosticItem, VerifyReportJson } from '../protocol/KernelTypes';
import { ProviderNetworkError } from './ByokHttpTransport';
import type { ClosedLoopRunResult, CopilotRoundEvent, CopilotTaskSpec, ICadAiProvider, RepairFeedbackPayload, ToolCallRequest, VisualQaResult } from './CopilotTypes';
import { evaluateSensorVqaInMemory } from './MockDeterministicProvider';
import { probeScanHeightGrid, sanitizeTaskSpecForLlm } from './PromptBuilder';
import { TubeScriptCompileError } from './TubeScriptLexer';
import { compileTubeScriptWithWarnings } from './TubeScriptWorkspaceDsl';
import type { SurfaceSoftWarning } from './TubeScriptSurfaceDsl';

export interface OrchestratorRunOptions {
  readonly nCandidates?: number;
  readonly maxRepairRounds?: number;
  readonly enableVisualQa?: boolean;
  readonly enableVlmVisionQa?: boolean;
  readonly orthoImageSizePx?: number;
  readonly maxContextChars?: number;
  readonly stageGhost?: boolean;
  readonly signal: AbortSignal;
  readonly onEvent?: (ev: CopilotRoundEvent) => void;
}

export interface OrchestratorRunOutput extends ClosedLoopRunResult {
  readonly stagedTcmsBuffer?: ArrayBuffer;
}

function isAbortErr(err: unknown, signal: AbortSignal): boolean {
  return signal.aborted || (err instanceof DOMException && err.name === 'AbortError');
}

const MAX_SELF_MEASURE_ROUNDS = 2;
export const READONLY_SELF_MEASURE_TOOLS: ReadonlySet<string> = new Set<string>([
  'cad.measure',
  'cad.cut_list_bom',
  'cad.sheet_dfm',
  'cad.sheet_bend_table',
  'cad.surface_keepout_check',
  'cad.surface_deviation_map',
  'cad.surface_thicken_check',
  'cad.surface_lod_info',
  'cad.surface_dimension_check',
  'cad.surface_curve3d_info',
  'cad.surface_power_shell_check',
  'scan.query_analytic',
]);

// W4-S0/W4-S4 Web-Lite read-only extension (kept separate from READONLY_SELF_MEASURE_TOOLS so W3-T7 12-tool Python Sidecar lockstep stays 100% intact)
export const WEBLITE_EXTRA_SELF_MEASURE_TOOLS: ReadonlySet<string> = new Set<string>([
  'cad.surface_get_cage',
]);

export function isReadonlySelfMeasureTool(toolName: string): boolean {
  return READONLY_SELF_MEASURE_TOOLS.has(toolName) || WEBLITE_EXTRA_SELF_MEASURE_TOOLS.has(toolName);
}

/**
 * Avoids O(N^2) OCCT HLRBRep_Algo stalls on single-threaded WASM when the scene or candidate
 * contains curved NURBS / Sub-D surfaces or >= 60 B-Rep faces, while preserving fast 2x2 Ortho SoM PNG.
 * Never skips TKHLR when taskSpec.require_hidden_lines is explicitly requested.
 */
export function shouldSkipHeavyHlrForScene(
  snapshot: CadContextSnapshotJson | null | undefined,
  tx: CadTransactionJson | null | undefined,
  taskSpec: CopilotTaskSpec
): boolean {
  if (taskSpec.require_hidden_lines) return false;
  if (tx?.ops?.some((op) => {
    const dom = String((op as Record<string, unknown>).domainTypeId ?? '');
    const ft = String((op as Record<string, unknown>).featureType ?? '');
    return dom.startsWith('surface.') || ft.startsWith('Surface') || ft.startsWith('SubD');
  })) {
    return true;
  }
  const dag = snapshot?.parametricDag;
  if (dag?.activeBodies?.some((b) => b.isSurfaceShell)) return true;
  if (dag?.nodes?.some((n) => n.type.startsWith('Surface') || (n.quadCount ?? 0) > 0)) return true;
  const wing = snapshot?.brepWingedGraph ?? {};
  let totalFaces = 0;
  for (const ent of Object.values(wing)) {
    totalFaces += ent.faceCount ?? 0;
    if (totalFaces >= 60) return true;
  }
  return false;
}

function compileProposalPayload(
  kind: 'tubescript' | 'transaction',
  payload: string | CadTransactionJson,
  intent: string
): { tx: CadTransactionJson; code: string; warnings: readonly SurfaceSoftWarning[] } {
  if (kind === 'transaction') {
    if (!payload || typeof payload !== 'object' || !Array.isArray(payload.ops)) throw new TubeScriptCompileError('Invalid transaction payload.');
    return { tx: payload, code: '', warnings: [] };
  }
  const code = String(payload);
  const res = compileTubeScriptWithWarnings(code, intent);
  return { tx: res.transaction, code, warnings: res.warnings };
}

function makeFallbackVerifyReport(errMsg: string): VerifyReportJson {
  return {
    pha1Passed: false, geometryValid: false, dfmAllClear: false, rewardTotal: -10.0,
    diagnostics: [{ severity: 'ERROR', code: 'ERR_VERIFY_RPC', sourceId: 'VerifierLoop', message: errMsg }],
  };
}

export async function runBrowserClosedLoop(
  transport: IKernelTransport,
  provider: ICadAiProvider,
  taskSpec: CopilotTaskSpec,
  options: OrchestratorRunOptions
): Promise<OrchestratorRunOutput> {
  const t0 = performance.now();
  const maxRounds = Math.max(1, Math.min(3, Math.trunc(options.maxRepairRounds ?? 3)));
  const nCandidates = Math.max(1, Math.min(4, Math.trunc(options.nCandidates ?? 1)));
  const enableVisualQa = options.enableVisualQa ?? true;
  const enableVlmVisionQa = options.enableVlmVisionQa ?? false;
  const orthoImageSizePx = options.orthoImageSizePx ?? 1024;
  const maxContextChars = options.maxContextChars ?? 24000;
  const stageGhost = options.stageGhost ?? true;
  const { signal, onEvent: emit } = options;

  const history: { round: number; compiledCount: number; bestRewardTotal: number; pha1Passed: boolean; vqaPassed?: boolean; errors?: string[] }[] = [];
  let totalTokens = 0;
  let iterationsUsed = 0;
  let bestTx: CadTransactionJson | null = null;
  let bestCode = '';
  let bestWarnings: readonly SurfaceSoftWarning[] = [];
  let bestVerify: VerifyReportJson | undefined;
  let latestMeasureObservations: readonly Record<string, unknown>[] = [];
  let vqaResult: VisualQaResult = { passed: false, questions: [], feedback: '', tokensUsed: 0 };

  const makeCancelled = (): OrchestratorRunOutput => {
    emit?.({ round: iterationsUsed, maxRounds, phase: 'cancelled', message: 'Cancelled by user.' });
    return {
      passed: false, cancelled: true, iterationsUsed, bestRewardTotal: bestVerify?.rewardTotal ?? -10.0,
      bestTubeScript: bestCode, verifyReport: bestVerify, vqaResult,
      measureObservations: latestMeasureObservations.length > 0 ? latestMeasureObservations : undefined,
      tokensUsed: totalTokens,
      latencyMs: Math.round((performance.now() - t0) * 100) / 100, history,
    };
  };

  try {
    if (signal.aborted) return makeCancelled();
    emit?.({ round: 0, maxRounds, phase: 'snapshot', message: 'Capturing workspace B-Rep snapshot & scan context...' });
    const snapParams: Record<string, unknown> = { detailLevel: taskSpec.detail_level ?? 'Standard' };
    if (taskSpec.roi_box_mm) snapParams.roiBoxMm = taskSpec.roi_box_mm;
    if (taskSpec.focus_handles?.length) snapParams.focusHandles = taskSpec.focus_handles;
    if (taskSpec.active_user_selection?.length) snapParams.activeUserSelection = taskSpec.active_user_selection;

    const snapResp = await transport.call<CadContextSnapshotJson>('workspace.capture_snapshot', snapParams);
    if (signal.aborted) return makeCancelled();
    if (snapResp.error || !snapResp.result) throw new Error(snapResp.error?.message ?? 'Failed to capture workspace snapshot.');

    let enrichedSnapshot: CadContextSnapshotJson = snapResp.result;
    if (enrichedSnapshot.globalAndScan?.scanLoaded) {
      const gridHits = await probeScanHeightGrid((m, p) => transport.call(m, p), enrichedSnapshot, taskSpec.roi_box_mm);
      if (signal.aborted) return makeCancelled();
      if (gridHits.length > 0) {
        enrichedSnapshot = { ...enrichedSnapshot, analyticObservations: { ...(enrichedSnapshot.analyticObservations ?? {}), autoScanElevationGrid: gridHits } };
      }
    }

    const baseVerifyOpts: Record<string, unknown> = { ...(taskSpec.verify_options ?? {}) };
    if (taskSpec.roi_box_mm) baseVerifyOpts.roiBoxMm = taskSpec.roi_box_mm;
    if (taskSpec.focus_handles?.length) baseVerifyOpts.focusHandles = taskSpec.focus_handles;

    const intent = (taskSpec.title || taskSpec.prompt || 'AI Co-Pilot Design').trim().slice(0, 96);
    const providerSpec: CopilotTaskSpec =
      provider.kind === 'mock-deterministic'
        ? taskSpec
        : (sanitizeTaskSpecForLlm(taskSpec as unknown as Record<string, unknown>) as unknown as CopilotTaskSpec);

    let repairFeedback: RepairFeedbackPayload | null = null;
    let measureRoundsUsed = 0;

    for (let round = 1; round <= maxRounds; round++) {
      if (signal.aborted) return makeCancelled();
      iterationsUsed = round;
      emit?.({ round, maxRounds, phase: 'generating', message: `Round ${round}/${maxRounds}: Requesting ${nCandidates > 1 ? `Best-of-${nCandidates} ` : ''}TubeScript from ${provider.kind}...` });

      let proposals = await provider.generateCandidates(providerSpec, enrichedSnapshot, nCandidates, repairFeedback, signal, maxContextChars);
      if (signal.aborted) return makeCancelled();

      while (proposals.some((p) => p.kind === 'tool_call') && measureRoundsUsed < MAX_SELF_MEASURE_ROUNDS) {
        measureRoundsUsed += 1;
        const obsList: Record<string, unknown>[] = [...(enrichedSnapshot.measureObservations ?? [])];
        const calls: ToolCallRequest[] = [];
        for (const p of proposals) {
          totalTokens += p.promptTokens + p.completionTokens;
          if (p.kind === 'tool_call' && Array.isArray(p.payload)) calls.push(...(p.payload as readonly ToolCallRequest[]));
        }
        const boundedCalls = calls.slice(0, 8);
        emit?.({
          round,
          maxRounds,
          phase: 'snapshot',
          message: `Round ${round}/${maxRounds}: Self-Measure (${boundedCalls.map((c) => c.tool).join(', ')})...`,
        });
        for (const call of boundedCalls) {
          if (signal.aborted) return makeCancelled();
          const tname = String(call.tool || '').trim();
          const tparams = (call.params && typeof call.params === 'object') ? call.params : {};
          if (!isReadonlySelfMeasureTool(tname)) {
            obsList.push({ tool: tname, error: `ERR_TOOL_NOT_ALLOWED_IN_MEASURE_PHASE: '${tname}' is not in read-only whitelist.` });
            continue;
          }
          const resp = await transport.call(tname, tparams);
          if (resp.error) obsList.push({ tool: tname, params: tparams, error: resp.error.message });
          else obsList.push({ tool: tname, params: tparams, result: resp.result });
        }
        latestMeasureObservations = obsList;
        enrichedSnapshot = {
          ...enrichedSnapshot,
          measureObservations: obsList,
          forceTubeScriptOutput: measureRoundsUsed >= MAX_SELF_MEASURE_ROUNDS,
        };
        proposals = await provider.generateCandidates(providerSpec, enrichedSnapshot, nCandidates, repairFeedback, signal, maxContextChars);
        if (signal.aborted) return makeCancelled();
      }

      emit?.({ round, maxRounds, phase: 'compiling', message: `Round ${round}/${maxRounds}: Compiling whitelist AST (0 eval)...` });
      const compiledPairs: { tx: CadTransactionJson; code: string; warnings: readonly SurfaceSoftWarning[] }[] = [];
      const compileErrors: string[] = [];
      let firstFailedRaw = '';
      for (const prop of proposals) {
        totalTokens += prop.promptTokens + prop.completionTokens;
        if (prop.kind === 'tool_call') {
          compileErrors.push('ERR_MEASURE_BUDGET_EXHAUSTED: Max 2 self-measure rounds exceeded; emit TubeScript.');
          continue;
        }
        try {
          const compiled = compileProposalPayload(prop.kind, prop.payload as string | CadTransactionJson, intent);
          for (const sw of compiled.warnings) {
            emit?.({ round, maxRounds, phase: 'compiling', message: `[${sw.code}] ${sw.message}` });
          }
          compiledPairs.push(compiled);
        } catch (err) {
          if (!firstFailedRaw && prop.kind === 'tubescript') firstFailedRaw = String(prop.payload);
          compileErrors.push(err instanceof Error ? err.message : String(err));
        }
      }

      if (compiledPairs.length === 0) {
        const compDiags: VerifyDiagnosticItem[] = [{
          severity: 'ERROR',
          code: compileErrors.some((e) => e.includes('SECURITY') || e.includes('LIMIT')) ? 'ERR_TUBESCRIPT_SECURITY' : 'ERR_TUBESCRIPT_COMPILE',
          sourceId: 'TubeScriptCompiler',
          message: compileErrors.join('; '),
        }];
        repairFeedback = { pha1Passed: false, failedTubeScript: firstFailedRaw, diagnostics: compDiags };
        history.push({ round, compiledCount: 0, bestRewardTotal: -10.0, pha1Passed: false, errors: compileErrors });
        emit?.({ round, maxRounds, phase: 'repairing', message: `Round ${round}/${maxRounds}: Compile failed — self-repairing...`, rewardTotal: -10.0, pha1Passed: false, diagnostics: compDiags });
        continue;
      }

      const singlePassVisual = enableVisualQa && compiledPairs.length === 1;
      const skipHlrRound = singlePassVisual && compiledPairs.some((p) => shouldSkipHeavyHlrForScene(enrichedSnapshot, p.tx, taskSpec));
      emit?.({
        round, maxRounds, phase: 'verifying',
        message: skipHlrRound
          ? `Round ${round}/${maxRounds}: Running C++ VerifierLoop (fast Ortho SoM · TKHLR skipped for NURBS/Sub-D)...`
          : `Round ${round}/${maxRounds}: Running C++ VerifierLoop (BRepCheck + 5 DFM Oracles)...`,
      });
      const roundVerifyOpts: Record<string, unknown> = {
        ...baseVerifyOpts, includeOrthoPngBase64: singlePassVisual, includeHlrSvg: singlePassVisual && !skipHlrRound,
        orthoImageSizePx, visualSensorsOnlyOnPha1Pass: true,
      };

      const evaluated: { tx: CadTransactionJson; code: string; warnings: readonly SurfaceSoftWarning[]; rep: VerifyReportJson }[] = [];
      for (const pair of compiledPairs) {
        if (signal.aborted) return makeCancelled();
        const vResp = await transport.call<VerifyReportJson>('sandbox.verify_candidate', {
          transaction: pair.tx as unknown as Record<string, unknown>, verifyOptions: roundVerifyOpts,
        });
        evaluated.push({ ...pair, rep: vResp.result ?? makeFallbackVerifyReport(vResp.error?.message ?? 'verify_candidate failed.') });
      }
      if (signal.aborted) return makeCancelled();

      evaluated.sort((a, b) => ((b.rep.pha1Passed ? 1 : 0) - (a.rep.pha1Passed ? 1 : 0)) || ((b.rep.rewardTotal ?? -10) - (a.rep.rewardTotal ?? -10)));
      const winner = evaluated[0]!;
      bestTx = winner.tx; bestCode = winner.code; bestWarnings = winner.warnings; bestVerify = winner.rep;

      if (!winner.rep.pha1Passed) {
        history.push({ round, compiledCount: compiledPairs.length, bestRewardTotal: winner.rep.rewardTotal ?? -10.0, pha1Passed: false });
        repairFeedback = {
          pha1Passed: false, failedTubeScript: winner.code, diagnostics: winner.rep.diagnostics ?? [],
          rewardTotal: winner.rep.rewardTotal, geometryValid: winner.rep.geometryValid, dfmAllClear: winner.rep.dfmAllClear,
          dfmSummary: winner.rep.dfmSummary as unknown as Record<string, unknown> | undefined,
          danglingTopoRefCount: winner.rep.danglingTopoRefCount, solveSpaceConflictCount: winner.rep.solveSpaceConflictCount,
        };
        emit?.({
          round, maxRounds, phase: 'repairing',
          message: `Round ${round}/${maxRounds}: C++ VerifierLoop R=${winner.rep.rewardTotal.toFixed(1)} [${winner.rep.diagnostics?.[0]?.code ?? 'DFM'}] — self-repairing...`,
          rewardTotal: winner.rep.rewardTotal, pha1Passed: false, diagnostics: winner.rep.diagnostics,
        });
        continue;
      }

      let visRep = winner.rep;
      if (enableVisualQa) {
        const winnerSkipHlr = shouldSkipHeavyHlrForScene(enrichedSnapshot, winner.tx, taskSpec);
        if (!visRep.orthoPngBase64 || (!winnerSkipHlr && !visRep.hlrSvgContent)) {
          const visResp = await transport.call<VerifyReportJson>('sandbox.verify_candidate', {
            transaction: winner.tx as unknown as Record<string, unknown>,
            verifyOptions: { ...baseVerifyOpts, includeOrthoPngBase64: true, includeHlrSvg: !winnerSkipHlr, orthoImageSizePx, visualSensorsOnlyOnPha1Pass: true },
          });
          if (signal.aborted) return makeCancelled();
          if (visResp.result) { visRep = visResp.result; bestVerify = visRep; }
        }
        emit?.({
          round, maxRounds, phase: 'vqa',
          message: winnerSkipHlr
            ? `Round ${round}/${maxRounds}: Running CADCodeVerify VQA (2×2 Ortho PNG · TKHLR skipped for NURBS/Sub-D)...`
            : `Round ${round}/${maxRounds}: Running CADCodeVerify VQA (2×2 Ortho PNG + TKHLR SVG)...`,
          rewardTotal: visRep.rewardTotal, pha1Passed: true,
        });

        const sensorVqa = evaluateSensorVqaInMemory(taskSpec, visRep, { skipHlrCheck: winnerSkipHlr });
        vqaResult = sensorVqa;
        if (sensorVqa.passed && enableVlmVisionQa && provider.supportsVision) {
          const vlmVqa = await provider.visualQaVerify(providerSpec, enrichedSnapshot, visRep, signal);
          if (signal.aborted) return makeCancelled();
          totalTokens += vlmVqa.tokensUsed;
          vqaResult = vlmVqa;
        }
        if (!vqaResult.passed) {
          history.push({ round, compiledCount: compiledPairs.length, bestRewardTotal: visRep.rewardTotal, pha1Passed: true, vqaPassed: false });
          repairFeedback = {
            pha1Passed: true, failedTubeScript: winner.code,
            diagnostics: [{ severity: 'ERROR', code: 'ERR_VISUAL_QA_MISMATCH', sourceId: 'VisualQA', message: vqaResult.feedback }],
            rewardTotal: visRep.rewardTotal,
          };
          emit?.({ round, maxRounds, phase: 'repairing', message: `Round ${round}/${maxRounds}: Visual QA mismatch — self-repairing...`, rewardTotal: visRep.rewardTotal, pha1Passed: true, vqaPassed: false });
          continue;
        }
      } else {
        vqaResult = { passed: true, questions: [], feedback: '', tokensUsed: 0 };
      }

      history.push({ round, compiledCount: compiledPairs.length, bestRewardTotal: visRep.rewardTotal, pha1Passed: true, vqaPassed: vqaResult.passed });
      break;
    }

    const finalPassed = Boolean(bestVerify?.pha1Passed && vqaResult.passed && bestTx);
    let resolvedTx: CadTransactionJson | undefined = bestTx ?? undefined;
    let stagedTcmsBuffer: ArrayBuffer | undefined;

    if (finalPassed && bestTx && stageGhost) {
      if (signal.aborted) return makeCancelled();
      emit?.({ round: iterationsUsed, maxRounds, phase: 'staging', message: 'Staging 3D Ghost Preview (TCMS GPRE)...', rewardTotal: bestVerify?.rewardTotal, pha1Passed: true, vqaPassed: true });
      const stageResp = await transport.call<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'GhostPreview', returnSceneTcms: true, includeStlLod: false,
        transaction: bestTx as unknown as Record<string, unknown>, verifyOptions: baseVerifyOpts,
      });
      if (signal.aborted) {
        if (stageResp.result?.staged) {
          await transport.call('workspace.tessellate_scene', { includeGhostPreview: false, clearStagedGhost: true });
        }
        return makeCancelled();
      }
      if (stageResp.error || !stageResp.result?.staged) throw new Error(stageResp.error?.message ?? 'Failed to stage GhostPreview.');
      resolvedTx = stageResp.result.resolvedTransaction ?? bestTx;
      stagedTcmsBuffer = stageResp.binaryAttachment?.buffer;
    }

    emit?.({
      round: iterationsUsed, maxRounds, phase: finalPassed ? 'done' : 'error',
      message: finalPassed ? `Verified in ${iterationsUsed} round(s) · R=${(bestVerify?.rewardTotal ?? 0).toFixed(1)} ✓` : `Exhausted ${iterationsUsed} round(s) without passing VerifierLoop.`,
      rewardTotal: bestVerify?.rewardTotal, pha1Passed: bestVerify?.pha1Passed, vqaPassed: vqaResult.passed, diagnostics: bestVerify?.diagnostics,
    });

    return {
      passed: finalPassed, cancelled: false, iterationsUsed, bestRewardTotal: bestVerify?.rewardTotal ?? -10.0,
      bestTubeScript: bestCode, resolvedTransaction: resolvedTx, verifyReport: bestVerify, vqaResult,
      softWarnings: bestWarnings.length > 0 ? bestWarnings : undefined,
      measureObservations: latestMeasureObservations.length > 0 ? latestMeasureObservations : undefined,
      orthoPngBase64: bestVerify?.orthoPngBase64, hlrSvgContent: bestVerify?.hlrSvgContent, stagedTcmsBuffer,
      tokensUsed: totalTokens, latencyMs: Math.round((performance.now() - t0) * 100) / 100, history,
    };
  } catch (err) {
    if (isAbortErr(err, signal)) return makeCancelled();
    const msg = err instanceof Error ? err.message : String(err);
    emit?.({ round: iterationsUsed, maxRounds, phase: 'error', message: msg });
    return {
      passed: false, cancelled: false, iterationsUsed, bestRewardTotal: bestVerify?.rewardTotal ?? -10.0,
      bestTubeScript: bestCode, verifyReport: bestVerify, vqaResult,
      measureObservations: latestMeasureObservations.length > 0 ? latestMeasureObservations : undefined,
      errorMessage: msg,
      corsHelpCommand: err instanceof ProviderNetworkError ? err.corsHelpCommand : undefined,
      tokensUsed: totalTokens, latencyMs: Math.round((performance.now() - t0) * 100) / 100, history,
    };
  }
}
