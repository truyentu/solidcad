// apps/web-lite/src/ui/DomainSheetMetalAdvCards.ts
// Advanced Sheet Metal Floating Command Cards (Miter, Jog, Sketched Bend, Normal Cut, Bend Notch, Laser Etch,
// Closed/Welded Corner, Break Corner, Corner Relief) + shared card helpers (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  executeSheetDomainOp,
  parseEdgeIndexList,
  parseSheetPartId,
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvObjRef,
  pvStr,
  resolveDefaultSheetPartId,
  type SheetMetalDomainOpId,
} from '../tools/SheetMetalTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendCardField, createCardTextInput } from './DomainTubeCardBody';

export function makeSelect(options: readonly string[], value: string, testId: string): HTMLSelectElement {
  const sel = document.createElement('select');
  sel.className = 'tc-input';
  sel.setAttribute('data-testid', testId);
  for (const opt of options) {
    const o = document.createElement('option');
    o.value = opt;
    o.textContent = opt;
    if (opt === value) o.selected = true;
    sel.appendChild(o);
  }
  return sel;
}

export function makeCheckbox(checked: boolean, testId: string): HTMLInputElement {
  const chk = document.createElement('input');
  chk.type = 'checkbox';
  chk.checked = checked;
  chk.setAttribute('data-testid', testId);
  return chk;
}

export function evalNumExpr(inp: HTMLInputElement, unit: 'mm' | 'deg'): number | null {
  const ev = evaluateParamExpression(inp.value, unit);
  inp.classList.toggle('invalid', !ev.ok);
  return ev.ok ? ev.value : null;
}

export function defaultSmHandle(store: WorkspaceStore): string {
  const pid = resolveDefaultSheetPartId(store);
  return pid ? `SM${pid}` : 'SM1';
}

export function defaultSolidHandle(store: WorkspaceStore): string {
  const sel = store.selectedEntity.value;
  if (sel?.ownerHandle && /^B\d+$/i.test(sel.ownerHandle)) return sel.ownerHandle;
  const b = store.snapshot.value?.parametricDag.activeBodies.find(
    (x) => !x.isTubeMember && !x.isSheetMetal && !x.isSurfaceShell && x.bodyHandle.startsWith('B')
  );
  return b?.bodyHandle ?? 'B1';
}

export function makeBanner(text: string): HTMLDivElement {
  const el = document.createElement('div');
  el.className = 'tc-card-banner ok';
  el.setAttribute('data-testid', 'sheet-card-banner');
  el.textContent = text;
  return el;
}

export function setBanner(el: HTMLElement, ok: boolean, text: string): void {
  el.className = `tc-card-banner ${ok ? 'ok' : 'err'}`;
  el.textContent = text;
}

export function attachPartIdParam(params: ParamBagJson, partText: string): void {
  const pid = parseSheetPartId(partText);
  if (pid) params.partId = pvObjRef(pid);
}

export function pickSheetTargetIntoInputs(
  pick: PickedSceneEntity,
  partInp?: HTMLInputElement,
  edgeInp?: HTMLInputElement
): boolean {
  let changed = false;
  const owner = (pick.ownerHandle ?? pick.handle.split('.')[0] ?? '').toUpperCase();
  const isSheetOwner = owner.startsWith('SM');
  if (partInp && isSheetOwner) {
    partInp.value = owner;
    changed = true;
  }
  if (edgeInp && pick.category === 'SolidEdge' && typeof pick.edgeSlotIndex === 'number' && (!owner || isSheetOwner)) {
    const idx = Math.max(0, pick.edgeSlotIndex % 4);
    const trimmed = edgeInp.value.trim();
    if (!trimmed) {
      edgeInp.value = String(idx);
    } else {
      const cur = parseEdgeIndexList(trimmed);
      if (!cur.includes(idx)) edgeInp.value = [...cur, idx].join(', ');
    }
    changed = true;
  }
  return changed;
}

export function appendFields(parent: HTMLElement, rows: readonly (readonly [string, HTMLElement])[]): void {
  for (const [label, ctrl] of rows) appendCardField(parent, label, ctrl);
}

