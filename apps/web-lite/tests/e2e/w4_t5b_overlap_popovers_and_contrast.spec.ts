// apps/web-lite/tests/e2e/w4_t5b_overlap_popovers_and_contrast.spec.ts
// W4-S5 Independent Hardening E2E: Verifies 0 px² overlap & 0 clipping across all transient popovers
// (26-View Space Popup, Select-Other, [D] Confirm Pill, Adaptive Mini-Bar resize/wide-face/Ctrl+K-Esc recovery),
// SubDEditMode + Top HUD Crop Box exclusion, 1024x640 Top HUD 0-clipping, Dark Sky tag contrast & 0 tofu glyphs (<= 450 lines).

import { expect, test, type Page } from '@playwright/test';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

const OVERLAY_IDS = [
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

async function assertZeroOverlapAndClipping(page: Page, label: string): Promise<void> {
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
        if (dx * dy > 0) overlaps.push({ a: a.id, b: b.id, areaPx2: Math.round(dx * dy * 100) / 100 });
      }
    }
    return { overlaps, clipped };
  }, [...OVERLAY_IDS]);

  expect(res.overlaps, `Overlap in ${label}: ${JSON.stringify(res.overlaps)}`).toEqual([]);
  expect(res.clipped, `Clipping in ${label}: ${JSON.stringify(res.clipped)}`).toEqual([]);
}

function relativeLuminance(rgb: [number, number, number]): number {
  const lin = rgb.map((v) => {
    const s = v / 255;
    return s <= 0.03928 ? s / 12.92 : Math.pow((s + 0.055) / 1.055, 2.4);
  });
  return 0.2126 * lin[0]! + 0.7152 * lin[1]! + 0.0722 * lin[2]!;
}

function parseRgb(str: string): [number, number, number] {
  const m = str.match(/rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)/);
  if (!m) throw new Error(`Cannot parse color: ${str}`);
  return [Number(m[1]), Number(m[2]), Number(m[3])];
}

