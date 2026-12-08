// apps/web-lite/src/state/DomainUiState.ts
// Reactive UI state for Sheet Metal (Bend Table, DFM, Fold Sim) & Surface / Sub-D (Shade Mode, Cage Selection, Keep-Out) (<= 450 lines).

import type {
  SheetBendTableResult,
  SheetDfmResult,
  SheetFoldPunchType,
  SheetFoldSimResult,
} from '../protocol/DomainExtensionTypes';
import { batchUpdates, Signal } from './Signals';

export type SurfaceShadeMode = 'Smooth' | 'BoxMode' | 'Heatmap' | 'Zebra' | 'Topo' | 'Draft';

export interface SheetMetalFoldSimState {
  readonly open: boolean;
  readonly partId: number | null;
  readonly progress01: number;
  readonly playing: boolean;
  readonly punchType: SheetFoldPunchType;
  readonly lastResult: SheetFoldSimResult | null;
  readonly error: string | null;
}

export interface SubDCageSelectionState {
  readonly mode: 'Vertex' | 'Edge' | 'Face';
  readonly vertices: readonly number[];
  readonly edges: readonly (readonly [number, number])[];
  readonly faces: readonly number[];
}

export const INITIAL_FOLD_SIM_STATE: SheetMetalFoldSimState = {
  open: false,
  partId: null,
  progress01: 1.0,
  playing: false,
  punchType: 'Gooseneck',
  lastResult: null,
  error: null,
};

export const INITIAL_SUBD_CAGE_SELECTION: SubDCageSelectionState = {
  mode: 'Vertex',
  vertices: [],
  edges: [],
  faces: [],
};

export class DomainUiState {
  readonly sheetFoldSim = new Signal<SheetMetalFoldSimState>({ ...INITIAL_FOLD_SIM_STATE });
  readonly bendTableDrawerOpen = new Signal<boolean>(false);
  readonly copilotPaletteOpen = new Signal<boolean>(false);
  readonly bendTablePartId = new Signal<number | null>(null);
  readonly bendTableTab = new Signal<'bends' | 'dfm'>('bends');
  readonly lastBendTable = new Signal<SheetBendTableResult | null>(null);
  readonly lastSheetDfm = new Signal<SheetDfmResult | null>(null);

  readonly surfaceShadeMode = new Signal<SurfaceShadeMode>('Smooth');
  readonly surfaceKeepOutVisible = new Signal<boolean>(true);
  readonly activeSubDFeatureId = new Signal<number | null>(null);
  readonly activeSubDLodLevel = new Signal<number>(0);
  readonly subdCageSelection = new Signal<SubDCageSelectionState>({ ...INITIAL_SUBD_CAGE_SELECTION });

  private _foldSimSessionEpoch = 0;

  get foldSimSessionEpoch(): number {
    return this._foldSimSessionEpoch;
  }

  openBendTableDrawer(partId: number | null = null, tab: 'bends' | 'dfm' = 'bends'): void {
    batchUpdates(() => {
      if (partId !== null) this.bendTablePartId.value = partId;
      this.bendTableTab.value = tab;
      this.bendTableDrawerOpen.value = true;
    });
  }

  closeBendTableDrawer(): void {
    this.bendTableDrawerOpen.value = false;
  }

  openFoldSim(partId: number | null = null): void {
    this._foldSimSessionEpoch += 1;
    const prev = this.sheetFoldSim.value;
    this.sheetFoldSim.value = {
      ...prev,
      open: true,
      partId: partId ?? prev.partId,
      playing: false,
      error: null,
    };
  }

  updateFoldSim(patch: Partial<SheetMetalFoldSimState>): void {
    const prev = this.sheetFoldSim.value;
    this.sheetFoldSim.value = {
      ...prev,
      ...patch,
      progress01:
        typeof patch.progress01 === 'number' && Number.isFinite(patch.progress01)
          ? Math.max(0, Math.min(1, patch.progress01))
          : prev.progress01,
    };
  }

  closeFoldSimState(): void {
    this._foldSimSessionEpoch += 1;
    const prev = this.sheetFoldSim.value;
    this.sheetFoldSim.value = {
      ...INITIAL_FOLD_SIM_STATE,
      punchType: prev.punchType,
    };
  }

  toggleSurfaceKeepOutVisible(): void {
    this.surfaceKeepOutVisible.value = !this.surfaceKeepOutVisible.value;
  }

  clearSubDCageSelection(): void {
    this.subdCageSelection.value = {
      mode: this.subdCageSelection.value.mode,
      vertices: [],
      edges: [],
      faces: [],
    };
  }

  resetTransientOverlays(): void {
    batchUpdates(() => {
      this.bendTableDrawerOpen.value = false;
      this.closeFoldSimState();
      this.clearSubDCageSelection();
    });
  }
}