export function wireSheetCardLoop(
  store: WorkspaceStore,
  opId: SheetMetalDomainOpId,
  opName: string | (() => string),
  banner: HTMLElement,
  inputs: readonly (HTMLInputElement | HTMLSelectElement | HTMLTextAreaElement)[],
  buildParams: () => { params: ParamBagJson; opOverride?: SheetMetalDomainOpId } | null,
  closeCard: () => void,
  partInp?: HTMLInputElement,
  edgeInp?: HTMLInputElement,
  onAfterBuild?: () => void
): DomainCardControllerHandle {
  const resolveName = () => (typeof opName === 'function' ? opName() : opName);
  let disposed = false;
  let previewGen = 0;
  const runPreview = async () => {
    if (disposed) return;
    const myGen = ++previewGen;
    onAfterBuild?.();
    const built = buildParams();
    if (!built) {
      setBanner(banner, false, 'Invalid numeric expression — check highlighted fields.');
      return;
    }
    const res = await executeSheetDomainOp(store, built.opOverride ?? opId, resolveName(), built.params, true);
    if (disposed || myGen !== previewGen) return;
    setBanner(banner, res.ok, res.ok ? 'Ghost Preview OK — Enter to Commit.' : res.error ?? 'Preview failed.');
  };
  for (const el of inputs) {
    if (el instanceof HTMLSelectElement || (el instanceof HTMLInputElement && el.type === 'checkbox')) {
      el.onchange = () => void runPreview();
    } else {
      el.oninput = () => void runPreview();
    }
  }
  void runPreview();
  return {
    onScenePick: (p) => {
      if (pickSheetTargetIntoInputs(p, partInp, edgeInp)) void runPreview();
    },
    commit: async () => {
      const built = buildParams();
      if (!built) {
        setBanner(banner, false, 'Fix invalid field values before committing.');
        return false;
      }
      previewGen++;
      const res = await executeSheetDomainOp(store, built.opOverride ?? opId, resolveName(), built.params, false);
      if (!res.ok) {
        setBanner(banner, false, res.error ?? 'Operation failed.');
        return false;
      }
      disposed = true;
      closeCard();
      return true;
    },
    cancel: async () => {
      disposed = true;
      previewGen++;
      await store.clearGhostPreview(false);
    },
  };
}

