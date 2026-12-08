// apps/web-lite/tests/e2e/w4_t4_copilot_sm_sf_ux.spec.ts
// Real Chromium WebGL2 E2E for W4-S4: Live AI Co-Pilot UX (Sheet Metal + Surface Wave 1-2 Quick Chips, Dynamic Context Chip,
// Mutual Exclusion w/ SurfaceInspectionStrip, dismissGhostOnUserAction -> ghostGroup.children.length === 0,
// Pre-Prompt Inspector + 6 1-Click Live WASM Diagnostics + AI Self-Measure Observations,
// BYOK Test Connection 200/401 w/ 0 Secret Leak, & 0 px² Overlap Ctrl+K + FloatingCommandCard at 1366x768 & 1024x640, 2 Themes).

import fs from 'node:fs';
import http from 'node:http';
import type { AddressInfo } from 'node:net';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test, type Page } from '@playwright/test';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const SHOT_DIR = path.resolve(THIS_DIR, '../../../../debug_output/web-p4/s4');

async function assertZeroOverlayOverlap(page: Page, label: string): Promise<void> {
  const res = await page.evaluate(() => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')?.getBoundingClientRect();
    const ids = [
      'viewport-top-hud',
      'viewport-viewcube',
      'zone-command-card',
      'copilot-ctrlk-palette',
      'sheet-bend-table-drawer',
      'sheet-fold-sim-bar',
      'surface-inspection-strip',
      'heatmap-lut-legend',
      'subd-triad-numeric-pill',
      'selection-breadcrumb',
      'copilot-ghost-banner',
    ];
    const boxes: { id: string; l: number; t: number; r: number; b: number }[] = [];
    const clipped: string[] = [];
    for (const id of ids) {
      const el = document.querySelector(`[data-testid="${id}"]`) as HTMLElement | null;
      if (!el) continue;
      const st = window.getComputedStyle(el);
      if (st.display === 'none' || st.visibility === 'hidden' || st.opacity === '0') continue;
      const rc = el.getBoundingClientRect();
      if (rc.width <= 0 || rc.height <= 0) continue;
      boxes.push({ id, l: rc.left, t: rc.top, r: rc.right, b: rc.bottom });
      if (vp && (rc.left < vp.left - 1 || rc.right > vp.right + 1 || rc.top < vp.top - 1 || rc.bottom > vp.bottom + 1)) {
        clipped.push(id);
      }
    }
    const overlaps: { a: string; b: string; areaPx2: number }[] = [];
    for (let i = 0; i < boxes.length; i++) {
      for (let j = i + 1; j < boxes.length; j++) {
        const a = boxes[i]!;
        const b = boxes[j]!;
        const dx = Math.max(0, Math.min(a.r, b.r) - Math.max(a.l, b.l));
        const dy = Math.max(0, Math.min(a.b, b.b) - Math.max(a.t, b.t));
        const area = dx * dy;
        if (area > 0.5) overlaps.push({ a: a.id, b: b.id, areaPx2: Math.round(area * 10) / 10 });
      }
    }
    return { overlaps, clipped };
  });
  expect(res.overlaps, `Overlap in ${label}: ${JSON.stringify(res.overlaps)}`).toEqual([]);
  expect(res.clipped, `Viewport clipping in ${label}: ${JSON.stringify(res.clipped)}`).toEqual([]);
}

