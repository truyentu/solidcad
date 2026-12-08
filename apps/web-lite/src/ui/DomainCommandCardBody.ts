// apps/web-lite/src/ui/DomainCommandCardBody.ts
// Custom DomainOp Card Renderers (Scan Prep, Datum Fit/Stud, Live Slice, Sketch Dim, Measure & Tube delegate) (<= 450 lines).

import * as THREE from 'three';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import {
  commitDatumPlane,
  computeMeasure3D,
  executeScanDomainCommand,
  extractStudBoltAndCommit,
  fitCylinderAxisAndCommit,
  fitPlaneAtSeedAndPreview,
} from '../tools/ScanAndDatumTools';
import { SolveSpaceConstraintType, type SketchController2D } from '../tools/SketchTools2D';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import type { ViewportGizmos } from '../viewport/ViewportGizmos';
import { appendCardField, createCardTextInput, mountTubeDomainCardBody, parseVec3InputText } from './DomainTubeCardBody';
import { mountSheetMetalCardBody } from './DomainSheetMetalCardBody';
import { mountSurfaceDomainCardBody } from './DomainSurfaceWave1Cards';

export interface DomainCardControllerHandle {
  onScenePick: (pick: PickedSceneEntity) => void;
  commit: () => Promise<boolean>;
  cancel: () => Promise<void>;
  dispose?: () => void;
}

