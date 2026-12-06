// apps/web-lite/tests/e2e/w2_t6_igpu_perf_and_zero_leak.spec.ts
// W2-T6: Hardware D3D11 WebGL2 iGPU Performance, Zero-Idle-Render (0 Draw Calls), 60 FPS Orbit/Drag & 50-Edit Zero-Leak Proof.

import { expect, test } from '@playwright/test';
import { buildWavyChassisBinaryStl, projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

test('W2-T6: Hardware D3D11 iGPU + 0 Idle Draw Calls + 200k-Tri Orbit/Drag/Pick Latency + 50-Edit Zero GPU Leak', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Verify Real Hardware WebGL2 (Direct3D11 / Intel HD 520 — NEVER SwiftShader!)
  const hwInfo = await page.evaluate(() => window.__TUBECAD__!.shell.sceneMgr.getHardwareInfo());
  expect(hwInfo.webgl2).toBe(true);
  expect(hwInfo.renderer).not.toMatch(/SwiftShader|llvmpipe|Software/i);

  // 2. Prove On-Demand Dirty-Flag Renderer executes ZERO draw calls over 500 ms idle!
  const idleRenderDelta = await page.evaluate(async () => {
    const renderer = window.__TUBECAD__!.shell.sceneMgr.renderer;
    await new Promise((r) => setTimeout(r, 250));
    const c0 = renderer.info.render.calls;
    await new Promise((r) => setTimeout(r, 500));
    const c1 = renderer.info.render.calls;
    return c1 - c0;
  });
  expect(idleRenderDelta).toBe(0);

  // 3. Load 200,000-triangle (316x316x2 = 199,712 tris, ~10 MB) STL scan + Solid Bracket B1 + BentTube T1
  const dense200kStl = buildWavyChassisBinaryStl(316, 160, 50, 2.0);
  await page.locator('[data-testid="input-stl-file"]').setInputFiles({
    name: 'dense_200k_chassis.stl',
    mimeType: 'model/stl',
    buffer: dense200kStl,
  });
  await page.waitForFunction(() => (window.__TUBECAD__?.store.snapshot.value?.globalAndScan.scanTriangleCount ?? 0) >= 199000);

  // Create Sketch + Extrude B1 + BentTube T1
  await page.getByTestId('tree-plane--1').click();
  await page.getByTestId('tab-Solid3D').click();
  await page.getByTestId('tool-create-sketch').click();
  await page.waitForTimeout(260);
  await page.getByTestId('sk-rect').click();
  const p0 = await projectWorldToClient(page, [0, 0, 0]);
  const p1 = await projectWorldToClient(page, [70, 50, 0]);
  await page.mouse.click(p0.x, p0.y);
  await page.mouse.click(p1.x, p1.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 4);

  // Benchmark 30 continuous SolveSpace `sketch.solve_drag` steps in Web Worker (after 3 warmup frames)!
  const sketchBench = await page.evaluate(async () => {
    const tc = window.__TUBECAD__!;
    tc.shell.sketchCtrl.beginPointDrag(3);
    for (let w = 1; w <= 3; w++) {
      await tc.shell.sketchCtrl.updatePointDragToUv(70 + w * 0.2, 50 + w * 0.2);
    }
    await new Promise((r) => requestAnimationFrame(() => r(null)));
    const solveTimes: number[] = [];
    const roundTrips: number[] = [];
    for (let i = 1; i <= 30; i++) {
      // Pace at real 60Hz VSync cadence so each sample measures the Worker+TCMS+SK2D round-trip cleanly
      await new Promise((r) => requestAnimationFrame(() => r(null)));
      const t0 = performance.now();
      const res = await tc.shell.sketchCtrl.updatePointDragToUv(71 + i * 0.5, 51 + i * 0.4);
      const rt = performance.now() - t0;
      if (res) {
        solveTimes.push(res.solveTimeMs);
        roundTrips.push(rt);
      }
    }
    await tc.shell.sketchCtrl.finishPointDrag();
    solveTimes.sort((a, b) => a - b);
    roundTrips.sort((a, b) => a - b);
    return {
      p50SolveMs: solveTimes[Math.floor(solveTimes.length * 0.5)] ?? 0,
      p95SolveMs: solveTimes[Math.floor(solveTimes.length * 0.95)] ?? 0,
      p95RoundTripMs: roundTrips[Math.floor(roundTrips.length * 0.95)] ?? 0,
    };
  });
  expect(sketchBench.p50SolveMs).toBeLessThan(0.8);
  expect(sketchBench.p95SolveMs).toBeLessThan(1.5);
  expect(sketchBench.p95RoundTripMs).toBeLessThanOrEqual(8.0);

  await page.getByTestId('btn-finish-sketch').click();
  await page.getByTestId('tool-extrude').click();
  await page.getByTestId('card-input-depthMm').fill('25 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  await page.getByTestId('tab-TubeFrame').click();
  await page.getByTestId('tool-bent-tube').click();
  await page.getByTestId('input-bent-pi-points').fill('-80, 0, 20\n-80, 320, 20\n220, 320, 20');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('zone-command-card')).toBeHidden();

  // 4. Measure 60-Frame Orbit Render Time & 100 SelectionArbitrator Queries on Live 200k-Tri + B1 + T1 Scene!
  const viewportPerf = await page.evaluate(() => {
    const sceneMgr = window.__TUBECAD__!.shell.sceneMgr;
    sceneMgr.fitAllScene(true);

    const frameMs: number[] = [];
    for (let f = 0; f < 60; f++) {
      const t0 = performance.now();
      sceneMgr.cameraCtrl.orbitImmediate(0.035, 0.012);
      sceneMgr.renderImmediate(performance.now());
      frameMs.push(performance.now() - t0);
    }
    frameMs.sort((a, b) => a - b);

    const pickMs: number[] = [];
    for (let k = 0; k < 100; k++) {
      const cx = 420 + (k % 20) * 18;
      const cy = 220 + Math.floor(k / 20) * 36;
      const t0 = performance.now();
      sceneMgr.arbitrator.pickBest(sceneMgr.buildPickContext(cx, cy));
      pickMs.push(performance.now() - t0);
    }
    const avgPickMs = pickMs.reduce((s, v) => s + v, 0) / pickMs.length;

    return {
      orbitP50Ms: frameMs[Math.floor(frameMs.length * 0.5)]!,
      orbitP95Ms: frameMs[Math.floor(frameMs.length * 0.95)]!,
      avgPickMs,
    };
  });
  expect(viewportPerf.orbitP50Ms).toBeLessThanOrEqual(16.7);
  expect(viewportPerf.orbitP95Ms).toBeLessThanOrEqual(22.0);
  expect(viewportPerf.avgPickMs).toBeLessThan(1.0);

  // 5. Zero-GPU-Leak Stress Loop: 50 Consecutive Parametric Extrude Edits!
  const leakCheck = await page.evaluate(async () => {
    const tc = window.__TUBECAD__!;
    const renderer = tc.shell.sceneMgr.renderer;
    const featNode = tc.store.snapshot.value!.parametricDag.nodes.find((n) => n.type === 'solid.extrude')!;
    const geoBefore = renderer.info.memory.geometries;

    for (let i = 0; i < 50; i++) {
      const depth = 15 + i * 0.5;
      const beforeParams = tc.store.snapshot.value!.parametricDag.nodes.find((n) => n.id === featNode.id)!.params!;
      const afterParams = { ...beforeParams, depthMm: { kind: 'LengthMm' as const, val: depth } };
      await tc.store.commitTransaction({
        actor: 'UserCard',
        intentSummary: `Stress Edit #${i + 1}`,
        ops: [{ op: 'UpdateFeatureParamsOp', featureId: featNode.id, beforeParams, afterParams }],
      });
      tc.shell.sceneMgr.renderImmediate();
    }

    const geoAfter = renderer.info.memory.geometries;
    return { geoBefore, geoAfter, delta: geoAfter - geoBefore };
  });

  // Zero-leak proof: after 50 full B-Rep + BEDG + Highlight rebuilds, active GPU geometries stay strictly bounded!
  expect(Math.abs(leakCheck.delta)).toBeLessThanOrEqual(2);
});
