// apps/web-lite/src/ui/DomainSurfacePowerShellCard.ts
// Diagnostic Thicken & Power Shell 5.0 Card (Variable-t Region #1/#2, Open Faces, Auto-Relief, Live Check) (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  executeSurfaceDomainOp,
  parseIntListStrict,
  parseIntNumberPairsText,
  parseSurfaceFeatureId,
  pvBool,
  pvLen,
  pvObjList,
  pvStr,
  querySurfacePowerShellCheck,
  querySurfaceThickenCheck,
} from '../tools/SurfaceSubDTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendFields, evalNumExpr, makeCheckbox, makeSelect, setBanner } from './DomainSheetMetalAdvCards';
import { createCardTextInput } from './DomainTubeCardBody';
import {
  attachSurfaceFeatureId,
  defaultSurfaceFeatureStr,
  makeActionBtn,
  makeSurfBanner,
  pickSurfaceFeatureFromScene,
  SURFACE_PICK_MASK,
  wireSurfaceCardLoop,
} from './SurfaceCardHelpers';

export function mountSurfacePowerShellCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void,
  initialCageSel: SubDCageSelectionState
): DomainCardControllerHandle | null {
  if (cardId !== 'surface.thicken' && cardId !== 'surface.subd_thicken' && cardId !== 'surface.subd_power_shell') {
    return null;
  }

  store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Thicken Sub-D into Solid or run Power Shell 5.0 (Variable-t & Open Faces).');
  const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-thk-fid');
  const psChk = makeCheckbox(cardId === 'surface.subd_power_shell', 'chk-surf-powershell-mode');
  const tInp = createCardTextInput('2.5 mm', 'surf-thk-val');
  const inChk = makeCheckbox(true, 'surf-thk-inward');
  const rimSel = makeSelect(['SoftBevel', 'Rounded', 'Flat'], 'SoftBevel', 'surf-thk-rim');
  const presetSel = makeSelect(['Normal', 'Fast', 'High', 'OneToOne'], 'Normal', 'surf-thk-preset');
  const openShellChk = makeCheckbox(false, 'surf-thk-keep-open');
  const reg1Inp = createCardTextInput('3.5 mm', 'input-surf-ps-reg1-t');
  const reg2Inp = createCardTextInput('1.8 mm', 'input-surf-ps-reg2-t');
  const faceRegInp = createCardTextInput('', 'input-surf-ps-face-regions');
  const openFacesInp = createCardTextInput(initialCageSel.faces.join(', '), 'input-surf-ps-open-faces');
  const slopeInp = createCardTextInput('0.50 mm', 'input-surf-ps-slope');
  const reliefChk = makeCheckbox(true, 'chk-surf-ps-relief');

  const psWrap = document.createElement('div');
  psWrap.className = 'tc-surf-sub-group';
  appendFields(psWrap, [
    ['Region #1 Thickness (mm)', reg1Inp],
    ['Region #2 Thickness (mm)', reg2Inp],
    ['Face Regions Map (e.g. 0:1, 1:1)', faceRegInp],
    ['Open / Pierced Faces (e.g. 6)', openFacesInp],
    ['Max Transition Slope (mm/edge)', slopeInp],
    ['Auto-Relief (Pinch Guard)', reliefChk],
  ]);

  const diagBox = document.createElement('div');
  diagBox.className = 'tc-surf-diag-box';
  diagBox.setAttribute('data-testid', 'surf-ps-diag-readout');
  diagBox.textContent = 'Run "Apply & Check" or "🔍 Check Shell" to inspect min/mean/max T, OuterSkin drift & clamp warnings.';
  const banner = makeSurfBanner('Diagnostic Thicken / Power Shell 5.0 — preserves Class-A OuterSkin <= 0.02 mm.');

  const syncVis = () => {
    psWrap.style.display = psChk.checked ? 'flex' : 'none';
    openShellChk.disabled = psChk.checked;
  };

  const buildShellParams = (): {
    params: ParamBagJson;
    opOverride: 'surface.subd_thicken' | 'surface.subd_power_shell';
  } | null => {
    const t = evalNumExpr(tInp, 'mm');
    if (!t || t <= 0) return null;
    const params: ParamBagJson = {
      thicknessMm: pvLen(t, tInp.value.trim()),
      inward: pvBool(inChk.checked),
      rimProfile: pvStr(rimSel.value),
      preset: pvStr(presetSel.value),
    };
    attachSurfaceFeatureId(params, fidInp.value);
    if (!psChk.checked) {
      params.keepOpenShell = pvBool(openShellChk.checked);
      params.enabled = pvBool(!openShellChk.checked);
      return { params, opOverride: 'surface.subd_thicken' };
    }
    const r1 = evalNumExpr(reg1Inp, 'mm');
    const r2 = evalNumExpr(reg2Inp, 'mm');
    const sl = evalNumExpr(slopeInp, 'mm');
    if (!r1 || !r2 || !sl || r1 <= 0 || r2 <= 0 || sl <= 0) return null;
    params.enabled = pvBool(true);
    params.regionThicknessJson = pvStr(JSON.stringify([[1, r1], [2, r2]]));
    const frPairs = parseIntNumberPairsText(faceRegInp.value);
    if (frPairs.length > 0) params.faceRegionsJson = pvStr(JSON.stringify(frPairs));
    const openF = parseIntListStrict(openFacesInp.value);
    if (openF.length > 0) params.openFaceIndices = pvObjList(openF);
    params.maxTransitionSlopeMmPerEdge = pvLen(sl);
    params.enableLocalPinchRelief = pvBool(reliefChk.checked);
    return { params, opOverride: 'surface.subd_power_shell' };
  };

  const runDiagCheck = async () => {
    const fid = parseSurfaceFeatureId(fidInp.value);
    if (psChk.checked) {
      const res = await querySurfacePowerShellCheck(store, fid);
      const f = res.result?.features[res.result.features.length - 1];
      if (!res.result || !f) {
        diagBox.textContent = `⚠ ${res.error ?? 'Power Shell check failed.'}`;
        return;
      }
      const clampTag = f.warnClamped ? ' · ⚠ WARN_THICKEN_CLAMPED' : ' · 0 Clamp ✓';
      diagBox.textContent = `T: ${f.minMeasuredThicknessMm.toFixed(2)}/${f.meanMeasuredThicknessMm.toFixed(2)}/${f.maxMeasuredThicknessMm.toFixed(2)} mm · Drift: ${f.maxOuterSkinDriftMm.toFixed(4)} mm · Pierced: ${f.piercedFaceCount} · Relief: ${f.relievedVertexCount}${clampTag}`;
    } else {
      const res = await querySurfaceThickenCheck(store, {
        featureId: fid,
        thicknessMm: evalNumExpr(tInp, 'mm') ?? 2.5,
        inward: inChk.checked,
      });
      if (!res.ok || !res.result) {
        diagBox.textContent = `⚠ ${res.error ?? 'Thicken check failed.'}`;
        return;
      }
      const r = res.result;
      diagBox.textContent = `T: ${r.minMeasuredThicknessMm.toFixed(2)}/${r.meanMeasuredThicknessMm.toFixed(2)}/${r.maxMeasuredThicknessMm.toFixed(2)} mm · ${r.warnClamped ? `⚠ ${r.diagnosticCode} (${r.clampedVertexCount}v)` : '0 Clamp ✓'}`;
    }
  };

  let bumpPreview = () => {};
  const actRow = document.createElement('div');
  actRow.className = 'tc-surf-inline-row';
  actRow.append(
    makeActionBtn('✓ Apply & Check', 'btn-surf-ps-apply-check', async () => {
      const built = buildShellParams();
      if (!built) {
        setBanner(banner, false, 'Check thickness / Power Shell fields.');
        return;
      }
      bumpPreview();
      const res = await executeSurfaceDomainOp(
        store,
        built.opOverride,
        psChk.checked ? 'PowerShell5' : 'SubDThicken',
        built.params,
        false
      );
      setBanner(banner, res.ok, res.ok ? 'Shell applied — diagnostic metrics updated.' : res.error ?? 'Apply failed.');
      if (res.ok) await runDiagCheck();
    }, true),
    makeActionBtn('🔍 Check Shell', 'btn-surf-ps-check', () => void runDiagCheck())
  );

  appendFields(bodyEl, [
    ['Target Surface ID', fidInp],
    ['Enable Power Shell 5.0 (Variable-t)', psChk],
    ['Base Wall Thickness T (mm)', tInp],
    ['Offset Inward (Keep Class-A Outer)', inChk],
    ['Rim Profile', rimSel],
    ['B-Rep Pack Preset', presetSel],
    ['Keep Open Surface Shell', openShellChk],
  ]);
  bodyEl.append(psWrap, actRow, diagBox, banner);

  const handle = wireSurfaceCardLoop({
    store,
    opId: 'surface.subd_thicken',
    opName: () => (psChk.checked ? 'PowerShell5' : 'SubDThicken'),
    banner,
    inputs: [fidInp, psChk, tInp, inChk, rimSel, presetSel, openShellChk, reg1Inp, reg2Inp, faceRegInp, openFacesInp, slopeInp, reliefChk],
    onSyncVisibility: syncVis,
    onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
    buildParams: buildShellParams,
    closeCard,
  });
  bumpPreview = handle.bumpPreviewGen;
  return handle;
}
