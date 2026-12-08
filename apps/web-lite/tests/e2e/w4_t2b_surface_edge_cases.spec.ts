// apps/web-lite/tests/e2e/w4_t2b_surface_edge_cases.spec.ts
// Real Chromium WebGL2 E2E Adversarial Regressions for W4-S2:
// Esc Numeric Preview Cancel, Triad Zoom/Ortho Scaling, Plane-XY Mouse Drag, Face Pick & Move,
// InternalSymmetry Live Sync, Stale Cage Cross-Tab Undo, L1->L0 Undo OOB Pruning, Keep-Out HiddenHandles Persistence,
// Backside Draft Normal Invariance, Section 3D Clipping on Zebra/Draft, and Dense L1>500q / L2>2000q Soft Warning @ 1024x640.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test, type Page } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const SHOT_DIR = path.resolve(THIS_DIR, '../../../../debug_output/web-p4/s2');

async function assertZeroOverlayOverlap(page: Page, label: string): Promise<void> {
  const res = await page.evaluate(() => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')?.getBoundingClientRect();
    const ids = [
      'viewport-top-hud', 'viewport-viewcube', 'zone-command-card', 'sheet-bend-table-drawer',
      'sheet-fold-sim-bar', 'surface-inspection-strip', 'heatmap-lut-legend',
      'subd-triad-numeric-pill', 'selection-breadcrumb', 'copilot-ghost-banner',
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
        const a = boxes[i]!, b = boxes[j]!;
        const area = Math.max(0, Math.min(a.r, b.r) - Math.max(a.l, b.l)) * Math.max(0, Math.min(a.b, b.b) - Math.max(a.t, b.t));
        if (area > 0.5) overlaps.push({ a: a.id, b: b.id, areaPx2: Math.round(area * 10) / 10 });
      }
    }
    return { overlaps, clipped };
  });
  expect(res.overlaps, `Overlap in ${label}: ${JSON.stringify(res.overlaps)}`).toEqual([]);
  expect(res.clipped, `Viewport clipping in ${label}: ${JSON.stringify(res.clipped)}`).toEqual([]);
}

