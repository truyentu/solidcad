// apps/web-lite/src/ui/SurfaceCardHelpers.ts
// Shared Surface / Sub-D Card Helpers (Pick Mask, Feature ID Binding, Live Ghost Loop, Scene Pick) (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  executeSurfaceDomainOp,
  parseSurfaceFeatureId,
  pvInt,
  pvObjRef,
  resolveDefaultSurfaceFeatureId,
  resolveSubDNodeForBody,
  type SurfaceDomainOpId,
} from '../tools/SurfaceSubDTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { setBanner } from './DomainSheetMetalAdvCards';

export const SURFACE_PICK_MASK =
  SelectionCategoryMask.SolidBody |
  SelectionCategoryMask.AnyFace |
  SelectionCategoryMask.PlanarFace |
  SelectionCategoryMask.SolidEdge |
  SelectionCategoryMask.DatumPlane |
  SelectionCategoryMask.SketchProfile |
  SelectionCategoryMask.TubeMember |
  SelectionCategoryMask.StlSurface;

export function defaultSurfaceFeatureStr(store: WorkspaceStore): string {
  const fid = resolveDefaultSurfaceFeatureId(store);
  return fid ? String(fid) : '';
}

// Preserves B* / Feature_* handles as ObjectIdRef so Layer-2 BRepHandleResolverV2Ops resolves exact ownerFeatureId!
export function attachSurfaceFeatureId(params: ParamBagJson, raw: string, key = 'featureId'): void {
  const trimmed = raw.trim();
  if (!trimmed) return;
  if (/^(?:B\d+|Feature_\d+)$/i.test(trimmed)) {
    params[key] = pvObjRef(trimmed);
    return;
  }
  const fid = parseSurfaceFeatureId(trimmed);
  if (fid) params[key] = pvInt(fid);
}

export function makeSurfBanner(text: string, testId = 'surface-card-banner'): HTMLDivElement {
  const el = document.createElement('div');
  el.className = 'tc-card-banner ok';
  el.setAttribute('data-testid', testId);
  el.textContent = text;
  return el;
}

export function makeActionBtn(label: string, testId: string, onClick: () => void, primary = false): HTMLButtonElement {
  const b = document.createElement('button');
  b.type = 'button';
  b.className = primary ? 'tc-btn-primary tc-surf-inline-btn' : 'tc-btn-secondary tc-surf-inline-btn';
  b.setAttribute('data-testid', testId);
  b.textContent = label;
  b.onclick = onClick;
  return b;
}

export function pickSurfaceFeatureFromScene(
  store: WorkspaceStore,
  pick: PickedSceneEntity,
  targetInp: HTMLInputElement
): boolean {
  if (pick.category.startsWith('SubDCage') && typeof pick.objectId === 'number' && pick.objectId > 0) {
    targetInp.value = String(pick.objectId);
    return true;
  }
  const owner = pick.ownerHandle ?? pick.handle.split('.')[0] ?? '';
  const body = store.snapshot.value?.parametricDag.activeBodies.find(
    (b) => b.bodyHandle.toUpperCase() === owner.toUpperCase()
  );
  if (body) {
    const sf = resolveSubDNodeForBody(store.snapshot.value, store.latestTcms.value, body);
    if (sf) {
      targetInp.value = String(sf.id);
      return true;
    }
  }
  return false;
}

export interface SurfaceCardControllerHandle extends DomainCardControllerHandle {
  bumpPreviewGen: () => void;
}

export function wireSurfaceCardLoop(opts: {
  store: WorkspaceStore;
  opId: SurfaceDomainOpId;
  opName: string | (() => string);
  banner: HTMLElement;
  inputs: readonly (HTMLInputElement | HTMLSelectElement | HTMLTextAreaElement)[];
  buildParams: () => { params: ParamBagJson; opOverride?: SurfaceDomainOpId } | null;
  closeCard: () => void;
  enableGhost?: boolean;
  manualPreviewTestId?: string;
  onSyncVisibility?: () => void;
  onAnyInput?: () => void;
  onScenePick?: (pick: PickedSceneEntity) => boolean;
}): SurfaceCardControllerHandle {
  const resolveName = () => (typeof opts.opName === 'function' ? opts.opName() : opts.opName);
  let disposed = false;
  let previewGen = 0;
  let debounceTimer: ReturnType<typeof setTimeout> | null = null;

  const cancelDebounce = () => {
    if (debounceTimer !== null) {
      globalThis.clearTimeout(debounceTimer);
      debounceTimer = null;
    }
  };

  const runPreview = async (force = false) => {
    cancelDebounce();
    if (disposed) return;
    opts.onSyncVisibility?.();
    if (opts.enableGhost === false && !force) return;
    const myGen = ++previewGen;
    const built = opts.buildParams();
    if (!built) {
      setBanner(opts.banner, false, 'Invalid numeric expression — check highlighted fields.');
      return;
    }
    const res = await executeSurfaceDomainOp(opts.store, built.opOverride ?? opts.opId, resolveName(), built.params, true);
    if (disposed || myGen !== previewGen) return;
    setBanner(opts.banner, res.ok, res.ok ? 'Ghost Preview OK — Enter to Commit.' : res.error ?? 'Preview failed.');
  };

  const schedulePreview = (delayMs: number) => {
    cancelDebounce();
    if (disposed) return;
    opts.onSyncVisibility?.();
    if (opts.enableGhost === false) return;
    if (delayMs <= 0) {
      void runPreview(false);
      return;
    }
    debounceTimer = globalThis.setTimeout(() => {
      debounceTimer = null;
      void runPreview(false);
    }, delayMs);
  };

  if (opts.enableGhost === false && opts.manualPreviewTestId && opts.banner.parentElement) {
    const row = document.createElement('div');
    row.className = 'tc-surf-inline-row';
    row.appendChild(makeActionBtn('👁 Ghost Preview', opts.manualPreviewTestId, () => void runPreview(true)));
    opts.banner.parentElement.insertBefore(row, opts.banner);
  }

  for (const el of opts.inputs) {
    if (el instanceof HTMLSelectElement || (el instanceof HTMLInputElement && el.type === 'checkbox')) {
      el.onchange = () => {
        opts.onAnyInput?.();
        schedulePreview(0);
      };
    } else {
      el.oninput = () => {
        opts.onAnyInput?.();
        schedulePreview(220);
      };
    }
  }
  void runPreview(false);

  return {
    bumpPreviewGen: () => {
      cancelDebounce();
      previewGen++;
    },
    onScenePick: (p) => {
      if (opts.onScenePick?.(p)) {
        opts.onAnyInput?.();
        schedulePreview(0);
      }
    },
    commit: async () => {
      cancelDebounce();
      const built = opts.buildParams();
      if (!built) {
        setBanner(opts.banner, false, 'Fix invalid field values before committing.');
        return false;
      }
      previewGen++;
      const res = await executeSurfaceDomainOp(opts.store, built.opOverride ?? opts.opId, resolveName(), built.params, false);
      if (!res.ok) {
        setBanner(opts.banner, false, res.error ?? 'Surface operation failed.');
        return false;
      }
      disposed = true;
      opts.closeCard();
      return true;
    },
    cancel: async () => {
      disposed = true;
      cancelDebounce();
      previewGen++;
      await opts.store.clearGhostPreview(false);
    },
    dispose: () => {
      disposed = true;
      cancelDebounce();
      previewGen++;
    },
  };
}