export function mountDomainCommandCardBody(
  cardId: string,
  bodyEl: HTMLElement,
  store: WorkspaceStore,
  sceneMgr: ThreeSceneManager,
  gizmos: ViewportGizmos,
  sketchCtrl: SketchController2D,
  closeCard: () => void
): DomainCardControllerHandle {
  const tubeCard = mountTubeDomainCardBody(cardId, bodyEl, store, closeCard);
  if (tubeCard) return tubeCard;
  const sheetCard = mountSheetMetalCardBody(cardId, bodyEl, store, closeCard);
  if (sheetCard) return sheetCard;
  const surfaceCard = mountSurfaceDomainCardBody(cardId, bodyEl, store, closeCard);
  if (surfaceCard) return surfaceCard;

  const banner = document.createElement('div');
  banner.className = 'tc-card-banner ok';
  banner.setAttribute('data-testid', 'domain-card-metrics');

  // 1. Fit Plane on STL Scan
  if (cardId === 'datum.fit_plane') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.StlSurface, 'Click STL surface region to fit least-squares Datum Plane.');
    const nameInp = createCardTextInput('ScanMountPlane', 'input-datum-plane-name');
    const radiusInp = createCardTextInput('35', 'input-fit-radius');
    let fittedOrigin: Vec3Tuple | null = null;
    let fittedNormal: Vec3Tuple | null = null;
    banner.textContent = 'Click any planar pad on the STL scan to preview Datum Plane + RMS.';
    appendCardField(bodyEl, 'Plane Name', nameInp);
    appendCardField(bodyEl, 'Search Radius (mm)', radiusInp);
    bodyEl.appendChild(banner);

    const runFitAt = async (pt: Vec3Tuple) => {
      const r = Math.max(5, Number(radiusInp.value) || 35);
      const res = await fitPlaneAtSeedAndPreview(store, pt, r);
      if (res.valid && res.originWorld && res.normalWorld) {
        fittedOrigin = res.originWorld;
        fittedNormal = res.normalWorld;
        banner.className = 'tc-card-banner ok';
        banner.textContent = `RMS = ${(res.rmsErrorMm ?? 0).toFixed(3)} mm | Inliers = ${res.inlierCount ?? 0}`;
      } else {
        banner.className = 'tc-card-banner err';
        banner.textContent = res.errorMessage ?? 'Fit failed — pick a flatter STL region.';
      }
    };

    return {
      onScenePick: (p) => void runFitAt(p.pointWorld),
      commit: async () => {
        if (!fittedOrigin || !fittedNormal) return false;
        const ok = await commitDatumPlane(store, nameInp.value.trim() || 'ScanPlane', fittedOrigin, fittedNormal);
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  // 2. Fit Cylinder Axis / 1-Click Stud Extractor
  if (cardId === 'datum.fit_cylinder' || cardId === 'datum.extract_stud') {
    const isStud = cardId === 'datum.extract_stud';
    store.fsm.activateTool(cardId, SelectionCategoryMask.StlSurface, `Click ${isStud ? 'stud/boss' : 'cylindrical tube'} on STL scan.`);
    const radiusInp = createCardTextInput(isStud ? '25' : '32', 'input-fit-cyl-radius');
    let lastPt: Vec3Tuple | null = null;
    banner.textContent = `Click STL ${isStud ? 'bolt/stud boss' : 'tube surface'} then press OK.`;
    appendCardField(bodyEl, 'Search Radius (mm)', radiusInp);
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p) => {
        lastPt = p.pointWorld;
        banner.textContent = `Seed [${p.pointWorld.map((v) => v.toFixed(1)).join(', ')}] ready — press OK.`;
      },
      commit: async () => {
        if (!lastPt) return false;
        const r = Math.max(5, Number(radiusInp.value) || 25);
        const res = isStud ? await extractStudBoltAndCommit(store, lastPt, r) : await fitCylinderAxisAndCommit(store, lastPt, r);
        if (!res.valid) return false;
        closeCard();
        return true;
      },
      cancel: async () => {},
    };
  }

  // 3. Construct Offset / Angle Datum Plane
  if (cardId === 'datum.offset_plane') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.DatumPlane | SelectionCategoryMask.PlanarFace, 'Select base Datum Plane or Planar Face.');
    const nameInp = createCardTextInput('OffsetPlane', 'input-offset-plane-name');
    const offsetInp = createCardTextInput('25 mm', 'input-offset-plane-dist');
    let baseOrigin: Vec3Tuple = store.selectedEntity.value?.pointWorld ?? [0, 0, 0];
    let baseNormal: Vec3Tuple = store.selectedEntity.value?.normalWorld ?? [0, 1, 0];
    appendCardField(bodyEl, 'Plane Name', nameInp);
    appendCardField(bodyEl, 'Offset Distance (expr)', offsetInp);
    const preview = async () => {
      const ev = evaluateParamExpression(offsetInp.value, 'mm');
      if (!ev.ok) return;
      const o: Vec3Tuple = [baseOrigin[0] + baseNormal[0] * ev.value, baseOrigin[1] + baseNormal[1] * ev.value, baseOrigin[2] + baseNormal[2] * ev.value];
      await store.stageGhostTransaction({
        actor: 'UserCard',
        intentSummary: 'Preview Offset Plane',
        ops: [{ op: 'CreateDatumPlaneOp', planeId: -1, name: nameInp.value || 'OffsetPlane', plane: { kind: 'Plane3D', val: { origin: [...o], normal: [...baseNormal] } } }],
      });
    };
    offsetInp.oninput = () => void preview();
    void preview();
    return {
      onScenePick: (p) => {
        if (p.normalWorld) {
          baseOrigin = p.pointWorld;
          baseNormal = p.normalWorld;
          void preview();
        }
      },
      commit: async () => {
        const ev = evaluateParamExpression(offsetInp.value, 'mm');
        if (!ev.ok) return false;
        const o: Vec3Tuple = [baseOrigin[0] + baseNormal[0] * ev.value, baseOrigin[1] + baseNormal[1] * ev.value, baseOrigin[2] + baseNormal[2] * ev.value];
        const ok = await commitDatumPlane(store, nameInp.value.trim() || 'OffsetPlane', o, baseNormal);
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => store.clearGhostPreview(false),
    };
  }

  // 4. Live Section Slice
  if (cardId === 'scan.set_live_section') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.DatumPlane | SelectionCategoryMask.PlanarFace, 'Pick a Datum Plane or adjust offset to slice STL.');
    let origin: Vec3Tuple = [0, 0, 0];
    let normal: Vec3Tuple = [0, 1, 0];
    if (store.selectedEntity.value?.normalWorld) {
      origin = store.selectedEntity.value.pointWorld;
      normal = store.selectedEntity.value.normalWorld;
    } else {
      const customPlanes = sceneMgr.meshBuilder.currentDatm?.planes.filter((p) => !p.isDefault) ?? [];
      if (customPlanes.length > 0) {
        origin = customPlanes[customPlanes.length - 1]!.origin;
        normal = customPlanes[customPlanes.length - 1]!.normal;
      }
    }
    const offsetInp = createCardTextInput('0', 'input-slice-offset');
    const clipChk = document.createElement('input');
    clipChk.type = 'checkbox';
    clipChk.setAttribute('data-testid', 'chk-slice-clip-cad');
    appendCardField(bodyEl, 'Offset Along Normal (mm)', offsetInp);
    appendCardField(bodyEl, 'Clip 3D CAD Bodies at Plane', clipChk);

    const buildShiftedOrigin = (): Vec3Tuple => {
      const d = Number(offsetInp.value) || 0;
      return [origin[0] + normal[0] * d, origin[1] + normal[1] * d, origin[2] + normal[2] * d];
    };
    const syncClip = () => {
      const o = buildShiftedOrigin();
      sceneMgr.setCadSectionClipPlane(
        clipChk.checked ? new THREE.Plane().setFromNormalAndCoplanarPoint(new THREE.Vector3(...normal).normalize(), new THREE.Vector3(...o)) : null
      );
    };
    offsetInp.oninput = syncClip;
    clipChk.onchange = syncClip;

    return {
      onScenePick: (p) => {
        if (p.normalWorld) {
          origin = p.pointWorld;
          normal = p.normalWorld;
          syncClip();
        }
      },
      commit: async () => {
        syncClip();
        const ok = await executeScanDomainCommand(store, 'scan.set_live_section', 'Live Section Slice', {
          active: true,
          originMm: buildShiftedOrigin(),
          normal,
          autoClip: clipChk.checked,
        });
        if (ok) closeCard();
        return ok;
      },
      cancel: async () => sceneMgr.setCadSectionClipPlane(null),
    };
  }

  // 5. Sketch Smart Dimension / Constraint Card
  if (cardId === 'sketch.constraint_dim') {
    const typeSel = document.createElement('select');
    typeSel.className = 'tc-input';
    typeSel.setAttribute('data-testid', 'select-sketch-constraint-type');
    const opts: [string, number][] = [
      ['Distance (mm)', SolveSpaceConstraintType.Distance],
      ['Diameter Ø (mm)', SolveSpaceConstraintType.Diameter],
      ['Radius R (mm)', SolveSpaceConstraintType.Radius],
      ['Angle (deg)', SolveSpaceConstraintType.Angle],
      ['Horizontal', SolveSpaceConstraintType.Horizontal],
      ['Vertical', SolveSpaceConstraintType.Vertical],
      ['Coincident', SolveSpaceConstraintType.Coincident],
      ['Parallel', SolveSpaceConstraintType.Parallel],
      ['Perpendicular', SolveSpaceConstraintType.Perpendicular],
      ['Equal', SolveSpaceConstraintType.Equal],
      ['Tangent', SolveSpaceConstraintType.Tangent],
      ['PointOnLine', SolveSpaceConstraintType.PointOnLine],
      ['Fixed', SolveSpaceConstraintType.Fixed],
    ];
    for (const [lbl, val] of opts) {
      const o = document.createElement('option');
      o.value = String(val);
      o.textContent = lbl;
      typeSel.appendChild(o);
    }
    const sk = store.activeSketch.value;
    const defaultE1 = sk?.snapshot.lines[0]?.id ?? sk?.snapshot.circles[0]?.id ?? 1;
    const e1Inp = createCardTextInput(String(defaultE1), 'input-sketch-dim-e1');
    const e2Inp = createCardTextInput('-1', 'input-sketch-dim-e2');
    const valInp = createCardTextInput('60 mm', 'input-sketch-dim-expr');
    let activeEntitySlot: 1 | 2 = 1;
    e1Inp.onfocus = () => { activeEntitySlot = 1; };
    e2Inp.onfocus = () => { activeEntitySlot = 2; };
    const isTwoEntityConstraint = (ct: number) =>
      ct === SolveSpaceConstraintType.Angle ||
      ct === SolveSpaceConstraintType.Coincident ||
      ct === SolveSpaceConstraintType.Parallel ||
      ct === SolveSpaceConstraintType.Perpendicular ||
      ct === SolveSpaceConstraintType.Equal ||
      ct === SolveSpaceConstraintType.Tangent ||
      ct === SolveSpaceConstraintType.PointOnLine;
    typeSel.onchange = () => { activeEntitySlot = 1; };
    appendCardField(bodyEl, 'Constraint / Dimension Type', typeSel);
    appendCardField(bodyEl, 'Entity 1 ID (or click in Sketch)', e1Inp);
    appendCardField(bodyEl, 'Entity 2 ID (-1 for single entity)', e2Inp);
    appendCardField(bodyEl, 'Dimension Value / Formula', valInp);
    banner.textContent = 'Supports unit math e.g. "80 / 2 + 20 mm" or "(90 - 37) deg".';
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p) => {
        if (!p.subId) return;
        const ct = Number(typeSel.value);
        if (activeEntitySlot === 2 && (isTwoEntityConstraint(ct) || ct === SolveSpaceConstraintType.Distance)) {
          e2Inp.value = String(p.subId);
          activeEntitySlot = 1;
        } else {
          e1Inp.value = String(p.subId);
          if (isTwoEntityConstraint(ct)) activeEntitySlot = 2;
        }
      },
      commit: async () => {
        const cType = Number(typeSel.value);
        const needsVal =
          cType === SolveSpaceConstraintType.Distance ||
          cType === SolveSpaceConstraintType.Diameter ||
          cType === SolveSpaceConstraintType.Radius ||
          cType === SolveSpaceConstraintType.Angle;
        const res = await sketchCtrl.addConstraintOrDimension(
          cType,
          Math.trunc(Number(e1Inp.value) || -1),
          Math.trunc(Number(e2Inp.value) || -1),
          needsVal ? valInp.value : undefined
        );
        if (!res.ok) {
          banner.className = 'tc-card-banner err';
          banner.textContent = res.error ?? 'Constraint failed.';
          return false;
        }
        closeCard();
        return true;
      },
      cancel: async () => {},
    };
  }

  // 6. 3D Measure
  if (cardId === 'inspect.measure') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.AllIdle, 'Click 2 or 3 points in 3D to measure Distance, ΔXYZ, Angle & 3-Pt Ø.');
    const pts: Vec3Tuple[] = [];
    banner.textContent = computeMeasure3D(pts).summary;
    bodyEl.appendChild(banner);
    return {
      onScenePick: (p) => {
        if (pts.length >= 3) pts.length = 0;
        pts.push(p.pointWorld);
        gizmos.setMeasureSegment(pts[0] ?? null, pts[1] ?? null);
        banner.textContent = computeMeasure3D(pts).summary;
      },
      commit: async () => {
        gizmos.clearAll();
        closeCard();
        return true;
      },
      cancel: async () => gizmos.clearAll(),
    };
  }

  // 7. Scan Crop Box / Caliper Scale / 3-2-1 Alignment / Symmetry Plane ICP
  const p1Inp = createCardTextInput('-200, -200, -200', 'input-scan-vec1');
  const p2Inp = createCardTextInput('200, 200, 200', 'input-scan-vec2');
  const numInp = createCardTextInput('100', 'input-scan-scalar');
  let pickCount = 0;
  if (cardId === 'scan.crop_box') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.StlSurface, 'Adjust Crop Box min/max or pick bounds on STL scan.');
    if (store.retainedSlod.value && store.latestTcms.value?.hasValidSceneBounds) {
      p1Inp.value = store.latestTcms.value.sceneBBoxMinMm.map((v) => v.toFixed(1)).join(', ');
      p2Inp.value = store.latestTcms.value.sceneBBoxMaxMm.map((v) => v.toFixed(1)).join(', ');
    }
    appendCardField(bodyEl, 'Crop Min (x, y, z mm)', p1Inp);
    appendCardField(bodyEl, 'Crop Max (x, y, z mm)', p2Inp);
    const syncBox = () => gizmos.setCropBoxPreview(parseVec3InputText(p1Inp.value, [-100, -100, -100]), parseVec3InputText(p2Inp.value, [100, 100, 100]));
    p1Inp.oninput = syncBox;
    p2Inp.oninput = syncBox;
    syncBox();
  } else if (cardId === 'scan.caliper_scale') {
    store.fsm.activateTool(cardId, SelectionCategoryMask.StlSurface, 'Click Reference Point A and Point B on STL scan.');
    appendCardField(bodyEl, 'Point A (mm)', p1Inp);
    appendCardField(bodyEl, 'Point B (mm)', p2Inp);
    appendCardField(bodyEl, 'True Reference Distance (mm)', numInp);
  } else {
    store.fsm.activateTool(cardId, SelectionCategoryMask.StlSurface, 'Click seed points on STL scan.');
    appendCardField(bodyEl, 'Seed Point 1 (mm)', p1Inp);
    appendCardField(bodyEl, 'Seed Point 2 / Normal Hint (mm)', p2Inp);
  }

  return {
    onScenePick: (p) => {
      const s = p.pointWorld.map((v) => v.toFixed(2)).join(', ');
      if (pickCount % 2 === 0) p1Inp.value = s;
      else p2Inp.value = s;
      pickCount++;
    },
    commit: async () => {
      gizmos.clearAll();
      let ok = false;
      if (cardId === 'scan.crop_box') {
        ok = await executeScanDomainCommand(store, 'scan.crop_box', 'Workzone Crop Box', {
          active: true,
          minMm: parseVec3InputText(p1Inp.value, [-200, -200, -200]),
          maxMm: parseVec3InputText(p2Inp.value, [200, 200, 200]),
        });
      } else if (cardId === 'scan.caliper_scale') {
        ok = await executeScanDomainCommand(store, 'scan.caliper_scale', '2-Pt Caliper Scale', {
          pointA: parseVec3InputText(p1Inp.value, [0, 0, 0]),
          pointB: parseVec3InputText(p2Inp.value, [100, 0, 0]),
          realDistanceMm: Math.max(0.1, Number(numInp.value) || 100),
        });
      } else if (cardId === 'scan.symmetry_plane') {
        ok = await executeScanDomainCommand(store, 'scan.symmetry_plane', 'Symmetry Plane ICP', {
          leftPoint: parseVec3InputText(p1Inp.value, [-50, 0, 0]),
          rightPoint: parseVec3InputText(p2Inp.value, [50, 0, 0]),
          icpIterations: 5,
        });
      } else {
        const a = parseVec3InputText(p1Inp.value, [0, 0, 0]);
        const b = parseVec3InputText(p2Inp.value, [100, 0, 0]);
        ok = await executeScanDomainCommand(store, 'scan.align_321', '3-2-1 Vehicle Alignment', {
          primaryPlaneNormal: [0, 0, 1],
          secondaryAxisDir: [b[0] - a[0] || 1, b[1] - a[1], b[2] - a[2]],
          originPoint: a,
        });
      }
      if (ok) closeCard();
      return ok;
    },
    cancel: async () => gizmos.clearAll(),
  };
}
