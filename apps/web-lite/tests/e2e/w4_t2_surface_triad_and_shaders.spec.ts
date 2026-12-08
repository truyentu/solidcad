// apps/web-lite/tests/e2e/w4_t2_surface_triad_and_shaders.spec.ts
// Real Chromium WebGL2 E2E for W4-S2: Sub-D Edit Cage, Mouse Pick + Shift Multi-Select + Triad 3D Drag & Numeric Pill + Ctrl+Z,
// GLSL Zebra (H/V) / Draft (+Z/+X) / BoxMode [Tab] / Topo / Heatmap (+ LUT Legend with & without STL Scan),
// Keep-Out 2-Way Sync, LOD L0->L1, Mutual Exclusion (GhostBanner > FoldSim > InspectionStrip),
// 0 Idle Draw Calls, 0 GPU Leak, 0 px² Overlap at 1366x768 & 1024x640 (Photo Booth & Dark Sky), 0 Console Errors.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test, type Page } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { buildWavyChassisBinaryStl, projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const SHOT_DIR = path.resolve(THIS_DIR, '../../../../debug_output/web-p4/s2');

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

test('W4-T2: Sub-D Cage Triad + GLSL Zebra/Draft/Heatmap/Topo/BoxMode + LOD + Keep-Out + Mutual Exclusion (2 Themes, 0 Overlap)', async ({
  page,
}) => {
  fs.mkdirSync(SHOT_DIR, { recursive: true });
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);

  // 1. Seed a SubDFairing (4x4 CurvedPatch + Creases + Wheel-Arch Keep-Out) + Sheet Metal SM1 (for surface-only slot & FoldSim mutual exclusion)
  const seedTx = compileTubeScript(
    `sf = ws.subd_primitive(kind='CurvedPatch', size_x=180.0, size_y=140.0, nx=4, ny=4, bulge=18.0, keep_open_shell=True, name='SubDFairing')
ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0)
ws.wheel_arch_envelopes(feature=sf, tire_od=110.0, tire_width=35.0, bump=18.0, rebound=12.0, wheelbase=220.0, track_front=140.0, track_rear=140.0, hub_z=-25.0)
ws.sheet_rule('SS400-2.0-V16')
sm = ws.base_flange(width=80.0, height=50.0, rule='SS400-2.0-V16', name='RefBracket')
ws.edge_flange(part=sm, edges=[0], length=25.0, angle=90.0)
`,
    'W4_T2_SEED'
  );
  const seeded = await page.evaluate(async (tx) => {
    const app = window.__TUBECAD__!;
    const r = await app.store.commitTransaction(tx, false);
    app.shell.sceneMgr.fitAllScene(true);
    app.shell.sceneMgr.renderImmediate();
    return r.ok;
  }, seedTx);
  expect(seeded).toBe(true);

  // 2. Open Tab 6 Surface / Sub-D -> SurfaceInspectionStrip opens cleanly
  await page.getByTestId('tab-SurfaceSubD').click();
  await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/);
  await assertZeroOverlayOverlap(page, 'Tab6 Initial 1366 PhotoBooth');

  // 3. Enter Edit Cage via Ribbon button -> pick center vertex V#12 via REAL mouse click -> Shift+Click multi-select
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.shell.subdCtrl.activeCage.value));
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);

  const v12Info = await page.evaluate(() => {
    const cage = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!;
    return {
      v12: cage.vertices[12] as [number, number, number],
      v13: cage.vertices[13] as [number, number, number],
      hash: window.__TUBECAD__!.store.stateHash.value,
      undoDepth: window.__TUBECAD__!.store.undoDepth.value,
    };
  });

  const p12 = await projectWorldToClient(page, v12Info.v12);
  await page.mouse.click(p12.x, p12.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.includes(12));
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.triadGizmo.group.visible)).toBe(true);

  const p13 = await projectWorldToClient(page, v12Info.v13);
  await page.keyboard.down('Shift');
  await page.mouse.click(p13.x, p13.y);
  await page.keyboard.up('Shift');
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.length === 2);

  // Re-select V#12 alone and capture Edit Cage + Triad screenshot
  await page.mouse.click(p12.x, p12.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.vertices.length === 1);
  await assertZeroOverlayOverlap(page, 'EditCage Triad 1366 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '01_edit_cage_triad_photobooth_1366.png') });

  // 4. Move V#12 by ΔZ = +15 mm via Triad Numeric Pill + Enter -> verify exact vertex delta + 1 Undo step -> Ctrl+Z restores hash
  await page.getByTestId('input-triad-dz').fill('15');
  await page.getByTestId('input-triad-dz').press('Enter');
  await page.waitForFunction((prevHash) => window.__TUBECAD__!.store.stateHash.value !== prevHash, v12Info.hash);

  const afterNumeric = await page.evaluate(() => ({
    z12: window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[12]![2]!,
    undoDepth: window.__TUBECAD__!.store.undoDepth.value,
    hash: window.__TUBECAD__!.store.stateHash.value,
  }));
  expect(Math.abs(afterNumeric.z12 - (v12Info.v12[2] + 15.0))).toBeLessThan(1e-2);
  expect(afterNumeric.undoDepth).toBe(v12Info.undoDepth + 1);

  await page.keyboard.press('Control+z');
  await page.waitForFunction((targetHash) => window.__TUBECAD__!.store.stateHash.value === targetHash, v12Info.hash);
  await page.waitForFunction(
    (zOrig) => Math.abs((window.__TUBECAD__!.shell.subdCtrl.activeCage.value?.vertices[12]?.[2] ?? -999) - zOrig) < 1e-2,
    v12Info.v12[2]
  );

  // 5. Real Mouse Drag on Triad Z-Arrow (60 FPS local preview, commit on pointerup) -> Ctrl+Z restores hash
  const zTipWorld = await page.evaluate(() => {
    const g = window.__TUBECAD__!.shell.subdCtrl.triadGizmo.group;
    const s = g.scale.x;
    return [g.position.x, g.position.y, g.position.z + 28 * s] as [number, number, number];
  });
  const zTipPx = await projectWorldToClient(page, zTipWorld);
  const zTipUpWorld: [number, number, number] = [zTipWorld[0], zTipWorld[1], zTipWorld[2] + 25];
  const zTipUpPx = await projectWorldToClient(page, zTipUpWorld);

  await page.mouse.move(zTipPx.x, zTipPx.y);
  await page.mouse.down();
  await page.mouse.move(zTipUpPx.x, zTipUpPx.y, { steps: 6 });
  const dragMid = await page.evaluate(() => ({
    dragging: window.__TUBECAD__!.shell.subdCtrl.isDraggingTriad,
    workingZ: window.__TUBECAD__!.shell.subdCtrl.cageOverlay.getWorkingVertex(12)?.[2] ?? 0,
    hashUnchanged: window.__TUBECAD__!.store.stateHash.value,
  }));
  expect(dragMid.dragging).toBe(true);
  expect(dragMid.hashUnchanged).toBe(v12Info.hash); // 0 WASM commits mid-drag!
  expect(dragMid.workingZ).toBeGreaterThan(v12Info.v12[2] + 2.0);
  await page.mouse.up();
  await page.waitForFunction((prevHash) => window.__TUBECAD__!.store.stateHash.value !== prevHash, v12Info.hash);
  const zAfterDrag = await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices[12]![2]!);
  expect(zAfterDrag).toBeGreaterThan(v12Info.v12[2] + 2.0);

  await page.keyboard.press('Control+z');
  await page.waitForFunction((targetHash) => window.__TUBECAD__!.store.stateHash.value === targetHash, v12Info.hash);

  // 5b. Switch to Edge selection mode -> click interior edge (V#11-V#12) -> Edge Loop button selects full 4-edge loop
  await page.getByTestId('btn-subd-sel-edge').click();
  const edgeMidWorld = await page.evaluate(() => {
    const verts = window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.vertices;
    const a = verts[11]!, b = verts[12]!;
    return [(a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, (a[2] + b[2]) * 0.5] as [number, number, number];
  });
  const edgeMidPx = await projectWorldToClient(page, edgeMidWorld);
  await page.mouse.click(edgeMidPx.x, edgeMidPx.y);
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.edges.length === 1);
  await page.getByTestId('btn-subd-edge-loop').click();
  await page.waitForFunction(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.edges.length === 4);

  // 6. Test Esc precedence in SubDEditMode: 1st Esc clears selection, 2nd Esc exits SubDEditMode & clears stale Triad hover
  await page.keyboard.press('Escape');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.subdCageSelection.value.edges.length)).toBe(0);
  expect(await page.evaluate(() => window.__TUBECAD__!.store.fsm.mode.value)).toBe('SubDEditMode');
  await page.keyboard.press('Escape');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.fsm.mode.value)).toBe('Idle3D');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.hoveredEntity.value)).toBeNull();

  // 7. Cycle all 5 Inspection Modes + check zero GPU geometry leak + Surface-only material slot
  const geoBeforeModes = await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderer.info.memory.geometries);

  // Smooth <-> BoxMode via [Tab] (no AI Ghost) + [H]/[Z]/[T] shortcuts + Ctrl+H ignored
  await page.keyboard.press('Tab');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('BoxMode');
  await expect(page.getByTestId('btn-surf-mode-smooth')).toContainText('Box');
  await page.getByTestId('btn-surf-mode-smooth').click();
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('Smooth');

  await page.keyboard.press('Control+h');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('Smooth');
  await page.keyboard.press('z');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('Zebra');
  await page.keyboard.press('t');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('Topo');
  await page.keyboard.press('t');
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe('Smooth');

  // Heatmap [H] with NO STL scan -> must show explicit 0.0 mm baseline message
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await expect(page.getByTestId('heatmap-lut-stats')).toContainText('No STL Scan Loaded — 0.0 mm baseline');
  await assertZeroOverlayOverlap(page, 'Heatmap Baseline 1366 PhotoBooth');
  await page.screenshot({ path: path.join(SHOT_DIR, '02_heatmap_baseline_photobooth_1366.png') });

  // Load real STL scan -> Heatmap LUT legend switches to real RMS/P95/Max mm!
  const stlBuf = buildWavyChassisBinaryStl(24, 110, 12, 2.5);
  await page.locator('[data-testid="input-stl-file"]').setInputFiles({
    name: 'w4t2_ref_scan.stl', mimeType: 'model/stl', buffer: stlBuf,
  });
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.hasTargetScan));
  await expect(page.getByTestId('heatmap-lut-stats')).toContainText('RMS');
  await expect(page.getByTestId('heatmap-lut-stats')).toContainText('P95');
  await expect(page.getByTestId('heatmap-lut-stats')).toContainText('Max');

  // Zebra [Z] + H/V toggle + Dark Sky Theme + verify Surface slot 2 vs Solid/Sheet slot 0
  await page.getByTestId('btn-surf-mode-zebra').click();
  await expect(page.getByTestId('btn-surf-zebra-dir')).toBeVisible();
  await expect(page.getByTestId('btn-surf-zebra-dir')).toHaveText('H');
  await page.getByTestId('btn-surf-zebra-dir').click();
  await expect(page.getByTestId('btn-surf-zebra-dir')).toHaveText('V');
  const zebraMatCheck = await page.evaluate(() => {
    const sm = window.__TUBECAD__!.shell.sceneMgr;
    sm.renderImmediate();
    const mats = sm.meshBuilder.brepMesh!.material;
    return {
      slot0IsOpaque: mats[0] !== sm.surfaceShaders.zebraMat,
      slot2IsZebra: mats[2] === sm.surfaceShaders.zebraMat,
      dirUniform: sm.surfaceShaders.zebraMat.uniforms.uStripeDirection!.value,
    };
  });
  expect(zebraMatCheck).toEqual({ slot0IsOpaque: true, slot2IsZebra: true, dirUniform: 1 });

  await page.getByTestId('btn-toggle-theme').click();
  expect(await page.evaluate(() => document.documentElement.getAttribute('data-theme'))).toBe('dark-sky');
  await assertZeroOverlayOverlap(page, 'Zebra 1366 DarkSky');
  await page.screenshot({ path: path.join(SHOT_DIR, '03_zebra_darksky_1366.png') });

  // Topo [T] + Quads / EVs / Creases counters
  await page.getByTestId('btn-surf-mode-topo').click();
  await expect(page.getByTestId('surf-topo-counters')).toBeVisible();
  await expect(page.getByTestId('surf-topo-counters')).toContainText('16Q');
  await expect(page.getByTestId('surf-topo-counters')).toContainText('EV');
  await expect(page.getByTestId('surf-topo-counters')).toContainText('Cr');

  // Draft + Pull direction (+Z -> +X)
  await page.getByTestId('btn-surf-mode-draft').click();
  await expect(page.getByTestId('select-surf-draft-pull')).toBeVisible();
  await page.getByTestId('select-surf-draft-pull').selectOption('+X');
  const draftCheck = await page.evaluate(() => {
    const sm = window.__TUBECAD__!.shell.sceneMgr;
    sm.renderImmediate();
    return {
      slot2IsDraft: sm.meshBuilder.brepMesh!.material[2] === sm.surfaceShaders.draftMat,
      pullX: (sm.surfaceShaders.draftMat.uniforms.uPullDir!.value as { x: number }).x,
    };
  });
  expect(draftCheck.slot2IsDraft).toBe(true);
  expect(draftCheck.pullX).toBeCloseTo(1, 4);
  await assertZeroOverlayOverlap(page, 'Draft 1366 DarkSky');
  await page.screenshot({ path: path.join(SHOT_DIR, '04_draft_darksky_1366.png') });

  const geoAfterModes = await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.renderer.info.memory.geometries);
  expect(Math.abs(geoAfterModes - geoBeforeModes)).toBeLessThanOrEqual(2);

  // Verify 0 idle draw calls with SurfaceInspectionStrip & Draft GLSL shader active!
  const idleCalls = await page.evaluate(async () => {
    const r = window.__TUBECAD__!.shell.sceneMgr.renderer;
    await new Promise((res) => setTimeout(res, 150));
    const c0 = r.info.render.calls;
    await new Promise((res) => setTimeout(res, 400));
    return r.info.render.calls - c0;
  });
  expect(idleCalls).toBe(0);

  // 8. Keep-Out 2-Way Sync between SurfaceInspectionStrip, LeftSceneBrowser & Three.js surf_keepout mesh
  const keepOutMeshVis = () =>
    page.evaluate(() => {
      const m = window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children.find(
        (c) => c.userData.bedgBucket === 'surf_keepout'
      );
      return m ? m.visible : null;
    });
  expect(await keepOutMeshVis()).toBe(true);
  await page.getByTestId('btn-surf-keepout-toggle').click();
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceKeepOutVisible.value)).toBe(false);
  expect(await keepOutMeshVis()).toBe(false);
  await expect(page.getByTestId('tree-surface-keepout-toggle')).toContainText('OFF');
  await page.getByTestId('tree-surface-keepout-toggle').click();
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceKeepOutVisible.value)).toBe(true);
  expect(await keepOutMeshVis()).toBe(true);
  await expect(page.getByTestId('btn-surf-keepout-toggle')).toHaveClass(/active/);

  // 9. Multi-Res LOD L0 -> L1 switch via SurfaceInspectionStrip
  await page.getByTestId('btn-surf-lod-1').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 1);
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.subdCtrl.activeCage.value!.quadCount)).toBe(64);
  await page.getByTestId('btn-surf-lod-0').click();
  await page.waitForFunction(() => window.__TUBECAD__?.shell.subdCtrl.activeCage.value?.activeEditLevel === 0);

  // 10. Hard Mutual Exclusion: CopilotGhostBanner (z:72) > SheetMetalFoldSimBar (z:68) > SurfaceInspectionStrip (z:66)
  await page.evaluate(() => window.__TUBECAD__!.shell.foldSimBar.open(1));
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await expect(page.getByTestId('surface-inspection-strip')).not.toHaveClass(/open/);
  await assertZeroOverlayOverlap(page, 'MutualExcl FoldSim Beats InspectionStrip');

  await page.evaluate(() => {
    window.__TUBECAD__!.store.activeCopilotGhost.value = {
      intentSummary: 'W4-S2 Ghost Priority Check',
      tubeScript: '# test',
      resolvedTransaction: {
        schemaVersion: 1,
        actor: 'AiCoPilot',
        intentSummary: 'Ghost No-Op LOD0',
        ops: [{
          op: 'WorkspaceDomainOp',
          domainTypeId: 'surface.subd_multires_lod',
          name: 'GhostLod0',
          params: { action: { kind: 'String', val: 'SetLevel' }, level: { kind: 'Integer', val: 0 } },
        }],
      },
      verifyReport: { rewardTotal: 10, pha1Passed: true, dfmAllClear: true },
      vqaResult: { passed: true, questions: [], feedback: '', tokensUsed: 0 },
      iterationsUsed: 1,
      providerId: 'mock-deterministic',
      modelId: 'mock',
    };
  });
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/);
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);
  await expect(page.getByTestId('surface-inspection-strip')).not.toHaveClass(/open/);
  await assertZeroOverlayOverlap(page, 'MutualExcl Ghost Beats FoldSim & Strip');

  // [Tab] keeps Priority #1 for activeCopilotGhost -> invokes acceptGhost() and does NOT toggle BoxMode!
  const shadeBeforeGhostTab = await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value);
  await page.keyboard.press('Tab');
  await page.waitForFunction(() => window.__TUBECAD__!.store.activeCopilotGhost.value === null);
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.surfaceShadeMode.value)).toBe(shadeBeforeGhostTab);
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);
  await expect(page.getByTestId('surface-inspection-strip')).toHaveClass(/open/);

  // 11. Responsive 1024x640 Dual-Theme Visual & Zero-Overlap Audit (Strip + Heatmap LUT Legend + Edit Cage Triad Pill together!)
  await page.setViewportSize({ width: 1024, height: 640 });
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForTimeout(160);
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);
  await assertZeroOverlayOverlap(page, 'Responsive 1024x640 DarkSky FullSurfaceOverlays');
  await page.screenshot({ path: path.join(SHOT_DIR, '05_responsive_1024_darksky.png') });

  await page.getByTestId('btn-toggle-theme').click();
  await page.waitForTimeout(120);
  expect(await page.evaluate(() => document.documentElement.getAttribute('data-theme'))).toBe('photo-booth');
  await assertZeroOverlayOverlap(page, 'Responsive 1024x640 PhotoBooth FullSurfaceOverlays');
  await page.screenshot({ path: path.join(SHOT_DIR, '06_responsive_1024_photobooth.png') });

  expect(consoleErrors, `Console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
