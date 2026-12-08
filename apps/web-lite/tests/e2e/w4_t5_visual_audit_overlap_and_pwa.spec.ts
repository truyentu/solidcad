// apps/web-lite/tests/e2e/w4_t5_visual_audit_overlap_and_pwa.spec.ts
// W4-S5 Cold Visual Audit (12 PNGs across 1366x768 & 1024x640, Photo Booth & Dark Sky),
// Strict 0 px² Overlay Overlap (including adaptive-mini-bar), Mutual Exclusion (GhostBanner > FoldSimBar > InspectionStrip),
// 0 Idle Draw Calls & 0 Console/Page Errors (<= 450 lines).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test, type Page } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { buildWavyChassisBinaryStl, projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const LIVE_SHOT_DIR = path.resolve(THIS_DIR, '../../../../debug_output/web-p4/live');

const OVERLAY_TEST_IDS = [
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
  'adaptive-mini-bar',
  'popup-26-views',
  'd-confirm-pill',
  'select-other-popover',
] as const;

async function assertZeroOverlayOverlap(page: Page, label: string): Promise<void> {
  const res = await page.evaluate((ids) => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')?.getBoundingClientRect();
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
        clipped.push(
          `${id}(${Math.round(rc.left)}..${Math.round(rc.right)},${Math.round(rc.top)}..${Math.round(rc.bottom)} vs ${Math.round(vp.left)}..${Math.round(vp.right)},${Math.round(vp.top)}..${Math.round(vp.bottom)})`
        );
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
        if (area > 0) overlaps.push({ a: a.id, b: b.id, areaPx2: Math.round(area * 100) / 100 });
      }
    }
    return { overlaps, clipped, visibleIds: boxes.map((b) => b.id) };
  }, [...OVERLAY_TEST_IDS]);

  expect(res.overlaps, `Overlap detected in ${label}: ${JSON.stringify(res.overlaps)}`).toEqual([]);
  expect(res.clipped, `Viewport clipping in ${label}: ${JSON.stringify(res.clipped)}`).toEqual([]);
}

type BottomWinner = 'copilot-ghost' | 'sheet-fold-sim' | 'surface-inspection' | 'none';

async function assertBottomMutualExclusion(page: Page, expected: BottomWinner, label: string): Promise<void> {
  const state = await page.evaluate(() => {
    const isVis = (id: string) => {
      const el = document.querySelector(`[data-testid="${id}"]`) as HTMLElement | null;
      if (!el) return false;
      const st = window.getComputedStyle(el);
      return el.classList.contains('open') && st.display !== 'none' && st.visibility !== 'hidden';
    };
    return {
      ghost: isVis('copilot-ghost-banner'),
      fold: isVis('sheet-fold-sim-bar'),
      strip: isVis('surface-inspection-strip'),
    };
  });
  const count = Number(state.ghost) + Number(state.fold) + Number(state.strip);
  expect(count, `Mutual exclusion violated in ${label}: ${JSON.stringify(state)}`).toBeLessThanOrEqual(1);
  expect(state.ghost, `Ghost visibility mismatch in ${label}`).toBe(expected === 'copilot-ghost');
  expect(state.fold, `FoldSim visibility mismatch in ${label}`).toBe(expected === 'sheet-fold-sim');
  expect(state.strip, `InspectionStrip visibility mismatch in ${label}`).toBe(expected === 'surface-inspection');
}

async function setTheme(page: Page, theme: 'photo-booth' | 'dark-sky'): Promise<void> {
  const cur = await page.evaluate(() => document.documentElement.getAttribute('data-theme'));
  if (cur !== theme) {
    await page.getByTestId('btn-toggle-theme').click();
    await page.waitForFunction((t) => document.documentElement.getAttribute('data-theme') === t, theme);
  }
}

async function fitAndRender(page: Page): Promise<void> {
  await page.evaluate(() => {
    const app = window.__TUBECAD__!;
    app.shell.sceneMgr.syncViewportSize();
    app.shell.sceneMgr.fitAllScene(true);
    app.shell.sceneMgr.renderImmediate();
  });
  await page.waitForTimeout(80);
}

