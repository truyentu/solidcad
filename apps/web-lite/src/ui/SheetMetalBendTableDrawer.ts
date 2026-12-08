// apps/web-lite/src/ui/SheetMetalBendTableDrawer.ts
// Interactive Sheet Metal Bend Table (Inline R/K/Seq Edit), 4-Rule Press-Brake DFM + Click-to-Focus 3D,
// Bend_Tables.csv Download & 5-Layer DXF Export Drawer (<= 450 lines).

import type { SheetBendTablePartItem, SheetDfmPartReport } from '../protocol/DomainExtensionTypes';
import { batchUpdates } from '../state/Signals';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { triggerBrowserDownload } from '../storage/FileImportExport';
import {
  editSheetBendInline,
  exportSheetDxfDownload,
  querySheetBendTable,
  querySheetDfm,
  resolveDefaultSheetPartId,
} from '../tools/SheetMetalTools';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';

const DFM_RULES_CATALOG: readonly { readonly id: string; readonly label: string; readonly codes: readonly string[] }[] = [
  { id: 'R1', label: '1. Flat Self-Intersection', codes: ['ERR_FLAT_SELF_INTERSECTION'] },
  { id: 'R2', label: '2. Min Flange vs V-Die', codes: ['WARN_MIN_FLANGE_VDIE'] },
  { id: 'R3', label: '3. Hole / Slot to Bend', codes: ['WARN_HOLE_TO_BEND', 'WARN_SLOT_TO_BEND'] },
  { id: 'R4', label: '4. Corner / Bend Relief', codes: ['WARN_MISSING_RELIEF'] },
];

export class SheetMetalBendTableDrawer {
  readonly root = document.createElement('section');
  private readonly partSel = document.createElement('select');
  private readonly tabBendsBtn = document.createElement('button');
  private readonly tabDfmBtn = document.createElement('button');
  private readonly summaryEl = document.createElement('div');
  private readonly bodyEl = document.createElement('div');
  private readonly statusEl = document.createElement('div');
  private readonly csvBtn = document.createElement('button');
  private readonly dxfBtn = document.createElement('button');