test('W4-T5b: Popover Zero-Overlap (26-View/Select-Other/D-Pill/Mini-Bar), SubDEdit+Crop Exclusion, 1024 HUD Fit & Dark Sky Tag Contrast', async ({
  page,
}) => {
  test.setTimeout(120000);
  const consoleErrors: string[] = [];
  const pageErrors: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
  page.on('pageerror', (e) => pageErrors.push(String(e)));

  await page.setViewportSize({ width: 1366, height: 768 });
  await waitForTubeCadBoot(page, '/?fresh=1');

  // Seed SM1 (4 bends) + Sub-D CurvedPatch via real UI
  await page.getByTestId('tab-SheetMetal').click();
  await page.getByTestId('tool-sheet-base-flange').click();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await page.getByTestId('tool-sheet-edge-flange').click();
  await page.getByTestId('sm-ef-edges').fill('0, 1, 2, 3');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('tab-SurfaceSubD').click();
  await page.getByTestId('tool-surf-create-flyout').click();
  await page.getByTestId('tool-surf-primitive').click();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Verify 0 Windows tofu emoji glyphs in Surface Ribbon & Create Flyout
  const symLabel = await page.getByTestId('tool-surf-symmetry').textContent();
  expect(symLabel).not.toContain('🪞');
  expect(symLabel).toContain('Symmetry');

  // 1. Space 26-View Popup hides Mini-Bar & avoids ViewCube, FloatingCommandCard & SubDTriadNumericPill
  await page.evaluate(() => { window.__TUBECAD__!.store.lastPointerScreen.value = { x: 920, y: 180 }; });
  await page.getByTestId('tree-body-SM1').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await page.keyboard.press('Space');
  await expect(page.getByTestId('popup-26-views')).toBeVisible();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await assertZeroOverlapAndClipping(page, '1366 Space 26-View + MiniBar hidden');
  await page.keyboard.press('Space');
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();

  await page.getByTestId('tool-surf-thicken').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.keyboard.press('Space');
  await expect(page.getByTestId('popup-26-views')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1366 Space 26-View + FloatingCommandCard');
  await page.keyboard.press('Space');
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('tool-surf-edit-cage').click();
  await page.waitForFunction(() => window.__TUBECAD__?.store.fsm.mode.value === 'SubDEditMode');
  await expect(page.getByTestId('subd-triad-numeric-pill')).toHaveClass(/open/);
  await page.keyboard.press('Space');
  await expect(page.getByTestId('popup-26-views')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1366 Space 26-View + SubDTriadNumericPill');
  await page.keyboard.press('Space');

  // 2. SubDEditMode + Top HUD Crop Box MUST exit SubDEditMode (0 overlap & Cancel clickable!)
  await page.getByTestId('hud-crop-box').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await expect(page.getByTestId('subd-triad-numeric-pill')).not.toHaveClass(/open/);
  await assertZeroOverlapAndClipping(page, '1366 SubDEditMode -> hud-crop-box');
  await page.getByTestId('card-btn-cancel').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // 3. Adaptive Mini-Bar resize 1366 -> 1024, Wide 7-Button SolidFace near ViewCube, Ctrl+K/BendTable/FoldSim recovery
  await page.getByTestId('btn-surf-mode-heatmap').click();
  await expect(page.getByTestId('heatmap-lut-legend')).toHaveClass(/open/);
  await page.evaluate(() => {
    const s = window.__TUBECAD__!.store;
    s.lastPointerScreen.value = { x: 1050, y: 20 };
    s.selectedEntity.value = null;
  });
  await page.getByTestId('tree-body-SM1').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1366 MiniBar ptr near ViewCube');

  await page.setViewportSize({ width: 1024, height: 640 });
  await page.waitForTimeout(80);
  await assertZeroOverlapAndClipping(page, '1366->1024 Resize while MiniBar open');

  // Wide 7-button planar SolidFace near ViewCube at 1024x640
  await page.evaluate(() => {
    const s = window.__TUBECAD__!.store;
    s.lastPointerScreen.value = { x: 700, y: 100 };
    s.selectedEntity.value = {
      tier: 4, category: 'SolidFace', handle: 'B1.F1', label: 'Face B1.F1',
      pointWorld: [0, 0, 0], normalWorld: [0, 0, 1], screenDistPx: 0, rayDepthMm: 10,
    };
  });
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1024 Wide SolidFace MiniBar near ViewCube');

  // Ctrl+K -> Esc recovery & BendTable -> Close recovery & FoldSim -> Esc recovery
  await page.keyboard.press('Control+k');
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1024 MiniBar restored after Ctrl+K Esc');

  await page.evaluate(() => window.__TUBECAD__!.shell.bendTableDrawer.open());
  await expect(page.getByTestId('sheet-bend-table-drawer')).toHaveClass(/open/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await assertZeroOverlapAndClipping(page, '1024 BendTableDrawer + HeatmapLUT');
  await page.getByTestId('bend-drawer-close').click();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1024 MiniBar restored after BendTable close');

  await page.evaluate(() => void window.__TUBECAD__!.shell.foldSimBar.open());
  await expect(page.getByTestId('sheet-fold-sim-bar')).toHaveClass(/open/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('sheet-fold-sim-bar')).not.toHaveClass(/open/);
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1024 MiniBar restored after FoldSim Esc');

  // 4. Select-Other & [D] Confirm Pill at extreme bottom-right (1024x640 + Heatmap LUT + InspectionStrip)
  await page.evaluate(() => {
    const vp = document.querySelector('[data-testid="zone-center-viewport"]')!.getBoundingClientRect();
    const sel = window.__TUBECAD__!.store.selectedEntity.value!;
    window.__TUBECAD__!.shell.hud.openSelectOtherAt(vp.right - 15, vp.bottom - 15, [sel, sel, sel]);
  });
  await expect(page.getByTestId('select-other-popover')).toBeVisible();
  await expect(page.getByTestId('adaptive-mini-bar')).toBeHidden();
  await assertZeroOverlapAndClipping(page, '1024 Select-Other at bottom-right');
  await page.evaluate(() => window.__TUBECAD__!.shell.hud.hidePopovers());

  await page.getByTestId('tool-surf-thicken').click();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.evaluate(() => {
    window.__TUBECAD__!.store.lastPointerScreen.value = { x: 740, y: 440 };
    window.__TUBECAD__!.shell.hud.summonConfirmPillAtCursor();
  });
  await expect(page.getByTestId('d-confirm-pill')).toBeVisible();
  await assertZeroOverlapAndClipping(page, '1024 D-ConfirmPill at bottom-right + CommandCard + HeatmapLUT');
  await page.getByTestId('card-btn-cancel').click();
  await page.evaluate(() => window.__TUBECAD__!.shell.hud.hidePopovers());

  // 5. Top HUD zero horizontal overflow at 1024x640 (Persp & Nav: SW fully visible!)
  const hudOverflow = await page.evaluate(() => {
    const el = document.querySelector('[data-testid="viewport-top-hud"]') as HTMLElement;
    return { scrollW: el.scrollWidth, clientW: el.clientWidth, overflowPx: el.scrollWidth - el.clientWidth };
  });
  expect(hudOverflow.overflowPx, `Top HUD clipped at 1024x640: ${JSON.stringify(hudOverflow)}`).toBeLessThanOrEqual(2);

  // 6. Dark Sky Scene Browser tag contrast (WCAG AA >= 4.5:1)
  await page.getByTestId('btn-toggle-theme').click();
  await page.waitForFunction(() => document.documentElement.getAttribute('data-theme') === 'dark-sky');
  const tagColors = await page.evaluate(() => {
    const panelBg = window.getComputedStyle(document.querySelector('[data-testid="zone-left-browser"]')!).backgroundColor;
    const dof = window.getComputedStyle(document.querySelector('.tc-tag-dof')!).color;
    const okEl = document.querySelector('.tc-tag-ok');
    const ok = okEl ? window.getComputedStyle(okEl).color : null;
    return { panelBg, dof, ok };
  });
  const bgLum = relativeLuminance(parseRgb(tagColors.panelBg));
  const dofLum = relativeLuminance(parseRgb(tagColors.dof));
  const dofRatio = (Math.max(bgLum, dofLum) + 0.05) / (Math.min(bgLum, dofLum) + 0.05);
  expect(dofRatio, `Dark Sky .tc-tag-dof low contrast (${dofRatio.toFixed(2)}:1)`).toBeGreaterThanOrEqual(6.0);

  expect(consoleErrors, `Console errors: ${consoleErrors.join('; ')}`).toEqual([]);
  expect(pageErrors, `Page errors: ${pageErrors.join('; ')}`).toEqual([]);
});
