// apps/web-lite/src/copilot/CopilotController.ts
// L0..L3 Copilot Lifecycle Controller: Silent Assist, Contextual L2 Ghost, Ctrl+K Agent, Atomic Tune-in-Card & Race Guards (<= 450 lines).

import type {
  CadContextSnapshotJson,
  CadTransactionJson,
  SketchGetStateResult,
  StageOrCommitResult,
} from '../protocol/KernelTypes';
import { Signal } from '../state/Signals';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { openEditFeatureCard } from '../tools/SolidFeatureTools';
import { runBrowserClosedLoop } from './BrowserCopilotOrchestrator';
import { PROVIDER_DEFAULTS, validateProviderBaseUrl } from './ByokHttpTransport';
import { ByokKeyVault, redactApiKey } from './ByokKeyVault';
import { createBrowserProvider } from './ByokProviders';
import { buildCopilotTaskSpecFromContext, extractCopilotContextSource } from './CopilotContextBuilder';
import type {
  ActiveCopilotGhostState,
  ByokProviderConfig,
  ClosedLoopRunResult,
  CopilotLevel,
  CopilotRoundEvent,
  CopilotTaskSpec,
  ProviderKind,
  PublicCopilotConfigSummary,
  SilentAssistNotice,
} from './CopilotTypes';

const PREFS_SESSION_KEY = 'tubecad.copilot.prefs.v1';

function buildContextualL2Proposal(snap: CadContextSnapshotJson): { intent: string; tx: CadTransactionJson } | null {
  const nodes = snap.parametricDag.nodes;
  const openSketch = nodes.find((n) => n.type === 'sketch' && n.consumed === false && (n.closedProfiles ?? 0) > 0 && !n.hasConflicts);
  if (openSketch) {
    const intent = `L2 Auto-Complete: Extrude ${openSketch.name ?? `Sketch${openSketch.id}`} (10 mm)`;
    return {
      intent,
      tx: {
        schemaVersion: 1, actor: 'AiCoPilot', intentSummary: intent,
        ops: [{
          op: 'CreateFeatureOp', featureId: -101, typeId: 'solid.extrude', name: 'AutoExtrude',
          params: {
            sketchId: { kind: 'ObjectIdRef', val: openSketch.id },
            directionMode: { kind: 'EnumChoice', val: 'Normal', idx: 0 },
            depthMm: { kind: 'LengthMm', val: 10.0, expr: '10 mm' },
            depth2Mm: { kind: 'LengthMm', val: 0.0 }, fromOffsetMm: { kind: 'LengthMm', val: 0.0 },
            weldOffsetGapMm: { kind: 'LengthMm', val: 0.0 }, mergeResult: { kind: 'Boolean', val: false },
            flipDirection: { kind: 'Boolean', val: false },
          },
        }],
      },
    };
  }
  const tubes = nodes.filter((n) => n.type.startsWith('tube.'));
  if (tubes.length >= 2 && tubes.some((t) => !t.hasNotch)) {
    const intent = 'L2 Auto-Complete: Auto-Notch All (Laser InnerDiameter)';
    return {
      intent,
      tx: {
        schemaVersion: 1, actor: 'AiCoPilot', intentSummary: intent,
        ops: [{
          op: 'WorkspaceDomainOp', domainTypeId: 'tube.auto_notch_all', name: 'AutoNotchAll',
          params: { wallMode: { kind: 'String', val: 'InnerDiameter' }, weldGapMm: { kind: 'LengthMm', val: 0.5 } },
        }],
      },
    };
  }
  return null;
}

export class CopilotController {
  readonly vault = new ByokKeyVault();
  readonly config = new Signal<ByokProviderConfig>({
    providerKind: 'mock-deterministic',
    modelId: PROVIDER_DEFAULTS['mock-deterministic'].defaultModel,
    baseUrl: PROVIDER_DEFAULTS['mock-deterministic'].defaultBaseUrl,
    apiKey: '',
    enableVisualQa: true,
    enableVlmVisionQa: false,
    bestOfN: 1,
    maxRepairRounds: 3,
    maxContextChars: 24000,
  });
  readonly roundEvents = new Signal<readonly CopilotRoundEvent[]>([]);
  readonly lastRunResult = new Signal<ClosedLoopRunResult | null>(null);
  readonly silentAssistNotice = new Signal<SilentAssistNotice | null>(null);
  readonly vaultRevision = new Signal<number>(0);
  readonly autoUnlockReady: Promise<boolean>;

