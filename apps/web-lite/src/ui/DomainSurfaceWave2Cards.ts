// apps/web-lite/src/ui/DomainSurfaceWave2Cards.ts
// Surface / Sub-D Wave 2 Interactive Cards (Torus, Cone/Frustum, Draw on Plane, Align Geom, Deform, Quadize,
// Diagnostic Thicken & Power Shell 5.0 Variable-t/OpenFaces/Auto-Relief) + delegate to Wave 2 Adv (<= 450 lines).

import type { ParamBagJson, Vec3Tuple } from '../protocol/KernelTypes';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  computePlaneBasisFromNormal,
  parseEdgePairsText,
  parseIntListStrict,
  parseStrictInt,
  parseStrictNumber,
  pvAng,
  pvBool,
  pvInt,
  pvLen,
  pvObjList,
  pvStr,
  pvVec3,
  pvVec3List,
} from '../tools/SurfaceSubDTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendFields, evalNumExpr, makeCheckbox, makeSelect, setBanner } from './DomainSheetMetalAdvCards';
import { mountSurfacePowerShellCardBody } from './DomainSurfacePowerShellCard';
import { mountSurfaceWave2AdvCardBody } from './DomainSurfaceWave2AdvCards';
import { createCardTextInput, parseVec3InputText } from './DomainTubeCardBody';
import {
  attachSurfaceFeatureId,
  defaultSurfaceFeatureStr,
  makeSurfBanner,
  pickSurfaceFeatureFromScene,
  SURFACE_PICK_MASK,
  wireSurfaceCardLoop,
} from './SurfaceCardHelpers';