async function commitScript(page: Page, code: string, tag: string): Promise<void> {
  const tx = compileTubeScript(code, tag);
  const ok = await page.evaluate(async (payload) => {
    const r = await window.__TUBECAD__!.store.commitTransaction(payload, false);
    return r.ok;
  }, tx);
  expect(ok, `Failed to commit script ${tag}`).toBe(true);
}

async function shot(page: Page, name: string): Promise<string> {
  const fullPath = path.join(LIVE_SHOT_DIR, name);
  await page.screenshot({ path: fullPath });
  return fullPath;
}

test('W4-T5: Cold Visual Audit (12 PNGs Dual-Theme 1366/1024), Zero-Overlap Proof (incl. Mini-Bar), Mutual Exclusion & Idle/PWA Hygiene', async ({
  page,
}) => {
  test.setTimeout(180000);
  fs.mkdirSync(LIVE_SHOT_DIR, { recursive: true });
  const capturedPaths: string[] = [];
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => {
    if (m.type() === 'error') consoleErrors.push(m.text());
  });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  // =========================================================================
  // SHOTS 01..03 — SHEET METAL (Ribbon+Flange Light, BendTable/DFM Dark, FoldSim 50% Light)
  // =========================================================================
  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page, '/?fresh=1');
  await setTheme(page, 'photo-booth');

  await commitScript(
    page,
    `ws.sheet_rule('SS400-2.0-V16')
sm = ws.base_flange(width=130.0, height=75.0, rule='SS400-2.0-V16', name='AuditUChannel')
ws.edge_flange(part=sm, edges=[0, 2], length=32.0, angle=90.0)
ws.hem(part=sm, parent_flange=1, edges=[1], length=10.0, hem_type='Open', gap=1.2)
ws.laser_etch(part=sm, text='W4-S5-AUDIT', origin=(25.0, 35.0), text_height=6.0, host_flange=0)
`,
    'W4_T5_SHEET'
  );
  await page.getByTestId('tab-SheetMetal').click();
  await expect(page.getByTestId('tree-body-SM1')).toBeVisible();

  // Shot 01: Sheet Metal Ribbon + Edge Flange Card & Ghost Preview (Photo Booth 1366)
  await page.getByTestId('tool-sheet-edge-flange').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.getByTestId('sm-ef-length').fill('26 mm');
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'none', 'Shot 01');
  await assertZeroOverlayOverlap(page, '01_sheet_ribbon_and_flange_photobooth_1366');
  capturedPaths.push(await shot(page, '01_sheet_ribbon_and_flange_photobooth_1366.png'));
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Shot 02: Select SM1 -> Adaptive Mini-Bar shows cleanly -> Open Bend Table Drawer -> Mini-Bar HIDDEN! (Dark Sky 1366)
  await page.getByTestId('tree-body-SM1').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlayOverlap(page, '02_pre_minibar_visible');
  await setTheme(page, 'dark-sky');
  await page.getByTestId('tool-sheet-bend-table').click();
  await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
  await expect(page.getByTestId('bend-row-1')).toBeVisible();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await page.getByTestId('bend-drawer-tab-dfm').click();
  await expect(page.getByTestId('dfm-rule-R1')).toBeVisible();
  await expect(page.getByTestId('dfm-rule-R4')).toBeVisible();
  await page.getByTestId('bend-drawer-tab-bends').click();
  await expect(page.getByTestId('bend-row-1')).toBeVisible();
  await fitAndRender(page);
  await assertZeroOverlayOverlap(page, '02_sheet_bend_table_and_dfm_darksky_1366');
  capturedPaths.push(await shot(page, '02_sheet_bend_table_and_dfm_darksky_1366.png'));
  await page.getByTestId('bend-drawer-close').click();

  // Shot 03: Fold Simulation 50% (Photo Booth 1366, Mini-Bar HIDDEN, FoldSim active)
  await setTheme(page, 'photo-booth');
  await page.getByTestId('tool-sheet-fold-sim').click();
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await page.getByTestId('slider-fold-progress').fill('50');
  await page.getByTestId('slider-fold-progress').dispatchEvent('input');
  await page.waitForFunction(
    () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1) - 0.5) < 0.02
  );
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'sheet-fold-sim', 'Shot 03');
  await assertZeroOverlayOverlap(page, '03_sheet_fold_sim_50pct_photobooth_1366');
  capturedPaths.push(await shot(page, '03_sheet_fold_sim_50pct_photobooth_1366.png'));
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);

  // =========================================================================
  // SHOTS 04..06 — SURFACE WAVE 1 (Triad Edit Cage Light, Zebra Dark, Heatmap + STL LUT Light)
  // =========================================================================
  await waitForTubeCadBoot(page, '/?fresh=1');
  await setTheme(page, 'photo-booth');
  await commitScript(
    page,
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=180.0, size_y=140.0, nx=4, ny=4, bulge=22.0, keep_open_shell=True, name='AuditFairing')
ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=85.0)
ws.wheel_arch_envelopes(feature=sf, tire_od=110.0, tire_width=35.0, bump=18.0, rebound=12.0, wheelbase=220.0, track_front=140.0, track_rear=140.0, hub_z=-25.0)
`,
    'W4_T5_SURF_W1'
  );
  await page.getByTestId('tab-SurfaceSubD').click();
  await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);

  // Shot 04: Surface Ribbon + Triad Edit Cage (Photo Booth 1366)
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.shell.subdCtrl.activeCage.value));
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);
  await fitAndRender(page);
  const v12World = await page.evaluate(
    () => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[12] as [number, number, number]
  );
  const v12Px = await projectWorldToClient(page, v12World);
  await page.mouse.click(v12Px.x, v12Px.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.includes(12));
  await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderImmediate());
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 04');
  await assertZeroOverlayOverlap(page, '04_surface_ribbon_and_triad_edit_cage_photobooth_1366');
  capturedPaths.push(await shot(page, '04_surface_ribbon_and_triad_edit_cage_photobooth_1366.png'));
  await page.getByTestId('btn-subd-exit-edit').click();

  // Shot 05: Zebra GLSL Shader (Dark Sky 1366)
  await setTheme(page, 'dark-sky');
  await page.getByTestId('btn-surf-mode-zebra').click();
  await expect(page.getByTestId('btn-surf-zebra-dir')).toBeVisible();
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 05');
  await assertZeroOverlayOverlap(page, '05_surface_zebra_shader_darksky_1366');
  capturedPaths.push(await shot(page, '05_surface_zebra_shader_darksky_1366.png'));

  // Shot 06: Heatmap 5-Stop LUT Legend w/ real STL Scan deviation (Photo Booth 1366)
  await setTheme(page, 'photo-booth');
  const stlBuf = buildWavyChassisBinaryStl(24, 110, 14, 3.0);
  await page.locator('[data-testid="input-stl-file"]').setInputFiles({
    name: 'w4t5_audit_scan.stl',
    mimeType: 'model/stl',
    buffer: stlBuf,
  });
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.hasTargetScan));
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await expect(page.getByTestId('heatmap-lut-stats')).toContainText('RMS');
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 06');
  await assertZeroOverlayOverlap(page, '06_surface_heatmap_lut_legend_photobooth_1366');
  capturedPaths.push(await shot(page, '06_surface_heatmap_lut_legend_photobooth_1366.png'));

  // =========================================================================
  // SHOT 07 — DRAFT SHADER + TOPO EV STARS (CurvedBoxWithEVs, Dark Sky 1366)
  // =========================================================================
  await waitForTubeCadBoot(page, '/?fresh=1');
  await commitScript(
    page,
    `sf = ws.subd_primitive(kind='CurvedBoxWithEVs', size_x=160.0, size_y=120.0, size_z=65.0, keep_open_shell=True, name='AuditEvBox')
