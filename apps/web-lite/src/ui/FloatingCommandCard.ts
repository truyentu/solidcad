// apps/web-lite/src/ui/FloatingCommandCard.ts
// Zone 4: Schema-Driven FloatingCommandCard for all 17 Solid Features (Create & Edit) + DomainOp Delegation (<= 450 lines).

import type { FeatureDefSchema } from '../protocol/KernelTypes';
import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { ActiveCommandCardState, WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchController2D } from '../tools/SketchTools2D';
import {
  allowedTargetsToSelectionMask,
  applyScenePickToSchemaValues,
  buildCanonicalParamBag,
  evaluateFeatureFieldVisibility,
  isSchemaPickField,
  isSchemaPickSatisfied,
} from '../tools/SolidFeatureTools';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import type { ViewportGizmos } from '../viewport/ViewportGizmos';
import { mountDomainCommandCardBody, type DomainCardControllerHandle } from './DomainCommandCardBody';
import {
  attachDraggableCardHeader,
  buildPickSlotFieldElement,
  syncSolidFeatureGizmos,
} from './FloatingCommandCardHelpers';

export class FloatingCommandCard {
  readonly root = document.createElement('section');
  private readonly titleEl = document.createElement('span');
  private readonly bodyEl = document.createElement('div');
  private readonly bannerEl = document.createElement('div');
  private readonly okBtn = document.createElement('button');
  private readonly cancelBtn = document.createElement('button');

