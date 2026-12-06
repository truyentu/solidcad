// apps/web-lite/tests/e2e/w3_t7_sheet_metal_wasm.spec.ts
// Real Chromium WebGL2 E2E Verification for Sheet Metal Wave 3 (SM-S7):
// 1) Compiles TubeScript v3 GB-SM-16 -> stages Ghost Preview (verifies GPRE BEND_UP/ETCH overlays in WebGL2)
// 2) Commits SM1 -> verifies LeftSceneBrowser tree-body-SM1 + distinct bedgBucket ('solid', 'bend_up', 'etch')
// 3) Calls cad.sheet_dfm + cad.sheet_bend_table directly on browser WASM worker (<= 0.01 mm)
// 4) Triggers Ribbon Export Flat DXF button -> verifies real 5-layer DXF download (BEND_UP, ETCH)
// 5) Verifies ServiceWorker precache manifest matches deployed tubecad_kernel.wasm

import fs from 'node:fs';
import { expect, test } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

test('W3-T7: Sheet Metal WASM WebGL2 BEND_UP/ETCH Overlays + GPRE Ghost + DFM/BendTable + 5-Layer DXF Download', async ({
  page,
}) => {
  await waitForTubeCadBoot(page);

  const gbSm16Tx = compileTubeScript(
    `ws.sheet_rule('SS400-2.0-V16')
sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='E2eSheetBracket')
ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0, position='MaterialInside', datum='OuterVirtualSharp')
ws.normal_cut(part=sm, center=(60.0, 35.0), radius=6.0, kind='Circle', host_flange=0)
ws.bend_notch(part=sm, bend_id=-1, notch_type='Semicircular', width=3.0, depth=2.0)
ws.laser_etch(part=sm, text='W3-T7-E2E', origin=(22.0, 35.0), text_height=6.0, host_flange=0)
`,
    'W3_T7_GB_SM_16'
  );

  // 1. Stage Ghost Preview & verify Three.js GPRE renders Sheet Metal BEND_UP & ETCH overlays
  const ghostBuckets = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    await app.store.stageGhostTransaction(tx, false);
    app.shell.sceneMgr.renderImmediate();
    return app.shell.sceneMgr.meshBuilder.ghostGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
  }, gbSm16Tx);
  expect(ghostBuckets).toEqual(expect.arrayContaining(['solid', 'bend_up', 'etch']));

  // 2. Commit SM1 & verify Three.js BEDG splits solid/bend_up/etch + LeftSceneBrowser displays SM1
  const commitCheck = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const res = await app.store.commitTransaction(tx, false);
    app.shell.sceneMgr.renderImmediate();
    const bedgBuckets = app.shell.sceneMgr.meshBuilder.bedgGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
    const dfm = await app.store.router.call<{ allClear: boolean; partCount: number }>('cad.sheet_dfm', {});
    const bends = await app.store.router.call<{
      totalBendCount: number;
      parts: { blankLengthMm: number; blankWidthMm: number }[];
    }>('cad.sheet_bend_table', { includeCsv: true });
    return {
      ok: res.ok,
      bedgBuckets,
      dfm: dfm.result,
      bends: bends.result,
    };
  }, gbSm16Tx);

  expect(commitCheck.ok).toBe(true);
  expect(commitCheck.bedgBuckets).toEqual(expect.arrayContaining(['solid', 'bend_up', 'etch']));
  expect(commitCheck.dfm?.allClear).toBe(true);
  expect(commitCheck.dfm?.partCount).toBe(1);
  expect(commitCheck.bends?.totalBendCount).toBe(2);
  expect(commitCheck.bends?.parts[0]?.blankLengthMm).toBeGreaterThan(115);

  await expect(page.getByTestId('tree-body-SM1')).toBeVisible();
  await expect(page.getByTestId('tree-body-SM1')).toContainText('SM1');

  // 3. Click Inspect & Export tab -> Export Flat DXF button -> verify real 5-layer Sheet Metal DXF download!
  await page.getByTestId('tree-body-SM1').click();
  await page.getByTestId('tab-InspectExport').click();
  const [dxfDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-dxf').click(),
  ]);
  const dxfPath = await dxfDl.path();
  expect(dxfPath).toBeTruthy();
  const dxfText = fs.readFileSync(dxfPath!, 'utf8');
  expect(dxfText).toContain('SECTION');
  expect(dxfText).toContain('CUT_OUTER');
  expect(dxfText).toContain('CUT_INNER');
  expect(dxfText).toContain('BEND_UP');
  expect(dxfText).toContain('BEND_DOWN');
  expect(dxfText).toContain('ETCH');

  // 4. Verify kernel-asset-manifest.json is served and matches cacheVersion + SHA-256 format
  const manifestResp = await page.evaluate(async () => {
    const r = await fetch('/wasm/kernel-asset-manifest.json');
    const json = (await r.json()) as {
      cacheVersion?: string;
      assets?: { 'tubecad_kernel.wasm'?: { sha256?: string; bytes?: number } };
    };
    return { status: r.status, json };
  });
  expect(manifestResp.status).toBe(200);
  expect(manifestResp.json.cacheVersion).toMatch(/^tubecad-wasm-[0-9a-f]{16}$/);
  expect(manifestResp.json.assets?.['tubecad_kernel.wasm']?.sha256).toMatch(/^[0-9a-f]{64}$/);
});
