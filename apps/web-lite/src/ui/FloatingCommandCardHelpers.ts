// apps/web-lite/src/ui/FloatingCommandCardHelpers.ts
// Draggable Card Header, PickSlotField Chips with Clear/Remove (×) & Sketch Plane Gizmo Axis Resolver (<= 450 lines).

import type { FeatureDefSchema, FeatureParamSchema, Vec3Tuple } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  clearOrRemoveSchemaPickItem,
  formatSchemaPickValue,
  isSchemaPickSatisfied,
} from '../tools/SolidFeatureTools';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import type { ViewportGizmos } from '../viewport/ViewportGizmos';

export function attachDraggableCardHeader(
  cardRoot: HTMLElement,
  headerEl: HTMLElement
): { resetToDefaultCorner: () => void; clampToViewport: () => void } {
  headerEl.setAttribute('data-testid', 'card-drag-header');
  headerEl.style.cursor = 'grab';

  let dragging = false;
  let hasCustomPosition = false;
  let startClientX = 0;
  let startClientY = 0;
  let startLeft = 0;
  let startTop = 0;

  const clampLeftTop = (rawLeft: number, rawTop: number) => {
    const parent = (cardRoot.offsetParent as HTMLElement | null) ?? cardRoot.parentElement;
    const vpW = parent?.clientWidth || window.innerWidth || 1280;
    const vpH = parent?.clientHeight || window.innerHeight || 720;
    const cardW = cardRoot.offsetWidth || 308;
    const cardH = Math.min(cardRoot.offsetHeight || 220, Math.max(80, vpH - 16));
    const maxLeft = Math.max(8, vpW - cardW - 8);
    const maxTop = Math.max(8, vpH - cardH - 8);
    return {
      left: Math.max(8, Math.min(rawLeft, maxLeft)),
      top: Math.max(8, Math.min(rawTop, maxTop)),
    };
  };

  headerEl.addEventListener('pointerdown', (ev: PointerEvent) => {
    if (ev.button !== 0) return;
    if ((ev.target as HTMLElement | null)?.closest('button')) return;
    const parent = (cardRoot.offsetParent as HTMLElement | null) ?? cardRoot.parentElement;
    if (!parent) return;

    const pRect = parent.getBoundingClientRect();
    const cRect = cardRoot.getBoundingClientRect();
    startClientX = ev.clientX;
    startClientY = ev.clientY;
    startLeft = cRect.left - pRect.left;
    startTop = cRect.top - pRect.top;
    dragging = true;
    hasCustomPosition = true;

    cardRoot.style.right = 'auto';
    const clamped = clampLeftTop(startLeft, startTop);
    cardRoot.style.left = `${clamped.left}px`;
    cardRoot.style.top = `${clamped.top}px`;
    headerEl.style.cursor = 'grabbing';
    headerEl.setPointerCapture(ev.pointerId);
    ev.preventDefault();
  });

  headerEl.addEventListener('pointermove', (ev: PointerEvent) => {
    if (!dragging) return;
    const next = clampLeftTop(
      startLeft + (ev.clientX - startClientX),
      startTop + (ev.clientY - startClientY)
    );
    cardRoot.style.left = `${next.left}px`;
    cardRoot.style.top = `${next.top}px`;
  });

  const stopDrag = () => {
    if (!dragging) return;
    dragging = false;
    headerEl.style.cursor = 'grab';
  };
  headerEl.addEventListener('pointerup', stopDrag);
  headerEl.addEventListener('pointercancel', stopDrag);

  return {
    resetToDefaultCorner: () => {
      hasCustomPosition = false;
      cardRoot.style.left = '';
      cardRoot.style.top = '';
      cardRoot.style.right = '';
    },
    clampToViewport: () => {
      if (!hasCustomPosition) return;
      const curLeft = parseFloat(cardRoot.style.left || '8');
      const curTop = parseFloat(cardRoot.style.top || '96');
      const next = clampLeftTop(curLeft, curTop);
      cardRoot.style.left = `${next.left}px`;
      cardRoot.style.top = `${next.top}px`;
    },
  };
}

function formatSingleChipLabel(ps: FeatureParamSchema, item: unknown): string {
  if (Array.isArray(item)) {
    return `[${item.map((n) => Number(n).toFixed(0)).join(',')}]`;
  }
  if (ps.key === 'selectedProfileIndices') {
    const idx = Number(item);
    return `Profile #${idx + 1} (${idx})`;
  }
  if (ps.key === 'sectionSketchIds') {
    return `Sketch #${String(item)}`;
  }
  return String(item);
}

