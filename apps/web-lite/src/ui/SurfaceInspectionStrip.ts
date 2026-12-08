// apps/web-lite/src/ui/SurfaceInspectionStrip.ts
// Bottom-Center Surface Inspection Strip (z:66): Smooth/BoxMode [Tab], Heatmap [H] + LUT Legend,
// Zebra [Z] (H/V), Topo [T] (Quads/EVs/Creases), Draft (+Z/+X/+Y), Keep-Out 2-Way Sync & Multi-Res LOD L0|L1|L2 (<= 450 lines).

import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  computeLodSoftWarning,
  type SubDInteractiveController,
} from '../viewport/SubDInteractiveController';
import type { DraftPullAxis } from '../viewport/SurfaceInspectionShaders';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import { syncSurfaceKeepOutMeshVisibility } from './BrowserDomainSections';

export class SurfaceInspectionStrip {
  readonly root = document.createElement('div');
  readonly heatmapLegendEl = document.createElement('div');

  private readonly smoothBtn = document.createElement('button');
  private readonly heatmapBtn = document.createElement('button');
  private readonly zebraBtn = document.createElement('button');
  private readonly zebraDirBtn = document.createElement('button');
  private readonly topoBtn = document.createElement('button');
  private readonly topoCounters = document.createElement('span');
  private readonly draftBtn = document.createElement('button');
  private readonly draftPullSel = document.createElement('select');
  private readonly keepOutBtn = document.createElement('button');
  private readonly lodBtns: HTMLButtonElement[] = [];
  private readonly lodWarnBadge = document.createElement('span');
  private readonly lutStatsEl = document.createElement('span');

