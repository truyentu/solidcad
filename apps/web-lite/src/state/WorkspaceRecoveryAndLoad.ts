// apps/web-lite/src/state/WorkspaceRecoveryAndLoad.ts
// Companion WS Unexpected-Disconnect Recovery & >256 MiB Wasm Heap Recycle Loader (<= 450 lines).

import {
  WASM_HEAP_RECYCLE_THRESHOLD_BYTES,
  WasmWorkerTransport,
} from '../protocol/WasmWorkerTransport';
import type { OpfsProjectStore } from '../storage/OpfsProjectStore';
import type { WorkspaceStore } from './WorkspaceStore';

export function projectJsonHasScan(projObj: Record<string, unknown>): boolean {
  const wsSum = projObj.workspaceSummary as Record<string, unknown> | undefined;
  const scState = projObj.scanState as Record<string, unknown> | undefined;
  // ProjectSerializerV2.cpp writes `scanRef`; also accept `scanReference` alias defensively.
  const scRef = (projObj.scanRef ?? projObj.scanReference) as Record<string, unknown> | undefined;
  if (
    Boolean(wsSum?.hasScanState) ||
    Boolean(scState?.hasState) ||
    Boolean(scRef?.filePath) ||
    Boolean(scRef?.relativePath) ||
    Number(scRef?.originalTriangles ?? 0) > 0
  ) {
    return true;
  }
  const feats = Array.isArray(projObj.features) ? (projObj.features as Record<string, unknown>[]) : [];
  return feats.some((f) => {
    const cp = f?.canonicalParams as Record<string, Record<string, unknown>> | undefined;
    return cp?.directionMode?.val === 'UpToStl' || f?.directionMode === 'UpToStl';
  });
}

function resetTransientUiBeforeWorkspaceReplace(store: WorkspaceStore): void {
  store.activeCopilotGhost.value = null;
  store.activeCard.value = null;
  store.activeSketch.value = null;
  store.selectedEntity.value = null;
  store.hoveredEntity.value = null;
  store.lastNotchSession.value = null;
  store.liveCardError.value = null;
  store.lastVerifyReport.value = null;
  if (store.fsm.mode.value === 'SketchEdit2D') {
    store.fsm.exitSketchMode();
  } else {
    store.fsm.returnToIdle();
  }
}

export async function recoverFromUnexpectedCompanionDisconnect(
  store: WorkspaceStore,
  autosaveStore: OpfsProjectStore | null,
  reason: string
): Promise<boolean> {
  autosaveStore?.cancelPendingDebounce();
  store.statusBanner.value = `Local Companion disconnected (${reason}) — recovering session on Wasm Offline...`;
  try {
    const prevTransport = store.router.currentTransport;
    const fallbackWasm = await WasmWorkerTransport.create();
    const restored = await autosaveStore?.loadLatestValid();
    resetTransientUiBeforeWorkspaceReplace(store);

    if (restored) {
      const loadResp = await fallbackWasm.call<{
        loaded: boolean;
        stateHash: string;
        undoDepth: number;
        redoDepth: number;
      }>('workspace.load', {
        projectJson: restored.projectJson,
        returnSceneTcms: true,
      });
      store.router.replaceFallbackTransport(fallbackWasm);
      store.transportKind.value = 'wasm-worker';
      if (loadResp.result?.loaded) {
        store.stateHash.value = loadResp.result.stateHash;
        store.undoDepth.value = loadResp.result.undoDepth;
        store.redoDepth.value = loadResp.result.redoDepth;
        store.ingestTcmsBuffer(loadResp.binaryAttachment?.buffer, true);
      }
    } else {
      const tess = await fallbackWasm.call('workspace.tessellate_scene', { includeStlLod: false });
      store.router.replaceFallbackTransport(fallbackWasm);
      store.transportKind.value = 'wasm-worker';
      store.undoDepth.value = 0;
      store.redoDepth.value = 0;
      store.ingestTcmsBuffer(tess.binaryAttachment?.buffer, true);
    }
    if (prevTransport !== fallbackWasm) {
      await prevTransport.dispose();
    }
    await store.refreshSnapshotOnly();
    store.autosaveStatus.value = 'Offline Restored ✓';
    store.statusBanner.value = `Local Companion disconnected (${reason}) — automatically recovered session on Wasm Offline ✓`;
    return true;
  } catch (err) {
    store.statusBanner.value = `Companion recovery failed: ${err instanceof Error ? err.message : String(err)}`;
    return false;
  }
}

export async function loadWorkspaceProjectWithHeapGuard(
  store: WorkspaceStore,
  projObj: Record<string, unknown>,
  onCommitted?: (stateHash: string) => void
): Promise<boolean> {
  const hasScan = projectJsonHasScan(projObj);
  const curTransport = store.router.currentTransport;

  if (curTransport.kind === 'wasm-worker') {
    const curWasm = curTransport as WasmWorkerTransport;
    if (!hasScan && curWasm.wasmHeapBytes > WASM_HEAP_RECYCLE_THRESHOLD_BYTES) {
      const freshWasm = await WasmWorkerTransport.create();
      const loadResp = await freshWasm.call<{
        loaded: boolean;
        stateHash: string;
        undoDepth: number;
        redoDepth: number;
      }>('workspace.load', { projectJson: projObj, returnSceneTcms: true });
      if (loadResp.error || !loadResp.result?.loaded) {
        await freshWasm.dispose();
        store.statusBanner.value = `Load .tcproj failed: ${loadResp.error?.message ?? 'Unknown error'}`;
        return false;
      }
      resetTransientUiBeforeWorkspaceReplace(store);
      store.router.replaceFallbackTransport(freshWasm);
      await curWasm.dispose();
      store.wasmRecycleCount.value += 1;
      store.stateHash.value = loadResp.result.stateHash;
      store.undoDepth.value = loadResp.result.undoDepth;
      store.redoDepth.value = loadResp.result.redoDepth;
      store.ingestTcmsBuffer(loadResp.binaryAttachment?.buffer, true);
      await store.refreshSnapshotOnly();
      onCommitted?.(store.stateHash.value);
      return true;
    }
  }

  const resp = await store.router.call<{
    loaded: boolean;
    stateHash: string;
    undoDepth: number;
    redoDepth: number;
  }>('workspace.load', { projectJson: projObj, returnSceneTcms: true });
  if (resp.error || !resp.result?.loaded) {
    store.statusBanner.value = `Load .tcproj failed: ${resp.error?.message ?? 'Unknown error'}`;
    return false;
  }
  resetTransientUiBeforeWorkspaceReplace(store);
  store.stateHash.value = resp.result.stateHash;
  store.undoDepth.value = resp.result.undoDepth;
  store.redoDepth.value = resp.result.redoDepth;
  store.ingestTcmsBuffer(resp.binaryAttachment?.buffer, true);
  await store.refreshSnapshotOnly();
  onCommitted?.(store.stateHash.value);
  return true;
}