  private activeAbort: AbortController | null = null;
  private queryGeneration = 0;
  private ghostActionPending = false;

  constructor(private readonly store: WorkspaceStore) {
    this.loadSessionPrefs();
    this.autoUnlockReady = this.vault.tryAutoUnlockDeviceBound().then((ok) => {
      this.vaultRevision.value += 1;
      return ok;
    });
    this.store.snapshot.subscribe(() => this.evaluateSilentAssist());
    this.store.lastVerifyReport.subscribe(() => this.evaluateSilentAssist());
  }

  private loadSessionPrefs(): void {
    try {
      const raw = typeof window !== 'undefined' ? window.sessionStorage.getItem(PREFS_SESSION_KEY) : null;
      if (!raw) return;
      const p = JSON.parse(raw) as Partial<ByokProviderConfig>;
      const kind = p.providerKind && p.providerKind in PROVIDER_DEFAULTS ? p.providerKind : 'mock-deterministic';
      this.config.value = {
        ...this.config.value,
        providerKind: kind,
        modelId: typeof p.modelId === 'string' && p.modelId.trim() ? p.modelId : PROVIDER_DEFAULTS[kind].defaultModel,
        baseUrl: typeof p.baseUrl === 'string' ? p.baseUrl : PROVIDER_DEFAULTS[kind].defaultBaseUrl,
        enableVisualQa: typeof p.enableVisualQa === 'boolean' ? p.enableVisualQa : true,
        enableVlmVisionQa: typeof p.enableVlmVisionQa === 'boolean' ? p.enableVlmVisionQa : PROVIDER_DEFAULTS[kind].defaultVision,
        bestOfN: p.bestOfN === 2 ? 2 : 1,
        maxRepairRounds: p.maxRepairRounds === 1 || p.maxRepairRounds === 2 ? p.maxRepairRounds : 3,
      };
    } catch {
      // Ignore corrupt sessionStorage prefs
    }
  }

  private saveSessionPrefs(): void {
    if (typeof window === 'undefined') return;
    const c = this.config.value;
    const urlCheck = validateProviderBaseUrl(c.providerKind, c.baseUrl);
    const safeBaseUrl = urlCheck.ok ? urlCheck.normalizedUrl : PROVIDER_DEFAULTS[c.providerKind].defaultBaseUrl;
    window.sessionStorage.setItem(
      PREFS_SESSION_KEY,
      JSON.stringify({
        providerKind: c.providerKind, modelId: c.modelId, baseUrl: safeBaseUrl,
        enableVisualQa: c.enableVisualQa, enableVlmVisionQa: c.enableVlmVisionQa,
        bestOfN: c.bestOfN, maxRepairRounds: c.maxRepairRounds,
      })
    );
  }

  updateConfig(patch: Partial<Omit<ByokProviderConfig, 'apiKey'>>): void {
    const cur = this.config.value;
    let nextKind = patch.providerKind ?? cur.providerKind;
    if (!(nextKind in PROVIDER_DEFAULTS)) nextKind = 'mock-deterministic';
    const switching = patch.providerKind !== undefined && patch.providerKind !== cur.providerKind;
    const defs = PROVIDER_DEFAULTS[nextKind];
    this.config.value = {
      ...cur, ...patch, providerKind: nextKind,
      modelId: patch.modelId ?? (switching ? defs.defaultModel : cur.modelId),
      baseUrl: patch.baseUrl ?? (switching ? defs.defaultBaseUrl : cur.baseUrl),
      enableVlmVisionQa: patch.enableVlmVisionQa ?? (switching ? defs.defaultVision : cur.enableVlmVisionQa),
      apiKey: '',
    };
    this.saveSessionPrefs();
  }

  setApiKeyForCurrentProvider(rawKey: string): void {
    this.vault.setApiKey(this.config.value.providerKind, rawKey);
    this.vaultRevision.value += 1;
  }

  notifyVaultChanged(): void {
    this.vaultRevision.value += 1;
  }

