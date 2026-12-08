// apps/web-lite/src/ui/CopilotSelfMeasurePanel.ts
// Ctrl+K Inspector Self-Measure Observations Viewer & 6 1-Click Live WASM Diagnostics Buttons (<= 450 lines).

import type {
  SheetBendTableResult,
  SheetDfmResult,
  SurfaceCagePayload,
  SurfaceCurve3DInfoResult,
  SurfaceDeviationMapResult,
  SurfaceDimensionCheckResult,
  SurfaceKeepOutCheckResult,
  SurfaceLodInfoResult,
  SurfacePowerShellCheckResult,
  SurfaceThickenCheckResult,
} from '../protocol/DomainExtensionTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export interface LiveDiagnosticToolSpec {
  readonly label: string;
  readonly tool: string;
  readonly testId: string;
  readonly params: Record<string, unknown>;
}

export const LIVE_SELF_MEASURE_BUTTONS: readonly LiveDiagnosticToolSpec[] = [
  { label: 'LOD Info', tool: 'cad.surface_lod_info', testId: 'btn-measure-surface-lod', params: {} },
  { label: 'Dim Check', tool: 'cad.surface_dimension_check', testId: 'btn-measure-surface-dim', params: {} },
  { label: '3D Curve Info', tool: 'cad.surface_curve3d_info', testId: 'btn-measure-surface-curve3d', params: {} },
  { label: 'Power Shell Check', tool: 'cad.surface_power_shell_check', testId: 'btn-measure-surface-powershell', params: {} },
  { label: 'Sheet DFM', tool: 'cad.sheet_dfm', testId: 'btn-measure-sheet-dfm', params: {} },
  { label: 'Bend Table', tool: 'cad.sheet_bend_table', testId: 'btn-measure-sheet-bend-table', params: { includeCsv: false } },
];

export interface FormattedMeasureSummary {
  readonly tool: string;
  readonly ok: boolean;
  readonly summary: string;
  readonly detail?: string;
}

