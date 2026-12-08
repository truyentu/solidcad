// apps/web-lite/src/ui/CopilotCtrlKPalette.ts
// Top-Center Ctrl+K BYOK Spatial AI Co-Pilot Command Palette, Live Loop Trace & Code/Ortho Inspector (<= 450 lines).

import { buildCopilotLiveContext, extractCopilotContextSource } from '../copilot/CopilotContextBuilder';
import type { CopilotController } from '../copilot/CopilotController';
import { getProviderKindOptions } from '../copilot/CopilotController';
import type { CopilotTaskSpec, ProviderKind } from '../copilot/CopilotTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { CopilotSelfMeasurePanel } from './CopilotSelfMeasurePanel';
import { CopilotVaultSettingsDrawer } from './CopilotVaultSettingsDrawer';

interface PresetChipSpec {
  readonly label: string;
  readonly testId: string;
  readonly prompt: string;
  readonly tier?: 'SM' | 'SF';
  readonly domainClass?: string;
}

const PRESET_CHIPS: readonly PresetChipSpec[] = [
  { label: '+ Bolted Flange 10mm', testId: 'preset-bolted-flange', prompt: 'Create a 120x80 mm bolted flange bracket 10 mm thick with 4 M10 corner holes' },
  { label: '+ Slotted Bracket', testId: 'preset-slotted-bracket', prompt: 'Create a 6 mm slotted mounting bracket plate with centered adjustment slot' },
  { label: '+ Roll Cage ID Notch', testId: 'preset-roll-cage', prompt: 'Create a roll cage main hoop bent tube with cross brace, Laser InnerDiameter notch, and corner gusset' },
  {
    label: '+ Sheet U-Channel + Etch',
    testId: 'preset-sheet-uchannel',
    prompt: 'Create a Sheet Metal U-channel bracket (SS400-2.0-V16) with 90 deg edge flanges, safe normal cut hole, and laser etch marking',
    tier: 'SM',
    domainClass: 'domain-sm',
  },
  {
    label: '+ Sheet Hem & DFM Safe',
    testId: 'preset-sheet-hem',
    prompt: 'Create a DFM-safe Sheet Metal flange panel with open safety hem (SS400-2.0-V16), corner relief, and centered mounting holes',
    tier: 'SM',
    domainClass: 'domain-sm',
  },
  {
    label: '+ Sub-D Fairing + Thicken',
    testId: 'preset-surface-fairing',
    prompt: 'Create a Sub-D curved fairing bodywork panel with boundary creases and 2.5 mm inward diagnostic thicken',
    tier: 'SF',
    domainClass: 'domain-sf',
  },
  {
    label: '+ Wave 2 PowerShell + 3D Curve Sweep',
    testId: 'preset-surface-wave2',
    prompt: 'Create a Wave 2 Sub-D fairing with parametric dimensions, Multi-Res LOD L1, Power Shell 5.0 variable thickness + pierced face, and 3D Curve Sweep',
    tier: 'SF',
    domainClass: 'domain-sf',
  },
];

