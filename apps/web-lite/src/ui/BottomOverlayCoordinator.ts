// apps/web-lite/src/ui/BottomOverlayCoordinator.ts
// Enforces Hard Mutual Exclusion across Bottom-Center Viewport Overlays:
// CopilotGhostBanner (z:72) > SheetMetalFoldSimBar (z:68) > SurfaceInspectionStrip (z:66), 0 px² overlap (<= 450 lines).

import { Signal } from '../state/Signals';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export type ActiveBottomOverlayKind = 'copilot-ghost' | 'sheet-fold-sim' | 'surface-inspection' | 'none';

export interface BottomOverlayInputs {
  readonly hasCopilotGhost: boolean;
  readonly hasFoldSimOpen: boolean;
  readonly wantsSurfaceStrip: boolean;
}

export function resolveActiveBottomOverlay(inputs: BottomOverlayInputs): ActiveBottomOverlayKind {
  if (inputs.hasCopilotGhost) return 'copilot-ghost';
  if (inputs.hasFoldSimOpen) return 'sheet-fold-sim';
  if (inputs.wantsSurfaceStrip) return 'surface-inspection';
  return 'none';
}

export interface BottomOverlayTargets {
  readonly ghostBannerEl: HTMLElement;
  readonly foldSimEl: HTMLElement;
  readonly surfaceStripEl: HTMLElement;
  readonly onSurfaceStripAllowedChange?: (allowed: boolean) => void;
}

export class BottomOverlayCoordinator {
  readonly activeOverlay = new Signal<ActiveBottomOverlayKind>('none');

  constructor(
    private readonly viewportZone: HTMLElement,
    private readonly store: WorkspaceStore,
    private readonly targets: BottomOverlayTargets
  ) {
    const sync = () => this.sync();
    store.activeCopilotGhost.subscribe(sync);
    store.domainUi.sheetFoldSim.subscribe(sync);
    store.fsm.activeTab.subscribe(sync);
    store.fsm.mode.subscribe(sync);
    this.sync();
  }

  sync(): ActiveBottomOverlayKind {
    const winner = resolveActiveBottomOverlay({
      hasCopilotGhost: this.store.activeCopilotGhost.value !== null,
      hasFoldSimOpen: this.store.domainUi.sheetFoldSim.value.open,
      wantsSurfaceStrip:
        this.store.fsm.activeTab.value === 'SurfaceSubD' ||
        this.store.fsm.mode.value === 'SubDEditMode',
    });

    this.activeOverlay.value = winner;
    this.targets.ghostBannerEl.classList.toggle('open', winner === 'copilot-ghost');
    this.targets.foldSimEl.classList.toggle('open', winner === 'sheet-fold-sim');
    this.targets.surfaceStripEl.classList.toggle('open', winner === 'surface-inspection');
    this.targets.onSurfaceStripAllowedChange?.(winner === 'surface-inspection');
    this.viewportZone.classList.toggle('tc-has-bottom-bar', winner !== 'none');
    return winner;
  }
}
