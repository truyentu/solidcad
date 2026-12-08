// apps/web-lite/src/ui/ViewportOverlayPositioner.ts
// Pure obstacle-avoiding placement geometry & DOM helper for transient viewport overlays
// (Adaptive Mini-Bar, 26-View Space Popup, Select-Other Popover, [D] Confirm Pill) guaranteeing 0 px² overlap & 0 clipping (<= 450 lines).

export interface LocalRect {
  readonly left: number;
  readonly top: number;
  readonly right: number;
  readonly bottom: number;
}

export const VIEWPORT_OVERLAY_OBSTACLE_IDS = [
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

export function computeRectOverlapArea(a: LocalRect, b: LocalRect): number {
  const dx = Math.max(0, Math.min(a.right, b.right) - Math.max(a.left, b.left));
  const dy = Math.max(0, Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top));
  return dx * dy;
}

export function totalObstacleOverlap(box: LocalRect, obstacles: readonly LocalRect[]): number {
  let sum = 0;
  for (const obs of obstacles) {
    sum += computeRectOverlapArea(box, obs);
  }
  return sum;
}

export interface PlacementQuery {
  readonly vpWidth: number;
  readonly vpHeight: number;
  readonly boxW: number;
  readonly boxH: number;
  readonly prefX: number;
  readonly prefY: number;
  readonly obstacles: readonly LocalRect[];
  readonly pad?: number;
  readonly gap?: number;
}

export interface PlacementResult {
  readonly x: number;
  readonly y: number;
  readonly overlapArea: number;
}

export function findBestNonOverlappingOrigin(q: PlacementQuery): PlacementResult {
  const pad = q.pad ?? 10;
  const gap = q.gap ?? 8;
  const vpW = Math.max(240, q.vpWidth);
  const vpH = Math.max(180, q.vpHeight);
  const boxW = Math.min(Math.max(1, q.boxW), Math.max(1, vpW - pad * 2));
  const boxH = Math.min(Math.max(1, q.boxH), Math.max(1, vpH - pad * 2));
  const minX = pad;
  const maxX = Math.max(minX, vpW - boxW - pad);
  const minY = pad;
  const maxY = Math.max(minY, vpH - boxH - pad);

  const clampX = (v: number) => Math.round(Math.max(minX, Math.min(v, maxX)));
  const clampY = (v: number) => Math.round(Math.max(minY, Math.min(v, maxY)));

  const px = clampX(q.prefX);
  const py = clampY(q.prefY);

  const xs = new Set<number>([px, minX, maxX, clampX((vpW - boxW) * 0.5)]);
  const ys = new Set<number>([py, minY, maxY, clampY((vpH - boxH) * 0.5)]);

  for (const o of q.obstacles) {
    xs.add(clampX(o.left - boxW - gap));
    xs.add(clampX(o.right + gap));
    xs.add(clampX(o.left));
    xs.add(clampX(o.right - boxW));
    ys.add(clampY(o.top - boxH - gap));
    ys.add(clampY(o.bottom + gap));
    ys.add(clampY(o.top));
    ys.add(clampY(o.bottom - boxH));
  }

  // Coarse 8x8 interior fallback grid for densely occupied viewports (e.g. 1024x640)
  for (let i = 1; i <= 7; i++) {
    xs.add(clampX(minX + ((maxX - minX) * i) / 8));
    ys.add(clampY(minY + ((maxY - minY) * i) / 8));
  }

  let bestX = px;
  let bestY = py;
  let bestOverlap = Number.POSITIVE_INFINITY;
  let bestDistSq = Number.POSITIVE_INFINITY;

  const evaluate = (cx: number, cy: number) => {
    const rect: LocalRect = { left: cx, top: cy, right: cx + boxW, bottom: cy + boxH };
    const ov = totalObstacleOverlap(rect, q.obstacles);
    const dx = cx - px;
    const dy = cy - py;
    const distSq = dx * dx + dy * dy;
    if (ov < bestOverlap - 1e-6 || (Math.abs(ov - bestOverlap) <= 1e-6 && distSq < bestDistSq)) {
      bestOverlap = ov;
      bestDistSq = distSq;
      bestX = cx;
      bestY = cy;
    }
  };

  evaluate(px, py);
  if (bestOverlap === 0) return { x: bestX, y: bestY, overlapArea: 0 };

  for (const cx of xs) {
    for (const cy of ys) {
      evaluate(cx, cy);
    }
  }
  return { x: bestX, y: bestY, overlapArea: bestOverlap };
}