async function startProbeAndSelfMeasureServer(): Promise<{
  port: number;
  urlsSeen: string[];
  geminiHeaderKeys: string[];
  close: () => Promise<void>;
}> {
  const urlsSeen: string[] = [];
  const geminiHeaderKeys: string[] = [];
  let chatCalls = 0;

  const server = http.createServer((req, res) => {
    res.setHeader('Access-Control-Allow-Origin', '*');
    res.setHeader('Access-Control-Allow-Methods', 'GET, POST, OPTIONS');
    res.setHeader('Access-Control-Allow-Headers', '*');
    if (req.method === 'OPTIONS') {
      res.writeHead(204);
      res.end();
      return;
    }
    const chunks: Buffer[] = [];
    req.on('data', (c: Buffer) => chunks.push(c));
    req.on('end', () => {
      const url = req.url ?? '/';
      urlsSeen.push(url);
      if (url.includes('/v1beta/models/')) {
        geminiHeaderKeys.push(String(req.headers['x-goog-api-key'] ?? ''));
      }

      if (req.method === 'GET') {
        if (url.startsWith('/slow/')) {
          const timer = setTimeout(() => {
            if (!res.writableEnded) {
              res.writeHead(200, { 'Content-Type': 'application/json' });
              res.end(JSON.stringify({ data: [{ id: 'slow-model' }] }));
            }
          }, 2500);
          req.on('close', () => clearTimeout(timer));
          return;
        }
        if (url.startsWith('/err401/')) {
          const echoed = String(req.headers.authorization ?? req.headers['x-goog-api-key'] ?? '');
          res.writeHead(401, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ error: `Invalid credentials: ${echoed}` }));
          return;
        }
        res.writeHead(200, { 'Content-Type': 'application/json' });
        if (url.includes('/v1beta/models/')) {
          res.end(JSON.stringify({ name: 'models/gemini-2.5-pro' }));
        } else {
          res.end(JSON.stringify({ data: [{ id: 'gpt-4.1' }, { id: 'o4-mini' }] }));
        }
        return;
      }

      // POST /selfmeasure/v1/chat/completions -> Round 1 Wave 2 tool_calls, Round 2 TubeScript
      if (url.startsWith('/selfmeasure/v1/chat/completions')) {
        chatCalls += 1;
        const reply = chatCalls === 1
          ? '```json\n{"tool_calls": [{"tool": "cad.surface_lod_info", "params": {}}, {"tool": "cad.surface_power_shell_check", "params": {}}, {"tool": "cad.sheet_dfm", "params": {}}]}\n```'
          : "```python\nwith ws.sketch(support='XY') as sk:\n    sk.center_rect((-180.0, 0.0), w=52.0, h=36.0)\nws.extrude(sk, depth=8.0, name='AiMeasuredPlate')\n```";
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          choices: [{ message: { content: reply } }],
          usage: { prompt_tokens: 40, completion_tokens: 25 },
        }));
        return;
      }

      res.writeHead(404);
      res.end('Not found');
    });
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;
  return {
    port,
    urlsSeen,
    geminiHeaderKeys,
    close: () => new Promise<void>((resolve) => server.close(() => resolve())),
  };
}

