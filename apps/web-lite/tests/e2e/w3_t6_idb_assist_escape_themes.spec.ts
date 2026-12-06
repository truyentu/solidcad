// apps/web-lite/tests/e2e/w3_t6_idb_assist_escape_themes.spec.ts
// Adversarial E2E Verification on Chrome 158 D3D11:
// 1) L1 Silent Assist 1-Click Fix Sketch Conflict (PatchSketchOp subOps) + Ctrl+Z
// 2) L2 Contextual Auto-Complete (Extrude 10mm & Auto-Notch All) + Ctrl+K level upgrade + L1 Ghost dismissal
// 3) Device-Bound IndexedDB (select mode before key + reload immediate Ctrl+K auto-unlock + loopback call + Forget Key)
// 4) 5-Layer Overlapping Escape Priority (Modal -> Palette -> Ghost -> Card) & Loop Trace pre-wrap
// 5) !isSecureContext fallback on real Chrome + Ollama LAN HTTP warning + Photo Booth / Dark Sky theme screenshots

import http from 'node:http';
import type { AddressInfo } from 'node:net';
import path from 'node:path';
import { expect, test } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { TcmsFlags } from '../../src/protocol/TcmsSectionTypes';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

async function startSimpleLoopbackOpenAi(): Promise<{
  port: number;
  getLastAuth: () => string;
  close: () => Promise<void>;
}> {
  let lastAuth = '';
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
      lastAuth = String(req.headers.authorization ?? '');
      const raw = Buffer.concat(chunks).toString('utf8');
      const body = raw ? (JSON.parse(raw) as Record<string, unknown>) : {};
      const msgs = (body.messages ?? []) as { role: string; content: unknown }[];
      const userMsg = msgs.find((m) => m.role === 'user');
      const isVqa = Array.isArray(userMsg?.content);
      res.writeHead(200, { 'Content-Type': 'application/json' });
      if (isVqa) {
        res.end(JSON.stringify({
          choices: [{ message: { content: JSON.stringify({ passed: true, questions: [], feedback: '' }) } }],
          usage: { prompt_tokens: 10, completion_tokens: 8 },
        }));
        return;
      }
      res.end(JSON.stringify({
        choices: [{
          message: {
            content: "```python\nwith ws.sketch(support='XY') as sk:\n    sk.center_rect((0.0, 0.0), w=64.0, h=44.0)\nws.extrude(sk, depth=8.0, name='IdbUnlockedPlate')\n```",
          },
        }],
        usage: { prompt_tokens: 20, completion_tokens: 18 },
      }));
    });
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;
  return {
    port,
    getLastAuth: () => lastAuth,
    close: () => new Promise<void>((resolve) => server.close(() => resolve())),
  };
}