export function mountSheetMetalAdvCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void
): DomainCardControllerHandle | null {
  const mask = SelectionCategoryMask.SolidEdge | SelectionCategoryMask.SolidBody | SelectionCategoryMask.AnyFace;
  const partInp = createCardTextInput(defaultSmHandle(store), 'sm-adv-part');
  const banner = makeBanner('Adjust parameters for live Sheet Metal ghost preview.');

  if (cardId === 'sheet.miter_flange') {
    store.fsm.activateTool(cardId, mask, 'Select sheet edges for Miter Flange.');
    const parentInp = createCardTextInput('0', 'sm-miter-parent');
    const edgesInp = createCardTextInput('0, 1', 'sm-miter-edges');
    const hInp = createCardTextInput('25 mm', 'sm-miter-height');
    const gapInp = createCardTextInput('0.5 mm', 'sm-miter-gap');
    const posSel = makeSelect(['MaterialInside', 'MaterialOutside', 'BendOutside'], 'MaterialInside', 'sm-miter-pos');
    const dirSel = makeSelect(['Up', 'Down'], 'Up', 'sm-miter-dir');
    appendCardField(bodyEl, 'Sheet Part', partInp);
    appendCardField(bodyEl, 'Parent Flange ID', parentInp);
    appendCardField(bodyEl, 'Edge Indices', edgesInp);
    appendCardField(bodyEl, 'Flange Height (mm)', hInp);
    appendCardField(bodyEl, 'Miter Gap (mm)', gapInp);
    appendCardField(bodyEl, 'Position', posSel);
    appendCardField(bodyEl, 'Direction', dirSel);
    bodyEl.appendChild(banner);
    return wireSheetCardLoop(store, 'sheet.miter_flange', 'MiterFlange', banner,
      [partInp, parentInp, edgesInp, hInp, gapInp, posSel, dirSel], () => {
        const h = evalNumExpr(hInp, 'mm');
        const g = evalNumExpr(gapInp, 'mm');
        if (h === null || g === null) return null;
        const p: ParamBagJson = {
          parentFlangeId: pvInt(Number(parentInp.value) || 0),
          edgeIndices: pvObjList(parseEdgeIndexList(edgesInp.value)),
          heightMm: pvLen(h, hInp.value.trim()),
          gapDistanceMm: pvLen(g, gapInp.value.trim()),
          flangePosition: pvStr(posSel.value),
          direction: pvStr(dirSel.value),
        };
        attachPartIdParam(p, partInp.value);
        return { params: p };
      }, closeCard, partInp, edgesInp);
  }

  if (cardId === 'sheet.jog' || cardId === 'sheet.sketched_bend') {
    const isJog = cardId === 'sheet.jog';
    store.fsm.activateTool(cardId, mask, `Configure ${isJog ? 'Jog' : 'Sketched Bend'} line & angle.`);
    const flangeInp = createCardTextInput('0', 'sm-bend-host');
    const xInp = createCardTextInput('50 mm', 'sm-bend-linex');
    const spanInp = createCardTextInput('60 mm', 'sm-bend-span');
    const offInp = createCardTextInput('12 mm', 'sm-jog-offset');
    const angInp = createCardTextInput(isJog ? '90 deg' : '45 deg', 'sm-bend-angle');
    const dirSel = makeSelect(['Up', 'Down'], 'Up', 'sm-bend-dir');
    const dimSel = makeSelect(['OutsideOffset', 'InsideOffset', 'OverallDimension'], 'OutsideOffset', 'sm-jog-dimmode');
    const fixChk = makeCheckbox(true, 'sm-jog-fixproj');
    appendCardField(bodyEl, 'Sheet Part', partInp);
    appendCardField(bodyEl, 'Host Flange ID', flangeInp);
    appendCardField(bodyEl, 'Bend Line X Local (mm)', xInp);
    appendCardField(bodyEl, 'Line Span Y (mm)', spanInp);
    if (isJog) appendCardField(bodyEl, 'Jog Offset Height (mm)', offInp);
    appendCardField(bodyEl, 'Bend Angle (deg)', angInp);
    appendCardField(bodyEl, 'Direction', dirSel);
    if (isJog) {
      appendCardField(bodyEl, 'Offset Dimension Mode', dimSel);
      appendCardField(bodyEl, 'Fix Projected Length', fixChk);
    }
    bodyEl.appendChild(banner);
    const ctrls = isJog ? [partInp, flangeInp, xInp, spanInp, offInp, angInp, dirSel, dimSel, fixChk]
      : [partInp, flangeInp, xInp, spanInp, angInp, dirSel];
    return wireSheetCardLoop(store, isJog ? 'sheet.jog' : 'sheet.sketched_bend', isJog ? 'Jog' : 'SketchedBend',
      banner, ctrls, () => {
        const x = evalNumExpr(xInp, 'mm'), sp = evalNumExpr(spanInp, 'mm'), ang = evalNumExpr(angInp, 'deg');
        const off = isJog ? evalNumExpr(offInp, 'mm') : 0;
        if (x === null || sp === null || ang === null || off === null) return null;
        const p: ParamBagJson = {
          hostFlangeId: pvInt(Number(flangeInp.value) || 0),
          [isJog ? 'jogLineXLocalMm' : 'bendLineXLocalMm']: pvLen(x),
          lineSpanMm: pvLen(sp),
          angleDeg: pvAng(ang),
          direction: pvStr(dirSel.value),
        };
        if (isJog) {
          p.offsetHeightMm = pvLen(off);
          p.dimensionMode = pvStr(dimSel.value);
          p.fixProjectedLength = pvBool(fixChk.checked);
        }
        attachPartIdParam(p, partInp.value);
        return { params: p };
      }, closeCard, partInp);
  }

  if (cardId === 'sheet.normal_cut') {
    store.fsm.activateTool(cardId, mask, 'Configure Normal Cut opening on sheet flange.');
    const flangeInp = createCardTextInput('0', 'sm-cut-flange');
    const kindSel = makeSelect(['Circle', 'Slot', 'Polygon'], 'Circle', 'sm-cut-kind');
    const cxInp = createCardTextInput('60 mm', 'sm-cut-cx');
    const cyInp = createCardTextInput('35 mm', 'sm-cut-cy');
    const radInp = createCardTextInput('6 mm', 'sm-cut-radius');
    const lenInp = createCardTextInput('14 mm', 'sm-cut-length');
    const widInp = createCardTextInput('8 mm', 'sm-cut-width');
    appendCardField(bodyEl, 'Sheet Part', partInp);
    appendCardField(bodyEl, 'Host Flange ID', flangeInp);
    appendCardField(bodyEl, 'Opening Kind', kindSel);
    appendCardField(bodyEl, 'Center X (mm)', cxInp);
    appendCardField(bodyEl, 'Center Y (mm)', cyInp);
    appendCardField(bodyEl, 'Circle Radius (mm)', radInp);
    appendCardField(bodyEl, 'Length / Width (mm)', lenInp);
    appendCardField(bodyEl, 'Slot / Rect Width (mm)', widInp);
    bodyEl.appendChild(banner);
    return wireSheetCardLoop(store, 'sheet.normal_cut', 'NormalCut', banner,
      [partInp, flangeInp, kindSel, cxInp, cyInp, radInp, lenInp, widInp], () => {
        const cx = evalNumExpr(cxInp, 'mm'), cy = evalNumExpr(cyInp, 'mm');
        const r = evalNumExpr(radInp, 'mm'), l = evalNumExpr(lenInp, 'mm'), w = evalNumExpr(widInp, 'mm');
        if (cx === null || cy === null || r === null || l === null || w === null) return null;
        const p: ParamBagJson = {
          hostFlangeId: pvInt(Number(flangeInp.value) || 0),
          targetBendId: pvInt(-1),
          centerX: pvLen(cx), centerY: pvLen(cy), radiusMm: pvLen(r), lengthMm: pvLen(l), widthMm: pvLen(w),
          isCircle: pvBool(kindSel.value === 'Circle'),
          isSlot: pvBool(kindSel.value === 'Slot'),
        };
        attachPartIdParam(p, partInp.value);
        return { params: p };
      }, closeCard, partInp);
  }

  if (cardId === 'sheet.bend_notch' || cardId === 'sheet.laser_etch') {
    const isEtch = cardId === 'sheet.laser_etch';
    store.fsm.activateTool(cardId, mask, isEtch ? 'Configure Laser Etch marking on sheet flange.' : 'Configure Bend Relief Notch.');
    const aInp = createCardTextInput(isEtch ? '0' : '-1', isEtch ? 'sm-etch-flange' : 'sm-notch-bendid');
    const bInp = createCardTextInput(isEtch ? 'BRK-01' : '3 mm', isEtch ? 'sm-etch-text' : 'sm-notch-width');
    const cInp = createCardTextInput(isEtch ? '22 mm' : '2 mm', isEtch ? 'sm-etch-x' : 'sm-notch-depth');
    const dInp = createCardTextInput('30 mm', 'sm-etch-y');
    const hInp = createCardTextInput('6 mm', 'sm-etch-height');
    const nSel = makeSelect(['Triangular', 'Circular', 'Rectangular'], 'Circular', 'sm-notch-type');
    appendCardField(bodyEl, 'Sheet Part', partInp);
    appendCardField(bodyEl, isEtch ? 'Host Flange ID' : 'Bend ID (-1 = All Bends)', aInp);
    if (isEtch) {
      appendCardField(bodyEl, 'Laser Etch Text', bInp);
      appendCardField(bodyEl, 'Origin X (mm)', cInp);
      appendCardField(bodyEl, 'Origin Y (mm)', dInp);
      appendCardField(bodyEl, 'Text Height (mm)', hInp);
    } else {
      appendCardField(bodyEl, 'Notch Shape', nSel);
      appendCardField(bodyEl, 'Notch Width (mm)', bInp);
      appendCardField(bodyEl, 'Notch Depth (mm)', cInp);
    }
    bodyEl.appendChild(banner);
    const ctrls = isEtch ? [partInp, aInp, bInp, cInp, dInp, hInp] : [partInp, aInp, nSel, bInp, cInp];
    return wireSheetCardLoop(store, isEtch ? 'sheet.laser_etch' : 'sheet.bend_notch',
      isEtch ? 'LaserEtch' : 'BendNotch', banner, ctrls, () => {
        if (isEtch) {
          const ox = evalNumExpr(cInp, 'mm'), oy = evalNumExpr(dInp, 'mm'), th = evalNumExpr(hInp, 'mm');
          if (ox === null || oy === null || th === null || !bInp.value.trim()) return null;
          const p: ParamBagJson = {
            hostFlangeId: pvInt(Number(aInp.value) || 0),
            text: pvStr(bInp.value.trim()),
            originX: pvLen(ox), originY: pvLen(oy), textHeightMm: pvLen(th),
          };
          attachPartIdParam(p, partInp.value);
          return { params: p };
        }
        const w = evalNumExpr(bInp, 'mm'), d = evalNumExpr(cInp, 'mm');
        const rawBid = aInp.value.trim();
        const bid = rawBid === '' ? -1 : Number(rawBid);
        const bidValid = Number.isInteger(bid) && bid >= -1;
        aInp.classList.toggle('invalid', !bidValid);
        if (w === null || d === null || w <= 0 || d <= 0 || !bidValid) return null;
        const p: ParamBagJson = {
          bendId: pvInt(bid),
          notchType: pvStr(nSel.value),
          widthMm: pvLen(w), depthMm: pvLen(d),
        };
        attachPartIdParam(p, partInp.value);
        return { params: p };
      }, closeCard, partInp);
  }

  if (cardId === 'sheet.closed_corner' || cardId === 'sheet.break_corner' || cardId === 'sheet.corner_relief') {
    store.fsm.activateTool(cardId, mask, 'Configure sheet metal corner treatment.');
    const fAInp = createCardTextInput(cardId === 'sheet.break_corner' ? '0' : '1', 'sm-corner-fa');
    const fBInp = createCardTextInput('2', 'sm-corner-fb');
    const distInp = createCardTextInput(cardId === 'sheet.break_corner' ? '5 mm' : cardId === 'sheet.corner_relief' ? '4.5 mm' : '0.5 mm', 'sm-corner-size');
    const depthInp = createCardTextInput('4.5 mm', 'sm-corner-depth');
    const modeSel = cardId === 'sheet.closed_corner'
      ? makeSelect(['Butt', 'Overlap', 'Underlap', 'Welded'], 'Butt', 'sm-corner-mode')
      : makeSelect(['BendBulgeRelief', 'Circular', 'Rectangular', 'Obround'], 'BendBulgeRelief', 'sm-relief-kind');
    const filletChk = makeCheckbox(false, 'sm-break-fillet');
    appendCardField(bodyEl, 'Sheet Part', partInp);
    appendCardField(bodyEl, cardId === 'sheet.break_corner' ? 'Flange ID' : 'Flange A ID', fAInp);
    if (cardId !== 'sheet.break_corner') appendCardField(bodyEl, 'Flange B ID', fBInp);
    if (cardId !== 'sheet.break_corner') appendCardField(bodyEl, cardId === 'sheet.closed_corner' ? 'Corner Mode' : 'Relief Kind', modeSel);
    appendCardField(bodyEl, cardId === 'sheet.break_corner' ? 'Chamfer / Fillet Size (mm)' : cardId === 'sheet.closed_corner' ? 'Gap / Weld Radius (mm)' : 'Diameter / Width (mm)', distInp);
    if (cardId === 'sheet.corner_relief') appendCardField(bodyEl, 'Relief Depth (mm)', depthInp);
    if (cardId === 'sheet.break_corner') appendCardField(bodyEl, 'Fillet (unchecked = Chamfer)', filletChk);
    bodyEl.appendChild(banner);
    const ctrls = [partInp, fAInp, fBInp, distInp, depthInp, modeSel, filletChk];
    const baseOp = cardId as SheetMetalDomainOpId;
    return wireSheetCardLoop(store, baseOp, cardId.replace('sheet.', ''), banner, ctrls, () => {
      const sz = evalNumExpr(distInp, 'mm');
      const dp = cardId === 'sheet.corner_relief' ? evalNumExpr(depthInp, 'mm') : 0;
      if (sz === null || dp === null) return null;
      const p: ParamBagJson = {};
      attachPartIdParam(p, partInp.value);
      if (cardId === 'sheet.break_corner') {
        p.flangeId = pvInt(Number(fAInp.value) || 0);
        p.distanceMm = pvLen(sz);
        p.isFillet = pvBool(filletChk.checked);
        return { params: p };
      }
      p.flangeAId = pvInt(Number(fAInp.value) || 1);
      p.flangeBId = pvInt(Number(fBInp.value) || 2);
      if (cardId === 'sheet.closed_corner') {
        if (modeSel.value === 'Welded') {
          p.weldRadiusMm = pvLen(Math.max(0.5, sz));
          p.stopAtBend = pvBool(true);
          return { params: p, opOverride: 'sheet.welded_corner' };
        }
        p.mode = pvStr(modeSel.value);
        p.gapDistanceMm = pvLen(sz);
        p.overlapRatio = pvLen(1.0);
        return { params: p };
      }
      p.kind = pvStr(modeSel.value);
      p.diameterOrWidthMm = pvLen(sz);
      p.depthMm = pvLen(dp);
      return { params: p };
    }, closeCard, partInp);
  }

  return null;
}
