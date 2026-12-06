// apps/web-lite/src/ui/DomainTubeCardBody.ts
// Tab 4 Roll Cage & Tube Frame DomainOp Card Renderers (BentTube, CutWeld, Corner Gusset, Mirror, EndCap) (<= 450 lines).

import type { Vec3Tuple } from '../protocol/KernelTypes';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  createCornerGussetPlate,
  createCutWeldTubeMember,
  createTubeEndCap,
  mirrorTubeMember,
  routeBentTubeMember,
} from '../tools/TubeAndNotchTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';

export function parseVec3InputText(s: string, fallback: Vec3Tuple): Vec3Tuple {
  const parts = s.split(/[,\s]+/).map((x) => Number(x.trim()));
  if (parts.length >= 3 && parts.slice(0, 3).every((n) => Number.isFinite(n))) {
    return [parts[0]!, parts[1]!, parts[2]!];
  }
  return fallback;
}

export function appendCardField(parent: HTMLElement, label: string, control: HTMLElement): void {
  const row = document.createElement('div');
  row.className = 'tc-field-row';
  const lbl = document.createElement('label');
  lbl.className = 'tc-field-label';
  lbl.textContent = label;
  row.append(lbl, control);
  parent.appendChild(row);
}

export function createCardTextInput(val: string, testId: string): HTMLInputElement {
  const inp = document.createElement('input');
  inp.className = 'tc-input';
  inp.value = val;
  inp.setAttribute('data-testid', testId);
  return inp;
}

