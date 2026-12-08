// apps/web-lite/src/ui/LeftSceneBrowser.ts
// Zone 2: Unified Scene Browser (Scans/Datums/Sketches/Bodies B*/Tubes T*) + DFM Live Status Footer (<= 450 lines).

import { TcmsFlags } from '../protocol/TcmsDecoder';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import {
  isSheetMetalBody,
  isSurfaceDomainBody,
  renderSheetMetalBrowserSection,
  renderSurfaceBrowserSection,
  syncSurfaceKeepOutMeshVisibility,
  type BrowserRowAdderOptions,
} from './BrowserDomainSections';

export interface LeftBrowserDomainCallbacks {
  readonly onEnterEditCage?: (featureId?: number) => void;
  readonly onSweepCurve3D?: (curveId: number) => void;
}

export class LeftSceneBrowser {
  readonly root = document.createElement('aside');
  private readonly treeEl = document.createElement('div');
  private readonly footerEl = document.createElement('div');

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly sketchCtrl: SketchController2D,
    private readonly onBrowserPick?: (pick: PickedSceneEntity) => boolean,
    private readonly onOpenBendTableForPart?: (partId: number) => void,
    private readonly surfaceCallbacks?: LeftBrowserDomainCallbacks
  ) {
    this.root.className = 'tc-zone-browser';
    this.root.setAttribute('data-testid', 'zone-left-browser');
    this.treeEl.className = 'tc-browser-tree';
    this.footerEl.className = 'tc-dfm-footer';
    this.footerEl.setAttribute('data-testid', 'dfm-live-footer');
    this.root.append(this.treeEl, this.footerEl);

    const rerender = () => this.render();
    store.snapshot.subscribe(rerender);
    store.latestTcms.subscribe((pkt) => {
      if (pkt && (pkt.flags & ~TcmsFlags.HasSk2d) === 0) return; // Skip DOM tree rebuild during 60 FPS sketch drag!
      syncSurfaceKeepOutMeshVisibility(this.sceneMgr, this.store.domainUi.surfaceKeepOutVisible.value);
      this.render();
    });
    store.hiddenHandles.subscribe(rerender);
    store.selectedEntity.subscribe(rerender);
    store.lastVerifyReport.subscribe(rerender);
    store.domainUi.surfaceKeepOutVisible.subscribe(rerender);
    this.render();
  }

  private render(): void {
    this.treeEl.innerHTML = '';
    const snap = this.store.snapshot.value;
    const tcms = this.store.latestTcms.value;
    const hidden = this.store.hiddenHandles.value;
    const selHandle = this.store.selectedEntity.value?.handle ?? '';
    const selOwner = this.store.selectedEntity.value?.ownerHandle ?? '';

    const makeSection = (title: string, testId?: string): HTMLElement => {
      const sec = document.createElement('div');
      sec.className = 'tc-tree-section';
      if (testId) sec.setAttribute('data-testid', testId);
      const h = document.createElement('div');
      h.className = 'tc-tree-header';
      h.textContent = title;
      sec.appendChild(h);
      this.treeEl.appendChild(sec);
      return sec;
    };

    const addRow = (sec: HTMLElement, opts: BrowserRowAdderOptions) => {
      const row = document.createElement('div');
      const isSelected = selHandle === opts.handle || selOwner === opts.handle;
      row.className = `tc-tree-row ${isSelected ? 'selected' : ''}`;
      if (opts.testId) row.setAttribute('data-testid', opts.testId);

      const labelSpan = document.createElement('span');
      labelSpan.style.overflow = 'hidden';
      labelSpan.style.textOverflow = 'ellipsis';
      labelSpan.style.whiteSpace = 'nowrap';
      labelSpan.textContent = opts.label;

      const rightWrap = document.createElement('span');
      rightWrap.style.display = 'inline-flex';
      rightWrap.style.alignItems = 'center';
      rightWrap.style.gap = '4px';

      if (opts.actionBtn) {
        const act = document.createElement('button');
        act.type = 'button';
        act.className = 'tc-tree-mini-action';
        act.textContent = opts.actionBtn.label;
        act.title = opts.actionBtn.title;
        act.setAttribute('data-testid', opts.actionBtn.testId);
        const fn = opts.actionBtn.onClick;
        act.onclick = (ev) => {
          ev.stopPropagation();
          fn();
        };
        rightWrap.appendChild(act);
      }

      if (opts.badgeText) {
        const tag = document.createElement('span');
        tag.className = `tc-tag ${opts.badgeClass ?? ''}`;
        tag.textContent = opts.badgeText;
        rightWrap.appendChild(tag);
      }

      const eye = document.createElement('button');
      eye.className = 'tc-eye-btn';
      eye.textContent = hidden.has(opts.handle) ? '🚫' : '👁';
      eye.title = 'Toggle visibility';
      eye.onclick = (ev) => {
        ev.stopPropagation();
        this.store.toggleEntityHidden(opts.handle);
      };
      rightWrap.appendChild(eye);

      row.append(labelSpan, rightWrap);
      row.onclick = opts.onSelect;
      if (opts.onDoubleClick) row.ondblclick = opts.onDoubleClick;
      sec.appendChild(row);
    };

    // 1. Scans
    const scanSec = makeSection('Scans');
    if (snap?.globalAndScan.scanLoaded || this.store.retainedSlod.value) {
      const tris = snap?.globalAndScan.scanTriangleCount ?? this.store.retainedSlod.value?.sourceTriangleCount ?? 0;
      addRow(scanSec, {
        handle: 'SCAN_ROOT',
        label: `📡 STL Reference (${tris.toLocaleString()} tris)`,
        badgeText: snap?.globalAndScan.activeCropBoxMm ? 'Cropped' : 'Active',
        badgeClass: 'tc-tag-ok',
        testId: 'tree-scan-root',
        onSelect: () => {
          this.store.selectedEntity.value = {
            tier: 5,
            category: 'StlSurface',
            handle: 'SCAN_ROOT',
            label: 'STL Scan Reference',
            pointWorld: [0, 0, 0],
            screenDistPx: 0,
            rayDepthMm: 0,
          };
        },
      });
    } else {
      const empty = document.createElement('div');
      empty.style.padding = '2px 6px';
      empty.style.color = 'var(--tc-text-muted)';
      empty.textContent = 'No STL scan loaded';
      scanSec.appendChild(empty);
    }

    // 2. Reference Datums (read from binary DATM so Front/Top/Right + extracted Datums all appear!)
    const datumSec = makeSection('Reference Datums');
    const planes = tcms?.datm?.planes ?? [];
    for (const pl of planes) {
      const handle = `DatumPlane_${pl.planeId}`;
      const pickObj: PickedSceneEntity = {
        tier: 4,
        category: 'DatumPlane',
        handle,
        objectId: pl.planeId,
        label: `Reference Plane › ${pl.name}`,
        pointWorld: pl.origin,
        normalWorld: pl.normal,
        screenDistPx: 0,
        rayDepthMm: 0,
      };
      addRow(datumSec, {
        handle,
        label: `▭ ${pl.name}`,
        badgeText: pl.isDefault ? 'Std' : 'Custom',
        badgeClass: 'tc-tag-dof',
        testId: `tree-plane-${pl.planeId}`,
        onSelect: () => {
          if (this.onBrowserPick?.(pickObj)) return;
          this.store.selectedEntity.value = pickObj;
        },
        onDoubleClick: () => {
          void this.sketchCtrl.createAndEnterSketchOnTarget(pickObj);
        },
      });
    }
    for (const dp of tcms?.datm?.datumPoints ?? []) {
      addRow(datumSec, {
        handle: dp.name,
        label: `⌖ ${dp.name}`,
        onSelect: () => {
          this.sceneMgr.cameraCtrl.fitBounds(
            [dp.pos[0] - 25, dp.pos[1] - 25, dp.pos[2] - 25],
            [dp.pos[0] + 25, dp.pos[1] + 25, dp.pos[2] + 25]
          );
        },
      });
    }
    for (const da of tcms?.datm?.datumAxes ?? []) {
      addRow(datumSec, {
        handle: da.name,
        label: `⌭ ${da.name}`,
        onSelect: () => {
          this.sceneMgr.cameraCtrl.fitBounds(da.p1, da.p2);
        },
      });
    }

    // 3. Sketches
    const sketchSec = makeSection('Sketches');
    const skNodes = snap?.parametricDag.nodes.filter((n) => n.type === 'sketch') ?? [];
    for (const sk of skNodes) {
      const handle = `Sketch_${sk.id}`;
      const hasConflict = Boolean(sk.hasConflicts);
      const dof = sk.dof ?? 0;
      addRow(sketchSec, {
        handle,
        label: `✏️ ${sk.name ?? 'Sketch' + sk.id}${sk.consumed ? ' (used)' : ''}`,
        badgeText: hasConflict ? '⚠️ Conflict' : `DOF=${dof}`,
        badgeClass: hasConflict ? 'tc-tag-err' : dof === 0 ? 'tc-tag-ok' : 'tc-tag-dof',
        testId: `tree-sketch-${sk.id}`,
        onSelect: () => {
          const skPick: PickedSceneEntity = {
            tier: 4,
            category: 'SketchProfile',
            handle: `Sketch_${sk.id}:Profile_0`,
            objectId: sk.id,
            subId: 0,
            label: sk.name ?? `Sketch${sk.id}`,
            pointWorld: [0, 0, 0],
            screenDistPx: 0,
            rayDepthMm: 0,
          };
          if (this.onBrowserPick?.(skPick)) return;
          this.store.selectedEntity.value = skPick;
        },
        onDoubleClick: () => void this.sketchCtrl.openSketchById(sk.id),
      });
    }

    // 4. Solid Bodies (B1 .. Bn, excluding Sheet Metal SM* & Surface/Sub-D bodies)
    const bodySec = makeSection('Solid Bodies', 'tree-section-solids');
    const bodies =
      snap?.parametricDag.activeBodies.filter(
        (b) => !b.isTubeMember && !isSheetMetalBody(b) && !isSurfaceDomainBody(b, tcms, snap)
      ) ?? [];
    for (const b of bodies) {
      const faceIdx = tcms?.brep?.faceSlots.findIndex(
        (fs) => tcms.brep?.entities[fs.entityIndex]?.handle === b.bodyHandle
      ) ?? -1;
      const parsedId = Number(b.bodyHandle.replace(/^B/i, '')) || 1;
      addRow(bodySec, {
        handle: b.bodyHandle,
        label: `🧊 ${b.bodyHandle}: ${b.name}`,
        badgeText: `${(b.volumeMm3 / 1000).toFixed(1)} cm³`,
        badgeClass: 'tc-tag-ok',
        testId: `tree-body-${b.bodyHandle}`,
        onSelect: () => {
          const bodyPick: PickedSceneEntity = {
            tier: 4,
            category: 'SolidBody',
            handle: b.bodyHandle,
            ownerHandle: b.bodyHandle,
            objectId: parsedId,
            label: `Solid ${b.bodyHandle} (${b.name})`,
            pointWorld: b.comMm,
            screenDistPx: 0,
            rayDepthMm: 0,
            faceSlotIndex: faceIdx >= 0 ? faceIdx : undefined,
          };
          if (this.onBrowserPick?.(bodyPick)) return;
          this.store.selectedEntity.value = bodyPick;
        },
      });
    }

    // 5. Sheet Metal Parts (SM1 .. SMk — preserves tree-body-SM*)
    renderSheetMetalBrowserSection({
      store: this.store,
      snap,
      tcms,
      makeSection,
      addRow,
      onBrowserPick: this.onBrowserPick,
      onOpenBendTableForPart: this.onOpenBendTableForPart,
    });

    // 6. Surface Bodies & 3D Curves (preserves tree-body-B* & Keep-Out toggle)
    renderSurfaceBrowserSection({
      store: this.store,
      sceneMgr: this.sceneMgr,
      snap,
      tcms,
      makeSection,
      addRow,
      onBrowserPick: this.onBrowserPick,
      onEnterEditCage: this.surfaceCallbacks?.onEnterEditCage,
      onSweepCurve3D: this.surfaceCallbacks?.onSweepCurve3D,
    });

    // 5. Tube Members (T1 .. Tm)
    const tubeSec = makeSection('Tube Members');
    const tubes = snap?.parametricDag.nodes.filter((n) => n.type.startsWith('tube.')) ?? [];
    for (const tm of tubes) {
      const h = tm.handle ?? `T${tm.id}`;
      const isBent = tm.type === 'tube.bent_member';
      const clampErr = isBent && tm.valid === false;
      addRow(tubeSec, {
        handle: h,
        label: `${isBent ? '➰' : '📏'} ${h} (Ø${tm.outerDiameterMm ?? 0}×${tm.wallThicknessMm ?? 0})`,
        badgeText: clampErr ? 'Min Clamp!' : tm.hasNotch ? 'Notched' : 'OK',
        badgeClass: clampErr ? 'tc-tag-err' : 'tc-tag-ok',
        testId: `tree-tube-${h}`,
        onSelect: () => {
          const bodyEntry = snap?.parametricDag.activeBodies.find((b) => b.bodyHandle === h);
          const com = bodyEntry?.comMm ?? [0, 0, 0];
          this.store.selectedEntity.value = {
            tier: 4,
            category: 'TubeFace',
            handle: `${h}.F1`,
            ownerHandle: h,
            objectId: tm.id,
            label: `Tube ${h}`,
            pointWorld: com,
            screenDistPx: 0,
            rayDepthMm: 0,
          };
        },
      });
    }

    // 6. DFM Live Status Footer
    this.footerEl.innerHTML = '';
    const vRep = this.store.lastVerifyReport.value;
    const diags = this.store.combinedDiagnostics;
    const rScore = vRep ? vRep.rewardTotal : diags.some((d) => d.severity === 'ERROR') ? -5.0 : 10.0;

    const scoreLine = document.createElement('div');
    scoreLine.style.display = 'flex';
    scoreLine.style.justifyContent = 'space-between';
    scoreLine.style.fontWeight = '700';
    scoreLine.setAttribute('data-testid', 'dfm-reward-score');
    scoreLine.innerHTML = `<span>DFM Verifier</span><span style="color:${rScore >= 9.5 ? '#16a34a' : '#ef4444'}">R = ${rScore.toFixed(1)} / 10.0</span>`;
    this.footerEl.appendChild(scoreLine);

    if (diags.length === 0) {
      const clean = document.createElement('div');
      clean.style.fontSize = '11px';
      clean.style.color = 'var(--tc-text-muted)';
      clean.textContent = '0 shop-floor DFM violations.';
      this.footerEl.appendChild(clean);
    } else {
      for (const d of diags) {
        const item = document.createElement('div');
        item.className = 'tc-dfm-diag';
        item.setAttribute('data-testid', `dfm-diag-${d.code}`);
        item.textContent = `[${d.sourceId}] ${d.code}: ${d.message}`;
        item.onclick = () => {
          const matchBody = snap?.parametricDag.activeBodies.find((b) => b.bodyHandle === d.sourceId);
          if (matchBody) {
            const c = matchBody.comMm;
            this.sceneMgr.cameraCtrl.fitBounds([c[0] - 80, c[1] - 80, c[2] - 80], [c[0] + 80, c[1] + 80, c[2] + 80]);
          }
        };
        this.footerEl.appendChild(item);
      }
    }
  }
}
