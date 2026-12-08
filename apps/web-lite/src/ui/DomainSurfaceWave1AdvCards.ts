// apps/web-lite/src/ui/DomainSurfaceWave1AdvCards.ts
// Wave 1 Clearance/LOD/B-Rep Cards (Keep-Out/WheelArch/PushOut, Shrink Wrap & Multi-Res LOD L0/L1/L2,
// Overbuild & Trim, Split Panels, Fairing Boss) (<= 450 lines).

import type { ParamBagJson, Vec3Tuple } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  executeSurfaceDomainOp,
  parseStrictInt,
  parseStrictNumber,
  parseSurfaceFeatureId,
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvStr,
  pvVec3,
  querySurfaceDeviationMap,
  querySurfaceKeepOutCheck,
  querySurfaceLodInfo,
  resolveFeatureIdForBodyHandle,
} from '../tools/SurfaceSubDTools';
import { computeLodSoftWarning } from '../viewport/SubDCageTopology';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendFields, evalNumExpr, makeCheckbox, makeSelect, setBanner } from './DomainSheetMetalAdvCards';
import { createCardTextInput, parseVec3InputText } from './DomainTubeCardBody';
import {
  attachSurfaceFeatureId,
  defaultSurfaceFeatureStr,
  makeActionBtn,
  makeSurfBanner,
  pickSurfaceFeatureFromScene,
  SURFACE_PICK_MASK,
  wireSurfaceCardLoop,
} from './SurfaceCardHelpers';