  private stripAllowedVisible = false;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly subdCtrl: SubDInteractiveController
  ) {
    this.root.className = 'tc-surface-inspection-strip';
    this.root.setAttribute('data-testid', 'surface-inspection-strip');

    this.buildStripDom();
    this.buildHeatmapLegendDom();

    const rerender = () => this.render();
    store.domainUi.surfaceShadeMode.subscribe(rerender);
    store.domainUi.surfaceKeepOutVisible.subscribe(rerender);
    subdCtrl.zebraOrientation.subscribe(rerender);
    subdCtrl.draftPullAxis.subscribe(rerender);
    subdCtrl.activeCage.subscribe(rerender);
    subdCtrl.activeTopology.subscribe(rerender);
    subdCtrl.lodInfo.subscribe(rerender);
    this.render();
  }

  setAllowedVisible(allowed: boolean): void {
    this.stripAllowedVisible = allowed;
    this.render();
  }

  private makeBtn(label: string, testId: string, onClick: () => void, extraClass = ''): HTMLButtonElement {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = `tc-surf-btn${extraClass ? ` ${extraClass}` : ''}`;
    b.setAttribute('data-testid', testId);
    b.textContent = label;
    b.onclick = onClick;
    return b;
  }

  private makeSep(): HTMLSpanElement {
    const s = document.createElement('span');
    s.className = 'tc-surf-sep';
    return s;
  }

  private buildStripDom(): void {
    this.smoothBtn.type = 'button';
    this.smoothBtn.className = 'tc-surf-btn';
    this.smoothBtn.setAttribute('data-testid', 'btn-surf-mode-smooth');
    this.smoothBtn.textContent = 'Smooth [Tab]';
    this.smoothBtn.title = 'Toggle Limit Smooth <-> Box Mode (Tab)';
    this.smoothBtn.onclick = () => {
      const cur = this.store.domainUi.surfaceShadeMode.value;
      if (cur === 'Smooth' || cur === 'BoxMode') {
        this.subdCtrl.toggleSmoothBoxMode();
      } else {
        this.subdCtrl.setShadeMode('Smooth');
      }
    };

    this.heatmapBtn.type = 'button';
    this.heatmapBtn.className = 'tc-surf-btn';
    this.heatmapBtn.setAttribute('data-testid', 'btn-surf-mode-heatmap');
    this.heatmapBtn.textContent = 'Heatmap [H]';
    this.heatmapBtn.onclick = () => this.subdCtrl.setShadeMode('Heatmap');

    this.zebraBtn.type = 'button';
    this.zebraBtn.className = 'tc-surf-btn';
    this.zebraBtn.setAttribute('data-testid', 'btn-surf-mode-zebra');
    this.zebraBtn.textContent = 'Zebra [Z]';
    this.zebraBtn.onclick = () => this.subdCtrl.setShadeMode('Zebra');

    this.zebraDirBtn.type = 'button';
    this.zebraDirBtn.className = 'tc-surf-sub-btn';
    this.zebraDirBtn.setAttribute('data-testid', 'btn-surf-zebra-dir');
    this.zebraDirBtn.title = 'Switch Zebra Stripe Direction (H / V)';
    this.zebraDirBtn.onclick = () => this.subdCtrl.toggleZebraOrientation();

    this.topoBtn.type = 'button';
    this.topoBtn.className = 'tc-surf-btn';
    this.topoBtn.setAttribute('data-testid', 'btn-surf-mode-topo');
    this.topoBtn.textContent = 'Topo [T]';
    this.topoBtn.onclick = () => this.subdCtrl.setShadeMode('Topo');

    this.topoCounters.className = 'tc-surf-counters';
    this.topoCounters.setAttribute('data-testid', 'surf-topo-counters');

    this.draftBtn.type = 'button';
    this.draftBtn.className = 'tc-surf-btn';
    this.draftBtn.setAttribute('data-testid', 'btn-surf-mode-draft');
    this.draftBtn.textContent = 'Draft';
    this.draftBtn.onclick = () => this.subdCtrl.setShadeMode('Draft');

    this.draftPullSel.className = 'tc-surf-select';
    this.draftPullSel.setAttribute('data-testid', 'select-surf-draft-pull');
    this.draftPullSel.title = 'Mold Pull Direction (Min Draft 2.0°)';
    for (const axis of ['+Z', '+X', '+Y', '-Z', '-X', '-Y'] as const) {
      const opt = document.createElement('option');
      opt.value = axis;
      opt.textContent = `Pull ${axis}`;
      this.draftPullSel.appendChild(opt);
    }
    this.draftPullSel.onchange = () => {
      this.subdCtrl.setDraftPullAxis(this.draftPullSel.value as DraftPullAxis);
    };

    this.keepOutBtn.type = 'button';
    this.keepOutBtn.className = 'tc-surf-btn';
    this.keepOutBtn.setAttribute('data-testid', 'btn-surf-keepout-toggle');
    this.keepOutBtn.title = 'Toggle Keep-Out Envelopes & Wheel Arches';
    this.keepOutBtn.onclick = () => {
      this.store.domainUi.toggleSurfaceKeepOutVisible();
      syncSurfaceKeepOutMeshVisibility(this.sceneMgr, this.store.domainUi.surfaceKeepOutVisible.value);
    };

    const lodGrp = document.createElement('span');
    lodGrp.className = 'tc-surf-lod-group';
    lodGrp.setAttribute('data-testid', 'surf-lod-group');
    for (const lvl of [0, 1, 2] as const) {
      const b = this.makeBtn(`L${lvl}`, `btn-surf-lod-${lvl}`, () => void this.subdCtrl.setSubDLodLevel(lvl), 'tc-surf-lod-btn');
      b.title = `Switch Sub-D Multi-Res Edit Level to L${lvl}`;
      this.lodBtns.push(b);
      lodGrp.appendChild(b);
    }

    this.lodWarnBadge.className = 'tc-surf-lod-warn';
    this.lodWarnBadge.setAttribute('data-testid', 'surf-lod-warn-badge');

    this.root.append(
      this.smoothBtn,
      this.heatmapBtn,
      this.zebraBtn,
      this.zebraDirBtn,
      this.topoBtn,
      this.topoCounters,
      this.draftBtn,
      this.draftPullSel,
      this.makeSep(),
      this.keepOutBtn,
      this.makeSep(),
      lodGrp,
      this.lodWarnBadge
    );
  }

  private buildHeatmapLegendDom(): void {
    this.heatmapLegendEl.className = 'tc-heatmap-lut-legend';
    this.heatmapLegendEl.setAttribute('data-testid', 'heatmap-lut-legend');

    const scaleRow = document.createElement('div');
    scaleRow.className = 'tc-lut-scale-row';
    const minLbl = document.createElement('span');
    minLbl.textContent = '-2.0';
    const bar = document.createElement('div');
    bar.className = 'tc-lut-bar';
    const maxLbl = document.createElement('span');
    maxLbl.textContent = '+2.0 mm';
    scaleRow.append(minLbl, bar, maxLbl);

    this.lutStatsEl.className = 'tc-lut-stats';
    this.lutStatsEl.setAttribute('data-testid', 'heatmap-lut-stats');
    this.lutStatsEl.textContent = 'No STL Scan Loaded — 0.0 mm baseline';

    this.heatmapLegendEl.append(scaleRow, this.lutStatsEl);
  }

  private render(): void {
    const mode = this.store.domainUi.surfaceShadeMode.value;
    const cage = this.subdCtrl.activeCage.value;
    const topo = this.subdCtrl.activeTopology.value;
    const lodRes = this.subdCtrl.lodInfo.value;
    const targetFid = cage?.featureId ?? this.store.domainUi.activeSubDFeatureId.value;
    const lodFeat =
      (targetFid !== null ? lodRes?.features.find((f) => f.featureId === targetFid) : null) ??
      lodRes?.features[lodRes.features.length - 1] ??
      null;

    this.smoothBtn.textContent = mode === 'BoxMode' ? 'Box [Tab]' : 'Smooth [Tab]';
    this.smoothBtn.classList.toggle('active', mode === 'Smooth' || mode === 'BoxMode');
    this.heatmapBtn.classList.toggle('active', mode === 'Heatmap');
    this.zebraBtn.classList.toggle('active', mode === 'Zebra');
    this.topoBtn.classList.toggle('active', mode === 'Topo');
    this.draftBtn.classList.toggle('active', mode === 'Draft');

    this.zebraDirBtn.style.display = mode === 'Zebra' ? 'inline-flex' : 'none';
    this.zebraDirBtn.textContent = this.subdCtrl.zebraOrientation.value;

    const showTopoCounters = mode === 'Topo' && topo !== null;
    this.topoCounters.style.display = showTopoCounters ? 'inline-flex' : 'none';
    if (showTopoCounters && topo) {
      this.topoCounters.textContent = `${topo.quadCount}Q · ${topo.extraordinaryVertices.length} EV · ${topo.creaseCount} Cr`;
    }

    this.draftPullSel.style.display = mode === 'Draft' ? 'inline-block' : 'none';
    this.draftPullSel.value = this.subdCtrl.draftPullAxis.value;

    const koOn = this.store.domainUi.surfaceKeepOutVisible.value;
    this.keepOutBtn.classList.toggle('active', koOn);
    this.keepOutBtn.textContent = koOn ? 'Keep-Out ●' : 'Keep-Out ○';

    const activeLvl = lodFeat?.activeEditLevel ?? cage?.activeEditLevel ?? 0;
    for (let i = 0; i < this.lodBtns.length; i++) {
      this.lodBtns[i]!.classList.toggle('active', activeLvl === i);
    }

    const warn = computeLodSoftWarning(lodFeat, cage?.quadCount ?? 0);
    this.lodWarnBadge.style.display = warn.level !== 'none' ? 'inline-flex' : 'none';
    this.lodWarnBadge.className = `tc-surf-lod-warn ${warn.level}`;
    this.lodWarnBadge.textContent = warn.text;

    const showHeatmapLegend = this.stripAllowedVisible && mode === 'Heatmap';
    this.heatmapLegendEl.classList.toggle('open', showHeatmapLegend);
    if (showHeatmapLegend) {
      if (cage?.hasTargetScan && cage.deviationStats) {
        const s = cage.deviationStats;
        this.lutStatsEl.textContent = `RMS ${s.rmsMm.toFixed(2)} · P95 ${s.p95Mm.toFixed(2)} · Max ${s.maxMm.toFixed(2)} mm`;
      } else {
        this.lutStatsEl.textContent = 'No STL Scan Loaded — 0.0 mm baseline';
      }
    }
  }
}