  getPublicSummary(): PublicCopilotConfigSummary {
    const c = this.config.value;
    return {
      level: this.store.copilotLevel.value, providerKind: c.providerKind, modelId: c.modelId, baseUrl: c.baseUrl,
      hasApiKey: this.vault.hasApiKey(c.providerKind), storageMode: this.vault.storageMode,
      vaultLocked: this.vault.isVaultLocked, webCryptoAvailable: this.vault.webCryptoAvailable,
      enableVisualQa: c.enableVisualQa, enableVlmVisionQa: c.enableVlmVisionQa, bestOfN: c.bestOfN,
    };
  }

  setLevel(level: CopilotLevel): void {
    this.store.copilotLevel.value = level;
    if (level === 'L0_Offline') {
      this.cancelActiveRun();
      this.silentAssistNotice.value = null;
      if (this.store.activeCopilotGhost.value) void this.rejectGhost();
      return;
    }
    if (level === 'L1_SilentAssist') {
      this.cancelActiveRun();
      if (this.store.activeCopilotGhost.value) void this.rejectGhost();
    }
    this.evaluateSilentAssist();
    if (level === 'L2_AutoComplete' && !this.store.activeCopilotGhost.value && !this.store.activeCard.value) {
      void this.proposeContextualAutoComplete();
    }
  }

  evaluateSilentAssist(): void {
    if (this.store.copilotLevel.value === 'L0_Offline') { this.silentAssistNotice.value = null; return; }
    const diags = this.store.combinedDiagnostics;
    const skConflict =
      diags.find((d) => d.code === 'ERR_SOLVESPACE_CONFLICT' && (d.conflictingConstraintIds?.length ?? 0) > 0) ??
      diags.find((d) => d.code === 'ERR_SOLVESPACE_CONFLICT');
    if (skConflict) {
      const m = /Sketch_(\d+)/.exec(skConflict.sourceId);
      const ids = skConflict.conflictingConstraintIds;
      const latestCid = ids && ids.length > 0 ? ids[ids.length - 1] : undefined;
      this.silentAssistNotice.value = {
        kind: 'sketch-conflict', label: '⚡ Fix Sketch Conflict [1-Click]',
        sketchId: m ? Number(m[1]) : undefined, conflictingConstraintId: latestCid,
      };
      return;
    }
    const dfmIssues = diags.filter((d) => d.code.startsWith('DFM_') || d.code === 'ERR_MIN_CLAMP_VIOLATION' || d.severity === 'ERROR');
    this.silentAssistNotice.value = dfmIssues.length > 0
      ? { kind: 'dfm-warning', label: `⚠ DFM Warning (${dfmIssues.length})`, diagnosticCount: dfmIssues.length }
      : null;
  }

  async applySilentSketchConflictFix(): Promise<boolean> {
    const n = this.silentAssistNotice.value;
    if (!n || n.kind !== 'sketch-conflict' || !n.sketchId || !n.conflictingConstraintId) return false;
    const summary = `L1 Silent Assist: Remove Conflicting Constraint #${n.conflictingConstraintId}`;
    const res = await this.store.commitTransaction({
      actor: 'AiCoPilot',
      intentSummary: summary,
      ops: [{
        op: 'PatchSketchOp',
        sketchId: n.sketchId,
        summary,
        subOps: [{
          kind: 1, // SketchSubOpKind::RemoveConstraint
          constraintType: 0,
          targetId: n.conflictingConstraintId,
          entity1Id: -1,
          entity2Id: -1,
          value: 0,
          valueY: 0,
        }],
      }],
    });
    if (res.ok) {
      if (this.store.activeSketch.value?.sketchId === n.sketchId) {
        const skResp = await this.store.router.call<SketchGetStateResult>('sketch.get_state', { sketchId: n.sketchId });
        if (skResp.result) this.store.activeSketch.value = skResp.result;
      }
      this.evaluateSilentAssist();
    }
    return res.ok;
  }

