// apps/web-lite/src/ui/CopilotGhostBanner.ts
// Bottom-Center 3D Ghost Confirmation Banner ([✓ Accept (Tab)] · [✎ Tune in Card] · [✕ Reject (Esc)] · [🔍 Code / Ortho]) (<= 450 lines).

import type { CopilotController } from '../copilot/CopilotController';
import type { ActiveCopilotGhostState } from '../copilot/CopilotTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export class CopilotGhostBanner {
  readonly root = document.createElement('div');
  private readonly intentSpan = document.createElement('span');
  private readonly badgeSpan = document.createElement('span');
  private readonly inspectBtn = document.createElement('button');
  private readonly acceptBtn = document.createElement('button');
  private readonly tuneBtn = document.createElement('button');
  private readonly rejectBtn = document.createElement('button');

  constructor(
    private readonly store: WorkspaceStore,
    private readonly copilot: CopilotController,
    private readonly onOpenInspector: () => void
  ) {
    this.root.className = 'tc-copilot-ghost-banner';
    this.root.setAttribute('data-testid', 'copilot-ghost-banner');

    this.intentSpan.className = 'tc-ghost-intent';
    this.intentSpan.style.fontWeight = '600';
    this.intentSpan.style.fontSize = '12px';
    this.intentSpan.setAttribute('data-testid', 'ghost-intent-label');

    this.badgeSpan.setAttribute('data-testid', 'ghost-dfm-badge');

    this.inspectBtn.type = 'button';
    this.inspectBtn.className = 'tc-ghost-btn';
    this.inspectBtn.textContent = '🔍 Code / Ortho';
    this.inspectBtn.setAttribute('data-testid', 'btn-ghost-inspect');
    this.inspectBtn.onclick = () => this.onOpenInspector();

    this.acceptBtn.type = 'button';
    this.acceptBtn.className = 'tc-ghost-btn accept';
    this.acceptBtn.textContent = '✓ Accept (Tab)';
    this.acceptBtn.setAttribute('data-testid', 'btn-ghost-accept');
    this.acceptBtn.onclick = () => void this.copilot.acceptGhost();

    this.tuneBtn.type = 'button';
    this.tuneBtn.className = 'tc-ghost-btn tune';
    this.tuneBtn.textContent = '✎ Tune in Card';
    this.tuneBtn.setAttribute('data-testid', 'btn-ghost-tune');
    this.tuneBtn.onclick = () => void this.copilot.tuneGhostInCard();

    this.rejectBtn.type = 'button';
    this.rejectBtn.className = 'tc-ghost-btn reject';
    this.rejectBtn.textContent = '✕ Reject (Esc)';
    this.rejectBtn.setAttribute('data-testid', 'btn-ghost-reject');
    this.rejectBtn.onclick = () => void this.copilot.rejectGhost();

    this.root.append(
      this.intentSpan,
      this.badgeSpan,
      this.inspectBtn,
      this.acceptBtn,
      this.tuneBtn,
      this.rejectBtn
    );

    this.store.activeCopilotGhost.subscribe((ghost) => this.render(ghost));
    this.render(this.store.activeCopilotGhost.value);
  }

  private render(ghost: ActiveCopilotGhostState | null): void {
    if (!ghost) {
      this.root.classList.remove('open');
      return;
    }
    this.root.classList.add('open');
    const shortIntent = ghost.intentSummary.length > 48
      ? ghost.intentSummary.slice(0, 45) + '...'
      : ghost.intentSummary;
    this.intentSpan.textContent = `✦ Ghost: ${shortIntent}`;

    const rep = ghost.verifyReport;
    const reward = typeof rep.rewardTotal === 'number' ? rep.rewardTotal.toFixed(1) : '0.0';
    const ok = Boolean(rep.pha1Passed && rep.dfmAllClear !== false);
    this.badgeSpan.className = ok ? 'tc-ghost-badge-ok' : 'tc-ghost-badge-warn';
    this.badgeSpan.textContent = ok
      ? `✓ DFM Verified (R=${reward})`
      : `⚠ DFM Check (R=${reward})`;
    const diagTooltip = (rep.diagnostics ?? []).map((d) => `[${d.code}] ${d.message ?? ''}`).join('\n');
    this.badgeSpan.title = diagTooltip || `Verified in ${ghost.iterationsUsed} round(s)`;

    const hasCreateFeature = ghost.resolvedTransaction.ops.some((op) => op.op === 'CreateFeatureOp');
    this.tuneBtn.style.display = hasCreateFeature ? 'inline-block' : 'none';
  }
}
