// apps/web-lite/tests/e2e/w2_t2b_multipick_sketch_and_ui.spec.ts
// W2-T2B: Center Rect, Trim, Double-Click Sketch Dim Formula, ViewCube Bottom, Adaptive Mini-Bar,
// Draggable CommandCard, PickSlot × Clear/Remove, Oblique Extrude Gizmo & Multi-Pick Solid Features (Loft/Shell/Split/Boolean).

import { expect, test } from '@playwright/test';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

test('W2-T2B: Sketch CenterRect/Trim/DblClick-Dim + ViewCube Bottom + Mini-Bar + Oblique Gizmo + Draggable Card + Loft/Shell/Split/Boolean', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. ViewCube Bottom face (`vc-bottom`) & DatumPlane Adaptive Mini-Bar (`Live Slice` + `Offset Plane`)
  await expect(page.getByTestId('vc-bottom')).toBeVisible();
  await page.getByTestId('vc-bottom').click();
  await page.waitForTimeout(260);
  const camYAfterBottom = await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.cameraCtrl.activeCamera.position.y);
  expect(camYAfterBottom).toBeLessThan(-50);

  await page.getByTestId('vc-front').click();
  await page.waitForTimeout(260);
  await page.getByTestId('tree-plane--1').click();
  await expect(page.getByTestId('minibar-sketch-here')).toBeVisible();
  await expect(page.getByTestId('minibar-live-slice')).toBeVisible();
  await expect(page.getByTestId('minibar-offset-plane')).toBeVisible();

  // 2. Sketch 2D: Center Rectangle (`sk-rect-center`), Trim/Delete (`sk-trim`) & Double-Click On-Screen Dimension Formula!
  await page.getByTestId('minibar-sketch-here').click();
  await expect(page.getByTestId('tab-Sketch2D')).toBeVisible();
  await page.waitForTimeout(260);

  await page.getByTestId('sk-rect-center').click();
  const originScreen = await projectWorldToClient(page, [0, 0, 0]);
  const cornerScreen = await projectWorldToClient(page, [25, 18, 0]);
  await page.mouse.click(originScreen.x, originScreen.y);
  await page.mouse.click(cornerScreen.x, cornerScreen.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 6);

  // Draw an overhanging horizontal line across the right vertical edge (x=25) from (10, 5) to (45, 5), then Trim overhang!
  await page.getByTestId('sk-line').click();
  const lStart = await projectWorldToClient(page, [10, 5, 0]);
  const lEnd = await projectWorldToClient(page, [45, 5, 0]);
  await page.mouse.click(lStart.x, lStart.y);
  await page.mouse.click(lEnd.x, lEnd.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 7);

  await page.getByTestId('sk-trim').click();
  const overhangClick = await projectWorldToClient(page, [38, 5, 0]);
  await page.mouse.click(overhangClick.x, overhangClick.y);
  await page.waitForFunction(() => {
    const sk = window.__TUBECAD__?.store.activeSketch.value?.snapshot;
    if (!sk || sk.lines.length < 7) return false;
    const trimmed = sk.lines[6]!;
    const pe = sk.points.find((p) => p.id === trimmed.e)!;
    return Math.abs(pe.x - 25) < 0.5;
  });

  // Click the remaining interior segment (15, 5) with `sk-trim` -> deletes standalone segment cleanly!
  const remSegClick = await projectWorldToClient(page, [15, 5, 0]);
  await page.mouse.click(remSegClick.x, remSegClick.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 6);

  // Add Smart Dimension "50 mm" on bottom horizontal line -> On-screen badge appears -> Double-click to edit formula "80 / 2 + 5 mm" (= 45 mm)!
  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('input-sketch-dim-expr').fill('50 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  const dimBadge = page.getByTestId('sketch-dim-label-1');
  await expect(dimBadge).toBeVisible();
  await expect(dimBadge).toContainText('50 mm');

  await dimBadge.dblclick();
  const inlineInput = page.getByTestId('sketch-dim-inline-input');
  await expect(inlineInput).toBeVisible();
  await inlineInput.fill('80 / 2 + 5 mm');
  await inlineInput.press('Enter');

  await expect(page.getByTestId('sketch-dim-label-1')).toContainText('45 mm');
  const widthAfterInlineEdit = await page.evaluate(() => {
    const pts = window.__TUBECAD__!.store.activeSketch.value!.snapshot.points;
    return Math.abs(pts[1]!.x - pts[0]!.x);
  });
  expect(widthAfterInlineEdit).toBeCloseTo(45.0, 2);

  await page.getByTestId('btn-finish-sketch').click();

  // Select closed SketchProfile on canvas -> verify Cut-Extrude button on Adaptive Mini-Bar!
  const profScreen = await projectWorldToClient(page, [5, 5, 0]);
  await page.mouse.click(profScreen.x, profScreen.y);
  await expect(page.getByTestId('minibar-extrude')).toBeVisible();
  await expect(page.getByTestId('minibar-cut-extrude')).toBeVisible();
  await expect(page.getByTestId('minibar-revolve')).toBeVisible();
  await page.keyboard.press('Escape');

  // 3. Create Oblique Sketch (normal = [0, 0.6, 0.8], origin = [10, 20, 35]) -> Test inline Diameter (Ø) & Angle (rad/deg) formula editing while orbiting camera, then Extrude Gizmo Arrow!
  await page.evaluate(async () => {
    await window.__TUBECAD__!.store.commitTransaction({
      actor: 'UserCard',
      intentSummary: 'Create Oblique Sketch 2',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -1,
          supportKind: 'Plane',
          plane: { kind: 'Plane3D', val: { origin: [10, 20, 35], normal: [0, 0.6, 0.8], xAxis: [1, 0, 0] } },
          initialSnapshot: {
            points: [
              { id: 1, x: -15, y: -12, c: false },
              { id: 2, x: 15, y: -12, c: false },
              { id: 3, x: 15, y: 12, c: false },
              { id: 4, x: -15, y: 12, c: false },
              { id: 9, x: 0, y: 0, c: false },
              { id: 10, x: 10, y: 5, c: true },
            ],
            lines: [
              { id: 5, s: 1, e: 2, c: false },
              { id: 6, s: 2, e: 3, c: false },
              { id: 7, s: 3, e: 4, c: false },
              { id: 8, s: 4, e: 1, c: false },
              { id: 11, s: 9, e: 10, c: true },
            ],
            circles: [{ id: 12, center: 9, r: 4, c: false }],
            arcs: [],
            constraints: [
              { id: 1, type: 2, e1: 5, e2: -1, val: 0 },
              { id: 2, type: 1, e1: 9, e2: -1, val: 0 },
            ],
            dimensions: [],
            nextEntityId: 13,
            nextConstraintId: 3,
            nextDimensionId: 1,
          },
        },
      ],
    });
  });

  // Open Oblique Sketch #2 -> add Diameter Ø ("8 mm") on circle #12 & Angle ("30 deg") between line #5 and construction ray #11,
  // then double-click edit BOTH while orbiting camera!
  await page.getByTestId('tree-sketch-2').dblclick();
  await expect(page.getByTestId('tab-Sketch2D')).toBeVisible();
  await page.waitForTimeout(260);

  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('select-sketch-constraint-type').selectOption('13'); // Diameter Ø
  await page.getByTestId('input-sketch-dim-e1').fill('12');
  await page.getByTestId('input-sketch-dim-expr').fill('8 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('sketch-dim-label-1')).toContainText('Ø8 mm');

  await page.getByTestId('sk-dimension').click();
  await page.getByTestId('select-sketch-constraint-type').selectOption('11'); // Angle
  await page.getByTestId('input-sketch-dim-e1').fill('5');
  await page.getByTestId('input-sketch-dim-e2').fill('11');
  await page.getByTestId('input-sketch-dim-expr').fill('30 deg');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('sketch-dim-label-2')).toContainText('30°');

  // Double-click Angle badge -> Orbit 3D camera WHILE inline input is open -> commit "pi / 4 rad" (= 45°)!
  await page.getByTestId('sketch-dim-label-2').dblclick();
  const angleInline = page.getByTestId('sketch-dim-inline-input');
  await expect(angleInline).toBeVisible();
  await page.evaluate(() => {
    const sm = window.__TUBECAD__!.shell.sceneMgr;
    sm.cameraCtrl.orbitImmediate(0.28, -0.18);
    sm.renderImmediate();
  });
  await expect(angleInline).toBeVisible();
  await angleInline.fill('pi / 4 rad');
  await angleInline.press('Enter');
  await expect(page.getByTestId('sketch-dim-label-2')).toContainText('45°');

  // Double-click Diameter badge -> edit formula "5 * 2 mm" (= Ø10 mm, radius = 5.0 mm)!
  await page.getByTestId('sketch-dim-label-1').dblclick();
  await page.getByTestId('sketch-dim-inline-input').fill('5 * 2 mm');
  await page.getByTestId('sketch-dim-inline-input').press('Enter');
  await expect(page.getByTestId('sketch-dim-label-1')).toContainText('Ø10 mm');
  const solvedObliqueCircleR = await page.evaluate(
    () => window.__TUBECAD__!.store.activeSketch.value!.snapshot.circles[0]!.r
  );
  expect(solvedObliqueCircleR).toBeCloseTo(5.0, 2);
  // Delete circle #12 so Sketch #2 returns to a clean 4-edge rectangular section for Loft -> Shell -> Split
  await page.evaluate(() => window.__TUBECAD__!.shell.sketchCtrl.deleteSketchEntity(12));
  await page.getByTestId('btn-finish-sketch').click();

  await page.getByTestId('vc-iso').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);

  await page.getByTestId('tab-Solid3D').click();
  await page.getByTestId('tool-extrude').click();

  // Verify Gizmo arrow uses oblique Sketch #2's true (origin=[10,20,35], normal=[0,0.6,0.8]), NOT [0,0,0]/[0,0,1]!
  const gizmoVecs = await page.evaluate(() => ({
    origin: window.__TUBECAD__!.shell.gizmos.currentArrowOrigin,
    dir: window.__TUBECAD__!.shell.gizmos.currentArrowDir,
  }));
  expect(gizmoVecs.origin![0]).toBeCloseTo(10, 2);
  expect(gizmoVecs.origin![1]).toBeCloseTo(20, 2);
  expect(gizmoVecs.origin![2]).toBeCloseTo(35, 2);
  expect(gizmoVecs.dir![1]).toBeCloseTo(0.6, 2);
  expect(gizmoVecs.dir![2]).toBeCloseTo(0.8, 2);

  // Drag FloatingCommandCard header all the way to the left viewport edge & verify clamping (>= 8px)!
  const cardHdr = page.getByTestId('card-drag-header');
  const hdrBoxBefore = (await cardHdr.boundingBox())!;
  await page.mouse.move(hdrBoxBefore.x + 60, hdrBoxBefore.y + 12);
  await page.mouse.down();
  await page.mouse.move(10, hdrBoxBefore.y + 20);
  await page.mouse.up();
  const hdrBoxAfter = (await cardHdr.boundingBox())!;
  expect(hdrBoxAfter.x).toBeLessThan(hdrBoxBefore.x - 500);
  const vpBox = (await page.getByTestId('zone-center-viewport').boundingBox())!;
  expect(hdrBoxAfter.x).toBeGreaterThanOrEqual(vpBox.x + 6);

  // Drag card back toward top-right so center of 3D canvas stays unobstructed for subsequent 3D picks
  await page.mouse.move(hdrBoxAfter.x + 60, hdrBoxAfter.y + 12);
  await page.mouse.down();
  await page.mouse.move(hdrBoxBefore.x + 60, hdrBoxBefore.y + 12);
  await page.mouse.up();

  // Test 0-based selectedProfileIndices (subId === 0) pick & × chip removal!
  await page.getByTestId('card-pick-selectedProfileIndices').click();
  const obProfPt = await projectWorldToClient(page, [18, 20, 35]);
  await page.mouse.click(obProfPt.x, obProfPt.y);
  await expect(page.getByTestId('card-pick-selectedProfileIndices')).toContainText('1 selected');
  await page.getByTestId('card-pick-remove-selectedProfileIndices-0').click();
  await expect(page.getByTestId('card-pick-selectedProfileIndices')).toContainText('Click in 3D to pick');
  // Clearing sketchId via × must also remove the 3D Extrude Gizmo arrow and disable OK!
  await page.getByTestId('card-pick-clear-sketchId').click();
  await expect(page.getByTestId('card-btn-ok')).toBeDisabled();
  expect(await page.evaluate(() => window.__TUBECAD__!.shell.gizmos.currentArrowOrigin)).toBeNull();
  await page.getByTestId('card-btn-cancel').click();

  // 4. Multi-Slot Pick Commands in UI: Loft (Sketch 1 + Sketch 2) -> Shell (via Planar Face Mini-Bar) -> Split Body (× clear + re-pick) -> Boolean!
  await page.getByTestId('tool-loft').click();
  const s1Pt = await projectWorldToClient(page, [0, 0, 0]);
  await page.mouse.click(s1Pt.x, s1Pt.y);
  await page.mouse.click(obProfPt.x, obProfPt.y);
  await expect(page.getByTestId('card-pick-sectionSketchIds')).toContainText('2 selected');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  // Select bottom planar face of B1 (at Z=0 in Back view) -> verify Adaptive Mini-Bar shows Shell + Live Slice + Offset Plane!
  await page.getByTestId('vc-back').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);
  const b1BottomPt = await projectWorldToClient(page, [0, 0, 0]);
  await page.mouse.click(b1BottomPt.x, b1BottomPt.y);
  await expect(page.getByTestId('minibar-shell')).toBeVisible();
  await expect(page.getByTestId('minibar-live-slice')).toBeVisible();
  await expect(page.getByTestId('minibar-offset-plane')).toBeVisible();

  // Open Shell directly from Adaptive Mini-Bar (`minibar-shell`) -> openFaceRefs pre-populated -> commit 2mm Shell!
  await page.getByTestId('minibar-shell').click();
  await expect(page.getByTestId('card-pick-openFaceRefs')).toContainText('1 selected');
  await page.getByTestId('card-input-wallThicknessMm').fill('2.0 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Split Body: clear default splitPlane via × (`card-pick-clear-splitPlane` disables OK), then pick Right Plane (YZ) & commit!
  await page.getByTestId('vc-iso').click();
  await page.waitForTimeout(260);
  await page.getByTestId('vc-fit-all').click();
  await page.waitForTimeout(260);
  await page.getByTestId('tool-split-body').click();
  await page.getByTestId('card-pick-clear-splitPlane').click();
  await expect(page.getByTestId('card-btn-ok')).toBeDisabled();

  // Pick Right Plane (YZ at X=10, Y=40, Z=0) in 3D to re-populate splitPlane
  const yzPlanePt = await projectWorldToClient(page, [0, 45, 45]);
  await page.mouse.click(yzPlanePt.x, yzPlanePt.y);
  await expect(page.getByTestId('card-btn-ok')).toBeEnabled();
  await page.getByTestId('card-input-clampGapMm').fill('1.0 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B2')).toBeVisible();

  // Create overlapping bridge boss B3 across X=0 and run Boolean Union (`firstShapeId` -> auto-advance -> `secondShapeId`)!
  await page.evaluate(async () => {
    const store = window.__TUBECAD__!.store;
    await store.commitTransaction({
      actor: 'UserCard',
      intentSummary: 'Create Bridge Sketch',
      ops: [
        {
          op: 'CreateSketchOp',
          sketchId: -1,
          supportKind: 'Plane',
          plane: { kind: 'Plane3D', val: { origin: [0, 0, 5], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
          initialSnapshot: {
            points: [
              { id: 1, x: -12, y: -6, c: false },
              { id: 2, x: 12, y: -6, c: false },
              { id: 3, x: 12, y: 6, c: false },
              { id: 4, x: -12, y: 6, c: false },
            ],
            lines: [
              { id: 5, s: 1, e: 2, c: false },
              { id: 6, s: 2, e: 3, c: false },
              { id: 7, s: 3, e: 4, c: false },
              { id: 8, s: 4, e: 1, c: false },
            ],
            circles: [],
            arcs: [],
            constraints: [],
            dimensions: [],
            nextEntityId: 9,
            nextConstraintId: 1,
            nextDimensionId: 1,
          },
        },
      ],
    });
    const skNodes = store.snapshot.value!.parametricDag.nodes.filter((n) => n.type === 'sketch');
    const newestSkId = skNodes[skNodes.length - 1]!.id;
    await store.commitTransaction({
      actor: 'UserCard',
      intentSummary: 'Create Bridge Boss',
      ops: [
        {
          op: 'CreateFeatureOp',
          featureId: -1,
          typeId: 'solid.extrude',
          name: 'BridgeB3',
          params: {
            sketchId: { kind: 'ObjectIdRef', val: newestSkId },
            directionMode: { kind: 'EnumChoice', val: 'Normal', idx: 0 },
            depthMm: { kind: 'LengthMm', val: 12 },
            mergeResult: { kind: 'Boolean', val: false },
          },
        },
      ],
    });
  });

  const activeHandlesBeforeBool = await page.evaluate(() =>
    window.__TUBECAD__!.store.snapshot.value!.parametricDag.activeBodies.map((b) => b.bodyHandle)
  );
  expect(activeHandlesBeforeBool.length).toBeGreaterThanOrEqual(3);
  const firstHandle = activeHandlesBeforeBool[0]!;
  const bridgeHandle = activeHandlesBeforeBool[activeHandlesBeforeBool.length - 1]!;

  await page.getByTestId(`tree-body-${firstHandle}`).click(); // Pre-selects firstHandle into firstShapeId -> auto-advances to secondShapeId!
  await page.getByTestId('tool-boolean').click();
  await expect(page.getByTestId('card-pick-firstShapeId')).toContainText(firstHandle);

  // Pick bridgeHandle into auto-advanced secondShapeId slot & commit Boolean Union!
  await page.getByTestId(`tree-body-${bridgeHandle}`).click();
  await expect(page.getByTestId('card-pick-secondShapeId')).toContainText(bridgeHandle);
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // Multi-round Undo -> Redo across Boolean + Bridge Boss + Split Body preserves exact stateHash!
  const hashAfterBoolean = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);
  await page.keyboard.press('Control+z');
  await page.keyboard.press('Control+z');
  await page.keyboard.press('Control+y');
  await page.keyboard.press('Control+y');
  await page.waitForFunction((expected) => window.__TUBECAD__?.store.stateHash.value === expected, hashAfterBoolean);
});
