// apps/web-lite/tests/e2e/w4_t3_surface_wave12_workflows.spec.ts
// Real Chromium WebGL2 E2E for W4-S3: Surface Wave 1 + Wave 2 Interactive Cards (28 ops / 9 RPCs),
// Torus + LOD L0->L1->L2 Soft Warnings + W4-S0 L0 Guard, CurvedPatch + Symmetry + Crease + Edit Cage Quick Ops (Pin + Region #1),
// Power Shell 5.0 Variable-t/OpenFace, Dimensions Residuals, Extract 3D Curve -> 1-Click Sweep Along Curve,
// Export STEP Q3 (0 6-pole knots + ISO-10303-21 download), Keep-Out Browser Toggle, [S] Search SM/SF & Dual-Theme 0-Overlap Audit.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test, type Page } from '@playwright/test';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const SHOT_DIR = path.resolve(THIS_DIR, '../../../../debug_output/web-p4/s3');

async function assertZeroOverlayOverlap(page: Page, label: string): Promise<void> {
  const res = await page.evaluate(() => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')?.getBoundingClientRect();
    const ids = [
      'viewport-top-hud',
      'viewport-viewcube',
      'zone-command-card',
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

test('W4-T3: Surface Wave 1+2 Interactive Cards, LOD Soft Warn + L0 Guard, Quick Ops, PowerShell 5.0, Dims, 3D Curve->Sweep, STEP Q3 & [S] Search', async ({
  page,
}) => {
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);

  // 1. Tab 6 -> Create Sub-D Torus (16x10 = 160q) via Flyout UI
  await page.getByTestId('tab-SurfaceSubD').click();
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-torus').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.getByTestId('surf-torus-center').fill('-240, 0, 0');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();
  await expect(page.getByTestId('tree-body-B1')).toContainText('160q');

  // 2. Shrink Wrap & Multi-Res LOD: L0 -> L1 (>500q soft warn) -> L2 (>2,000q soft warn)
  await page.getByTestId('tool-surf-shrink-wrap').click();
  await expect(page.getByTestId('surf-card-lod-info')).toContainText('L0:160q');
  await page.getByTestId('btn-card-lod-1').click();
  await expect(page.getByTestId('surf-card-lod-warn')).toBeVisible();
  await expect(page.getByTestId('surf-card-lod-warn')).toContainText('640q');
  await page.getByTestId('btn-card-lod-2').click();
  await expect(page.getByTestId('surf-card-lod-warn')).toContainText('2,560q');
  await expect(page.getByTestId('surf-lod-warn-badge')).toContainText('2,560q');
  await assertZeroOverlayOverlap(page, 'Torus LOD L2 Warn 1366 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '01_torus_lod_l2_warn_photobooth_1366.png') });
  await page.getByTestId('card-btn-cancel').click();

  // 2b. Verify W4-S0 L0 Guard in Edit Cage Quick Ops while Torus is at L2 -> click -> L0
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 2);
  await expect(page.getByTestId('subd-quickops-lod-guard')).toBeVisible();
  await expect(page.getByTestId('btn-subd-quick-pin')).toBeDisabled();
  await page.getByTestId('btn-subd-quick-to-l0').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 0);
  await expect(page.getByTestId('subd-quickops-lod-guard')).toBeHidden();
  await page.getByTestId('btn-subd-exit-edit').click();

  // 3. Create CurvedPatch (4x4, 160x120, bulge 16) via UI -> Live Symmetry + Crease
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('surf-prim-name').fill('W4S3Fairing');
  await page.getByTestId('surf-prim-sx').fill('160 mm');
  await page.getByTestId('surf-prim-sy').fill('120 mm');
  await page.getByTestId('surf-prim-nx').fill('4');
  await page.getByTestId('surf-prim-ny').fill('4');
  await page.getByTestId('surf-prim-bulge').fill('16 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B2')).toBeVisible();
  await expect(page.getByTestId('tree-body-B2')).toContainText('16q');

  await page.getByTestId('tool-surf-symmetry').click();
  await page.getByTestId('surf-sym-mode').selectOption('InternalSymmetry');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('tool-surf-crease').click();
  await page.getByTestId('surf-crease-pct').fill('80');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  const hasCreaseBucket = await page.evaluate(() =>
    window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children.some((c) => c.userData.bedgBucket === 'surf_crease')
  );
  expect(hasCreaseBucket).toBe(true);

  // 4. Double-click CurvedPatch in LeftSceneBrowser -> enters Edit Cage -> Quick Ops: Pin + Region #1
  await page.getByTestId('tree-body-B2').dblclick();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  await page.evaluate(() => {
    const app = window.__TUBECAD__!;
    app.shell.sceneMgr.fitAllScene(true);
    app.shell.sceneMgr.renderImmediate();
  });
  const patchCenter = await page.evaluate(() => {
    const cage = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!;
    return {
      v0: cage.vertices[0] as [number, number, number],
      f0Center: (() => {
        const f = cage.faces[0]!;
        const pts = f.map((i) => cage.vertices[i]!);
        return [
          pts.reduce((s, p) => s + p[0], 0) / pts.length,
          pts.reduce((s, p) => s + p[1], 0) / pts.length,
          pts.reduce((s, p) => s + p[2], 0) / pts.length,
        ] as [number, number, number];
      })(),
    };
  });
  const pV0 = await projectWorldToClient(page, patchCenter.v0);
  await page.mouse.click(pV0.x, pV0.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.length >= 1);
  await page.getByTestId('btn-subd-quick-pin').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.pinnedVertices.length ?? 0) >= 1);

  await page.getByTestId('btn-subd-sel-face').click();
  const pF0 = await projectWorldToClient(page, patchCenter.f0Center);
  await page.mouse.click(pF0.x, pF0.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length >= 1);
  await page.getByTestId('btn-subd-quick-region-1').click();
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.faceRegions ?? []).includes(1));
  await assertZeroOverlayOverlap(page, 'EditCage QuickOps 1366 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '02_edit_cage_quickops_photobooth_1366.png') });
  await page.getByTestId('btn-subd-exit-edit').click();

  // 5. Power Shell 5.0 (Variable-t Region #1/#2 + Open Face 6 + cad.surface_power_shell_check)
  await page.getByTestId('tool-surf-thicken').click();
  await page.getByTestId('chk-surf-powershell-mode').check();
  await page.getByTestId('input-surf-ps-reg1-t').fill('3.5 mm');
  await page.getByTestId('input-surf-ps-reg2-t').fill('1.8 mm');
  await page.getByTestId('input-surf-ps-face-regions').fill('0:1, 1:1, 14:2, 15:2');
  await page.getByTestId('input-surf-ps-open-faces').fill('6');
  await page.getByTestId('btn-surf-ps-apply-check').click();
  await expect(page.getByTestId('surf-ps-diag-readout')).toContainText('Pierced: 1');
  await expect(page.getByTestId('surf-ps-diag-readout')).toContainText('Drift:');
  await assertZeroOverlayOverlap(page, 'PowerShell5 Card 1366 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '03_powershell5_card_photobooth_1366.png') });
  await page.getByTestId('card-btn-cancel').click();

  // 6. Sub-D Dimensions (solve & check residual <= 0.015 mm)
  await page.getByTestId('tool-surf-dimensions').click();
  await page.getByTestId('surf-dim-kind').selectOption('EdgeLengthMm');
  await page.getByTestId('surf-dim-va').fill('0');
  await page.getByTestId('surf-dim-vb').fill('1');
  await page.getByTestId('surf-dim-target').fill('42 mm');
  await page.getByTestId('surf-dim-pins').fill('0');
  await page.getByTestId('btn-surf-dim-apply-check').click();
  await expect(page.getByTestId('surf-dim-readout')).toContainText('✓ Solved');
  const dimResidual = await page.evaluate(async () => {
    const fid = window.__TUBECAD__!.store.domainUi.activeSubDFeatureId.value;
    const r = await window.__TUBECAD__!.store.router.call<{ ok: boolean; maxDistResidualMm: number }>(
      'cad.surface_dimension_check',
      fid ? { featureId: fid } : {}
    );
    return r.result;
  });
  expect(dimResidual?.ok).toBe(true);
  expect(dimResidual?.maxDistResidualMm ?? 99).toBeLessThanOrEqual(0.015);
  await page.getByTestId('card-btn-cancel').click();

  // 7. Extract 3D Curve -> click [〰 Sweep Along Curve] -> commit Swept Ø8 mm pipe!
  await page.getByTestId('tool-surf-curve-trim-flyout').click();
  await page.getByTestId('tool-surf-3d-curve').click();
  await page.getByTestId('surf-crv-mode').selectOption('Explicit');
  await page.getByTestId('surf-crv-edges').fill('10-11, 11-12, 12-13, 13-14');
  await page.getByTestId('input-surf-curve-sweep-dia').fill('8 mm');
  await page.getByTestId('btn-surf-curve-extract').click();
  await expect(page.getByTestId('surf-curve3d-readout')).toContainText('CURVE3D_');
  const curveRow = page.locator('[data-testid^="tree-curve3d-"]').first();
  await expect(curveRow).toBeVisible();

  await page.getByTestId('btn-sweep-along-curve').click();
  await expect(page.getByTestId('card-select-profileMode')).toHaveValue('CircularProfile');
  await expect(page.getByTestId('card-input-circularDiameterMm')).toHaveValue('8');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B3')).toBeVisible();

  // Switch to Dark Sky and capture Swept Pipe + Surface + 3D Curve scene!
  await page.getByTestId('btn-toggle-theme').click();
  await page.evaluate(() => {
    window.__TUBECAD__!.shell.sceneMgr.fitAllScene(true);
    window.__TUBECAD__!.shell.sceneMgr.renderImmediate();
  });
  await assertZeroOverlayOverlap(page, 'Curve3D Sweep DarkSky 1366');
  await page.screenshot({ path: path.join(SHOT_DIR, '04_curve3d_sweep_darksky_1366.png') });

  // 8. Export STEP Q3 -> verify download + ISO-10303-21 + 0 6-pole knots
  await page.getByTestId('tool-surf-export-step').click();
  const [download] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('btn-surf-export-step-run').click(),
  ]);
  await expect(page.getByTestId('surf-step-sixpole-badge')).toContainText('0 6-pole knots');
  const dlPath = await download.path();
  expect(dlPath).toBeTruthy();
  const stepText = fs.readFileSync(dlPath!, 'utf8');
  expect(stepText).toContain('ISO-10303-21');
  expect(stepText.length).toBeGreaterThan(500);
  await page.getByTestId('card-btn-cancel').click();

  // 8b. Verify Browser CURVE3D_* 1-click Sweep button opens solid.sweep pre-filled + Cancel cleanly
  const curveSweepBtn = page.locator('[data-testid^="tree-curve3d-sweep-"]').first();
  await expect(curveSweepBtn).toBeVisible();
  await curveSweepBtn.click();
  await expect(page.getByTestId('card-select-profileMode')).toHaveValue('CircularProfile');
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // 8c. Verify Tab 7 Export STEP auto-routes to Surface Q3 when a Surface body is selected
  await page.getByTestId('tree-body-B2').click();
  await page.getByTestId('tab-InspectExport').click();
  const [tab7Download] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-step').click(),
  ]);
  expect(tab7Download.suggestedFilename()).toContain('q3');
  await page.getByTestId('tab-SurfaceSubD').click();

  // 9. Keep-Out Wheel Arch + Browser Keep-Out Toggle + [S] Command Search (SM & SF)
  await page.getByTestId('tool-surf-keepout').click();
  await page.getByTestId('surf-ko-mode').selectOption('WheelArch4');
  await page.getByTestId('surf-ko-tire-od').fill('110 mm');
  await page.getByTestId('surf-ko-tire-w').fill('35 mm');
  await page.getByTestId('surf-ko-bump').fill('18 mm');
  await page.getByTestId('surf-ko-rebound').fill('12 mm');
  await page.getByTestId('surf-ko-wheelbase').fill('220 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await page.waitForFunction(() =>
    window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children.some(
      (c) => c.userData.bedgBucket === 'surf_keepout'
    )
  );

  const koToggle = page.getByTestId('tree-surface-keepout-toggle');
  await expect(koToggle).toContainText('ON');
  await koToggle.click();
  await expect(koToggle).toContainText('OFF');
  const koHiddenIn3D = await page.evaluate(() => {
    const meshes = window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children.filter(
      (c) => c.userData.bedgBucket === 'surf_keepout'
    );
    return meshes.length > 0 && meshes.every((m) => !m.visible);
  });
  expect(koHiddenIn3D).toBe(true);
  await koToggle.click();
  await expect(koToggle).toContainText('ON');

  // [S] Command Search -> Sheet Metal Bend Table & Surface Power Shell
  await page.getByTestId('btn-shortcut-s').click();
  await page.getByTestId('input-command-search').fill('Bend Table');
  await page.getByTestId('cmd-search-item-sheet.bend_table').click();
  await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-bend-table-drawer')).not.toHaveClass(/open/);

  await page.getByTestId('btn-shortcut-s').click();
  await page.getByTestId('input-command-search').fill('Power Shell');
  await page.getByTestId('cmd-search-item-surface.subd_power_shell').click();
  await expect(page.getByTestId('chk-surf-powershell-mode')).toBeVisible();
  await page.keyboard.press('Escape');

  // 10. Responsive 1024x640 Dual-Theme Zero-Overlap Audit (SubDEditMode + QuickOps + Heatmap LUT!)
  await page.setViewportSize({ width: 1024, height: 640 });
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await assertZeroOverlayOverlap(page, 'Responsive EditCage+QuickOps+Heatmap 1024x640 DarkSky');
  await page.screenshot({ path: path.join(SHOT_DIR, '05_responsive_quickops_heatmap_darksky_1024.png') });

  await page.getByTestId('btn-toggle-theme').click();
  await page.getByTestId('btn-subd-exit-edit').click();
  await page.getByTestId('tool-surf-thicken').click();
  await page.getByTestId('chk-surf-powershell-mode').check();
  await assertZeroOverlayOverlap(page, 'Responsive PowerShell Card 1024x640 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '06_responsive_powershell_photobooth_1024.png') });

  expect(consoleErrors, `Unexpected browser console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Unexpected uncaught page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
