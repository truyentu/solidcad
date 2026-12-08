// apps/web-lite/tests/e2e/w4_t1_sheet_metal_ui.spec.ts
// Real Chromium WebGL2 E2E for W4-S1 Interactive Sheet Metal Web UI:
// 7-Tab Ribbon, Base/Edge Flange/Hem/Laser Etch via UI clicks, Inline Bend Table K-Factor edit + CSV + 4-Rule DFM,
// Fold Sim 0%->50%->100% (bboxHeightZ monotonic, 0 Undo touch, 0 idle draw calls, scene restore on Esc),
// Copilot Ghost Mutual Exclusion + dismissGhostOnUserAction(), Atomic Convert Solid + Ctrl+Z,
// 5-Layer DXF download, Photo Booth & Dark Sky themes, 0 px² overlap at 1366x768 & 1024x640, 0 console/page errors.

import fs from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

async function assertZeroOverlayOverlap(page: Page, contextLabel: string): Promise<void> {
  const result = await page.evaluate(() => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')?.getBoundingClientRect();
    const selectors = [
      'viewport-top-hud',
      'viewport-viewcube',
      'zone-command-card',
      'sheet-bend-table-drawer',
      'sheet-fold-sim-bar',
      'selection-breadcrumb',
      'copilot-ghost-banner',
    ];
    const boxes: { id: string; l: number; t: number; r: number; b: number }[] = [];
    const clipped: { id: string }[] = [];
    for (const id of selectors) {
      const el = document.querySelector(`[data-testid="${id}"]`) as HTMLElement | null;
      if (!el) continue;
      const st = window.getComputedStyle(el);
      if (st.display === 'none' || st.visibility === 'hidden' || st.opacity === '0') continue;
      const rc = el.getBoundingClientRect();
      if (rc.width <= 0 || rc.height <= 0) continue;
      boxes.push({ id, l: rc.left, t: rc.top, r: rc.right, b: rc.bottom });
      if (vp && (rc.left < vp.left - 1 || rc.right > vp.right + 1 || rc.top < vp.top - 1 || rc.bottom > vp.bottom + 1)) {
        clipped.push({ id });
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
    return { count: boxes.length, overlaps, clipped };
  });
  expect(result.overlaps, `Overlay overlap in ${contextLabel}: ${JSON.stringify(result.overlaps)}`).toEqual([]);
  expect(result.clipped, `Viewport clipping in ${contextLabel}: ${JSON.stringify(result.clipped)}`).toEqual([]);
}

test('W4-T1: Sheet Metal Web UI (7-Tab Ribbon, Cards, Bend Table K-Edit, Fold Sim 0-100%, Convert Solid+Undo, 5-Layer DXF, 2 Themes, 0 Overlap)', async ({
  page,
}) => {
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (msg) => {
    if (msg.type() === 'error') consoleErrors.push(msg.text());
  });
  page.on('pageerror', (err) => pageErrors.push(String(err)));

  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page);

  // 1. Verify all 7 workflow tabs exist (preserving old testids)
  for (const tabId of ['ScanPrep', 'DatumSlice', 'Solid3D', 'TubeFrame', 'SheetMetal', 'SurfaceSubD', 'InspectExport']) {
    await expect(page.getByTestId(`tab-${tabId}`)).toBeVisible();
  }

  // 2. Click Tab 5 Sheet Metal -> Create Base Flange + Edge Flange + Hem + Laser Etch purely via UI clicks!
  await page.getByTestId('tab-SheetMetal').click();
  await page.getByTestId('tool-sheet-base-flange').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.getByTestId('sm-base-name').fill('UiBracket');
  await page.getByTestId('sm-base-width').fill('120 mm');
  await page.getByTestId('sm-base-height').fill('70 mm');
  await assertZeroOverlayOverlap(page, 'BaseFlange Card 1366 PhotoBooth');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await expect(page.getByTestId('tree-section-sheet-metal')).toBeVisible();
  await expect(page.getByTestId('tree-body-SM1')).toBeVisible();
  await expect(page.getByTestId('tree-body-SM1')).toContainText('SM1');

  await page.getByTestId('tool-sheet-edge-flange').click();
  await expect(page.getByTestId('sm-ef-edges')).toHaveValue('0, 2');
  await page.getByTestId('sm-ef-length').fill('30 mm');
  await page.getByTestId('sm-ef-angle').fill('90 deg');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('tool-sheet-hem').click();
  await expect(page.getByTestId('sm-hem-parent')).toHaveValue('1');
  await expect(page.getByTestId('sm-hem-edges')).toHaveValue('1');
  await page.getByTestId('sm-hem-length').fill('10 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Open Cut/Bend/Corner flyout -> test Esc closes flyout -> re-open -> Laser Etch
  await page.getByTestId('tool-sheet-more-flyout').click();
  await expect(page.getByTestId('ribbon-flyout-menu')).toBeVisible();
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('ribbon-flyout-menu')).toBeHidden();

  await page.getByTestId('tool-sheet-more-flyout').click();
  await page.getByTestId('tool-sheet-laser-etch').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.getByTestId('sm-etch-text').fill('W4-S1-UI');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const buckets = await page.evaluate(() => {
    window.__TUBECAD__!.shell.sceneMgr.renderImmediate();
    return window.__TUBECAD__!.shell.sceneMgr.meshBuilder.bedgGroup.children
      .map((c) => c.userData.bedgBucket as string | undefined)
      .filter((x): x is string => Boolean(x));
  });
  expect(buckets).toEqual(expect.arrayContaining(['solid', 'bend_up', 'etch']));

  // 3. Open Bend Table & DFM Drawer -> Edit K-Factor inline -> Verify Bend_Tables.csv & 4-Rule DFM tab
  await page.getByTestId('tool-sheet-bend-table').click();
  await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
  await expect(page.getByTestId('bend-row-1')).toBeVisible();
  const baBefore = await page.evaluate(
    () => window.__TUBECAD__!.store.domainUi.lastBendTable.value!.parts[0]!.bends[0]!.bendAllowanceMm
  );
  const blankBefore = await page.getByTestId('bend-drawer-blank-summary').textContent();
  await page.getByTestId('bend-edit-k-1').fill('0.50');
  await page.getByTestId('bend-edit-apply-1').click();
  await page.waitForFunction(
    () => (window.__TUBECAD__?.store.domainUi.lastBendTable.value?.parts[0]?.bends[0]?.kFactor ?? 0) >= 0.49,
    undefined,
    { timeout: 10000 }
  );
  const baAfter = await page.evaluate(
    () => window.__TUBECAD__!.store.domainUi.lastBendTable.value!.parts[0]!.bends[0]!.bendAllowanceMm
  );
  expect(baAfter).toBeGreaterThan(baBefore);
  const blankAfter = await page.getByTestId('bend-drawer-blank-summary').textContent();
  expect(blankAfter).not.toBe(blankBefore);

  await page.getByTestId('bend-drawer-tab-dfm').click();
  await expect(page.getByTestId('dfm-rule-R1')).toBeVisible();
  await expect(page.getByTestId('dfm-rule-R4')).toBeVisible();
  await page.getByTestId('bend-drawer-tab-bends').click();

  const [csvDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('btn-download-bend-csv').click(),
  ]);
  const csvPath = await csvDl.path();
  expect(csvPath).toBeTruthy();
  const csvText = fs.readFileSync(csvPath!, 'utf8');
  expect(csvText).toContain('Seq');

  // 4. Open Fold Simulation Bar (while Bend Table Drawer is also open -> check 0 px² overlap!)
  const undoBeforeSim = await page.evaluate(() => window.__TUBECAD__!.store.undoDepth.value);
  await page.getByTestId('tool-sheet-fold-sim').click();
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await expect(page.getByTestId('fold-sim-advisory-badge')).toContainText('Advisory Pre-Check');

  await assertZeroOverlayOverlap(page, 'Drawer+FoldSim 1366x768 PhotoBooth');

  // Switch to Dark Sky & verify 0 px² overlap at 1366x768 and 1024x640
  await page.getByTestId('btn-toggle-theme').click();
  expect(await page.evaluate(() => document.documentElement.getAttribute('data-theme'))).toBe('dark-sky');
  await assertZeroOverlayOverlap(page, 'Drawer+FoldSim 1366x768 DarkSky');

  await page.setViewportSize({ width: 1024, height: 640 });
  await page.waitForTimeout(120);
  await assertZeroOverlayOverlap(page, 'Drawer+FoldSim 1024x640 DarkSky');

  // Simultaneous Card + BendTableDrawer + FoldSimBar at 1024x640 -> 0 px² overlap & Apply button unclipped!
  await page.getByTestId('tool-sheet-edge-flange').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await assertZeroOverlayOverlap(page, 'Card+Drawer+FoldSim 1024x640 DarkSky');
  const applyInsideDrawer = await page.evaluate(() => {
    const dr = document.querySelector('[data-testid="sheet-bend-table-drawer"]')?.getBoundingClientRect();
    const btn = document.querySelector('[data-testid="bend-edit-apply-1"]')?.getBoundingClientRect();
    return Boolean(dr && btn && btn.right <= dr.right + 1);
  });
  expect(applyInsideDrawer).toBe(true);
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Restore Photo Booth & 1366x768
  await page.getByTestId('btn-toggle-theme').click();
  expect(await page.evaluate(() => document.documentElement.getAttribute('data-theme'))).toBe('photo-booth');
  await page.setViewportSize({ width: 1366, height: 768 });
  await page.waitForTimeout(120);

  // Drive Fold Sim 0% -> 50% -> 100%, verify monotonic bboxHeightZMm & unchanged undoDepth
  await page.getByTestId('btn-fold-flat').click();
  await page.waitForFunction(
    () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1)) < 0.01
  );
  const z0 = await page.evaluate(() => window.__TUBECAD__!.store.domainUi.sheetFoldSim.value.lastResult!.bboxHeightZMm);

  await page.getByTestId('slider-fold-progress').fill('50');
  await page.getByTestId('slider-fold-progress').dispatchEvent('input');
  await page.waitForFunction(
    () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1) - 0.5) < 0.02
  );
  const z50 = await page.evaluate(() => window.__TUBECAD__!.store.domainUi.sheetFoldSim.value.lastResult!.bboxHeightZMm);

  await page.getByTestId('btn-fold-100').click();
  await page.waitForFunction(
    () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1) - 1.0) < 0.01
  );
  const z100 = await page.evaluate(() => window.__TUBECAD__!.store.domainUi.sheetFoldSim.value.lastResult!.bboxHeightZMm);

  expect(z0).toBeLessThanOrEqual(2.2);
  expect(z0).toBeLessThan(z50);
  expect(z50).toBeLessThan(z100);

  // Switch punch type to Straight -> still advisory pre-check
  await page.getByTestId('select-fold-punch').selectOption('Straight');
  await page.waitForFunction(
    () => window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.collisionReport?.punchType === 'Straight'
  );
  await expect(page.getByTestId('fold-sim-advisory-badge')).toContainText('Advisory Pre-Check');

  // Test discrete Play -> Pause (no background rAF after Pause)
  await page.getByTestId('btn-fold-flat').click();
  await page.waitForFunction(
    () => Math.abs((window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.lastResult?.progress01 ?? -1)) < 0.01
  );
  await page.getByTestId('btn-fold-play').click();
  await page.waitForFunction(
    () => (window.__TUBECAD__?.store.domainUi.sheetFoldSim.value.progress01 ?? 0) >= 0.05,
    undefined,
    { timeout: 10000 }
  );
  await page.getByTestId('btn-fold-play').click(); // Pause
  expect(await page.evaluate(() => window.__TUBECAD__!.store.domainUi.sheetFoldSim.value.playing)).toBe(false);

  // Verify 0 idle draw calls when FoldSimBar is open & paused (0 background rAF!)
  const idleCalls = await page.evaluate(async () => {
    const r = window.__TUBECAD__!.shell.sceneMgr.renderer;
    await new Promise((res) => setTimeout(res, 150));
    const c0 = r.info.render.calls;
    await new Promise((res) => setTimeout(res, 350));
    return r.info.render.calls - c0;
  });
  expect(idleCalls).toBe(0);

  // Mutual Exclusion with CopilotGhostBanner: if activeCopilotGhost != null, FoldSimBar hides cleanly!
  await page.evaluate(() => {
    const store = window.__TUBECAD__!.store;
    store.activeCopilotGhost.value = {
      intentSummary: 'Synthetic Ghost Mutual Exclusion Check',
      tubeScript: '# test',
      resolvedTransaction: { ops: [] },
      verifyReport: { rewardTotal: 10.0, pha1Passed: true, dfmAllClear: true },
      vqaResult: { passed: true, questions: [], feedback: '', tokensUsed: 0 },
      iterationsUsed: 1,
      providerId: 'mock-deterministic',
      modelId: 'mock',
    };
  });
  await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/);
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);

  // Opening BendTableDrawer dismisses Copilot Ghost via dismissGhostOnUserAction()
  await page.getByTestId('bend-drawer-close').click();
  await page.getByTestId('tool-sheet-bend-table').click();
  await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/);
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);

  // Esc closes BendTableDrawer first, then next Esc closes FoldSimBar & restores full scene w/ 0 Undo touch!
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-bend-table-drawer')).not.toHaveClass(/open/);
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);

  const undoAfterSim = await page.evaluate(() => window.__TUBECAD__!.store.undoDepth.value);
  expect(undoAfterSim).toBe(undoBeforeSim);

  // 5. Export 5-Layer DXF from Tab 5 Ribbon -> verify ALL 5 layers
  const [dxfDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-sheet-export-dxf').click(),
  ]);
  const dxfPath = await dxfDl.path();
  expect(dxfPath).toBeTruthy();
  const dxfText = fs.readFileSync(dxfPath!, 'utf8');
  for (const layer of ['CUT_OUTER', 'CUT_INNER', 'BEND_UP', 'BEND_DOWN', 'ETCH']) {
    expect(dxfText).toContain(layer);
  }

  // 5b. Unfold STEP (Pure RAM <input type="file"> -> stepBase64) using real STEP bytes from SM1!
  const sm1StepB64 = await page.evaluate(async () => {
    const exp = await window.__TUBECAD__!.store.router.call<{ ok: boolean; stepBase64: string }>(
      'workspace.export_step_bytes',
      { includeSolidBodies: false, includeTubeMembers: false, includeSheetMetal: true, encoding: 'base64' }
    );
    return exp.result?.stepBase64 ?? '';
  });
  expect(sm1StepB64.length).toBeGreaterThan(200);
  await page.getByTestId('tool-sheet-unfold-step').click();
  await page.getByTestId('sm-unfold-mode').selectOption('Upload .step / .stp (RAM)');
  await page.getByTestId('sm-unfold-file').setInputFiles({
    name: 'ram_bracket.step',
    mimeType: 'application/step',
    buffer: Buffer.from(sm1StepB64, 'base64'),
  });
  await expect(page.getByTestId('sheet-card-banner')).toContainText('ram_bracket.step');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await expect(page.getByTestId('tree-body-SM2')).toBeVisible();

  // 5c. Trigger real Press-Brake DFM warning (hole too close to bend) & test click-to-focus location3D!
  await page.getByTestId('tool-sheet-more-flyout').click();
  await page.getByTestId('tool-sheet-normal-cut').click();
  await page.getByTestId('sm-adv-part').fill('SM1');
  await page.getByTestId('sm-cut-cx').fill('60 mm');
  await page.getByTestId('sm-cut-cy').fill('3 mm');
  await page.getByTestId('sm-cut-radius').fill('2 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await page.getByTestId('tool-sheet-bend-table').click();
  await page.getByTestId('bend-drawer-part-select').selectOption('1');
  await page.getByTestId('bend-drawer-tab-dfm').click();
  const holeWarn = page.getByTestId('dfm-violation-WARN_HOLE_TO_BEND').first();
  await expect(holeWarn).toBeVisible();
  await holeWarn.click();
  expect(await page.evaluate(() => window.__TUBECAD__!.store.statusBanner.value ?? '')).toContain('Focused DFM WARN_HOLE_TO_BEND');

  // 5d. Undo-deleted part fallback in Bend Table Drawer (select SM2 -> Ctrl+Z deletes SM2 -> Drawer DXF exports SM1!)
  await page.getByTestId('bend-drawer-part-select').selectOption('2');
  await page.keyboard.press('Control+z'); // Undo NormalCut
  await page.keyboard.press('Control+z'); // Undo Unfold STEP -> SM2 deleted!
  await expect(page.getByTestId('tree-body-SM2')).toHaveCount(0);
  await page.waitForFunction(() => window.__TUBECAD__?.store.domainUi.bendTablePartId.value === 1);
  const [fallbackDxf] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('btn-drawer-export-dxf').click(),
  ]);
  expect(fallbackDxf.suggestedFilename()).toBe('SM1_flat_5layer.dxf');
  await page.getByTestId('bend-drawer-close').click();

  // 5e. Tab 7 (Inspect & Export) auto-detects selected SM1 -> 5-Layer DXF even when a flat solid plate B1 also exists!
  const flatPlateTx = compileTubeScript(
    "with ws.sketch(support='XY', name='PlateSk') as sk:\n" +
    '    sk.center_rect((200.0, 200.0), w=60.0, h=40.0)\n' +
    "ws.extrude(sk, depth=3.0, name='FlatPlate3mm')\n",
    'W4_T1_FLAT_PLATE'
  );
  expect((await page.evaluate((tx) => window.__TUBECAD__!.store.commitTransaction(tx, false), flatPlateTx)).ok).toBe(true);
  await page.getByTestId('tree-body-SM1').click();
  await page.getByTestId('tab-InspectExport').click();
  const [tab7Dxf] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-dxf').click(),
  ]);
  expect(tab7Dxf.suggestedFilename()).toBe('SM1_flat_5layer.dxf');
  const tab7DxfText = fs.readFileSync((await tab7Dxf.path())!, 'utf8');
  expect(tab7DxfText).toContain('BEND_UP');
  expect(tab7DxfText).toContain('CUT_OUTER');

  // 6. Convert Solid on a multi-feature box (Extrude + Fillet, keepOriginalBody=false -> atomic suppress) + Ctrl+Z restores B1!
  await waitForTubeCadBoot(page, '/?fresh=1');
  const boxTx = compileTubeScript(
    "with ws.sketch(support='XY', name='BoxSk') as sk:\n" +
    '    sk.center_rect((50.0, 30.0), w=100.0, h=60.0)\n' +
    "ws.extrude(sk, depth=30.0, name='Box100x60x30')\n",
    'W4_T1_CONVERT_BOX'
  );
  const cBox = await page.evaluate((tx) => window.__TUBECAD__!.store.commitTransaction(tx, false), boxTx);
  expect(cBox.ok).toBe(true);
  const cFillet = await page.evaluate(() =>
    window.__TUBECAD__!.store.commitTransaction({
      schemaVersion: 1,
      actor: 'UserCard',
      intentSummary: 'Fillet B1',
      ops: [{
        op: 'CreateFeatureOp',
        featureId: -103,
        typeId: 'solid.fillet',
        name: 'BoxFillet',
        params: {
          baseFeatureId: { kind: 'ObjectIdRef', val: 'B1' },
          radiusMm: { kind: 'LengthMm', val: 2.0 },
          filletAllEdges: { kind: 'Boolean', val: true },
          tangentPropagation: { kind: 'Boolean', val: true },
        },
      }],
    }, false)
  );
  expect(cFillet.ok).toBe(true);
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  await page.getByTestId('tab-SheetMetal').click();
  await page.getByTestId('tool-sheet-convert-solid').click();
  await expect(page.getByTestId('sm-conv-body')).toHaveValue('B1');
  await page.getByTestId('sm-conv-keep').uncheck();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await expect(page.getByTestId('tree-body-SM1')).toBeVisible();
  await expect(page.getByTestId('tree-body-B1')).toHaveCount(0);

  await page.keyboard.press('Control+z');
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();
  await expect(page.getByTestId('tree-body-SM1')).toHaveCount(0);

  // 7. Flyout advanced cards (Miter, Closed/Welded Corner, Corner Relief, Break Corner, Bend Notch, Jog, Sketched Bend)
  await waitForTubeCadBoot(page, '/?fresh=1');
  await page.getByTestId('tab-SheetMetal').click();
  await page.getByTestId('tool-sheet-base-flange').click();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  for (const toolTid of ['tool-sheet-miter-flange', 'tool-sheet-closed-corner', 'tool-sheet-corner-relief', 'tool-sheet-break-corner', 'tool-sheet-bend-notch']) {
    await page.getByTestId('tool-sheet-more-flyout').click();
    await page.getByTestId(toolTid).click();
    await expect(page.getByTestId('zone-command-card')).toBeVisible();
    await page.getByTestId('card-btn-ok').click();
    await expect(page.getByTestId('zone-command-card')).toBeHidden();
  }
  await page.getByTestId('tool-sheet-base-flange').click();
  await page.getByTestId('sm-base-name').fill('JogPart');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await page.getByTestId('tool-sheet-more-flyout').click();
  await page.getByTestId('tool-sheet-jog').click();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  expect(consoleErrors, `Unexpected browser console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Unexpected uncaught page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
