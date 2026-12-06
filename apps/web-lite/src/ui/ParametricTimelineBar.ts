// apps/web-lite/src/ui/ParametricTimelineBar.ts
// Zone 5: Bottom ParametricTimelineBar (Edit Feature, Suppress/Delete, Rollback Slider) + Guided Prompt Bar (<= 450 lines).

import type { DagNodeJson } from '../protocol/KernelTypes';
import { TcmsFlags } from '../protocol/TcmsDecoder';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import { openEditFeatureCard } from '../tools/SolidFeatureTools';

export class ParametricTimelineBar {
  readonly root = document.createElement('footer');
  private readonly chipRow = document.createElement('div');
  private readonly promptRow = document.createElement('div');
  private readonly promptTextSpan = document.createElement('span');
  private readonly copilotModeStripSlot = document.createElement('div');
  private readonly stateHashSpan = document.createElement('span');
  private readonly contextMenu = document.createElement('div');

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sketchCtrl: SketchController2D
  ) {
    this.root.className = 'tc-zone-timeline';
    this.root.setAttribute('data-testid', 'zone-bottom-timeline');

    this.chipRow.className = 'tc-timeline-row';
    this.promptRow.className = 'tc-prompt-bar';
    this.promptTextSpan.setAttribute('data-testid', 'guided-prompt-text');
    this.promptTextSpan.className = 'tc-prompt-text';
    this.copilotModeStripSlot.className = 'tc-copilot-strip-slot';
    this.copilotModeStripSlot.setAttribute('data-testid', 'copilot-mode-strip-slot');
    this.stateHashSpan.setAttribute('data-testid', 'workspace-state-hash');
    this.stateHashSpan.className = 'tc-state-hash-text';
    this.promptRow.append(this.promptTextSpan, this.copilotModeStripSlot, this.stateHashSpan);

    this.contextMenu.className = 'tc-select-other';
    this.contextMenu.style.display = 'none';
    this.contextMenu.style.position = 'fixed';
    this.contextMenu.style.flexDirection = 'column';
    this.contextMenu.style.zIndex = '90';
    this.contextMenu.setAttribute('data-testid', 'timeline-context-menu');
    document.body.appendChild(this.contextMenu);

    document.addEventListener('click', () => {
      this.contextMenu.style.display = 'none';
    });

    this.root.append(this.chipRow, this.promptRow);

    store.snapshot.subscribe(() => this.render());
    store.latestTcms.subscribe((pkt) => {
      if (pkt && (pkt.flags & ~TcmsFlags.HasSk2d) === 0) return; // Skip DOM rebuild during 60 FPS sketch drag!
      this.render();
    });
    store.stateHash.subscribe(() => this.renderPromptBar());
    store.fsm.guidedPrompt.subscribe(() => this.renderPromptBar());
    this.render();
    this.renderPromptBar();
  }

  private render(): void {
    this.chipRow.innerHTML = '';
    const snap = this.store.snapshot.value;
    const tcms = this.store.latestTcms.value;

    // 1. Custom DatumPlane chips
    for (const pl of tcms?.datm?.planes ?? []) {
      if (pl.isDefault) continue;
      const chip = document.createElement('div');
      chip.className = 'tc-tl-chip';
      chip.setAttribute('data-testid', `tl-plane-${pl.planeId}`);
      chip.textContent = `▭ ${pl.name}`;
      chip.onclick = () => {
        this.store.selectedEntity.value = {
          tier: 4,
          category: 'DatumPlane',
          handle: `DatumPlane_${pl.planeId}`,
          objectId: pl.planeId,
          label: `Reference Plane › ${pl.name}`,
          pointWorld: pl.origin,
          normalWorld: pl.normal,
          screenDistPx: 0,
          rayDepthMm: 0,
        };
      };
      this.chipRow.appendChild(chip);
    }

    // 2. Sketches, Solid Features & Tube Members
    const nodes = snap?.parametricDag.nodes ?? [];
    for (const node of nodes) {
      const chip = document.createElement('div');
      const isSuppressed = node.status === 'SUPPRESSED';
      const isRolledBack = node.status === 'ROLLED_BACK';
      const isErr = node.status === 'ERROR' || node.hasConflicts === true || node.valid === false;

      chip.className = `tc-tl-chip ${isSuppressed ? 'suppressed' : ''} ${isRolledBack ? 'rolled-back' : ''}`;
      if (isErr) chip.style.borderColor = '#ef4444';
      chip.setAttribute('data-testid', `tl-node-${node.type}-${node.id}`);
      chip.textContent = this.formatChipLabel(node);

      chip.ondblclick = () => {
        if (node.type === 'sketch') {
          void this.sketchCtrl.openSketchById(node.id);
        } else if (node.type.startsWith('solid.')) {
          openEditFeatureCard(this.store, node.id);
        }
      };

      chip.oncontextmenu = (ev) => {
        ev.preventDefault();
        ev.stopPropagation();
        this.openChipContextMenu(ev.clientX, ev.clientY, node);
      };

      this.chipRow.appendChild(chip);
    }

    // 3. Rollback Bar Slider (for Solid Features)
    const solidFeats = nodes.filter((n) => n.type.startsWith('solid.'));
    if (solidFeats.length > 0) {
      const curRb = snap?.parametricDag.rollbackIndex ?? -1;
      const activeCount = curRb < 0 ? solidFeats.length : Math.min(solidFeats.length, curRb);

      const rbWrap = document.createElement('div');
      rbWrap.className = 'tc-rollback-bar';
      const lbl = document.createElement('span');
      lbl.textContent = `Rollback (${activeCount}/${solidFeats.length})`;

      const slider = document.createElement('input');
      slider.type = 'range';
      slider.min = '0';
      slider.max = String(solidFeats.length);
      slider.value = String(activeCount);
      slider.style.width = '90px';
      slider.setAttribute('data-testid', 'timeline-rollback-slider');
      slider.onchange = () => {
        const nextActive = Number(slider.value);
        const afterRb = nextActive >= solidFeats.length ? -1 : nextActive;
        void this.store.commitTransaction({
          actor: 'UserCard',
          intentSummary: `Set Rollback Bar (${nextActive}/${solidFeats.length})`,
          ops: [{ op: 'SetRollbackIndexOp', beforeRollbackIndex: curRb, afterRollbackIndex: afterRb }],
        });
      };

      rbWrap.append(lbl, slider);
      this.chipRow.appendChild(rbWrap);
    }
  }

  private formatChipLabel(node: DagNodeJson): string {
    if (node.type === 'sketch') return `✏️ ${node.name ?? 'Sketch' + node.id}`;
    if (node.type.startsWith('tube.')) return `➰ ${node.handle ?? 'T' + node.id}`;
    const shortType = node.type.replace('solid.', '');
    return `🧊 ${node.name || shortType + '#' + node.id}`;
  }

  private openChipContextMenu(clientX: number, clientY: number, node: DagNodeJson): void {
    this.contextMenu.innerHTML = '';

    if (node.type === 'sketch') {
      const editBtn = document.createElement('button');
      editBtn.className = 'tc-hud-btn';
      editBtn.textContent = '✏️ Edit Sketch';
      editBtn.onclick = () => void this.sketchCtrl.openSketchById(node.id);
      this.contextMenu.appendChild(editBtn);
    } else if (node.type.startsWith('solid.')) {
      const editBtn = document.createElement('button');
      editBtn.className = 'tc-hud-btn';
      editBtn.setAttribute('data-testid', `ctx-edit-${node.id}`);
      editBtn.textContent = '✏️ Edit Parameters';
      editBtn.onclick = () => openEditFeatureCard(this.store, node.id);

      const isSup = node.status === 'SUPPRESSED';
      const supBtn = document.createElement('button');
      supBtn.className = 'tc-hud-btn';
      supBtn.setAttribute('data-testid', `ctx-suppress-${node.id}`);
      supBtn.textContent = isSup ? '👁 Unsuppress' : '🚫 Suppress';
      supBtn.onclick = () =>
        void this.store.commitTransaction({
          actor: 'UserCard',
          intentSummary: `${isSup ? 'Unsuppress' : 'Suppress'} Feature #${node.id}`,
          ops: [{ op: 'SetSuppressedOp', featureId: node.id, beforeSuppressed: isSup, afterSuppressed: !isSup }],
        });

      const delBtn = document.createElement('button');
      delBtn.className = 'tc-hud-btn';
      delBtn.style.color = '#f87171';
      delBtn.setAttribute('data-testid', `ctx-delete-${node.id}`);
      delBtn.textContent = '🗑 Delete Feature';
      delBtn.onclick = () =>
        void this.store.commitTransaction({
          actor: 'UserCard',
          intentSummary: `Delete Feature #${node.id}`,
          ops: [{ op: 'DeleteFeatureOp', featureIds: [node.id] }],
        });

      this.contextMenu.append(editBtn, supBtn, delBtn);
    } else if (node.type.startsWith('tube.') && node.handle) {
      const isHidden = this.store.hiddenHandles.value.has(node.handle);
      const visBtn = document.createElement('button');
      visBtn.className = 'tc-hud-btn';
      visBtn.setAttribute('data-testid', `ctx-toggle-vis-${node.handle}`);
      visBtn.textContent = isHidden ? `👁 Show ${node.handle}` : `🚫 Hide ${node.handle}`;
      visBtn.onclick = () => this.store.toggleEntityHidden(node.handle!);
      this.contextMenu.appendChild(visBtn);
    }

    if (this.contextMenu.childElementCount > 0) {
      this.contextMenu.style.left = `${Math.min(clientX, window.innerWidth - 170)}px`;
      this.contextMenu.style.top = `${Math.max(20, clientY - 90)}px`;
      this.contextMenu.style.display = 'flex';
    }
  }

  mountCopilotModeStrip(el: HTMLElement): void {
    this.copilotModeStripSlot.replaceChildren(el);
  }

  private renderPromptBar(): void {
    this.promptTextSpan.textContent = this.store.fsm.guidedPrompt.value;
    this.stateHashSpan.textContent = `Hash: ${this.store.stateHash.value || '—'}`;
  }
}
