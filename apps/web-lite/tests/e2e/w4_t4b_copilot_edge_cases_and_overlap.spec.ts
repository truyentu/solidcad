// apps/web-lite/tests/e2e/w4_t4b_copilot_edge_cases_and_overlap.spec.ts
// Independent Skeptical Review Real Chromium WebGL2 E2E:
// 1) Cross-provider API key input clear & password-type reset (no key bleed across providers).
// 2) Zero secret leak in copilot-loop-trace (roundEvents), vault-status-text & sessionStorage on 401/malformed ?key= URL.
// 3) 0 px² overlap under extreme 1024x640 combos: GhostBanner + Breadcrumb + Ctrl+K Inspector (Code/Ortho),
//    BendTableDrawer <-> Ctrl+K mutual exclusion, Ctrl+K (Inspector/Settings) + FloatingCommandCard + Heatmap LUT Legend,
//    and Ctrl+K + SubDEditMode Triad Pill + Heatmap LUT Legend (Photo Booth & Dark Sky).
// 4) E2E coverage for preset-sheet-hem & preset-surface-fairing while another body is selected + Triad numeric dismissGhost.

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
        clipped.push(`${id}(${Math.round(rc.left)}..${Math.round(rc.right)},${Math.round(rc.top)}..${Math.round(rc.bottom)} vs ${Math.round(vp.left)}..${Math.round(vp.right)},${Math.round(vp.top)}..${Math.round(vp.bottom)})`);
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

async function startLeakAuditServer(): Promise<{ port: number; close: () => Promise<void> }> {
  const server = http.createServer((req, res) => {
    res.setHeader('Access-Control-Allow-Origin', '*');
    res.setHeader('Access-Control-Allow-Methods', 'GET, POST, OPTIONS');
    res.setHeader('Access-Control-Allow-Headers', '*');
    if (req.method === 'OPTIONS') { res.writeHead(204); res.end(); return; }
    req.on('data', () => {});
    req.on('end', () => {
      const url = req.url ?? '/';
      // Echo BOTH the incoming Authorization key AND a hardcoded cross-vault key (tests multi-key redaction in roundEvents!)
      const echoed = String(req.headers.authorization ?? req.headers['x-goog-api-key'] ?? '');
      if (url.includes('/chat/completions')) {
        res.writeHead(401, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          error: `Auth denied for ${echoed} and cross-key AIza-cross-vault-secret-7777`,
        }));
        return;
      }
      res.writeHead(200, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify({ data: [{ id: 'ok-model' }] }));
    });
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  return {
    port: (server.address() as AddressInfo).port,
    close: () => new Promise<void>((resolve) => server.close(() => resolve())),
  };
}

