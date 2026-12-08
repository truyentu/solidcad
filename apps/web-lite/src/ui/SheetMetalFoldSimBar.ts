// apps/web-lite/src/ui/SheetMetalFoldSimBar.ts
// Bottom-Center Sheet Metal Fold Simulation Bar (0-100% Slider, Discrete Play/Pause 0 idle rAF,
// Gooseneck/Straight Punch Advisory Pre-Check, Clean TCMS Scene Restore & 0 Undo Touch) (<= 450 lines).

import type { SheetFoldPunchType } from '../protocol/DomainExtensionTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  closeSheetFoldSimAndRestoreScene,
  resolveDefaultSheetPartId,
  runSheetFoldSim,
} from '../tools/SheetMetalTools';

const PLAY_STEP_DELTA = 0.05;
const PLAY_STEP_INTERVAL_MS = 80;

export class SheetMetalFoldSimBar {
  readonly root = document.createElement('div');
  private readonly flatBtn = document.createElement('button');
  private readonly playBtn = document.createElement('button');
  private readonly slider = document.createElement('input');
  private readonly readoutSpan = document.createElement('span');
  private readonly foldedBtn = document.createElement('button');
  private readonly punchSel = document.createElement('select');
  private readonly advisoryBadge = document.createElement('span');
  private readonly closeBtn = document.createElement('button');

