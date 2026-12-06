// apps/web-lite/tests/e2e/w3_t8_surface_subd_wasm.spec.ts
// Real Chromium WebGL2 E2E Verification for Surface / Sub-D Wave 1 (SF-S6 / GB-SF-12):
// 1) Compiles TubeScript v4 Sub-D fairing + Crease + Thicken 2.5 mm -> stages Ghost Preview (GPRE)
// 2) Commits Solid fairing -> verifies Three.js TCMS v1 Surface mesh + surf_crease BEDG bucket + LeftSceneBrowser B1
// 3) Calls cad.surface_thicken_check & cad.surface_export_step directly on live browser WASM worker (0 6-pole edges)
// 4) Asserts ZERO browser console errors and ZERO uncaught page errors + valid kernel-asset-manifest.json

import { expect, test } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

test('W3-T8: Surface Sub-D Fairing + Thicken 2.5 mm + TCMS Crease Overlay + Live WASM STEP & 0 Console Errors', async ({
  page,
}) => {
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (msg) => {
    if (msg.type() === 'error') consoleErrors.push(msg.text());
  });
  page.on('pageerror', (err) => pageErrors.push(String(err)));

  await waitForTubeCadBoot(page);

  const fairingTx = compileTubeScript(
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=220.0, size_y=160.0, nx=8, ny=6, bulge=18.0, name='E2eSubDFairing')
ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0, auto_fade_darts=True)
ws.subd_thicken(feature=sf, thickness=2.5, inward=True, rim='SoftBevel', preset='Normal')
`,
    'W3_T8_SUBD_FAIRING_E2E'
  );

  // 1. Stage Ghost Preview & verify Three.js GPRE renders Surface mesh + crease overlay
  const ghostCheck = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    await app.store.stageGhostTransaction(tx, false);
    app.shell.sceneMgr.renderImmediate();
    const gpre = app.shell.sceneMgr.meshBuilder.currentGpre;
    const buckets = app.shell.sceneMgr.meshBuilder.ghostGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
    return {
      triCount: gpre?.brep.triangleCount ?? 0,
      buckets,
    };
  }, fairingTx);
  expect(ghostCheck.triCount).toBeGreaterThan(100);
  expect(ghostCheck.buckets).toEqual(expect.arrayContaining(['solid', 'surf_crease']));

  // 2. Commit Surface fairing -> verify TCMS v1 Surface entity, Three.js brepMesh + surf_crease bucket, RPC tools
  const commitCheck = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const res = await app.store.commitTransaction(tx, false);
    app.shell.sceneMgr.renderImmediate();
    const brep = app.shell.sceneMgr.meshBuilder.currentBrep;
    const bedgBuckets = app.shell.sceneMgr.meshBuilder.bedgGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
    const thk = await app.store.router.call<{ ok: boolean; meanMeasuredThicknessMm: number }>(
      'cad.surface_thicken_check',
      {}
    );
    const step = await app.store.router.call<{ ok: boolean; byteLength: number; quasiUniformSixPoleCount: number }>(
      'cad.surface_export_step',
      { includeStepBase64: true }
    );
    return {
      ok: res.ok,
      triCount: brep?.triangleCount ?? 0,
      hasSurfaceFlag: Boolean(brep?.entities.some((e) => e.isSurfaceSubD)),
      bedgBuckets,
      thk: thk.result,
      step: step.result,
    };
  }, fairingTx);

  expect(commitCheck.ok).toBe(true);
  expect(commitCheck.triCount).toBeGreaterThan(100);
  expect(commitCheck.hasSurfaceFlag).toBe(true);
  expect(commitCheck.bedgBuckets).toEqual(expect.arrayContaining(['solid', 'surf_crease']));
  expect(commitCheck.thk?.ok).toBe(true);
  expect(commitCheck.thk?.meanMeasuredThicknessMm).toBeGreaterThan(2.0);
  expect(commitCheck.step?.ok).toBe(true);
  expect(commitCheck.step?.byteLength).toBeGreaterThan(500);
  expect(commitCheck.step?.quasiUniformSixPoleCount).toBe(0);

  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  // 3. Verify kernel-asset-manifest.json is synced & served cleanly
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

  expect(consoleErrors, `Unexpected browser console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Unexpected uncaught page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
