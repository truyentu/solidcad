// apps/web-lite/src/ui/CopilotVaultSettingsDrawer.ts
// Collapsible BYOK Model, Base URL, API Key, WebCrypto Vault & VQA Options Drawer for CopilotCtrlKPalette (<= 450 lines).

import { probeByokProviderConnection } from '../copilot/ByokConnectionProbe';
import type { CopilotController } from '../copilot/CopilotController';
import { validateProviderBaseUrl } from '../copilot/ByokHttpTransport';
import { redactApiKey } from '../copilot/ByokKeyVault';
import type { ProviderKind, VaultStorageMode } from '../copilot/CopilotTypes';

export class CopilotVaultSettingsDrawer {
  readonly root = document.createElement('div');
  private readonly modelInput = document.createElement('input');
  private readonly baseUrlInput = document.createElement('input');
  private readonly apiKeyInput = document.createElement('input');
  private readonly storageModeSelect = document.createElement('select');
  private readonly passphraseInput = document.createElement('input');
  private readonly vaultActionBtn = document.createElement('button');
  private readonly forgetKeyBtn = document.createElement('button');
  private readonly vaultStatusSpan = document.createElement('span');
  private readonly testConnBtn = document.createElement('button');
  private readonly testConnStatusEl = document.createElement('div');
  private readonly visualQaCheckbox = document.createElement('input');
  private readonly vlmQaCheckbox = document.createElement('input');
  private readonly bestOf2Checkbox = document.createElement('input');

  private opened = false;
  private pendingStorageMode: VaultStorageMode | null = null;
  private probeAbort: AbortController | null = null;
  private probeGen = 0;
  private lastProviderKind: ProviderKind;

  constructor(private readonly copilot: CopilotController) {
    this.lastProviderKind = copilot.config.value.providerKind;
    this.root.className = 'tc-cp-settings-drawer';
    this.root.setAttribute('data-testid', 'copilot-settings-drawer');
    this.buildDom();
  }

  cancelConnectionProbe(clearStatus = false): void {
    this.probeGen++;
    if (this.probeAbort) {
      this.probeAbort.abort();
      this.probeAbort = null;
    }
    this.testConnBtn.disabled = false;
    this.testConnBtn.textContent = '🔌 Test Connection';
    if (clearStatus) {
      this.testConnStatusEl.textContent = '';
      this.testConnStatusEl.className = 'tc-cp-probe-status';
    }
  }

  setOpen(open: boolean): void {
    this.opened = open;
    if (!open) {
      this.apiKeyInput.type = 'password';
      this.cancelConnectionProbe(false);
    }
    this.sync();
  }

  toggleOpen(): void {
    this.opened = !this.opened;
    if (!this.opened) {
      this.apiKeyInput.type = 'password';
      this.cancelConnectionProbe(false);
    }
    this.sync();
  }

  private redactUiText(text: string): string {
    return redactApiKey(text, [...this.copilot.vault.getAllActiveKeyValues(), this.apiKeyInput.value]);
  }