export function formatSelfMeasureObservation(obs: Record<string, unknown>): FormattedMeasureSummary {
  const tool = String(obs.tool ?? 'unknown');
  if (typeof obs.error === 'string' && obs.error.trim()) {
    return { tool, ok: false, summary: `✕ ${obs.error.trim()}` };
  }
  const raw = obs.result;
  if (!raw || typeof raw !== 'object') {
    return { tool, ok: false, summary: 'No result payload returned.' };
  }

  if (tool === 'cad.surface_lod_info') {
    const r = raw as Partial<SurfaceLodInfoResult>;
    const f = r.features?.[r.features.length - 1];
    const quadStr = f ? ` · L0:${f.baseQuadCount}q / L1:${f.predictedL1Quads}q / L2:${f.predictedL2Quads}q` : '';
    const warn = r.webLiteSoftBudgetExceeded ? ' · ⚠ SoftBudget' : '';
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `feat=${r.featureCount ?? 0} · maxLOD=L${r.maxActiveEditLevel ?? 0} · deltas=${r.totalStoredDeltaCount ?? 0}${warn}`,
      detail: f ? `${f.name}${quadStr}` : undefined,
    };
  }

  if (tool === 'cad.surface_dimension_check') {
    const r = raw as Partial<SurfaceDimensionCheckResult>;
    const dMm = Number(r.maxDistResidualMm ?? 0).toFixed(4);
    const dAng = Number(r.maxAngleResidualDeg ?? 0).toFixed(3);
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `${r.ok ? '✓ Solved' : '⚠ Check'} · ${r.totalConstraintCount ?? 0} cons · ΔDist=${dMm} mm · ΔAng=${dAng}°`,
    };
  }

  if (tool === 'cad.surface_curve3d_info') {
    const r = raw as Partial<SurfaceCurve3DInfoResult>;
    const len = Number(r.totalLengthMm ?? 0).toFixed(1);
    const dev = Number(r.maxDeviationMm ?? 0).toFixed(4);
    const last = r.curves?.[r.curves.length - 1];
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `${r.curveCount ?? 0} curve(s) · L=${len} mm · maxDev=${dev} mm`,
      detail: last ? `CURVE3D_${last.featureId} (${last.name}) · ${last.isClosed ? 'Closed' : 'Open'}` : undefined,
    };
  }

  if (tool === 'cad.surface_power_shell_check') {
    const r = raw as Partial<SurfacePowerShellCheckResult>;
    const drift = Number(r.maxOuterSkinDriftMm ?? 0).toFixed(4);
    const slope = Number(r.maxTransitionSlopeMeasuredMm ?? 0).toFixed(3);
    const f = r.features?.[r.features.length - 1];
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `${r.ok ? '✓ OK' : '⚠ Check'} · feat=${r.featureCount ?? 0} · pierced=${r.piercedFaceCount ?? 0} · relief=${r.relievedVertexCount ?? 0} · outerDrift=${drift} mm`,
      detail: f ? `T=${Number(f.minMeasuredThicknessMm ?? 0).toFixed(2)}..${Number(f.maxMeasuredThicknessMm ?? 0).toFixed(2)} mm · maxSlope=${slope}` : undefined,
    };
  }

  if (tool === 'cad.sheet_dfm') {
    const r = raw as Partial<SheetDfmResult>;
    const clear = Boolean(r.allClear ?? r.dfmAllClear);
    const codes = (r.violationCodes ?? []).join(', ');
    return {
      tool,
      ok: Boolean(r.ok) && clear,
      summary: `${clear ? '✓ All Clear' : `⚠ ${codes || 'DFM Issues'}`} · parts=${r.partCount ?? 0} · bends=${r.totalBendCount ?? 0} · vol=${Number(r.totalVolumeMm3 ?? 0).toFixed(0)} mm³`,
    };
  }

  if (tool === 'cad.sheet_bend_table') {
    const r = raw as Partial<SheetBendTableResult>;
    const p = r.parts?.[r.parts.length - 1];
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `parts=${r.partCount ?? 0} · totalBends=${r.totalBendCount ?? 0}`,
      detail: p
        ? `${p.handle ?? 'SM?'} (${p.ruleId ?? ''}) · Blank ${Number(p.blankLengthMm ?? 0).toFixed(1)}×${Number(p.blankWidthMm ?? 0).toFixed(1)} mm · ${p.bendCount ?? 0}B`
        : undefined,
    };
  }

  if (tool === 'cad.surface_get_cage') {
    const r = raw as Partial<SurfaceCagePayload>;
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `SURF${r.featureId ?? '?'} · L${r.activeEditLevel ?? 0} · ${r.quadCount ?? 0}q / ${r.vertexCount ?? 0}v · pins=${r.pinnedVertices?.length ?? 0}`,
    };
  }

  if (tool === 'cad.surface_keepout_check') {
    const r = raw as Partial<SurfaceKeepOutCheckResult>;
    return {
      tool,
      ok: Boolean(r.ok) && Boolean(r.allClear),
      summary: `${r.allClear ? '✓ Clear' : `⚠ ${r.violatingVertexCount ?? 0} viol`} · minClr=${Number(r.minEffectiveClearanceMm ?? 0).toFixed(2)} mm`,
    };
  }

  if (tool === 'cad.surface_deviation_map') {
    const r = raw as Partial<SurfaceDeviationMapResult>;
    return {
      tool,
      ok: Boolean(r.ok),
      summary: `RMS=${Number(r.rmsMm ?? 0).toFixed(3)} · P95=${Number(r.p95Mm ?? 0).toFixed(3)} · Max=${Number(r.maxMm ?? 0).toFixed(3)} mm`,
    };
  }

  if (tool === 'cad.surface_thicken_check') {
    const r = raw as Partial<SurfaceThickenCheckResult>;
    return {
      tool,
      ok: Boolean(r.ok) && !r.warnClamped,
      summary: `${r.warnClamped ? '⚠ Clamped' : '✓ OK'} · T=${Number(r.minMeasuredThicknessMm ?? 0).toFixed(2)}/${Number(r.meanMeasuredThicknessMm ?? 0).toFixed(2)}/${Number(r.maxMeasuredThicknessMm ?? 0).toFixed(2)} mm`,
    };
  }

  const okVal = 'ok' in (raw as Record<string, unknown>) ? Boolean((raw as { ok?: unknown }).ok) : true;
  return { tool, ok: okVal, summary: JSON.stringify(raw).slice(0, 200) };
}

function toolToTestIdSlug(tool: string): string {
  return tool.replace(/[^a-zA-Z0-9]+/g, '-').toLowerCase();
}

export class CopilotSelfMeasurePanel {
  readonly root = document.createElement('div');
  private readonly countBadge = document.createElement('span');
  private readonly listEl = document.createElement('div');
  private readonly buttons = new Map<string, HTMLButtonElement>();

  private aiObservations: readonly Record<string, unknown>[] = [];
  private liveObservations = new Map<string, Record<string, unknown>>();
  private runSeqByTool = new Map<string, number>();
  private clearEpoch = 0;

  constructor(private readonly store: WorkspaceStore) {
    this.root.className = 'tc-cp-measure-panel';
    this.root.setAttribute('data-testid', 'copilot-self-measure-panel');
    this.buildDom();
    this.renderList();
  }

  setAiObservations(obs?: readonly Record<string, unknown>[]): void {
    this.aiObservations = obs && obs.length > 0 ? obs : [];
    this.renderList();
  }

  get totalObservationCount(): number {
    return this.aiObservations.length + this.liveObservations.size;
  }

