// apps/web-lite/src/ui/DomainSurfaceWave1Cards.ts
// Surface / Sub-D Card Dispatcher + Wave 1 Create/Retopo/Topology Cards (Primitive, Loft, OffsetWrap,
// Smart Scan ROI, Auto-Quad Wrap, Crease Edges, Live Symmetry, Flatten Pad) (<= 450 lines).

import type { ParamBagJson } from '../protocol/KernelTypes';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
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
} from '../tools/SurfaceSubDTools';
import type { DomainCardControllerHandle } from './DomainCommandCardBody';
import { appendFields, evalNumExpr, makeCheckbox, makeSelect } from './DomainSheetMetalAdvCards';
import { mountSurfaceWave1AdvCardBody } from './DomainSurfaceWave1AdvCards';
import { mountSurfaceWave2CardBody } from './DomainSurfaceWave2Cards';
import { createCardTextInput, parseVec3InputText } from './DomainTubeCardBody';
import {
  attachSurfaceFeatureId,
  defaultSurfaceFeatureStr,
  makeSurfBanner,
  pickSurfaceFeatureFromScene,
  SURFACE_PICK_MASK,
  wireSurfaceCardLoop,
} from './SurfaceCardHelpers';

export function mountSurfaceDomainCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  closeCard: () => void
): DomainCardControllerHandle | null {
  if (!cardId.startsWith('surface.')) return null;

  // Snapshot active Sub-D cage selection BEFORE activateTool() transitions away from SubDEditMode!
  const initialCageSel = {
    mode: store.domainUi.subdCageSelection.value.mode,
    vertices: [...store.domainUi.subdCageSelection.value.vertices],
    edges: store.domainUi.subdCageSelection.value.edges.map(([a, b]) => [a, b] as const),
    faces: [...store.domainUi.subdCageSelection.value.faces],
  };

  const w1Adv = mountSurfaceWave1AdvCardBody(cardId, bodyEl, store, closeCard, initialCageSel);
  if (w1Adv) return w1Adv;
  const w2 = mountSurfaceWave2CardBody(cardId, bodyEl, store, closeCard, initialCageSel);
  if (w2) return w2;

  // 1. Sub-D Primitive (CurvedPatch / Plane / Box / Cylinder / CurvedBoxWithEVs / CylindricalFairing)
  if (cardId === 'surface.subd_primitive') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Create Sub-D Primitive fairing patch or closed cage.');
    const kindSel = makeSelect(
      ['CurvedPatch', 'Plane', 'Box', 'Cylinder', 'CurvedBoxWithEVs', 'CylindricalFairing'],
      'CurvedPatch',
      'surf-prim-kind'
    );
    const nameInp = createCardTextInput('SubDFairing', 'surf-prim-name');
    const sxInp = createCardTextInput('200 mm', 'surf-prim-sx');
    const syInp = createCardTextInput('150 mm', 'surf-prim-sy');
    const szInp = createCardTextInput('80 mm', 'surf-prim-sz');
    const radInp = createCardTextInput('60 mm', 'surf-prim-radius');
    const hInp = createCardTextInput('160 mm', 'surf-prim-height');
    const nxInp = createCardTextInput('4', 'surf-prim-nx');
    const nyInp = createCardTextInput('4', 'surf-prim-ny');
    const nzInp = createCardTextInput('2', 'surf-prim-nz');
    const rSegInp = createCardTextInput('12', 'surf-prim-rsegs');
    const hSegInp = createCardTextInput('4', 'surf-prim-hsegs');
    const capChk = makeCheckbox(false, 'surf-prim-capped');
    const bulgeInp = createCardTextInput('18 mm', 'surf-prim-bulge');
    const ctrInp = createCardTextInput('0, 0, 0', 'surf-prim-center');
    const openChk = makeCheckbox(true, 'surf-prim-keep-open');
    const presetSel = makeSelect(['Normal', 'Fast', 'High', 'OneToOne'], 'Normal', 'surf-prim-preset');
    const banner = makeSurfBanner('Live Ghost Preview active — press OK (Enter) to create Sub-D Primitive.');

    const cylWrap = document.createElement('div');
    cylWrap.className = 'tc-surf-sub-group';
    appendFields(cylWrap, [['Radius (mm)', radInp], ['Height (mm)', hInp], ['Radial Segs (Cylinder)', rSegInp], ['Height Segs (Cylinder)', hSegInp], ['Capped Ends (Cylinder)', capChk]]);
    const boxWrap = document.createElement('div');
    boxWrap.className = 'tc-surf-sub-group';
    appendFields(boxWrap, [['Size Z (mm)', szInp], ['Quads NZ (Box)', nzInp]]);

    appendFields(bodyEl, [
      ['Primitive Kind', kindSel], ['Feature Name', nameInp],
      ['Size X (mm)', sxInp], ['Size Y (mm)', syInp],
      ['Quads NX', nxInp], ['Quads NY', nyInp],
      ['Crown Bulge (mm)', bulgeInp], ['Center (x, y, z mm)', ctrInp],
      ['Keep Open Shell', openChk], ['B-Rep Pack Preset', presetSel],
    ]);
    bodyEl.append(boxWrap, cylWrap, banner);

    const syncVis = () => {
      const k = kindSel.value;
      cylWrap.style.display = k === 'Cylinder' || k === 'CylindricalFairing' ? 'flex' : 'none';
      boxWrap.style.display = k === 'Box' || k === 'CurvedBoxWithEVs' ? 'flex' : 'none';
    };

    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_primitive',
      opName: () => nameInp.value.trim() || 'SubDFairing',
      banner,
      inputs: [kindSel, nameInp, sxInp, syInp, szInp, radInp, hInp, nxInp, nyInp, nzInp, rSegInp, hSegInp, capChk, bulgeInp, ctrInp, openChk, presetSel],
      onSyncVisibility: syncVis,
      buildParams: () => {
        const sx = evalNumExpr(sxInp, 'mm'), sy = evalNumExpr(syInp, 'mm'), sz = evalNumExpr(szInp, 'mm');
        const r = evalNumExpr(radInp, 'mm'), h = evalNumExpr(hInp, 'mm'), b = evalNumExpr(bulgeInp, 'mm');
        const nx = parseStrictInt(nxInp.value), ny = parseStrictInt(nyInp.value), nz = parseStrictInt(nzInp.value);
        const rs = parseStrictInt(rSegInp.value), hs = parseStrictInt(hSegInp.value);
        if (!sx || !sy || !sz || !r || !h || b === null || !nx || nx < 1 || !ny || ny < 1 || !nz || nz < 1 || !rs || rs < 4 || !hs || hs < 1) return null;
        return {
          params: {
            primitiveKind: pvStr(kindSel.value),
            sizeXMm: pvLen(sx, sxInp.value.trim()), sizeYMm: pvLen(sy, syInp.value.trim()), sizeZMm: pvLen(sz, szInp.value.trim()),
            radiusMm: pvLen(r), heightMm: pvLen(h), nx: pvInt(nx), ny: pvInt(ny), nz: pvInt(nz),
            radialSegs: pvInt(rs), heightSegs: pvInt(hs), capped: pvBool(capChk.checked),
            bulgeMm: pvLen(b, bulgeInp.value.trim()), center: pvVec3(parseVec3InputText(ctrInp.value, [0, 0, 0])),
            keepOpenShell: pvBool(openChk.checked), preset: pvStr(presetSel.value),
          },
        };
      },
      closeCard,
    });
  }

  // 2. Sub-D Loft
  if (cardId === 'surface.subd_loft') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Create smooth quad Sub-D Loft along multi-section profile loops.');
    const nameInp = createCardTextInput('SubDLoft', 'surf-loft-name');
    const lenInp = createCardTextInput('220 mm', 'surf-loft-len');
    const r0Inp = createCardTextInput('45 mm', 'surf-loft-r0');
    const r1Inp = createCardTextInput('65 mm', 'surf-loft-r1');
    const uInp = createCardTextInput('12', 'surf-loft-uspans');
    const vInp = createCardTextInput('2', 'surf-loft-vspans');
    const closedChk = makeCheckbox(false, 'surf-loft-closed');
    const openChk = makeCheckbox(true, 'surf-loft-open-shell');
    const banner = makeSurfBanner('Generates multi-section quad fairing loft.');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Loft Length (mm)', lenInp],
      ['Start Radius (mm)', r0Inp], ['End Radius (mm)', r1Inp],
      ['U Spans (6–32)', uInp], ['V Spans / Seg (1–16)', vInp],
      ['Closed Loop', closedChk], ['Keep Open Shell', openChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_loft',
      opName: () => nameInp.value.trim() || 'SubDLoft',
      banner,
      inputs: [nameInp, lenInp, r0Inp, r1Inp, uInp, vInp, closedChk, openChk],
      buildParams: () => {
        const len = evalNumExpr(lenInp, 'mm'), r0 = evalNumExpr(r0Inp, 'mm'), r1 = evalNumExpr(r1Inp, 'mm');
        const u = Math.trunc(Number(uInp.value)), v = Math.trunc(Number(vInp.value));
        if (!len || !r0 || !r1 || u < 4 || v < 1) return null;
        return {
          params: {
            lengthMm: pvLen(len), startRadiusMm: pvLen(r0), endRadiusMm: pvLen(r1),
            uSpans: pvInt(u), vSpansPerSeg: pvInt(v),
            closedLoop: pvBool(closedChk.checked), keepOpenShell: pvBool(openChk.checked),
          },
        };
      },
      closeCard,
    });
  }

  // 3. Sub-D Offset Wrap
  if (cardId === 'surface.subd_offset_wrap') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Wrap scan bounds or synthetic target with offset Sub-D envelope.');
    const nameInp = createCardTextInput('SubDOffsetWrap', 'surf-ow-name');
    const offInp = createCardTextInput('12 mm', 'surf-ow-offset');
    const quadsInp = createCardTextInput('120', 'surf-ow-quads');
    const covSel = makeSelect(['FullWrap', 'HalfSymmetry', 'TopHood'], 'FullWrap', 'surf-ow-cov');
    const symChk = makeCheckbox(false, 'surf-ow-sym');
    const bMinInp = createCardTextInput('-100, -80, -40', 'surf-ow-bmin');
    const bMaxInp = createCardTextInput('100, 80, 40', 'surf-ow-bmax');
    const useScanChk = makeCheckbox(Boolean(store.retainedSlod.value), 'surf-ow-use-scan');
    const banner = makeSurfBanner('Wraps STL Scan (if loaded) or explicit bounding box.');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Offset Clearance (mm)', offInp], ['Target Quads (12–800)', quadsInp],
      ['Coverage Mode', covSel], ['Use Symmetry Plane', symChk], ['Use Loaded STL Scan', useScanChk],
      ['Fallback Bounds Min', bMinInp], ['Fallback Bounds Max', bMaxInp],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.subd_offset_wrap',
      opName: () => nameInp.value.trim() || 'SubDOffsetWrap',
      banner,
      inputs: [nameInp, offInp, quadsInp, covSel, symChk, useScanChk, bMinInp, bMaxInp],
      buildParams: () => {
        const off = evalNumExpr(offInp, 'mm'), tq = Math.trunc(Number(quadsInp.value));
        if (off === null || tq < 12) return null;
        const params: ParamBagJson = {
          offsetMm: pvLen(off), targetQuads: pvInt(tq), coverage: pvStr(covSel.value),
          useSymmetryPlane: pvBool(symChk.checked),
        };
        if (!useScanChk.checked) {
          params.boundsMin = pvVec3(parseVec3InputText(bMinInp.value, [-100, -80, -40]));
          params.boundsMax = pvVec3(parseVec3InputText(bMaxInp.value, [100, 80, 40]));
        }
        return { params };
      },
      closeCard,
    });
  }

  // 4. Smart Scan ROI (Box / PlaneCut / CurvedSurfaceFlood)
  if (cardId === 'surface.scan_roi' || cardId === 'surface.scan_smart_roi') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Define Smart Scan ROI (Box / PlaneCut / CurvedSurfaceFlood).');
    const modeSel = makeSelect(['Box', 'PlaneCut', 'CurvedSurfaceFlood'], 'Box', 'surf-roi-mode');
    const minInp = createCardTextInput('-250, -250, -250', 'surf-roi-min');
    const maxInp = createCardTextInput('250, 250, 250', 'surf-roi-max');
    const seedInp = createCardTextInput('0, 0, 0', 'surf-roi-seed');
    const normInp = createCardTextInput('0, 0, 1', 'surf-roi-normal');
    const dihInp = createCardTextInput('18 deg', 'surf-roi-dihedral');
    const keepHolesChk = makeCheckbox(true, 'surf-roi-keep-holes');
    const banner = makeSurfBanner('Click STL scan to set seed/plane origin, then press OK.');
    appendFields(bodyEl, [
      ['ROI Extraction Mode', modeSel], ['Box Min (x, y, z mm)', minInp], ['Box Max (x, y, z mm)', maxInp],
      ['Seed / Plane Origin', seedInp], ['Plane Normal', normInp],
      ['Max Dihedral (Flood, deg)', dihInp], ['Preserve Non-Pinhole Holes', keepHolesChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.scan_smart_roi',
      opName: 'SmartScanROI',
      banner,
      inputs: [modeSel, minInp, maxInp, seedInp, normInp, dihInp, keepHolesChk],
      enableGhost: false,
      onScenePick: (p) => {
        seedInp.value = p.pointWorld.map((v) => v.toFixed(1)).join(', ');
        if (p.normalWorld) normInp.value = p.normalWorld.map((v) => v.toFixed(3)).join(', ');
        return true;
      },
      buildParams: () => {
        const dih = evalNumExpr(dihInp, 'deg');
        if (dih === null) return null;
        const params: ParamBagJson = { mode: pvStr(modeSel.value), preserveHoles: pvBool(keepHolesChk.checked) };
        if (modeSel.value === 'Box') {
          params.minMm = pvVec3(parseVec3InputText(minInp.value, [-250, -250, -250]));
          params.maxMm = pvVec3(parseVec3InputText(maxInp.value, [250, 250, 250]));
        } else if (modeSel.value === 'PlaneCut') {
          params.planeOrigin = pvVec3(parseVec3InputText(seedInp.value, [0, 0, 0]));
          params.planeNormal = pvVec3(parseVec3InputText(normInp.value, [0, 0, 1]));
        } else {
          params.seedPoint = pvVec3(parseVec3InputText(seedInp.value, [0, 0, 0]));
          params.maxDihedralDeg = pvAng(dih);
        }
        return { params };
      },
      closeCard,
    });
  }

  // 5. Auto-Quad Wrap
  if (cardId === 'surface.auto_quad_wrap') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Auto-retopologize STL scan (or synthetic preset) into clean Sub-D quads.');
    const nameInp = createCardTextInput('AutoQuadWrap', 'surf-aq-name');
    const facesInp = createCardTextInput('180', 'surf-aq-faces');
    const crInp = createCardTextInput('35 deg', 'surf-aq-crease');
    const pureChk = makeCheckbox(true, 'surf-aq-pure');
    const alignChk = makeCheckbox(true, 'surf-aq-align');
    const symChk = makeCheckbox(false, 'surf-aq-sym');
    const synSel = makeSelect(['(Loaded STL Scan)', 'CurvedPatch', 'CylindricalFairing'], store.retainedSlod.value ? '(Loaded STL Scan)' : 'CurvedPatch', 'surf-aq-synth');
    const banner = makeSurfBanner('Deterministic InstantMeshes quad retopology (pure quads).');
    appendFields(bodyEl, [
      ['Feature Name', nameInp], ['Target Quads (16–2000)', facesInp], ['Crease Angle (deg)', crInp],
      ['Pure Quad Output', pureChk], ['Align to Boundaries', alignChk], ['Symmetry Guide', symChk],
      ['Source Mesh', synSel],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.auto_quad_wrap',
      opName: () => nameInp.value.trim() || 'AutoQuadWrap',
      banner,
      inputs: [nameInp, facesInp, crInp, pureChk, alignChk, symChk, synSel],
      enableGhost: false,
      buildParams: () => {
        const tf = Math.trunc(Number(facesInp.value)), cr = evalNumExpr(crInp, 'deg');
        if (tf < 16 || cr === null) return null;
        const params: ParamBagJson = {
          targetFaces: pvInt(tf), creaseAngleDeg: pvAng(cr), pureQuad: pvBool(pureChk.checked),
          alignToBoundaries: pvBool(alignChk.checked), useSymmetryGuide: pvBool(symChk.checked),
        };
        if (synSel.value !== '(Loaded STL Scan)') params.syntheticPreset = pvStr(synSel.value);
        return { params };
      },
      closeCard,
    });
  }

  // 6. Crease Edges
  if (cardId === 'surface.crease_edges') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Apply semi-sharp or hard crease to Sub-D boundary or picked edges.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-crease-fid');
    const preEdges = initialCageSel.edges.map(([a, b]) => `${a}-${b}`).join(', ');
    const selMode = makeSelect(['Boundary', 'All', 'Explicit'], preEdges ? 'Explicit' : 'Boundary', 'surf-crease-mode');
    const edgesInp = createCardTextInput(preEdges, 'surf-crease-edges');
    const pctInp = createCardTextInput('80', 'surf-crease-pct');
    const dartChk = makeCheckbox(true, 'surf-crease-darts');
    const banner = makeSurfBanner('Renders purple crease overlay (#A855F7) live on Sub-D surface.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Edge Selection', selMode],
      ['Explicit Edges (e.g. 0-1, 1-2)', edgesInp], ['Sharpness % (0–100)', pctInp],
      ['Auto-Fade Dart Tips', dartChk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.crease_edges',
      opName: 'SubDCreaseEdges',
      banner,
      inputs: [fidInp, selMode, edgesInp, pctInp, dartChk],
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const pct = parseStrictNumber(pctInp.value);
        if (pct === null || pct < 0 || pct > 100) return null;
        const params: ParamBagJson = {
          selectionMode: pvStr(selMode.value), creasePercent: pvLen(pct), autoFadeDartTips: pvBool(dartChk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        if (selMode.value === 'Explicit') {
          const pairs = parseEdgePairsText(edgesInp.value);
          if (pairs.length === 0) return null;
          params.edgesJson = pvStr(JSON.stringify(pairs));
        }
        return { params };
      },
      closeCard,
    });
  }

  // 7. Live Symmetry Plane
  if (cardId === 'surface.symmetry' || cardId === 'surface.live_symmetry') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Enable Live Symmetry (MirrorDuplicate or InternalSymmetry) with G1 centerline lock.');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-sym-fid');
    const planeSel = makeSelect(['YZ', 'XZ', 'XY'], 'YZ', 'surf-sym-plane');
    const modeSel = makeSelect(['InternalSymmetry', 'MirrorDuplicate'], 'InternalSymmetry', 'surf-sym-mode');
    const origInp = createCardTextInput('0, 0, 0', 'surf-sym-origin');
    const weldInp = createCardTextInput('0.5 mm', 'surf-sym-weld');
    const g1Chk = makeCheckbox(true, 'surf-sym-g1');
    const banner = makeSurfBanner('Keeps bilateral vehicle symmetry live during Triad edits.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Symmetry Plane', planeSel], ['Symmetry Mode', modeSel],
      ['Plane Origin (x, y, z mm)', origInp], ['Centerline Weld Tol (mm)', weldInp], ['Lock G1 Tangent', g1Chk],
    ]);
    bodyEl.appendChild(banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.live_symmetry',
      opName: 'LiveSymmetry',
      banner,
      inputs: [fidInp, planeSel, modeSel, origInp, weldInp, g1Chk],
      onScenePick: (p) => pickSurfaceFeatureFromScene(store, p, fidInp),
      buildParams: () => {
        const w = evalNumExpr(weldInp, 'mm');
        if (!w || w <= 0) return null;
        const params: ParamBagJson = {
          planeName: pvStr(planeSel.value), mode: pvStr(modeSel.value),
          origin: pvVec3(parseVec3InputText(origInp.value, [0, 0, 0])),
          weldToleranceMm: pvLen(w), lockG1Tangent: pvBool(g1Chk.checked),
        };
        attachSurfaceFeatureId(params, fidInp.value);
        return { params };
      },
      closeCard,
    });
  }

  // 8. Flatten Mounting Pad
  if (cardId === 'surface.flatten_pad') {
    store.fsm.activateTool(cardId, SURFACE_PICK_MASK, 'Flatten Sub-D quad region into exact planar mounting pad (pick DatumPlane for ExplicitPlane).');
    const fidInp = createCardTextInput(defaultSurfaceFeatureStr(store), 'surf-flat-fid');
    const modeSel = makeSelect(['BestFit', 'WorldZ', 'WorldX', 'WorldY', 'ExplicitPlane'], 'BestFit', 'surf-flat-mode');
    const cenInp = createCardTextInput('0, 0, 0', 'surf-flat-center');
    const radInp = createCardTextInput('35 mm', 'surf-flat-radius');
    const facesInp = createCardTextInput(initialCageSel.faces.join(', '), 'surf-flat-faces');
    const plOrigInp = createCardTextInput('0, 0, 0', 'surf-flat-plane-orig');
    const plNormInp = createCardTextInput('0, 0, 1', 'surf-flat-plane-norm');
    const tagChk = makeCheckbox(true, 'surf-flat-tag');
    const planeWrap = document.createElement('div');
    planeWrap.className = 'tc-surf-sub-group';
    appendFields(planeWrap, [['Explicit Plane Origin', plOrigInp], ['Explicit Plane Normal', plNormInp]]);
    const banner = makeSurfBanner('Tags flattened quads as SubDFlatPad for direct bracket/boss sketching.');
    appendFields(bodyEl, [
      ['Target Surface ID', fidInp], ['Flatten Plane Mode', modeSel],
      ['Region Center (x, y, z mm)', cenInp], ['Region Radius (mm)', radInp],
      ['Explicit Face Indices (optional)', facesInp], ['Tag as SubDFlatPad', tagChk],
    ]);
    bodyEl.append(planeWrap, banner);
    return wireSurfaceCardLoop({
      store,
      opId: 'surface.flatten_pad',
      opName: 'FlattenMountingPad',
      banner,
      inputs: [fidInp, modeSel, cenInp, radInp, facesInp, plOrigInp, plNormInp, tagChk],
      onSyncVisibility: () => { planeWrap.style.display = modeSel.value === 'ExplicitPlane' ? 'flex' : 'none'; },
      onScenePick: (p) => {
        if ((p.category === 'DatumPlane' || p.category === 'SolidFace') && p.normalWorld && modeSel.value === 'ExplicitPlane') {
          plOrigInp.value = p.pointWorld.map((v) => v.toFixed(2)).join(', ');
          plNormInp.value = p.normalWorld.map((v) => v.toFixed(4)).join(', ');
          return true;
        }
        if (pickSurfaceFeatureFromScene(store, p, fidInp)) return true;
        cenInp.value = p.pointWorld.map((v) => v.toFixed(1)).join(', ');
        return true;
      },
      buildParams: () => {
        const r = evalNumExpr(radInp, 'mm');
        if (!r || r <= 0) return null;
        const params: ParamBagJson = {
          mode: pvStr(modeSel.value),
          regionCenter: pvVec3(parseVec3InputText(cenInp.value, [0, 0, 0])),
          regionRadiusMm: pvLen(r),
          tagAsSubDFlatPad: pvBool(tagChk.checked),
        };
        if (modeSel.value === 'ExplicitPlane') {
          params.planeOrigin = pvVec3(parseVec3InputText(plOrigInp.value, [0, 0, 0]));
          params.planeNormal = pvVec3(parseVec3InputText(plNormInp.value, [0, 0, 1]));
        }
        const fs = parseIntListStrict(facesInp.value);
        if (fs.length > 0) params.faceIndices = pvObjList(fs);
        attachSurfaceFeatureId(params, fidInp.value);
        return { params };
      },
      closeCard,
    });
  }

  return null;
}