export function mountSurfaceWave2CardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void,
  initialCageSel: SubDCageSelectionState
): DomainCardControllerHandle | null {
  const psCard = mountSurfacePowerShellCardBody(cardId, bodyEl, store, closeCard, initialCageSel);
  if (psCard) return psCard;
  const adv = mountSurfaceWave2AdvCardBody(cardId, bodyEl, store, closeCard, initialCageSel);
  if (adv) return adv;

  // 1. Sub-D Torus
  if (cardId === 'surface.subd_torus') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Create Sub-D Torus primitive (0 extraordinary vertices, limit-compensated).');
    const nameInp = createCardTextInput('SubDTorus', 'surf-torus-name');
    const majRInp = createCardTextInput('40 mm', 'surf-torus-maj-r');
    const minRInp = createCardTextInput('12 mm', 'surf-torus-min-r');
    const majSegInp = createCardTextInput('16', 'surf-torus-maj-segs');
    const minSegInp = createCardTextInput('10', 'surf-torus-min-segs');
    const ctrInp = createCardTextInput('0, 0, 0', 'surf-torus-center');
    const axisInp = createCardTextInput('0, 0, 1', 'surf-torus-axis');
    const compChk = makeCheckbox(true, 'surf-torus-comp');
    const banner = makeSurfBanner('Pure-quad Torus (16×10 = 160 quads · 0 EV stars).');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Major Radius R (mm)', majRInp], ['Minor Radius r (mm)', minRInp],
      ['Major Segments', majSegInp], ['Minor Segments', minSegInp], ['Center (x, y, z mm)', ctrInp],
      ['Axis Direction', axisInp], ['Compensate Limit Radius', compChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_torus',
      opName: () => nameInp.value.trim() || 'SubDTorus',
      banner,
      inputs: [nameInp, majRInp, minRInp, majSegInp, minSegInp, ctrInp, axisInp, compChk],
      buildParams: () => {
        const mr = evalNumExpr(majRInp, 'mm'), nr = evalNumExpr(minRInp, 'mm');
        const ms = Math.trunc(Number(majSegInp.value)), ns = Math.trunc(Number(minSegInp.value));
        if (!mr || !nr || mr <= nr || ms < 4 || ns < 4) return null;
        return {
          params: {
            majorRadiusMm: pvLen(mr, majRInp.value.trim()),
            minorRadiusMm: pvLen(nr, minRInp.value.trim()),
            majorSegs: pvInt(ms),
            minorSegs: pvInt(ns),
            center: pvVec3(parseVec3InputText(ctrInp.value, [0, 0, 0])),
            axis: pvVec3(parseVec3InputText(axisInp.value, [0, 0, 1])),
            compensateLimitRadius: pvBool(compChk.checked),
          },
        };
      },
      closeCard,
    });
  }

  // 2. Sub-D Cone / Frustum (pureQuadCap)
  if (cardId === 'surface.subd_cone') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Create Sub-D Cone / Frustum with pure-quad end caps.');
    const nameInp = createCardTextInput('SubDCone', 'surf-cone-name');
    const botRInp = createCardTextInput('25 mm', 'surf-cone-bot-r');
    const topRInp = createCardTextInput('10 mm', 'surf-cone-top-r');
    const hInp = createCardTextInput('50 mm', 'surf-cone-height');
    const radSegInp = createCardTextInput('12', 'surf-cone-rsegs');
    const hSegInp = createCardTextInput('4', 'surf-cone-hsegs');
    const capChk = makeCheckbox(true, 'surf-cone-capped');
    const quadCapChk = makeCheckbox(true, 'surf-cone-pure-quad-cap');
    const creaseChk = makeCheckbox(true, 'surf-cone-crease-rim');
    const banner = makeSurfBanner('Pure-Quad Cap avoids pole triangles (0 degenerate 6-pole STEP knots).');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Bottom Radius (mm)', botRInp], ['Top Radius (0 = cone, mm)', topRInp],
      ['Height (mm)', hInp], ['Radial Segments (even)', radSegInp], ['Height Segments', hSegInp],
      ['Capped Ends', capChk], ['Pure Quad Cap', quadCapChk], ['Crease Cap Rims', creaseChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_cone',
      opName: () => nameInp.value.trim() || 'SubDCone',
      banner,
      inputs: [nameInp, botRInp, topRInp, hInp, radSegInp, hSegInp, capChk, quadCapChk, creaseChk],
      buildParams: () => {
        const br = evalNumExpr(botRInp, 'mm'), tr = evalNumExpr(topRInp, 'mm'), h = evalNumExpr(hInp, 'mm');
        const rs = Math.trunc(Number(radSegInp.value)), hs = Math.trunc(Number(hSegInp.value));
        if (!br || br <= 0 || tr === null || tr < 0 || !h || h <= 0 || rs < 4 || hs < 1) return null;
        return {
          params: {
            bottomRadiusMm: pvLen(br), topRadiusMm: pvLen(tr), heightMm: pvLen(h),
            radialSegs: pvInt(rs), heightSegs: pvInt(hs),
            capped: pvBool(capChk.checked), pureQuadCap: pvBool(quadCapChk.checked),
            creaseCapRims: pvBool(creaseChk.checked),
          },
        };
      },
      closeCard,
    });
  }

  // 3. Sub-D Draw on Plane (3D DatumPlane pickable!)
  if (cardId === 'surface.subd_draw_on_plane') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Pick any DatumPlane in 3D/Browser or enter 2D polygon on plane.');
    const nameInp = createCardTextInput('SubDDrawOnPlane', 'surf-draw-name');
    const modeSel = makeSelect(['PolygonGridFill', 'QuadPatch4Corner'], 'PolygonGridFill', 'surf-draw-mode');
    const nxInp = createCardTextInput('4', 'surf-draw-nx');
    const nyInp = createCardTextInput('4', 'surf-draw-ny');
    const sel = store.selectedEntity.value;
    const initOrig: Vec3Tuple = sel?.category === 'DatumPlane' ? sel.pointWorld : [0, 0, 0];
    const initBasis = sel?.normalWorld ? computePlaneBasisFromNormal(sel.normalWorld) : { u: [1, 0, 0] as Vec3Tuple, v: [0, 1, 0] as Vec3Tuple };
    const origInp = createCardTextInput(initOrig.map((n) => n.toFixed(1)).join(', '), 'surf-draw-origin');
    const uInp = createCardTextInput(initBasis.u.map((n) => n.toFixed(3)).join(', '), 'surf-draw-u');
    const vInp = createCardTextInput(initBasis.v.map((n) => n.toFixed(3)).join(', '), 'surf-draw-v');
    const polyArea = document.createElement('textarea');
    polyArea.className = 'tc-input';
    polyArea.rows = 2;
    polyArea.value = '[[-60,-40],[60,-40],[60,40],[-60,40]]';
    polyArea.setAttribute('data-testid', 'surf-draw-poly');
    const banner = makeSurfBanner('Click any DatumPlane in 3D/Browser to bind plane origin & U/V frame.');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Fill Mode', modeSel], ['Grid NX', nxInp], ['Grid NY', nyInp],
      ['Plane Origin (x, y, z mm)', origInp], ['Plane U Axis', uInp], ['Plane V Axis', vInp],
      ['2D Polygon JSON [[u,v],...]', polyArea],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_draw_on_plane',
      opName: () => nameInp.value.trim() || 'SubDDrawOnPlane',
      banner,
      inputs: [nameInp, modeSel, nxInp, nyInp, origInp, uInp, vInp, polyArea],
      onScenePick: (p) => {
        if ((p.category === 'DatumPlane' || p.category === 'SolidFace') && p.normalWorld) {
          const basis = computePlaneBasisFromNormal(p.normalWorld);
          origInp.value = p.pointWorld.map((n) => n.toFixed(2)).join(', ');
          uInp.value = basis.u.map((n) => n.toFixed(4)).join(', ');
          vInp.value = basis.v.map((n) => n.toFixed(4)).join(', ');
          setBanner(banner, true, `Bound to ${p.label} @ [${origInp.value}]`);
          return true;
        }
        return false;
      },
      buildParams: () => {
        const nx = Math.trunc(Number(nxInp.value)), ny = Math.trunc(Number(nyInp.value));
        if (nx < 1 || ny < 1) return null;
        try {
          const parsed = JSON.parse(polyArea.value) as unknown;
          if (!Array.isArray(parsed) || parsed.length < 3) return null;
        } catch {
          return null;
        }
        return {
          params: {
            mode: pvStr(modeSel.value), nx: pvInt(nx), ny: pvInt(ny),
            planeOrigin: pvVec3(parseVec3InputText(origInp.value, [0, 0, 0])),
            planeU: pvVec3(parseVec3InputText(uInp.value, [1, 0, 0])),
            planeV: pvVec3(parseVec3InputText(vInp.value, [0, 1, 0])),
            polygon2dJson: pvStr(polyArea.value.trim()),
          },
        };
      },
      closeCard,
    });
  }

  // 4. Sub-D Align Geometry (Collinear / Parallel / Perpendicular / EqualLength)
  if (cardId === 'surface.subd_align_geom') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Align Sub-D cage vertices/edges (Collinear/Parallel/Perpendicular/EqualLength).');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-align-fid');
    const modeSel = makeSelect(['Collinear', 'Parallel', 'Perpendicular', 'EqualLength'], 'Collinear', 'surf-align-mode');
    const vertsInp = createCardTextInput(initialCageSel.vertices.length >= 2 ? initialCageSel.vertices.join(', ') : '0, 1, 2, 3', 'surf-align-verts');
    const refEdgeInp = createCardTextInput(initialCageSel.edges[0] ? `${initialCageSel.edges[0][0]}, ${initialCageSel.edges[0][1]}` : '0, 1', 'surf-align-ref-edge');
    const edgesInp = createCardTextInput(
      initialCageSel.edges.length > 0 ? initialCageSel.edges.map(([a, b]) => `${a}-${b}`).join(', ') : '1-2, 2-3',
      'surf-align-edges'
    );
    const eqSel = makeSelect(['Mean', 'ReferenceFirst', 'TargetMm'], 'Mean', 'surf-align-eq-mode');
    const eqLenInp = createCardTextInput('40 mm', 'surf-align-eq-len');
    const unifChk = makeCheckbox(false, 'surf-align-uniform');
    const pinChk = makeCheckbox(true, 'surf-align-pin');
    const colWrap = document.createElement('div');
    colWrap.className = 'tc-surf-sub-group';
    appendFields(colWrap, [['Vertices (Collinear)', vertsInp], ['Uniform Spacing', unifChk]]);
    const edgeWrap = document.createElement('div');
    edgeWrap.className = 'tc-surf-sub-group';
    appendFields(edgeWrap, [['Reference Edge (v0, v1)', refEdgeInp], ['Target Edges (e.g. 1-2, 2-3)', edgesInp]]);
    const eqWrap = document.createElement('div');
    eqWrap.className = 'tc-surf-sub-group';
    appendFields(eqWrap, [['Equal Length Mode', eqSel], ['Target Length (mm)', eqLenInp]]);
    const banner = makeSurfBanner('Geometric alignment respects pinned vertices & Live Symmetry.');
    appendFields(bodyEl, [['Target Surface ID', fidInp], ['Alignment Mode', modeSel], ['Respect Pinned', pinChk]]);
    bodyEl.append(colWrap, edgeWrap, eqWrap, banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_align_geom',
      opName: () => `SubDAlign_${modeSel.value}`,
      banner,
      inputs: [fidInp, modeSel, vertsInp, refEdgeInp, edgesInp, eqSel, eqLenInp, unifChk, pinChk],
      onSyncVisibility: () => {
        colWrap.style.display = modeSel.value === 'Collinear' ? 'flex' : 'none';
        edgeWrap.style.display = modeSel.value === 'Collinear' ? 'none' : 'flex';
        eqWrap.style.display = modeSel.value === 'EqualLength' ? 'flex' : 'none';
      },
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const params: ParamBagJson = {
          mode: pvStr(modeSel.value),
          respectPinned: pvBool(pinChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        if (modeSel.value === 'Collinear') {
          const vs = parseIntListStrict(vertsInp.value);
          if (vs.length < 3) return null;
          params.vertices = pvObjList(vs);
          params.uniformSpacing = pvBool(unifChk.checked);
        } else {
          const ref = parseIntListStrict(refEdgeInp.value);
          const edges = parseEdgePairsText(edgesInp.value);
          if (edges.length === 0) return null;
          if (ref.length >= 2) params.refEdge = pvObjList([ref[0]!, ref[1]!]);
          params.edgesJson = pvStr(JSON.stringify(edges));
          if (modeSel.value === 'EqualLength') {
            params.equalLengthMode = pvStr(eqSel.value);
            const tLen = evalNumExpr(eqLenInp, 'mm');
            if (eqSel.value === 'TargetMm' && (!tLen || tLen <= 0)) return null;
            if (tLen && tLen > 0) params.explicitLengthMm = pvLen(tLen);
          }
        }
        return { params };
      },
      closeCard,
    });
  }

  // 5. Sub-D Deformers (Bend / Twist / Taper / Hinge / CurveDeform)
  if (cardId === 'surface.subd_deform') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Apply Bend / Twist / Taper / Hinge / CurveDeform to Sub-D cage.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-def-fid');
    const modeSel = makeSelect(['Bend', 'Twist', 'Taper', 'Hinge', 'CurveDeform'], 'Bend', 'surf-def-mode');
    const origInp = createCardTextInput('0, 0, 0', 'surf-def-orig');
    const axisInp = createCardTextInput('1, 0, 0', 'surf-def-axis');
    const bendDirInp = createCardTextInput('0, 0, 1', 'surf-def-benddir');
    const angInp = createCardTextInput('45 deg', 'surf-def-angle');
    const s0Inp = createCardTextInput('1.0', 'surf-def-s0');
    const s1Inp = createCardTextInput('0.6', 'surf-def-s1');
    const facesInp = createCardTextInput(initialCageSel.faces.length > 0 ? initialCageSel.faces.join(', ') : '0', 'surf-def-faces');
    const hP0Inp = createCardTextInput('0, 0, 0', 'surf-def-hinge-p0');
    const hP1Inp = createCardTextInput('0, 100, 0', 'surf-def-hinge-p1');
    const hStepsInp = createCardTextInput('3', 'surf-def-hinge-steps');
    const hRotChk = makeCheckbox(false, 'surf-def-hinge-rot-only');
    const curveArea = document.createElement('textarea');
    curveArea.className = 'tc-input';
    curveArea.rows = 2;
    curveArea.value = '-80,0,0\n0,0,25\n80,0,0';
    curveArea.setAttribute('data-testid', 'surf-def-curve');
    const pinChk = makeCheckbox(true, 'surf-def-pin');

    const axisWrap = document.createElement('div'); axisWrap.className = 'tc-surf-sub-group';
    appendFields(axisWrap, [['Origin (x, y, z mm)', origInp], ['Axis Direction', axisInp]]);
    const bendWrap = document.createElement('div'); bendWrap.className = 'tc-surf-sub-group';
    appendFields(bendWrap, [['Bend Dir', bendDirInp]]);
    const angWrap = document.createElement('div'); angWrap.className = 'tc-surf-sub-group';
    appendFields(angWrap, [['Angle (deg)', angInp]]);
    const taperWrap = document.createElement('div'); taperWrap.className = 'tc-surf-sub-group';
    appendFields(taperWrap, [['Start Scale', s0Inp], ['End Scale', s1Inp]]);
    const hingeWrap = document.createElement('div'); hingeWrap.className = 'tc-surf-sub-group';
    appendFields(hingeWrap, [['Face Indices', facesInp], ['Hinge P0 (x, y, z)', hP0Inp], ['Hinge P1 (x, y, z)', hP1Inp], ['Steps (1–12)', hStepsInp], ['Rotate Only', hRotChk]]);
    const curveWrap = document.createElement('div'); curveWrap.className = 'tc-surf-sub-group';
    appendFields(curveWrap, [['Curve Points (x,y,z / line)', curveArea]]);

    const banner = makeSurfBanner('Non-destructive undoable Sub-D cage deformer.');
    appendFields(bodyEl, [['Target Surface ID', fidInp], ['Deformer Mode', modeSel], ['Respect Pinned', pinChk]]);
    bodyEl.append(axisWrap, bendWrap, angWrap, taperWrap, hingeWrap, curveWrap, banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_deform',
      opName: () => `SubDDeform_${modeSel.value}`,
      banner,
      inputs: [fidInp, modeSel, origInp, axisInp, bendDirInp, angInp, s0Inp, s1Inp, facesInp, hP0Inp, hP1Inp, hStepsInp, hRotChk, curveArea, pinChk],
      onSyncVisibility: () => {
        const m = modeSel.value;
        axisWrap.style.display = m === 'Hinge' ? 'none' : 'flex';
        bendWrap.style.display = m === 'Bend' ? 'flex' : 'none';
        angWrap.style.display = m === 'Bend' || m === 'Twist' || m === 'Hinge' ? 'flex' : 'none';
        taperWrap.style.display = m === 'Taper' ? 'flex' : 'none';
        hingeWrap.style.display = m === 'Hinge' ? 'flex' : 'none';
        curveWrap.style.display = m === 'CurveDeform' ? 'flex' : 'none';
      },
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const m = modeSel.value;
        const params: ParamBagJson = {
          mode: pvStr(m),
          origin: pvVec3(parseVec3InputText(origInp.value, [0, 0, 0])),
          axis: pvVec3(parseVec3InputText(axisInp.value, [1, 0, 0])),
          respectPinned: pvBool(pinChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        if (m === 'Bend' || m === 'Twist' || m === 'Hinge') {
          const ang = evalNumExpr(angInp, 'deg');
          if (ang === null) return null;
          params.angleDeg = pvAng(ang);
        }
        if (m === 'Bend') {
          params.bendDir = pvVec3(parseVec3InputText(bendDirInp.value, [0, 0, 1]));
        } else if (m === 'Taper') {
          const s0 = parseStrictNumber(s0Inp.value), s1 = parseStrictNumber(s1Inp.value);
          if (s0 === null || s1 === null || s0 <= 0 || s1 <= 0) return null;
          params.startScale = pvLen(s0);
          params.endScale = pvLen(s1);
        } else if (m === 'Hinge') {
          const fs = parseIntListStrict(facesInp.value);
          const steps = parseStrictInt(hStepsInp.value);
          if (fs.length === 0 || !steps || steps < 1) return null;
          params.faceIndices = pvObjList(fs);
          params.hingeP0 = pvVec3(parseVec3InputText(hP0Inp.value, [0, 0, 0]));
          params.hingeP1 = pvVec3(parseVec3InputText(hP1Inp.value, [0, 100, 0]));
          params.steps = pvInt(steps);
          params.rotateOnly = pvBool(hRotChk.checked);
        } else if (m === 'CurveDeform') {
          const pts = curveArea.value.split('\n').map((l) => l.trim()).filter(Boolean).map((l) => parseVec3InputText(l, [0, 0, 0]));
          if (pts.length < 2) return null;
          params.curvePoints = pvVec3List(pts);
        }
        return { params };
      },
      closeCard,
    });
  }

  // 6. Sub-D Quadize
  if (cardId === 'surface.subd_quadize') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Pair adjacent triangles into clean quads while respecting creases.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-quad-fid');
    const dihInp = createCardTextInput('45 deg', 'surf-quad-dihedral');
    const minAngInp = createCardTextInput('20 deg', 'surf-quad-min-ang');
    const brkCreaseChk = makeCheckbox(false, 'surf-quad-break-crease');
    const crossGrpChk = makeCheckbox(false, 'surf-quad-cross-group');
    const banner = makeSurfBanner('Converts triangle pairs into pure quads for cleaner Catmull-Clark limit surfaces.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Max Dihedral Angle (deg)', dihInp], ['Min Quad Corner Angle (deg)', minAngInp],
      ['Allow Break Hard Creases', brkCreaseChk], ['Allow Cross Boundary Groups', crossGrpChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_quadize',
      opName: 'SubDQuadize',
      banner,
      inputs: [fidInp, dihInp, minAngInp, brkCreaseChk, crossGrpChk],
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const d = evalNumExpr(dihInp, 'deg'), m = evalNumExpr(minAngInp, 'deg');
        if (d === null || m === null) return null;
        const params: ParamBagJson = {
          maxDihedralAngleDeg: pvAng(d), minQuadAngleDeg: pvAng(m),
          allowBreakHardCreases: pvBool(brkCreaseChk.checked),
          allowCrossBoundaryGroups: pvBool(crossGrpChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        return { params };
      },
      closeCard,
    });
  }

  return null;
}
