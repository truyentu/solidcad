// apps/web-lite/src/ui/DomainSurfaceWave2AdvCards.ts
// Surface / Sub-D Wave 2 Parametric, CAD Integration & Export Cards:
// Sub-D Dimensions, G2 CAD Match, Extract 3D Curve (+ 1-click Sweep Along Curve), Export STEP Q3 (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  executeSurfaceDomainOp, exportSurfaceStepDownload, openSweepAlong3DCurve,
  parseEdgePairsText, parseIntListStrict, parseStrictInt, parseStrictNumber, parseSurfaceFeatureId,
  pvAng, pvBool, pvInt, pvLen, pvObjList, pvStr,
  querySurfaceCurve3DInfo, querySurfaceDimensionCheck, resolveLatestCurve3DFeatureId,
} from '../tools/SurfaceSubDTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendFields, evalNumExpr, makeCheckbox, makeSelect, setBanner } from './DomainSheetMetalAdvCards';
import {
  attachSurfaceFeatureId, defaultSurfaceFeatureStr, makeActionBtn, makeSurfBanner,
  pickSurfaceFeatureFromScene, SURFACE_PICK_MASK, wireSurfaceCardLoop,
} from './SurfaceCardHelpers';
import { createCardTextInput, parseVec3InputText } from './DomainTubeCardBody';