export function mountTubeDomainCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void
): DomainCardControllerHandle | null {
  // 1. Route CNC BentTube Member (with Die Catalog & Live MinClamp Alert!)
  if (cardId === 'tube.bent_member') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.AllIdle, 'Click 3D points to append PI waypoints or edit table directly.');
    const dies = store.catalogs.value?.tubeDies ?? [];
    const dieSel = document.createElement('select');
    dieSel.className = 'tc-input';
    dieSel.setAttribute('data-testid', 'select-tube-die');
    const customOpt = document.createElement('option');
    customOpt.value = '';
    customOpt.textContent = 'Custom Tooling (Manual OD / CLR / MinClamp)';
    dieSel.appendChild(customOpt);
    for (const d of dies) {
      const o = document.createElement('option');
      o.value = d.id;
      o.textContent = `${d.name} (CLR ${d.clrMm}, Clamp ${d.minClampLengthMm}mm)`;
      dieSel.appendChild(o);
    }
    const d0 = dies[0];
    if (d0) dieSel.value = d0.id;
    const odInp = createCardTextInput(String(d0?.outerDiameterMm ?? 48.3), 'input-bent-od');
    const wallInp = createCardTextInput(String(d0?.wallThicknessMm ?? 3.0), 'input-bent-wall');
    const clrInp = createCardTextInput(String(d0?.clrMm ?? 145), 'input-bent-clr');
    const clampInp = createCardTextInput(String(d0?.minClampLengthMm ?? 75), 'input-bent-clamp');
    const piArea = document.createElement('textarea');
    piArea.className = 'tc-input';
    piArea.rows = 4;
    piArea.setAttribute('data-testid', 'input-bent-pi-points');
    piArea.value = '0, 0, 0\n0, 350, 0\n320, 350, 0';

    const parsePiList = (): Vec3Tuple[] =>
      piArea.value
        .split('\n')
        .map((line) => line.trim())
        .filter((line) => line.length > 0)
        .map((line) => parseVec3InputText(line, [0, 0, 0]));

    const runPreview = async () => {
      const pts = parsePiList();
      if (pts.length < 2) return;
      await routeBentTubeMember(
        store,
        {
          dieId: dieSel.value,
          piPoints: pts,
          outerDiameterMm: Number(odInp.value) || 48.3,
          wallThicknessMm: Number(wallInp.value) || 3.0,
          clrMm: Number(clrInp.value) || 145,
          minClampLengthMm: Number(clampInp.value) || 75,
        },
        true
      );
    };

    dieSel.onchange = () => {
      const picked = dies.find((x) => x.id === dieSel.value);
      if (picked) {
        odInp.value = String(picked.outerDiameterMm);
        wallInp.value = String(picked.wallThicknessMm);
        clrInp.value = String(picked.clrMm);
        clampInp.value = String(picked.minClampLengthMm);
        void runPreview();
      }
    };
    piArea.oninput = () => void runPreview();
    odInp.oninput = () => { dieSel.value = ''; void runPreview(); };
    clrInp.oninput = () => { dieSel.value = ''; void runPreview(); };
    clampInp.oninput = () => { dieSel.value = ''; void runPreview(); };

    appendCardField(bodyEl, 'CNC Bend Die Tooling', dieSel);
    appendCardField(bodyEl, 'OD (mm)', odInp);
    appendCardField(bodyEl, 'Wall Thickness (mm)', wallInp);
    appendCardField(bodyEl, 'Centerline Radius CLR (mm)', clrInp);
    appendCardField(bodyEl, 'Min Clamp Straight Leg (mm)', clampInp);
    appendCardField(bodyEl, 'PI Waypoints (x, y, z mm per line)', piArea);
    void runPreview();

    return {
      onScenePick: (p: PickedSceneEntity) => {
        piArea.value = `${piArea.value.trim()}\n${p.pointWorld.map((v) => v.toFixed(1)).join(', ')}`;
        void runPreview();
      },
      commit: async () => {
        const ok = await routeBentTubeMember(
          store,
          {
            dieId: dieSel.value,
            piPoints: parsePiList(),
            outerDiameterMm: Number(odInp.value) || 48.3,
            wallThicknessMm: Number(wallInp.value) || 3.0,
            clrMm: Number(clrInp.value) || 145,
            minClampLengthMm: Number(clampInp.value) || 75,
          },
          false
        );
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  // 2. Straight CutWeldMember
  if (cardId === 'tube.cut_weld_member') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.AllIdle, 'Click Start & End points in 3D or type coordinates.');
    const startInp = createCardTextInput('160, 0, 0', 'input-cutweld-start');
    const endInp = createCardTextInput('160, 380, 0', 'input-cutweld-end');
    const odInp = createCardTextInput('42.4', 'input-cutweld-od');
    const wallInp = createCardTextInput('2.6', 'input-cutweld-wall');
    let nextIsEnd = false;

    const preview = () =>
      void createCutWeldTubeMember(
        store,
        {
          startPoint: parseVec3InputText(startInp.value, [0, 0, 0]),
          endPoint: parseVec3InputText(endInp.value, [0, 300, 0]),
          outerDiameterMm: Number(odInp.value) || 42.4,
          wallThicknessMm: Number(wallInp.value) || 2.6,
        },
        true
      );
    startInp.oninput = preview;
    endInp.oninput = preview;
    odInp.oninput = preview;
    appendCardField(bodyEl, 'Start Point (x, y, z mm)', startInp);
    appendCardField(bodyEl, 'End Point (x, y, z mm)', endInp);
    appendCardField(bodyEl, 'OD (mm)', odInp);
    appendCardField(bodyEl, 'Wall (mm)', wallInp);
    preview();

    return {
      onScenePick: (p: PickedSceneEntity) => {
        const txt = p.pointWorld.map((v) => v.toFixed(1)).join(', ');
        if (!nextIsEnd) {
          startInp.value = txt;
          nextIsEnd = true;
        } else {
          endInp.value = txt;
          nextIsEnd = false;
        }
        preview();
      },
      commit: async () => {
        const ok = await createCutWeldTubeMember(store, {
          startPoint: parseVec3InputText(startInp.value, [0, 0, 0]),
          endPoint: parseVec3InputText(endInp.value, [0, 300, 0]),
          outerDiameterMm: Number(odInp.value) || 42.4,
          wallThicknessMm: Number(wallInp.value) || 2.6,
        });
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  // 3. Corner Gusset Plate (+ Tab & Slot)
  if (cardId === 'tube.corner_gusset') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.TubeMember, 'Select Tube A and Tube B to place Corner Gusset.');
    const tubeAInp = createCardTextInput('T1', 'input-gusset-tube-a');
    const tubeBInp = createCardTextInput('T2', 'input-gusset-tube-b');
    const legInp = createCardTextInput('95', 'input-gusset-leg');
    const thkInp = createCardTextInput('4.0', 'input-gusset-thickness');
    const holeInp = createCardTextInput('24', 'input-gusset-hole');
    const tabChk = document.createElement('input');
    tabChk.type = 'checkbox';
    tabChk.setAttribute('data-testid', 'chk-gusset-tabslot');
    let pickSecond = false;

    appendCardField(bodyEl, 'Tube Member A Handle', tubeAInp);
    appendCardField(bodyEl, 'Tube Member B Handle', tubeBInp);
    appendCardField(bodyEl, 'Leg Length (mm)', legInp);
    appendCardField(bodyEl, 'Plate Thickness (mm)', thkInp);
    appendCardField(bodyEl, 'Lightening Hole Ø (mm, 0=none)', holeInp);
    appendCardField(bodyEl, 'Laser Tab & Slot', tabChk);

    return {
      onScenePick: (p: PickedSceneEntity) => {
        const h = p.ownerHandle?.startsWith('T') ? p.ownerHandle : '';
        if (!h) return;
        if (!pickSecond) {
          tubeAInp.value = h;
          pickSecond = true;
        } else {
          tubeBInp.value = h;
          pickSecond = false;
        }
      },
      commit: async () => {
        const ok = await createCornerGussetPlate(store, {
          tubeAHandle: tubeAInp.value.trim(),
          tubeBHandle: tubeBInp.value.trim(),
          legLengthMm: Number(legInp.value) || 90,
          thicknessMm: Number(thkInp.value) || 4.0,
          weldGapMm: 1.0,
          lighteningHoleDiaMm: Number(holeInp.value) || 0,
          applyTabSlot: tabChk.checked,
        });
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => {},
    };
  }

  // 4. Mirror Tube / Tube End Cap
  if (cardId === 'tube.mirror' || cardId === 'tube.end_cap') {
    const tubeInp = createCardTextInput('T1', 'input-target-tube');
    const optInp = createCardTextInput(cardId === 'tube.mirror' ? 'YZ' : 'FinishEnd', 'input-tube-submode');
    appendCardField(bodyEl, 'Tube Handle', tubeInp);
    appendCardField(bodyEl, cardId === 'tube.mirror' ? 'Mirror Plane (YZ / XZ / XY)' : 'End (StartEnd / FinishEnd)', optInp);
    return {
      onScenePick: (p: PickedSceneEntity) => {
        if (p.ownerHandle?.startsWith('T')) tubeInp.value = p.ownerHandle;
      },
      commit: async () => {
        const ok =
          cardId === 'tube.mirror'
            ? await mirrorTubeMember(store, tubeInp.value.trim(), (optInp.value.trim() as 'YZ' | 'XZ' | 'XY') || 'YZ')
            : await createTubeEndCap(store, tubeInp.value.trim(), (optInp.value.trim() as 'StartEnd' | 'FinishEnd') || 'FinishEnd');
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => {},
    };
  }

  return null;
}