test('W4-T4: Co-Pilot SM/SF Quick Chips, Dynamic Context Chip, Mutual Exclusion, Ghost Dismiss, 6 Live Self-Measure, BYOK Probe 0-Leak & 0-Overlap', async ({
  page,
}) => {
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  const mock = await startProbeAndSelfMeasureServer();
  const consoleMessages: string[] = [];
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  let allowIntentional401Log = false;
  page.on('console', (m) => {
    const txt = m.text();
    consoleMessages.push(txt);
    if (m.type() === 'error') {
      if (allowIntentional401Log && txt.includes('401 (Unauthorized)')) return;
      consoleErrors.push(txt);
    }
  });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  try {
    await page.setViewportSize({ width: 1366, height: 768 });
    await waitForTubeCadBoot(page, '/?fresh=1');

    // 1. Pre-Prompt Inspector MUST open even before running any AI prompt
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await expect(page.getByTestId('copilot-context-chip')).toContainText('0 Solids · 0 Sheet · 0 Surfaces · 0 3D Curves · 0 Tubes');
    await expect(page.getByTestId('btn-copilot-toggle-inspector')).toBeVisible();
    await page.getByTestId('btn-copilot-toggle-inspector').click();
    await expect(page.getByTestId('copilot-inspector-panel')).toHaveClass(/open/);
    await expect(page.getByTestId('copilot-self-measure-panel')).toBeVisible();
    await page.getByTestId('btn-copilot-toggle-inspector').click();

    // Verify all 7 preset chips (3 existing + 4 new SM/SF) exist
    for (const id of [
      'preset-bolted-flange',
      'preset-slotted-bracket',
      'preset-roll-cage',
      'preset-sheet-uchannel',
      'preset-sheet-hem',
      'preset-surface-fairing',
      'preset-surface-wave2',
    ]) {
      await expect(page.getByTestId(id)).toBeVisible();
    }

    // 2. Click [+ Sheet U-Channel + Etch] -> verify 3D Ghost Staging -> Accept with Tab -> SM1 committed
    await page.getByTestId('preset-sheet-uchannel').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');
    const smGhostCount = await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length);
    expect(smGhostCount).toBeGreaterThan(0);

    await page.keyboard.press('Tab');
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
    await expect(page.getByTestId('tree-body-SM1')).toBeVisible();

    // Switch to Tab 5 Sheet Metal & select SM1 -> check dynamic copilot-context-chip
    await page.getByTestId('tab-SheetMetal').click();
    await page.getByTestId('tree-body-SM1').click();
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('SheetMetal');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('Selected: SM1');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('1 Sheet');
    await page.keyboard.press('Escape');

    // 3. Switch to Tab 6 Surface / Sub-D (SurfaceInspectionStrip OPEN) -> run [+ Wave 2 PowerShell + 3D Curve Sweep]
    //    -> verify 3D Ghost Staging + Automatic Mutual Exclusion hiding SurfaceInspectionStrip!
    await page.getByTestId('tab-SurfaceSubD').click();
    await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('SurfaceSubD');
    await page.getByTestId('preset-surface-wave2').click();
    await page.waitForFunction(() => window.__TUBECAD__!.shell.copilotCtrl.lastRunResult.value !== null, undefined, { timeout: 35000 });
    const w2Diag = await page.evaluate(() => {
      const r = window.__TUBECAD__!.shell.copilotCtrl.lastRunResult.value;
      return {
        passed: r?.passed,
        err: r?.errorMessage,
        reward: r?.bestRewardTotal,
        diags: r?.verifyReport?.diagnostics,
        vqa: r?.vqaResult,
        events: window.__TUBECAD__!.shell.copilotCtrl.roundEvents.value.map((e) => e.message),
      };
    });
    expect(w2Diag.passed, `Wave2 failed: ${JSON.stringify(w2Diag)}`).toBe(true);
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 10000 });
    await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');
    await expect(page.getByTestId('surface-inspection-strip')).not.toHaveClass(/open/);
    await assertZeroOverlayOverlap(page, 'Wave2 Ghost Mutual Exclusion 1366 PhotoBooth');
    await page.screenshot({ path: path.join(SHOT_DIR, '01_wave2_ghost_mutual_exclusion_photobooth_1366.png') });

    // Accept Wave 2 Ghost -> verify Surface + 3D Curve + Sweep committed and SurfaceInspectionStrip returns
    await page.keyboard.press('Tab');
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
    await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);

    // Select CURVE3D_* in Browser -> verify dynamic context chip shows CURVE3D_* + 1 Surfaces + 1 3D Curves
    const curveRow = page.locator('[data-testid^="tree-curve3d-"]').first();
    await expect(curveRow).toBeVisible();
    await curveRow.click();
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-context-chip')).toContainText(/CURVE3D_\d+/);
    await expect(page.getByTestId('copilot-context-chip')).toContainText('1 Sheet');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('1 Surfaces');
    await expect(page.getByTestId('copilot-context-chip')).toContainText('1 3D Curves');

    // 4. Stage another Ghost ([+ Sub-D Fairing + Thicken]) -> trigger manual Surface Edit Cage action
    //    -> verify dismissGhostOnUserAction() clears ghostGroup.children.length === 0 AND context chip shows SubDEditMode!
    await page.getByTestId('preset-surface-fairing').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    expect(await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length)).toBeGreaterThan(0);

    await page.getByTestId('tool-surf-edit-cage').click();
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
    await page.waitForFunction(
      () =>
        window.__TUBECAD__!.store.activeCopilotGhost.value === null &&
        window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length === 0 &&
        window.__TUBECAD__!.store.fsm.mode.value === 'SubDEditMode',
      undefined,
      { timeout: 10000 }
    );

    // Select a cage vertex & verify SubDEditMode L1 + SubD V#0 in copilot-context-chip
    await page.evaluate(() => {
      window.__TUBECAD__!.store.domainUi.subdCageSelection.value = { mode: 'Vertex', vertices: [0], edges: [], faces: [] };
    });
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-context-chip')).toContainText(/SubDEditMode L[012]/);
    await expect(page.getByTestId('copilot-context-chip')).toContainText('SubD V#0');
    await page.keyboard.press('Escape');
    await page.getByTestId('btn-subd-exit-edit').click();

    // Also verify manual Sheet Fold Sim dismisses a Sheet Hem Ghost cleanly (ghostGroup.children.length === 0)
    await page.keyboard.press('Control+k');
    await page.getByTestId('preset-sheet-hem').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await page.getByTestId('tab-SheetMetal').click();
    await page.getByTestId('tool-sheet-fold-sim').click();
    await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/, { timeout: 10000 });
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/);
    await page.waitForFunction(() => window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length === 0, undefined, { timeout: 10000 });
    await page.getByTestId('btn-fold-close').click();
    await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);

    // 5. Open Ctrl+K Inspector & run ALL 6 1-Click Live WASM Diagnostics -> verify real metrics from WASM
    await page.getByTestId('tab-SurfaceSubD').click();
    await page.keyboard.press('Control+k');
    const inspAlreadyOpen = await page.getByTestId('copilot-inspector-panel').evaluate((el) => el.classList.contains('open'));
    if (!inspAlreadyOpen) await page.getByTestId('btn-copilot-toggle-inspector').click();
    await expect(page.getByTestId('copilot-inspector-panel')).toHaveClass(/open/);

    await page.getByTestId('btn-measure-surface-lod').click();
    await expect(page.getByTestId('measure-obs-live-cad-surface-lod-info')).toContainText('maxLOD=L1', { timeout: 10000 });
    await page.getByTestId('btn-measure-surface-dim').click();
    await expect(page.getByTestId('measure-obs-live-cad-surface-dimension-check')).toContainText('2 cons', { timeout: 10000 });
    await page.getByTestId('btn-measure-surface-curve3d').click();
    await expect(page.getByTestId('measure-obs-live-cad-surface-curve3d-info')).toContainText('1 curve(s)', { timeout: 10000 });
    await page.getByTestId('btn-measure-surface-powershell').click();
    await expect(page.getByTestId('measure-obs-live-cad-surface-power-shell-check')).toContainText('pierced=1', { timeout: 10000 });
    await page.getByTestId('btn-measure-sheet-dfm').click();
    await expect(page.getByTestId('measure-obs-live-cad-sheet-dfm')).toContainText('All Clear', { timeout: 10000 });
    await page.getByTestId('btn-measure-sheet-bend-table').click();
    await expect(page.getByTestId('measure-obs-live-cad-sheet-bend-table')).toContainText('Blank', { timeout: 10000 });

    // Switch to Dark Sky & capture Inspector with all 6 live self-measure diagnostics
    await page.getByTestId('btn-toggle-theme').click();
    await assertZeroOverlayOverlap(page, 'Inspector 6 Live Self-Measure 1366 DarkSky');
    await page.screenshot({ path: path.join(SHOT_DIR, '02_copilot_inspector_6_self_measure_darksky_1366.png') });
    await page.getByTestId('btn-toggle-theme').click();

    // 6. Settings Drawer [🔌 Test Connection]: 200 OK (OpenAI + Gemini) & 401 w/ echoed fake key -> 0 Secret Leak!
    const fakeSecret = 'sk-w4s4-e2e-fake-secret-77777';
    const gemFakeSecret = 'AIza-w4s4-e2e-gem-secret-88888';

    await page.getByTestId('btn-copilot-settings').click();
    await expect(page.getByTestId('copilot-settings-drawer')).toHaveClass(/open/);
    await page.getByTestId('select-copilot-provider').selectOption('openai');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/ok/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill(fakeSecret);

    // 200 OK probe
    await page.getByTestId('btn-copilot-test-conn').click();
    await expect(page.getByTestId('copilot-test-conn-status')).toContainText('✓ Connected', { timeout: 10000 });

    // Run 1 loopback AI Self-Measure prompt so [AI] measureObservations appear in Inspector too
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/selfmeasure/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('chk-visual-qa').uncheck();
    await page.getByTestId('input-copilot-prompt').fill('Measure Wave 2 & Sheet DFM then make plate');
    await page.getByTestId('input-copilot-prompt').press('Enter');
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 25000 });
    await page.getByTestId('btn-ghost-inspect').click();
    await expect(page.getByTestId('measure-obs-ai-cad-surface-lod-info')).toBeVisible({ timeout: 5000 });
    await expect(page.getByTestId('measure-obs-ai-cad-surface-power-shell-check')).toBeVisible();
    await page.keyboard.press('Escape'); // close palette
    await page.keyboard.press('Escape'); // reject ghost

    // Reopen Ctrl+K -> 401 probe echoing fakeSecret in body -> MUST redact cleanly with 0 leak!
    await page.keyboard.press('Control+k');
    const drawerOpenNow = await page.getByTestId('copilot-settings-drawer').evaluate((el) => el.classList.contains('open'));
    if (!drawerOpenNow) await page.getByTestId('btn-copilot-settings').click();
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/err401/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    allowIntentional401Log = true;
    await page.getByTestId('btn-copilot-test-conn').click();
    await expect(page.getByTestId('copilot-test-conn-status')).toContainText('401', { timeout: 10000 });
    allowIntentional401Log = false;
    await expect(page.getByTestId('copilot-test-conn-status')).toContainText('***REDACTED***');

    // Audit BEFORE Forget Key: right after 401 echoed-secret probe, 0 leak in DOM, console, localStorage, prefs & URLs!
    const preForgetAudit = await page.evaluate((s) => ({
      inDom: (document.body.textContent ?? '').includes(s),
      inLocalStorage: JSON.stringify(Object.entries(window.localStorage)).includes(s),
      inPrefsStorage: (window.sessionStorage.getItem('tubecad.copilot.prefs.v1') ?? '').includes(s),
    }), fakeSecret);
    expect(preForgetAudit.inDom).toBe(false);
    expect(preForgetAudit.inLocalStorage).toBe(false);
    expect(preForgetAudit.inPrefsStorage).toBe(false);

    // Gemini 200 OK probe (x-goog-api-key header, 0 ?key= on URL) + slow probe auto-cancel on provider switch
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/slow/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('btn-copilot-test-conn').click();
    await expect(page.getByTestId('copilot-test-conn-status')).toContainText('Probing');
    await page.getByTestId('select-copilot-provider').selectOption('gemini');
    await expect(page.getByTestId('copilot-test-conn-status')).toHaveText('');

    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/ok`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill(gemFakeSecret);
    await page.getByTestId('btn-copilot-test-conn').click();
    await expect(page.getByTestId('copilot-test-conn-status')).toContainText('✓ Connected', { timeout: 10000 });
    expect(mock.geminiHeaderKeys).toContain(gemFakeSecret);

    // Save Encrypted Vault (AES-GCM) -> verify 0 raw key in BOTH localStorage & sessionStorage while keys remain active!
    await page.getByTestId('select-vault-mode').selectOption('encrypted-passphrase');
    await page.getByTestId('input-vault-passphrase').fill('W4S4Vault!2026');
    await page.getByTestId('btn-vault-action').click();
    await expect(page.getByTestId('vault-status-text')).toContainText('Saved AES-GCM Encrypted Vault', { timeout: 10000 });

    const encryptedAudit = await page.evaluate((secrets) => {
      const domText = document.body.textContent ?? '';
      const ls = JSON.stringify(Object.entries(window.localStorage));
      const ss = JSON.stringify(Object.entries(window.sessionStorage));
      return secrets.map((s) => ({
        inDom: domText.includes(s),
        inLocalStorage: ls.includes(s),
        inSessionStorage: ss.includes(s),
      }));
    }, [fakeSecret, gemFakeSecret]);
    for (const r of encryptedAudit) {
      expect(r.inDom).toBe(false);
      expect(r.inLocalStorage).toBe(false);
      expect(r.inSessionStorage).toBe(false);
    }
    for (const s of [fakeSecret, gemFakeSecret]) {
      expect(consoleMessages.some((m) => m.includes(s))).toBe(false);
      expect(mock.urlsSeen.some((u) => u.includes(s) || u.includes('key='))).toBe(false);
    }

    // Forget keys -> clean teardown
    await page.getByTestId('btn-forget-key').click();

    // 7. Simultaneous Ctrl+K + FloatingCommandCard + ViewCube 0 px² Overlap Audit at 1366x768 & 1024x640 (Both Themes)
    await page.getByTestId('select-copilot-provider').selectOption('mock-deterministic');
    await page.getByTestId('btn-copilot-settings').click(); // close drawer
    await page.keyboard.press('Escape'); // close palette

    // Open a Surface FloatingCommandCard (Power Shell) + open Ctrl+K simultaneously
    await page.getByTestId('tool-surf-thicken').click();
    await expect(page.getByTestId('zone-command-card')).toBeVisible();
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/with-command-card/);

    await assertZeroOverlayOverlap(page, 'CtrlK + CommandCard 1366 PhotoBooth');
    await page.screenshot({ path: path.join(SHOT_DIR, '03_ctrlk_plus_card_photobooth_1366.png') });

    await page.setViewportSize({ width: 1024, height: 640 });
    await page.waitForTimeout(150);
    await assertZeroOverlayOverlap(page, 'CtrlK + CommandCard 1024x640 PhotoBooth');
    await page.screenshot({ path: path.join(SHOT_DIR, '04_ctrlk_plus_card_photobooth_1024.png') });

    await page.getByTestId('btn-toggle-theme').click();
    await page.waitForTimeout(120);
    await assertZeroOverlayOverlap(page, 'CtrlK + CommandCard 1024x640 DarkSky');
    await page.screenshot({ path: path.join(SHOT_DIR, '05_ctrlk_plus_card_darksky_1024.png') });

    await page.setViewportSize({ width: 1366, height: 768 });
    await page.waitForTimeout(120);
    await assertZeroOverlayOverlap(page, 'CtrlK + CommandCard 1366 DarkSky');
    await page.screenshot({ path: path.join(SHOT_DIR, '06_ctrlk_plus_card_darksky_1366.png') });

    expect(consoleErrors, `Unexpected console errors: ${consoleErrors.join('; ')}`).toEqual([]);
    expect(pageErrors, `Unexpected page errors: ${pageErrors.join('; ')}`).toEqual([]);
  } finally {
    await mock.close();
  }
});
