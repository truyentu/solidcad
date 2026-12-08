// apps/web-lite/src/ui/BrowserDomainSections.ts
// LeftSceneBrowser Domain Sections: Sheet Metal Parts (tree-body-SM*) & Surface Bodies & 3D Curves (tree-body-B*, Keep-Out) (<= 450 lines).

import type { ActiveBodySummaryJson, CadContextSnapshotJson } from '../protocol/KernelTypes';
import type { DecodedTcmsPacket } from '../protocol/TcmsDecoder';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { parseSheetPartId } from '../tools/SheetMetalTools';
import { resolveSubDNodeForBody } from '../tools/SurfaceSubDTools';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';

export interface BrowserRowActionBtn {
  readonly label: string;
  readonly title: string;
  readonly testId: string;
  readonly onClick: () => void;
}

export interface BrowserRowAdderOptions {
  readonly handle: string;
  readonly label: string;
  readonly badgeText?: string;
  readonly badgeClass?: string;
  readonly testId?: string;
  readonly actionBtn?: BrowserRowActionBtn;
  readonly onSelect: () => void;
  readonly onDoubleClick?: () => void;
}

export type MakeBrowserSectionFn = (title: string, testId?: string) => HTMLElement;
export type AddBrowserRowFn = (sec: HTMLElement, opts: BrowserRowAdderOptions) => void;

export function isSheetMetalBody(b: ActiveBodySummaryJson): boolean {
  return Boolean(b.isSheetMetal || b.bodyHandle.toUpperCase().startsWith('SM'));
}

export function isSurfaceDomainBody(
  b: ActiveBodySummaryJson,
  tcms: DecodedTcmsPacket | null,
  snap: CadContextSnapshotJson | null
): boolean {
  if (b.isTubeMember || isSheetMetalBody(b)) return false;
  if (b.isSurfaceShell) return true;
  if (tcms?.brep?.entities.some((e) => e.handle === b.bodyHandle && (e.isSurfaceSubD || e.isSurfaceShell))) {
    return true;
  }
  return Boolean(
    snap?.parametricDag.nodes.some(
      (n) => (n.type === 'SubDSurfaceFeature' || n.type.startsWith('surface.')) && n.name === b.name
    )
  );
}

export function syncSurfaceKeepOutMeshVisibility(
  sceneMgr: ThreeSceneManager,
  visible: boolean
): void {
  let changed = false;
  for (const child of sceneMgr.meshBuilder.bedgGroup.children) {
    if (child.userData.bedgBucket === 'surf_keepout') {
      if (child.visible !== visible) {
        child.visible = visible;
        changed = true;
      }
    }
  }
  if (changed) sceneMgr.requestRender();
}

export function renderSheetMetalBrowserSection(opts: {
  store: WorkspaceStore;
  snap: CadContextSnapshotJson | null;
  tcms: DecodedTcmsPacket | null;
  makeSection: MakeBrowserSectionFn;
  addRow: AddBrowserRowFn;
  onBrowserPick?: (pick: PickedSceneEntity) => boolean;
  onOpenBendTableForPart?: (partId: number) => void;
}): void {
  const { store, snap, tcms, makeSection, addRow, onBrowserPick, onOpenBendTableForPart } = opts;
  const smBodies = snap?.parametricDag.activeBodies.filter((b) => !b.isTubeMember && isSheetMetalBody(b)) ?? [];
  const sec = makeSection('Sheet Metal Parts', 'tree-section-sheet-metal');

  if (smBodies.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'tc-tree-empty';
    empty.textContent = 'No sheet metal parts';
    sec.appendChild(empty);
    return;
  }

  const smNodes = snap?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
  const diags = store.combinedDiagnostics;

  for (const b of smBodies) {
    const partId = parseSheetPartId(b.bodyHandle) ?? 1;
    const node = smNodes.find((n) => n.id === partId || n.handle === b.bodyHandle);
    const faceIdx =
      tcms?.brep?.faceSlots.findIndex((fs) => tcms.brep?.entities[fs.entityIndex]?.handle === b.bodyHandle) ?? -1;
    const partDiags = diags.filter((d) => d.sourceId === b.bodyHandle);
    const hasErr = partDiags.some((d) => d.severity === 'ERROR');
    const hasWarn = partDiags.length > 0;
    const bendCount = node?.bendCount ?? 0;
    const badgeText = hasErr
      ? `⚠ ${partDiags.length} Err`
      : hasWarn
        ? `⚠ ${bendCount}B`
        : `${bendCount}B${node?.ruleId ? ` · ${node.ruleId.split('-')[0]}` : ''}`;

    addRow(sec, {
      handle: b.bodyHandle,
      label: `📐 ${b.bodyHandle}: ${b.name}`,
      badgeText,
      badgeClass: hasErr ? 'tc-tag-err' : hasWarn ? 'tc-tag-warn' : 'tc-tag-ok',
      testId: `tree-body-${b.bodyHandle}`,
      onSelect: () => {
        const bodyPick: PickedSceneEntity = {
          tier: 4,
          category: 'SolidBody',
          handle: b.bodyHandle,
          ownerHandle: b.bodyHandle,
          objectId: partId,
          label: `Sheet ${b.bodyHandle} (${b.name})`,
          pointWorld: b.comMm,
          screenDistPx: 0,
          rayDepthMm: 0,
          faceSlotIndex: faceIdx >= 0 ? faceIdx : undefined,
        };
        if (onBrowserPick?.(bodyPick)) return;
        store.selectedEntity.value = bodyPick;
      },
      onDoubleClick: () => {
        if (onOpenBendTableForPart) onOpenBendTableForPart(partId);
        else store.domainUi.openBendTableDrawer(partId, 'bends');
      },
    });
  }
}