  private buildDom(): void {
    const grid = document.createElement('div');
    grid.className = 'tc-cp-grid';

    const modelWrap = document.createElement('label');
    modelWrap.className = 'tc-cp-field';
    modelWrap.textContent = 'Model ID';
    this.modelInput.className = 'tc-cp-input';
    this.modelInput.setAttribute('data-testid', 'input-copilot-model');
    this.modelInput.onchange = () => this.copilot.updateConfig({ modelId: this.modelInput.value.trim() });
    modelWrap.appendChild(this.modelInput);

    const urlWrap = document.createElement('label');
    urlWrap.className = 'tc-cp-field';
    urlWrap.textContent = 'Endpoint Base URL (Direct Browser BYOK)';
    this.baseUrlInput.className = 'tc-cp-input';
    this.baseUrlInput.setAttribute('data-testid', 'input-copilot-base-url');
    this.baseUrlInput.onchange = () => {
      this.cancelConnectionProbe(true);
      this.copilot.updateConfig({ baseUrl: this.baseUrlInput.value.trim() });
    };
    urlWrap.appendChild(this.baseUrlInput);

    const keyWrap = document.createElement('label');
    keyWrap.className = 'tc-cp-field';
    keyWrap.textContent = 'API Key (Zero-Backend · Never Sent to TubeCAD)';
    const keyRow = document.createElement('div');
    keyRow.className = 'tc-cp-row-inline';
    this.apiKeyInput.type = 'password';
    this.apiKeyInput.className = 'tc-cp-input';
    this.apiKeyInput.style.flex = '1';
    this.apiKeyInput.placeholder = 'Paste BYOK API key...';
    this.apiKeyInput.setAttribute('data-testid', 'input-copilot-api-key');
    this.apiKeyInput.oninput = () => {
      this.copilot.setApiKeyForCurrentProvider(this.apiKeyInput.value);
      this.updateVaultStatus();
    };
    this.apiKeyInput.onchange = () => {
      this.copilot.setApiKeyForCurrentProvider(this.apiKeyInput.value);
      if (this.storageModeSelect.value === 'device-bound-idb' && this.copilot.vault.webCryptoAvailable) {
        void this.copilot.vault.saveDeviceBoundVault()
          .then(() => {
            this.apiKeyInput.value = '';
            this.copilot.notifyVaultChanged();
            this.syncControlsVisibility(true);
            this.vaultStatusSpan.textContent = '✓ Key saved (device-bound-idb)';
          })
          .catch((e) => { this.vaultStatusSpan.textContent = this.redactUiText(e instanceof Error ? e.message : String(e)); });
      }
    };
    const showBtn = document.createElement('button');
    showBtn.type = 'button';
    showBtn.className = 'tc-ghost-btn';
    showBtn.textContent = '👁';
    showBtn.onclick = () => {
      this.apiKeyInput.type = this.apiKeyInput.type === 'password' ? 'text' : 'password';
    };
    keyRow.append(this.apiKeyInput, showBtn);
    keyWrap.appendChild(keyRow);

    const vaultWrap = document.createElement('label');
    vaultWrap.className = 'tc-cp-field';
    vaultWrap.textContent = 'Key Storage Mode (ByokKeyVault)';
    this.storageModeSelect.className = 'tc-cp-select';
    this.storageModeSelect.setAttribute('data-testid', 'select-vault-mode');
    const modes: { id: VaultStorageMode; label: string }[] = [
      { id: 'session-only', label: 'Session-Only [Default · Tab Ephemeral]' },
      { id: 'encrypted-passphrase', label: 'Encrypted Vault (WebCrypto PBKDF2 + AES-GCM)' },
      { id: 'device-bound-idb', label: 'Device-Bound Key (Non-Extractable IndexedDB)' },
    ];
    for (const m of modes) {
      const o = document.createElement('option');
      o.value = m.id;
      o.textContent = m.label;
      if (m.id !== 'session-only' && !this.copilot.vault.webCryptoAvailable) o.disabled = true;
      this.storageModeSelect.appendChild(o);
    }
    this.storageModeSelect.onchange = () => this.onStorageModeChange();
    vaultWrap.appendChild(this.storageModeSelect);

    grid.append(modelWrap, urlWrap, keyWrap, vaultWrap);

    const vaultRow = document.createElement('div');
    vaultRow.className = 'tc-cp-row-inline';
    this.passphraseInput.type = 'password';
    this.passphraseInput.className = 'tc-cp-input';
    this.passphraseInput.placeholder = 'Vault passphrase (>= 4 chars)...';
    this.passphraseInput.setAttribute('data-testid', 'input-vault-passphrase');
    this.passphraseInput.style.display = 'none';

    this.vaultActionBtn.type = 'button';
    this.vaultActionBtn.className = 'tc-ghost-btn';
    this.vaultActionBtn.setAttribute('data-testid', 'btn-vault-action');
    this.vaultActionBtn.style.display = 'none';
    this.vaultActionBtn.onclick = () => void this.handleVaultAction();

    this.forgetKeyBtn.type = 'button';
    this.forgetKeyBtn.className = 'tc-ghost-btn reject';
    this.forgetKeyBtn.textContent = '🗑 Forget Key';
    this.forgetKeyBtn.setAttribute('data-testid', 'btn-forget-key');
    this.forgetKeyBtn.onclick = async () => {
      this.cancelConnectionProbe(true);
      await this.copilot.vault.forgetKeys();
      this.pendingStorageMode = null;
      this.apiKeyInput.value = '';
      this.passphraseInput.value = '';
      this.storageModeSelect.value = 'session-only';
      this.copilot.notifyVaultChanged();
      this.sync();
    };

    this.vaultStatusSpan.style.fontSize = '11px';
    this.vaultStatusSpan.style.color = 'var(--tc-text-muted)';
    this.vaultStatusSpan.setAttribute('data-testid', 'vault-status-text');
    vaultRow.append(this.passphraseInput, this.vaultActionBtn, this.forgetKeyBtn, this.vaultStatusSpan);

    const probeRow = document.createElement('div');
    probeRow.className = 'tc-cp-probe-row';
    this.testConnBtn.type = 'button';
    this.testConnBtn.className = 'tc-ghost-btn tc-cp-probe-btn';
    this.testConnBtn.textContent = '🔌 Test Connection';
    this.testConnBtn.setAttribute('data-testid', 'btn-copilot-test-conn');
    this.testConnBtn.onclick = () => void this.runConnectionProbe();

    this.testConnStatusEl.className = 'tc-cp-probe-status';
    this.testConnStatusEl.setAttribute('data-testid', 'copilot-test-conn-status');
    probeRow.append(this.testConnBtn, this.testConnStatusEl);

    const optRow = document.createElement('div');
    optRow.className = 'tc-cp-row-inline';
    this.visualQaCheckbox.type = 'checkbox';
    this.visualQaCheckbox.setAttribute('data-testid', 'chk-visual-qa');
    this.visualQaCheckbox.onchange = () => this.copilot.updateConfig({ enableVisualQa: this.visualQaCheckbox.checked });

    this.vlmQaCheckbox.type = 'checkbox';
    this.vlmQaCheckbox.setAttribute('data-testid', 'chk-vlm-vision-qa');
    this.vlmQaCheckbox.onchange = () => this.copilot.updateConfig({ enableVlmVisionQa: this.vlmQaCheckbox.checked });

    this.bestOf2Checkbox.type = 'checkbox';
    this.bestOf2Checkbox.setAttribute('data-testid', 'chk-best-of-2');
    this.bestOf2Checkbox.onchange = () => this.copilot.updateConfig({ bestOfN: this.bestOf2Checkbox.checked ? 2 : 1 });

    const mkChk = (el: HTMLInputElement, txt: string) => {
      const l = document.createElement('label');
      l.className = 'tc-cp-row-inline';
      l.style.fontSize = '11px';
      l.append(el, document.createTextNode(txt));
      return l;
    };
    optRow.append(
      mkChk(this.visualQaCheckbox, 'Visual QA (2×2 Ortho SoM + HLR)'),
      mkChk(this.vlmQaCheckbox, 'Multimodal VLM Vision QA'),
      mkChk(this.bestOf2Checkbox, 'Best-of-2')
    );

    this.root.append(grid, vaultRow, probeRow, optRow);
  }