export function mountSurfaceWave1AdvCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void,
  _initialCageSel: SubDCageSelectionState
): DomainCardControllerHandle | null {
  // 1. Keep-Out Guard + 4-Wheel Arch Envelopes + Auto Push-Out
  if (
    cardId === 'surface.keepout' ||
    cardId === 'surface.keepout_guard' ||
    cardId === 'surface.wheel_arch_envelopes' ||
    cardId === 'surface.auto_push_out'
  ) {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Configure Keep-Out Guard, 4-Wheel Arch Envelopes, or Auto Push-Out.');
    const initMode =
      cardId === 'surface.wheel_arch_envelopes' ? 'WheelArch4' : cardId === 'surface.auto_push_out' ? 'AutoPushOut' : 'KeepOutGuard';
    const modeSel = makeSelect(['KeepOutGuard', 'WheelArch4', 'AutoPushOut'], initMode, 'surf-ko-mode');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-ko-fid');
    const clrInp = createCardTextInput('15 mm', 'surf-ko-clearance');
    const srcBodiesInp = createCardTextInput('', 'surf-ko-src-ids');
    const tubesChk = makeCheckbox(true, 'surf-ko-tubes');
    const scanChk = makeCheckbox(false, 'surf-ko-scan');
    const replaceChk = makeCheckbox(true, 'surf-ko-replace');
    const tireOdInp = createCardTextInput('680 mm', 'surf-ko-tire-od');
    const tireWInp = createCardTextInput('245 mm', 'surf-ko-tire-w');
    const bumpInp = createCardTextInput('90 mm', 'surf-ko-bump');
    const reboundInp = createCardTextInput('70 mm', 'surf-ko-rebound');
    const steerInp = createCardTextInput('35 deg', 'surf-ko-steer');
    const wbInp = createCardTextInput('2600 mm', 'surf-ko-wheelbase');
    const smoothInp = createCardTextInput('0.15', 'surf-ko-smooth');
    const iterInp = createCardTextInput('12', 'surf-ko-iters');

    const guardWrap = document.createElement('div');
    guardWrap.className = 'tc-surf-sub-group';
    appendFields(guardWrap, [
      ['Min Clearance (mm)', clrInp], ['Obstacle Body/Tube IDs (e.g. B1)', srcBodiesInp],
      ['Include All Tubes', tubesChk], ['Include STL Scan', scanChk], ['Replace Existing Refs', replaceChk],
    ]);
    const archWrap = document.createElement('div');
    archWrap.className = 'tc-surf-sub-group';
    appendFields(archWrap, [
      ['Tire OD (mm)', tireOdInp], ['Tire Width (mm)', tireWInp], ['Bump Travel (mm)', bumpInp],
      ['Rebound (mm)', reboundInp], ['Front Steer (deg)', steerInp], ['Wheelbase (mm)', wbInp],
    ]);
    const pushWrap = document.createElement('div');
    pushWrap.className = 'tc-surf-sub-group';
    appendFields(pushWrap, [['Smooth Weight', smoothInp], ['Max Iterations', iterInp]]);

    const diagBox = document.createElement('div');
    diagBox.className = 'tc-surf-diag-box';
    diagBox.setAttribute('data-testid', 'surf-keepout-diag');
    diagBox.textContent = 'Click "Check Keep-Out" to evaluate c_eff = d_signed - t_inward.';

    const checkRow = document.createElement('div');
    checkRow.className = 'tc-surf-inline-row';
    checkRow.appendChild(
      makeActionBtn('🔍 Check Keep-Out', 'btn-surf-keepout-check', async () => {
        const res = await querySurfaceKeepOutCheck(store, {
          featureId: parseSurfaceFeatureId(fidInp.value),
          minClearanceMm: evalNumExpr(clrInp, 'mm') ?? 15,
        });
        if (!res.ok || !res.result) {
          diagBox.textContent = `⚠ ${res.error ?? 'Check failed'}`;
          return;
        }
        const r = res.result;
        diagBox.textContent = `${r.allClear ? '✓ Clear' : '⚠ Violation'} · Min Clr: ${r.minEffectiveClearanceMm.toFixed(2)} mm · Violating V: ${r.violatingVertexCount}`;
      })
    );
    const banner = makeSurfBanner('Configure Keep-Out / 4-Wheel Arch / Auto Push-Out & press OK.');
    appendFields(bodyEl, [['Operation', modeSel], ['Target Surface ID', fidInp]]);
    bodyEl.append(guardWrap, archWrap, pushWrap, checkRow, diagBox, banner);

    const syncVis = () => {
      guardWrap.style.display = modeSel.value === 'WheelArch4' ? 'none' : 'flex';
      archWrap.style.display = modeSel.value === 'WheelArch4' ? 'flex' : 'none';
      pushWrap.style.display = modeSel.value === 'AutoPushOut' ? 'flex' : 'none';
    };
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.keepout_guard',
      opName: () => `Surface_${modeSel.value}`,
      banner,
      inputs: [modeSel, fidInp, clrInp, srcBodiesInp, tubesChk, scanChk, replaceChk, tireOdInp, tireWInp, bumpInp, reboundInp, steerInp, wbInp, smoothInp, iterInp],
      enableGhost: false,
      onSyncVisibility: syncVis,
      onScenePick: (p) => {
        if (pickSurfaceFeatureFromScene(store, p, fidInp)) return true;
        const h = (p.ownerHandle ?? p.handle.split('.')[0] ?? '').trim();
        if (modeSel.value === 'KeepOutGuard' && /^(?:B|T)\d+$/i.test(h)) {
          const cur = srcBodiesInp.value.split(/[\s,;]+/).map((s) => s.trim()).filter(Boolean);
          if (!cur.includes(h)) cur.push(h);
          srcBodiesInp.value = cur.join(', ');
          return true;
        }
        return false;
      },
      buildParams: () => {
        const params: ParamBagJson = {};
        attachSurfaceFeatureId(params, fidInp.value);
        if (modeSel.value === 'WheelArch4') {
          const od = evalNumExpr(tireOdInp, 'mm'), w = evalNumExpr(tireWInp, 'mm');
          const b = evalNumExpr(bumpInp, 'mm'), r = evalNumExpr(reboundInp, 'mm');
          const st = evalNumExpr(steerInp, 'deg'), wb = evalNumExpr(wbInp, 'mm');
          if (!od || !w || b === null || r === null || st === null || !wb) return null;
          params.tireOdMm = pvLen(od); params.tireWidthMm = pvLen(w); params.bumpMm = pvLen(b);
          params.reboundMm = pvLen(r); params.frontSteerDeg = pvAng(st); params.wheelbaseMm = pvLen(wb);
          return { params, opOverride: 'surface.wheel_arch_envelopes' };
        }
        const clr = evalNumExpr(clrInp, 'mm');
        if (clr === null || clr < 0) return null;
        params.minClearanceMm = pvLen(clr);
        if (modeSel.value === 'AutoPushOut') {
          const sm = parseStrictNumber(smoothInp.value);
          const it = parseStrictInt(iterInp.value);
          if (sm === null || sm < 0 || !it || it < 1) return null;
          params.smoothWeight = pvLen(sm);
          params.maxIterations = pvInt(it);
          return { params, opOverride: 'surface.auto_push_out' };
        }
        const srcIds = srcBodiesInp.value
          .split(/[\s,;]+/)
          .map((tok) => resolveFeatureIdForBodyHandle(store, tok))
          .filter((id): id is number => typeof id === 'number' && id > 0);
        if (srcIds.length > 0) params.sourceObjectIds = pvObjList(srcIds);
        params.replaceExisting = pvBool(replaceChk.checked);
        params.includeAllTubes = pvBool(tubesChk.checked);
        params.includeScan = pvBool(scanChk.checked);
        return { params, opOverride: 'surface.keepout_guard' };
      },
      closeCard,
    });
  }

  // 2. Shrink Wrap & Multi-Res LOD (L0 / L1 / L2 + Bake + Clear + Soft Budget Warning)
  if (cardId === 'surface.shrink_wrap_lod' || cardId === 'surface.shrink_wrap' || cardId === 'surface.subd_multires_lod') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Switch Multi-Res LOD (L0/L1/L2) or Shrink Wrap cage to STL scan.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-lod-fid');
    const levelSel = makeSelect(['L0', 'L1'], 'L0', 'surf-sw-level');
    const iterInp = createCardTextInput('5', 'surf-sw-iters');
    const sampInp = createCardTextInput('3', 'surf-sw-samples');
    const distInp = createCardTextInput('25 mm', 'surf-sw-dist');
    const ratioInp = createCardTextInput('0.5', 'surf-sw-ratio');
    const synSel = makeSelect(['(Loaded STL Scan)', 'CurvedPatch', 'CylindricalFairing'], '(Loaded STL Scan)', 'surf-sw-synth');

    const lodBox = document.createElement('div');
    lodBox.className = 'tc-surf-diag-box';
    lodBox.setAttribute('data-testid', 'surf-card-lod-info');
    const warnBadge = document.createElement('div');
    warnBadge.className = 'tc-surf-lod-warn';
    warnBadge.setAttribute('data-testid', 'surf-card-lod-warn');
    const banner = makeSurfBanner('Use LOD buttons immediately or press OK to Shrink Wrap.');

    const refreshLodBox = async () => {
      const res = await querySurfaceLodInfo(store, parseSurfaceFeatureId(fidInp.value));
      if (!res.ok || !res.result) {
        lodBox.textContent = res.error ?? 'No Sub-D surface found.';
        warnBadge.style.display = 'none';
        return;
      }
      const feat = res.result.features[res.result.features.length - 1] ?? null;
      if (!feat) {
        lodBox.textContent = 'No Sub-D surface in workspace.';
        warnBadge.style.display = 'none';
        return;
      }
      lodBox.textContent = `Active L${feat.activeEditLevel} · L0:${feat.baseQuadCount}q · L1:${feat.predictedL1Quads}q · L2:${feat.predictedL2Quads}q · Δ:${feat.storedDeltaCount}`;
      const w = computeLodSoftWarning(feat, feat.baseQuadCount);
      warnBadge.style.display = w.level !== 'none' ? 'inline-flex' : 'none';
      warnBadge.className = `tc-surf-lod-warn ${w.level}`;
      warnBadge.textContent = w.text;
    };

    const runLodAction = async (action: 'SetLevel' | 'BakeShrinkWrap' | 'Clear', level: number) => {
      const params: ParamBagJson = { action: pvStr(action), level: pvInt(level) };
      attachSurfaceFeatureId(params, fidInp.value);
      if (action === 'Clear') params.clearFromLevel = pvInt(1);
      if (action === 'BakeShrinkWrap' && synSel.value !== '(Loaded STL Scan)') {
        params.syntheticPreset = pvStr(synSel.value);
      }
      const res = await executeSurfaceDomainOp(store, 'surface.subd_multires_lod', `MultiRes_${action}_L${level}`, params, false);
      setBanner(banner, res.ok, res.ok ? `LOD ${action} (L${level}) applied.` : res.error ?? 'LOD action failed.');
      await refreshLodBox();
    };

    const lodRow1 = document.createElement('div');
    lodRow1.className = 'tc-surf-inline-row';
    lodRow1.append(
      makeActionBtn('L0', 'btn-card-lod-0', () => void runLodAction('SetLevel', 0)),
      makeActionBtn('L1', 'btn-card-lod-1', () => void runLodAction('SetLevel', 1)),
      makeActionBtn('L2', 'btn-card-lod-2', () => void runLodAction('SetLevel', 2)),
      makeActionBtn('Bake SW→L1', 'btn-card-lod-bake', () => void runLodAction('BakeShrinkWrap', 1)),
      makeActionBtn('Clear LOD', 'btn-card-lod-clear', () => void runLodAction('Clear', 0))
    );

    const devBtnRow = document.createElement('div');
    devBtnRow.className = 'tc-surf-inline-row';
    devBtnRow.appendChild(
      makeActionBtn('🔍 Deviation Map', 'btn-surf-dev-check', async () => {
        const res = await querySurfaceDeviationMap(store, {
          featureId: parseSurfaceFeatureId(fidInp.value),
          syntheticPreset: synSel.value !== '(Loaded STL Scan)' ? synSel.value : undefined,
        });
        if (!res.ok || !res.result) {
          setBanner(banner, false, res.error ?? 'Deviation check failed.');
          return;
        }
        const d = res.result;
        setBanner(banner, true, `RMS ${d.rmsMm.toFixed(3)} · P95 ${d.p95Mm.toFixed(3)} · Max ${d.maxMm.toFixed(3)} mm (${d.sampleCount} pts)`);
      })
    );

    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Shrink Wrap Level', levelSel],
      ['Iterations (1–15)', iterInp], ['Samples / Axis (2–5)', sampInp],
      ['Max Search Dist (mm)', distInp], ['Smooth Fit Ratio (0–1)', ratioInp],
      ['Target Reference Mesh', synSel],
    ]);
    bodyEl.append(lodRow1, lodBox, warnBadge, devBtnRow, banner);
    void refreshLodBox();

    return wireSurfaceCardLoop({
      store,
      opId: 'surface.shrink_wrap',
      opName: 'ShrinkWrapToScan',
      banner,
      inputs: [fidInp, levelSel, iterInp, sampInp, distInp, ratioInp, synSel],
      enableGhost: false,
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const it = parseStrictInt(iterInp.value), sp = parseStrictInt(sampInp.value);
        const dist = evalNumExpr(distInp, 'mm'), rat = parseStrictNumber(ratioInp.value);
        if (!it || it < 1 || !sp || sp < 2 || dist === null || rat === null) return null;
        const params: ParamBagJson = {
          level: pvStr(levelSel.value), maxIterations: pvInt(it), samplesPerFaceAxis: pvInt(sp),
          maxSearchDistMm: pvLen(dist), smoothFitRatio: pvLen(Math.max(0, Math.min(1, rat))),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        if (synSel.value !== '(Loaded STL Scan)') params.syntheticPreset = pvStr(synSel.value);
        return { params };
      },
      closeCard,
    });
  }

  // 3. Overbuild & Trim
  if (cardId === 'surface.overbuild_trim') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Configure Overbuild & Trim boundary rectangle or Sketch ID.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-trim-fid');
    const nameInp = createCardTextInput('SurfaceTrim', 'surf-trim-name');
    const projSel = makeSelect(['Bidirectional', 'Forward', 'CustomDir'], 'Bidirectional', 'surf-trim-proj');
    const customDirInp = createCardTextInput('0, 0, 1', 'surf-trim-custom-dir');
    const actSel = makeSelect(['KeepSelected', 'RemoveSelected'], 'KeepSelected', 'surf-trim-action');
    const rectMinInp = createCardTextInput('-60, -45, 0', 'surf-trim-rmin');
    const rectMaxInp = createCardTextInput('60, 45, 0', 'surf-trim-rmax');
    const skInp = createCardTextInput('', 'surf-trim-sketch');
    const customDirWrap = document.createElement('div');
    customDirWrap.className = 'tc-surf-sub-group';
    appendFields(customDirWrap, [['Custom Projection Dir', customDirInp]]);
    const banner = makeSurfBanner('Projects trim boundary onto target surface body.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Feature Name', nameInp], ['Projection Mode', projSel],
      ['Trim Action', actSel], ['Trim Rect Min (x, y, z mm)', rectMinInp], ['Trim Rect Max (x, y, z mm)', rectMaxInp],
      ['Or Sketch ID (pick Sketch)', skInp],
    ]);
    bodyEl.append(customDirWrap, banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.overbuild_trim',
      opName: () => nameInp.value.trim() || 'SurfaceTrim',
      banner,
      inputs: [fidInp, nameInp, projSel, customDirInp, actSel, rectMinInp, rectMaxInp, skInp],
      enableGhost: false,
      manualPreviewTestId: 'btn-surf-trim-preview',
      onSyncVisibility: () => { customDirWrap.style.display = projSel.value === 'CustomDir' ? 'flex' : 'none'; },
      onScenePick: (p) => {
        if ((p.category === 'SketchProfile' || p.category === 'SketchCurve') && typeof p.objectId === 'number' && p.objectId > 0) {
          skInp.value = String(p.objectId);
          return true;
        }
        return pickSurfaceFeatureFromScene(store, p, fidInp);
      },
      buildParams: () => {
        const params: ParamBagJson = { projectionMode: pvStr(projSel.value), trimAction: pvStr(actSel.value) };
        if (projSel.value === 'CustomDir') params.customDirection = pvVec3(parseVec3InputText(customDirInp.value, [0, 0, 1]));
        attachSurfaceFeatureId(params, fidInp.value);
        const skId = parseSurfaceFeatureId(skInp.value);
        if (skId) {
          params.sketchId = pvInt(skId);
        } else {
          const mn: Vec3Tuple = parseVec3InputText(rectMinInp.value, [-60, -45, 0]);
          const mx: Vec3Tuple = parseVec3InputText(rectMaxInp.value, [60, 45, 0]);
          params.rectMin = pvVec3(mn);
          params.rectMax = pvVec3(mx);
        }
        return { params };
      },
      closeCard,
    });
  }

  // 4. Split Panels + Gap
  if (cardId === 'surface.split_panels') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Configure Split Panels cut line & panel gap (mm).');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-split-fid');
    const nameInp = createCardTextInput('SplitPanels', 'surf-split-name');
    const gapInp = createCardTextInput('4 mm', 'surf-split-gap');
    const cornerSel = makeSelect(['Round', 'Miter'], 'Round', 'surf-split-corner');
    const p0Inp = createCardTextInput('0, -120, 0', 'surf-split-p0');
    const p1Inp = createCardTextInput('0, 120, 0', 'surf-split-p1');
    const skInp = createCardTextInput('', 'surf-split-sketch');
    const banner = makeSurfBanner('Splits surface into independent panels with controlled seam gap.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Feature Name', nameInp], ['Panel Gap (mm)', gapInp],
      ['Corner Join Style', cornerSel], ['Split Line Start (x, y, z)', p0Inp], ['Split Line End (x, y, z)', p1Inp],
      ['Or Sketch ID (optional)', skInp],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.split_panels',
      opName: () => nameInp.value.trim() || 'SplitPanels',
      banner,
      inputs: [fidInp, nameInp, gapInp, cornerSel, p0Inp, p1Inp, skInp],
      enableGhost: false,
      manualPreviewTestId: 'btn-surf-split-preview',
      onScenePick: (p) => {
        if ((p.category === 'SketchProfile' || p.category === 'SketchCurve') && typeof p.objectId === 'number' && p.objectId > 0) {
          skInp.value = String(p.objectId);
          return true;
        }
        return pickSurfaceFeatureFromScene(store, p, fidInp);
      },
      buildParams: () => {
        const gap = evalNumExpr(gapInp, 'mm');
        if (gap === null || gap < 0) return null;
        const params: ParamBagJson = {
          panelGapMm: pvLen(gap, gapInp.value.trim()),
          cornerJoinStyle: pvStr(cornerSel.value),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        const skId = parseSurfaceFeatureId(skInp.value);
        if (skId) {
          params.sketchId = pvInt(skId);
        } else {
          params.lineStart = pvVec3(parseVec3InputText(p0Inp.value, [0, -120, 0]));
          params.lineEnd = pvVec3(parseVec3InputText(p1Inp.value, [0, 120, 0]));
        }
        return { params };
      },
      closeCard,
    });
  }

  // 5. Fairing Boss
  if (cardId === 'surface.fairing_boss') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Configure Fairing Mounting Boss (OuterSkin untouched guard).');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-boss-fid');
    const nameInp = createCardTextInput('FairingBoss', 'surf-boss-name');
    const diaInp = createCardTextInput('12 mm', 'surf-boss-dia');
    const embInp = createCardTextInput('0.40 mm', 'surf-boss-embed');
    const draftInp = createCardTextInput('1.5 deg', 'surf-boss-draft');
    const origInp = createCardTextInput('0, 0, -25', 'surf-boss-origin');
    const normInp = createCardTextInput('0, 0, 1', 'surf-boss-normal');
    const mergeChk = makeCheckbox(true, 'surf-boss-merge');
    const flipChk = makeCheckbox(false, 'surf-boss-flip');
    const guardChk = makeCheckbox(true, 'surf-boss-outer-guard');
    const banner = makeSurfBanner('Requires thickened solid fairing; guards Class-A outer skin.');
    appendFields(bodyEl, [
      ['Target Fairing ID', fidInp], ['Boss Name', nameInp], ['Boss Diameter Ø (mm)', diaInp],
      ['Up-to-Body Embed (mm)', embInp], ['Draft Angle (deg)', draftInp], ['Start Origin (x, y, z)', origInp],
      ['Direction Normal', normInp], ['Flip Extrude Direction', flipChk], ['Merge Result', mergeChk], ['Enforce Outer Skin Untouched', guardChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.fairing_boss',
      opName: () => nameInp.value.trim() || 'FairingBoss',
      banner,
      inputs: [fidInp, nameInp, diaInp, embInp, draftInp, origInp, normInp, flipChk, mergeChk, guardChk],
      enableGhost: false,
      manualPreviewTestId: 'btn-surf-boss-preview',
      onScenePick: (p) => {
        if (pickSurfaceFeatureFromScene(store, p, fidInp)) return true;
        origInp.value = p.pointWorld.map((v) => v.toFixed(1)).join(', ');
        return true;
      },
      buildParams: () => {
        const dia = evalNumExpr(diaInp, 'mm'), emb = evalNumExpr(embInp, 'mm'), dr = evalNumExpr(draftInp, 'deg');
        if (!dia || dia <= 0 || emb === null || dr === null) return null;
        const params: ParamBagJson = {
          bossDiameterMm: pvLen(dia, diaInp.value.trim()),
          upToBodyEmbedMm: pvLen(emb),
          draftAngleDeg: pvAng(dr),
          planeOrigin: pvVec3(parseVec3InputText(origInp.value, [0, 0, -25])),
          planeNormal: pvVec3(parseVec3InputText(normInp.value, [0, 0, 1])),
          flipDirection: pvBool(flipChk.checked),
          mergeResult: pvBool(mergeChk.checked),
          enforceOuterSkinUntouched: pvBool(guardChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        return { params };
      },
      closeCard,
    });
  }

  return null;
}
