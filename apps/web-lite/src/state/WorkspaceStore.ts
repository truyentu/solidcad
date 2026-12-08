// apps/web-lite/src/state/WorkspaceStore.ts
// Unified Reactive Workspace Store bridging IKernelTransport, TCMS v1, Undo/Redo, Selection & Theme (<= 450 lines).

import type { ActiveCopilotGhostState, CopilotLevel } from '../copilot/CopilotTypes';
import type { KernelTransportRouter, TransportKind } from '../protocol/IKernelTransport';
import type {
  CadContextSnapshotJson,
  CadTransactionJson,
  KernelCatalogsPayload,
  SketchGetStateResult,
  StageOrCommitResult,
  VerifyDiagnosticItem,
  VerifyReportJson,
} from '../protocol/KernelTypes';
import { decodeTcmsPacket, TcmsFlags, type DecodedSlodBlock, type DecodedTcmsPacket } from '../protocol/TcmsDecoder';
import type { OpfsProjectStore } from '../storage/OpfsProjectStore';
import { DomainUiState } from './DomainUiState';
import { InteractionStateMachine, type PickedSceneEntity } from './InteractionStateMachine';
import { batchUpdates, Signal } from './Signals';
import {
  loadWorkspaceProjectWithHeapGuard,
  recoverFromUnexpectedCompanionDisconnect,
} from './WorkspaceRecoveryAndLoad';

export type ThemeName = 'photo-booth' | 'dark-sky';
export type NavPreset = 'SOLIDWORKS' | 'Fusion360';

export interface ActiveCommandCardState {
  readonly mode: 'Create' | 'Edit' | 'DomainOp';
  readonly typeId: string;
  readonly title: string;
  readonly editFeatureId?: number;
  readonly initialParams?: Record<string, unknown>;
}

export class WorkspaceStore {
  readonly fsm = new InteractionStateMachine();
  readonly domainUi = new DomainUiState();
  readonly theme = new Signal<ThemeName>('photo-booth');
  readonly navPreset = new Signal<NavPreset>('SOLIDWORKS');
  readonly transportKind = new Signal<TransportKind>('wasm-worker');

  readonly catalogs = new Signal<KernelCatalogsPayload | null>(null);
  readonly snapshot = new Signal<CadContextSnapshotJson | null>(null);
  readonly latestTcms = new Signal<DecodedTcmsPacket | null>(null);
  readonly retainedSlod = new Signal<DecodedSlodBlock | null>(null);

  readonly stateHash = new Signal<string>('');
  readonly undoDepth = new Signal<number>(0);
  readonly redoDepth = new Signal<number>(0);
  readonly wasmRecycleCount = new Signal<number>(0);
  readonly autosaveStatus = new Signal<'Idle' | 'Saving...' | 'OPFS Saved ✓' | 'Offline Restored ✓'>('Idle');

  readonly stlOpacity = new Signal<number>(0.72);
  readonly lockStl = new Signal<boolean>(false);
  readonly autoClipForeground = new Signal<boolean>(true);
  readonly orthoProjection = new Signal<boolean>(false);
  readonly hiddenHandles = new Signal<ReadonlySet<string>>(new Set());

  readonly hoveredEntity = new Signal<PickedSceneEntity | null>(null);
  readonly selectedEntity = new Signal<PickedSceneEntity | null>(null);
  readonly lastPointerScreen = new Signal<{ readonly x: number; readonly y: number }>({ x: 480, y: 320 });

  readonly activeCard = new Signal<ActiveCommandCardState | null>(null);
  readonly activeSketch = new Signal<SketchGetStateResult | null>(null);
  readonly lastVerifyReport = new Signal<VerifyReportJson | null>(null);
  readonly liveCardError = new Signal<string | null>(null);
  readonly statusBanner = new Signal<string | null>(null);
  readonly stlStreamProgress = new Signal<{ loaded: number; total: number; tris: number } | null>(null);

  // Web-P3 BYOK Spatial AI Co-Pilot reactive state (starts at L0_Offline -> 0 network, 0 idle draw calls)
  readonly copilotLevel = new Signal<CopilotLevel>('L0_Offline');
  readonly activeCopilotGhost = new Signal<ActiveCopilotGhostState | null>(null);
  readonly copilotBusy = new Signal<boolean>(false);

  // Quick-Notch Mini-Bar state after 2nd click
  readonly lastNotchSession = new Signal<{
    readonly branchHandle: string;
    readonly headerHandle: string;
    readonly pickPoint?: readonly [number, number, number];
    notchType: 'Cope' | 'Miter';
    wallMode: 'InnerDiameter' | 'OuterDiameter';
    weldGapMm: number;
    flipKeepSide: boolean;
  } | null>(null);

