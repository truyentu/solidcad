// apps/web-lite/tests/e2e/w3_t5_offline_abort_cors_vault.spec.ts
// W3-T5: 100% Offline PWA MockDeterministic Roll Cage Notch, AbortController Cancel,
// Ollama CORS Guidance & Real Chrome WebCrypto Vault Reload + Zero-Leakage Audit.

import http from 'node:http';
import type { AddressInfo } from 'node:net';
import net from 'node:net';
import { expect, test } from '@playwright/test';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

async function getGuaranteedClosedPort(): Promise<number> {
  const srv = net.createServer();
  await new Promise<void>((resolve) => srv.listen(0, '127.0.0.1', resolve));
  const port = (srv.address() as AddressInfo).port;
  await new Promise<void>((resolve) => srv.close(() => resolve()));
  return port;
}

async function startDelayedAndAuditMockServer(): Promise<{
  port: number;
  getLastAuthHeader: () => string;
  setDelayMs: (ms: number) => void;
  close: () => Promise<void>;
}> {
  let delayMs = 0;
  let lastAuthHeader = '';

  const server = http.createServer((req, res) => {
    res.setHeader('Access-Control-Allow-Origin', '*');
    res.setHeader('Access-Control-Allow-Methods', 'POST, OPTIONS');
    res.setHeader('Access-Control-Allow-Headers', '*');
    if (req.method === 'OPTIONS') {
      res.writeHead(204);
      res.end();
      return;
    }

    const chunks: Buffer[] = [];
    req.on('data', (c: Buffer) => chunks.push(c));
    req.on('end', () => {
      lastAuthHeader = String(req.headers.authorization ?? '');
      const body = chunks.length > 0 ? (JSON.parse(Buffer.concat(chunks).toString('utf8')) as Record<string, unknown>) : {};
      const msgs = (body.messages ?? []) as { role: string; content: unknown }[];
      const userMsg = msgs.find((m) => m.role === 'user');
      const isVqa = Array.isArray(userMsg?.content);

      const respond = () => {
        if (res.writableEnded) return;
        res.writeHead(200, { 'Content-Type': 'application/json' });
        if (isVqa) {
          res.end(JSON.stringify({
            choices: [{ message: { content: JSON.stringify({ passed: true, questions: [], feedback: '' }) } }],
            usage: { prompt_tokens: 15, completion_tokens: 10 },
          }));
          return;
        }
        res.end(JSON.stringify({
          choices: [{
            message: {
              content: "```python\nwith ws.sketch(support='XY') as sk:\n    sk.center_rect((0.0, 0.0), w=70.0, h=50.0)\nws.extrude(sk, depth=6.0, name='VaultAuditPlate')\n```",
            },
          }],
          usage: { prompt_tokens: 30, completion_tokens: 20 },
        }));
      };

      if (delayMs > 0 && !isVqa) {
        const timer = setTimeout(respond, delayMs);
        req.on('close', () => clearTimeout(timer));
      } else {
        respond();
      }
    });
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;
  return {
    port,
    getLastAuthHeader: () => lastAuthHeader,
    setDelayMs: (ms: number) => { delayMs = ms; },
    close: () => new Promise<void>((resolve) => server.close(() => resolve())),
  };
}

test('W3-T5: 100% Offline PWA Roll Cage Notch + AbortController Cancel + Ollama CORS Diagnostics + WebCrypto Vault Zero-Leakage', async ({ context, page }) => {
  const mock = await startDelayedAndAuditMockServer();
  const closedPort = await getGuaranteedClosedPort();

  try {
    // 1. Online initial boot + SW activation so PWA works 100% offline
    await waitForTubeCadBoot(page, '/?fresh=1');
    await page.evaluate(async () => {
      await navigator.serviceWorker.ready;
    });
    await page.reload();
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready));

    // =========================================================================
    // Part 1: 100% Offline PWA + MockDeterministic Roll Cage Laser ID Notch + Corner Gusset
    // =========================================================================
    await context.setOffline(true);
    try {
      await page.goto('/?fresh=1');
      await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 20000 });
      const isolated = await page.evaluate(() => window.crossOriginIsolated);
      expect(isolated).toBe(false);

      await page.keyboard.press('Control+k');
      await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
      await page.getByTestId('select-copilot-provider').selectOption('mock-deterministic');
      await page.getByTestId('preset-roll-cage').click();

      await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
      await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');

      const ghostMetrics = await page.evaluate(() => {
        const g = window.__TUBECAD__!.store.activeCopilotGhost.value!;
        return {
          pen: g.verifyReport.dfmSummary?.maxLaserInnerPenetrationMm ?? 99,
          script: g.tubeScript,
          reward: g.verifyReport.rewardTotal,
        };
      });
      expect(ghostMetrics.pen).toBeLessThanOrEqual(1e-3);
      expect(ghostMetrics.script).toContain('InnerDiameter');
      expect(ghostMetrics.script).toContain('corner_gusset');
      expect(ghostMetrics.reward).toBe(10.0);

      await page.keyboard.press('Tab');
      await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
      const commitReward = await page.evaluate(() => window.__TUBECAD__!.store.lastVerifyReport.value?.rewardTotal ?? 0);
      expect(commitReward).toBe(10.0);
    } finally {
      await context.setOffline(false);
    }

    // =========================================================================
    // Part 2: Mid-Flight Cancel (AbortController) with 5s Delayed Loopback Server
    // =========================================================================
    mock.setDelayMs(5000);
    await page.keyboard.press('Control+k');
    await page.getByTestId('select-copilot-provider').selectOption('openai');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill('sk-cancel-check-key');
    await page.getByTestId('input-copilot-prompt').fill('Delayed bracket request');
    await page.getByTestId('btn-copilot-generate').click();

    await expect(page.getByTestId('btn-copilot-generate')).toHaveText('✕ Cancel');
    await page.waitForTimeout(300);
    await page.getByTestId('btn-copilot-generate').click();

    await expect(page.getByTestId('btn-copilot-generate')).toHaveText('Generate Ghost', { timeout: 1500 });
    await page.waitForTimeout(600);
    const ghostAfterCancel = await page.evaluate(() => window.__TUBECAD__!.store.activeCopilotGhost.value);
    expect(ghostAfterCancel).toBeNull();
    mock.setDelayMs(0);

    // =========================================================================
    // Part 3: Ollama CORS / Unreachable Port Diagnostics
    // =========================================================================
    await page.getByTestId('select-copilot-provider').selectOption('ollama');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${closedPort}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-prompt').fill('Test closed Ollama port');
    await page.getByTestId('btn-copilot-generate').click();

    await expect(page.getByTestId('copilot-cors-help')).toBeVisible({ timeout: 10000 });
    await expect(page.getByTestId('copilot-cors-help')).toContainText('OLLAMA_ORIGINS');
    expect(await page.evaluate(() => window.__TUBECAD__!.ready)).toBe(true);

    // =========================================================================
    // Part 4: Real Chrome WebCrypto Vault + Reload Unlock + Zero-Leakage + Forget Key
    // =========================================================================
    await page.evaluate(() => {
      window.localStorage.clear();
      window.sessionStorage.clear();
    });
    await waitForTubeCadBoot(page, '/?fresh=1');

    const secretKey = 'sk-live-secret-audit-2026';
    await page.keyboard.press('Control+k');
    await page.getByTestId('select-copilot-provider').selectOption('openai');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill(secretKey);

    // Default Session-Only: localStorage MUST remain completely empty (length === 0)
    const lsLenSessionOnly = await page.evaluate(() => window.localStorage.length);
    expect(lsLenSessionOnly).toBe(0);

    // Switch to Encrypted Vault (Passphrase) and save via real WebCrypto PBKDF2 + AES-GCM-256
    await page.getByTestId('select-vault-mode').selectOption('encrypted-passphrase');
    await page.getByTestId('input-vault-passphrase').fill('MyShopVault!2026');
    await page.getByTestId('btn-vault-action').click();
    await expect(page.getByTestId('vault-status-text')).toContainText('Saved AES-GCM Encrypted Vault', { timeout: 10000 });

    // Zero-Leakage Audit: localStorage, sessionStorage, .tcproj v3, deep window.__TUBECAD__ walk!
    const leakAudit = await page.evaluate(async (needle) => {
      const lsDump = JSON.stringify(Object.entries(window.localStorage));
      const ssDump = JSON.stringify(Object.entries(window.sessionStorage));
      const ser = await window.__TUBECAD__!.store.router.call<{ projectJson: Record<string, unknown> }>(
        'workspace.serialize',
        { schemaVersion: 3 }
      );
      const tcprojDump = JSON.stringify(ser.result?.projectJson ?? {});

      // Deep graph walk over window.__TUBECAD__ to confirm #keys hard private field prevents leakage
      let foundInWindow = false;
      const seen = new Set<unknown>();
      const walk = (obj: unknown, depth: number): void => {
        if (foundInWindow || depth > 8 || obj === null || obj === undefined) return;
        if (typeof obj === 'string') {
          if (obj.includes(needle)) foundInWindow = true;
          return;
        }
        if (typeof obj !== 'object') return;
        if (seen.has(obj)) return;
        seen.add(obj);
        if (obj instanceof HTMLElement || obj instanceof Window || obj instanceof Document) return;
        if (Array.isArray(obj)) {
          for (const item of obj) walk(item, depth + 1);
          return;
        }
        for (const k of Object.keys(obj as Record<string, unknown>)) {
          try {
            walk((obj as Record<string, unknown>)[k], depth + 1);
          } catch {
            // ignore getter errors
          }
        }
      };
      walk(window.__TUBECAD__, 0);

      const pubCfg = window.__TUBECAD__!.getCopilotPublicConfig() as Record<string, unknown>;
      return {
        inLocalStorage: lsDump.includes(needle),
        inSessionStorage: ssDump.includes(needle),
        inTcproj: tcprojDump.includes(needle) || tcprojDump.includes('tubecad.byok'),
        inWindowDeepWalk: foundInWindow,
        pubHasApiKeyField: 'apiKey' in pubCfg,
        pubHasApiKeyBool: pubCfg.hasApiKey,
        pubStorageMode: pubCfg.storageMode,
      };
    }, secretKey);

    expect(leakAudit.inLocalStorage).toBe(false);
    expect(leakAudit.inSessionStorage).toBe(false);
    expect(leakAudit.inTcproj).toBe(false);
    expect(leakAudit.inWindowDeepWalk).toBe(false);
    expect(leakAudit.pubHasApiKeyField).toBe(false);
    expect(leakAudit.pubHasApiKeyBool).toBe(true);
    expect(leakAudit.pubStorageMode).toBe('encrypted-passphrase');

    // Reload page -> vault starts locked -> unlock with passphrase -> BYOK loopback call succeeds!
    await page.reload();
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 20000 });

    const afterReloadPub = await page.evaluate(() => window.__TUBECAD__!.getCopilotPublicConfig());
    expect(afterReloadPub.vaultLocked).toBe(true);
    expect(afterReloadPub.hasApiKey).toBe(false);

    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-settings-drawer')).toHaveClass(/open/);
    await page.getByTestId('input-vault-passphrase').fill('MyShopVault!2026');
    await page.getByTestId('btn-vault-action').click();
    await expect(page.getByTestId('vault-status-text')).toContainText('Vault unlocked', { timeout: 10000 });
    const unlockedPub = await page.evaluate(() => window.__TUBECAD__!.getCopilotPublicConfig());
    expect(unlockedPub.vaultLocked).toBe(false);
    expect(unlockedPub.hasApiKey).toBe(true);

    await page.getByTestId('input-copilot-prompt').fill('Create unlocked audit plate');
    await page.getByTestId('input-copilot-prompt').press('Enter');
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    expect(mock.getLastAuthHeader()).toBe(`Bearer ${secretKey}`);

    // Reject ghost, then click [🗑 Forget Key] -> verify key & localStorage wiped cleanly
    await page.keyboard.press('Escape');
    await page.keyboard.press('Control+k');
    const drawerOpen = await page.getByTestId('copilot-settings-drawer').evaluate((el) => el.classList.contains('open'));
    if (!drawerOpen) {
      await page.getByTestId('btn-copilot-settings').click();
    }
    await page.getByTestId('btn-forget-key').click();
    await expect(page.getByTestId('vault-status-text')).toContainText('session-only', { timeout: 5000 });

    const afterForget = await page.evaluate(() => ({
      hasKey: window.__TUBECAD__!.getCopilotPublicConfig().hasApiKey,
      lsVault: window.localStorage.getItem('tubecad.byok.vault.v1'),
      ssKeys: window.sessionStorage.getItem('tubecad.byok.session.v1'),
    }));
    expect(afterForget.hasKey).toBe(false);
    expect(afterForget.lsVault).toBeNull();
    expect(afterForget.ssKeys).toBeNull();
  } finally {
    await mock.close();
  }
});
