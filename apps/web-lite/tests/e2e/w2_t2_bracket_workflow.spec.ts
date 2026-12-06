// apps/web-lite/tests/e2e/w2_t2_bracket_workflow.spec.ts
// W2-T2: Full Reverse-Engineering Bracket Workflow E2E on Real Chrome 158 + Hardware D3D11 WebGL2.

import { expect, test } from '@playwright/test';
import { buildWavyChassisBinaryStl, projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

test('W2-T2: STL Scan -> Fit Plane + Live Section -> 2D Sketch (Unit Expr + 25-Step Coalesced Drag) -> Extrude UpToStl + Fillet + Hole Wizard -> Timeline Edit & R500 Negative', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Stream wavy chassis STL scan (3,200 triangles around Z ~ 45 mm)
  const stlBuf = buildWavyChassisBinaryStl(40, 120, 45, 1.2);
  await page.locator('[data-testid="input-stl-file"]').setInputFiles({
    name: 'wavy_chassis_pad.stl',
    mimeType: 'model/stl',
    buffer: stlBuf,
  });
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.store.snapshot.value?.globalAndScan.scanLoaded));

  // Snap camera to Isometric & Fit All so 3D picks have clean perspective visibility
  await page.getByTestId('vc-iso').click();
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);

  // 2. Tab 2: Fit Plane on STL Scan + Live Section Slice
  await page.getByTestId('tab-DatumSlice').click();
  await page.getByTestId('tool-fit-plane').click();
  const stlSeedClient = await projectWorldToClient(page, [0, 0, 46.2]);
  await page.mouse.click(stlSeedClient.x, stlSeedClient.y);
  await expect(page.getByTestId('domain-card-metrics')).toContainText('RMS =');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Verify custom DatumPlane created + run Live Section Slice across Top Plane (Y=0)
  await page.getByTestId('tree-plane--2').click();
  await page.getByTestId('tool-live-slice').click();
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  const liveLoops = await page.evaluate(() => window.__TUBECAD__!.store.latestTcms.value?.datm?.liveSectionLoopCount ?? 0);
  expect(liveLoops).toBeGreaterThanOrEqual(1);

  // 3. Create 2D Sketch on Front Plane (Z=0, looking toward wavy STL at Z=45)
  await page.getByTestId('tree-plane--1').click();
  await page.getByTestId('tab-Solid3D').click();
  await page.getByTestId('tool-create-sketch').click();
  await expect(page.getByTestId('tab-Sketch2D')).toBeVisible();
  await page.waitForTimeout(260); // Allow camera Normal-To Slerp to settle

  // Draw Corner Rectangle from (0, 0) to (50, 40) via real WebGL canvas clicks!
  await page.getByTestId('sk-rect').click();
  const c0 = await projectWorldToClient(page, [0, 0, 0]);
  const c1 = await projectWorldToClient(page, [50, 40, 0]);
  await page.mouse.click(c0.x, c0.y);
  await page.mouse.click(c1.x, c1.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 4);

  // Draw interior Circle hole at (30, 20) radius ~6 mm
  await page.getByTestId('sk-circle').click();
  const cc = await projectWorldToClient(page, [30, 20, 0]);
  const cr = await projectWorldToClient(page, [36, 20, 0]);
  await page.mouse.click(cc.x, cc.y);
  await page.mouse.click(cr.x, cr.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.circles.length ?? 0) === 1);

  // Apply Smart Dimension with unit formula "80 / 2 + 20 mm" (= 60 mm!) on bottom horizontal line
  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('input-sketch-dim-expr').fill('80 / 2 + 20 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const solvedWidthMm = await page.evaluate(() => {
    const pts = window.__TUBECAD__!.store.activeSketch.value!.snapshot.points;
    return Math.abs(pts[1]!.x - pts[0]!.x);
  });
  expect(solvedWidthMm).toBeCloseTo(60.0, 2);

  // 60 FPS SolveSpace Live Drag across 25 pointermove steps -> Coalesced into 1 Undo step!
  await page.getByTestId('sk-select').click();
  const topPtBefore = await page.evaluate(() => {
    const p2 = window.__TUBECAD__!.store.activeSketch.value!.snapshot.points[2]!;
    return [p2.x, p2.y, 0] as [number, number, number];
  });
  const undoBeforeDrag = await page.evaluate(() => window.__TUBECAD__!.store.undoDepth.value);

  const dragStartScreen = await projectWorldToClient(page, topPtBefore);
  await page.mouse.move(dragStartScreen.x, dragStartScreen.y);
  await page.mouse.down();
  for (let step = 1; step <= 25; step++) {
    const targetY = topPtBefore[1] + step * 1.4; // Drag corner Y from 40 -> 75 mm (solved horizontal top edge >= 57 mm)
    const ptScreen = await projectWorldToClient(page, [topPtBefore[0], targetY, 0]);
    await page.mouse.move(ptScreen.x, ptScreen.y);
  }
  await page.mouse.up();

  await page.waitForFunction((u0) => (window.__TUBECAD__?.store.undoDepth.value ?? 0) === u0 + 1, undoBeforeDrag);
  const draggedHeight = await page.evaluate(() => window.__TUBECAD__!.store.activeSketch.value!.snapshot.points[2]!.y);
  expect(draggedHeight).toBeGreaterThan(52);

  // Press Ctrl+Z ONCE -> entire 25-step drag reverts in ONE Undo step!
  await page.keyboard.press('Control+z');
  await page.waitForFunction((u0) => (window.__TUBECAD__?.store.undoDepth.value ?? -1) === u0, undoBeforeDrag);
  const undoneHeight = await page.evaluate(() => window.__TUBECAD__!.store.activeSketch.value!.snapshot.points[2]!.y);
  expect(undoneHeight).toBeCloseTo(topPtBefore[1], 1);

  // Redo (Ctrl+Y) restores the dragged height
  await page.keyboard.press('Control+y');
  await page.waitForFunction((u0) => (window.__TUBECAD__?.store.undoDepth.value ?? 0) === u0 + 1, undoBeforeDrag);

  // Fully constrain remaining DOFs (vertical height + hole center & radius) and verify DOF === 0!
  const skIds = await page.evaluate(() => {
    const snap = window.__TUBECAD__!.store.activeSketch.value!.snapshot;
    return { vLineId: snap.lines[1]!.id, cirCenterId: snap.circles[0]!.center, cirId: snap.circles[0]!.id };
  });
  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('input-sketch-dim-e1').fill(String(skIds.vLineId));
  await page.getByTestId('input-sketch-dim-expr').fill('65 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('select-sketch-constraint-type').selectOption('1'); // Fixed center
  await page.getByTestId('input-sketch-dim-e1').fill(String(skIds.cirCenterId));
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('select-sketch-constraint-type').selectOption('12'); // Radius
  await page.getByTestId('input-sketch-dim-e1').fill(String(skIds.cirId));
  await page.getByTestId('input-sketch-dim-expr').fill('6 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const finalDof = await page.evaluate(() => window.__TUBECAD__!.store.activeSketch.value!.dof);
  expect(finalDof).toBe(0);

  await page.getByTestId('btn-finish-sketch').click();
  await expect(page.getByTestId('tab-Sketch2D')).toBeHidden();

  // 4. Tab 3: Extrude UpToStl (Weld Gap = 1.5 mm) -> GhostPreview -> Commit B1!
  await page.getByTestId('tool-extrude').click();
  await page.getByTestId('card-select-directionMode').selectOption('UpToStl');
  await page.getByTestId('card-input-weldOffsetGapMm').fill('1.5 mm');
  await page.waitForFunction(() => (window.__TUBECAD__?.shell.sceneMgr.meshBuilder.ghostGroup.children.length ?? 0) > 0);
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await expect(page.getByTestId('tree-body-B1')).toBeVisible();
  await expect(page.getByTestId('dfm-reward-score')).toContainText('10.0 / 10.0');

  // Hide STL temporarily via Scene Browser eye toggle so 3D canvas clicks hit B1 front/side edges & faces cleanly
  await page.locator('[data-testid="tree-scan-root"] .tc-eye-btn').click();
  await page.getByTestId('vc-iso').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);

  // 5. Real 3D Canvas Edge Pick -> Fillet R3.0 on B1!
  await page.getByTestId('tool-fillet').click();
  const edgeScreen = await page.evaluate(() => {
    const tc = window.__TUBECAD__!;
    const sceneMgr = tc.shell.sceneMgr;
    const cam = sceneMgr.cameraCtrl.activeCamera;
    cam.updateMatrixWorld(true);
    const rect = sceneMgr.renderer.domElement.getBoundingClientRect();
    const bedg = tc.store.latestTcms.value!.bedg!;
    const s = bedg.segmentPositions;

    // Pick a straight edge (>= 35 mm) in the unobstructed center of the canvas (not covered by FloatingCommandCard on right)
    for (const e of bedg.edgeSlots) {
      if (e.curveTypeEnum !== 0 || e.lengthMm < 35) continue;
      const o = e.firstSegment * 6;
      const v = cam.position.clone().set(0.5 * (s[o]! + s[o + 3]!), 0.5 * (s[o + 1]! + s[o + 4]!), 0.5 * (s[o + 2]! + s[o + 5]!));
      v.project(cam);
      const cx = rect.left + (v.x * 0.5 + 0.5) * rect.width;
      const cy = rect.top + (-v.y * 0.5 + 0.5) * rect.height;
      if (cx < rect.left + 40 || cx > rect.right - 330 || cy < rect.top + 60 || cy > rect.bottom - 50) continue;
      const hit = sceneMgr.arbitrator.pickTop(sceneMgr.buildPickContext(cx, cy));
      if (hit?.category === 'SolidEdge') return { x: cx, y: cy };
    }
    throw new Error('No unobstructed visible straight edge found on B1');
  });
  await page.mouse.click(edgeScreen.x, edgeScreen.y);
  await expect(page.getByTestId('card-pick-edgeRefs')).toContainText('B1.E');
  await page.getByTestId('card-input-radiusMm').fill('3.0 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // 6. Real 3D Canvas Face Pick -> Hole Wizard M10 (+ DIN 3124 Socket Preview)!
  // Snap to Back view (looking at Z=0 planar bottom face of B1) for an unambiguous planar face hit
  await page.getByTestId('vc-back').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);
  await page.getByTestId('tool-hole-wizard').click();
  await page.getByTestId('card-select-boltSize').selectOption('M10');
  const planarFacePt = await projectWorldToClient(page, [15, 20, 0]);
  await page.mouse.click(planarFacePt.x, planarFacePt.y);
  await expect(page.getByTestId('card-pick-entryPointsWorld')).toContainText('1 selected');
  const hasSocketGizmo = await page.evaluate(() => window.__TUBECAD__!.shell.gizmos.group.children.length > 0);
  expect(hasSocketGizmo).toBe(true);
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const volAtGap15 = await page.evaluate(
    () => window.__TUBECAD__!.store.snapshot.value!.parametricDag.activeBodies.find((b) => b.bodyHandle === 'B1')!.volumeMm3
  );

  // 7. Zone 5 ParametricTimelineBar: Double-Click Extrude -> Edit Weld Gap 1.5 -> 3.0 mm -> TopoRef v2 Re-Resolves!
  const extrudeChip = page.locator('[data-testid^="tl-node-solid.extrude-"]').first();
  await extrudeChip.dblclick();
  await expect(page.getByTestId('zone-command-card')).toBeVisible();
  await page.getByTestId('card-input-weldOffsetGapMm').fill('3.0 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const afterEditCheck = await page.evaluate(() => {
    const dag = window.__TUBECAD__!.store.snapshot.value!.parametricDag;
    const solidNodes = dag.nodes.filter((n) => n.type.startsWith('solid.'));
    const b1 = dag.activeBodies.find((b) => b.bodyHandle === 'B1')!;
    return {
      solidCount: solidNodes.length,
      allOk: solidNodes.every((n) => n.status === 'OK'),
      vol: b1.volumeMm3,
    };
  });
  expect(afterEditCheck.solidCount).toBe(3);
  expect(afterEditCheck.allOk).toBe(true);
  expect(afterEditCheck.vol).toBeLessThan(volAtGap15 - 500); // Larger weld gap reduces UpToStl boss height & volume!

  // Drag Rollback Bar back to 1 (only Extrude active) then forward to 3 (all 3 active)
  const rbSlider = page.getByTestId('timeline-rollback-slider');
  await rbSlider.fill('1');
  await rbSlider.dispatchEvent('change');
  await page.waitForFunction(
    () => window.__TUBECAD__?.store.snapshot.value?.parametricDag.nodes.some((n) => n.status === 'ROLLED_BACK') === true
  );
  await rbSlider.fill('3');
  await rbSlider.dispatchEvent('change');
  await page.waitForFunction(
    () => window.__TUBECAD__?.store.snapshot.value?.parametricDag.nodes.every((n) => n.status !== 'ROLLED_BACK') === true
  );

  // 8. Negative Control: Impossible Fillet R500 -> Red Error Banner -> Esc leaves B1 & stateHash 100% intact!
  const hashBeforeBadFillet = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);
  await page.getByTestId('vc-iso').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);
  await page.getByTestId('tool-fillet').click();
  const edgeScreen2 = await page.evaluate(() => {
    const tc = window.__TUBECAD__!;
    const sceneMgr = tc.shell.sceneMgr;
    const cam = sceneMgr.cameraCtrl.activeCamera;
    cam.updateMatrixWorld(true);
    const rect = sceneMgr.renderer.domElement.getBoundingClientRect();
    const bedg = tc.store.latestTcms.value!.bedg!;
    const s = bedg.segmentPositions;
    for (const e of bedg.edgeSlots) {
      if (e.curveTypeEnum !== 0 || e.convexityEnum !== 0 || e.lengthMm < 35) continue;
      const o = e.firstSegment * 6;
      const v = cam.position.clone().set(0.5 * (s[o]! + s[o + 3]!), 0.5 * (s[o + 1]! + s[o + 4]!), 0.5 * (s[o + 2]! + s[o + 5]!));
      v.project(cam);
      const cx = rect.left + (v.x * 0.5 + 0.5) * rect.width;
      const cy = rect.top + (-v.y * 0.5 + 0.5) * rect.height;
      if (cx < rect.left + 40 || cx > rect.right - 330 || cy < rect.top + 60 || cy > rect.bottom - 50) continue;
      const hit = sceneMgr.arbitrator.pickTop(sceneMgr.buildPickContext(cx, cy));
      if (hit?.category === 'SolidEdge' && hit.handle === e.handle) return { x: cx, y: cy };
    }
    throw new Error('No unobstructed visible sharp convex edge found on B1 for R500 negative test');
  });
  await page.mouse.click(edgeScreen2.x, edgeScreen2.y);
  await expect(page.getByTestId('card-pick-edgeRefs')).toContainText('B1.E');
  await page.getByTestId('card-input-radiusMm').fill('500');
  await page.getByTestId('card-btn-ok').click();

  await expect(page.getByTestId('card-live-banner')).toHaveClass(/err/);
  await expect(page.getByTestId('zone-command-card')).toBeVisible();

  await page.keyboard.press('Escape');
  await expect(page.getByTestId('zone-command-card')).toBeHidden();
  const hashAfterCancel = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);
  expect(hashAfterCancel).toBe(hashBeforeBadFillet);
});