  private onProjectCommittedHook?: (stateHash: string) => void;
  private autosaveStore: OpfsProjectStore | null = null;
  private recoveringFromDisconnect = false;

  constructor(public readonly router: KernelTransportRouter) {}

  setOnProjectCommittedHook(hook: (stateHash: string) => void): void {
    this.onProjectCommittedHook = hook;
  }

  notifyProjectCommitted(): void {
    this.onProjectCommittedHook?.(this.stateHash.value);
  }

  setAutosaveStore(store: OpfsProjectStore): void {
    this.autosaveStore = store;
  }

  async flushAndBackupToAutosave(): Promise<void> {
    if (!this.autosaveStore) return;
    await this.autosaveStore.flushPending();
    if (!this.router.isConnected) return;
    const saved = await this.router.call<{
      schemaVersion: number;
      stateHash: string;
      projectJson: Record<string, unknown>;
    }>('workspace.serialize', { schemaVersion: 3 });
    if (saved.result) {
      await this.autosaveStore.saveImmediate(saved.result.stateHash, saved.result.projectJson);
      this.autosaveStatus.value = 'OPFS Saved ✓';
    }
  }

  async recoverFromCompanionDisconnect(reason: string): Promise<boolean> {
    if (this.recoveringFromDisconnect) return false;
    this.recoveringFromDisconnect = true;
    try {
      return await recoverFromUnexpectedCompanionDisconnect(this, this.autosaveStore, reason);
    } finally {
      this.recoveringFromDisconnect = false;
    }
  }

  async loadProjectJson(projObj: Record<string, unknown>): Promise<boolean> {
    return loadWorkspaceProjectWithHeapGuard(this, projObj, this.onProjectCommittedHook);
  }

  setTheme(next: ThemeName): void {
    this.theme.value = next;
    if (typeof document !== 'undefined') {
      document.documentElement.setAttribute('data-theme', next);
    }
  }

  toggleTheme(): void {
    this.setTheme(this.theme.value === 'photo-booth' ? 'dark-sky' : 'photo-booth');
  }

  toggleEntityHidden(handle: string): void {
    const next = new Set(this.hiddenHandles.value);
    if (next.has(handle)) next.delete(handle);
    else next.add(handle);
    this.hiddenHandles.value = next;
  }

  ingestTcmsBuffer(buf: ArrayBuffer | undefined, clearSlodIfAbsent = false): DecodedTcmsPacket | null {
    if (!buf || buf.byteLength === 0) return null;
    const pkt = decodeTcmsPacket(buf);
    batchUpdates(() => {
      // Trap #3: SLOD Retention Invariant!
      if ((pkt.flags & TcmsFlags.HasSlod) !== 0 && pkt.slod) {
        this.retainedSlod.value = pkt.slod;
      } else if (clearSlodIfAbsent) {
        this.retainedSlod.value = null;
      }
      this.latestTcms.value = pkt;
    });
    return pkt;
  }

  async initializeSession(): Promise<void> {
    const [catResp, snapResp, tessResp] = await Promise.all([
      this.router.call<KernelCatalogsPayload>('workspace.get_catalogs', {}),
      this.router.call<CadContextSnapshotJson>('workspace.capture_snapshot', { detailLevel: 'Standard' }),
      this.router.call('workspace.tessellate_scene', { includeStlLod: false }),
    ]);

    batchUpdates(() => {
      if (catResp.result) this.catalogs.value = catResp.result;
      if (snapResp.result) {
        this.snapshot.value = snapResp.result;
        this.stateHash.value = snapResp.result.parametricDag.stateHash;
      }
      if (tessResp.binaryAttachment) {
        this.ingestTcmsBuffer(tessResp.binaryAttachment.buffer, false);
      }
    });
  }

  async refreshSnapshotOnly(): Promise<CadContextSnapshotJson | null> {
    const snapResp = await this.router.call<CadContextSnapshotJson>('workspace.capture_snapshot', {
      detailLevel: 'Standard',
    });
    if (snapResp.result) {
      batchUpdates(() => {
        this.snapshot.value = snapResp.result!;
        this.stateHash.value = snapResp.result!.parametricDag.stateHash;
        if (!snapResp.result!.globalAndScan.scanLoaded) {
          this.retainedSlod.value = null;
        }
      });
      return snapResp.result;
    }
    return null;
  }

