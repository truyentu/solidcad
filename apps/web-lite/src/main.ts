// apps/web-lite/src/main.ts
// TubeCAD Web Lite Bootstrap: WasmWorkerTransport + Zero-COOP/COEP SW + OPFS Ring Restore + 5-Zone Shell (<= 450 lines).

import type { PublicCopilotConfigSummary } from './copilot/CopilotTypes';
import { KernelTransportRouter } from './protocol/IKernelTransport';
import { WasmWorkerTransport } from './protocol/WasmWorkerTransport';
import { WorkspaceStore } from './state/WorkspaceStore';
import { OpfsProjectStore } from './storage/OpfsProjectStore';
import { AppShell5Zone } from './ui/AppShell5Zone';
import './ui/styles/theme-and-layout.css';
import './ui/styles/copilot.css';
import './ui/styles/sheet-and-surface.css';

export interface TubeCadWebGlobalHandle {
  readonly ready: boolean;
  readonly bootDurationMs: number;
  readonly wasmInitDurationMs: number;
  readonly store: WorkspaceStore;
  readonly shell: AppShell5Zone;
  readonly opfsStore: OpfsProjectStore;
  readonly getCopilotPublicConfig: () => PublicCopilotConfigSummary;
}

declare global {
  interface Window {
    __TUBECAD__?: TubeCadWebGlobalHandle;
  }
}

async function registerOfflineServiceWorker(): Promise<void> {
  if (typeof navigator === 'undefined' || !('serviceWorker' in navigator)) return;
  try {
    await navigator.serviceWorker.register('/sw.js', { scope: '/' });
  } catch {
    // Non-fatal in non-SW test contexts
  }
}

async function bootstrapTubeCadWebLite(): Promise<void> {
  const bootT0 = performance.now();
  const appContainer = document.getElementById('app');
  if (!appContainer) throw new Error('#app root container missing.');

  void registerOfflineServiceWorker();

  const wasmT0 = performance.now();
  const wasmTransport = await WasmWorkerTransport.create();
  const wasmInitDurationMs = performance.now() - wasmT0;

  const router = new KernelTransportRouter(wasmTransport);
  const store = new WorkspaceStore(router);
  const opfsStore = new OpfsProjectStore();
  store.setAutosaveStore(opfsStore);

  store.setTheme('photo-booth');
  await store.initializeSession();

  // Optional ?fresh=1 query param skips OPFS auto-restore for clean test isolation when desired
  const urlParams = new URLSearchParams(window.location.search);
  if (urlParams.get('fresh') !== '1') {
    const restored = await opfsStore.loadLatestValid();
    if (restored) {
      const loadResp = await router.call<{
        loaded: boolean;
        stateHash: string;
        undoDepth: number;
        redoDepth: number;
      }>('workspace.load', {
        projectJson: restored.projectJson,
        returnSceneTcms: true,
        includeStlLod: false,
      });
      if (loadResp.result?.loaded) {
        store.stateHash.value = loadResp.result.stateHash;
        store.undoDepth.value = loadResp.result.undoDepth;
        store.redoDepth.value = loadResp.result.redoDepth;
        store.ingestTcmsBuffer(loadResp.binaryAttachment?.buffer, false);
        await store.refreshSnapshotOnly();
        store.autosaveStatus.value = 'Offline Restored ✓';
      }
    }
  }

  // Wire atomic 2-slot ping-pong OPFS autosave on every committed transaction / undo / redo
  store.setOnProjectCommittedHook(() => {
    opfsStore.scheduleAutosave(
      async () => {
        const saved = await router.call<{
          schemaVersion: number;
          stateHash: string;
          projectJson: Record<string, unknown>;
        }>('workspace.serialize', { schemaVersion: 3 });
        if (!saved.result) return null;
        return { stateHash: saved.result.stateHash, projectJson: saved.result.projectJson };
      },
      (st) => {
        store.autosaveStatus.value = st;
      },
      store.transportKind.value === 'local-ws' ? 0 : 180
    );
  });

  const shell = new AppShell5Zone(appContainer, store);
  shell.sceneMgr.renderImmediate();

  const bootDurationMs = performance.now() - bootT0;
  window.__TUBECAD__ = {
    ready: true,
    bootDurationMs,
    wasmInitDurationMs,
    store,
    shell,
    opfsStore,
    getCopilotPublicConfig: () => shell.copilotCtrl.getPublicSummary(),
  };
}

void bootstrapTubeCadWebLite().catch((err) => {
  const appContainer = document.getElementById('app');
  if (appContainer) {
    appContainer.innerHTML = `<div style="padding:24px;color:#ef4444;font-family:monospace">Failed to initialize TubeCAD Wasm Kernel: ${err instanceof Error ? err.message : String(err)}</div>`;
  }
});