  private async runConnectionProbe(): Promise<void> {
    this.cancelConnectionProbe(false);
    const gen = this.probeGen;
    const ac = new AbortController();
    this.probeAbort = ac;
    this.testConnBtn.disabled = true;
    this.testConnBtn.textContent = '⏳ Testing...';
    this.testConnStatusEl.className = 'tc-cp-probe-status pending';
    this.testConnStatusEl.textContent = 'Probing provider endpoint...';

    const cfg = this.copilot.config.value;
    const typedUrl = this.baseUrlInput.value.trim();
    const typedModel = this.modelInput.value.trim();
    const apiKey = this.copilot.vault.getApiKey(cfg.providerKind);
    const activeKeys = [...this.copilot.vault.getAllActiveKeyValues(), apiKey, this.apiKeyInput.value];

    try {
      const res = await probeByokProviderConnection(
        {
          providerKind: cfg.providerKind,
          modelId: typedModel || cfg.modelId,
          baseUrl: typedUrl || cfg.baseUrl,
          apiKey,
        },
        { signal: ac.signal, activeKeys, timeoutMs: 8000 }
      );
      if (gen !== this.probeGen || res.aborted) return;
      const parts = [res.message];
      if (res.warning) parts.push(`⚠ ${res.warning}`);
      if (res.corsHelpCommand) parts.push(`CORS: ${res.corsHelpCommand}`);
      this.testConnStatusEl.className = `tc-cp-probe-status ${res.ok ? 'ok' : 'err'}`;
      this.testConnStatusEl.textContent = redactApiKey(parts.join(' · '), activeKeys);
    } catch (err) {
      if (gen !== this.probeGen || ac.signal.aborted) return;
      const safeErr = redactApiKey(err instanceof Error ? err.message : String(err), activeKeys);
      this.testConnStatusEl.className = 'tc-cp-probe-status err';
      this.testConnStatusEl.textContent = `✕ ${safeErr}`;
    } finally {
      if (gen === this.probeGen) {
        this.probeAbort = null;
        this.testConnBtn.disabled = false;
        this.testConnBtn.textContent = '🔌 Test Connection';
      }
    }
  }