  async stageGhostTransaction(
    tx: CadTransactionJson,
    includeStlLod = false
  ): Promise<{ ok: boolean; result?: StageOrCommitResult; error?: string }> {
    const resp = await this.router.callConflatedDrag<StageOrCommitResult>(
      'card-ghost-preview',
      'workspace.stage_or_commit',
      {
        stageMode: 'GhostPreview',
        returnSceneTcms: true,
        includeStlLod,
        transaction: tx as unknown as Record<string, unknown>,
      }
    );
    if (resp === null) {
      return { ok: true }; // Conflated intermediate frame
    }
    if (resp.error || !resp.result) {
      const msg = resp.error?.message ?? 'Preview failed.';
      this.liveCardError.value = msg;
      return { ok: false, error: msg };
    }

    const hardGhostErr = resp.result.verifyReport?.diagnostics?.find(
      (d) => d.code === 'ERR_FEATURE_REBUILD_FAILED' || d.code === 'ERR_SOLID_BREP_INVALID'
    );
    if (hardGhostErr) {
      const errMsg = hardGhostErr.message ?? hardGhostErr.code;
      this.liveCardError.value = errMsg;
      return { ok: false, error: errMsg };
    }

    batchUpdates(() => {
      this.liveCardError.value = null;
      this.lastVerifyReport.value = resp.result!.verifyReport;
      if (resp.binaryAttachment) {
        this.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
      }
    });
    return { ok: true, result: resp.result };
  }

  private restoreAutosaveStatusIfIdle(prevAutosave: 'Idle' | 'Saving...' | 'OPFS Saved ✓' | 'Offline Restored ✓'): void {
    if (!this.autosaveStore || this.autosaveStore.hasPendingWork()) return;
    if (prevAutosave === 'Saving...' && this.autosaveStore.lastStorageBackend !== 'none') {
      this.autosaveStatus.value = 'OPFS Saved ✓';
    } else {
      this.autosaveStatus.value = prevAutosave;
    }
  }

  async commitTransaction(
    tx: CadTransactionJson,
    includeStlLod = false
  ): Promise<{ ok: boolean; result?: StageOrCommitResult; error?: string }> {
    const prevAutosave = this.autosaveStatus.value;
    if (this.autosaveStore) {
      this.autosaveStore.beginMutation();
      this.autosaveStatus.value = 'Saving...';
    }
    let mutationEnded = false;
    const finishMutation = () => {
      if (!mutationEnded) {
        mutationEnded = true;
        this.autosaveStore?.endMutation();
      }
    };
    try {
      const resp = await this.router.call<StageOrCommitResult>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        returnSceneTcms: true,
        includeStlLod,
        transaction: tx as unknown as Record<string, unknown>,
      });

      if (resp.error || !resp.result) {
        finishMutation();
        this.restoreAutosaveStatusIfIdle(prevAutosave);
        const msg = resp.error?.message ?? 'Transaction failed.';
        this.liveCardError.value = msg;
        return { ok: false, error: msg };
      }

      const res = resp.result;
      const isSolidFeatureTx = tx.ops.some(
        (op) => op.op === 'CreateFeatureOp' || op.op === 'UpdateFeatureParamsOp'
      );
      const hardCommitErr = isSolidFeatureTx
        ? res.verifyReport?.diagnostics?.find(
            (d) => d.code === 'ERR_FEATURE_REBUILD_FAILED' || d.code === 'ERR_SOLID_BREP_INVALID'
          )
        : undefined;
      if (hardCommitErr) {
        await this.router.call('workspace.undo', { returnSceneTcms: false, includeStlLod: false });
        finishMutation();
        this.restoreAutosaveStatusIfIdle(prevAutosave);
        const errMsg = hardCommitErr.message ?? hardCommitErr.code;
        this.liveCardError.value = errMsg;
        return { ok: false, error: errMsg };
      }

