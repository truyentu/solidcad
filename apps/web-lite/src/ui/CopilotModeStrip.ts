// apps/web-lite/src/ui/CopilotModeStrip.ts
// Zone 5 Durable Copilot Mode Strip (L0 Off · L1 Assist · L2 Ghost · L3 Agent + L1 Silent Assist Pill) (<= 450 lines).

import type { CopilotController } from '../copilot/CopilotController';
import type { CopilotLevel } from '../copilot/CopilotTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';

const LEVELS: readonly { readonly id: CopilotLevel; readonly label: string; readonly testId: string }[] = [
  { id: 'L0_Offline', label: 'L0 Off', testId: 'copilot-lvl-L0' },
  { id: 'L1_SilentAssist', label: 'L1 Assist', testId: 'copilot-lvl-L1' },
  { id: 'L2_AutoComplete', label: 'L2 Ghost', testId: 'copilot-lvl-L2' },
  { id: 'L3_Agent', label: 'L3 Agent', testId: 'copilot-lvl-L3' },
];

export class CopilotModeStrip {
  readonly root = document.createElement('div');
  private readonly levelBtns = new Map<CopilotLevel, HTMLButtonElement>();
  private readonly assistPill = document.createElement('button');
  private readonly ctrlKBtn = document.createElement('button');

  constructor(
    private readonly store: WorkspaceStore,
    private readonly copilot: CopilotController,
    private readonly callbacks: {
      readonly onOpenPalette: () => void;
      readonly onOpenDfmAudit: () => void;
    }
  ) {
    this.root.className = 'tc-copilot-mode-strip';
    this.root.setAttribute('data-testid', 'copilot-mode-strip');

    for (const lv of LEVELS) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'tc-copilot-lvl-btn';
      btn.textContent = lv.label;
      btn.setAttribute('data-testid', lv.testId);
      btn.onclick = () => this.copilot.setLevel(lv.id);
      this.levelBtns.set(lv.id, btn);
      this.root.appendChild(btn);
    }

    this.ctrlKBtn.type = 'button';
    this.ctrlKBtn.className = 'tc-copilot-ctrlk-mini';
    this.ctrlKBtn.textContent = '✦ Ctrl+K';
    this.ctrlKBtn.setAttribute('data-testid', 'btn-copilot-strip-ctrlk');
    this.ctrlKBtn.onclick = () => this.callbacks.onOpenPalette();
    this.root.appendChild(this.ctrlKBtn);

    this.assistPill.type = 'button';
    this.assistPill.className = 'tc-copilot-assist-pill';
    this.assistPill.style.display = 'none';
    this.assistPill.setAttribute('data-testid', 'btn-copilot-silent-assist');
    this.assistPill.onclick = () => {
      const notice = this.copilot.silentAssistNotice.value;
      if (!notice) return;
      if (notice.kind === 'sketch-conflict') {
        void this.copilot.applySilentSketchConflictFix();
      } else {
        this.callbacks.onOpenDfmAudit();
      }
    };
    this.root.appendChild(this.assistPill);

    this.store.copilotLevel.subscribe(() => this.syncUi());
    this.copilot.silentAssistNotice.subscribe(() => this.syncUi());
    this.syncUi();
  }

  private syncUi(): void {
    const activeLvl = this.store.copilotLevel.value;
    for (const [id, btn] of this.levelBtns.entries()) {
      btn.classList.toggle('active', id === activeLvl);
    }
    const notice = this.copilot.silentAssistNotice.value;
    if (notice && activeLvl !== 'L0_Offline') {
      this.assistPill.textContent = notice.label;
      this.assistPill.style.display = 'inline-block';
    } else {
      this.assistPill.style.display = 'none';
    }
  }
}