  private buildDom(): void {
    const hdr = document.createElement('div');
    hdr.className = 'tc-cp-measure-hdr';

    const title = document.createElement('span');
    title.className = 'tc-cp-measure-title';
    title.textContent = '📡 Live Diagnostics & AI Self-Measure';

    this.countBadge.className = 'tc-cp-measure-count';
    this.countBadge.setAttribute('data-testid', 'copilot-measure-count');

    const clearBtn = document.createElement('button');
    clearBtn.type = 'button';
    clearBtn.className = 'tc-ghost-btn tc-cp-measure-clear';
    clearBtn.textContent = 'Clear';
    clearBtn.setAttribute('data-testid', 'btn-measure-clear');
    clearBtn.onclick = () => {
      this.clearEpoch += 1;
      this.liveObservations.clear();
      this.renderList();
    };

    const hdrLeft = document.createElement('span');
    hdrLeft.className = 'tc-cp-row-inline';
    hdrLeft.append(title, this.countBadge);
    hdr.append(hdrLeft, clearBtn);

    const bar = document.createElement('div');
    bar.className = 'tc-cp-measure-bar';
    bar.setAttribute('data-testid', 'copilot-self-measure-buttons');

    for (const spec of LIVE_SELF_MEASURE_BUTTONS) {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'tc-cp-measure-btn';
      btn.textContent = spec.label;
      btn.title = `Run ${spec.tool} directly on WASM kernel`;
      btn.setAttribute('data-testid', spec.testId);
      btn.onclick = () => void this.runLiveDiagnostic(spec);
      this.buttons.set(spec.tool, btn);
      bar.appendChild(btn);
    }

    this.listEl.className = 'tc-cp-measure-list';
    this.listEl.setAttribute('data-testid', 'copilot-self-measure-list');

    this.root.append(hdr, bar, this.listEl);
  }

  async runLiveDiagnostic(spec: LiveDiagnosticToolSpec): Promise<void> {
    const seq = (this.runSeqByTool.get(spec.tool) ?? 0) + 1;
    const myClearEpoch = this.clearEpoch;
    this.runSeqByTool.set(spec.tool, seq);
    const btn = this.buttons.get(spec.tool);
    if (btn) btn.disabled = true;
    try {
      const resp = await this.store.router.call<Record<string, unknown>>(spec.tool, spec.params);
      if (this.runSeqByTool.get(spec.tool) !== seq || this.clearEpoch !== myClearEpoch) return;
      if (resp.error) {
        this.liveObservations.set(spec.tool, { tool: spec.tool, error: resp.error.message });
      } else {
        this.liveObservations.set(spec.tool, { tool: spec.tool, result: resp.result });
      }
      this.renderList();
    } catch (err) {
      if (this.runSeqByTool.get(spec.tool) !== seq || this.clearEpoch !== myClearEpoch) return;
      this.liveObservations.set(spec.tool, {
        tool: spec.tool,
        error: err instanceof Error ? err.message : String(err),
      });
      this.renderList();
    } finally {
      if (btn && this.runSeqByTool.get(spec.tool) === seq) btn.disabled = false;
    }
  }

  private appendEntryCard(sourceTag: 'AI' | 'Live', obs: Record<string, unknown>): void {
    const fmt = formatSelfMeasureObservation(obs);
    const item = document.createElement('div');
    item.className = `tc-cp-measure-item ${fmt.ok ? 'ok' : 'warn'}`;
    item.setAttribute('data-testid', `measure-obs-${sourceTag.toLowerCase()}-${toolToTestIdSlug(fmt.tool)}`);

    const top = document.createElement('div');
    top.className = 'tc-cp-measure-item-head';
    const tag = document.createElement('span');
    tag.className = `tc-cp-measure-src ${sourceTag === 'AI' ? 'ai' : 'live'}`;
    tag.textContent = sourceTag;
    const toolName = document.createElement('code');
    toolName.className = 'tc-cp-measure-tool';
    toolName.textContent = fmt.tool;
    top.append(tag, toolName);

    const sum = document.createElement('div');
    sum.className = 'tc-cp-measure-summary';
    sum.textContent = fmt.summary;
    item.append(top, sum);

    if (fmt.detail) {
      const det = document.createElement('div');
      det.className = 'tc-cp-measure-detail';
      det.textContent = fmt.detail;
      item.appendChild(det);
    }
    this.listEl.appendChild(item);
  }

  private renderList(): void {
    this.listEl.innerHTML = '';
    const total = this.totalObservationCount;
    this.countBadge.textContent = `${total} obs`;

    if (total === 0) {
      const empty = document.createElement('div');
      empty.className = 'tc-cp-measure-empty';
      empty.textContent = 'Click any 1-Click diagnostic above or run an AI prompt to inspect live WASM metrics.';
      this.listEl.appendChild(empty);
      return;
    }

    for (const obs of this.aiObservations) {
      this.appendEntryCard('AI', obs);
    }
    for (const obs of this.liveObservations.values()) {
      this.appendEntryCard('Live', obs);
    }
  }
}
