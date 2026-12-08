// apps/web-lite/tests/e2e/w3_t9_surface_wave2_wasm.spec.ts
// Real Chromium WebGL2 E2E Verification for Surface / Sub-D Wave 2 (W2-S5 / GB-SF-W2-12):
// 1) Compiles TubeScript v5 (CurvedPatch + Dimensions + MultiRes LOD L1 + Power Shell 5.0 Variable-t/OpenFace + SubD3DCurve -> Sweep Ø8 mm)
// 2) Stages Ghost Preview (GPRE) -> verifies Three.js Surface mesh + surf_3d_curve BEDG bucket
// 3) Commits -> verifies Three.js B-Rep mesh, surf_3d_curve cyan overlay, LeftSceneBrowser B1 & B2
// 4) Calls all 4 Wave 2 RPCs (cad.surface_lod_info, cad.surface_dimension_check, cad.surface_curve3d_info, cad.surface_power_shell_check)
//    + cad.surface_export_step (0 6-pole edges) directly on live browser WASM worker
// 5) Asserts ZERO browser console errors and ZERO uncaught page errors + valid kernel-asset-manifest.json

import { expect, test } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

test('W3-T9: Surface Wave 2 PowerShell + LOD + Dims + SubD3DCurve->Sweep + TCMS surf_3d_curve + Live WASM RPCs & 0 Console Errors', async ({
  page,
}) => {
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (msg) => {
    if (msg.type() === 'error') consoleErrors.push(msg.text());
  });
  page.on('pageerror', (err) => pageErrors.push(String(err)));

  await waitForTubeCadBoot(page);

  const wave2Tx = compileTubeScript(
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0, name='E2eWave2Fairing')
ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}, {'id': 2, 'kind': 'VertexDistanceMm', 'vA': 0, 'vB': 4, 'targetValue': 168.0}])
ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.0), (1, 0.0, 0.0, 1.2)])
ws.subd_power_shell(feature=sf, thickness=2.5, inward=True, face_regions=[(0, 1), (1, 1), (14, 2), (15, 2)], region_thickness=[(1, 3.5), (2, 1.8)], open_faces=[6], enable_pinch_relief=True)
crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='E2eTrimCurve')
ws.sweep(path_sketch=crv, circular_diameter=8.0, name='E2eTrimSweep')
`,
    'W3_T9_SURFACE_WAVE2_E2E'
  );

  // 1. Stage Ghost Preview & verify Three.js GPRE renders Surface mesh + surf_3d_curve overlay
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
  }, wave2Tx);
  expect(ghostCheck.triCount).toBeGreaterThan(100);
  expect(ghostCheck.buckets).toEqual(expect.arrayContaining(['solid', 'surf_3d_curve']));

  // 2. Commit Wave 2 pipeline -> verify TCMS v1 Surface entity, surf_3d_curve BEDG bucket, and all 4 Wave 2 RPCs + STEP
  const commitCheck = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const res = await app.store.commitTransaction(tx, false);
    app.shell.sceneMgr.renderImmediate();
    const brep = app.shell.sceneMgr.meshBuilder.currentBrep;
    const bedgBuckets = app.shell.sceneMgr.meshBuilder.bedgGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
    const lod = await app.store.router.call<{ ok: boolean; maxActiveEditLevel: number; totalStoredDeltaCount: number }>(
      'cad.surface_lod_info',
      {}
    );
    const dim = await app.store.router.call<{ ok: boolean; totalConstraintCount: number; maxDistResidualMm: number }>(
      'cad.surface_dimension_check',
      {}
    );
    const crv = await app.store.router.call<{ ok: boolean; curveCount: number; maxDeviationMm: number }>(
      'cad.surface_curve3d_info',
      {}
    );
    const ps = await app.store.router.call<{ ok: boolean; piercedFaceCount: number; maxOuterSkinDriftMm: number }>(
      'cad.surface_power_shell_check',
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
      lod: lod.result,
      dim: dim.result,
      crv: crv.result,
      ps: ps.result,
      step: step.result,
    };
  }, wave2Tx);

  expect(commitCheck.ok).toBe(true);
  expect(commitCheck.triCount).toBeGreaterThan(100);
  expect(commitCheck.hasSurfaceFlag).toBe(true);
  expect(commitCheck.bedgBuckets).toEqual(expect.arrayContaining(['solid', 'surf_3d_curve']));
  expect(commitCheck.lod?.ok).toBe(true);
  expect(commitCheck.lod?.maxActiveEditLevel).toBe(1);
  expect(commitCheck.lod?.totalStoredDeltaCount).toBe(2);
  expect(commitCheck.dim?.ok).toBe(true);
  expect(commitCheck.dim?.totalConstraintCount).toBe(2);
  expect(commitCheck.dim?.maxDistResidualMm).toBeLessThanOrEqual(0.015);
  expect(commitCheck.crv?.ok).toBe(true);
  expect(commitCheck.crv?.curveCount).toBe(1);
  expect(commitCheck.crv?.maxDeviationMm).toBeLessThanOrEqual(0.015);
  expect(commitCheck.ps?.ok).toBe(true);
  expect(commitCheck.ps?.piercedFaceCount).toBeGreaterThanOrEqual(1);
  expect(commitCheck.ps?.maxOuterSkinDriftMm).toBeLessThanOrEqual(0.025);
  expect(commitCheck.step?.ok).toBe(true);
  expect(commitCheck.step?.byteLength).toBeGreaterThan(500);
  expect(commitCheck.step?.quasiUniformSixPoleCount).toBe(0);

  await expect(page.getByTestId('tree-body-B1')).toBeVisible();
  await expect(page.getByTestId('tree-body-B2')).toBeVisible();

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