export class CopilotCtrlKPalette {
  readonly root = document.createElement('section');
  readonly settingsDrawer: CopilotVaultSettingsDrawer;
  readonly selfMeasurePanel: CopilotSelfMeasurePanel;
  private readonly contextChip = document.createElement('span');
  private readonly providerSelect = document.createElement('select');
  private readonly settingsBtn = document.createElement('button');
  private readonly promptInput = document.createElement('input');
  private readonly runBtn = document.createElement('button');
  private readonly presetChips: HTMLButtonElement[] = [];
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
    this.selfMeasurePanel = new CopilotSelfMeasurePanel(store);
    this.buildDom();
    this.bindSignals();
    this.syncFromState();
  }

  get isOpen(): boolean {
    return this.opened;
  }

  open(showInspector = false): void {
    this.opened = true;
    this.store.domainUi.copilotPaletteOpen.value = true;
    this.store.domainUi.closeBendTableDrawer();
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
    globalThis.setTimeout(() => { if (this.opened) this.promptInput.focus(); }, 10);
  }

  close(): void {
    this.opened = false;
    this.store.domainUi.copilotPaletteOpen.value = false;
    this.root.classList.remove('open');
    this.settingsDrawer.cancelConnectionProbe(false);
    if (document.activeElement instanceof HTMLElement && this.root.contains(document.activeElement)) {
      document.activeElement.blur();
    }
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
    hdr.append(title, actions);

    const ctxRow = document.createElement('div');
    ctxRow.className = 'tc-cp-context-row';
    ctxRow.appendChild(this.contextChip);

    const promptRow = document.createElement('div');
    promptRow.className = 'tc-cp-prompt-row';
    this.promptInput.type = 'text';
    this.promptInput.className = 'tc-cp-input tc-cp-prompt-input';
    this.promptInput.placeholder = 'Describe CAD bracket, Sheet Metal, Sub-D Wave 2, or roll cage (Enter)...';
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
      chip.className = `tc-cp-preset-chip${p.domainClass ? ` ${p.domainClass}` : ''}`;
      chip.textContent = p.label;
      chip.setAttribute('data-testid', p.testId);
      chip.onclick = () => {
        if (this.store.copilotBusy.value) return;
        this.promptInput.value = p.prompt;
        void this.triggerGenerate({
          ...(p.tier ? { tier: p.tier } : {}),
          focus_handles: undefined,
          active_user_selection: [],
        });
      };
      this.presetChips.push(chip);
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
    this.toggleInspectorBtn.setAttribute('data-testid', 'btn-copilot-toggle-inspector');
    this.toggleInspectorBtn.textContent = '🔍 Inspector · Live Diagnostics & Self-Measure';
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
    this.inspectorBox.append(this.selfMeasurePanel.root, this.codePre, this.orthoImg);

    this.root.append(
      hdr,
      ctxRow,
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
    const syncCtx = () => this.syncContextChip();
    const syncLayout = () => this.syncResponsiveLayout();
    this.store.snapshot.subscribe(syncCtx);
    this.store.latestTcms.subscribe(syncCtx);
    this.store.selectedEntity.subscribe(syncCtx);
    this.store.fsm.activeTab.subscribe(syncCtx);
    this.store.fsm.mode.subscribe(() => { syncCtx(); syncLayout(); });
    this.store.activeCard.subscribe(syncLayout);
    this.store.domainUi.activeSubDFeatureId.subscribe(syncCtx);
    this.store.domainUi.activeSubDLodLevel.subscribe(syncCtx);
    this.store.domainUi.subdCageSelection.subscribe(syncCtx);
    this.store.domainUi.sheetFoldSim.subscribe(syncCtx);
    this.store.domainUi.bendTableDrawerOpen.subscribe((open) => {
      if (open && this.opened) this.close();
    });
    this.store.copilotBusy.subscribe(() => this.syncBusyState());
    this.copilot.config.subscribe(() => this.syncFromState());
    this.copilot.vaultRevision.subscribe(() => this.settingsDrawer.sync());
    this.copilot.roundEvents.subscribe(() => this.syncTraceAndInspector());
    this.copilot.lastRunResult.subscribe(() => this.syncTraceAndInspector());
    this.store.activeCopilotGhost.subscribe(() => this.syncTraceAndInspector());
  }

  private syncResponsiveLayout(): void {
    const hasCard = this.store.activeCard.value !== null;
    const hasTriad = !hasCard && this.store.fsm.mode.value === 'SubDEditMode';
    this.root.classList.toggle('with-command-card', hasCard);
    this.root.classList.toggle('with-triad', hasTriad);
  }

  private syncFromState(): void {
    this.providerSelect.value = this.copilot.config.value.providerKind;
    this.settingsDrawer.sync();
    this.syncResponsiveLayout();
    this.syncContextChip();
    this.syncBusyState();
    this.syncTraceAndInspector();
  }

  private syncContextChip(): void {
    const info = buildCopilotLiveContext(extractCopilotContextSource(this.store));
    this.contextChip.textContent = info.chipText;
    this.contextChip.title = info.chipTitle;
  }

  private syncBusyState(): void {
    const busy = this.store.copilotBusy.value;
    this.runBtn.textContent = busy ? '⏳ Verifying… (Cancel)' : 'Generate Ghost';
    this.runBtn.classList.toggle('cancel', busy);
    this.promptInput.disabled = busy;
    for (const chip of this.presetChips) chip.disabled = busy;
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
    const obs = ghost ? ghost.measureObservations : res?.measureObservations;
    this.selfMeasurePanel.setAiObservations(obs);

    this.toggleInspectorBtn.style.display = 'inline-block';
    const obsSuffix = obs && obs.length > 0 ? ` · ${obs.length} Obs` : '';
    this.toggleInspectorBtn.textContent =
      scriptText || pngB64
        ? `🔍 Inspector · TubeScript, Self-Measure${obsSuffix} & Ortho PNG`
        : `🔍 Inspector · Live Diagnostics & Self-Measure${obsSuffix}`;

    if (scriptText) {
      this.codePre.style.display = 'block';
      this.codePre.textContent = scriptText;
    } else {
      this.codePre.style.display = 'none';
      this.codePre.textContent = '';
    }
    if (pngB64) {
      this.orthoImg.src = `data:image/png;base64,${pngB64}`;
      this.orthoImg.style.display = 'block';
    } else {
      this.orthoImg.style.display = 'none';
    }
    this.inspectorBox.classList.toggle('open', this.inspectorOpen);
  }

  private async triggerGenerate(overrideSpec?: Partial<CopilotTaskSpec>): Promise<void> {
    const text = this.promptInput.value.trim();
    if (!text) return;
    const out = await this.copilot.submitCtrlKPrompt(text, overrideSpec);
    if (out.passed && !out.cancelled && this.store.activeCopilotGhost.value) {
      this.close();
      if (document.activeElement instanceof HTMLElement) {
        document.activeElement.blur();
      }
    }
  }
}
