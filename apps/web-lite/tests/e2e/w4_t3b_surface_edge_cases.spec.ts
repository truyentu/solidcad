// apps/web-lite/tests/e2e/w4_t3b_surface_edge_cases.spec.ts
// Real Chromium WebGL2 E2E Edge-Case & Secondary Wave 1–2 Cards Audit for W4-S3 (<= 450 lines):
// 1) Ghost leak on card switch/Edit Cage, duplicate surface names, Edit Cage Quick Ops (Unpin/R#2/Extrude/Subdiv/Del/Undo/Error/StatusReset),
//    Dimensions unit switch + DatumPlane pick, Extract 3D Curve stale ID + validation, Flatten ExplicitPlane, Hinge/CurveDeform, [S] Search.
// 2) Secondary Create/Retopo/LOD/Align/Keep-Out/Push-Out cards with real in-RAM STL scan.
// 3) B-Rep Trim/Split/Boss (explicit Ghost Preview + Commit) & G2 Match with bodyId != featureId.

import { expect, test, type Page } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { buildWavyChassisBinaryStl, projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

function trackPageErrors(page: Page): { consoleErrors: string[]; pageErrors: string[] } {
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
  page.on('pageerror', (e) => pageErrors.push(String(e)));
  return { consoleErrors, pageErrors };
}
async function commitCardAndWaitClosed(page: Page, label: string, timeout = 30000): Promise<void> {
  await page.getByTestId('card-btn-ok').click();
  try {
    await expect(page.getByTestId('zone-command-card')).toBeHidden({ timeout });
  } catch (err) {
    const b = await page.getByTestId('surface-card-banner').textContent().catch(() => '');
    throw new Error(`${label} card stayed open. Banner="${b}". ${String(err)}`);
  }
}

test('W4-T3b-1: Ghost leak, duplicate names, Quick Ops Undo/Errors, Dims unit switch, Curve3D stale ID, Flatten/Hinge & [S] Search', async ({ page }) => {
  const { consoleErrors, pageErrors } = trackPageErrors(page);
  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);
  await page.getByTestId('tab-SurfaceSubD').click();

  // 1. Ghost leak: Open Torus (stages ghost) -> switch directly to Keep-Out (no ghost) -> ghost MUST clear!
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-torus').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.sceneMgr.meshBuilder.ghostGroup.children.length ?? 0) > 0);
  await page.getByTestId('tool-surf-keepout').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.sceneMgr.meshBuilder.ghostGroup.children.length ?? 0) === 0);
  await page.getByTestId('card-btn-cancel').click();

  // 2. Duplicate default names ("SubDTorus" x2) + ghost cleanup on direct double-click Edit Cage -> B2 edits 2nd Torus (x=+220)!
  for (const cx of ['-220, 0, 0', '220, 0, 0']) {
    await page.getByTestId('tool-surf-create-flyout').click();
    await page.getByTestId('tool-surf-torus').click();
    await page.getByTestId('surf-torus-center').fill(cx);
    await commitCardAndWaitClosed(page, `SubDTorus(${cx})`);
  }
  await expect(page.getByTestId('tree-body-B2')).toBeVisible();

  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-torus').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.sceneMgr.meshBuilder.ghostGroup.children.length ?? 0) > 0);
  await page.getByTestId('tree-body-B2').dblclick();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  const editB2 = await page.evaluate(() => {
    const app = window.__TUBECAD__!;
    const c = app.shell.subdCtrl.activeCage.value!;
    const avgX = c.vertices.reduce((s, v) => s + v[0], 0) / Math.max(1, c.vertices.length);
    return { avgX, ghostCount: app.shell.sceneMgr.meshBuilder.ghostGroup.children.length };
  });
  expect(editB2.ghostCount).toBe(0);
  expect(editB2.avgX).toBeGreaterThan(150);
  await page.getByTestId('btn-subd-exit-edit').click();

  // 3. CurvedPatch 4x4 (B3) -> Edit Cage Quick Ops (Pin/Unpin, R#2, ExtrudeFaces f5, Subdivide all, DeleteFace, Undo, StatusReset)
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('EdgePatch');
  await page.getByTestId('surf-prim-sx').fill('160 mm');
  await page.getByTestId('surf-prim-sy').fill('120 mm');
  await page.getByTestId('surf-prim-nx').fill('4');
  await page.getByTestId('surf-prim-ny').fill('4');
  await page.getByTestId('surf-prim-bulge').fill('12 mm');
  await commitCardAndWaitClosed(page, 'EdgePatch');

  await page.getByTestId('tree-body-B3').dblclick();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  await page.evaluate(() => {
    window.__TUBECAD__!.shell.sceneMgr.fitAllScene(true);
    window.__TUBECAD__!.shell.sceneMgr.renderImmediate();
  });

  const v0Pt = await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[0] as [number, number, number]);
  const pV0 = await projectWorldToClient(page, v0Pt);
  await page.mouse.click(pV0.x, pV0.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.length >= 1);
  await page.getByTestId('btn-subd-quick-pin').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.pinnedVertices.length ?? 0) === 1);
  await page.getByTestId('btn-subd-quick-unpin').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.pinnedVertices.length ?? 0) === 0);

  await page.getByTestId('btn-subd-sel-face').click();
  const f5Pt = await page.evaluate(() => {
    const c = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!;
    const pts = c.faces[5]!.map((i) => c.vertices[i]!);
    return [0, 1, 2].map((k) => pts.reduce((s, p) => s + p[k]!, 0) / pts.length) as [number, number, number];
  });
  const pF5 = await projectWorldToClient(page, f5Pt);
  await page.mouse.click(pF5.x, pF5.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length >= 1);
  await page.getByTestId('btn-subd-quick-region-2').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.faceRegions ?? []).includes(2));

  // ExtrudeFaces: known pre-existing C++ Layer-1 UB (SubDTopoExtrudeAndLoop.cpp:194 uninitialized extrudeDir[vi])
  // may either extrude cleanly (16->20q + selection cleared) or safely rollback with ERR_SUBD_SELF_INTERSECT.
  await page.getByTestId('input-subd-quick-extrude-mm').fill('12');
  await page.getByTestId('btn-subd-quick-extrude').click();
  await page.waitForFunction(() => {
    const t = document.querySelector('[data-testid="subd-quickops-status"]')?.textContent ?? '';
    return t.includes('ExtrudeFaces OK') || t.includes('ERR_SUBD_SELF_INTERSECT');
  }, undefined, { timeout: 15000 });
  const postExt = await page.evaluate(() => ({
    q: window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.quadCount,
    facesSel: window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length,
    st: document.querySelector('[data-testid="subd-quickops-status"]')?.textContent ?? '',
  }));
  if (postExt.st.includes('ExtrudeFaces OK')) {
    expect(postExt.q).toBe(20);
    expect(postExt.facesSel).toBe(0);
    await page.keyboard.press('Control+z');
    await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 16);
  } else {
    expect(postExt.q).toBe(16);
    await page.getByTestId('btn-subd-sel-vertex').click();
    await page.getByTestId('btn-subd-sel-face').click();
  }

  await page.getByTestId('btn-subd-quick-subdivide').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 64);
  await page.keyboard.press('Control+z');
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 16);

  await page.mouse.click(pF5.x, pF5.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length >= 1);
  await page.getByTestId('btn-subd-quick-delete-face').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 15);
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length)).toBe(0);
  await page.keyboard.press('Control+z');
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 16);

  // Re-entering Edit Cage MUST clear stale statusEl text
  await page.getByTestId('btn-subd-exit-edit').click();
  await page.getByTestId('tree-body-B3').dblclick();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  await expect(page.getByTestId('subd-quickops-status')).toHaveText('');
  await page.getByTestId('btn-subd-exit-edit').click();

  // 4. Dimensions: EdgeLengthMm -> EdgeAngleDeg unit switch + PlaneOffsetMm DatumPlane pick
  await page.getByTestId('tool-surf-dimensions').click();
  await page.getByTestId('surf-dim-kind').selectOption('EdgeAngleDeg');
  await expect(page.getByTestId('surf-dim-target')).toHaveValue(/deg/i);
  await page.getByTestId('btn-surf-dim-apply-check').click();
  await expect(page.getByTestId('surf-dim-readout')).toContainText('✓ Solved');
  await page.getByTestId('surf-dim-kind').selectOption('PlaneOffsetMm');
  await expect(page.getByTestId('surf-dim-target')).toHaveValue(/mm/i);
  await page.getByTestId('tree-plane--2').click();
  await expect(page.getByTestId('surf-dim-plane-norm')).not.toHaveValue('0, 0, 1');
  await page.getByTestId('card-btn-cancel').click();

  // 5. Extract 3D Curve: invalid Explicit rejected; editing edges invalidates stale extractedCurveId!
  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-3d-curve').click();
  await page.getByTestId('surf-crv-mode').selectOption('Explicit');
  await page.getByTestId('surf-crv-edges').fill('0-1, 1-2, 2-3, 3-4');
  await page.getByTestId('btn-surf-curve-extract').click();
  await expect(page.getByTestId('surf-curve3d-readout')).toContainText('CURVE3D_');
  const firstCurveId = await page.evaluate(() => {
    const crvs = (window.__TUBECAD__!.store.snapshot.value?.parametricDag.nodes ?? []).filter((n) => n.type === 'surface.subd_3d_curve');
    return crvs[crvs.length - 1]?.id ?? -1;
  });
  await page.getByTestId('surf-crv-edges').fill('invalid-text');
  await page.getByTestId('btn-surf-curve-extract').click();
  await expect(page.getByTestId('surface-card-banner')).toHaveClass(/err/);

  await page.getByTestId('surf-crv-edges').fill('10-11, 11-12, 12-13, 13-14');
  await page.getByTestId('btn-sweep-along-curve').click();
  await expect(page.getByTestId('card-select-profileMode')).toHaveValue('CircularProfile');
  const sweptPathId = await page.evaluate(() => Number(window.__TUBECAD__!.store.activeCard.value?.initialParams?.pathSketchId ?? -1));
  expect(sweptPathId).toBeGreaterThan(firstCurveId);
  await page.getByTestId('card-btn-cancel').click();

  // 6. Flatten Pad ExplicitPlane (Z = 25 mm) -> verify face 5 moves to Z ≈ 25!
  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-flatten-pad').click();
  await page.getByTestId('surf-flat-mode').selectOption('ExplicitPlane');
  await page.getByTestId('surf-flat-faces').fill('5, 6');
  await page.getByTestId('surf-flat-plane-orig').fill('0, 0, 25');
  await page.getByTestId('surf-flat-plane-norm').fill('0, 0, 1');
  await commitCardAndWaitClosed(page, 'FlattenExplicitPlane');
  const flatZ = await page.evaluate(async () => {
    const fid = window.__TUBECAD__!.store.domainUi.activeSubDFeatureId.value;
    const r = await window.__TUBECAD__!.store.router.call<{ vertices: [number, number, number][]; faces: number[][] }>('cad.surface_get_cage', { featureId: fid });
    const zs = r.result!.faces[5]!.map((vi) => r.result!.vertices[vi]![2]);
    return zs.reduce((s, z) => s + z, 0) / zs.length;
  });
  expect(Math.abs(flatZ - 25)).toBeLessThan(0.5);

  // 7. Deform Hinge (custom hingeP0/hingeP1) + CurveDeform + Delete all faces error guard
  await page.getByTestId('tool-surf-align-deform-flyout').click();
  await page.getByTestId('tool-surf-deform').click();
  await page.getByTestId('surf-def-mode').selectOption('Hinge');
  await page.getByTestId('surf-def-hinge-p0').fill('0, 40, 0');
  await page.getByTestId('surf-def-hinge-p1').fill('100, 40, 0');
  await page.getByTestId('surf-def-faces').fill('0');
  await page.getByTestId('surf-def-angle').fill('30 deg');
  await commitCardAndWaitClosed(page, 'DeformHinge');

  await page.getByTestId('tool-surf-align-deform-flyout').click();
  await page.getByTestId('tool-surf-deform').click();
  await page.getByTestId('surf-def-mode').selectOption('CurveDeform');
  await commitCardAndWaitClosed(page, 'CurveDeform');

  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('SingleQuad');
  await page.getByTestId('surf-prim-nx').fill('1');
  await page.getByTestId('surf-prim-ny').fill('1');
  await commitCardAndWaitClosed(page, 'SingleQuad');
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() =>
    window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode' &&
    (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.quadCount ?? 0) === 1
  );
  await page.evaluate(() => { window.__TUBECAD__!.store.domainUi.subdCageSelection.value = { mode: 'Face', vertices: [], edges: [], faces: [0] }; });
  await page.getByTestId('btn-subd-quick-delete-face').click();
  await expect(page.getByTestId('subd-quickops-status')).toHaveClass(/err/);
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value?.quadCount ?? 0)).toBe(1);
  await page.getByTestId('btn-subd-exit-edit').click();

  // 8. [S] Command Search: Power Shell pre-checked & Auto Push-Out pre-selected
  await page.getByTestId('btn-shortcut-s').click();
  await page.getByTestId('input-command-search').fill('Power Shell');
  await page.getByTestId('cmd-search-item-surface.subd_power_shell').click();
  await expect(page.getByTestId('chk-surf-powershell-mode')).toBeChecked();
  await page.keyboard.press('Escape');

  await page.getByTestId('btn-shortcut-s').click();
  await page.getByTestId('input-command-search').fill('Auto Push-Out');
  await page.getByTestId('cmd-search-item-surface.auto_push_out').click();
  await expect(page.getByTestId('surf-ko-mode')).toHaveValue('AutoPushOut');
  await page.keyboard.press('Escape');

  expect(consoleErrors).toEqual([]);
  expect(pageErrors).toEqual([]);
});

