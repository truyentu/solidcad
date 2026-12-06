// apps/web-lite/src/ui/ShortcutSearchModal.ts
// Modals: [S] Shortcut Command Search, Local Companion WebSocket Handoff & YBC/DFM Audit Viewer (<= 450 lines).

import { LocalWorkerWsTransport } from '../protocol/LocalWorkerWsTransport';
import { WasmWorkerTransport } from '../protocol/WasmWorkerTransport';
import type { VerifyReportJson } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import { openSolidFeatureCard } from '../tools/SolidFeatureTools';
import type { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';

export class ShortcutSearchModal {
  private readonly backdrop = document.createElement('div');
  private readonly box = document.createElement('div');

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sketchCtrl: SketchController2D,
    private readonly quickNotchCtrl: QuickNotchTwoClickController,
    private readonly onOpenCustomCard: (cardId: string, title: string) => void
  ) {
    this.backdrop.className = 'tc-modal-backdrop';
    this.backdrop.style.display = 'none';
    this.box.className = 'tc-modal-box';
    this.backdrop.appendChild(this.box);
    this.backdrop.onclick = (ev) => {
      if (ev.target === this.backdrop) this.close();
    };
    document.body.appendChild(this.backdrop);
  }

  get isOpen(): boolean {
    return this.backdrop.style.display !== 'none';
  }

  close(): void {
    this.backdrop.style.display = 'none';
    this.box.innerHTML = '';
  }

  openCommandSearch(): void {
    this.box.innerHTML = '';
    this.box.setAttribute('data-testid', 'modal-shortcut-search');

    const title = document.createElement('div');
    title.style.fontWeight = '700';
    title.style.marginBottom = '8px';
    title.textContent = '🔍 Command Search [S]';

    const inp = document.createElement('input');
    inp.className = 'tc-input';
    inp.placeholder = 'Type command name (e.g. Extrude, Fillet, Hole Wizard, Fit Plane, Notch)...';
    inp.setAttribute('data-testid', 'input-command-search');

    const list = document.createElement('div');
    list.style.display = 'flex';
    list.style.flexDirection = 'column';
    list.style.gap = '4px';
    list.style.marginTop = '8px';
    list.style.maxHeight = '320px';
    list.style.overflowY = 'auto';

    const entries: { label: string; run: () => void }[] = [
      { label: '✏️ Create 2D Sketch', run: () => void this.sketchCtrl.createAndEnterSketchOnTarget(this.store.selectedEntity.value) },
      { label: '▭ Fit Plane on STL Scan', run: () => this.onOpenCustomCard('datum.fit_plane', 'Fit Plane on STL Scan') },
      { label: '🔩 1-Click Stud Extractor', run: () => this.onOpenCustomCard('datum.extract_stud', '1-Click Stud Extractor') },
      { label: '✂️ Live Section Slice', run: () => this.onOpenCustomCard('scan.set_live_section', 'Live Section Slice') },
      { label: '➰ Route CNC BentTube', run: () => this.onOpenCustomCard('tube.bent_member', 'Route CNC BentTube') },
      { label: '📏 Create CutWeldMember', run: () => this.onOpenCustomCard('tube.cut_weld_member', 'Create CutWeldMember') },
      { label: '⚡ 2-Click Quick Notch (Laser ID)', run: () => this.quickNotchCtrl.activate() },
      { label: '◢ Corner Gusset Plate', run: () => this.onOpenCustomCard('tube.corner_gusset', 'Corner Gusset Plate') },
      { label: '📏 3D Measure Distance / Angle', run: () => this.onOpenCustomCard('inspect.measure', '3D Measure') },
    ];
    for (const f of this.store.catalogs.value?.featureSchema.features ?? []) {
      entries.push({ label: `🧊 ${f.displayName} (${f.typeId})`, run: () => openSolidFeatureCard(this.store, f.typeId) });
    }

    const renderMatches = () => {
      list.innerHTML = '';
      const q = inp.value.trim().toLowerCase();
      for (const item of entries.filter((e) => !q || e.label.toLowerCase().includes(q)).slice(0, 14)) {
        const b = document.createElement('button');
        b.className = 'tc-tool-btn';
        b.style.justifyContent = 'flex-start';
        b.textContent = item.label;
        b.onclick = () => {
          this.close();
          item.run();
        };
        list.appendChild(b);
      }
    };
    inp.oninput = renderMatches;
    inp.onkeydown = (ev) => {
      if (ev.key === 'Escape') {
        ev.preventDefault();
        ev.stopPropagation();
        this.close();
      } else if (ev.key === 'Enter') {
        ev.preventDefault();
        ev.stopPropagation();
        const first = list.querySelector('button') as HTMLButtonElement | null;
        first?.click();
      }
    };

    this.box.append(title, inp, list);
    this.backdrop.style.display = 'flex';
    renderMatches();
    setTimeout(() => inp.focus(), 10);
  }

  openCompanionModal(): void {
    this.box.innerHTML = '';
    this.box.setAttribute('data-testid', 'modal-local-companion');

    const title = document.createElement('div');
    title.style.fontWeight = '700';
    title.style.marginBottom = '8px';
    title.textContent = '⚡ Local Companion Engine (Heavy Scan / 16-Thread Native)';

    const desc = document.createElement('div');
    desc.style.fontSize = '11.5px';
    desc.style.color = 'var(--tc-text-muted)';
    desc.style.marginBottom = '8px';
    desc.textContent = 'Paste the ws://127.0.0.1:<port>/?token=... endpoint printed by `tubecad_worker.exe --mode=web-ws`. Your active .tcproj v3 state transfers seamlessly without reloading!';

    const urlInp = document.createElement('input');
    urlInp.className = 'tc-input';
    urlInp.placeholder = 'ws://127.0.0.1:54321/?token=...';
    urlInp.setAttribute('data-testid', 'input-companion-ws-url');

    const errBanner = document.createElement('div');
    errBanner.className = 'tc-card-banner err';
    errBanner.style.display = 'none';
    errBanner.style.marginTop = '8px';
    errBanner.setAttribute('data-testid', 'companion-error-banner');

    const btnRow = document.createElement('div');
    btnRow.style.display = 'flex';
    btnRow.style.justifyContent = 'flex-end';
    btnRow.style.gap = '6px';
    btnRow.style.marginTop = '12px';

    const closeBtn = document.createElement('button');
    closeBtn.className = 'tc-btn-secondary';
    closeBtn.textContent = 'Close';
    closeBtn.onclick = () => this.close();

    if (this.store.transportKind.value === 'local-ws') {
      const backWasmBtn = document.createElement('button');
      backWasmBtn.className = 'tc-btn-secondary';
      backWasmBtn.setAttribute('data-testid', 'btn-switch-back-wasm');
      backWasmBtn.textContent = '🟢 Switch Back to Wasm Offline';
      backWasmBtn.onclick = async () => {
        try {
          const wasmT = await WasmWorkerTransport.create();
          const ho = await this.store.router.handoffTo(wasmT);
          if (!ho.ok) throw new Error(ho.error ?? 'Handoff to Wasm failed.');
          this.store.activeCopilotGhost.value = null;
          this.store.activeCard.value = null;
          this.store.transportKind.value = 'wasm-worker';
          if (ho.stateHash) this.store.stateHash.value = ho.stateHash;
          this.store.undoDepth.value = ho.undoDepth ?? 0;
          this.store.redoDepth.value = ho.redoDepth ?? 0;
          this.store.ingestTcmsBuffer(ho.sceneBinary?.buffer, false);
          await this.store.refreshSnapshotOnly();
          this.close();
        } catch (err) {
          errBanner.style.display = 'block';
          errBanner.textContent = err instanceof Error ? err.message : String(err);
        }
      };
      btnRow.appendChild(backWasmBtn);
    }

    const connectBtn = document.createElement('button');
    connectBtn.className = 'tc-btn-primary';
    connectBtn.setAttribute('data-testid', 'btn-connect-companion');
    connectBtn.textContent = 'Connect & Live Handoff';
    connectBtn.onclick = async () => {
      errBanner.style.display = 'none';
      connectBtn.disabled = true;
      try {
        await this.store.flushAndBackupToAutosave();
        const wsTransport = await LocalWorkerWsTransport.connect(urlInp.value, (reason) => {
          void this.store.recoverFromCompanionDisconnect(reason);
        });
        const ho = await this.store.router.handoffTo(wsTransport);
        if (!ho.ok) throw new Error(ho.error ?? 'Local Companion handoff failed.');
        this.store.activeCopilotGhost.value = null;
        this.store.activeCard.value = null;
        this.store.transportKind.value = 'local-ws';
        if (ho.stateHash) this.store.stateHash.value = ho.stateHash;
        this.store.undoDepth.value = ho.undoDepth ?? 0;
        this.store.redoDepth.value = ho.redoDepth ?? 0;
        this.store.ingestTcmsBuffer(ho.sceneBinary?.buffer, false);
        await this.store.refreshSnapshotOnly();
        this.close();
      } catch (err) {
        // Wasm session remains 100% untouched on failed WS handshake / 401 token error!
        errBanner.style.display = 'block';
        errBanner.textContent = err instanceof Error ? err.message : String(err);
      } finally {
        connectBtn.disabled = false;
      }
    };

    btnRow.append(closeBtn, connectBtn);
    this.box.append(title, desc, urlInp, errBanner, btnRow);
    this.backdrop.style.display = 'flex';
  }

  async openYbcOrDfmModal(mode: 'ybc' | 'dfm'): Promise<void> {
    this.box.innerHTML = '';
    this.box.setAttribute('data-testid', `modal-${mode}`);

    const title = document.createElement('div');
    title.style.fontWeight = '700';
    title.style.marginBottom = '8px';
    title.textContent = mode === 'ybc' ? '📋 CNC YBC Bend Program & Cut List' : '🛡️ Shop-Floor DFM & Verifier Audit';

    const pre = document.createElement('pre');
    pre.style.fontSize = '11px';
    pre.style.padding = '8px';
    pre.style.borderRadius = '6px';
    pre.style.background = 'var(--tc-input-bg)';
    pre.style.overflowX = 'auto';
    pre.style.userSelect = 'text';
    pre.setAttribute('data-testid', `modal-${mode}-content`);
    pre.textContent = 'Querying C++ Kernel...';

    const closeBtn = document.createElement('button');
    closeBtn.className = 'tc-btn-primary';
    closeBtn.style.marginTop = '10px';
    closeBtn.textContent = 'Close';
    closeBtn.onclick = () => this.close();

    this.box.append(title, pre, closeBtn);
    this.backdrop.style.display = 'flex';

    if (mode === 'ybc') {
      const resp = await this.store.router.call<Record<string, unknown>>('workspace.export_ybc_json', {});
      pre.textContent = resp.result ? JSON.stringify(resp.result, null, 2) : resp.error?.message ?? 'No YBC data.';
    } else {
      const resp = await this.store.router.call<VerifyReportJson>('sandbox.verify_candidate', {});
      if (resp.result) {
        this.store.lastVerifyReport.value = resp.result;
        pre.textContent = JSON.stringify(resp.result, null, 2);
      } else {
        pre.textContent = resp.error?.message ?? 'Audit failed.';
      }
    }
  }
}