  private refreshGen = 0;
  private suppressSnapshotRefresh = false;
  private suppressPartIdRefresh = false;
  private preserveStatusOnNextRefresh = false;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly onBeforeOpen?: () => void
  ) {
    this.root.className = 'tc-bend-drawer';
    this.root.setAttribute('data-testid', 'sheet-bend-table-drawer');

    // Header
    const hdr = document.createElement('div');
    hdr.className = 'tc-bend-drawer-hdr';
    const title = document.createElement('span');
    title.className = 'tc-bend-drawer-title';
    title.textContent = '📋 Bend Table & Press-Brake DFM';

    const hdrRight = document.createElement('div');
    hdrRight.className = 'tc-bend-drawer-actions';

    this.partSel.className = 'tc-input tc-bend-part-select';
    this.partSel.setAttribute('data-testid', 'bend-drawer-part-select');
    this.partSel.onchange = () => {
      const pid = Number(this.partSel.value);
      this.store.domainUi.bendTablePartId.value = Number.isInteger(pid) && pid > 0 ? pid : null;
      void this.refreshData();
    };

    const closeBtn = document.createElement('button');
    closeBtn.type = 'button';
    closeBtn.className = 'tc-btn-secondary tc-bend-close-btn';
    closeBtn.setAttribute('data-testid', 'bend-drawer-close');
    closeBtn.textContent = '✕';
    closeBtn.onclick = () => this.close();
    hdrRight.append(this.partSel, closeBtn);
    hdr.append(title, hdrRight);

    // Sub-tabs
    const tabBar = document.createElement('div');
    tabBar.className = 'tc-bend-tab-bar';
    this.tabBendsBtn.type = 'button';
    this.tabBendsBtn.className = 'tc-bend-tab-btn';
    this.tabBendsBtn.setAttribute('data-testid', 'bend-drawer-tab-bends');
    this.tabBendsBtn.textContent = 'Bend Table';
    this.tabBendsBtn.onclick = () => { this.store.domainUi.bendTableTab.value = 'bends'; };

    this.tabDfmBtn.type = 'button';
    this.tabDfmBtn.className = 'tc-bend-tab-btn';
    this.tabDfmBtn.setAttribute('data-testid', 'bend-drawer-tab-dfm');
    this.tabDfmBtn.textContent = 'Press-Brake DFM (4 Rules)';
    this.tabDfmBtn.onclick = () => { this.store.domainUi.bendTableTab.value = 'dfm'; };
    tabBar.append(this.tabBendsBtn, this.tabDfmBtn);

    this.summaryEl.className = 'tc-bend-summary';
    this.summaryEl.setAttribute('data-testid', 'bend-drawer-blank-summary');

    this.bodyEl.className = 'tc-bend-body';
    this.statusEl.className = 'tc-bend-status';
    this.statusEl.setAttribute('data-testid', 'bend-drawer-status');

    // Footer
    const footer = document.createElement('div');
    footer.className = 'tc-bend-footer';
    this.csvBtn.type = 'button';
    this.csvBtn.className = 'tc-btn-secondary';
    this.csvBtn.setAttribute('data-testid', 'btn-download-bend-csv');
    this.csvBtn.textContent = '📥 Download Bend_Tables.csv';
    this.csvBtn.onclick = () => this.downloadCsv();

    this.dxfBtn.type = 'button';
    this.dxfBtn.className = 'tc-btn-primary';
    this.dxfBtn.setAttribute('data-testid', 'btn-drawer-export-dxf');
    this.dxfBtn.textContent = '📐 Export 5-Layer DXF';
    this.dxfBtn.onclick = () => {
      const pid = this.resolveActivePartId();
      void exportSheetDxfDownload(this.store, pid, pid ? `SM${pid}_flat_5layer.dxf` : 'sheet_flat_5layer.dxf');
    };
    footer.append(this.csvBtn, this.dxfBtn);

    this.root.append(hdr, tabBar, this.summaryEl, this.bodyEl, this.statusEl, footer);

    store.domainUi.bendTableDrawerOpen.subscribe((open) => {
      this.root.classList.toggle('open', open);
      if (open) {
        this.onBeforeOpen?.();
        void this.refreshData();
      }
    });
    store.domainUi.bendTableTab.subscribe(() => this.renderContent());
    store.domainUi.bendTablePartId.subscribe(() => {
      if (store.domainUi.bendTableDrawerOpen.value && !this.suppressPartIdRefresh) {
        void this.refreshData();
      }
    });
    store.snapshot.subscribe(() => {
      if (store.domainUi.bendTableDrawerOpen.value && !this.suppressSnapshotRefresh) {
        void this.refreshData();
      }
    });
  }

  open(partId?: number | null, tab: 'bends' | 'dfm' = 'bends'): void {
    this.onBeforeOpen?.();
    const resolved = partId ?? resolveDefaultSheetPartId(this.store) ?? null;
    this.store.domainUi.openBendTableDrawer(resolved, tab);
  }

  toggle(): void {
    if (this.store.domainUi.bendTableDrawerOpen.value) this.close();
    else this.open();
  }

  close(): void {
    this.store.domainUi.closeBendTableDrawer();
  }

  private resolveActivePartId(): number | undefined {
    const smNodes = this.store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
    const chosen = this.store.domainUi.bendTablePartId.value;
    if (typeof chosen === 'number' && chosen > 0) {
      if (smNodes.length === 0 || smNodes.some((n) => n.id === chosen)) return chosen;
    }
    const selVal = Number(this.partSel.value);
    if (Number.isInteger(selVal) && selVal > 0 && smNodes.some((n) => n.id === selVal)) return selVal;
    return resolveDefaultSheetPartId(this.store);
  }

  async refreshData(): Promise<void> {
    const gen = ++this.refreshGen;
    const preserveStatus = this.preserveStatusOnNextRefresh;
    this.preserveStatusOnNextRefresh = false;
    const smNodes = this.store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
    this.partSel.innerHTML = '';
    for (const n of smNodes) {
      const opt = document.createElement('option');
      opt.value = String(n.id);
      opt.textContent = `${n.handle ?? `SM${n.id}`}: ${n.name ?? 'Sheet'}`;
      this.partSel.appendChild(opt);
    }

    const activePid = this.resolveActivePartId();
    let resolvedPid: number | undefined;
    if (activePid && smNodes.some((n) => n.id === activePid)) {
      resolvedPid = activePid;
      this.partSel.value = String(activePid);
    } else if (smNodes.length > 0) {
      resolvedPid = smNodes[smNodes.length - 1]!.id;
      this.partSel.value = String(resolvedPid);
    }
    const nextStoredPid = resolvedPid ?? null;
    if (this.store.domainUi.bendTablePartId.value !== nextStoredPid) {
      this.suppressPartIdRefresh = true;
      try {
        this.store.domainUi.bendTablePartId.value = nextStoredPid;
      } finally {
        this.suppressPartIdRefresh = false;
      }
    }

    if (!resolvedPid && smNodes.length === 0) {
      this.store.domainUi.lastBendTable.value = null;
      this.store.domainUi.lastSheetDfm.value = null;
      if (!preserveStatus) this.statusEl.textContent = '';
      this.renderContent();
      return;
    }

    const [btRes, dfmRes] = await Promise.all([
      querySheetBendTable(this.store, resolvedPid, true, false),
      querySheetDfm(this.store, resolvedPid, false),
    ]);
    if (gen !== this.refreshGen) return;
    batchUpdates(() => {
      if (btRes.ok && btRes.result) this.store.domainUi.lastBendTable.value = btRes.result;
      if (dfmRes.ok && dfmRes.result) this.store.domainUi.lastSheetDfm.value = dfmRes.result;
    });
    if (!btRes.ok) this.statusEl.textContent = btRes.error ?? 'Unable to load Bend Table.';
    else if (!dfmRes.ok) this.statusEl.textContent = dfmRes.error ?? 'Unable to run Press-Brake DFM.';
    else if (!preserveStatus) this.statusEl.textContent = '';
    this.renderContent();
  }

  private renderContent(): void {
    const activeTab = this.store.domainUi.bendTableTab.value;
    this.tabBendsBtn.classList.toggle('active', activeTab === 'bends');
    this.tabDfmBtn.classList.toggle('active', activeTab === 'dfm');

    const bt = this.store.domainUi.lastBendTable.value;
    const dfm = this.store.domainUi.lastSheetDfm.value;
    const partBt: SheetBendTablePartItem | undefined = bt?.parts[0];
    const partDfm: SheetDfmPartReport | undefined = dfm?.parts[0];

    this.csvBtn.disabled = !(bt?.bendTablesCsv || bt?.csv);
    this.dxfBtn.disabled = !partBt;

    if (!partBt) {
      this.summaryEl.textContent = 'No Sheet Metal part in workspace — create a Base Flange or Convert Solid first.';
      this.bodyEl.innerHTML = '<div class="tc-bend-empty">No sheet metal bends to inspect.</div>';
      return;
    }

    const dfmCount = partDfm ? partDfm.violations.length : 0;
    const dfmBadge =
      dfmCount === 0
        ? '✓ DFM All Clear'
        : partDfm?.hasBlockingError
          ? `⛔ ${dfmCount} Blocking`
          : `⚠ ${dfmCount} Warning${dfmCount > 1 ? 's' : ''}`;
    this.tabDfmBtn.textContent = `Press-Brake DFM (${dfmCount === 0 ? '✓' : dfmCount})`;
    this.summaryEl.textContent =
      `${partBt.handle} · ${partBt.ruleId} · Blank ${partBt.blankLengthMm.toFixed(2)} × ${partBt.blankWidthMm.toFixed(2)} mm · ${partBt.bendCount} Bends · ${dfmBadge}`;

    this.bodyEl.innerHTML = '';
    if (activeTab === 'bends') {
      this.renderBendTable(partBt);
    } else {
      this.renderDfmPanel(partDfm);
    }
  }

  private renderBendTable(part: SheetBendTablePartItem): void {
    if (part.bends.length === 0) {
      this.bodyEl.innerHTML = '<div class="tc-bend-empty">Flat sheet with 0 bends — add an Edge Flange, Hem, Jog or Sketched Bend.</div>';
      return;
    }
    const table = document.createElement('table');
    table.className = 'tc-bend-table';
    table.innerHTML =
      '<thead><tr><th>Seq</th><th>Dir</th><th>Angle°</th><th>R (mm)</th><th>K</th><th>BA</th><th>BD</th><th>V-Die</th><th>State</th><th></th></tr></thead>';
    const tbody = document.createElement('tbody');

    for (const row of part.bends) {
      const tr = document.createElement('tr');
      tr.setAttribute('data-testid', `bend-row-${row.bendId}`);

      const seqInp = document.createElement('input');
      seqInp.type = 'number';
      seqInp.min = '1';
      seqInp.step = '1';
      seqInp.value = String(row.seq);
      seqInp.className = 'tc-bend-cell-inp tc-bend-seq-inp';
      seqInp.setAttribute('data-testid', `bend-edit-seq-${row.bendId}`);

      const rInp = document.createElement('input');
      rInp.type = 'number';
      rInp.min = '0.1';
      rInp.step = '0.1';
      rInp.value = String(row.insideRadiusMm);
      rInp.className = 'tc-bend-cell-inp';
      rInp.setAttribute('data-testid', `bend-edit-r-${row.bendId}`);

      const kInp = document.createElement('input');
      kInp.type = 'number';
      kInp.min = '0.05';
      kInp.max = '0.95';
      kInp.step = '0.01';
      kInp.value = String(row.kFactor);
      kInp.className = 'tc-bend-cell-inp';
      kInp.setAttribute('data-testid', `bend-edit-k-${row.bendId}`);

      const applyBtn = document.createElement('button');
      applyBtn.type = 'button';
      applyBtn.className = 'tc-btn-primary tc-bend-apply-btn';
      applyBtn.setAttribute('data-testid', `bend-edit-apply-${row.bendId}`);
      applyBtn.textContent = '✓';
      applyBtn.title = 'Commit inline bend edit (1 Undo step)';

      const commitRow = async () => {
        const seq = Math.trunc(Number(seqInp.value));
        const rVal = Number(rInp.value);
        const kVal = Number(kInp.value);
        if (!Number.isInteger(seq) || seq < 1 || !Number.isFinite(rVal) || rVal <= 0 || !Number.isFinite(kVal) || kVal <= 0 || kVal >= 1) {
          this.statusEl.textContent = 'Invalid Seq (>=1), R (>0 mm), or K-Factor (0 < K < 1).';
          return;
        }
        this.onBeforeOpen?.();
        this.suppressSnapshotRefresh = true;
        let res: { ok: boolean; error?: string };
        try {
          res = await editSheetBendInline(this.store, {
            partId: part.partId,
            bendId: row.bendId,
            sequenceOrder: seq,
            insideRadiusMm: rVal,
            kFactor: kVal,
          });
        } finally {
          this.suppressSnapshotRefresh = false;
        }
        if (!res.ok) {
          this.statusEl.textContent = res.error ?? 'Bend edit failed.';
          return;
        }
        this.statusEl.textContent = `Updated Bend #${row.bendId} (R=${rVal} mm, K=${kVal}, Seq=${seq}) — Ctrl+Z to Undo.`;
        this.preserveStatusOnNextRefresh = true;
        await this.refreshData();
      };
      applyBtn.onclick = () => void commitRow();
      for (const inp of [seqInp, rInp, kInp]) {
        inp.onkeydown = (ev) => {
          if (ev.key === 'Enter') {
            ev.preventDefault();
            void commitRow();
          }
        };
      }

      const td = (child: HTMLElement | string, cls?: string) => {
        const c = document.createElement('td');
        if (cls) c.className = cls;
        if (typeof child === 'string') c.textContent = child;
        else c.appendChild(child);
        return c;
      };
      tr.append(
        td(seqInp),
        td(row.direction, row.direction === 'UP' ? 'tc-dir-up' : 'tc-dir-down'),
        td(`${row.angleDeg.toFixed(1)}°`),
        td(rInp),
        td(kInp),
        td(row.bendAllowanceMm.toFixed(2)),
        td(row.bendDeductionMm.toFixed(2)),
        td(`V${row.vDieWidthMm.toFixed(0)}`),
        td(row.isHem ? 'HEM' : row.edgeState),
        td(applyBtn)
      );
      tbody.appendChild(tr);
    }
    table.appendChild(tbody);
    this.bodyEl.appendChild(table);
  }

  private renderDfmPanel(partDfm?: SheetDfmPartReport): void {
    const violations = partDfm?.violations ?? [];
    const ruleGrid = document.createElement('div');
    ruleGrid.className = 'tc-dfm-rules-grid';
    for (const rule of DFM_RULES_CATALOG) {
      const hits = violations.filter((v) => rule.codes.includes(v.code));
      const pill = document.createElement('div');
      pill.className = `tc-dfm-rule-pill ${hits.length === 0 ? 'ok' : hits.some((h) => h.severity === 'ERROR') ? 'err' : 'warn'}`;
      pill.setAttribute('data-testid', `dfm-rule-${rule.id}`);
      pill.textContent = `${hits.length === 0 ? '✓' : '⚠'} ${rule.label}`;
      ruleGrid.appendChild(pill);
    }
    this.bodyEl.appendChild(ruleGrid);

    if (violations.length === 0) {
      const ok = document.createElement('div');
      ok.className = 'tc-card-banner ok';
      ok.setAttribute('data-testid', 'dfm-all-clear-banner');
      ok.textContent = '✓ All 4 Press-Brake DFM rules passed — ready for 5-Layer DXF export.';
      this.bodyEl.appendChild(ok);
      return;
    }

    for (const v of violations) {
      const item = document.createElement('button');
      item.type = 'button';
      item.className = `tc-dfm-viol-item ${v.severity === 'ERROR' ? 'err' : 'warn'}`;
      item.setAttribute('data-testid', `dfm-violation-${v.code}`);
      item.innerHTML = '';
      const head = document.createElement('div');
      head.className = 'tc-dfm-viol-head';
      head.textContent = `[${v.severity}] ${v.code} (${v.actualValueMm.toFixed(2)} mm vs ${v.requiredValueMm.toFixed(2)} mm)`;
      const msg = document.createElement('div');
      msg.className = 'tc-dfm-viol-msg';
      msg.textContent = `${v.message}${v.suggestion ? ` — ${v.suggestion}` : ''}`;
      item.append(head, msg);
      item.onclick = () => {
        const [x, y, z] = v.location3D;
        this.sceneMgr.cameraCtrl.fitBounds([x - 45, y - 45, z - 45], [x + 45, y + 45, z + 45]);
        this.store.statusBanner.value = `Focused DFM ${v.code} at [${x.toFixed(1)}, ${y.toFixed(1)}, ${z.toFixed(1)}] mm`;
      };
      this.bodyEl.appendChild(item);
    }
  }

  private downloadCsv(): void {
    const bt = this.store.domainUi.lastBendTable.value;
    const csv = bt?.bendTablesCsv ?? bt?.csv;
    if (!csv) return;
    triggerBrowserDownload('Bend_Tables.csv', 'text/csv;charset=utf-8', csv);
  }
}