  private currentDef: FeatureDefSchema | null = null;
  private values: Record<string, unknown> = {};
  private expressions: Record<string, string> = {};
  private invalidKeys = new Set<string>();
  private activePickSlotKey: string | null = null;
  private socketLengthMm = 45;
  private gizmoDragBaseDepthMm: number | null = null;
  private domainHandle: DomainCardControllerHandle | null = null;
  private readonly dragHeaderCtrl: { resetToDefaultCorner: () => void; clampToViewport: () => void };

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly gizmos: ViewportGizmos,
    private readonly sketchCtrl: SketchController2D
  ) {
    this.root.className = 'tc-command-card';
    this.root.style.display = 'none';
    this.root.setAttribute('data-testid', 'zone-command-card');

    const hdr = document.createElement('div');
    hdr.className = 'tc-card-header';
    const closeX = document.createElement('button');
    closeX.className = 'tc-btn-secondary';
    closeX.style.padding = '1px 6px';
    closeX.textContent = '✕';
    closeX.onclick = () => void this.cancel();
    hdr.append(this.titleEl, closeX);
    this.dragHeaderCtrl = attachDraggableCardHeader(this.root, hdr);
    window.addEventListener('resize', () => this.dragHeaderCtrl.clampToViewport());

    this.bodyEl.className = 'tc-card-body';
    this.bannerEl.className = 'tc-card-banner ok';
    this.bannerEl.setAttribute('data-testid', 'card-live-banner');

    const footer = document.createElement('div');
    footer.className = 'tc-card-footer';
    this.cancelBtn.className = 'tc-btn-secondary';
    this.cancelBtn.setAttribute('data-testid', 'card-btn-cancel');
    this.cancelBtn.textContent = 'Cancel (Esc)';
    this.cancelBtn.onclick = () => void this.cancel();

    this.okBtn.className = 'tc-btn-primary';
    this.okBtn.setAttribute('data-testid', 'card-btn-ok');
    this.okBtn.textContent = 'OK (Enter)';
    this.okBtn.onclick = () => void this.commit();
    footer.append(this.cancelBtn, this.okBtn);

    this.root.append(hdr, this.bodyEl, footer);

    store.activeCard.subscribe((card) => this.mountCard(card));
    store.liveCardError.subscribe(() => this.refreshBannerState());
    store.lastVerifyReport.subscribe(() => this.refreshBannerState());
  }

  private closeCardInternal(expectedCard?: ActiveCommandCardState | null): void {
    if (expectedCard !== undefined && this.store.activeCard.value !== expectedCard) return;
    this.domainHandle = null;
    this.currentDef = null;
    this.activePickSlotKey = null;
    this.invalidKeys.clear();
    this.gizmos.clearAll();
    this.store.activeCard.value = null;
    this.store.fsm.returnToIdle();
  }

  private mountCard(card: ActiveCommandCardState | null): void {
    const prevHandle = this.domainHandle;
    const hadPrevCard = prevHandle !== null || this.currentDef !== null;
    prevHandle?.dispose?.();
    if (hadPrevCard) {
      void this.store.clearGhostPreview(false);
    }

    this.bodyEl.innerHTML = '';
    this.gizmos.clearAll();
    this.domainHandle = null;
    this.currentDef = null;
    this.invalidKeys.clear();
    this.activePickSlotKey = null;

    if (!card) {
      this.root.style.display = 'none';
      return;
    }

    this.titleEl.textContent = card.title;
    this.root.style.display = 'flex';

    if (card.mode === 'DomainOp') {
      this.okBtn.disabled = false;
      this.domainHandle = mountDomainCommandCardBody(
        card.typeId,
        this.bodyEl,
        this.store,
        this.sceneMgr,
        this.gizmos,
        this.sketchCtrl,
        () => this.closeCardInternal(card)
      );
      if (this.store.fsm.mode.value === 'SubDEditMode') {
        this.store.fsm.exitSubDEditMode();
      }
      this.dragHeaderCtrl.clampToViewport();
      return;
    }

    const def = this.store.catalogs.value?.featureSchema.features.find((f) => f.typeId === card.typeId) ?? null;
    if (!def) {
      this.root.style.display = 'none';
      return;
    }

    this.currentDef = def;
    this.values = { ...(card.initialParams ?? {}) };
    this.expressions = {};
    for (const ps of def.parameters) {
      if ((ps.kind === 'LengthMm' || ps.kind === 'AngleDeg') && typeof this.values[ps.key] === 'string') {
        const rawStr = String(this.values[ps.key]);
        this.expressions[ps.key] = rawStr;
        const ev = evaluateParamExpression(rawStr, ps.kind === 'AngleDeg' ? 'deg' : 'mm');
        if (ev.ok) this.values[ps.key] = ev.value;
      }
    }

    this.renderSchemaBody(card.mode);
    void this.runSchemaGhostPreview();
  }

  private renderSchemaBody(mode: 'Create' | 'Edit'): void {
    const def = this.currentDef;
    if (!def) return;
    this.bodyEl.innerHTML = '';

    const evaluated = evaluateFeatureFieldVisibility(def, mode, this.values);

    if (!this.activePickSlotKey) {
      for (const f of evaluated) {
        if (!f.visible || f.readOnly || f.requiredPickMin <= 0) continue;
        if (isSchemaPickField(f.schema) && !isSchemaPickSatisfied(f.schema, this.values[f.schema.key], f.requiredPickMin)) {
          this.activePickSlotKey = f.schema.key;
          break;
        }
      }
    }
    this.syncPickMask();

    for (const f of evaluated) {
      if (!f.visible) continue;
      const ps = f.schema;
      const row = document.createElement('div');
      row.className = 'tc-field-row';
      const lbl = document.createElement('label');
      lbl.className = 'tc-field-label';
      lbl.textContent = `${ps.displayLabel}${ps.unit ? ` (${ps.unit})` : ''}`;
      row.appendChild(lbl);

      if (isSchemaPickField(ps)) {
        const slot = buildPickSlotFieldElement({
          ps,
          values: this.values,
          isActive: this.activePickSlotKey === ps.key && !f.readOnly,
          readOnly: f.readOnly,
          onActivateSlot: () => {
            this.activePickSlotKey = ps.key;
            this.renderSchemaBody(mode);
          },
          onMutated: () => {
            this.activePickSlotKey = ps.key;
            this.renderSchemaBody(mode);
            if (!this.okBtn.disabled) void this.runSchemaGhostPreview();
            else void this.store.clearGhostPreview(false);
          },
        });
        row.appendChild(slot);
      } else if (ps.kind === 'Boolean') {
        const chk = document.createElement('input');
        chk.type = 'checkbox';
        chk.checked = Boolean(this.values[ps.key]);
        chk.disabled = f.readOnly;
        chk.setAttribute('data-testid', `card-input-${ps.key}`);
        chk.onchange = () => {
          this.values[ps.key] = chk.checked;
          if (ps.key === 'filletAllEdges' || ps.key === 'chamferAllEdges' || ps.key === 'hollowCavity') {
            this.renderSchemaBody(mode);
          }
          void this.runSchemaGhostPreview();
        };
        row.appendChild(chk);
      } else if (ps.kind === 'EnumChoice') {
        const sel = document.createElement('select');
        sel.className = 'tc-input';
        sel.disabled = f.readOnly;
        sel.setAttribute('data-testid', `card-select-${ps.key}`);
        for (const opt of ps.enumOptions ?? []) {
          const o = document.createElement('option');
          o.value = opt;
          o.textContent = opt;
          if (opt === String(this.values[ps.key] ?? '')) o.selected = true;
          sel.appendChild(o);
        }
        sel.onchange = () => {
          this.values[ps.key] = sel.value;
          this.renderSchemaBody(mode);
          void this.runSchemaGhostPreview();
        };
        row.appendChild(sel);
      } else if (ps.kind === 'LengthMm' || ps.kind === 'AngleDeg' || ps.kind === 'Integer') {
        const inp = document.createElement('input');
        inp.className = 'tc-input';
        inp.disabled = f.readOnly;
        inp.setAttribute('data-testid', `card-input-${ps.key}`);
        inp.value = this.expressions[ps.key] ?? String(this.values[ps.key] ?? 0);
        inp.oninput = () => {
          const raw = inp.value;
          if (ps.kind === 'Integer') {
            const n = Number(raw);
            if (!Number.isFinite(n)) {
              this.invalidKeys.add(ps.key);
              inp.classList.add('invalid');
            } else {
              this.invalidKeys.delete(ps.key);
              inp.classList.remove('invalid');
              this.values[ps.key] = Math.round(n);
              void this.runSchemaGhostPreview();
            }
          } else {
            const ev = evaluateParamExpression(raw, ps.kind === 'AngleDeg' ? 'deg' : 'mm');
            if (!ev.ok || ev.value < (ps.min ?? -1e9) || ev.value > (ps.max ?? 1e9)) {
              this.invalidKeys.add(ps.key);
              inp.classList.add('invalid');
            } else {
              this.invalidKeys.delete(ps.key);
              inp.classList.remove('invalid');
              this.values[ps.key] = ev.value;
              this.expressions[ps.key] = raw.trim();
              void this.runSchemaGhostPreview();
            }
          }
          this.updateOkButtonEnabled(mode);
        };
        row.appendChild(inp);
      } else {
        const inp = document.createElement('input');
        inp.className = 'tc-input';
        inp.disabled = f.readOnly;
        inp.setAttribute('data-testid', `card-input-${ps.key}`);
        inp.value = Array.isArray(this.values[ps.key]) ? (this.values[ps.key] as unknown[]).join(', ') : String(this.values[ps.key] ?? '');
        inp.oninput = () => {
          if (ps.kind === 'Vec3Mm') {
            const parts = inp.value.split(/[,\s]+/).map(Number);
            if (parts.length >= 3 && parts.slice(0, 3).every(Number.isFinite)) {
              this.values[ps.key] = [parts[0], parts[1], parts[2]];
              void this.runSchemaGhostPreview();
            }
          } else {
            this.values[ps.key] = inp.value;
            void this.runSchemaGhostPreview();
          }
        };
        row.appendChild(inp);
      }
      this.bodyEl.appendChild(row);
    }

    this.bodyEl.appendChild(this.bannerEl);
    this.refreshBannerState();
    this.updateOkButtonEnabled(mode);
    this.syncFeatureGizmos();
    this.dragHeaderCtrl.clampToViewport();
  }

  private syncPickMask(): void {
    if (!this.currentDef) return;
    const ps = this.currentDef.parameters.find((p) => p.key === this.activePickSlotKey);
    const mask = ps
      ? allowedTargetsToSelectionMask(ps.allowedTargets, ps.kind, ps.key)
      : allowedTargetsToSelectionMask(undefined, '');
    this.store.fsm.activateTool(this.currentDef.typeId, mask, ps ? `Pick ${ps.displayLabel} in 3D Viewport.` : `Adjust ${this.currentDef.displayName} parameters.`);
  }

  private syncFeatureGizmos(): void {
    if (!this.currentDef) return;
    syncSolidFeatureGizmos({
      def: this.currentDef,
      values: this.values,
      expressions: this.expressions,
      bodyEl: this.bodyEl,
      store: this.store,
      sceneMgr: this.sceneMgr,
      gizmos: this.gizmos,
      defaultSocketLengthMm: this.socketLengthMm,
      getDragBaseDepthMm: () => this.gizmoDragBaseDepthMm,
      setDragBaseDepthMm: (d) => { this.gizmoDragBaseDepthMm = d; },
      onDepthDragged: () => void this.runSchemaGhostPreview(),
    });
  }

  private updateOkButtonEnabled(mode: 'Create' | 'Edit'): void {
    if (!this.currentDef || this.invalidKeys.size > 0) {
      this.okBtn.disabled = true;
      return;
    }
    for (const f of evaluateFeatureFieldVisibility(this.currentDef, mode, this.values)) {
      if (f.visible && !f.readOnly && isSchemaPickField(f.schema) && f.requiredPickMin > 0) {
        if (!isSchemaPickSatisfied(f.schema, this.values[f.schema.key], f.requiredPickMin)) {
          this.okBtn.disabled = true;
          return;
        }
      }
    }
    this.okBtn.disabled = false;
  }

  private refreshBannerState(): void {
    const err = this.store.liveCardError.value;
    if (err) {
      this.bannerEl.className = 'tc-card-banner err';
      this.bannerEl.textContent = `⚠️ ${err}`;
      return;
    }
    const vRep = this.store.lastVerifyReport.value;
    this.bannerEl.className = 'tc-card-banner ok';
    this.bannerEl.textContent = vRep
      ? `Ghost Preview OK — Verifier R = ${vRep.rewardTotal.toFixed(1)} / 10.0`
      : 'Ready — Press Enter to Commit, Esc to Cancel.';
  }

  handleScenePick(pick: PickedSceneEntity): boolean {
    if (!this.store.activeCard.value) return false;
    if (this.domainHandle) {
      this.domainHandle.onScenePick(pick);
      return true;
    }
    const def = this.currentDef;
    const mode = this.store.activeCard.value.mode === 'Edit' ? 'Edit' : 'Create';
    const ps = def?.parameters.find((p) => p.key === this.activePickSlotKey);
    if (!def || !ps) return false;

    const beforeSnap = JSON.stringify(this.values[ps.key] ?? null);
    if (applyScenePickToSchemaValues(ps, pick, this.values)) {
      this.activePickSlotKey = null;
    } else if (JSON.stringify(this.values[ps.key] ?? null) === beforeSnap) {
      return false;
    }
    this.renderSchemaBody(mode);
    if (!this.okBtn.disabled) void this.runSchemaGhostPreview();
    else void this.store.clearGhostPreview(false);
    return true;
  }

  private buildFeatureTransaction(): { actor: 'UserCard'; intentSummary: string; ops: Record<string, unknown>[] } | null {
    const card = this.store.activeCard.value;
    const def = this.currentDef;
    if (!card || !def) return null;
    if (card.mode === 'Edit' && typeof card.editFeatureId === 'number') {
      const existingNode = this.store.snapshot.value?.parametricDag.nodes.find((n) => n.id === card.editFeatureId);
      const beforeParams = existingNode?.params ?? {};
      const afterParams = buildCanonicalParamBag(def, this.values, this.expressions, beforeParams);
      return {
        actor: 'UserCard',
        intentSummary: `Edit ${def.displayName}`,
        ops: [{ op: 'UpdateFeatureParamsOp', featureId: card.editFeatureId, beforeParams, afterParams }],
      };
    }
    return {
      actor: 'UserCard',
      intentSummary: `Create ${def.displayName}`,
      ops: [{ op: 'CreateFeatureOp', featureId: -1, typeId: def.typeId, name: '', params: buildCanonicalParamBag(def, this.values, this.expressions) }],
    };
  }

  private async runSchemaGhostPreview(): Promise<void> {
    if (!this.store.activeCard.value || !this.currentDef || this.invalidKeys.size > 0 || this.okBtn.disabled) return;
    this.syncFeatureGizmos();
    const tx = this.buildFeatureTransaction();
    if (tx) await this.store.stageGhostTransaction(tx, false);
  }

  async commit(): Promise<boolean> {
    const cardAtStart = this.store.activeCard.value;
    if (this.domainHandle) return this.domainHandle.commit();
    const tx = this.buildFeatureTransaction();
    if (!tx || this.okBtn.disabled) return false;
    const res = await this.store.commitTransaction(tx, false);
    if (!res.ok) {
      this.refreshBannerState();
      return false;
    }
    this.closeCardInternal(cardAtStart);
    return true;
  }

  async cancel(): Promise<void> {
    const cardAtStart = this.store.activeCard.value;
    if (this.domainHandle) {
      await this.domainHandle.cancel();
      this.closeCardInternal(cardAtStart);
      return;
    }
    if (cardAtStart) await this.store.clearGhostPreview(false);
    this.closeCardInternal(cardAtStart);
  }
}