  async proposeContextualAutoComplete(): Promise<boolean> {
    if (this.store.copilotBusy.value || this.store.activeCard.value || !this.store.snapshot.value) return false;
    const proposal = buildContextualL2Proposal(this.store.snapshot.value);
    if (!proposal) return false;
    const myGen = ++this.queryGeneration;
    const resp = await this.store.router.call<StageOrCommitResult>('workspace.stage_or_commit', {
      stageMode: 'GhostPreview', returnSceneTcms: true, includeStlLod: false,
      transaction: proposal.tx as unknown as Record<string, unknown>,
    });
    if (myGen !== this.queryGeneration) {
      if (resp.result?.staged) {
        void this.store.router.call('workspace.tessellate_scene', { includeGhostPreview: false, clearStagedGhost: true });
      }
      return false;
    }
    if (resp.error || !resp.result?.staged) return false;
    if (resp.binaryAttachment) this.store.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
    this.store.activeCopilotGhost.value = {
      intentSummary: proposal.intent, tubeScript: '# Contextual L2 Auto-Complete Ghost',
      resolvedTransaction: resp.result.resolvedTransaction ?? proposal.tx, verifyReport: resp.result.verifyReport,
      vqaResult: { passed: true, questions: [], feedback: '', tokensUsed: 0 }, iterationsUsed: 1,
      providerId: 'mock-deterministic', modelId: 'contextual-l2', isContextualL2: true,
    };
    return true;
  }

  async submitCtrlKPrompt(promptText: string, overrideSpec?: Partial<CopilotTaskSpec>): Promise<ClosedLoopRunResult> {
    const trimmed = promptText.trim();
    if (!trimmed) throw new Error('Please enter a CAD design instruction.');
    if (this.store.copilotLevel.value !== 'L3_Agent') this.store.copilotLevel.value = 'L3_Agent';
    this.cancelActiveRun();
    const myGen = ++this.queryGeneration;
    const abortCtrl = new AbortController();
    this.activeAbort = abortCtrl;
    this.store.copilotBusy.value = true;
    this.roundEvents.value = [];
    this.lastRunResult.value = null;

    await this.autoUnlockReady;
    const cfg = this.config.value;
    const fullCfg: ByokProviderConfig = { ...cfg, apiKey: this.vault.getApiKey(cfg.providerKind) };
    const getActiveKeys = () => [...this.vault.getAllActiveKeyValues(), fullCfg.apiKey];
    const redactText = (s: string) => redactApiKey(s, getActiveKeys());
    try {
      const provider = createBrowserProvider(fullCfg);
      const taskSpec = buildCopilotTaskSpecFromContext(extractCopilotContextSource(this.store), trimmed, overrideSpec);
      const out = await runBrowserClosedLoop(this.store.router, provider, taskSpec, {
        nCandidates: fullCfg.bestOfN, maxRepairRounds: fullCfg.maxRepairRounds,
        enableVisualQa: fullCfg.enableVisualQa, enableVlmVisionQa: fullCfg.enableVlmVisionQa,
        maxContextChars: fullCfg.maxContextChars, stageGhost: true, signal: abortCtrl.signal,
        onEvent: (ev) => {
          if (myGen !== this.queryGeneration) return;
          const safeEv: CopilotRoundEvent = {
            ...ev,
            message: redactText(ev.message),
            ...(ev.diagnostics ? { diagnostics: ev.diagnostics.map((d) => ({ ...d, ...(d.message ? { message: redactText(d.message) } : {}) })) } : {}),
          };
          this.roundEvents.value = [...this.roundEvents.value, safeEv];
        },
      });
      if (myGen !== this.queryGeneration || abortCtrl.signal.aborted) return { ...out, cancelled: true, passed: false };
      const safeVqa = out.vqaResult.feedback ? { ...out.vqaResult, feedback: redactText(out.vqaResult.feedback) } : out.vqaResult;
      const safeOut: ClosedLoopRunResult = {
        ...out,
        vqaResult: safeVqa,
        ...(out.errorMessage ? { errorMessage: redactText(out.errorMessage) } : {}),
        ...(out.corsHelpCommand ? { corsHelpCommand: redactText(out.corsHelpCommand) } : {}),
      };
      this.lastRunResult.value = safeOut;
      if (out.passed && out.resolvedTransaction && out.verifyReport) {
        if (out.stagedTcmsBuffer) this.store.ingestTcmsBuffer(out.stagedTcmsBuffer, false);
        const ghostState: ActiveCopilotGhostState = {
          intentSummary: taskSpec.title || trimmed, tubeScript: out.bestTubeScript,
          resolvedTransaction: out.resolvedTransaction, verifyReport: out.verifyReport, vqaResult: safeVqa,
          softWarnings: out.softWarnings, measureObservations: out.measureObservations,
          orthoPngBase64: out.orthoPngBase64, hlrSvgContent: out.hlrSvgContent,
          iterationsUsed: out.iterationsUsed, providerId: fullCfg.providerKind, modelId: fullCfg.modelId,
        };
        this.store.activeCopilotGhost.value = ghostState;
        const warnSuffix = out.softWarnings?.length ? ` · ⚠ ${out.softWarnings[0]!.code}` : '';
        this.store.statusBanner.value = `✦ AI Ghost ready (${out.iterationsUsed} round${out.iterationsUsed > 1 ? 's' : ''}, R=${out.bestRewardTotal.toFixed(1)}${warnSuffix}) — [Tab] Accept · [Esc] Reject`;
      } else if (safeOut.errorMessage) {
        this.store.statusBanner.value = safeOut.errorMessage;
      }
      return safeOut;
    } catch (err) {
      const safeMsg = redactText(err instanceof Error ? err.message : String(err));
      const failRes: ClosedLoopRunResult = {
        passed: false, cancelled: abortCtrl.signal.aborted, iterationsUsed: 0, bestRewardTotal: -10.0, bestTubeScript: '',
        vqaResult: { passed: false, questions: [], feedback: safeMsg, tokensUsed: 0 }, errorMessage: safeMsg, tokensUsed: 0, latencyMs: 0, history: [],
      };
      if (myGen === this.queryGeneration) {
        this.lastRunResult.value = failRes;
        this.roundEvents.value = [...this.roundEvents.value, { round: 0, maxRounds: cfg.maxRepairRounds, phase: 'error', message: safeMsg }];
      }
      return failRes;
    } finally {
      if (myGen === this.queryGeneration) { this.activeAbort = null; this.store.copilotBusy.value = false; }
    }
  }