  private onStorageModeChange(): void {
    const mode = this.storageModeSelect.value as VaultStorageMode;
    if (mode === 'session-only') {
      this.pendingStorageMode = null;
      this.copilot.vault.setSessionOnlyMode();
      this.copilot.notifyVaultChanged();
    } else if (mode === 'device-bound-idb') {
      this.pendingStorageMode = null;
      void this.copilot.vault.saveDeviceBoundVault()
        .then(() => {
          this.apiKeyInput.value = '';
          this.copilot.notifyVaultChanged();
          this.syncControlsVisibility(true);
          this.vaultStatusSpan.textContent = '✓ Saved Device-Bound IndexedDB Vault (device-bound-idb)';
        })
        .catch((e) => { this.vaultStatusSpan.textContent = this.redactUiText(e instanceof Error ? e.message : String(e)); });
    } else {
      this.pendingStorageMode = mode;
    }
    this.syncControlsVisibility();
  }

  private async handleVaultAction(): Promise<void> {
    const mode = this.storageModeSelect.value as VaultStorageMode;
    if (mode === 'device-bound-idb' && !(this.copilot.vault.isVaultLocked && this.copilot.vault.storageMode === 'encrypted-passphrase')) {
      try {
        await this.copilot.vault.saveDeviceBoundVault();
        this.pendingStorageMode = null;
        this.apiKeyInput.value = '';
        this.copilot.notifyVaultChanged();
        this.syncControlsVisibility(true);
        this.vaultStatusSpan.textContent = '✓ Saved Device-Bound IndexedDB Vault (device-bound-idb)';
      } catch (err) {
        this.syncControlsVisibility(true);
        this.vaultStatusSpan.textContent = this.redactUiText(err instanceof Error ? err.message : String(err));
      }
      return;
    }
    const pass = this.passphraseInput.value;
    if (this.copilot.vault.isVaultLocked) {
      const ok = await this.copilot.vault.unlockWithPassphrase(pass);
      if (ok) { this.pendingStorageMode = null; this.apiKeyInput.value = ''; this.passphraseInput.value = ''; }
      this.copilot.notifyVaultChanged();
      this.syncControlsVisibility(true);
      this.vaultStatusSpan.textContent = ok ? '✓ Vault unlocked in RAM (encrypted-passphrase)' : '✕ Wrong passphrase';
      return;
    }
    try {
      await this.copilot.vault.saveEncryptedWithPassphrase(pass);
      this.pendingStorageMode = null;
      this.apiKeyInput.value = '';
      this.passphraseInput.value = '';
      this.copilot.notifyVaultChanged();
      this.syncControlsVisibility(true);
      this.vaultStatusSpan.textContent = '✓ Saved AES-GCM Encrypted Vault';
    } catch (err) {
      this.syncControlsVisibility(true);
      this.vaultStatusSpan.textContent = this.redactUiText(err instanceof Error ? err.message : String(err));
    }
  }