export function renderSurfaceBrowserSection(opts: {
  store: WorkspaceStore;
  sceneMgr: ThreeSceneManager;
  snap: CadContextSnapshotJson | null;
  tcms: DecodedTcmsPacket | null;
  makeSection: MakeBrowserSectionFn;
  addRow: AddBrowserRowFn;
  onBrowserPick?: (pick: PickedSceneEntity) => boolean;
  onEnterEditCage?: (featureId?: number) => void;
  onSweepCurve3D?: (curveId: number) => void;
}): void {
  const { store, sceneMgr, snap, tcms, makeSection, addRow, onBrowserPick, onEnterEditCage, onSweepCurve3D } = opts;
  const surfBodies =
    snap?.parametricDag.activeBodies.filter((b) => isSurfaceDomainBody(b, tcms, snap)) ?? [];
  const curveNodes =
    snap?.parametricDag.nodes.filter(
      (n) =>
        (n.type === 'SubD3DCurveFeature' || n.type.toLowerCase().includes('3dcurve') || n.type === 'surface.subd_3d_curve') &&
        n.status !== 'SUPPRESSED' &&
        n.status !== 'ROLLED_BACK'
    ) ?? [];

  const sec = makeSection('Surface Bodies & 3D Curves', 'tree-section-surface');

  const koBtn = document.createElement('button');
  koBtn.type = 'button';
  const koOn = store.domainUi.surfaceKeepOutVisible.value;
  koBtn.className = `tc-tree-toggle-btn ${koOn ? 'active' : ''}`;
  koBtn.setAttribute('data-testid', 'tree-surface-keepout-toggle');
  koBtn.textContent = koOn ? '🛡 Keep-Out Overlay: ON' : '🛡 Keep-Out Overlay: OFF';
  koBtn.onclick = (ev) => {
    ev.stopPropagation();
    store.domainUi.toggleSurfaceKeepOutVisible();
    syncSurfaceKeepOutMeshVisibility(sceneMgr, store.domainUi.surfaceKeepOutVisible.value);
  };
  sec.appendChild(koBtn);

  if (surfBodies.length === 0 && curveNodes.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'tc-tree-empty';
    empty.textContent = 'No surface bodies or 3D curves';
    sec.appendChild(empty);
    return;
  }

  for (const b of surfBodies) {
    const faceIdx =
      tcms?.brep?.faceSlots.findIndex((fs) => tcms.brep?.entities[fs.entityIndex]?.handle === b.bodyHandle) ?? -1;
    const parsedId = Number(b.bodyHandle.replace(/^B/i, '')) || 1;
    const sfNode = resolveSubDNodeForBody(snap, tcms, b);
    const badgeText =
      b.isSurfaceShell && sfNode?.quadCount
        ? `${sfNode.quadCount}q · Shell`
        : b.isSurfaceShell
          ? 'Shell'
          : sfNode?.quadCount
            ? `${sfNode.quadCount}q`
            : 'Sub-D';
    addRow(sec, {
      handle: b.bodyHandle,
      label: `🌊 ${b.bodyHandle}: ${b.name}`,
      badgeText,
      badgeClass: 'tc-tag-dof',
      testId: `tree-body-${b.bodyHandle}`,
      onSelect: () => {
        if (sfNode) store.domainUi.activeSubDFeatureId.value = sfNode.id;
        const bodyPick: PickedSceneEntity = {
          tier: 4,
          category: 'SolidBody',
          handle: b.bodyHandle,
          ownerHandle: b.bodyHandle,
          objectId: parsedId,
          label: `Surface ${b.bodyHandle} (${b.name})`,
          pointWorld: b.comMm,
          screenDistPx: 0,
          rayDepthMm: 0,
          faceSlotIndex: faceIdx >= 0 ? faceIdx : undefined,
        };
        if (onBrowserPick?.(bodyPick)) return;
        store.selectedEntity.value = bodyPick;
      },
      onDoubleClick: () => {
        if (sfNode) store.domainUi.activeSubDFeatureId.value = sfNode.id;
        onEnterEditCage?.(sfNode?.id);
      },
    });
  }

  for (const crv of curveNodes) {
    const handle = `CURVE3D_${crv.id}`;
    addRow(sec, {
      handle,
      label: `〰 ${handle}: ${crv.name ?? 'Curve3D'}`,
      badgeText: 'C2',
      badgeClass: 'tc-tag-ok',
      testId: `tree-curve3d-${crv.id}`,
      actionBtn: onSweepCurve3D
        ? {
            label: '〰',
            title: 'Sweep Along 3D Curve',
            testId: `tree-curve3d-sweep-${crv.id}`,
            onClick: () => onSweepCurve3D(crv.id),
          }
        : undefined,
      onSelect: () => {
        const pickObj: PickedSceneEntity = {
          tier: 3,
          category: 'SolidEdge',
          handle,
          ownerHandle: handle,
          objectId: crv.id,
          label: `3D Curve ${handle} (${crv.name ?? ''})`,
          pointWorld: [0, 0, 0],
          screenDistPx: 0,
          rayDepthMm: 0,
        };
        if (onBrowserPick?.(pickObj)) return;
        store.selectedEntity.value = pickObj;
      },
      onDoubleClick: () => {
        onSweepCurve3D?.(crv.id);
      },
    });
  }
}