test('W3-T6a: L1 Silent Assist 1-Click Fix Sketch Conflict + L2 Contextual Auto-Complete (Extrude & Auto-Notch) + Level Transitions', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Create an over-constrained Sketch with ERR_SOLVESPACE_CONFLICT (redundant Distance on same line!)
  const conflictTx = compileTubeScript(
    [
      "with ws.sketch(support='XY', name='ConflictSketch') as sk:",
      '    p0 = sk.point((0.0, 0.0), fixed=True)',
      '    p1 = sk.point((50.0, 0.0), fixed=True)',
      '    p2 = sk.point((50.0, 40.0))',
      '    p3 = sk.point((0.0, 40.0))',
      '    l0 = sk.line(p0, p1)',
      '    l1 = sk.line(p1, p2)',
      '    l2 = sk.line(p2, p3)',
      '    l3 = sk.line(p3, p0)',
      "    sk.constrain('Horizontal', l0)",
      "    sk.constrain('Vertical', l1)",
      "    sk.constrain('Horizontal', l2)",
      "    sk.constrain('Vertical', l3)",
      "    sk.constrain('Distance', p0, p1, 65.0)",
    ].join('\n'),
    'Create conflicting sketch for L1 Silent Assist'
  );
  const cRes = await page.evaluate((tx) => window.__TUBECAD__!.store.commitTransaction(tx, false), conflictTx);
  expect(cRes.ok, cRes.error ?? 'conflict sketch commit failed').toBe(true);

  const hasConflictBefore = await page.evaluate(() =>
    window.__TUBECAD__!.store.combinedDiagnostics.some((d) => d.code === 'ERR_SOLVESPACE_CONFLICT')
  );
  expect(hasConflictBefore).toBe(true);

  // Switch to L1 Assist -> orange [⚡ Fix Sketch Conflict [1-Click]] pill appears
  await page.getByTestId('copilot-lvl-L1').click();
  const assistPill = page.getByTestId('btn-copilot-silent-assist');
  await expect(assistPill).toBeVisible({ timeout: 5000 });
  await expect(assistPill).toContainText('Fix Sketch Conflict');

  const undoBeforeFix = await page.evaluate(() => window.__TUBECAD__!.store.undoDepth.value);
  await assistPill.click();

  // Conflict MUST actually be resolved in C++ Wasm (not a no-op empty PatchSketchOp!)
  await page.waitForFunction(
    () => !window.__TUBECAD__!.store.combinedDiagnostics.some((d) => d.code === 'ERR_SOLVESPACE_CONFLICT'),
    undefined,
    { timeout: 10000 }
  );
  await expect(assistPill).toBeHidden();
  const undoAfterFix = await page.evaluate(() => window.__TUBECAD__!.store.undoDepth.value);
  expect(undoAfterFix).toBe(undoBeforeFix + 1);

  // Ctrl+Z cleanly undoes the 1-Click Fix and brings the conflict back
  await page.keyboard.press('Control+z');
  await page.waitForFunction(
    () => window.__TUBECAD__!.store.combinedDiagnostics.some((d) => d.code === 'ERR_SOLVESPACE_CONFLICT'),
    undefined,
    { timeout: 10000 }
  );

  // 2. Clean workspace -> unconsumed closed Sketch -> L2 Ghost Auto-Complete Extrude 10 mm -> Tab -> Ctrl+Z
  await waitForTubeCadBoot(page, '/?fresh=1');
  const closedSketchTx = compileTubeScript(
    "with ws.sketch(support='XY', name='OpenProfile') as sk:\n    sk.center_rect((0.0, 0.0), w=80.0, h=50.0)\n",
    'Unconsumed closed sketch'
  );
  const skRes = await page.evaluate((tx) => window.__TUBECAD__!.store.commitTransaction(tx, false), closedSketchTx);
  expect(skRes.ok).toBe(true);

  await page.getByTestId('copilot-lvl-L2').click();
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 10000 });
  await expect(page.getByTestId('ghost-intent-label')).toContainText('Extrude');

  // Switching L2 -> L1 must dismiss any active Ghost cleanly!
  await page.getByTestId('copilot-lvl-L1').click();
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 5000 });

  // Ctrl+K from L1 must upgrade level to L3_Agent (SPEC_WEB_P3.md §5.3.5)
  await page.keyboard.press('Control+k');
  await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
  expect(await page.evaluate(() => window.__TUBECAD__!.store.copilotLevel.value)).toBe('L3_Agent');
  await page.keyboard.press('Escape');

  // Re-trigger L2 Ghost -> accept with Tab -> verify body B1 created -> Ctrl+Z restores 0 bodies
  await page.getByTestId('copilot-lvl-L2').click();
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 10000 });
  await page.keyboard.press('Tab');
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
  const bodiesAfterTab = await page.evaluate(
    () => window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.length ?? 0
  );
  expect(bodiesAfterTab).toBe(1);
  await page.keyboard.press('Control+z');
  await page.waitForFunction(
    () => (window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.length ?? -1) === 0,
    undefined,
    { timeout: 10000 }
  );

  // 3. Two intersecting unnotched tubes -> L2 Ghost Auto-Notch All (Laser InnerDiameter) -> Tab -> R=10.0
  await waitForTubeCadBoot(page, '/?fresh=1');
  const unnotchedTubesTx = compileTubeScript(
    [
      "ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainHoop', name='Hdr')",
      "ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 180.0, 0.0), od=38.0, wall=2.5, role='CrossBar', name='Br')",
    ].join('\n'),
    'Two unnotched tubes'
  );
  const tRes = await page.evaluate((tx) => window.__TUBECAD__!.store.commitTransaction(tx, false), unnotchedTubesTx);
  expect(tRes.ok).toBe(true);

  await page.getByTestId('copilot-lvl-L2').click();
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 15000 });
  await expect(page.getByTestId('ghost-intent-label')).toContainText('Auto-Notch All');
  await page.keyboard.press('Tab');
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });

  const notchVerdict = await page.evaluate(() => ({
    reward: window.__TUBECAD__!.store.lastVerifyReport.value?.rewardTotal ?? 0,
    pen: window.__TUBECAD__!.store.lastVerifyReport.value?.dfmSummary?.maxLaserInnerPenetrationMm ?? 99,
  }));
  expect(notchVerdict.reward).toBe(10.0);
  expect(notchVerdict.pen).toBeLessThanOrEqual(1e-3);
});