test('W4-T4b: BYOK Cross-Provider Key Hygiene, Zero-Leak roundEvents/URL, Extreme 1024x640 0-Overlap & Remaining Chips/Triad Dismiss', async ({ page }) => {
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  const srv = await startLeakAuditServer();
  const consoleMessages: string[] = [];
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  let allow401 = false;
  page.on('console', (m) => {
    const t = m.text();
    consoleMessages.push(t);
    if (m.type() === 'error') {
      if (allow401 && t.includes('401 (Unauthorized)')) return;
      consoleErrors.push(t);
    }
  });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  try {
    await page.setViewportSize({ width: 1024, height: 640 });
    await waitForTubeCadBoot(page, '/?fresh=1');

    // =========================================================================
    // 1. Cross-Provider Key Contamination & Plaintext Reset + Query URL Guard + roundEvents Multi-Key Redaction
    // =========================================================================
    const oaiSecret = 'sk-oai-bleed-secret-9999';
    const gemSecret = 'AIza-cross-vault-secret-7777';
    const urlLeakSecret = 'AIza-url-query-secret-4444';

    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await page.getByTestId('select-copilot-provider').selectOption('gemini');
    await expect(page.getByTestId('copilot-settings-drawer')).toHaveClass(/open/);
    await page.getByTestId('input-copilot-api-key').fill(gemSecret);

    // Toggle password reveal eye button so apiKeyInput.type === 'text', then switch provider to OpenAI
    await page.locator('[data-testid="copilot-settings-drawer"] button', { hasText: '👁' }).click();
    expect(await page.getByTestId('input-copilot-api-key').getAttribute('type')).toBe('text');

    await page.getByTestId('select-copilot-provider').selectOption('openai');
    // Input MUST be cleared AND reset back to type="password" so Gemini's key cannot leak or overwrite OpenAI!
    expect(await page.getByTestId('input-copilot-api-key').inputValue()).toBe('');
    expect(await page.getByTestId('input-copilot-api-key').getAttribute('type')).toBe('password');

    // Test malformed/query URL containing a secret -> MUST reject without leaking secret into DOM or sessionStorage
    await page.getByTestId('input-copilot-base-url').fill(`https://api.openai.com/v1?key=${urlLeakSecret}`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await expect(page.getByTestId('vault-status-text')).toContainText('ERR_BYOK_URL');
    const urlLeakAudit = await page.evaluate((s) => ({
      inDom: (document.body.textContent ?? '').includes(s),
      inPrefs: (window.sessionStorage.getItem('tubecad.copilot.prefs.v1') ?? '').includes(s),
    }), urlLeakSecret);
    expect(urlLeakAudit.inDom).toBe(false);
    expect(urlLeakAudit.inPrefs).toBe(false);

    // Run failing OpenAI prompt against loopback 401 server echoing BOTH oaiSecret AND gemSecret ->
    // copilot-loop-trace (roundEvents) MUST redact BOTH secrets cleanly!
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${srv.port}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill(oaiSecret);
    await page.getByTestId('input-copilot-prompt').fill('Trigger 401 echo leak test');
    allow401 = true;
    await page.getByTestId('btn-copilot-generate').click();
    await expect(page.getByTestId('copilot-loop-trace')).toContainText('401', { timeout: 10000 });
    allow401 = false;

    const traceLeakAudit = await page.evaluate((secrets) => {
      const trace = document.querySelector('[data-testid="copilot-loop-trace"]')?.textContent ?? '';
      const dom = document.body.textContent ?? '';
      return {
        traceHasRedacted: trace.includes('***REDACTED***'),
        leaked: secrets.filter((s) => trace.includes(s) || dom.includes(s)),
      };
    }, [oaiSecret, gemSecret, urlLeakSecret]);
    expect(traceLeakAudit.traceHasRedacted).toBe(true);
    expect(traceLeakAudit.leaked).toEqual([]);
    for (const s of [oaiSecret, gemSecret, urlLeakSecret]) {
      expect(consoleMessages.some((m) => m.includes(s))).toBe(false);
    }

    await page.getByTestId('btn-forget-key').click();
    await page.getByTestId('select-copilot-provider').selectOption('mock-deterministic');
    await page.getByTestId('btn-copilot-settings').click(); // close drawer

    // =========================================================================
    // 2. Pre-Prompt Empty Workspace 6 Live Diagnostics + Clear button
    // =========================================================================
    await page.getByTestId('btn-copilot-toggle-inspector').click();
    await expect(page.getByTestId('copilot-inspector-panel')).toHaveClass(/open/);
    for (const btnId of [
      'btn-measure-surface-lod',
      'btn-measure-surface-dim',
      'btn-measure-surface-curve3d',
      'btn-measure-surface-powershell',
      'btn-measure-sheet-dfm',
      'btn-measure-sheet-bend-table',
    ]) {
      await page.getByTestId(btnId).click();
    }
    await expect(page.getByTestId('copilot-measure-count')).toContainText('6 obs', { timeout: 10000 });
    await page.getByTestId('btn-measure-clear').click();
    await expect(page.getByTestId('copilot-measure-count')).toContainText('0 obs');
    await page.getByTestId('btn-copilot-toggle-inspector').click();

    // =========================================================================
    // 3. Remaining 2 Presets in Real Chromium E2E (+ Sheet Hem & + Sub-D Fairing)
    //    AND 1024x640 GhostBanner + Selection Breadcrumb + Ctrl+K Inspector (Code/Ortho) 0 px² Overlap!
    // =========================================================================
    await page.getByTestId('preset-sheet-hem').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');
    await page.keyboard.press('Tab');
    await expect(page.getByTestId('tree-body-SM1')).toBeVisible({ timeout: 10000 });

    // Select SM1 (shows selection-breadcrumb) -> run [+ Sub-D Fairing + Thicken] while SM1 selected ->
    // verify cross-domain preset succeeds & 0 px² overlap at 1024x640 WITH GhostBanner + Breadcrumb + Code/Ortho Inspector!
    await page.getByTestId('tree-body-SM1').click();
    await page.keyboard.press('Control+k');
    await page.getByTestId('preset-surface-fairing').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');
    await assertZeroOverlayOverlap(page, '1024x640 GhostBanner + SelectionBreadcrumb');

    // Click [🔍 Code / Ortho] to open Ctrl+K + Inspector WHILE GhostBanner + Breadcrumb remain open at 1024x640!
    await page.getByTestId('btn-ghost-inspect').click();
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await expect(page.getByTestId('copilot-inspector-panel')).toHaveClass(/open/);
    await assertZeroOverlayOverlap(page, '1024x640 GhostBanner + Breadcrumb + CtrlK Inspector (Code/Ortho)');
    await page.screenshot({ path: path.join(SHOT_DIR, '07_ghost_inspector_1024_photobooth.png') });

    await page.keyboard.press('Escape'); // close Ctrl+K
    await page.keyboard.press('Tab'); // commit SubDFairing
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });

    // =========================================================================
    // 4. SheetMetalBendTableDrawer <-> Ctrl+K Mutual Exclusion (0 px² Overlap!)
    // =========================================================================
    await page.getByTestId('tab-SheetMetal').click();
    await page.getByTestId('tool-sheet-bend-table').click();
    await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await expect(page.getByTestId('sheet-bend-table-drawer')).not.toHaveClass(/open/);
    await assertZeroOverlayOverlap(page, '1024x640 CtrlK auto-closed BendTableDrawer');

    // Re-open BendTableDrawer while Ctrl+K is open -> Ctrl+K closes automatically
    await page.getByTestId('tool-sheet-bend-table').click();
    await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
    await expect(page.getByTestId('copilot-ctrlk-palette')).not.toHaveClass(/open/);
    await assertZeroOverlayOverlap(page, '1024x640 BendTableDrawer auto-closed CtrlK');
    await page.getByTestId('bend-drawer-close').click();

    // =========================================================================
    // 5. Extreme 1024x640 Overlap: Ctrl+K (Inspector + 6 obs) + FloatingCommandCard + Heatmap LUT Legend
    //    AND Ctrl+K + SubDEditMode Triad Pill + Heatmap LUT Legend (Both Themes)
    // =========================================================================
    await page.getByTestId('tab-SurfaceSubD').click();
    await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);
    await page.getByTestId('btn-surf-mode-heatmap').click();
    await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/, { timeout: 10000 });

    await page.getByTestId('tool-surf-thicken').click();
    await expect(page.getByTestId('zone-command-card')).toBeVisible();
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    // Inspector was left open from Code/Ortho — populate live diagnostics inside it
    await page.getByTestId('btn-measure-surface-lod').click();
    await page.getByTestId('btn-measure-sheet-dfm').click();
    await expect(page.getByTestId('copilot-measure-count')).toContainText('2 obs', { timeout: 10000 });

    await assertZeroOverlayOverlap(page, '1024x640 CtrlK+Inspector + CommandCard + HeatmapLUT PhotoBooth');
    await page.getByTestId('btn-toggle-theme').click();
    await page.waitForTimeout(100);
    await assertZeroOverlayOverlap(page, '1024x640 CtrlK+Inspector + CommandCard + HeatmapLUT DarkSky');
    await page.screenshot({ path: path.join(SHOT_DIR, '08_extreme_ctrlk_card_lut_1024_darksky.png') });

    // Close CommandCard -> enter SubDEditMode -> open Ctrl+K alongside Triad Numeric Pill + Heatmap LUT Legend
    await page.keyboard.press('Escape'); // close Ctrl+K
    await page.getByTestId('card-btn-cancel').click();
    await page.getByTestId('tool-surf-edit-cage').click();
    await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/, { timeout: 10000 });
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/with-triad/);
    await assertZeroOverlayOverlap(page, '1024x640 CtrlK+Inspector + TriadPill + HeatmapLUT DarkSky');
    await page.keyboard.press('Escape');

    // =========================================================================
    // 6. Triad Numeric Move while AI Ghost Active -> dismissGhostOnUserAction() clears ghostGroup!
    // =========================================================================
    await page.evaluate(() => {
      window.__TUBECAD__!.store.domainUi.subdCageSelection.value = { mode: 'Vertex', vertices: [0], edges: [], faces: [] };
    });
    // Stage a Wave 2 Ghost directly while staying in SubDEditMode, then trigger Triad Apply ΔZ = +3 mm
    await page.keyboard.press('Control+k');
    await page.getByTestId('preset-sheet-uchannel').click();
    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    expect(await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length)).toBeGreaterThan(0);
    await page.getByTestId('input-triad-dz').fill('3');
    await page.getByTestId('btn-triad-apply').click();
    await page.waitForFunction(
      () =>
        window.__TUBECAD__!.store.activeCopilotGhost.value === null &&
        window.__TUBECAD__!.shell.sceneMgr.meshBuilder.ghostGroup.children.length === 0,
      undefined,
      { timeout: 10000 }
    );

    expect(consoleErrors, `Unexpected console errors: ${consoleErrors.join('; ')}`).toEqual([]);
    expect(pageErrors, `Unexpected page errors: ${pageErrors.join('; ')}`).toEqual([]);
  } finally {
    await srv.close();
  }
});
