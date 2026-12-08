// apps/web-lite/tests/unit/W4T5_ViewportOverlayPositioner.test.ts
// W4-S5 Unit Tests: Pure obstacle-avoiding placement geometry for Adaptive Mini-Bar,
// 26-View Space Popup, Select-Other Popover & [D] Confirm Pill (0 px² overlap & 0 clipping, <= 450 lines).

import { describe, expect, it } from 'vitest';
import {
  computeRectOverlapArea,
  findBestNonOverlappingOrigin,
  totalObstacleOverlap,
  type LocalRect,
} from '../../src/ui/ViewportOverlayPositioner';

describe('W4-T5: ViewportOverlayPositioner Zero-Overlap Placement Math', () => {
  const obstacles1024: readonly LocalRect[] = [
    { left: 10, top: 8, right: 540, bottom: 42 },      // Top HUD
    { left: 564, top: 8, right: 756, bottom: 108 },    // ViewCube
    { left: 12, top: 388, right: 270, bottom: 414 },   // Selection Breadcrumb (lifted)
    { left: 180, top: 430, right: 588, bottom: 464 },  // SurfaceInspectionStrip
    { left: 410, top: 372, right: 758, bottom: 420 },  // Heatmap LUT Legend
  ];

  it('places wide 7-button SolidFace Mini-Bar near ViewCube with strictly 0 px² overlap and 0 clipping at 1024x640', () => {
    const vpW = 768;
    const vpH = 477;
    const boxW = 456;
    const boxH = 66;
    const res = findBestNonOverlappingOrigin({
      vpWidth: vpW,
      vpHeight: vpH,
      boxW,
      boxH,
      prefX: 700,
      prefY: 58,
      obstacles: obstacles1024,
      pad: 12,
      gap: 8,
    });
    expect(res.overlapArea).toBe(0);
    const placed: LocalRect = { left: res.x, top: res.y, right: res.x + boxW, bottom: res.y + boxH };
    expect(placed.left).toBeGreaterThanOrEqual(12);
    expect(placed.top).toBeGreaterThanOrEqual(12);
    expect(placed.right).toBeLessThanOrEqual(vpW - 12);
    expect(placed.bottom).toBeLessThanOrEqual(vpH - 12);
    expect(totalObstacleOverlap(placed, obstacles1024)).toBe(0);
  });

  it('places 26-View Space Popup beside FloatingCommandCard or SubDTriadNumericPill with 0 px² overlap', () => {
    const vpW = 1110;
    const vpH = 610;
    const commandCard: LocalRect = { left: 790, top: 122, right: 1098, bottom: 520 };
    const obs: readonly LocalRect[] = [
      { left: 10, top: 8, right: 640, bottom: 44 },
      { left: 900, top: 8, right: 1098, bottom: 112 },
      commandCard,
      { left: 300, top: 562, right: 810, bottom: 596 },
    ];
    const res = findBestNonOverlappingOrigin({
      vpWidth: vpW,
      vpHeight: vpH,
      boxW: 290,
      boxH: 210,
      prefX: vpW - 302,
      prefY: 122,
      obstacles: obs,
      pad: 10,
      gap: 8,
    });
    expect(res.overlapArea).toBe(0);
    const placed: LocalRect = { left: res.x, top: res.y, right: res.x + 290, bottom: res.y + 210 };
    expect(computeRectOverlapArea(placed, commandCard)).toBe(0);
    expect(placed.right).toBeLessThanOrEqual(commandCard.left);
  });

  it('clamps Select-Other Popover & [D] Confirm Pill away from bottom-right corner, Heatmap LUT & InspectionStrip', () => {
    const vpW = 768;
    const vpH = 477;
    const card: LocalRect = { left: 448, top: 122, right: 756, bottom: 356 };
    const obs = [...obstacles1024, card];

    const selectOther = findBestNonOverlappingOrigin({
      vpWidth: vpW,
      vpHeight: vpH,
      boxW: 240,
      boxH: 180,
      prefX: 755,
      prefY: 465,
      obstacles: obs,
      pad: 10,
      gap: 8,
    });
    expect(selectOther.overlapArea).toBe(0);
    expect(selectOther.x + 240).toBeLessThanOrEqual(vpW - 10);
    expect(selectOther.y + 180).toBeLessThanOrEqual(vpH - 10);

    const confirmPill = findBestNonOverlappingOrigin({
      vpWidth: vpW,
      vpHeight: vpH,
      boxW: 132,
      boxH: 34,
      prefX: 740,
      prefY: 440,
      obstacles: obs,
      pad: 10,
      gap: 8,
    });
    expect(confirmPill.overlapArea).toBe(0);
    const pillRect: LocalRect = {
      left: confirmPill.x,
      top: confirmPill.y,
      right: confirmPill.x + 132,
      bottom: confirmPill.y + 34,
    };
    expect(totalObstacleOverlap(pillRect, obs)).toBe(0);
  });

  it('keeps preferred coordinates untouched when no obstacle collides', () => {
    const res = findBestNonOverlappingOrigin({
      vpWidth: 1110,
      vpHeight: 610,
      boxW: 220,
      boxH: 36,
      prefX: 350,
      prefY: 240,
      obstacles: obstacles1024,
      pad: 12,
      gap: 8,
    });
    expect(res).toEqual({ x: 350, y: 240, overlapArea: 0 });
  });
});