test('W3-T6b: Device-Bound IndexedDB Vault (Mode-Before-Key + Reload Immediate Ctrl+K Race + Loopback + Forget Key)', async ({ page }) => {
  const mock = await startSimpleLoopbackOpenAi();
  try {
    await waitForTubeCadBoot(page, '/?fresh=1');
    await page.evaluate(() => {
      window.localStorage.clear();
      window.sessionStorage.clear();
    });

    const idbSecret = 'sk-idb-device-bound-secret-2026';
    await page.keyboard.press('Control+k');
    await page.getByTestId('select-copilot-provider').selectOption('openai');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');

    // Select device-bound-idb FIRST, THEN enter API key (traps mode-before-key lost-write bug!)
    await page.getByTestId('select-vault-mode').selectOption('device-bound-idb');
    await page.getByTestId('input-copilot-api-key').fill(idbSecret);
    await page.getByTestId('input-copilot-api-key').dispatchEvent('change');
    await expect(page.getByTestId('vault-status-text')).toContainText('device-bound-idb', { timeout: 5000 });

    const preReload = await page.evaluate((needle) => {
      const ls = window.localStorage.getItem('tubecad.byok.vault.v1') ?? '';
      const ss = window.sessionStorage.getItem('tubecad.byok.session.v1') ?? '';
      return {
        hasVaultEnv: ls.includes('"device-bound-idb"'),
        leakedInLs: ls.includes(needle),
        leakedInSs: ss.includes(needle),
      };
    }, idbSecret);
    expect(preReload.hasVaultEnv).toBe(true);
    expect(preReload.leakedInLs).toBe(false);
    expect(preReload.leakedInSs).toBe(false);

    // Reload page -> IMMEDIATELY press Ctrl+K & submit prompt without touching passphrase UI!
    await page.reload();
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 20000 });
    await page.keyboard.press('Control+k');

    // Wait for auto-unlock to reflect in public summary & drawer UI (must NOT show passphrase input!)
    await page.waitForFunction(
      () => {
        const pub = window.__TUBECAD__!.getCopilotPublicConfig();
        return pub.storageMode === 'device-bound-idb' && !pub.vaultLocked && pub.hasApiKey;
      },
      undefined,
      { timeout: 10000 }
    );
    await expect(page.getByTestId('input-vault-passphrase')).toBeHidden();

    await page.getByTestId('input-copilot-prompt').fill('Create IDB unlocked plate');
    await page.getByTestId('input-copilot-prompt').press('Enter');
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    expect(mock.getLastAuth()).toBe(`Bearer ${idbSecret}`);

    // Reject ghost & Forget Key -> clears localStorage & vault
    await page.keyboard.press('Escape');
    await page.keyboard.press('Control+k');
    const drawerOpen = await page.getByTestId('copilot-settings-drawer').evaluate((el) => el.classList.contains('open'));
    if (!drawerOpen) await page.getByTestId('btn-copilot-settings').click();
    await page.getByTestId('btn-forget-key').click();
    await expect(page.getByTestId('vault-status-text')).toContainText('session-only', { timeout: 5000 });
    expect(await page.evaluate(() => window.localStorage.getItem('tubecad.byok.vault.v1'))).toBeNull();
  } finally {
    await mock.close();
  }
});

