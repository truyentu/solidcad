// apps/web-lite/src/ui/CopilotCtrlKPalette.ts
// Top-Center Ctrl+K BYOK Spatial AI Co-Pilot Command Palette, Live Loop Trace & Code/Ortho Inspector (<= 450 lines).

import type { CopilotController } from '../copilot/CopilotController';
import { getProviderKindOptions } from '../copilot/CopilotController';
import type { ProviderKind } from '../copilot/CopilotTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { CopilotVaultSettingsDrawer } from './CopilotVaultSettingsDrawer';

const PRESET_CHIPS: readonly { readonly label: string; readonly testId: string; readonly prompt: string }[] = [
  { label: '+ Bolted Flange 10mm', testId: 'preset-bolted-flange', prompt: 'Create a 120x80 mm bolted flange bracket 10 mm thick with 4 M10 corner holes' },
  { label: '+ Slotted Bracket', testId: 'preset-slotted-bracket', prompt: 'Create a 6 mm slotted mounting bracket plate with centered adjustment slot' },
  { label: '+ Roll Cage ID Notch', testId: 'preset-roll-cage', prompt: 'Create a roll cage main hoop bent tube with cross brace, Laser InnerDiameter notch, and corner gusset' },
];

export class CopilotCtrlKPalette {
  readonly root = document.createElement('section');
  readonly settingsDrawer: CopilotVaultSettingsDrawer;
  private readonly contextChip = document.createElement('span');
  private readonly providerSelect = document.createElement('select');
  private readonly settingsBtn = document.createElement('button');
  private readonly promptInput = document.createElement('input');
  private readonly runBtn = document.createElement('button');
  private readonly traceBox = document.createElement('div');
  private readonly corsBox = document.createElement('div');
  private readonly inspectorBox = document.createElement('div');
  private readonly codePre = document.createElement('pre');
  private readonly orthoImg = document.createElement('img');
  private readonly toggleInspectorBtn = document.createElement('button');

