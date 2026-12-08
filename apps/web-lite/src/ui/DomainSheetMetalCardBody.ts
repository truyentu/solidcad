// apps/web-lite/src/ui/DomainSheetMetalCardBody.ts
// Primary Sheet Metal Floating Command Cards (Shop Rule, Base Flange, Edge Flange, Hem, Tab & Slot,
// Convert Solid w/ atomic suppress, Unfold STEP pure-RAM) + delegate to Advanced Cards (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  arrayBufferToBase64Ram,
  executeConvertSolidToSheet,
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
  pvVec3List,
} from '../tools/SheetMetalTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import {
  appendFields,
  attachPartIdParam,
  defaultSmHandle,
  defaultSolidHandle,
  evalNumExpr,
  makeBanner,
  makeCheckbox,
  makeSelect,
  mountSheetMetalAdvCardBody,
  pickSheetTargetIntoInputs,
  setBanner,
  wireSheetCardLoop,
} from './DomainSheetMetalAdvCards';
import { appendCardField, createCardTextInput } from './DomainTubeCardBody';

export function mountSheetMetalCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void
): DomainCardControllerHandle | null {
  if (!cardId.startsWith('sheet.')) return null;

  const mask = SelectionCategoryMask.SolidEdge | SelectionCategoryMask.SolidBody | SelectionCategoryMask.AnyFace;
  const rules = store.catalogs.value?.sheetMetalRules ?? [];
  const ruleIds = rules.length > 0 ? rules.map((r) => r.id) : ['SS400-2.0-V16'];
  const defaultRuleId = ruleIds.includes('SS400-2.0-V16') ? 'SS400-2.0-V16' : (ruleIds[0] ?? 'SS400-2.0-V16');

  // 1. Shop Sheet-Metal Rule
  if (cardId === 'sheet.set_rule') {
    store.fsm.activateTool(cardId, mask, 'Select Vietnamese workshop Sheet-Metal Rule preset or customize T/R/V-Die/K.');
    const r0 = rules.find((r) => r.id === defaultRuleId) ?? rules[0];
    const ruleSel = makeSelect(ruleIds, r0?.id ?? defaultRuleId, 'sm-rule-select');
    const thkInp = createCardTextInput(String(r0?.thicknessMm ?? 2.0), 'sm-rule-thickness');
    const radInp = createCardTextInput(String(r0?.insideRadiusMm ?? 2.0), 'sm-rule-radius');
    const vdInp = createCardTextInput(String(r0?.vDieWidthMm ?? 16.0), 'sm-rule-vdie');
    const kInp = createCardTextInput(String(r0?.kFactor ?? 0.42), 'sm-rule-kfactor');
    const partInp = createCardTextInput('', 'sm-rule-part');
    const keepChk = makeCheckbox(true, 'sm-rule-keep-overrides');
    const banner = makeBanner(r0 ? `${r0.displayName} (${r0.materialName})` : 'Configure workshop sheet rule.');

    ruleSel.onchange = () => {
      const hit = rules.find((r) => r.id === ruleSel.value);
      if (!hit) return;
      thkInp.value = String(hit.thicknessMm);
      radInp.value = String(hit.insideRadiusMm);
      vdInp.value = String(hit.vDieWidthMm);
      kInp.value = String(hit.kFactor);
      setBanner(banner, true, `${hit.displayName} — T=${hit.thicknessMm} mm, V=${hit.vDieWidthMm} mm, K=${hit.kFactor}`);
    };
    appendFields(bodyEl, [
      ['Shop Rule Preset', ruleSel],
      ['Thickness T (mm)', thkInp],
      ['Inside Radius R (mm)', radInp],
      ['V-Die Width (mm)', vdInp],
      ['K-Factor', kInp],
      ['Apply to Part (optional, e.g. SM1)', partInp],
      ['Keep Local Bend Overrides', keepChk],
    ]);
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p) => { pickSheetTargetIntoInputs(p, partInp); },
      commit: async () => {
        const t = evalNumExpr(thkInp, 'mm'), r = evalNumExpr(radInp, 'mm'), v = evalNumExpr(vdInp, 'mm');
        const k = Number(kInp.value);
        if (t === null || r === null || v === null || t <= 0 || r <= 0 || v <= 0 || !Number.isFinite(k) || k <= 0 || k >= 1) {
          setBanner(banner, false, 'Check T, R, V-Die (> 0) and K-Factor (0 < K < 1).');
          return false;
        }
        const params: ParamBagJson = {
          ruleId: pvStr(ruleSel.value), thicknessMm: pvLen(t), insideRadiusMm: pvLen(r),
          vDieWidthMm: pvLen(v), kFactor: pvLen(k), keepLocalOverrides: pvBool(keepChk.checked),
        };
        attachPartIdParam(params, partInp.value);
        const res = await executeSheetDomainOp(store, 'sheet.set_rule', ruleSel.value, params, false);
        if (!res.ok) { setBanner(banner, false, res.error ?? 'Failed to apply shop rule.'); return false; }
        closeCard();
        return true;
      },
      cancel: async () => {},
    };
  }

  // 2. Base Flange / Tab
  if (cardId === 'sheet.base_flange') {
    store.fsm.activateTool(cardId, mask, 'Configure Base Flange dimensions or open contour.');
    const nameInp = createCardTextInput('SheetBracket', 'sm-base-name');
    const ruleSel = makeSelect(ruleIds, defaultRuleId, 'sm-base-rule');
    const wInp = createCardTextInput('120 mm', 'sm-base-width');
    const hInp = createCardTextInput('70 mm', 'sm-base-height');
    const openChk = makeCheckbox(false, 'sm-base-open');
    const depthInp = createCardTextInput('80 mm', 'sm-base-depth');
    const polyArea = document.createElement('textarea');
    polyArea.className = 'tc-input';
    polyArea.rows = 3;
    polyArea.value = '0, 30\n0, 0\n80, 0\n80, 30';
    polyArea.setAttribute('data-testid', 'sm-base-polyline');
    const banner = makeBanner('Live Ghost Preview active — press OK (Enter) to create Base Flange.');

    const openWrap = document.createElement('div');
    openWrap.style.cssText = 'display:none;flex-direction:column;gap:6px';
    appendFields(openWrap, [['Extrude Depth (mm)', depthInp], ['Open Polyline (x, y mm / line)', polyArea]]);
    appendFields(bodyEl, [
      ['Part Name', nameInp], ['Shop Rule', ruleSel],
      ['Width (mm)', wInp], ['Height (mm)', hInp], ['Open Contour Profile', openChk],
    ]);
    bodyEl.append(openWrap, banner);
    return wireSheetCardLoop(
      store, 'sheet.base_flange', () => nameInp.value.trim() || 'SheetBracket', banner,
      [nameInp, ruleSel, wInp, hInp, openChk, depthInp, polyArea],
      () => {
        const p: ParamBagJson = { ruleId: pvStr(ruleSel.value), isOpenContour: pvBool(openChk.checked) };
        if (openChk.checked) {
          const d = evalNumExpr(depthInp, 'mm');
          if (d === null || d <= 0) return null;
          const lines = polyArea.value.split('\n').map((ln) => ln.trim()).filter(Boolean);
          const pts: [number, number, number][] = [];
          for (const ln of lines) {
            const c = ln.split(/[,\s]+/).filter(Boolean).map(Number);
            if (c.length < 2 || !Number.isFinite(c[0]) || !Number.isFinite(c[1])) return null;
            pts.push([c[0]!, c[1]!, 0]);
          }
          if (pts.length < 2) return null;
          p.extrudeDepth1Mm = pvLen(d); p.midPlane = pvBool(true); p.openPolyline = pvVec3List(pts);
        } else {
          const w = evalNumExpr(wInp, 'mm'), h = evalNumExpr(hInp, 'mm');
          if (w === null || h === null || w <= 0 || h <= 0) return null;
          p.widthMm = pvLen(w, wInp.value.trim()); p.heightMm = pvLen(h, hInp.value.trim());
        }
        return { params: p };
      },
      closeCard, undefined, undefined, () => { openWrap.style.display = openChk.checked ? 'flex' : 'none'; }
    );
  }

  // 3. Edge Flange
  if (cardId === 'sheet.edge_flange') {
    store.fsm.activateTool(cardId, mask, 'Select sheet edges or enter Edge Indices (0..3) for Edge Flange.');
    const partInp = createCardTextInput(defaultSmHandle(store), 'sm-ef-part');
    const parentInp = createCardTextInput('0', 'sm-ef-parent');
    const edgesInp = createCardTextInput('0, 2', 'sm-ef-edges');
    const lenInp = createCardTextInput('30 mm', 'sm-ef-length');
    const angInp = createCardTextInput('90 deg', 'sm-ef-angle');
    const dirSel = makeSelect(['Up', 'Down'], 'Up', 'sm-ef-dir');
    const posSel = makeSelect(['MaterialInside', 'MaterialOutside', 'BendOutside', 'BendFromVirtualSharp', 'TangentToBend'], 'MaterialInside', 'sm-ef-pos');
    const datSel = makeSelect(['OuterVirtualSharp', 'InnerVirtualSharp', 'TangentBend'], 'OuterVirtualSharp', 'sm-ef-datum');
    const endSel = makeSelect(['Blind', 'UpToStl'], 'Blind', 'sm-ef-endcond');
    const gapInp = createCardTextInput('1.0 mm', 'sm-ef-weldgap');
    const miterChk = makeCheckbox(true, 'sm-ef-automiter');
    const relChk = makeCheckbox(true, 'sm-ef-autorelief');
    const banner = makeBanner('Ghost Preview renders BEND_UP / BEND_DOWN lines live.');

    appendFields(bodyEl, [
      ['Sheet Part', partInp], ['Parent Flange ID', parentInp], ['Edge Indices (comma-sep)', edgesInp],
      ['Flange Length (mm)', lenInp], ['Bend Angle (deg)', angInp], ['Direction', dirSel],
      ['Flange Position', posSel], ['Length Datum', datSel], ['End Condition', endSel],
      ['Weld Gap (UpToStl, mm)', gapInp], ['Auto Miter Corners', miterChk], ['Auto Bend Relief', relChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSheetCardLoop(
      store, 'sheet.edge_flange', 'EdgeFlange', banner,
      [partInp, parentInp, edgesInp, lenInp, angInp, dirSel, posSel, datSel, endSel, gapInp, miterChk, relChk],
      () => {
        const l = evalNumExpr(lenInp, 'mm'), a = evalNumExpr(angInp, 'deg'), g = evalNumExpr(gapInp, 'mm');
        if (l === null || a === null || g === null) return null;
        const p: ParamBagJson = {
          parentFlangeId: pvInt(Number(parentInp.value) || 0),
          edgeIndices: pvObjList(parseEdgeIndexList(edgesInp.value)),
          lengthMm: pvLen(l, lenInp.value.trim()), angleDeg: pvAng(a, angInp.value.trim()),
          direction: pvStr(dirSel.value), flangePosition: pvStr(posSel.value),
          lengthDatum: pvStr(datSel.value), endCondition: pvStr(endSel.value),
          autoMiter: pvBool(miterChk.checked), autoReliefEnabled: pvBool(relChk.checked),
        };
        if (endSel.value === 'UpToStl') p.weldGapMm = pvLen(g);
        attachPartIdParam(p, partInp.value);
        return { params: p };
      },
      closeCard, partInp, edgesInp
    );
  }

  // 4. Hem
  if (cardId === 'sheet.hem') {
    store.fsm.activateTool(cardId, mask, 'Select sheet edge for Hem (Open / Closed / TearDrop / Rolled).');
    const smNodes = store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sheet.part') ?? [];
    const defHandle = defaultSmHandle(store);
    const defPid = parseSheetPartId(defHandle);
    const targetSmNode = (defPid ? smNodes.find((n) => n.id === defPid) : undefined) ?? smNodes[smNodes.length - 1];
    const hasBends = (targetSmNode?.bendCount ?? 0) > 0;
    const partInp = createCardTextInput(defHandle, 'sm-hem-part');
    const parentInp = createCardTextInput(hasBends ? '1' : '0', 'sm-hem-parent');
    const edgesInp = createCardTextInput(hasBends ? '1' : '0', 'sm-hem-edges');
    const typeSel = makeSelect(['Open', 'Closed', 'TearDrop', 'Rolled'], 'Open', 'sm-hem-type');
    const lenInp = createCardTextInput('10 mm', 'sm-hem-length');
    const gapInp = createCardTextInput('1.5 mm', 'sm-hem-gap');
    const angInp = createCardTextInput('180 deg', 'sm-hem-angle');
    const radInp = createCardTextInput('1.5 mm', 'sm-hem-radius');
    const dirSel = makeSelect(['Up', 'Down'], 'Up', 'sm-hem-dir');
    const posSel = makeSelect(['MaterialInside', 'BendOutside'], 'MaterialInside', 'sm-hem-pos');
    const banner = makeBanner('Live Hem preview active.');

    appendFields(bodyEl, [
      ['Sheet Part', partInp], ['Parent Flange ID', parentInp], ['Edge Indices', edgesInp],
      ['Hem Type', typeSel], ['Hem Length (mm)', lenInp], ['Gap (mm)', gapInp],
      ['Angle (deg)', angInp], ['Radius (mm)', radInp], ['Direction', dirSel], ['Position', posSel],
    ]);
    bodyEl.appendChild(banner);
    return wireSheetCardLoop(
      store, 'sheet.hem', 'Hem', banner,
      [partInp, parentInp, edgesInp, typeSel, lenInp, gapInp, angInp, radInp, dirSel, posSel],
      () => {
        const l = evalNumExpr(lenInp, 'mm'), g = evalNumExpr(gapInp, 'mm');
        const a = evalNumExpr(angInp, 'deg'), r = evalNumExpr(radInp, 'mm');
        if (l === null || g === null || a === null || r === null) return null;
        const p: ParamBagJson = {
          parentFlangeId: pvInt(Number(parentInp.value) || 0),
          edgeIndices: pvObjList(parseEdgeIndexList(edgesInp.value)),
          hemType: pvStr(typeSel.value), lengthMm: pvLen(l), gapMm: pvLen(g),
          angleDeg: pvAng(a), radiusMm: pvLen(r),
          direction: pvStr(dirSel.value), flangePosition: pvStr(posSel.value),
        };
        attachPartIdParam(p, partInp.value);
        return { params: p };
      },
      closeCard, partInp, edgesInp
    );
  }

  // 5. Tab & Slot (Sheet-to-Tube or Sheet-to-Sheet)
  if (cardId === 'sheet.tab_and_slot') {
    store.fsm.activateTool(cardId, mask | SelectionCategoryMask.TubeMember, 'Pick Tube (T*) or mating Sheet Part (SM*) receiver.');
    const partInp = createCardTextInput(defaultSmHandle(store), 'sm-ts-part');
    const recvInp = createCardTextInput('T1', 'sm-ts-receiver');
    const flangeInp = createCardTextInput('0', 'sm-ts-flange');
    const edgeInp = createCardTextInput('0', 'sm-ts-edge');
    const countInp = createCardTextInput('3', 'sm-ts-count');
    const lenInp = createCardTextInput('15 mm', 'sm-ts-len');
    const hInp = createCardTextInput('3 mm', 'sm-ts-height');
    const clrInp = createCardTextInput('0.10 mm', 'sm-ts-clr');
    const insetInp = createCardTextInput('10 mm', 'sm-ts-inset');
    const banner = makeBanner('Receiver starting with T* cuts Tube slots; SM* cuts mating Sheet slots.');

    appendFields(bodyEl, [
      ['Tab Sheet Part', partInp], ['Receiver (T1 or SM2)', recvInp], ['Tab Flange ID', flangeInp],
      ['Tab Edge Index', edgeInp], ['Tab Count', countInp], ['Tab Length (mm)', lenInp],
      ['Tab Height (mm)', hInp], ['Slot Clearance (mm)', clrInp], ['End Insets (mm)', insetInp],
    ]);
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p: PickedSceneEntity) => {
        const own = (p.ownerHandle ?? p.handle.split('.')[0] ?? '').toUpperCase();
        if (own.startsWith('T') || (own.startsWith('SM') && own !== partInp.value.trim().toUpperCase())) recvInp.value = own;
      },
      commit: async () => {
        const tl = evalNumExpr(lenInp, 'mm'), th = evalNumExpr(hInp, 'mm');
        const clr = evalNumExpr(clrInp, 'mm'), ins = evalNumExpr(insetInp, 'mm');
        const cnt = Math.trunc(Number(countInp.value));
        const recv = recvInp.value.trim().toUpperCase();
        if (tl === null || th === null || clr === null || ins === null || !Number.isFinite(cnt) || cnt < 1 || !recv) {
          setBanner(banner, false, 'Enter valid tab dimensions & receiver handle.');
          return false;
        }
        const p: ParamBagJson = {
          tabFlangeId: pvInt(Number(flangeInp.value) || 0), tabEdgeIndex: pvInt(Number(edgeInp.value) || 0),
          instanceCount: pvInt(cnt), startOffsetMm: pvLen(ins), endOffsetMm: pvLen(ins),
          tabLengthMm: pvLen(tl), tabHeightMm: pvLen(th), slotClearanceMm: pvLen(clr),
        };
        attachPartIdParam(p, partInp.value);
        if (recv.startsWith('T')) p.targetTubeMemberId = pvObjRef(recv);
        else { p.slotPartId = pvObjRef(parseSheetPartId(recv) ?? recv); p.slotHostFlangeId = pvInt(0); }
        const res = await executeSheetDomainOp(store, 'sheet.tab_and_slot', 'SheetTabAndSlot', p, false);
        if (!res.ok) { setBanner(banner, false, res.error ?? 'Tab & Slot failed.'); return false; }
        closeCard();
        return true;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  // 6. Convert Solid to Sheet Metal (atomic SetSuppressedOp when keepOriginalBody === false)
  if (cardId === 'sheet.convert_solid') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.SolidBody | SelectionCategoryMask.AnyFace, 'Select Solid Body (B*) to shell & rip into Sheet Metal.');
    const bodyInp = createCardTextInput(defaultSolidHandle(store), 'sm-conv-body');
    const nameInp = createCardTextInput('ConvertedSheet', 'sm-conv-name');
    const thkInp = createCardTextInput('2.0 mm', 'sm-conv-thickness');
    const radInp = createCardTextInput('2.0 mm', 'sm-conv-radius');
    const ripInp = createCardTextInput('0.5 mm', 'sm-conv-ripgap');
    const faceInp = createCardTextInput('-1', 'sm-conv-fixedface');
    const keepChk = makeCheckbox(true, 'sm-conv-keep');
    const banner = makeBanner('Uncheck "Keep Original Solid" to suppress source B* in 1 undoable transaction.');

    appendFields(bodyEl, [
      ['Source Solid Body (B*)', bodyInp], ['Sheet Part Name', nameInp], ['Thickness (mm)', thkInp],
      ['Inside Radius (mm)', radInp], ['Rip Corner Gap (mm)', ripInp],
      ['Fixed Face Index (-1=auto)', faceInp], ['Keep Original Solid Body', keepChk],
    ]);
    bodyEl.appendChild(banner);

    const buildSpec = () => {
      const t = evalNumExpr(thkInp, 'mm'), r = evalNumExpr(radInp, 'mm'), g = evalNumExpr(ripInp, 'mm');
      if (t === null || r === null || g === null || t <= 0 || r <= 0 || g < 0) return null;
      const fi = Math.trunc(Number(faceInp.value));
      return {
        bodyId: bodyInp.value.trim() || 'B1', name: nameInp.value.trim() || 'ConvertedSheet',
        thicknessMm: t, insideRadiusMm: r, ripGapMm: g,
        fixedFaceIndex: Number.isInteger(fi) && fi >= 0 ? fi : undefined, keepOriginalBody: keepChk.checked,
      };
    };
    let disposed = false;
    let previewGen = 0;
    const preview = async () => {
      if (disposed) return;
      const myGen = ++previewGen;
      const spec = buildSpec();
      if (!spec) { setBanner(banner, false, 'Check T (>0), R (>0) and Rip Gap (>=0).'); return; }
      const res = await executeConvertSolidToSheet(store, spec, true);
      if (disposed || myGen !== previewGen) return;
      setBanner(banner, res.ok, res.ok ? 'Ghost Preview OK — Enter to Commit.' : res.error ?? 'Convert Solid preview failed.');
    };
    for (const el of [bodyInp, nameInp, thkInp, radInp, ripInp, faceInp, keepChk]) {
      if (el.type === 'checkbox') el.onchange = () => void preview();
      else el.oninput = () => void preview();
    }
    void preview();
    return {
      onScenePick: (p) => {
        const own = p.ownerHandle ?? p.handle.split('.')[0] ?? '';
        if (/^B\d+$/i.test(own)) { bodyInp.value = own.toUpperCase(); void preview(); }
      },
      commit: async () => {
        const spec = buildSpec();
        if (!spec) return false;
        previewGen++;
        const res = await executeConvertSolidToSheet(store, spec, false);
        if (!res.ok) { setBanner(banner, false, res.error ?? 'Convert Solid failed.'); return false; }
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

  // 7. Unfold STEP (Pure RAM via bodyId or <input type="file" accept=".step,.stp"> -> stepBase64)
  if (cardId === 'sheet.unfold_step') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.SolidBody | SelectionCategoryMask.AnyFace, 'Unfold an active Body (B*) or upload a .step/.stp file in pure RAM.');
    const modeSel = makeSelect(['Existing Solid Body (B*)', 'Upload .step / .stp (RAM)'], 'Existing Solid Body (B*)', 'sm-unfold-mode');
    const bodyInp = createCardTextInput(defaultSolidHandle(store), 'sm-unfold-body');
    const nameInp = createCardTextInput('UnfoldedStepPart', 'sm-unfold-name');
    const tolInp = createCardTextInput('0.05 mm', 'sm-unfold-tol');
    const fileInp = document.createElement('input');
    fileInp.type = 'file';
    fileInp.accept = '.step,.stp';
    fileInp.className = 'tc-input';
    fileInp.setAttribute('data-testid', 'sm-unfold-file');
    const banner = makeBanner('0 host disk writes — STEP bytes decode directly inside WASM RAM.');
    let loadedStepBase64 = '';

    const bodyRowWrap = document.createElement('div');
    appendCardField(bodyRowWrap, 'Active Solid Body (B*)', bodyInp);
    const fileRowWrap = document.createElement('div');
    fileRowWrap.style.display = 'none';
    appendCardField(fileRowWrap, 'STEP File (.step / .stp in RAM)', fileInp);
    modeSel.onchange = () => {
      const isFile = modeSel.value.startsWith('Upload');
      bodyRowWrap.style.display = isFile ? 'none' : 'block';
      fileRowWrap.style.display = isFile ? 'block' : 'none';
    };
    fileInp.onchange = async () => {
      const f = fileInp.files?.[0];
      if (!f) { loadedStepBase64 = ''; return; }
      const ab = await f.arrayBuffer();
      loadedStepBase64 = arrayBufferToBase64Ram(ab);
      if (!nameInp.value.trim() || nameInp.value === 'UnfoldedStepPart') {
        nameInp.value = f.name.replace(/\.(step|stp)$/i, '') || 'UnfoldedStepPart';
      }
      setBanner(banner, true, `Loaded '${f.name}' (${(ab.byteLength / 1024).toFixed(1)} KiB in RAM) — click OK.`);
    };
    appendCardField(bodyEl, 'Input Source', modeSel);
    bodyEl.append(bodyRowWrap, fileRowWrap);
    appendFields(bodyEl, [['Recognized Part Name', nameInp], ['Thickness Tolerance (mm)', tolInp]]);
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p) => {
        const own = p.ownerHandle ?? p.handle.split('.')[0] ?? '';
        if (/^B\d+$/i.test(own)) bodyInp.value = own.toUpperCase();
      },
      commit: async () => {
        const tol = evalNumExpr(tolInp, 'mm');
        if (tol === null || tol <= 0) return false;
        const params: ParamBagJson = { thicknessTolMm: pvLen(tol) };
        if (modeSel.value.startsWith('Upload')) {
          if (!loadedStepBase64) { setBanner(banner, false, 'Choose a .step/.stp file first.'); return false; }
          params.stepBase64 = pvStr(loadedStepBase64);
        } else {
          const rawBody = bodyInp.value.trim() || 'B1';
          params.bodyId = pvObjRef(/^\d+$/.test(rawBody) ? `B${rawBody}` : rawBody);
        }
        const res = await executeSheetDomainOp(store, 'sheet.unfold_step', nameInp.value.trim() || 'UnfoldedStepPart', params, false);
        if (!res.ok) { setBanner(banner, false, res.error ?? 'Unfold STEP failed.'); return false; }
        closeCard();
        return true;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  return mountSheetMetalAdvCardBody(cardId, bodyEl, store, closeCard);
}