  sync(): void {
    const c = this.copilot.config.value;
    if (c.providerKind !== this.lastProviderKind) {
      this.lastProviderKind = c.providerKind;
      this.apiKeyInput.value = '';
      this.apiKeyInput.type = 'password';
      this.cancelConnectionProbe(true);
    }
    this.modelInput.value = c.modelId;
    this.baseUrlInput.value = c.baseUrl;
    const hasKey = this.copilot.vault.hasApiKey(c.providerKind);
    this.apiKeyInput.placeholder = hasKey ? '•••••••• (Key loaded in Vault)' : 'Paste BYOK API key...';
    this.visualQaCheckbox.checked = c.enableVisualQa;
    this.vlmQaCheckbox.checked = c.enableVlmVisionQa;
    this.bestOf2Checkbox.checked = c.bestOfN === 2;
    this.storageModeSelect.value = this.pendingStorageMode ?? this.copilot.vault.storageMode;
    this.syncControlsVisibility();
  }

  private syncControlsVisibility(preserveStatusText = false): void {
    this.root.classList.toggle('open', this.opened);
    const mode = this.storageModeSelect.value as VaultStorageMode;
    const isPassphraseLocked = this.copilot.vault.isVaultLocked && this.copilot.vault.storageMode === 'encrypted-passphrase';
    const needPass = mode === 'encrypted-passphrase' || isPassphraseLocked;
    this.passphraseInput.style.display = needPass ? 'inline-block' : 'none';
    this.vaultActionBtn.style.display = needPass || mode === 'device-bound-idb' ? 'inline-block' : 'none';
    this.vaultActionBtn.textContent = isPassphraseLocked
      ? '🔓 Unlock Vault'
      : mode === 'device-bound-idb'
        ? '💾 Save Device-Bound Vault'
        : '🔒 Save Encrypted Vault';
    if (!preserveStatusText) this.updateVaultStatus();
  }

  private updateVaultStatus(): void {
    const c = this.copilot.config.value;
    const hasKey = this.copilot.vault.hasApiKey(c.providerKind);
    const urlCheck = validateProviderBaseUrl(c.providerKind, c.baseUrl);
    if (!urlCheck.ok && urlCheck.error) {
      this.vaultStatusSpan.textContent = this.redactUiText(`⚠ ${urlCheck.error}`);
      return;
    }
    if (urlCheck.warning) {
      this.vaultStatusSpan.textContent = hasKey
        ? `⚠ Unencrypted LAN HTTP with API key attached — ${urlCheck.warning}`
        : `⚠ ${urlCheck.warning}`;
      return;
    }
    if (!this.copilot.vault.webCryptoAvailable) {
      this.vaultStatusSpan.textContent = 'WebCrypto unavailable (requires HTTPS or 127.0.0.1) — Session-Only active.';
      return;
    }
    if (this.copilot.vault.isVaultLocked) {
      this.vaultStatusSpan.textContent =
        this.copilot.vault.storageMode === 'device-bound-idb'
          ? '⏳ Unlocking Device-Bound IndexedDB vault...'
          : '🔒 Encrypted Vault locked — enter passphrase to unlock.';
      return;
    }
    this.vaultStatusSpan.textContent = hasKey
      ? `Key loaded (${this.copilot.vault.storageMode})`
      : `Mode: ${this.copilot.vault.storageMode}`;
  }
}