  private playTimer: ReturnType<typeof setTimeout> | null = null;
  private playSeq = 0;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly onBeforeOpen?: () => void
  ) {
    this.root.className = 'tc-fold-sim-bar';
    this.root.setAttribute('data-testid', 'sheet-fold-sim-bar');

    this.flatBtn.type = 'button';
    this.flatBtn.className = 'tc-fold-btn';
    this.flatBtn.setAttribute('data-testid', 'btn-fold-flat');
    this.flatBtn.textContent = '0% Flat';
    this.flatBtn.onclick = () => {
      this.stopPlayback();
      void this.evaluateAt(0.0, true);
    };

    this.playBtn.type = 'button';
    this.playBtn.className = 'tc-fold-btn primary';
    this.playBtn.setAttribute('data-testid', 'btn-fold-play');
    this.playBtn.textContent = '▶ Play';
    this.playBtn.onclick = () => this.togglePlay();

    this.slider.type = 'range';
    this.slider.min = '0';
    this.slider.max = '100';
    this.slider.step = '1';
    this.slider.value = '100';
    this.slider.className = 'tc-fold-slider';
    this.slider.setAttribute('data-testid', 'slider-fold-progress');
    this.slider.oninput = () => {
      this.stopPlayback();
      const p01 = Math.max(0, Math.min(1, Number(this.slider.value) / 100));
      this.store.domainUi.updateFoldSim({ progress01: p01 });
      void this.evaluateAt(p01, false);
    };

    this.readoutSpan.className = 'tc-fold-readout';
    this.readoutSpan.setAttribute('data-testid', 'fold-sim-readout');
    this.readoutSpan.textContent = '100%';

    this.foldedBtn.type = 'button';
    this.foldedBtn.className = 'tc-fold-btn';
    this.foldedBtn.setAttribute('data-testid', 'btn-fold-100');
    this.foldedBtn.textContent = '100% Folded';
    this.foldedBtn.onclick = () => {
      this.stopPlayback();
      void this.evaluateAt(1.0, true);
    };

    this.punchSel.className = 'tc-fold-select';
    this.punchSel.setAttribute('data-testid', 'select-fold-punch');
    for (const pType of ['Gooseneck', 'Straight'] as const) {
      const opt = document.createElement('option');
      opt.value = pType;
      opt.textContent = `${pType} Punch`;
      this.punchSel.appendChild(opt);
    }
    this.punchSel.onchange = () => {
      const nextPunch: SheetFoldPunchType = this.punchSel.value === 'Straight' ? 'Straight' : 'Gooseneck';
      this.store.domainUi.updateFoldSim({ punchType: nextPunch });
      void this.evaluateAt(this.store.domainUi.sheetFoldSim.value.progress01, true);
    };

    this.advisoryBadge.className = 'tc-fold-advisory ok';
    this.advisoryBadge.setAttribute('data-testid', 'fold-sim-advisory-badge');
    this.advisoryBadge.textContent = 'Advisory Pre-Check';

    this.closeBtn.type = 'button';
    this.closeBtn.className = 'tc-fold-btn close';
    this.closeBtn.setAttribute('data-testid', 'btn-fold-close');
    this.closeBtn.textContent = '✕';
    this.closeBtn.title = 'Exit Fold Simulation & restore scene (Esc)';
    this.closeBtn.onclick = () => void this.close();

    this.root.append(
      this.flatBtn,
      this.playBtn,
      this.slider,
      this.readoutSpan,
      this.foldedBtn,
      this.punchSel,
      this.advisoryBadge,
      this.closeBtn
    );

    store.domainUi.sheetFoldSim.subscribe(() => this.render());
    store.activeCopilotGhost.subscribe((ghost) => {
      if (ghost !== null) this.stopPlayback();
      this.render();
    });
    store.snapshot.subscribe((snap) => {
      const st = store.domainUi.sheetFoldSim.value;
      if (!st.open) return;
      const smNodes = snap?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
      if (smNodes.length === 0 || (st.partId !== null && !smNodes.some((n) => n.id === st.partId))) {
        this.stopPlayback();
        store.domainUi.closeFoldSimState();
      }
    });
    this.render();
  }

  async open(partId?: number | null): Promise<void> {
    this.onBeforeOpen?.();
    const targetId = partId ?? resolveDefaultSheetPartId(this.store) ?? null;
    if (!targetId) {
      this.store.statusBanner.value = 'No Sheet Metal part available for Fold Simulation.';
      return;
    }
    this.stopPlayback();
    this.store.domainUi.openFoldSim(targetId);
    await this.evaluateAt(this.store.domainUi.sheetFoldSim.value.progress01, true);
  }

  async toggle(): Promise<void> {
    if (this.store.domainUi.sheetFoldSim.value.open) {
      await this.close();
    } else {
      await this.open();
    }
  }

  async close(): Promise<void> {
    this.stopPlayback();
    if (!this.store.domainUi.sheetFoldSim.value.open) return;
    await closeSheetFoldSimAndRestoreScene(this.store);
  }

  private async evaluateAt(progress01: number, checkCollision: boolean): Promise<void> {
    const st = this.store.domainUi.sheetFoldSim.value;
    if (!st.open) return;
    await runSheetFoldSim(this.store, {
      partId: st.partId ?? resolveDefaultSheetPartId(this.store),
      progress01,
      punchType: st.punchType,
      checkPunchCollision: checkCollision || st.lastResult?.collisionReport === undefined,
      returnSceneTcms: true,
    });
  }

  private togglePlay(): void {
    const st = this.store.domainUi.sheetFoldSim.value;
    if (!st.open) return;
    if (st.playing) {
      this.stopPlayback();
      return;
    }
    const startProg = st.progress01 >= 0.999 ? 0.0 : st.progress01;
    const seq = ++this.playSeq;
    this.store.domainUi.updateFoldSim({ playing: true, progress01: startProg });

    const stepLoop = async (curProg: number) => {
      if (seq !== this.playSeq) return;
      const curState = this.store.domainUi.sheetFoldSim.value;
      if (!curState.open || !curState.playing || this.store.activeCopilotGhost.value !== null) {
        this.stopPlayback();
        return;
      }
      await this.evaluateAt(curProg, curProg === 0.0 || curProg >= 1.0);
      if (seq !== this.playSeq || !this.store.domainUi.sheetFoldSim.value.playing) return;
      if (curProg >= 1.0 - 1e-6) {
        this.stopPlayback();
        return;
      }
      const nextProg = Math.min(1.0, Math.round((curProg + PLAY_STEP_DELTA) * 100) / 100);
      this.playTimer = globalThis.setTimeout(() => {
        this.playTimer = null;
        void stepLoop(nextProg);
      }, PLAY_STEP_INTERVAL_MS);
    };

    void stepLoop(startProg);
  }

  private stopPlayback(): void {
    this.playSeq++;
    if (this.playTimer !== null) {
      globalThis.clearTimeout(this.playTimer);
      this.playTimer = null;
    }
    if (this.store.domainUi.sheetFoldSim.value.playing) {
      this.store.domainUi.updateFoldSim({ playing: false });
    }
  }

  private render(): void {
    const st = this.store.domainUi.sheetFoldSim.value;
    const suppressedByGhost = this.store.activeCopilotGhost.value !== null;
    const visible = st.open && !suppressedByGhost;
    this.root.classList.toggle('open', visible);
    if (!visible) return;

    const pct = Math.round(st.progress01 * 100);
    this.slider.value = String(pct);
    this.playBtn.textContent = st.playing ? '⏸ Pause' : '▶ Play';
    this.punchSel.value = st.punchType;

    const zStr = st.lastResult ? ` · Z ${st.lastResult.bboxHeightZMm.toFixed(1)} mm` : '';
    this.readoutSpan.textContent = `${pct}%${zStr}`;

    if (st.error) {
      this.advisoryBadge.className = 'tc-fold-advisory err';
      this.advisoryBadge.textContent = `Advisory Pre-Check: ⚠ ${st.error}`;
      return;
    }
    const col = st.lastResult?.collisionReport;
    if (col?.hasCollision) {
      const hitStep = col.steps.find((s) => s.hasCollision);
      this.advisoryBadge.className = 'tc-fold-advisory warn';
      this.advisoryBadge.textContent = `Advisory Pre-Check: ⚠ Punch Collision${hitStep ? ` @ Seq #${hitStep.sequenceOrder}` : ''}`;
      this.advisoryBadge.title = hitStep?.message ?? col.advisoryLabel;
    } else {
      this.advisoryBadge.className = 'tc-fold-advisory ok';
      this.advisoryBadge.textContent = 'Advisory Pre-Check: ✓ Clear';
      this.advisoryBadge.title = col?.advisoryLabel ?? 'Non-blocking advisory press-brake clearance check';
    }
  }
}