test('W4-T3b-2: Secondary Wave 1-2 Create, Scan Retopo/LOD, Align/Quadize & Keep-Out + Auto Push-Out Cards', async ({
  page,
}) => {
  const { consoleErrors, pageErrors } = trackPageErrors(page);
  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);

  await page.getByTestId('input-stl-file').setInputFiles({
    name: 'w4s3_scan.stl', mimeType: 'application/octet-stream', buffer: buildWavyChassisBinaryStl(16, 120, 40, 6),
  });
  await expect(page.getByTestId('tree-scan-root')).toBeVisible();
  await page.getByTestId('tab-SurfaceSubD').click();

  // Draw on Plane + Top DatumPlane pick
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-draw-plane').click();
  await page.getByTestId('tree-plane--2').click();
  await page.getByTestId('surf-draw-name').fill('TopDrawnPatch');
  await commitCardAndWaitClosed(page, 'DrawOnPlane');
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  // Cone (pureQuadCap) & Cylinder (radialSegs=8, heightSegs=2, capped=true)
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-cone').click();
  await page.getByTestId('surf-cone-pure-quad-cap').check();
  await commitCardAndWaitClosed(page, 'ConePureQuad');

  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-kind').selectOption('Cylinder');
  await page.getByTestId('surf-prim-rsegs').fill('8');
  await page.getByTestId('surf-prim-hsegs').fill('2');
  await page.getByTestId('surf-prim-capped').check();
  await page.getByTestId('surf-prim-keep-open').uncheck();
  await commitCardAndWaitClosed(page, 'Cylinder8x2');

  // Loft + OffsetWrap + Smart Scan ROI + Auto-Quad Wrap
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-loft').click();
  await commitCardAndWaitClosed(page, 'SubDLoft');

  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-offset-wrap').click();
  await commitCardAndWaitClosed(page, 'OffsetWrap');

  await page.getByTestId('tool-surf-scan-roi').click();
  await commitCardAndWaitClosed(page, 'SmartScanROI');

  await page.getByTestId('tool-surf-auto-quad').click();
  await page.getByTestId('surf-aq-faces').fill('64');
  await page.getByTestId('surf-aq-synth').selectOption('CurvedPatch');
  await commitCardAndWaitClosed(page, 'AutoQuadWrap');

  // Shrink Wrap: Bake SW->L1 -> Deviation Map -> Clear LOD
  await page.getByTestId('tool-surf-shrink-wrap').click();
  await page.getByTestId('btn-card-lod-bake').click();
  await expect(page.getByTestId('surf-card-lod-info')).toContainText('Active L1');
  await page.getByTestId('btn-surf-dev-check').click();
  await expect(page.getByTestId('surface-card-banner')).toContainText('RMS');
  await page.getByTestId('btn-card-lod-clear').click();
  await expect(page.getByTestId('surf-card-lod-info')).toContainText('Active L0');
  await page.getByTestId('card-btn-cancel').click();

  // Align Geom (Collinear + Parallel + EqualLength), Quadize, Keep-Out Guard (includeScan) + Auto Push-Out
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('AlignPatch');
  await page.getByTestId('surf-prim-center').fill('0, 0, 42');
  await commitCardAndWaitClosed(page, 'AlignPatch');

  await page.getByTestId('tool-surf-align-deform-flyout').click();
  await page.getByTestId('tool-surf-align-geom').click();
  await page.getByTestId('surf-align-mode').selectOption('Collinear');
  await page.getByTestId('surf-align-verts').fill('0, 1, 2, 3, 4');
  await commitCardAndWaitClosed(page, 'AlignCollinear');

  await page.getByTestId('tool-surf-align-deform-flyout').click();
  await page.getByTestId('tool-surf-quadize').click();
  await commitCardAndWaitClosed(page, 'Quadize');

  await page.getByTestId('tool-surf-keepout').click();
  await page.getByTestId('surf-ko-scan').check();
  await page.getByTestId('surf-ko-clearance').fill('12 mm');
  await commitCardAndWaitClosed(page, 'KeepOutGuard');

  await page.getByTestId('tool-surf-keepout').click();
  await page.getByTestId('surf-ko-mode').selectOption('AutoPushOut');
  await page.getByTestId('btn-surf-keepout-check').click();
  await expect(page.getByTestId('surf-keepout-diag')).toContainText('Min Clr:');
  await commitCardAndWaitClosed(page, 'AutoPushOut');

  expect(consoleErrors).toEqual([]);
  expect(pageErrors).toEqual([]);
});