test('W3-T6c: 5-Layer Overlapping Escape Priority + Trace pre-wrap + !isSecureContext + Ollama LAN Warning + Photo Booth / Dark Sky Themes', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Stage a real Offline Ghost so GhostBanner (z=72) is open, then open Palette (z=75) & ShortcutSearchModal (z=100)
  await page.keyboard.press('Control+k');
  await page.getByTestId('select-copilot-provider').selectOption('mock-deterministic');
  await page.getByTestId('preset-bolted-flange').click();
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });

  // Open palette again via [🔍 Code / Ortho] so traceBox & inspector are visible, check white-space: pre-wrap
  await page.getByTestId('btn-ghost-inspect').click();
  await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
  const traceWs = await page.getByTestId('copilot-loop-trace').evaluate((el) => getComputedStyle(el).whiteSpace);
  expect(traceWs).toBe('pre-wrap');

  // Expanded Palette with Code + Ortho inspector MUST stay inside viewport without obscuring GhostBanner!
  const overlapCheck = await page.evaluate(() => {
    const pal = document.querySelector('[data-testid="copilot-ctrlk-palette"]')!.getBoundingClientRect();
    const ban = document.querySelector('[data-testid="copilot-ghost-banner"]')!.getBoundingClientRect();
    return { palBottom: pal.bottom, banTop: ban.top };
  });
  expect(overlapCheck.palBottom).toBeLessThanOrEqual(overlapCheck.banTop + 2);

  // Capture Photo Booth + Dark Sky screenshots with Palette + GhostBanner + ModeStrip visible
  const debugDir = path.resolve(import.meta.dirname, '../../../../debug_output/web-p3');
  await page.screenshot({ path: path.join(debugDir, 'theme_photo_booth_copilot.png') });
  await page.getByTestId('btn-toggle-theme').click();
  expect(await page.evaluate(() => document.documentElement.getAttribute('data-theme'))).toBe('dark-sky');
  await page.screenshot({ path: path.join(debugDir, 'theme_dark_sky_copilot.png') });
  await page.getByTestId('btn-toggle-theme').click();

  // Open ShortcutSearchModal (z=100) while BOTH Palette (z=75) & Ghost (z=72) are open!
  await page.evaluate(() => window.__TUBECAD__!.shell.modal.openCommandSearch());
  await expect(page.getByTestId('modal-shortcut-search')).toBeVisible();
  await page.getByTestId('input-command-search').focus();

  // Escape #1: MUST close ONLY ShortcutSearchModal; Palette & Ghost MUST stay open!
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('modal-shortcut-search')).toBeHidden();
  await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/);

  // Escape #2: MUST close ONLY CopilotCtrlKPalette; Ghost MUST stay open!
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('copilot-ctrlk-palette')).not.toHaveClass(/open/);
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/);

  // Escape #3: MUST reject Ghost (HasGhost === 0)!
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
  const hasGhostAfterEsc3 = await page.evaluate(async (bit) => {
    const resp = await window.__TUBECAD__!.store.router.call('workspace.tessellate_scene', {});
    return (new DataView(resp.binaryAttachment!.buffer).getUint32(8, true) & bit) !== 0;
  }, TcmsFlags.HasGhost);
  expect(hasGhostAfterEsc3).toBe(false);

  // 2. Ollama RFC-1918 LAN HTTP + API key displays clear unencrypted HTTP warning in drawer
  await page.keyboard.press('Control+k');
  await page.getByTestId('select-copilot-provider').selectOption('ollama');
  await page.getByTestId('input-copilot-base-url').fill('http://192.168.1.50:11434/v1');
  await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
  await page.getByTestId('input-copilot-api-key').fill('lan-token-12345');
  await expect(page.getByTestId('vault-status-text')).toContainText(/unencrypted.*HTTP/i);

  // 3. !isSecureContext simulation on real Chrome (e.g. http://<LAN-IP>) -> 0 errors, WebCrypto options disabled
  const insecureErrors: string[] = [];
  const insecureCtx = await page.context().browser()!.newContext();
  const insecurePage = await insecureCtx.newPage();
  insecurePage.on('pageerror', (e) => insecureErrors.push(e.message));
  insecurePage.on('console', (m) => { if (m.type() === 'error') insecureErrors.push(m.text()); });
  await insecurePage.addInitScript(() => {
    Object.defineProperty(window, 'isSecureContext', { value: false, configurable: true });
  });
  try {
    await insecurePage.goto('/?fresh=1');
    await insecurePage.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 25000 });
    await insecurePage.keyboard.press('Control+k');
    await insecurePage.getByTestId('select-copilot-provider').selectOption('openai');
    const optStates = await insecurePage.getByTestId('select-vault-mode').evaluate((sel: HTMLSelectElement) =>
      Array.from(sel.options).map((o) => ({ value: o.value, disabled: o.disabled }))
    );
    expect(optStates.find((o) => o.value === 'session-only')?.disabled).toBe(false);
    expect(optStates.find((o) => o.value === 'encrypted-passphrase')?.disabled).toBe(true);
    expect(optStates.find((o) => o.value === 'device-bound-idb')?.disabled).toBe(true);
    await expect(insecurePage.getByTestId('vault-status-text')).toContainText(/WebCrypto unavailable/i);
    expect(insecureErrors).toEqual([]);
  } finally {
    await insecureCtx.close();
  }
});