export function mountSurfaceWave2AdvCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void,
  initialCageSel: SubDCageSelectionState
): DomainCardControllerHandle | null {
  // 1. Dimension-Driven Sub-D Constraints
  if (cardId === 'surface.dimensions' || cardId === 'surface.subd_dimension_solve') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Solve exact parametric dimensions on Sub-D cage vertices/edges.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-dim-fid');
    const kindSel = makeSelect(['EdgeLengthMm', 'VertexDistanceMm', 'PlaneOffsetMm', 'EdgeAngleDeg'], 'EdgeLengthMm', 'surf-dim-kind');
    const v0 = initialCageSel.vertices[0] ?? initialCageSel.edges[0]?.[0] ?? 0;
    const v1 = initialCageSel.vertices[1] ?? initialCageSel.edges[0]?.[1] ?? 1;
    const vAInp = createCardTextInput(String(v0), 'surf-dim-va');
    const vBInp = createCardTextInput(String(v1), 'surf-dim-vb');
    const vCInp = createCardTextInput('0', 'surf-dim-vc');
    const vDInp = createCardTextInput('5', 'surf-dim-vd');
    const targetInp = createCardTextInput('42 mm', 'surf-dim-target');
    const planeOrigInp = createCardTextInput('0, 0, 0', 'surf-dim-plane-orig');
    const planeNormInp = createCardTextInput('0, 0, 1', 'surf-dim-plane-norm');
    const pinInp = createCardTextInput('0', 'surf-dim-pins');
    const bakeChk = makeCheckbox(false, 'surf-dim-bake');
    const extraJsonArea = document.createElement('textarea');
    extraJsonArea.className = 'tc-input';
    extraJsonArea.rows = 2;
    extraJsonArea.placeholder = 'Optional extra constraints JSON array';
    extraJsonArea.setAttribute('data-testid', 'surf-dim-extra-json');

    const angleWrap = document.createElement('div');
    angleWrap.className = 'tc-surf-sub-group';
    appendFields(angleWrap, [['Vertex C (Edge 2)', vCInp], ['Vertex D (Edge 2)', vDInp]]);
    const planeWrap = document.createElement('div');
    planeWrap.className = 'tc-surf-sub-group';
    appendFields(planeWrap, [['Plane Origin (x, y, z)', planeOrigInp], ['Plane Normal', planeNormInp]]);

    const diagBox = document.createElement('div');
    diagBox.className = 'tc-surf-diag-box';
    diagBox.setAttribute('data-testid', 'surf-dim-readout');
    diagBox.textContent = 'Press "Apply & Check" or OK to solve & inspect residuals (<= 0.01 mm).';
    const banner = makeSurfBanner('Dimension-Driven Sub-D (Levenberg-Marquardt exact solver).');

    let prevDimKind = kindSel.value;
    const syncVis = () => {
      const k = kindSel.value;
      angleWrap.style.display = k === 'EdgeAngleDeg' ? 'flex' : 'none';
      planeWrap.style.display = k === 'PlaneOffsetMm' ? 'flex' : 'none';
      if (k !== prevDimKind) {
        const cur = targetInp.value.trim();
        if (k === 'EdgeAngleDeg' && /(?:mm|cm|m|in|ft)$/i.test(cur)) targetInp.value = '90 deg';
        else if (k !== 'EdgeAngleDeg' && /(?:deg|rad|°)$/i.test(cur)) targetInp.value = '42 mm';
        prevDimKind = k;
      }
    };
    const buildDimParams = (): { params: ParamBagJson } | null => {
      const k = kindSel.value;
      const unit = k === 'EdgeAngleDeg' ? 'deg' : 'mm';
      const tv = evalNumExpr(targetInp, unit);
      if (tv === null) return null;
      const entry: Record<string, unknown> = { id: 1, kind: k, targetValue: tv, weight: 1.0 };
      if (k === 'PlaneOffsetMm') {
        const verts = parseIntListStrict(vAInp.value);
        if (verts.length === 0) return null;
        entry.vertexIndices = verts;
        entry.planeOrigin = [...parseVec3InputText(planeOrigInp.value, [0, 0, 0])];
        entry.planeNormal = [...parseVec3InputText(planeNormInp.value, [0, 0, 1])];
      } else {
        const a = parseStrictInt(vAInp.value), b = parseStrictInt(vBInp.value);
        if (a === null || a < 0 || b === null || b < 0 || a === b) return null;
        entry.vA = a; entry.vB = b;
        if (k === 'EdgeAngleDeg') {
          const c = parseStrictInt(vCInp.value), d = parseStrictInt(vDInp.value);
          if (c === null || c < 0 || d === null || d < 0 || c === d) return null;
          entry.vC = c; entry.vD = d;
        }
      }
      const list: Record<string, unknown>[] = [entry];
      const extraRaw = extraJsonArea.value.trim();
      if (extraRaw) {
        try {
          const parsed = JSON.parse(extraRaw) as unknown;
          if (!Array.isArray(parsed)) return null;
          for (const it of parsed) {
            if (it && typeof it === 'object') list.push(it as Record<string, unknown>);
          }
        } catch {
          return null;
        }
      }
      const params: ParamBagJson = {
        enabled: pvBool(true), constraintsJson: pvStr(JSON.stringify(list)), bakeIntoCage: pvBool(bakeChk.checked),
        distTolMm: pvLen(0.01), angleTolDeg: pvAng(0.05), respectPinned: pvBool(true),
      };
      const pins = parseIntListStrict(pinInp.value);
      if (pins.length > 0) params.pinVertices = pvObjList(pins);
      attachSurfaceFeatureId(params, fidInp.value);
      return { params };
    };

    const runCheck = async () => {
      const res = await querySurfaceDimensionCheck(store, parseSurfaceFeatureId(fidInp.value));
      if (!res.result) {
        diagBox.textContent = `⚠ ${res.error ?? 'Dimension check failed.'}`;
        return;
      }
      const r = res.result;
      const conflicts = r.features.flatMap((f) => f.conflictingConstraintIds ?? []);
      diagBox.textContent = `${r.ok ? '✓ Solved' : '⚠ Conflict'} · ${r.totalConstraintCount} cons · ΔDist: ${r.maxDistResidualMm.toFixed(4)} mm · ΔAng: ${r.maxAngleResidualDeg.toFixed(3)}°${conflicts.length > 0 ? ` · Conflicts: [${conflicts.join(',')}]` : ''}`;
    };

    let bumpDimPreview = () => {};
    const actRow = document.createElement('div');
    actRow.className = 'tc-surf-inline-row';
    actRow.append(
      makeActionBtn('✓ Apply & Check', 'btn-surf-dim-apply-check', async () => {
        const built = buildDimParams();
        if (!built) { setBanner(banner, false, 'Invalid constraint parameters.'); return; }
        bumpDimPreview();
        const res = await executeSurfaceDomainOp(store, 'surface.subd_dimension_solve', 'SubDDimensions', built.params, false);
        setBanner(banner, res.ok, res.ok ? 'Dimensions solved & committed.' : res.error ?? 'Solve failed.');
        if (res.ok) await runCheck();
      }, true),
      makeActionBtn('🔍 Check Residuals', 'btn-surf-dim-check', () => void runCheck())
    );

    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Constraint Kind', kindSel],
      ['Vertex A (or list for PlaneOffset)', vAInp], ['Vertex B', vBInp],
      ['Target Value (mm / deg)', targetInp], ['Pin Vertices (comma-sep)', pinInp],
      ['Bake Into Cage (clears live check)', bakeChk], ['Extra Constraints JSON', extraJsonArea],
    ]);
    bodyEl.append(angleWrap, planeWrap, actRow, diagBox, banner);
    const dimHandle = wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_dimension_solve',
      opName: 'SubDDimensions',
      banner,
      inputs: [fidInp, kindSel, vAInp, vBInp, vCInp, vDInp, targetInp, planeOrigInp, planeNormInp, pinInp, bakeChk, extraJsonArea],
      onSyncVisibility: syncVis,
      onScenePick: (p) => {
        if ((p.category === 'DatumPlane' || p.category === 'SolidFace') && p.normalWorld && kindSel.value === 'PlaneOffsetMm') {
          planeOrigInp.value = p.pointWorld.map((v) => v.toFixed(2)).join(', ');
          planeNormInp.value = p.normalWorld.map((v) => v.toFixed(4)).join(', ');
          return true;
        }
        return pickSurfaceFeatureFromScene(store, p, fidInp);
      },
      buildParams: buildDimParams,
      closeCard,
    });
    bumpDimPreview = dimHandle.bumpPreviewGen;
    return dimHandle;
  }

  // 2. G2 CAD Curvature Match
  if (cardId === 'surface.g2_match' || cardId === 'surface.subd_g2_match') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Pick target CAD Edge (B*.E*) or Face (B*.F*) to match G0/G1/G2.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-g2-fid');
    const edgeHandleInp = createCardTextInput('', 'surf-g2-edge');
    const faceHandleInp = createCardTextInput('', 'surf-g2-face');
    const targetBodyInp = createCardTextInput('', 'surf-g2-target-body');
    const borderVertsInp = createCardTextInput(initialCageSel.vertices.join(', '), 'surf-g2-border-verts');
    const g0Inp = createCardTextInput('0.05 mm', 'surf-g2-g0');
    const g1Inp = createCardTextInput('0.5 deg', 'surf-g2-g1');
    const g2Inp = createCardTextInput('0.05', 'surf-g2-g2');
    const flipChk = makeCheckbox(false, 'surf-g2-flip');
    const pinChk = makeCheckbox(true, 'surf-g2-pin');
    const banner = makeSurfBanner('Click a CAD Edge (B*.E*) / Face (B*.F*) in 3D Viewport to bind G2 match.');

    const sel = store.selectedEntity.value;
    if (sel?.category === 'SolidEdge' && sel.handle.includes('.E')) {
      edgeHandleInp.value = sel.handle;
      if (sel.ownerHandle) targetBodyInp.value = sel.ownerHandle;
    } else if (sel?.category === 'SolidFace' && sel.handle.includes('.F')) {
      faceHandleInp.value = sel.handle;
      if (sel.ownerHandle) targetBodyInp.value = sel.ownerHandle;
    }

    appendFields(bodyEl, [
      ['Source Sub-D ID', fidInp], ['Target CAD Edge (B*.E*)', edgeHandleInp],
      ['Target CAD Face (B*.F*)', faceHandleInp], ['Target CAD Body (optional)', targetBodyInp],
      ['Border Vertices (auto if empty)', borderVertsInp], ['G0 Position Tol (mm)', g0Inp],
      ['G1 Tangent Tol (deg)', g1Inp], ['G2 Curvature Rel Tol', g2Inp],
      ['Flip Tangent', flipChk], ['Respect Pinned Vertices', pinChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_g2_match',
      opName: 'SubDG2Match',
      banner,
      inputs: [fidInp, edgeHandleInp, faceHandleInp, targetBodyInp, borderVertsInp, g0Inp, g1Inp, g2Inp, flipChk, pinChk],
      enableGhost: false,
      onScenePick: (p) => {
        if (p.category === 'SolidEdge' && p.handle.includes('.E')) {
          edgeHandleInp.value = p.handle;
          if (p.ownerHandle) targetBodyInp.value = p.ownerHandle;
          return true;
        }
        if (p.category === 'SolidFace' && p.handle.includes('.F')) {
          faceHandleInp.value = p.handle;
          if (p.ownerHandle) targetBodyInp.value = p.ownerHandle;
          return true;
        }
        return pickSurfaceFeatureFromScene(store, p, fidInp);
      },
      buildParams: () => {
        const g0 = evalNumExpr(g0Inp, 'mm'), g1 = evalNumExpr(g1Inp, 'deg'), g2 = parseStrictNumber(g2Inp.value);
        if (!g0 || !g1 || g2 === null || g2 <= 0) return null;
        const params: ParamBagJson = {
          g0TolMm: pvLen(g0), g1TolDeg: pvAng(g1), g2RelTol: pvLen(g2),
          flipTangent: pvBool(flipChk.checked), respectPinned: pvBool(pinChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        attachSurfaceFeatureId(params, targetBodyInp.value, 'targetFeatureId');
        if (edgeHandleInp.value.trim()) params.targetEdgeHandle = pvStr(edgeHandleInp.value.trim());
        if (faceHandleInp.value.trim()) params.targetFaceHandle = pvStr(faceHandleInp.value.trim());
        const bVerts = parseIntListStrict(borderVertsInp.value);
        if (bVerts.length > 0) params.borderVertices = pvObjList(bVerts);
        return { params };
      },
      closeCard,
    });
  }

  // 3. Extract 3D Curve + 1-Click [〰 Sweep Along Curve]
  if (cardId === 'surface.subd_3d_curve') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Extract exact C2 3D B-Spline curve from Sub-D edges & Sweep pipe.');
    const srcInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-crv-src');
    const nameInp = createCardTextInput('SubD3DCurve', 'surf-crv-name');
    const preEdges = initialCageSel.edges.map(([a, b]) => `${a}-${b}`).join(', ');
    const modeSel = makeSelect(['Boundary', 'Crease', 'Explicit'], preEdges ? 'Explicit' : 'Boundary', 'surf-crv-mode');
    const edgesInp = createCardTextInput(preEdges, 'surf-crv-edges');
    const useLodChk = makeCheckbox(false, 'surf-crv-use-lod');
    const sampInp = createCardTextInput('9', 'surf-crv-samples');
    const sharpInp = createCardTextInput('35 deg', 'surf-crv-sharp');
    const sweepDiaInp = createCardTextInput('8 mm', 'input-surf-curve-sweep-dia');

    const diagBox = document.createElement('div');
    diagBox.className = 'tc-surf-diag-box';
    diagBox.setAttribute('data-testid', 'surf-curve3d-readout');
    diagBox.textContent = 'Extract C2 3D curve or click "〰 Sweep Along Curve" to open Solid Sweep directly.';
    const banner = makeSurfBanner('Extracts B-Spline wire (max dev <= 0.01 mm) usable as Solid Sweep path.');

    let extractedCurveId: number | undefined;
    let bumpCrvPreview = () => {};
    const refreshCurveReadout = async (markExtracted = false): Promise<number | undefined> => {
      const res = await querySurfaceCurve3DInfo(store);
      if (!res.result || res.result.curves.length === 0) {
        diagBox.textContent = 'No 3D curves extracted yet.';
        return undefined;
      }
      const last = res.result.curves[res.result.curves.length - 1]!;
      if (markExtracted) extractedCurveId = last.featureId;
      diagBox.textContent = `CURVE3D_${last.featureId} (${last.name}) · L=${last.totalLengthMm.toFixed(1)} mm · Dev=${last.maxDeviationMm.toFixed(4)} mm · ${last.isClosed ? 'Closed' : 'Open'}`;
      return last.featureId;
    };

    const buildCurveParams = (): { params: ParamBagJson } | null => {
      const sp = parseStrictInt(sampInp.value);
      const sb = evalNumExpr(sharpInp, 'deg');
      if (!sp || sp < 5 || sb === null) return null;
      const params: ParamBagJson = {
        selectionMode: pvStr(modeSel.value),
        useActiveLodCage: pvBool(useLodChk.checked),
        samplesPerEdge: pvInt(sp),
        sharpBreakDeg: pvAng(sb),
      };
      attachSurfaceFeatureId(params, srcInp.value, 'sourceFeatureId');
      if (modeSel.value === 'Explicit') {
        const pairs = parseEdgePairsText(edgesInp.value);
        if (pairs.length === 0) return null;
        params.edgesJson = pvStr(JSON.stringify(pairs));
      }
      return { params };
    };

    const actRow = document.createElement('div');
    actRow.className = 'tc-surf-inline-row';
    actRow.append(
      makeActionBtn('✓ Extract Curve', 'btn-surf-curve-extract', async () => {
        const built = buildCurveParams();
        if (!built) { setBanner(banner, false, 'Check curve parameters / explicit edges (e.g. 10-11, 11-12).'); return; }
        bumpCrvPreview();
        const res = await executeSurfaceDomainOp(store, 'surface.subd_3d_curve', nameInp.value.trim() || 'SubD3DCurve', built.params, false);
        setBanner(banner, res.ok, res.ok ? '3D Curve extracted! Click "〰 Sweep Along Curve" below.' : res.error ?? 'Extract failed.');
        if (res.ok) await refreshCurveReadout(true);
      }),
      makeActionBtn('〰 Sweep Along Curve', 'btn-sweep-along-curve', async () => {
        const dia = evalNumExpr(sweepDiaInp, 'mm') ?? 8.0;
        let curveId = extractedCurveId;
        if (!curveId) {
          const built = buildCurveParams();
          if (!built) { setBanner(banner, false, 'Check curve parameters / explicit edges first.'); return; }
          bumpCrvPreview();
          const res = await executeSurfaceDomainOp(store, 'surface.subd_3d_curve', nameInp.value.trim() || 'SubD3DCurve', built.params, false);
          if (!res.ok) { setBanner(banner, false, res.error ?? 'Extract 3D curve failed.'); return; }
          curveId = (await refreshCurveReadout(true)) ?? resolveLatestCurve3DFeatureId(store);
        }
        if (!curveId) {
          setBanner(banner, false, 'No valid SubD3DCurveFeature available to sweep.');
          return;
        }
        bumpCrvPreview();
        await store.clearGhostPreview(false);
        openSweepAlong3DCurve(store, curveId, dia);
      }, true)
    );

    appendFields(bodyEl, [
      ['Source Surface ID', srcInp], ['Curve Name', nameInp], ['Edge Selection', modeSel],
      ['Explicit Edges (e.g. 10-11, 11-12)', edgesInp], ['Use Active LOD Cage', useLodChk],
      ['Samples / Edge (5–33)', sampInp], ['Sharp Break (deg)', sharpInp],
      ['1-Click Sweep Ø (mm)', sweepDiaInp],
    ]);
    bodyEl.append(actRow, diagBox, banner);
    void refreshCurveReadout(false);

    const crvHandle = wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_3d_curve',
      opName: () => nameInp.value.trim() || 'SubD3DCurve',
      banner,
      inputs: [srcInp, nameInp, modeSel, edgesInp, useLodChk, sampInp, sharpInp],
      onAnyInput: () => { extractedCurveId = undefined; },
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, srcInp),
      buildParams: buildCurveParams,
      closeCard,
    });
    bumpCrvPreview = crvHandle.bumpPreviewGen;
    return crvHandle;
  }

  // 4. Export STEP Q3 (Surface Shells + 0 6-pole knot verification)
  if (cardId === 'surface.export_step_q3') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Export Class-A Sub-D Solid / Surface Shells to STEP Q3 (0 6-pole knots).');
    const unitSel = makeSelect(['MM', 'INCH'], 'MM', 'surf-step-unit');
    const activeChk = makeCheckbox(true, 'surf-step-active-only');
    const validChk = makeCheckbox(true, 'surf-step-validate');
    const shellsChk = makeCheckbox(true, 'surf-step-allow-shells');
    const fileInp = createCardTextInput('tubecad_surface_q3.step', 'surf-step-filename');

    const badgeRow = document.createElement('div');
    badgeRow.className = 'tc-surf-step-badges';
    badgeRow.setAttribute('data-testid', 'surf-export-step-result');
    const sixPoleBadge = document.createElement('span');
    sixPoleBadge.className = 'tc-tag tc-tag-dof';
    sixPoleBadge.setAttribute('data-testid', 'surf-step-sixpole-badge');
    sixPoleBadge.textContent = '6-pole: pending';
    const shellBadge = document.createElement('span');
    shellBadge.className = 'tc-tag tc-tag-dof';
    shellBadge.setAttribute('data-testid', 'surf-step-shell-count');
    shellBadge.textContent = 'Shells: —';
    badgeRow.append(sixPoleBadge, shellBadge);

    const banner = makeSurfBanner('Exports pure-RAM STEP via TCEX binary frame & verifies 0 quasi-uniform 6-pole knots.');
    const runExport = async (): Promise<boolean> => {
      const out = await exportSurfaceStepDownload(store, {
        unit: unitSel.value === 'INCH' ? 'INCH' : 'MM',
        activeBodiesOnly: activeChk.checked,
        validateBRep: validChk.checked,
        allowSurfaceShells: shellsChk.checked,
        fileName: fileInp.value.trim() || 'tubecad_surface_q3.step',
      });
      if (!out.ok || !out.result) {
        sixPoleBadge.className = 'tc-tag tc-tag-err';
        sixPoleBadge.textContent = 'Export failed';
        setBanner(banner, false, out.error ?? 'STEP Q3 export failed.');
        return false;
      }
      const r = out.result;
      sixPoleBadge.className = r.quasiUniformSixPoleCount === 0 ? 'tc-tag tc-tag-ok' : 'tc-tag tc-tag-err';
      sixPoleBadge.textContent = `${r.quasiUniformSixPoleCount} 6-pole knots${r.quasiUniformSixPoleCount === 0 ? ' ✓' : ' ⚠'}`;
      shellBadge.className = 'tc-tag tc-tag-ok';
      shellBadge.textContent = `Bodies: ${r.exportedBodyCount} · Shells: ${r.exportedShellCount}`;
      setBanner(
        banner,
        true,
        `STEP Q3 ready (${out.byteLength.toLocaleString()} B · ${out.hasIsoHeader ? 'ISO-10303-21 ✓' : 'TCEX'}${r.warningCode ? ` · ${r.warningCode}` : ''})`
      );
      return true;
    };

    const runBtnRow = document.createElement('div');
    runBtnRow.className = 'tc-surf-inline-row';
    runBtnRow.appendChild(makeActionBtn('📦 Export STEP Q3 (.step RAM)', 'btn-surf-export-step-run', () => void runExport(), true));

    appendFields(bodyEl, [
      ['STEP Unit', unitSel], ['Active Bodies Only', activeChk], ['Validate OCCT B-Rep', validChk],
      ['Allow Open Surface Shells (Q3)', shellsChk], ['Download Filename', fileInp],
    ]);
    bodyEl.append(runBtnRow, badgeRow, banner);

    return {
      onScenePick: () => {},
      commit: async () => {
        const ok = await runExport();
        return ok;
      },
      cancel: async () => {},
    };
  }

  return null;
}