  cancelActiveRun(): void {
    const wasRunning = this.activeAbort !== null || this.store.copilotBusy.value;
    this.queryGeneration++;
    if (this.activeAbort) { this.activeAbort.abort(); this.activeAbort = null; }
    this.store.copilotBusy.value = false;
    if (wasRunning) {
      this.roundEvents.value = [
        ...this.roundEvents.value,
        { round: 0, maxRounds: this.config.value.maxRepairRounds, phase: 'cancelled', message: 'Cancelled by user.' },
      ];
    }
  }

  async acceptGhost(): Promise<boolean> {
    const prop = this.store.activeCopilotGhost.value;
    if (!prop || this.ghostActionPending) return false;
    this.ghostActionPending = true;
    try {
      const res = await this.store.commitTransaction(prop.resolvedTransaction, false);
      if (res.ok) this.store.statusBanner.value = `✓ Committed AI Ghost: ${prop.intentSummary} (Ctrl+Z to Undo)`;
      return res.ok;
    } finally {
      this.ghostActionPending = false;
    }
  }

  async tuneGhostInCard(): Promise<boolean> {
    const prop = this.store.activeCopilotGhost.value;
    if (!prop || this.ghostActionPending) return false;
    this.ghostActionPending = true;
    try {
      this.store.activeCopilotGhost.value = null;
      const res = await this.store.commitTransaction(prop.resolvedTransaction, false);
      if (!res.ok) {
        await this.store.clearGhostPreview(false);
        return false;
      }
      const createdIds = res.result?.createdFeatureIds ?? [];
      const targetId = createdIds.length > 0 ? createdIds[createdIds.length - 1] : undefined;
      if (targetId !== undefined) openEditFeatureCard(this.store, targetId);
      return true;
    } finally {
      this.ghostActionPending = false;
    }
  }

  async rejectGhost(): Promise<void> {
    if (this.ghostActionPending) return;
    this.ghostActionPending = true;
    try {
      this.queryGeneration++;
      await this.store.clearGhostPreview(false);
      this.store.statusBanner.value = '✕ AI Ghost rejected — workspace unchanged.';
    } finally {
      this.ghostActionPending = false;
    }
  }

  dismissGhostOnUserAction(): void {
    if (this.store.activeCopilotGhost.value !== null) {
      this.queryGeneration++;
      this.store.activeCopilotGhost.value = null;
      void this.store.clearGhostPreview(false);
    }
  }
}

export function getProviderKindOptions(): readonly { readonly id: ProviderKind; readonly label: string }[] {
  return (Object.keys(PROVIDER_DEFAULTS) as ProviderKind[]).map((id) => ({ id, label: PROVIDER_DEFAULTS[id].label }));
}