  private opened = false;
  private inspectorOpen = false;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly copilot: CopilotController
  ) {
    this.root.className = 'tc-copilot-palette';
    this.root.setAttribute('data-testid', 'copilot-ctrlk-palette');
    this.settingsDrawer = new CopilotVaultSettingsDrawer(copilot);
    this.buildDom();
    this.bindSignals();
    this.syncFromState();
  }

  get isOpen(): boolean {
    return this.opened;
  }

  open(showInspector = false): void {
    this.opened = true;
    this.root.classList.add('open');
    if (showInspector) {
      this.inspectorOpen = true;
      this.inspectorBox.classList.add('open');
    }
    if (this.copilot.vault.isVaultLocked && this.copilot.vault.storageMode === 'encrypted-passphrase') {
      this.settingsDrawer.setOpen(true);
    }
    if (this.store.copilotLevel.value !== 'L3_Agent') {
      this.store.copilotLevel.value = 'L3_Agent';
      this.copilot.evaluateSilentAssist();
    }
    this.syncFromState();
    globalThis.setTimeout(() => this.promptInput.focus(), 10);
  }

  close(): void {
    this.opened = false;
    this.root.classList.remove('open');
  }

  private buildDom(): void {
    const hdr = document.createElement('div');
    hdr.className = 'tc-cp-header';
    const title = document.createElement('span');
    title.className = 'tc-cp-title';
    title.textContent = '✦ Spatial AI Co-Pilot (Ctrl+K)';

    this.contextChip.className = 'tc-cp-context-chip';
    this.contextChip.setAttribute('data-testid', 'copilot-context-chip');

    const actions = document.createElement('div');
    actions.className = 'tc-cp-header-actions';

    this.providerSelect.className = 'tc-cp-select';
    this.providerSelect.setAttribute('data-testid', 'select-copilot-provider');
    for (const opt of getProviderKindOptions()) {
      const o = document.createElement('option');
      o.value = opt.id;
      o.textContent = opt.label;
      this.providerSelect.appendChild(o);
    }
    this.providerSelect.onchange = () => {
      const next = this.providerSelect.value as ProviderKind;
      this.copilot.updateConfig({ providerKind: next });
      if (next !== 'mock-deterministic' && !this.copilot.vault.hasApiKey(next)) {
        this.settingsDrawer.setOpen(true);
      }
      this.syncFromState();
    };

    this.settingsBtn.type = 'button';
    this.settingsBtn.className = 'tc-ghost-btn';
    this.settingsBtn.textContent = '⚙ Key & Options';
    this.settingsBtn.setAttribute('data-testid', 'btn-copilot-settings');
    this.settingsBtn.onclick = () => this.settingsDrawer.toggleOpen();

    const closeBtn = document.createElement('button');
    closeBtn.type = 'button';
    closeBtn.className = 'tc-ghost-btn';
    closeBtn.textContent = '✕';
    closeBtn.setAttribute('data-testid', 'btn-copilot-close');
    closeBtn.onclick = () => {
      if (this.store.copilotBusy.value) this.copilot.cancelActiveRun();
      this.close();
    };

    actions.append(this.providerSelect, this.settingsBtn, closeBtn);
    hdr.append(title, this.contextChip, actions);

    const promptRow = document.createElement('div');
    promptRow.className = 'tc-cp-prompt-row';
    this.promptInput.type = 'text';
    this.promptInput.className = 'tc-cp-input tc-cp-prompt-input';
    this.promptInput.placeholder = 'Describe CAD bracket, hole pattern, or roll cage notch (Enter to generate)...';
    this.promptInput.setAttribute('data-testid', 'input-copilot-prompt');
    this.promptInput.addEventListener('keydown', (ev) => {
      if (ev.key === 'Enter') {
        ev.preventDefault();
        ev.stopPropagation();
        if (!this.store.copilotBusy.value) void this.triggerGenerate();
      }
    });

    this.runBtn.type = 'button';
    this.runBtn.className = 'tc-cp-run-btn';
    this.runBtn.setAttribute('data-testid', 'btn-copilot-generate');
    this.runBtn.onclick = () => {
      if (this.store.copilotBusy.value) this.copilot.cancelActiveRun();
      else void this.triggerGenerate();
    };
    promptRow.append(this.promptInput, this.runBtn);

    const presetRow = document.createElement('div');
    presetRow.className = 'tc-cp-presets';
    for (const p of PRESET_CHIPS) {
      const chip = document.createElement('button');
      chip.type = 'button';
      chip.className = 'tc-cp-preset-chip';
      chip.textContent = p.label;
      chip.setAttribute('data-testid', p.testId);
      chip.onclick = () => {
        this.promptInput.value = p.prompt;
        void this.triggerGenerate();
      };
      presetRow.appendChild(chip);
    }

    this.traceBox.className = 'tc-cp-trace';
    this.traceBox.style.display = 'none';
    this.traceBox.setAttribute('data-testid', 'copilot-loop-trace');

    this.corsBox.className = 'tc-cp-cors-box';
    this.corsBox.style.display = 'none';
    this.corsBox.setAttribute('data-testid', 'copilot-cors-help');

    this.toggleInspectorBtn.type = 'button';
    this.toggleInspectorBtn.className = 'tc-ghost-btn';
    this.toggleInspectorBtn.style.alignSelf = 'flex-start';
    this.toggleInspectorBtn.style.display = 'none';
    this.toggleInspectorBtn.setAttribute('data-testid', 'btn-copilot-toggle-inspector');
    this.toggleInspectorBtn.textContent = '🔍 View TubeScript & 2×2 Ortho SoM PNG';
    this.toggleInspectorBtn.onclick = () => {
      this.inspectorOpen = !this.inspectorOpen;
      this.inspectorBox.classList.toggle('open', this.inspectorOpen);
    };

    this.inspectorBox.className = 'tc-cp-inspector';
    this.inspectorBox.setAttribute('data-testid', 'copilot-inspector-panel');
    this.codePre.className = 'tc-cp-code-pre';
    this.codePre.setAttribute('data-testid', 'copilot-tubescript-code');
    this.orthoImg.className = 'tc-cp-ortho-img';
    this.orthoImg.alt = 'CpuOrthoIdShader 2x2 Orthographic Set-of-Mark Render';
    this.orthoImg.setAttribute('data-testid', 'copilot-ortho-preview-img');
    this.orthoImg.style.display = 'none';
    this.inspectorBox.append(this.codePre, this.orthoImg);

    this.root.append(
      hdr,
      this.settingsDrawer.root,
      promptRow,
      presetRow,
      this.traceBox,
      this.corsBox,
      this.toggleInspectorBtn,
      this.inspectorBox
    );
  }

  private bindSignals(): void {
    this.store.snapshot.subscribe(() => this.syncContextChip());
    this.store.selectedEntity.subscribe(() => this.syncContextChip());
    this.store.copilotBusy.subscribe(() => this.syncBusyState());
    this.copilot.config.subscribe(() => this.syncFromState());
    this.copilot.vaultRevision.subscribe(() => this.settingsDrawer.sync());
    this.copilot.roundEvents.subscribe(() => this.syncTraceAndInspector());
    this.copilot.lastRunResult.subscribe(() => this.syncTraceAndInspector());
    this.store.activeCopilotGhost.subscribe(() => this.syncTraceAndInspector());
  }

  private syncFromState(): void {
    this.providerSelect.value = this.copilot.config.value.providerKind;
    this.settingsDrawer.sync();
    this.syncContextChip();
    this.syncBusyState();
    this.syncTraceAndInspector();
  }

  private syncContextChip(): void {
    const snap = this.store.snapshot.value;
    const sel = this.store.selectedEntity.value;
    const bodies = snap?.parametricDag.activeBodies.filter((b) => !b.isTubeMember).length ?? 0;
    const tubes = snap?.parametricDag.activeBodies.filter((b) => b.isTubeMember).length ?? 0;
    const parts: string[] = [];
    if (sel) parts.push(`Selected: ${sel.handle}`);
    if (snap?.globalAndScan.scanLoaded) parts.push('STL Active');
    parts.push(`${bodies} Bodies`, `${tubes} Tubes`);
    this.contextChip.textContent = parts.join(' · ');
  }

  private syncBusyState(): void {
    const busy = this.store.copilotBusy.value;
    this.runBtn.textContent = busy ? '✕ Cancel' : 'Generate Ghost';
    this.runBtn.classList.toggle('cancel', busy);
    this.promptInput.disabled = busy;
  }

  private syncTraceAndInspector(): void {
    const events = this.copilot.roundEvents.value;
    const res = this.copilot.lastRunResult.value;
    const ghost = this.store.activeCopilotGhost.value;

    if (events.length > 0) {
      this.traceBox.style.display = 'block';
      this.traceBox.textContent = events.map((e) => `• ${e.message}`).join('\n');
      this.traceBox.scrollTop = this.traceBox.scrollHeight;
    } else {
      this.traceBox.style.display = 'none';
    }

    if (res?.corsHelpCommand) {
      this.corsBox.style.display = 'flex';
      this.corsBox.innerHTML = '';
      const hdr = document.createElement('div');
      hdr.style.fontWeight = '700';
      hdr.textContent = '⚠ Local Ollama / LM Studio CORS or Connection Blocked — Run in PowerShell:';
      const cmd = document.createElement('code');
      cmd.textContent = res.corsHelpCommand;
      const copyBtn = document.createElement('button');
      copyBtn.type = 'button';
      copyBtn.className = 'tc-ghost-btn';
      copyBtn.style.alignSelf = 'flex-start';
      copyBtn.textContent = '📋 Copy OLLAMA_ORIGINS Command';
      copyBtn.onclick = () => void navigator.clipboard?.writeText(res.corsHelpCommand!);
      this.corsBox.append(hdr, cmd, copyBtn);
    } else {
      this.corsBox.style.display = 'none';
    }

    const scriptText = ghost?.tubeScript || res?.bestTubeScript || '';
    const pngB64 = ghost?.orthoPngBase64 || res?.orthoPngBase64 || '';
    if (scriptText || pngB64) {
      this.toggleInspectorBtn.style.display = 'inline-block';
      this.codePre.textContent = scriptText || '# (No TubeScript recorded)';
      if (pngB64) {
        this.orthoImg.src = `data:image/png;base64,${pngB64}`;
        this.orthoImg.style.display = 'block';
      } else {
        this.orthoImg.style.display = 'none';
      }
    } else {
      this.toggleInspectorBtn.style.display = 'none';
      this.inspectorBox.classList.remove('open');
    }
  }

  private async triggerGenerate(): Promise<void> {
    const text = this.promptInput.value.trim();
    if (!text) return;
    const out = await this.copilot.submitCtrlKPrompt(text);
    if (out.passed && !out.cancelled && this.store.activeCopilotGhost.value) {
      this.close();
      if (document.activeElement instanceof HTMLElement) {
        document.activeElement.blur();
      }
    }
  }
}
