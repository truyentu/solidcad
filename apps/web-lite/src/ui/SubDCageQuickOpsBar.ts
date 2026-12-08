// apps/web-lite/src/ui/SubDCageQuickOpsBar.ts
// Compact Edit Cage Quick Ops Bar docked inside SubDTriadGizmo.pillEl (Pin/Unpin/Extrude/Subdivide/Delete/Region #1/#2)
// with W4-S0 L0 Guard & auto cad.surface_get_cage reload (<= 450 lines).

import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  checkCageQuickOpLodGuard,
  executeSubDCageQuickOp,
  type SubDCageQuickAction,
} from '../tools/SurfaceWave2Tools';
import type { SubDInteractiveController } from '../viewport/SubDInteractiveController';

export interface SubDCageQuickOpsHandle {
  readonly root: HTMLElement;
  sync: () => void;
  dispose: () => void;
}

export function attachSubDCageQuickOpsBar(
  pillEl: HTMLElement,
  store: WorkspaceStore,
  subdCtrl: SubDInteractiveController,
  onDismissGhost: () => void
): SubDCageQuickOpsHandle {
  const root = document.createElement('div');
  root.className = 'tc-triad-quick-ops';
  root.setAttribute('data-testid', 'subd-cage-quick-ops');

  const guardBar = document.createElement('div');
  guardBar.className = 'tc-triad-lod-guard';
  guardBar.setAttribute('data-testid', 'subd-quickops-lod-guard');
  guardBar.style.display = 'none';
  const guardTxt = document.createElement('span');
  const toL0Btn = document.createElement('button');
  toL0Btn.type = 'button';
  toL0Btn.className = 'tc-triad-mini-btn';
  toL0Btn.setAttribute('data-testid', 'btn-subd-quick-to-l0');
  toL0Btn.textContent = '→ L0';
  toL0Btn.onclick = () => {
    void subdCtrl.setSubDLodLevel(0);
  };
  guardBar.append(guardTxt, toL0Btn);

  const row1 = document.createElement('div');
  row1.className = 'tc-triad-quick-row';
  const row2 = document.createElement('div');
  row2.className = 'tc-triad-quick-row';

  const makeBtn = (label: string, testId: string, title: string, onClick: () => void): HTMLButtonElement => {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'tc-triad-mini-btn tc-triad-qbtn';
    b.setAttribute('data-testid', testId);
    b.textContent = label;
    b.title = title;
    b.onclick = onClick;
    return b;
  };

  const extDistInp = document.createElement('input');
  extDistInp.type = 'text';
  extDistInp.className = 'tc-triad-inp tc-triad-ext-inp';
  extDistInp.value = '10';
  extDistInp.title = 'Extrude Face distance (mm)';
  extDistInp.setAttribute('data-testid', 'input-subd-quick-extrude-mm');

  const statusEl = document.createElement('div');
  statusEl.className = 'tc-triad-quick-status';
  statusEl.setAttribute('data-testid', 'subd-quickops-status');

  let busy = false;
  const runQuickOp = async (action: SubDCageQuickAction, regionId?: number) => {
    if (busy) return;
    const cage = subdCtrl.activeCage.value;
    if (!cage) return;
    const guard = checkCageQuickOpLodGuard(action, cage.activeEditLevel);
    if (!guard.allowed) {
      statusEl.textContent = guard.reason ?? 'Switch to L0 first.';
      statusEl.className = 'tc-triad-quick-status err';
      return;
    }
    const sel = store.domainUi.subdCageSelection.value;
    const verts = subdCtrl.resolveSelectedVertexIndices();
    const faces = sel.faces;
    if ((action === 'PinVertices' || action === 'UnpinVertices') && verts.length === 0) {
      statusEl.textContent = 'Select 1+ vertices first.';
      statusEl.className = 'tc-triad-quick-status err';
      return;
    }
    if ((action === 'ExtrudeFaces' || action === 'DeleteFaces' || action === 'SetFaceRegion') && faces.length === 0) {
      statusEl.textContent = 'Switch to Face mode & select 1+ faces.';
      statusEl.className = 'tc-triad-quick-status err';
      return;
    }
    let extDist = 10.0;
    if (action === 'ExtrudeFaces') {
      const ev = evaluateParamExpression(extDistInp.value, 'mm');
      if (!ev.ok) {
        statusEl.textContent = 'Invalid extrude distance.';
        statusEl.className = 'tc-triad-quick-status err';
        return;
      }
      extDist = ev.value;
    }

    busy = true;
    sync();
    onDismissGhost();
    try {
      const res = await executeSubDCageQuickOp(
        store,
        {
          featureId: cage.featureId,
          action,
          vertexIndices: action === 'PinVertices' || action === 'UnpinVertices' ? verts : undefined,
          faceIndices:
            action === 'ExtrudeFaces' || action === 'DeleteFaces' || action === 'SetFaceRegion' || (action === 'Subdivide' && faces.length > 0)
              ? faces
              : undefined,
          extrudeDistanceMm: action === 'ExtrudeFaces' ? extDist : undefined,
          regionId: action === 'SetFaceRegion' ? regionId : undefined,
        },
        cage.activeEditLevel
      );
      if (!res.ok) {
        statusEl.textContent = res.error ?? `${action} failed.`;
        statusEl.className = 'tc-triad-quick-status err';
        return;
      }
      await Promise.all([
        subdCtrl.refreshCage(store.domainUi.surfaceShadeMode.value === 'Heatmap'),
        subdCtrl.refreshLodInfo(),
      ]);
      const latest = subdCtrl.activeCage.value;
      statusEl.className = 'tc-triad-quick-status ok';
      if (action === 'PinVertices' || action === 'UnpinVertices') {
        statusEl.textContent = `${action === 'PinVertices' ? 'Pinned' : 'Unpinned'} (${latest?.pinnedVertices.length ?? 0} total pins)`;
      } else if (action === 'SetFaceRegion') {
        statusEl.textContent = `Region #${regionId ?? 1} assigned (${faces.length} face${faces.length > 1 ? 's' : ''})`;
      } else {
        statusEl.textContent = `${action} OK (${latest?.quadCount ?? 0}q)`;
      }
    } finally {
      busy = false;
      sync();
    }
  };

  const pinBtn = makeBtn('📌 Pin', 'btn-subd-quick-pin', 'Pin selected vertices (L0)', () => void runQuickOp('PinVertices'));
  const unpinBtn = makeBtn('Unpin', 'btn-subd-quick-unpin', 'Unpin selected vertices (L0)', () => void runQuickOp('UnpinVertices'));
  const extrudeBtn = makeBtn('⬆ Ext', 'btn-subd-quick-extrude', 'Extrude selected quad faces (L0)', () => void runQuickOp('ExtrudeFaces'));
  row1.append(pinBtn, unpinBtn, extrudeBtn, extDistInp);

  const subdivBtn = makeBtn('⊞ Subdiv', 'btn-subd-quick-subdivide', 'Subdivide selected faces (or all if none, L0)', () => void runQuickOp('Subdivide'));
  const delFaceBtn = makeBtn('🗑 Del F', 'btn-subd-quick-delete-face', 'Delete selected faces (L0)', () => void runQuickOp('DeleteFaces'));
  const reg1Btn = makeBtn('R#1', 'btn-subd-quick-region-1', 'Assign selected faces to Power Shell Region #1 (L0)', () => void runQuickOp('SetFaceRegion', 1));
  const reg2Btn = makeBtn('R#2', 'btn-subd-quick-region-2', 'Assign selected faces to Power Shell Region #2 (L0)', () => void runQuickOp('SetFaceRegion', 2));
  row2.append(subdivBtn, delFaceBtn, reg1Btn, reg2Btn);

  root.append(guardBar, row1, row2, statusEl);
  pillEl.appendChild(root);

  const sync = () => {
    const cage = subdCtrl.activeCage.value;
    const sel = store.domainUi.subdCageSelection.value;
    const lvl = cage?.activeEditLevel ?? 0;
    const isL0 = lvl === 0;
    const hasVerts = subdCtrl.resolveSelectedVertexIndices().length > 0;
    const hasFaces = sel.faces.length > 0;

    guardBar.style.display = !isL0 && cage ? 'flex' : 'none';
    if (!isL0 && cage) {
      guardTxt.textContent = `⚠ L${lvl}: Cage Ops need L0`;
    }

    pinBtn.disabled = busy || !cage || !isL0 || !hasVerts;
    unpinBtn.disabled = busy || !cage || !isL0 || !hasVerts;
    extrudeBtn.disabled = busy || !cage || !isL0 || !hasFaces;
    extDistInp.disabled = busy || !cage || !isL0;
    subdivBtn.disabled = busy || !cage || !isL0;
    delFaceBtn.disabled = busy || !cage || !isL0 || !hasFaces;
    reg1Btn.disabled = busy || !cage || !isL0 || !hasFaces;
    reg2Btn.disabled = busy || !cage || !isL0 || !hasFaces;
  };

  const clearStatus = () => {
    statusEl.textContent = '';
    statusEl.className = 'tc-triad-quick-status';
  };
  const unsubCage = subdCtrl.activeCage.subscribe(sync);
  const unsubSel = store.domainUi.subdCageSelection.subscribe(sync);
  const unsubMode = store.fsm.mode.subscribe((m) => {
    if (m !== 'SubDEditMode') clearStatus();
  });
  const unsubFeat = store.domainUi.activeSubDFeatureId.subscribe(() => clearStatus());
  sync();

  return {
    root,
    sync,
    dispose: () => {
      unsubCage();
      unsubSel();
      unsubMode();
      unsubFeat();
      root.remove();
    },
  };
}