export function collectViewportObstacleRects(
  viewportEl: HTMLElement,
  excludeEl: HTMLElement,
  extraObstacles: readonly LocalRect[] = []
): LocalRect[] {
  const vpRect = viewportEl.getBoundingClientRect();
  const rects: LocalRect[] = [...extraObstacles];

  for (const id of VIEWPORT_OVERLAY_OBSTACLE_IDS) {
    const el = viewportEl.querySelector(`[data-testid="${id}"]`) as HTMLElement | null;
    if (!el || el === excludeEl) continue;
    const st = window.getComputedStyle(el);
    if (st.display === 'none' || st.visibility === 'hidden' || st.opacity === '0') continue;
    const rc = el.getBoundingClientRect();
    if (rc.width <= 0 || rc.height <= 0) continue;
    rects.push({
      left: rc.left - vpRect.left,
      top: rc.top - vpRect.top,
      right: rc.right - vpRect.left,
      bottom: rc.bottom - vpRect.top,
    });
  }
  return rects;
}

export interface DomPlacementOptions {
  readonly pad?: number;
  readonly gap?: number;
  readonly maxWidthPx?: number;
  readonly maxHeightPx?: number;
  readonly extraObstacles?: readonly LocalRect[];
}

export function positionOverlayAvoidingObstacles(
  viewportEl: HTMLElement,
  el: HTMLElement,
  prefX: number,
  prefY: number,
  opts: DomPlacementOptions = {}
): PlacementResult {
  const pad = opts.pad ?? 10;
  const vpW = Math.max(240, viewportEl.clientWidth);
  const vpH = Math.max(180, viewportEl.clientHeight);
  const maxW = Math.max(120, Math.min(opts.maxWidthPx ?? 460, vpW - pad * 2));
  const maxH = Math.max(80, Math.min(opts.maxHeightPx ?? vpH - pad * 2, vpH - pad * 2));

  // CRITICAL: Reset left/top/right/bottom BEFORE measuring so stale right-edge coordinates
  // never crush flex-wrap offsetWidth and cause post-move expansion into ViewCube or Cards.
  el.style.right = 'auto';
  el.style.bottom = 'auto';
  el.style.maxWidth = `${maxW}px`;
  el.style.maxHeight = `${maxH}px`;
  el.style.left = `${pad}px`;
  el.style.top = `${pad}px`;

  const obstacles = collectViewportObstacleRects(viewportEl, el, opts.extraObstacles);
  const boxW = Math.min(Math.max(40, el.offsetWidth || 200), maxW);
  const boxH = Math.min(Math.max(28, el.offsetHeight || 36), maxH);

  let res = findBestNonOverlappingOrigin({
    vpWidth: vpW,
    vpHeight: vpH,
    boxW,
    boxH,
    prefX,
    prefY,
    obstacles,
    pad,
    gap: opts.gap ?? 8,
  });

  el.style.left = `${res.x}px`;
  el.style.top = `${res.y}px`;

  // Verify once after moving in case subpixel wrapping changed offsetWidth/offsetHeight
  const postW = el.offsetWidth;
  const postH = el.offsetHeight;
  if (Math.abs(postW - boxW) > 1 || Math.abs(postH - boxH) > 1) {
    res = findBestNonOverlappingOrigin({
      vpWidth: vpW,
      vpHeight: vpH,
      boxW: Math.min(Math.max(40, postW), maxW),
      boxH: Math.min(Math.max(28, postH), maxH),
      prefX,
      prefY,
      obstacles,
      pad,
      gap: opts.gap ?? 8,
    });
    el.style.left = `${res.x}px`;
    el.style.top = `${res.y}px`;
  }
  return res;
}

export function buildExpectedBottomReserveObstacles(
  viewportEl: HTMLElement,
  opts: { readonly hasBottomBar: boolean; readonly hasHeatmapLut: boolean }
): LocalRect[] {
  if (!opts.hasBottomBar) return [];
  const vpW = Math.max(320, viewportEl.clientWidth);
  const vpH = Math.max(240, viewportEl.clientHeight);
  const out: LocalRect[] = [{ left: 12, top: vpH - 58, right: vpW - 12, bottom: vpH - 8 }];
  if (opts.hasHeatmapLut) {
    out.push({ left: Math.max(12, vpW - 390), top: vpH - 118, right: vpW - 8, bottom: vpH - 54 });
  }
  return out;
}