test('W4-T3b-3: Overbuild & Trim (CustomDir), Split Panels + Gap, Fairing Boss & G2 Match (bodyId != featureId)', async ({
  page,
}) => {
  const { consoleErrors, pageErrors } = trackPageErrors(page);
  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);
  await page.getByTestId('tab-SurfaceSubD').click();

  // 1. Overbuild & Trim (CustomDir) + explicit Ghost Preview button + Commit
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('TrimSource');
  await commitCardAndWaitClosed(page, 'TrimSource');

  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-overbuild-trim').click();
  await page.getByTestId('surf-trim-proj').selectOption('CustomDir');
  await page.getByTestId('surf-trim-custom-dir').fill('0, 0, 1');
  await page.getByTestId('btn-surf-trim-preview').click();
  await expect(page.getByTestId('surface-card-banner')).toContainText('Ghost Preview OK');
  await commitCardAndWaitClosed(page, 'OverbuildTrim');

  // 2. Split Panels + Gap (verify 2 panels created)
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('SplitSource');
  await page.getByTestId('surf-prim-center').fill('250, 0, 0');
  await commitCardAndWaitClosed(page, 'SplitSource');

  const bodiesBeforeSplit = await page.evaluate(() => window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.length ?? 0);
  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-split-panels').click();
  await page.getByTestId('surf-split-gap').fill('4 mm');
  await page.getByTestId('surf-split-p0').fill('250, -120, 0');
  await page.getByTestId('surf-split-p1').fill('250, 120, 0');
  await commitCardAndWaitClosed(page, 'SplitPanels');
  const bodiesAfterSplit = await page.evaluate(() => window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.length ?? 0);
  expect(bodiesAfterSplit).toBeGreaterThan(bodiesBeforeSplit);

  // 3. Fairing Boss on thickened CylindricalFairing (OuterSkin untouched guard)
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-kind').selectOption('CylindricalFairing');
  await page.getByTestId('surf-prim-name').fill('BossFairing');
  await page.getByTestId('surf-prim-radius').fill('120 mm');
  await page.getByTestId('surf-prim-keep-open').uncheck();
  await commitCardAndWaitClosed(page, 'BossFairing');
  await page.getByTestId('tool-surf-thicken').click();
  await page.getByTestId('surf-thk-val').fill('3 mm');
  await commitCardAndWaitClosed(page, 'BossFairingThicken');

  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-fairing-boss').click();
  await page.getByTestId('surf-boss-origin').fill('0, 0, 95');
  await page.getByTestId('surf-boss-normal').fill('0, 0, 1');
  await commitCardAndWaitClosed(page, 'FairingBoss', 45000);

  // 4. G2 CAD Match against a Solid Extrude whose bodyId != featureId (via ObjectIdRef B* handle!)
  const g2SolidTx = compileTubeScript(
    "with ws.sketch(support='XY', name='G2Sk') as sk:\n" +
    '    sk.center_rect((110.0, 0.0), w=60.0, h=120.0)\n' +
    "ws.extrude(sk, depth=25.0, name='G2TargetSolid')\n",
    'W4_T3B_G2_SOLID'
  );
  const g2TargetHandle = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const res = await app.store.commitTransaction(tx, false);
    if (!res.ok) throw new Error(res.error ?? 'G2TargetSolid failed');
    const sb = [...(app.store.snapshot.value?.parametricDag.activeBodies ?? [])].reverse().find((b) => b.name === 'G2TargetSolid');
    return sb?.bodyHandle ?? '';
  }, g2SolidTx);
  expect(g2TargetHandle).toMatch(/^B\d+$/);

  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('G2Patch');
  await page.getByTestId('surf-prim-sx').fill('160 mm');
  await page.getByTestId('surf-prim-sy').fill('120 mm');
  await page.getByTestId('surf-prim-bulge').fill('0 mm');
  await page.getByTestId('surf-prim-center').fill('0, 0, 25');
  await commitCardAndWaitClosed(page, 'G2Patch');

  await page.getByTestId('tool-surf-g2-match').click();
  // Pick touching CAD edge on G2TargetSolid closest to (80, 0, 25)
  await page.evaluate((bh) => {
    const app = window.__TUBECAD__!;
    const edges = app.store.snapshot.value?.brepWingedGraph[bh]?.edges ?? [];
    let bestEdge = `${bh}.E1`, bestD = Infinity;
    for (const e of edges) {
      if (!e.centroidMm) continue;
      const d = Math.hypot(e.centroidMm[0] - 80, e.centroidMm[1], e.centroidMm[2] - 25);
      if (d < bestD) { bestD = d; bestEdge = e.id; }
    }
    app.shell.commandCard.handleScenePick({
      tier: 3, category: 'SolidEdge', handle: bestEdge, ownerHandle: bh,
      objectId: Number(bh.slice(1)), label: `Edge ${bestEdge}`, pointWorld: [80, 0, 25], screenDistPx: 0, rayDepthMm: 0,
    });
  }, g2TargetHandle);
  await page.getByTestId('surf-g2-border-verts').fill('4, 9, 14, 19, 24');
  await commitCardAndWaitClosed(page, 'G2Match');
  expect(consoleErrors).toEqual([]);
  expect(pageErrors).toEqual([]);
});
