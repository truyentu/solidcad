// apps/web-lite/tests/e2e/w2_t3_rollcage_notch_export.spec.ts
// W2-T3: Roll Cage + MinClamp Alert + 2-Click Laser ID Notch + Corner Gusset + STEP/DXF/YBC Exports E2E.

import fs from 'node:fs';
import { expect, test } from '@playwright/test';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

test('W2-T3: BentTube MinClamp #EF4444 Alert -> Valid T1 -> 45° Branch T2 -> 2-Click Laser ID Notch -> Gusset -> STEP/DXF/YBC Downloads', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Tab 4: Route BentTube T1 with intentionally short 35mm < 75mm straight clamp leg (180 - CLR 145 = 35mm!) -> verify #EF4444 red alert!
  await page.getByTestId('tab-TubeFrame').click();
  await page.getByTestId('tool-bent-tube').click();
  await page.getByTestId('input-bent-od').fill('48.3');
  await page.getByTestId('input-bent-wall').fill('3.0');
  await page.getByTestId('input-bent-clr').fill('145');
  await page.getByTestId('input-bent-clamp').fill('75');
  await page.getByTestId('input-bent-pi-points').fill('0, 0, 0\n0, 180, 0\n320, 180, 0');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Verify T1 mesh is colored alert red (#EF4444 -> R > 0.9, G < 0.35) AND DFM footer shows MinClamp diagnostic!
  const clampCheck = await page.evaluate(() => {
    const brep = window.__TUBECAD__!.store.latestTcms.value!.brep!;
    const r = brep.vertexColorsRgb[0]!;
    const g = brep.vertexColorsRgb[1]!;
    const diags = window.__TUBECAD__!.store.combinedDiagnostics;
    return { r, g, diagCount: diags.length, hasClampViolation: brep.entities[0]?.hasClampViolation };
  });
  expect(clampCheck.r).toBeGreaterThan(0.88);
  expect(clampCheck.g).toBeLessThan(0.35);
  expect(clampCheck.diagCount).toBeGreaterThan(0);

  // Undo invalid T1 and route valid BentTube T1 (straight legs >= 75mm -> steel blue #60A5FA!)
  await page.getByTestId('btn-undo').click();
  await page.waitForFunction(() => window.__TUBECAD__?.store.undoDepth.value === 0);
  await page.getByTestId('tool-bent-tube').click();
  await page.getByTestId('input-bent-od').fill('48.3');
  await page.getByTestId('input-bent-wall').fill('3.0');
  await page.getByTestId('input-bent-clr').fill('145');
  await page.getByTestId('input-bent-clamp').fill('75');
  await page.getByTestId('input-bent-pi-points').fill('0, 0, 0\n0, 420, 0\n400, 420, 0');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const blueCheck = await page.evaluate(() => {
    const brep = window.__TUBECAD__!.store.latestTcms.value!.brep!;
    return { r: brep.vertexColorsRgb[0]!, b: brep.vertexColorsRgb[2]! };
  });
  expect(blueCheck.b).toBeGreaterThan(0.9); // #60A5FA steel blue!

  // 2. Create 45° Diagonal CutWeldMember T2 (Ø42.4 x 2.6) intersecting T1 vertical leg at (0, 200, 0)
  await page.getByTestId('tool-cut-weld-tube').click();
  await page.getByTestId('input-cutweld-start').fill('200, 0, 0');
  await page.getByTestId('input-cutweld-end').fill('0, 200, 0');
  await page.getByTestId('input-cutweld-od').fill('42.4');
  await page.getByTestId('input-cutweld-wall').fill('2.6');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  await expect(page.getByTestId('tree-tube-T2')).toBeVisible();

  // Fit Front view (wait for Slerp before Fit All) so both T1 and T2 are clearly separated on screen!
  await page.getByTestId('vc-front').click();
  await page.waitForTimeout(250);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);

  // 3. Activate 2-Click Quick Notch & perform 2 real 3D canvas clicks through T2 & T1 centerlines!
  await page.getByTestId('tool-quick-notch').click();
  const branchPt = await projectWorldToClient(page, [80, 120, 0]); // Dead-center through T2 near upper junction
  const headerPt = await projectWorldToClient(page, [0, 80, 0]);   // Dead-center through T1 vertical leg
  await page.mouse.click(branchPt.x, branchPt.y);
  await page.mouse.click(headerPt.x, headerPt.y);

  // Verify Adaptive Mini-Bar pops up with Laser ID (0 Pen), Gap (mm) control & Verifier R = 10.0 / 10.0!
  await expect(page.getByTestId('adaptive-mini-bar')).toBeVisible();
  await expect(page.getByTestId('notch-minibar-wall')).toContainText('Laser: ID');
  const gapInput = page.getByTestId('notch-minibar-gap');
  await expect(gapInput).toBeVisible();
  await gapInput.fill('1.0');
  await gapInput.press('Enter');
  await page.waitForFunction(() => window.__TUBECAD__?.store.lastNotchSession.value?.weldGapMm === 1.0);
  await gapInput.fill('0.0');
  await gapInput.press('Enter');
  await page.waitForFunction(() => window.__TUBECAD__?.store.lastNotchSession.value?.weldGapMm === 0.0);

  const notchVerify = await page.evaluate(() => {
    const rep = window.__TUBECAD__!.store.lastVerifyReport.value!;
    const t2 = window.__TUBECAD__!.store.snapshot.value!.parametricDag.nodes.find((n) => n.handle === 'T2');
    return {
      hasNotch: t2?.hasNotch,
      penMm: rep.maxLaserInnerPenetrationMm ?? 0,
      reward: rep.rewardTotal,
    };
  });
  expect(notchVerify.hasNotch).toBe(true);
  expect(notchVerify.penMm).toBe(0);
  expect(notchVerify.reward).toBeCloseTo(10.0, 3);

  // Close Quick-Notch repeat mode with Escape
  await page.keyboard.press('Escape');

  // 4. Place Corner Gusset Plate between T1 and T2
  await page.getByTestId('tool-corner-gusset').click();
  await page.getByTestId('input-gusset-tube-a').fill('T1');
  await page.getByTestId('input-gusset-tube-b').fill('T2');
  await page.getByTestId('input-gusset-leg').fill('90');
  await page.getByTestId('input-gusset-thickness').fill('4.0');
  await page.getByTestId('input-gusset-hole').fill('20');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  // 5. Tab 5: Export STEP AP214, Flat DXF R12 (1:1 mm) & YBC CNC JSON via real browser downloads!
  await page.getByTestId('tab-InspectExport').click();

  // 5a. STEP AP214 Download
  const [stepDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-step').click(),
  ]);
  const stepPath = await stepDl.path();
  expect(stepPath).toBeTruthy();
  const stepContent = fs.readFileSync(stepPath!, 'utf8');
  expect(stepContent.length).toBeGreaterThan(20000);
  expect(stepContent).toContain('ISO-10303-21;');
  expect(stepContent).toContain('MANIFOLD_SOLID_BREP');

  // 5b. Flat Plate DXF R12 Download (select Gusset B1 first)
  await page.getByTestId('tree-body-B1').click();
  const [dxfDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-dxf').click(),
  ]);
  const dxfPath = await dxfDl.path();
  const dxfContent = fs.readFileSync(dxfPath!, 'utf8');
  expect(dxfContent).toContain('AC1009');
  expect(dxfContent).toContain('$INSUNITS');

  // 5c. YBC JSON Download (DEC-SC-004: T1 BentTube has non-empty ybcTable, T2 CutWeldMember has empty ybcTable: [])
  const [ybcDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('tool-export-ybc').click(),
  ]);
  const ybcPath = await ybcDl.path();
  const ybcJson = JSON.parse(fs.readFileSync(ybcPath!, 'utf8')) as {
    members: { handle: string; kind: string; ybcTable: unknown[] }[];
  };
  const mT1 = ybcJson.members.find((m) => m.handle === 'T1')!;
  const mT2 = ybcJson.members.find((m) => m.handle === 'T2')!;
  expect(mT1.ybcTable.length).toBeGreaterThanOrEqual(1);
  expect(mT2.ybcTable).toEqual([]);
});