export function buildPickSlotFieldElement(opts: {
  ps: FeatureParamSchema;
  values: Record<string, unknown>;
  isActive: boolean;
  readOnly: boolean;
  onActivateSlot: () => void;
  onMutated: () => void;
}): HTMLElement {
  const { ps, values, isActive, readOnly, onActivateSlot, onMutated } = opts;
  const val = values[ps.key];

  const slot = document.createElement('div');
  slot.className = `tc-pick-slot ${isActive ? 'active' : ''}`;
  slot.setAttribute('data-testid', `card-pick-${ps.key}`);
  if (!readOnly) {
    slot.onclick = () => onActivateSlot();
  }

  const topLine = document.createElement('div');
  topLine.className = 'tc-pick-slot-header';

  const summarySpan = document.createElement('span');
  summarySpan.textContent = formatSchemaPickValue(val);
  topLine.appendChild(summarySpan);

  const isList = Array.isArray(val);
  const hasAnyValue = isList ? val.length > 0 : isSchemaPickSatisfied(ps, val, 1);

  if (hasAnyValue && !readOnly) {
    const clearBtn = document.createElement('button');
    clearBtn.type = 'button';
    clearBtn.className = 'tc-pick-clear-btn';
    clearBtn.setAttribute('data-testid', `card-pick-clear-${ps.key}`);
    clearBtn.title = 'Clear selection';
    clearBtn.textContent = '×';
    clearBtn.onclick = (ev) => {
      ev.stopPropagation();
      clearOrRemoveSchemaPickItem(ps, values);
      onMutated();
    };
    topLine.appendChild(clearBtn);
  }
  slot.appendChild(topLine);

  if (isList && val.length > 0) {
    const chipWrap = document.createElement('div');
    chipWrap.className = 'tc-pick-chip-list';
    val.forEach((item, idx) => {
      const chip = document.createElement('span');
      chip.className = 'tc-pick-chip';
      chip.textContent = formatSingleChipLabel(ps, item);
      if (!readOnly) {
        const rmBtn = document.createElement('button');
        rmBtn.type = 'button';
        rmBtn.className = 'tc-pick-clear-btn';
        rmBtn.setAttribute('data-testid', `card-pick-remove-${ps.key}-${idx}`);
        rmBtn.title = 'Remove item';
        rmBtn.textContent = '×';
        rmBtn.onclick = (ev) => {
          ev.stopPropagation();
          clearOrRemoveSchemaPickItem(ps, values, idx);
          onMutated();
        };
        chip.appendChild(rmBtn);
      }
      chipWrap.appendChild(chip);
    });
    slot.appendChild(chipWrap);
  }

  return slot;
}

export function resolveExtrudeSketchGizmoFrame(
  values: Record<string, unknown>,
  store: WorkspaceStore,
  sceneMgr: ThreeSceneManager
): { origin: Vec3Tuple; dir: Vec3Tuple } | null {
  const sketchId = Math.trunc(Number(values.sketchId ?? -1));
  if (!Number.isFinite(sketchId) || sketchId <= 0) return null;
  const flip = Boolean(values.flipDirection);

  let origin: Vec3Tuple | null = null;
  let normal: Vec3Tuple | null = null;

  const skHeader = sceneMgr.meshBuilder.currentSk2d?.sketches.find((s) => s.sketchId === sketchId);
  if (skHeader) {
    origin = skHeader.origin;
    normal = skHeader.normal;
  } else if (store.activeSketch.value?.sketchId === sketchId) {
    origin = store.activeSketch.value.plane.origin;
    normal = store.activeSketch.value.plane.normal;
  }
  if (!origin || !normal) return null;

  if (String(values.directionMode ?? '') === 'Custom' && Array.isArray(values.customDirection) && values.customDirection.length >= 3) {
    const cx = Number(values.customDirection[0]) || 0;
    const cy = Number(values.customDirection[1]) || 0;
    const cz = Number(values.customDirection[2]) || 0;
    const mag = Math.hypot(cx, cy, cz);
    if (mag > 1e-6) {
      normal = [cx / mag, cy / mag, cz / mag];
    }
  }

  const dir: Vec3Tuple = flip ? [-normal[0], -normal[1], -normal[2]] : [normal[0], normal[1], normal[2]];
  return { origin, dir };
}

export function syncSolidFeatureGizmos(opts: {
  def: FeatureDefSchema;
  values: Record<string, unknown>;
  expressions: Record<string, string>;
  bodyEl: HTMLElement;
  store: WorkspaceStore;
  sceneMgr: ThreeSceneManager;
  gizmos: ViewportGizmos;
  defaultSocketLengthMm: number;
  getDragBaseDepthMm: () => number | null;
  setDragBaseDepthMm: (d: number) => void;
  onDepthDragged: () => void;
}): void {
  const { def, values, expressions, bodyEl, store, sceneMgr, gizmos } = opts;
  if (def.typeId === 'solid.hole_wizard') {
    const pts = Array.isArray(values.entryPointsWorld) ? (values.entryPointsWorld as unknown as Vec3Tuple[]) : [];
    const rawAxis = values.holeAxis;
    const axis: Vec3Tuple =
      Array.isArray(rawAxis) && rawAxis.length >= 3
        ? [Number(rawAxis[0]), Number(rawAxis[1]), Number(rawAxis[2])]
        : [0, 0, -1];
    const spec = store.catalogs.value?.metricBolts.find((f) => f.name === String(values.boltSize ?? 'M10'));
    const sockLen = Math.max(0, Number(values.socketLengthMm ?? opts.defaultSocketLengthMm) || 0);
    gizmos.setSocketClearancePreview(pts, axis, spec?.din3124SocketOdMm ?? 22.5, sockLen);
    return;
  }
  if (def.typeId === 'solid.extrude' || def.typeId === 'solid.cut_extrude') {
    const dirMode = String(values.directionMode ?? 'Normal');
    const hideDepthArrow =
      def.typeId === 'solid.extrude' ? dirMode === 'UpToStl' || dirMode === 'UpToBody' : Boolean(values.throughAll);
    const frame = !hideDepthArrow ? resolveExtrudeSketchGizmoFrame(values, store, sceneMgr) : null;
    if (frame) {
      const curDepth = Number(values.depthMm ?? 20);
      if (!gizmos.isDragging) opts.setDragBaseDepthMm(curDepth);
      gizmos.setAxisDragArrow(frame.origin, frame.dir, curDepth, (deltaMm) => {
        const base = opts.getDragBaseDepthMm() ?? curDepth;
        const nextD = Math.max(0.5, Math.round((base + deltaMm) * 2) / 2);
        values.depthMm = nextD;
        delete expressions.depthMm;
        const inp = bodyEl.querySelector('[data-testid="card-input-depthMm"]') as HTMLInputElement | null;
        if (inp) inp.value = String(nextD);
        opts.onDepthDragged();
      });
      return;
    }
  }
  gizmos.clearAll();
}