      await this.refreshSnapshotOnly();
      batchUpdates(() => {
        this.activeCopilotGhost.value = null;
        this.liveCardError.value = null;
        this.undoDepth.value = res.undoDepth;
        this.redoDepth.value = res.redoDepth;
        if (res.stateHashAfter) this.stateHash.value = res.stateHashAfter;
        this.lastVerifyReport.value = res.verifyReport;
        if (resp.binaryAttachment) {
          this.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
        }
      });
      finishMutation();
      this.onProjectCommittedHook?.(this.stateHash.value);
      return { ok: true, result: res };
    } catch (err) {
      finishMutation();
      this.restoreAutosaveStatusIfIdle(prevAutosave);
      throw err;
    }
  }

  async clearGhostPreview(wasScanPreview = false): Promise<void> {
    const tess = await this.router.call('workspace.tessellate_scene', {
      includeGhostPreview: false,
      clearStagedGhost: true,
      includeStlLod: wasScanPreview,
    });
    batchUpdates(() => {
      this.activeCopilotGhost.value = null;
      this.liveCardError.value = null;
      this.lastVerifyReport.value = null;
      if (tess.binaryAttachment) {
        this.ingestTcmsBuffer(tess.binaryAttachment.buffer, false);
      }
    });
  }

  async undo(): Promise<boolean> {
    const prevAutosave = this.autosaveStatus.value;
    if (this.autosaveStore) { this.autosaveStore.beginMutation(); this.autosaveStatus.value = 'Saving...'; }
    let ended = false;
    const finish = () => { if (!ended) { ended = true; this.autosaveStore?.endMutation(); } };
    try {
      const resp = await this.router.call<{
        undone: boolean; stateHash: string; undoDepth: number; redoDepth: number;
      }>('workspace.undo', { returnSceneTcms: true, includeStlLod: this.retainedSlod.value !== null });
      if (resp.error || !resp.result?.undone) { finish(); this.restoreAutosaveStatusIfIdle(prevAutosave); return false; }

      await this.refreshSnapshotOnly();
      let refreshedSk: SketchGetStateResult | null | undefined;
      if (this.activeSketch.value) {
        const sk = await this.router.call<SketchGetStateResult>('sketch.get_state', { sketchId: this.activeSketch.value.sketchId });
        refreshedSk = sk.result ?? null;
      }
      batchUpdates(() => {
        this.activeCopilotGhost.value = null;
        if (resp.binaryAttachment) this.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
        if (refreshedSk !== undefined) {
          if (refreshedSk) this.activeSketch.value = refreshedSk;
          else this.fsm.exitSketchMode();
        }
        this.stateHash.value = resp.result!.stateHash;
        this.undoDepth.value = resp.result!.undoDepth;
        this.redoDepth.value = resp.result!.redoDepth;
      });
      finish();
      this.onProjectCommittedHook?.(this.stateHash.value);
      return true;
    } catch (err) {
      finish(); this.restoreAutosaveStatusIfIdle(prevAutosave); throw err;
    }
  }

  async redo(): Promise<boolean> {
    const prevAutosave = this.autosaveStatus.value;
    if (this.autosaveStore) { this.autosaveStore.beginMutation(); this.autosaveStatus.value = 'Saving...'; }
    let ended = false;
    const finish = () => { if (!ended) { ended = true; this.autosaveStore?.endMutation(); } };
    try {
      const resp = await this.router.call<{
        redone: boolean; stateHash: string; undoDepth: number; redoDepth: number;
      }>('workspace.redo', { returnSceneTcms: true, includeStlLod: this.retainedSlod.value !== null });
      if (resp.error || !resp.result?.redone) { finish(); this.restoreAutosaveStatusIfIdle(prevAutosave); return false; }

      await this.refreshSnapshotOnly();
      let refreshedSk: SketchGetStateResult | null | undefined;
      if (this.activeSketch.value) {
        const sk = await this.router.call<SketchGetStateResult>('sketch.get_state', { sketchId: this.activeSketch.value.sketchId });
        refreshedSk = sk.result ?? null;
      }
      batchUpdates(() => {
        this.activeCopilotGhost.value = null;
        if (resp.binaryAttachment) this.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
        if (refreshedSk) this.activeSketch.value = refreshedSk;
        this.stateHash.value = resp.result!.stateHash;
        this.undoDepth.value = resp.result!.undoDepth;
        this.redoDepth.value = resp.result!.redoDepth;
      });
      finish();
      this.onProjectCommittedHook?.(this.stateHash.value);
      return true;
    } catch (err) {
      finish(); this.restoreAutosaveStatusIfIdle(prevAutosave); throw err;
    }
  }

  get combinedDiagnostics(): readonly VerifyDiagnosticItem[] {
    const snapDiags = this.snapshot.value?.structuredDiagnostics ?? [];
    const verDiags = this.lastVerifyReport.value?.diagnostics ?? [];
    if (verDiags.length === 0) return snapDiags;
    const seen = new Set<string>();
    const out: VerifyDiagnosticItem[] = [];
    for (const d of [...snapDiags, ...verDiags]) {
      const k = `${d.code}:${d.sourceId}`;
      if (!seen.has(k)) {
        seen.add(k);
        out.push(d);
      }
    }
    return out;
  }
}