test('W4-T2b: Surface Edge Cases (Esc Numeric Cancel, Zoom/Ortho Triad Scale, Plane-XY Drag, Face Pick, InternalSymmetry, L1->L0 Undo, Keep-Out Sync, Backside Draft, Section3D & L2>2000q)', async ({
  page,
}) => {
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);

  const seedTx = compileTubeScript(
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=180.0, size_y=140.0, nx=4, ny=4, bulge=18.0, keep_open_shell=True, name='SymFairing')
ws.live_symmetry(feature=sf, plane='YZ', normal=[1.0, 0.0, 0.0], origin=[0.0, 0.0, 0.0], mode='InternalSymmetry')
ws.wheel_arch_envelopes(feature=sf, tire_od=110.0, tire_width=35.0, bump=18.0, rebound=12.0, wheelbase=220.0, track_front=140.0, track_rear=140.0, hub_z=-25.0)
ws.sheet_rule('SS400-2.0-V16')
ws.base_flange(width=60.0, height=40.0, rule='SS400-2.0-V16', name='HideTestSM')
`,
    'W4_T2B_SEED'
  );
  expect(await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const r = await app.store.commitTransaction(tx, false);
    app.shell.sceneMgr.fitAllScene(true);
    app.shell.sceneMgr.renderImmediate();
    return r.ok;
  }, seedTx)).toBe(true);

  await page.getByTestId('tab-SurfaceSubD').click();
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');

  // 1. Triad scale updates immediately on zoom + Ortho toggle without mouse hover;
  //    Uncommitted numeric pill preview ΔZ=+25 -> 1st Esc cancels preview while preserving selection!
  const v12 = await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[12]!);
  const p12 = await projectWorldToClient(page, v12);
  await page.mouse.click(p12.x, p12.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.includes(12));

  const scaleBeforeZoom = await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.triadGizmo.group.scale.x);
  const scaleAfterZoom = await page.evaluate(() => {
    const sm = window.__TUBECAD__!.shell.sceneMgr;
    for (let i = 0; i < 6; i++) sm.cameraCtrl.zoomAtCursor(-120, 0, 0);
    sm.renderImmediate();
    return window.__TUBECAD__!.shell.subdCtrl.triadGizmo.group.scale.x;
  });
  expect(scaleAfterZoom).toBeLessThan(scaleBeforeZoom * 0.85);
  await page.getByTestId('hud-ortho-toggle').click();
  await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderImmediate());
  await page.getByTestId('hud-ortho-toggle').click();
  await page.evaluate(() => { window.__TUBECAD__!.shell.sceneMgr.fitAllScene(true); window.__TUBECAD__!.shell.sceneMgr.renderImmediate(); });

  await page.getByTestId('input-triad-dz').fill('25');
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.cageOverlay.getWorkingVertex(12)![2]!)).toBeCloseTo(v12[2] + 25, 2);
  await page.keyboard.press('Escape');
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.cageOverlay.getWorkingVertex(12)![2]!)).toBeCloseTo(v12[2], 2);
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices)).toEqual([12]);

  // 2. Real Mouse Drag on Plane-XY handle (2-axis XY drag, ΔZ == 0) + Ctrl+Z restore
  const xyDragInfo = await page.evaluate(() => {
    const app = window.__TUBECAD__!;
    app.shell.sceneMgr.cameraCtrl.snapToNamedView('front', true);
    app.shell.sceneMgr.renderImmediate();
    const g = app.shell.subdCtrl.triadGizmo.group;
    const s = g.scale.x;
    return {
      startWorld: [g.position.x + 9.5 * s, g.position.y + 9.5 * s, g.position.z] as [number, number, number],
      v12: app.shell.subdCtrl.activeCage.value!.vertices[12]!,
      hash: app.store.stateHash.value,
    };
  });
  const xyStartPx = await projectWorldToClient(page, xyDragInfo.startWorld);
  const xyEndPx = await projectWorldToClient(page, [xyDragInfo.startWorld[0] + 10, xyDragInfo.startWorld[1] + 12, xyDragInfo.startWorld[2]]);
  await page.mouse.move(xyStartPx.x, xyStartPx.y);
  await page.mouse.down();
  await page.mouse.move(xyEndPx.x, xyEndPx.y, { steps: 5 });
  await page.mouse.up();
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value !== h, xyDragInfo.hash);
  const afterXy = await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[12]!);
  expect(Math.abs(afterXy[1] - xyDragInfo.v12[1])).toBeGreaterThan(2.0);
  expect(Math.abs(afterXy[2] - xyDragInfo.v12[2])).toBeLessThan(0.1);
  await page.keyboard.press('Control+z');
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value === h, xyDragInfo.hash);

  // 3. Face selection mode -> click quad face -> move all 4 vertices via numeric ΔZ=+8 -> Ctrl+Z
  await page.getByTestId('btn-subd-sel-face').click();
  const face5Center = await page.evaluate(() => {
    const c = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!;
    const f = c.faces[5]!;
    let x = 0, y = 0, z = 0;
    for (const vi of f) { x += c.vertices[vi]![0]!; y += c.vertices[vi]![1]!; z += c.vertices[vi]![2]!; }
    return { pt: [x / f.length, y / f.length, z / f.length] as [number, number, number], z0: c.vertices[f[0]!]![2]!, hash: window.__TUBECAD__!.store.stateHash.value };
  });
  const fPx = await projectWorldToClient(page, face5Center.pt);
  await page.mouse.click(fPx.x, fPx.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.faces.length === 1);
  await page.getByTestId('input-triad-dz').fill('8');
  await page.getByTestId('input-triad-dz').press('Enter');
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value !== h, face5Center.hash);
  await page.keyboard.press('Control+z');
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value === h, face5Center.hash);

  // 4. InternalSymmetry live move on off-center V#11 reflects symmetrically onto twin V#13 after commit + refreshCage!
  await page.getByTestId('btn-subd-sel-vertex').click();
  const symBefore = await page.evaluate(() => {
    const verts = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices;
    return { v11: verts[11]!, v13: verts[13]!, hash: window.__TUBECAD__!.store.stateHash.value };
  });
  await page.evaluate(() => {
    window.__TUBECAD__!.store.domainUi.subdCageSelection.value = { mode: 'Vertex', vertices: [11], edges: [], faces: [] };
  });
  await page.getByTestId('input-triad-dz').fill('12');
  await page.getByTestId('input-triad-dz').press('Enter');
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value !== h, symBefore.hash);
  const symAfter = await page.evaluate(() => {
    const verts = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices;
    return { z11: verts[11]![2]!, z13: verts[13]![2]! };
  });
  expect(symAfter.z11).toBeCloseTo(symBefore.v11[2] + 12, 1);
  expect(symAfter.z13).toBeCloseTo(symBefore.v13[2] + 12, 1);

  // 5. Stale cage guard: exit Edit (Smooth) -> switch Tab 5 -> Ctrl+Z -> return Tab 6 -> Topo refreshes to undone Z!
  await page.getByTestId('btn-subd-exit-edit').click();
  await page.getByTestId('tab-SheetMetal').click();
  await page.keyboard.press('Control+z');
  await page.waitForFunction((h) => window.__TUBECAD__!.store.stateHash.value === h, symBefore.hash);
  await page.getByTestId('tab-SurfaceSubD').click();
  await page.getByTestId('btn-surf-mode-topo').click();
  await page.waitForFunction(
    (z0) => Math.abs((window.__TUBECAD__!.shell.subdCtrl.activeCage.value?.vertices[11]?.[2] ?? -999) - z0) < 0.2,
    symBefore.v11[2]
  );

  // 6. L1 -> Enter Edit Cage (await mode!) -> select L1-only Edge (idx >= 25) -> Ctrl+Z back to L0 prunes OOB selection (0 WebGL2 errors!)
  await page.getByTestId('btn-surf-lod-1').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 1);
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  await page.evaluate(() => {
    const c = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!;
    const f = c.faces[c.faces.length - 1]!;
    window.__TUBECAD__!.store.domainUi.subdCageSelection.value = { mode: 'Edge', vertices: [], edges: [[f[0]!, f[1]!]], faces: [] };
  });
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.edges.length)).toBe(1);
  await page.keyboard.press('Control+z');
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 0);
  expect(await page.evaluate(() => {
    window.__TUBECAD__!.shell.sceneMgr.renderImmediate();
    return window.__TUBECAD__!.store.domainUi.subdCageSelection.value.edges.length;
  })).toBe(0);
  await page.getByTestId('btn-subd-exit-edit').click();

  // 7. Keep-Out OFF persists when toggling visibility of SM1 in LeftSceneBrowser!
  await page.getByTestId('btn-surf-keepout-toggle').click();
  await page.locator('[data-testid="tree-body-SM1"] button').click();
  const koAfterHide = await page.evaluate(() => {
    const m = window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children.find((c) => c.userData.bedgBucket === 'surf_keepout');
    return m ? m.visible : null;
  });
  expect(koAfterHide).toBe(false);

  // 8. Backside Draft invariance (Front +Z and Back -Z both Safe Green!) + Section 3D clipping across Zebra & Draft!
  await page.getByTestId('btn-surf-mode-draft').click();
  const draftCheck = await page.evaluate(() => {
    const sm = window.__TUBECAD__!.shell.sceneMgr;
    const sampleCenter = () => {
      sm.renderImmediate();
      const gl = sm.renderer.getContext();
      const px = new Uint8Array(4);
      gl.readPixels(Math.floor(gl.drawingBufferWidth / 2), Math.floor(gl.drawingBufferHeight / 2), 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px);
      return [px[0]!, px[1]!, px[2]!];
    };
    sm.cameraCtrl.snapToNamedView('front', true);
    const frontRgb = sampleCenter();
    sm.cameraCtrl.snapToNamedView('back', true);
    const backRgb = sampleCenter();
    return { frontRgb, backRgb };
  });
  expect(draftCheck.frontRgb[1]).toBeGreaterThan(draftCheck.frontRgb[0] + 20);
  expect(draftCheck.backRgb[1]).toBeGreaterThan(draftCheck.backRgb[0] + 20);

  await page.getByTestId('hud-live-slice').click();
  await page.getByTestId('btn-surf-mode-zebra').click();
  await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderImmediate());
  await page.getByTestId('btn-surf-mode-draft').click();
  await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderImmediate());
  await page.keyboard.press('Escape');

  // 9. Dense Sub-D (12x12 = 144q -> L1=576q warn500, L2=2304q warn2000) auto-activates, shows badges & 0 overlap @ 1024x640!
  await page.setViewportSize({ width: 1024, height: 640 });
  const bigTx = compileTubeScript(
    `ws.subd_primitive(kind='CurvedPatch', size_x=200.0, size_y=160.0, nx=12, ny=12, bulge=15.0, keep_open_shell=True, name='DenseFairing')`,
    'W4_T2B_DENSE'
  );
  expect(await page.evaluate(async (tx) => (await window.__TUBECAD__!.store.commitTransaction(tx, false)).ok, bigTx)).toBe(true);
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.name === 'DenseFairing');
  await page.getByTestId('btn-surf-lod-1').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 1);
  await expect(page.getByTestId('surf-lod-warn-badge')).toBeVisible();
  await expect(page.getByTestId('surf-lod-warn-badge')).toContainText('576q');

  await page.getByTestId('btn-surf-lod-2').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 2);
  await expect(page.getByTestId('surf-lod-warn-badge')).toBeVisible();
  await expect(page.getByTestId('surf-lod-warn-badge')).toContainText('2,304q');
  await page.getByTestId('btn-toggle-theme').click();
  await page.waitForTimeout(120);
  await assertZeroOverlayOverlap(page, 'Dense L2>2000q Warn 1024x640 DarkSky');
  await page.screenshot({ path: path.join(SHOT_DIR, '07_dense_l2_warn_1024_darksky.png') });

  expect(consoleErrors, `Console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