`,
    'W4_T5_EV_DRAFT'
  );
  await page.getByTestId('tab-SurfaceSubD').click();
  await setTheme(page, 'dark-sky');
  await page.getByTestId('btn-surf-mode-topo').click();
  await expect(page.getByTestId('surf-topo-counters')).toContainText('EV');
  await page.getByTestId('tool-surf-edit-cage').click();
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);
  await page.getByTestId('btn-surf-mode-draft').click();
  await expect(page.getByTestId('select-surf-draft-pull')).toBeVisible();
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 07');
  await assertZeroOverlayOverlap(page, '07_surface_draft_and_topo_ev_darksky_1366');
  capturedPaths.push(await shot(page, '07_surface_draft_and_topo_ev_darksky_1366.png'));
  await page.getByTestId('btn-subd-exit-edit').click();

  // =========================================================================
  // SHOTS 08..12 — WAVE 2 POWERSHELL+3D CURVE, CO-PILOT SELF-MEASURE, MUTUAL EXCLUSION & 1024x640 RESPONSIVE
  // =========================================================================
  await waitForTubeCadBoot(page, '/?fresh=1');
  await setTheme(page, 'photo-booth');
  await commitScript(
    page,
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=18.0, keep_open_shell=True, name='Wave2ShellBody')
ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0)
ws.subd_dimension_solve(feature=sf, pin_vertices=[0], constraints=[{'id': 1, 'kind': 'EdgeLengthMm', 'vA': 0, 'vB': 1, 'targetValue': 42.0}])
ws.subd_multires_lod(feature=sf, action='EncodeDeltas', level=1, deltas=[(0, 0.0, 0.0, 1.0), (1, 0.0, 0.0, 1.2)])
ws.subd_power_shell(feature=sf, thickness=2.6, inward=True, region_thickness=[(1, 3.6), (2, 1.8)], face_regions=[(0, 1), (1, 1), (14, 2), (15, 2)], open_faces=[6], enable_pinch_relief=True)
crv = ws.subd_3d_curve(source=sf, edges=[(10, 11), (11, 12), (12, 13), (13, 14)], samples_per_edge=9, name='Wave2TrimCurve')
ws.sweep(path_sketch=crv, circular_diameter=8.0, name='Wave2TrimPipe')
`,
    'W4_T5_WAVE2'
  );
  await page.getByTestId('tab-SurfaceSubD').click();
  await expect(page.locator('[data-testid^="tree-curve3d-"]').first()).toBeVisible();

  // Shot 08: Wave 2 Power Shell 5.0 Card + Live Check + 3D Curve Sweep (Photo Booth 1366)
  await page.getByTestId('tool-surf-thicken').click();
  await page.getByTestId('chk-surf-powershell-mode').check();
  await page.getByTestId('btn-surf-ps-check').click();
  await expect(page.getByTestId('surf-ps-diag-readout')).toContainText('Pierced: 1');
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 08');
  await assertZeroOverlayOverlap(page, '08_surface_wave2_powershell_and_curve3d_1366');
  capturedPaths.push(await shot(page, '08_surface_wave2_powershell_and_curve3d_1366.png'));
  await page.getByTestId('card-btn-cancel').click();

  // Seed SM1 alongside Wave 2 so all 6 Live Diagnostics & FoldSim/Ghost Mutual Exclusion work seamlessly
  await commitScript(
    page,
    `ws.sheet_rule('SS400-2.0-V16')
sm = ws.base_flange(width=80.0, height=50.0, rule='SS400-2.0-V16', name='AuditBracketSM')
ws.edge_flange(part=sm, edges=[0, 2], length=24.0, angle=90.0)
`,
    'W4_T5_ADD_SM'
  );
  await expect(page.getByTestId('tree-body-SM1')).toBeVisible();

  // Shot 09: Ctrl+K Palette + Wave 2 Self-Measure Panel (6 Live Diagnostics, SM1 selected -> Mini-Bar HIDDEN, Dark Sky 1366)
  await setTheme(page, 'dark-sky');
  await page.getByTestId('tree-body-SM1').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await page.keyboard.press('Control+k');
  await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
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
  await expect(page.getByTestId('copilot-measure-count')).toContainText('6 obs', { timeout: 15000 });
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 09');
  await assertZeroOverlayOverlap(page, '09_copilot_ctrlk_wave2_self_measure_darksky_1366');
  capturedPaths.push(await shot(page, '09_copilot_ctrlk_wave2_self_measure_darksky_1366.png'));
  await page.getByTestId('btn-copilot-toggle-inspector').click();
  await page.keyboard.press('Escape');

  // Shot 10: Strict Mutual Exclusion Proof (CopilotGhostBanner > FoldSimBar > SurfaceInspectionStrip, Photo Booth 1366)
  await setTheme(page, 'photo-booth');
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 10 pre-fold');
  await page.getByTestId('tab-SheetMetal').click();
  await page.getByTestId('tool-sheet-fold-sim').click();
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await page.getByTestId('tab-SurfaceSubD').click();
  // FoldSim beats SurfaceInspectionStrip even on Tab 6!
  await assertBottomMutualExclusion(page, 'sheet-fold-sim', 'Shot 10 fold-beats-strip');
  // Stage Copilot Ghost -> GhostBanner beats BOTH FoldSimBar AND SurfaceInspectionStrip, and hides adaptive-mini-bar!
  await page.keyboard.press('Control+k');
  await page.getByTestId('preset-surface-fairing').click();
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
  await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await assertBottomMutualExclusion(page, 'copilot-ghost', 'Shot 10 ghost-beats-all');
  await fitAndRender(page);
  await assertZeroOverlayOverlap(page, '10_copilot_ghost_mutual_exclusion_1366');
  capturedPaths.push(await shot(page, '10_copilot_ghost_mutual_exclusion_1366.png'));

  // Reject Ghost -> Close FoldSim -> SurfaceInspectionStrip returns automatically
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 10 post-cleanup');

  // Shot 11: Responsive 1024x640 Light (FloatingCommandCard + Ctrl+K Palette simultaneously, 0 px² overlap, Mini-Bar HIDDEN)
  await page.setViewportSize({ width: 1024, height: 640 });
  await page.waitForTimeout(100);
  await page.getByTestId('tool-surf-thicken').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.keyboard.press('Control+k');
  await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/with-command-card/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 11');
  await assertZeroOverlayOverlap(page, '11_responsive_card_plus_ctrlk_1024x640_light');
  capturedPaths.push(await shot(page, '11_responsive_card_plus_ctrlk_1024x640_light.png'));
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('copilot-ctrlk-palette')).not.toHaveClass(/open/);
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden({ timeout: 15000 });

  // Shot 12: Responsive 1024x640 Dark (SurfaceInspectionStrip + Heatmap LUT Legend + Selected Entity Mini-Bar safe positioning)
  await setTheme(page, 'dark-sky');
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await page.getByTestId('tree-body-SM1').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await fitAndRender(page);
  await assertBottomMutualExclusion(page, 'surface-inspection', 'Shot 12');
  await assertZeroOverlayOverlap(page, '12_responsive_inspection_strip_1024x640_dark');
  capturedPaths.push(await shot(page, '12_responsive_inspection_strip_1024x640_dark.png'));

  // =========================================================================
  // FINAL HYGIENE: 12 PNGs non-empty + PWA Manifest link + 0 Idle Draw Calls + 0 Console/Page Errors
  // =========================================================================
  expect(capturedPaths.length).toBe(12);
  for (const p of capturedPaths) {
    expect(fs.existsSync(p), `Missing PNG: ${p}`).toBe(true);
    expect(fs.statSync(p).size, `Empty PNG: ${p}`).toBeGreaterThan(10_000);
  }

  const pwaAndIdle = await page.evaluate(async () => {
    const manifestHref = document.querySelector('link[rel="manifest"]')?.getAttribute('href') ?? '';
    const r = window.__TUBECAD__!.shell.sceneMgr.renderer;
    await new Promise((res) => setTimeout(res, 150));
    const c0 = r.info.render.calls;
    await new Promise((res) => setTimeout(res, 350));
    return { manifestHref, idleDrawCalls: r.info.render.calls - c0 };
  });
  expect(pwaAndIdle.manifestHref).toContain('manifest');
  expect(pwaAndIdle.idleDrawCalls).toBe(0);
  expect(consoleErrors, `Unexpected console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Unexpected page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
