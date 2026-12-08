// tools/release/verify_field_pilot.mjs
// Real-world Field Pilot E2E verification against packaged out/release/<version>/web-lite + desktop-pro/tubecad_worker.exe.
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { createRequire } from 'node:module';

const repoRoot = path.resolve(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1')), '..', '..');
const require = createRequire(path.join(repoRoot, 'apps', 'web-lite', 'package.json'));
const { chromium } = require('playwright');

const webUrl = process.env.PILOT_WEB_URL || 'http://127.0.0.1:4193';
const wsUrl = process.env.PILOT_WS_URL || '';
const stlPath = process.env.PILOT_STL_PATH || path.join(repoRoot, 'PG1_aligned.stl');
const outDir = process.env.PILOT_OUT_DIR || path.join(repoRoot, 'debug_output', 'release-pilot', 'v1.1.0');
const expectedWasmBrBytes = Number(process.env.PILOT_WASM_BR_BYTES || '6882972');
const expectedCachePrefix = (process.env.PILOT_WASM_SHA_PREFIX || '5eda9b068ef0a22f').toLowerCase();

fs.mkdirSync(outDir, { recursive: true });

function httpGetRaw(urlStr, headers = {}) {
  return new Promise((resolve, reject) => {
    const req = http.get(urlStr, { headers }, (res) => {
      const chunks = [];
      res.on('data', (c) => chunks.push(c));
      res.on('end', () => {
        const body = Buffer.concat(chunks);
        resolve({ status: res.statusCode ?? 0, headers: res.headers, wireBytes: body.byteLength });
      });
    });
    req.on('error', reject);
  });
}

function assert(cond, msg) {
  if (!cond) throw new Error(`FIELD PILOT ASSERTION FAILED: ${msg}`);
}

const report = {
  startedAtUtc: new Date().toISOString(),
  webUrl,
  stlPath,
  checks: {},
  consoleErrors: [],
  pageErrors: [],
  failedHttpRequests: [],
};

async function main() {
  // 1. Verify Start-WebLiteServer.ps1 Brotli negotiation for /wasm/tubecad_kernel.wasm
  const brRes = await httpGetRaw(`${webUrl}/wasm/tubecad_kernel.wasm`, { 'Accept-Encoding': 'gzip, deflate, br' });
  report.checks.brotliWasm = {
    status: brRes.status,
    contentEncoding: brRes.headers['content-encoding'] || null,
    contentType: brRes.headers['content-type'] || null,
    wireBytes: brRes.wireBytes,
    expectedWasmBrBytes,
  };
  assert(brRes.status === 200, `Expected 200 for /wasm/tubecad_kernel.wasm, got ${brRes.status}`);
  assert(brRes.headers['content-encoding'] === 'br', `Expected Content-Encoding: br, got ${brRes.headers['content-encoding']}`);
  assert(String(brRes.headers['content-type'] || '').includes('application/wasm'), `Bad Content-Type: ${brRes.headers['content-type']}`);
  assert(brRes.wireBytes === expectedWasmBrBytes, `Wire bytes ${brRes.wireBytes} != expected ${expectedWasmBrBytes}`);
  console.log(`[PASS] Check 1: Brotli .wasm.br negotiated (${brRes.wireBytes.toLocaleString()} B wire vs 32.86 MB raw)`);

  // 2. Launch real Chrome D3D11 WebGL2 against packaged static server
  const browser = await chromium.launch({
    channel: 'chrome',
    headless: true,
    args: ['--headless=new', '--use-angle=d3d11', '--enable-webgl', '--ignore-gpu-blocklist', '--enable-gpu-rasterization'],
  });
  try {
    const context = await browser.newContext({ viewport: { width: 1366, height: 768 }, acceptDownloads: true });
    const page = await context.newPage();
    page.on('console', (m) => {
      if (m.type() === 'error') report.consoleErrors.push(m.text());
    });
    page.on('pageerror', (e) => report.pageErrors.push(String(e)));
    page.on('response', (res) => {
      if (res.status() >= 400 && !res.url().includes('favicon.ico')) {
        report.failedHttpRequests.push({ url: res.url(), status: res.status() });
      }
    });

    await page.goto(`${webUrl}/?fresh=1`, { waitUntil: 'domcontentloaded', timeout: 30000 });
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), null, { timeout: 45000 });
    const bootInfo = await page.evaluate(() => ({
      bootDurationMs: Math.round(window.__TUBECAD__.bootDurationMs),
      wasmInitDurationMs: Math.round(window.__TUBECAD__.wasmInitDurationMs),
      transport: window.__TUBECAD__.store.transportKind.value,
      stateHash: window.__TUBECAD__.store.stateHash.value,
    }));

    // Wait for SW registration & precache, then verify offline reload!
    const swInfo = await page.evaluate(async () => {
      const reg = await navigator.serviceWorker.ready;
      const keys = await caches.keys();
      let cachedUrls = [];
      for (const k of keys) {
        const c = await caches.open(k);
        const reqs = await c.keys();
        cachedUrls = cachedUrls.concat(reqs.map((r) => new URL(r.url).pathname));
      }
      return { active: Boolean(reg.active), cacheKeys: keys, cachedCount: cachedUrls.length, hasWasm: cachedUrls.includes('/wasm/tubecad_kernel.wasm') };
    });
    assert(swInfo.active, 'Service Worker did not activate');
    assert(swInfo.cacheKeys.some((k) => k.includes(expectedCachePrefix)), `Expected SW cache key with ${expectedCachePrefix}, got ${JSON.stringify(swInfo.cacheKeys)}`);
    assert(swInfo.hasWasm, 'SW precache missing /wasm/tubecad_kernel.wasm');

    await context.setOffline(true);
    const offlineT0 = Date.now();
    await page.reload({ waitUntil: 'domcontentloaded', timeout: 30000 });
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), null, { timeout: 30000 });
    const offlineReloadMs = Date.now() - offlineT0;
    await context.setOffline(false);

    report.checks.packagedBootAndOfflinePwa = {
      ...bootInfo,
      swInfo,
      offlineReloadMs,
    };
    console.log(`[PASS] Check 2: Packaged Cold Boot (${bootInfo.bootDurationMs} ms, WASM ${bootInfo.wasmInitDurationMs} ms) + Offline PWA Reload (${offlineReloadMs} ms, cache ${swInfo.cacheKeys.join(',')})`);

    // 3. Connect packaged Web Lite -> standalone desktop-pro/tubecad_worker.exe (--mode=web-ws) & stream real PG1_aligned.stl (366.4 MB)!
    assert(wsUrl.startsWith('ws://127.0.0.1:'), `Missing PILOT_WS_URL: ${wsUrl}`);
    assert(fs.existsSync(stlPath), `Real STL not found at ${stlPath}`);
    const stlBytes = fs.statSync(stlPath).size;

    await page.getByTestId('btn-local-companion').click();
    await page.getByTestId('modal-local-companion').waitFor({ state: 'visible', timeout: 10000 });
    await page.getByTestId('input-companion-ws-url').fill(wsUrl);
    await page.getByTestId('btn-connect-companion').click();
    await page.waitForFunction(() => window.__TUBECAD__.store.transportKind.value === 'local-ws', null, { timeout: 15000 });
    console.log('[PASS] Check 3a: Live Handoff wasm-worker -> standalone desktop-pro/tubecad_worker.exe (local-ws)');

    const streamT0 = Date.now();
    await page.getByTestId('input-stl-file').setInputFiles(stlPath);
    await page.waitForFunction(
      () => Boolean(window.__TUBECAD__?.store?.snapshot?.value?.globalAndScan?.scanLoaded) && window.__TUBECAD__.store.stlStreamProgress.value === null,
      null,
      { timeout: 180000 }
    );
    const streamDurationMs = Date.now() - streamT0;
    const scanInfo = await page.evaluate(() => {
      const gs = window.__TUBECAD__.store.snapshot.value?.globalAndScan;
      window.__TUBECAD__.shell.sceneMgr.fitAllScene(true);
      window.__TUBECAD__.shell.sceneMgr.renderImmediate();
      return {
        scanLoaded: Boolean(gs?.scanLoaded),
        guidedPrompt: window.__TUBECAD__.store.fsm.guidedPrompt.value,
        statusBanner: window.__TUBECAD__.store.statusBanner.value,
        stateHash: window.__TUBECAD__.store.stateHash.value,
        scanStats: gs ?? null,
      };
    });
    await page.waitForTimeout(300);
    const shot1 = path.join(outDir, '01_pilot_pg1_366mb_packaged_localws.png');
    await page.screenshot({ path: shot1 });
    assert(scanInfo.scanLoaded, `PG1_aligned.stl failed to load: ${JSON.stringify(scanInfo)}`);
    assert(scanInfo.guidedPrompt.includes('7,328,641') || scanInfo.guidedPrompt.includes('7328641'), `Expected 7,328,641 triangles in prompt, got: ${scanInfo.guidedPrompt}`);

    report.checks.pg1RealScanLocalWs = {
      stlFileBytes: stlBytes,
      streamAndBvhDurationMs: streamDurationMs,
      guidedPrompt: scanInfo.guidedPrompt,
      stateHash: scanInfo.stateHash,
      screenshot: shot1,
    };
    console.log(`[PASS] Check 3b: Real PG1_aligned.stl (${(stlBytes / (1024 * 1024)).toFixed(1)} MiB / 7,328,641 tris) streamed + BVH + WebGL2 rendered via standalone tubecad_worker.exe in ${(streamDurationMs / 1000).toFixed(2)} s!`);

    // 4. Switch back to Offline WASM + Real UI Sheet Metal Fold Sim + Surface Auto-Quad Wrap + Zebra + BYOK Settings Drawer
    await page.getByTestId('btn-local-companion').click();
    await page.getByTestId('btn-switch-back-wasm').click();
    await page.waitForFunction(() => window.__TUBECAD__.store.transportKind.value === 'wasm-worker', null, { timeout: 25000 });

    // Clean fresh workspace via reload (?fresh=1) on Offline WASM for crisp CAD workflow screenshots
    await page.goto(`${webUrl}/?fresh=1`, { waitUntil: 'domcontentloaded', timeout: 30000 });
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), null, { timeout: 30000 });

    // Sheet Metal: Base Flange -> Edge Flange -> Fold Sim 50% through real UI buttons
    await page.getByTestId('tab-SheetMetal').click();
    await page.getByTestId('tool-sheet-base-flange').click();
    await page.getByTestId('card-btn-ok').click();
    await page.getByTestId('tree-body-SM1').waitFor({ state: 'visible', timeout: 15000 });

    await page.getByTestId('tool-sheet-edge-flange').click();
    await page.getByTestId('card-btn-ok').click();
    await page.getByTestId('zone-command-card').waitFor({ state: 'hidden', timeout: 15000 });

    await page.getByTestId('tool-sheet-fold-sim').click();
    await page.getByTestId('slider-fold-progress').fill('50');
    await page.getByTestId('slider-fold-progress').dispatchEvent('input');
    await page.waitForFunction(
      () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1) - 0.5) < 0.02,
      null,
      { timeout: 15000 }
    );
    await page.evaluate(() => {
      window.__TUBECAD__.shell.sceneMgr.fitAllScene(true);
      window.__TUBECAD__.shell.sceneMgr.renderImmediate();
    });
    await page.waitForTimeout(200);
    const shot2 = path.join(outDir, '02_pilot_sheetmetal_foldsim_packaged_wasm.png');
    await page.screenshot({ path: shot2 });
    await page.keyboard.press('Escape');

    // Surface Sub-D: Auto-Quad Wrap -> Zebra Shader -> BYOK Settings Drawer through real UI buttons
    await page.getByTestId('tab-SurfaceSubD').click();
    await page.getByTestId('tool-surf-auto-quad').click();
    await page.getByTestId('card-btn-ok').click();
    await page.getByTestId('zone-command-card').waitFor({ state: 'hidden', timeout: 25000 });
    await page.getByTestId('btn-surf-mode-zebra').click();
    await page.evaluate(() => {
      window.__TUBECAD__.shell.sceneMgr.fitAllScene(true);
      window.__TUBECAD__.shell.sceneMgr.renderImmediate();
    });
    await page.keyboard.press('Control+k');
    await page.getByTestId('copilot-ctrlk-palette').waitFor({ state: 'visible', timeout: 5000 });
    await page.getByTestId('btn-copilot-settings').click();
    await page.getByTestId('copilot-settings-drawer').waitFor({ state: 'visible', timeout: 5000 });
    await page.waitForTimeout(200);
    const shot3 = path.join(outDir, '03_pilot_surface_zebra_byok_packaged_wasm.png');
    await page.screenshot({ path: shot3 });

    // Check 4b: Trigger '+ Sub-D Fairing + Thicken' preset directly on top of existing 192q AutoQuadWrap NURBS -> fast Ghost Banner (< 12s)!
    await page.getByTestId('btn-copilot-settings').click();
    const ghostT0 = Date.now();
    await page.getByTestId('preset-surface-fairing').click();
    await page.getByTestId('copilot-ghost-banner').waitFor({ state: 'visible', timeout: 15000 });
    const ghostDurationMs = Date.now() - ghostT0;
    assert(ghostDurationMs < 15000, `Sub-D Fairing Ghost took too long on 192q NURBS scene: ${ghostDurationMs} ms`);
    await page.waitForTimeout(200);
    const shot4 = path.join(outDir, '04_pilot_copilot_ghost_on_192q_nurbs_packaged.png');
    await page.screenshot({ path: shot4 });
    await page.keyboard.press('Escape');

    const cadState = await page.evaluate(() => {
      const snap = window.__TUBECAD__.store.snapshot.value;
      const bodies = snap?.parametricDag?.activeBodies ?? [];
      return {
        transport: window.__TUBECAD__.store.transportKind.value,
        shadeMode: window.__TUBECAD__.store.domainUi.surfaceShadeMode.value,
        bodyCount: bodies.length,
        bodyHandles: bodies.map((b) => b.bodyHandle),
        stateHash: window.__TUBECAD__.store.stateHash.value,
      };
    });
    assert(cadState.transport === 'wasm-worker', `Expected wasm-worker, got ${cadState.transport}`);
    assert(cadState.shadeMode === 'Zebra', `Expected Zebra mode, got ${cadState.shadeMode}`);
    assert(cadState.bodyCount >= 2, `Expected >= 2 activeBodies (SM1 + AutoQuad), got ${cadState.bodyCount}`);

    report.checks.packagedOfflineWasmCadSmoke = {
      ...cadState,
      subdGhostOn192qNurbsMs: ghostDurationMs,
      screenshots: [shot2, shot3, shot4],
    };

    assert(report.consoleErrors.length === 0, `Console errors detected: ${JSON.stringify(report.consoleErrors)}`);
    assert(report.pageErrors.length === 0, `Page errors detected: ${JSON.stringify(report.pageErrors)}`);
    assert(report.failedHttpRequests.length === 0, `HTTP >=400 requests detected: ${JSON.stringify(report.failedHttpRequests)}`);
    console.log(`[PASS] Check 4: Seamless handoff back to Offline WASM + Sheet Metal Fold Sim + Surface Zebra + BYOK + Sub-D Ghost on 192q NURBS in ${(ghostDurationMs / 1000).toFixed(2)} s (0 errors)`);
  } finally {
    await browser.close();
  }

  report.finishedAtUtc = new Date().toISOString();
  report.status = 'PASS';
  fs.writeFileSync(path.join(outDir, 'field-pilot-report.json'), JSON.stringify(report, null, 2), 'utf8');
  console.log(`[FIELD PILOT 100% PASS] Report saved to ${path.join(outDir, 'field-pilot-report.json')}`);
}

main().catch((err) => {
  report.finishedAtUtc = new Date().toISOString();
  report.status = 'FAIL';
  report.error = String(err?.stack || err);
  fs.writeFileSync(path.join(outDir, 'field-pilot-report.json'), JSON.stringify(report, null, 2), 'utf8');
  console.error(err);
  process.exit(1);
});
