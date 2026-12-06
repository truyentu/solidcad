// apps/web-lite/src/ui/AdaptiveMiniBarBuilder.ts
// Shapr3D Context-Aware Selection Mini-Bar & 2-Click Laser Notch Mini-Bar Builder (SPEC-WEB-P2-v1.0 §4.1, <= 450 lines).

import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import { openSolidFeatureCard } from '../tools/SolidFeatureTools';
import type { QuickNotchTwoClickController } from '../tools/TubeAndNotchTools';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';

export function populateAdaptiveMiniBar(opts: {
  miniBar: HTMLElement;
  store: WorkspaceStore;
  sceneMgr: ThreeSceneManager;
  sketchCtrl: SketchController2D;
  quickNotchCtrl: QuickNotchTwoClickController;
  onOpenCustomCard: (cardId: string, title: string) => void;
  onNormalTo: () => void;
}): boolean {
  const { miniBar, store, sceneMgr, sketchCtrl, quickNotchCtrl, onOpenCustomCard, onNormalTo } = opts;
  miniBar.innerHTML = '';

  // 1. Quick-Notch Mini-Bar after Click 2: [⇄ Flip Keep] [Mode: Cope|Miter] [Gap: 0.0 mm] [Laser: ID|OD] [✓]
  const notch = store.lastNotchSession.value;
  if (notch && !store.activeCard.value) {
    const flipBtn = document.createElement('button');
    flipBtn.className = 'tc-hud-btn';
    flipBtn.setAttribute('data-testid', 'notch-minibar-flip');
    flipBtn.textContent = '⇄ Flip Keep';
    flipBtn.onclick = () => void quickNotchCtrl.updateActiveNotchFromMiniBar({ flipKeepSide: !notch.flipKeepSide });

    const typeBtn = document.createElement('button');
    typeBtn.className = 'tc-hud-btn';
    typeBtn.setAttribute('data-testid', 'notch-minibar-type');
    typeBtn.textContent = `Mode: ${notch.notchType}`;
    typeBtn.onclick = () =>
      void quickNotchCtrl.updateActiveNotchFromMiniBar({
        notchType: notch.notchType === 'Cope' ? 'Miter' : 'Cope',
      });

    const gapWrap = document.createElement('label');
    gapWrap.className = 'tc-minibar-gap';
    gapWrap.textContent = 'Gap: ';
    const gapInp = document.createElement('input');
    gapInp.type = 'text';
    gapInp.className = 'tc-hud-input';
    gapInp.setAttribute('data-testid', 'notch-minibar-gap');
    gapInp.value = `${notch.weldGapMm.toFixed(1)}`;
    let gapDispatched = false;
    const applyGap = () => {
      if (gapDispatched) return;
      const ev = evaluateParamExpression(gapInp.value, 'mm');
      if (!ev.ok || ev.value < 0 || ev.value > 25) {
        gapInp.classList.add('invalid');
        return;
      }
      gapInp.classList.remove('invalid');
      if (Math.abs(ev.value - notch.weldGapMm) > 1e-6) {
        gapDispatched = true;
        void quickNotchCtrl.updateActiveNotchFromMiniBar({ weldGapMm: ev.value });
      }
    };
    gapInp.onchange = applyGap;
    gapInp.onkeydown = (ev) => {
      ev.stopPropagation();
      if (ev.key === 'Enter') {
        ev.preventDefault();
        applyGap();
      }
    };
    const gapUnit = document.createElement('span');
    gapUnit.textContent = ' mm';
    gapWrap.append(gapInp, gapUnit);

    const wallBtn = document.createElement('button');
    wallBtn.className = 'tc-hud-btn active';
    wallBtn.setAttribute('data-testid', 'notch-minibar-wall');
    wallBtn.textContent = notch.wallMode === 'InnerDiameter' ? 'Laser: ID (0 Pen)' : 'Saw: OD';
    wallBtn.onclick = () =>
      void quickNotchCtrl.updateActiveNotchFromMiniBar({
        wallMode: notch.wallMode === 'InnerDiameter' ? 'OuterDiameter' : 'InnerDiameter',
      });

    const doneBtn = document.createElement('button');
    doneBtn.className = 'tc-hud-btn';
    doneBtn.setAttribute('data-testid', 'notch-minibar-done');
    doneBtn.textContent = '✓';
    doneBtn.onclick = () => {
      store.lastNotchSession.value = null;
    };

    miniBar.append(flipBtn, typeBtn, gapWrap, wallBtn, doneBtn);
    return true;
  }

  // 2. Shapr3D Context-Aware Selection Mini-Bar (Idle3D without active CommandCard)
  const sel = store.selectedEntity.value;
  if (!sel || store.activeCard.value || store.fsm.mode.value !== 'Idle3D') {
    return false;
  }

  const addAction = (txt: string, testId: string, fn: () => void) => {
    const b = document.createElement('button');
    b.className = 'tc-hud-btn';
    b.setAttribute('data-testid', testId);
    b.textContent = txt;
    b.onclick = fn;
    miniBar.appendChild(b);
  };

  if (sel.category === 'DatumPlane') {
    addAction('✏️ Sketch Here', 'minibar-sketch-here', () => void sketchCtrl.createAndEnterSketchOnTarget(sel));
    addAction('✂️ Live Slice', 'minibar-live-slice', () => onOpenCustomCard('scan.set_live_section', 'Live Section Slice'));
    addAction('⇅ Offset Plane', 'minibar-offset-plane', () => onOpenCustomCard('datum.offset_plane', 'Construct Offset / Oblique Plane'));
    addAction('⌖ Normal', 'minibar-normal-to', onNormalTo);
  } else if (sel.category === 'SolidBody') {
    addAction('▢ Shell', 'minibar-shell', () => openSolidFeatureCard(store, 'solid.shell'));
    addAction('✂ Split Body', 'minibar-split-body', () => openSolidFeatureCard(store, 'solid.split_body'));
    addAction('∪ Boolean', 'minibar-boolean', () => openSolidFeatureCard(store, 'solid.boolean'));
  } else if (sel.category === 'SolidFace') {
    const isPlanarFace =
      sel.faceSlotIndex !== undefined
        ? sceneMgr.meshBuilder.currentBrep?.faceSlots[sel.faceSlotIndex]?.surfTypeEnum === 0
        : Boolean(sel.normalWorld);
    if (isPlanarFace) {
      addAction('✏️ Sketch Here', 'minibar-sketch-here', () => void sketchCtrl.createAndEnterSketchOnTarget(sel));
      addAction('✂️ Live Slice', 'minibar-live-slice', () => onOpenCustomCard('scan.set_live_section', 'Live Section Slice'));
      addAction('⇅ Offset Plane', 'minibar-offset-plane', () => onOpenCustomCard('datum.offset_plane', 'Construct Offset / Oblique Plane'));
    }
    addAction('↔ Offset Face', 'minibar-offset-face', () => openSolidFeatureCard(store, 'solid.offset_face'));
    addAction('◎ Hole Wizard', 'minibar-hole-wizard', () => openSolidFeatureCard(store, 'solid.hole_wizard'));
    addAction('▢ Shell', 'minibar-shell', () => openSolidFeatureCard(store, 'solid.shell'));
    if (isPlanarFace) {
      addAction('⌖ Normal', 'minibar-normal-to', onNormalTo);
    }
  } else if (sel.category === 'SolidEdge') {
    addAction('╭ Fillet', 'minibar-fillet', () => openSolidFeatureCard(store, 'solid.fillet'));
    addAction('⟋ Chamfer', 'minibar-chamfer', () => openSolidFeatureCard(store, 'solid.chamfer'));
  } else if (sel.category === 'SketchProfile' || sel.category === 'SketchCurve') {
    addAction('⬆ Extrude', 'minibar-extrude', () => openSolidFeatureCard(store, 'solid.extrude'));
    addAction('⬇ Cut-Extrude', 'minibar-cut-extrude', () => openSolidFeatureCard(store, 'solid.cut_extrude'));
    addAction('🔄 Revolve', 'minibar-revolve', () => openSolidFeatureCard(store, 'solid.revolve'));
  } else if (sel.category === 'TubeFace') {
    addAction('⚡ Quick Notch', 'minibar-quick-notch', () => quickNotchCtrl.activate());
    addAction('⬭ End Cap', 'minibar-end-cap', () => onOpenCustomCard('tube.end_cap', 'Tube End Cap'));
  }

  return miniBar.childElementCount > 0;
}
