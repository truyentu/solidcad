// apps/web-lite/src/viewport/SubDInteractiveController.ts
// Orchestrates Sub-D Cage Overlay, Triad Gizmo, GLSL Surface Shaders, LOD Switching, Keep-Out Sync & Keyboard/Pointer Interaction (<= 450 lines).

import * as THREE from 'three';
import type { SurfaceCagePayload, SurfaceLodInfoResult } from '../protocol/DomainExtensionTypes';
import type { Vec3Tuple } from '../protocol/KernelTypes';
import { TcmsFlags } from '../protocol/TcmsDecoder';
import type { SurfaceShadeMode } from '../state/DomainUiState';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import { Signal } from '../state/Signals';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import { syncSurfaceKeepOutMeshVisibility } from '../ui/BrowserDomainSections';
import { attachSubDCageQuickOpsBar, type SubDCageQuickOpsHandle } from '../ui/SubDCageQuickOpsBar';
import { SubDCageOverlay, type SubDCageHoverState } from './SubDCageOverlay';
import {
  applySubDCageClickSelection,
  areCageSelectionsEqual,
  buildSubDLodTransaction,
  buildSubDMoveVerticesTransaction,
  computeLodSoftWarning,
  pruneSubDCageSelection,
  resolveSelectedCageVertexIndices,
  traceQuadEdgeLoop,
  type CageTopologyAnalysis,
  type LodSoftWarningInfo,
} from './SubDCageTopology';
import {
  applySurfaceHeatmapToBrepMesh,
  restoreSurfaceBrepColors,
  type DraftPullAxis,
  type ZebraOrientation,
} from './SurfaceInspectionShaders';
import { SubDTriadGizmo } from './SubDTriadGizmo';
import type { ThreeSceneManager } from './ThreeSceneManager';

export { computeLodSoftWarning, type LodSoftWarningInfo };

export function syncSurfaceHeatmapBucketVisibility(sceneMgr: ThreeSceneManager, visible: boolean): void {
  let changed = false;
  for (const child of sceneMgr.meshBuilder.bedgGroup.children) {
    if (child.userData.bedgBucket === 'surf_heatmap' && child.visible !== visible) {
      child.visible = visible;
      changed = true;
    }
  }
  if (changed) sceneMgr.requestRender();
}

export class SubDInteractiveController {
  readonly cageOverlay: SubDCageOverlay;
  readonly triadGizmo: SubDTriadGizmo;
  readonly activeCage = new Signal<SurfaceCagePayload | null>(null);
  readonly activeTopology = new Signal<CageTopologyAnalysis | null>(null);
  readonly lodInfo = new Signal<SurfaceLodInfoResult | null>(null);
  readonly zebraOrientation = new Signal<ZebraOrientation>('H');
  readonly draftPullAxis = new Signal<DraftPullAxis>('+Z');

  private fetchEpoch = 0;
  private lodInfoEpoch = 0;
  private cageDirty = true;
  private suppressNextTcmsRefresh = false;
  private suppressNextClick = false;
  private syncingFromTcms = false;
  private knownSubDIds = new Set<number>();
  private readonly quickOpsBar: SubDCageQuickOpsHandle;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    private readonly onDismissGhost: () => void,
    private readonly onOpenSurfaceCard?: (cardId: string, title: string) => void
  ) {
    this.cageOverlay = new SubDCageOverlay(sceneMgr.scene, () => sceneMgr.requestRender());
    this.triadGizmo = new SubDTriadGizmo(sceneMgr.scene, () => sceneMgr.requestRender(), {
      onPreviewDelta: (d) => this.cageOverlay.applyTransientVertexOffset(this.resolveSelectedVertexIndices(), d),
      onCommitDelta: (d) => void this.commitMoveDelta(d),
      onCancelDrag: () => this.cageOverlay.resetTransientOffsets(),
      onChangeFilterMode: (m) => this.setSelectionFilterMode(m),
      onSelectEdgeLoop: () => this.selectEdgeLoop(),
      onExitEditMode: () => this.store.fsm.exitSubDEditMode(),
    });
    this.quickOpsBar = attachSubDCageQuickOpsBar(this.triadGizmo.pillEl, store, this, onDismissGhost);
    sceneMgr.onBeforeRender((cam) => { if (this.triadGizmo.group.visible) this.triadGizmo.updateScaleForCamera(cam); });

    store.theme.subscribe((th) => this.cageOverlay.setThemeColors(th === 'dark-sky'), true);
    store.domainUi.surfaceShadeMode.subscribe((mode) => this.applyShadeMode(mode));
    store.domainUi.surfaceKeepOutVisible.subscribe((vis) => syncSurfaceKeepOutMeshVisibility(this.sceneMgr, vis));
    store.hiddenHandles.subscribe(() => {
      syncSurfaceKeepOutMeshVisibility(this.sceneMgr, this.store.domainUi.surfaceKeepOutVisible.value);
      syncSurfaceHeatmapBucketVisibility(this.sceneMgr, this.store.domainUi.surfaceShadeMode.value === 'Heatmap');
    });
    store.domainUi.subdCageSelection.subscribe(() => this.syncOverlayAndTriad());
    store.domainUi.activeSubDFeatureId.subscribe((fid) => {
      if (this.syncingFromTcms || fid === null || this.activeCage.value?.featureId === fid) return;
      this.cageDirty = true;
      if (this.store.fsm.mode.value === 'SubDEditMode' || this.store.fsm.activeTab.value === 'SurfaceSubD') {
        void this.refreshCage(this.store.domainUi.surfaceShadeMode.value === 'Heatmap');
        void this.refreshLodInfo();
      }
    });

    store.fsm.mode.subscribe((mode) => {
      if (mode !== 'SubDEditMode') {
        this.triadGizmo.cancelDrag();
        this.cageOverlay.resetTransientOffsetsIfDirty();
        this.suppressNextClick = false;
        this.store.domainUi.clearSubDCageSelection();
        const hov = this.store.hoveredEntity.value;
        if (hov && (hov.handle.startsWith('Gizmo:SubDTriad:') || hov.category.startsWith('SubDCage'))) {
          this.store.hoveredEntity.value = null;
        }
        if (this.store.selectedEntity.value?.category.startsWith('SubDCage')) {
          this.store.selectedEntity.value = null;
        }
      }
      this.syncOverlayAndTriad();
    });

    store.fsm.activeTab.subscribe((tab) => {
      if (tab === 'SurfaceSubD') {
        void this.refreshLodInfo();
        const m = this.store.domainUi.surfaceShadeMode.value;
        if (m === 'Heatmap' || m === 'Topo' || m === 'BoxMode') {
          void this.refreshCage(m === 'Heatmap');
        }
      }
    });

    store.latestTcms.subscribe((pkt) => {
      if (!pkt || (pkt.flags & ~TcmsFlags.HasSk2d) === 0) return;
      const mode = this.store.domainUi.surfaceShadeMode.value;
      syncSurfaceKeepOutMeshVisibility(this.sceneMgr, this.store.domainUi.surfaceKeepOutVisible.value);
      syncSurfaceHeatmapBucketVisibility(this.sceneMgr, mode === 'Heatmap');
      this.sceneMgr.meshBuilder.setSurfaceMaterial(this.sceneMgr.surfaceShaders.getMaterialForMode(mode));

      const activeIds = this.getActiveSubDFeatureIds();
      this.syncingFromTcms = true;
      const newestId = activeIds.length > 0 ? activeIds[activeIds.length - 1]! : null;
      if (newestId !== null && !this.knownSubDIds.has(newestId)) {
        this.store.domainUi.activeSubDFeatureId.value = newestId;
      }
      this.knownSubDIds = new Set(activeIds);
      this.syncingFromTcms = false;

      if (activeIds.length === 0 && !this.hasActiveSubDFeature()) {
        if (this.store.fsm.mode.value === 'SubDEditMode') this.store.fsm.exitSubDEditMode();
        this.setLoadedCage(null); this.lodInfo.value = null; this.store.domainUi.activeSubDLodLevel.value = 0;
        return;
      }
      if (mode === 'Heatmap') applySurfaceHeatmapToBrepMesh(this.sceneMgr.meshBuilder, this.activeCage.value);
      if (this.suppressNextTcmsRefresh) return;
      if (
        this.store.fsm.mode.value === 'SubDEditMode' || this.store.fsm.activeTab.value === 'SurfaceSubD' ||
        mode === 'Heatmap' || mode === 'Topo' || mode === 'BoxMode'
      ) {
        void this.refreshCage(mode === 'Heatmap');
        void this.refreshLodInfo();
      } else {
        this.cageDirty = true;
      }
    });

    this.applyShadeMode(store.domainUi.surfaceShadeMode.value);
  }

  get isDraggingTriad(): boolean { return this.triadGizmo.isDragging; }

  private getActiveSubDFeatureIds(): number[] {
    const nodes = this.store.snapshot.value?.parametricDag.nodes ?? [];
    return nodes
      .filter((n) => (n.type === 'surface.subd' || n.type === 'SubDSurfaceFeature' || typeof n.quadCount === 'number') && n.status !== 'SUPPRESSED' && n.status !== 'ROLLED_BACK')
      .map((n) => n.id);
  }

  private hasActiveSubDFeature(): boolean {
    if (this.getActiveSubDFeatureIds().length > 0) return true;
    return Boolean(this.store.latestTcms.value?.brep?.entities.some((e) => e.isSurfaceSubD));
  }

  resolveActiveSubDFeatureId(): number | null {
    const ids = this.getActiveSubDFeatureIds();
    const preferred = this.store.domainUi.activeSubDFeatureId.value;
    if (preferred !== null && ids.includes(preferred)) return preferred;
    return ids.length > 0 ? ids[ids.length - 1]! : null;
  }

  private setLoadedCage(cage: SurfaceCagePayload | null): void {
    const prev = this.activeCage.value;
    const topologyShifted = !cage || !prev || prev.featureId !== cage.featureId ||
      prev.activeEditLevel !== cage.activeEditLevel || prev.quadCount !== cage.quadCount ||
      prev.vertexCount !== cage.vertexCount || prev.faces.length !== cage.faces.length;
    this.cageDirty = false;
    this.activeCage.value = cage;
    this.cageOverlay.setCage(cage);
    const topo = this.cageOverlay.currentTopology;
    this.activeTopology.value = topo;
    if (cage) {
      this.syncingFromTcms = true;
      this.store.domainUi.activeSubDFeatureId.value = cage.featureId;
      this.store.domainUi.activeSubDLodLevel.value = cage.activeEditLevel;
      this.syncingFromTcms = false;
    }
    const prevSel = this.store.domainUi.subdCageSelection.value;
    const pruned = pruneSubDCageSelection(prevSel, cage, topo, topologyShifted);
    if (!areCageSelectionsEqual(prevSel, pruned)) {
      this.store.domainUi.subdCageSelection.value = pruned;
    }
    if (this.store.domainUi.surfaceShadeMode.value === 'Heatmap') {
      applySurfaceHeatmapToBrepMesh(this.sceneMgr.meshBuilder, cage);
    }
    this.syncOverlayAndTriad();
  }

  async refreshCage(includeDeviationMap = false): Promise<SurfaceCagePayload | null> {
    const epoch = ++this.fetchEpoch;
    const fid = this.resolveActiveSubDFeatureId();
    const params: Record<string, unknown> = { useActiveLod: true, includeDeviationMap };
    if (fid !== null) params.featureId = fid;
    const resp = await this.store.router.call<SurfaceCagePayload>('cad.surface_get_cage', params);
    if (epoch !== this.fetchEpoch) return this.activeCage.value;
    if (resp.error || !resp.result?.ok) {
      if (!this.hasActiveSubDFeature()) this.setLoadedCage(null);
      return null;
    }
    this.setLoadedCage(resp.result);
    return resp.result;
  }

  async refreshLodInfo(): Promise<SurfaceLodInfoResult | null> {
    const epoch = ++this.lodInfoEpoch;
    const fid = this.resolveActiveSubDFeatureId();
    const params: Record<string, unknown> = fid !== null ? { featureId: fid } : {};
    const resp = await this.store.router.call<SurfaceLodInfoResult>('cad.surface_lod_info', params);
    if (epoch !== this.lodInfoEpoch) return this.lodInfo.value;
    if (resp.error || !resp.result?.ok) { this.lodInfo.value = null; return null; }
    this.lodInfo.value = resp.result;
    const f = (fid !== null ? resp.result.features.find((x) => x.featureId === fid) : null) ?? resp.result.features[resp.result.features.length - 1];
    if (f) this.store.domainUi.activeSubDLodLevel.value = f.activeEditLevel;
    return resp.result;
  }

  setShadeMode(mode: SurfaceShadeMode): void { this.store.domainUi.surfaceShadeMode.value = mode; }
  toggleSmoothBoxMode(): void {
    this.store.domainUi.surfaceShadeMode.value = this.store.domainUi.surfaceShadeMode.value === 'BoxMode' ? 'Smooth' : 'BoxMode';
  }
  toggleZebraOrientation(): void {
    const next: ZebraOrientation = this.zebraOrientation.value === 'H' ? 'V' : 'H';
    this.zebraOrientation.value = next;
    this.sceneMgr.surfaceShaders.setZebraParams(next);
    this.sceneMgr.requestRender();
  }
  setDraftPullAxis(axis: DraftPullAxis): void {
    this.draftPullAxis.value = axis;
    this.sceneMgr.surfaceShaders.setDraftParams(axis, 2.0);
    this.sceneMgr.requestRender();
  }

  private applyShadeMode(mode: SurfaceShadeMode): void {
    this.sceneMgr.meshBuilder.setSurfaceMaterial(this.sceneMgr.surfaceShaders.getMaterialForMode(mode));
    syncSurfaceHeatmapBucketVisibility(this.sceneMgr, mode === 'Heatmap');
    if (mode === 'Heatmap') {
      applySurfaceHeatmapToBrepMesh(this.sceneMgr.meshBuilder, this.activeCage.value);
      if (this.hasActiveSubDFeature()) void this.refreshCage(true);
    } else {
      restoreSurfaceBrepColors(this.sceneMgr.meshBuilder);
    }
    if ((mode === 'Topo' || mode === 'BoxMode') && this.hasActiveSubDFeature() && (this.cageDirty || !this.activeCage.value)) {
      void this.refreshCage(false);
    }
    this.syncOverlayAndTriad();
    this.sceneMgr.requestRender();
  }

  private syncOverlayAndTriad(): void {
    const inEdit = this.store.fsm.mode.value === 'SubDEditMode';
    const shade = this.store.domainUi.surfaceShadeMode.value;
    if (!this.triadGizmo.isDragging) this.cageOverlay.resetTransientOffsetsIfDirty();
    this.cageOverlay.setDisplayOptions({
      visible: inEdit || shade === 'Topo' || shade === 'BoxMode',
      showBoxModeFaces: shade === 'BoxMode',
      showVertices: inEdit || shade === 'Topo',
      showEvStars: inEdit || shade === 'Topo' || shade === 'BoxMode',
    });
    const sel = this.store.domainUi.subdCageSelection.value;
    this.cageOverlay.setSelectionAndHover(sel, null);
    this.triadGizmo.syncState({
      editModeOpen: inEdit, selection: sel,
      anchorWorld: inEdit ? this.cageOverlay.getSelectionCentroid(sel) : null,
      camera: this.sceneMgr.cameraCtrl.activeCamera,
    });
  }

  async enterEditCageForFeature(featureId?: number): Promise<void> {
    this.onDismissGhost();
    if (typeof featureId === 'number' && featureId > 0) this.store.domainUi.activeSubDFeatureId.value = featureId;
    if (this.store.fsm.activeTab.value !== 'SurfaceSubD') this.store.fsm.setTab('SurfaceSubD');
    const cage = await this.refreshCage(this.store.domainUi.surfaceShadeMode.value === 'Heatmap');
    if (!cage) { this.store.statusBanner.value = 'No Sub-D surface found — create a Sub-D surface first.'; return; }
    const hadCard = this.store.activeCard.value !== null || Boolean(this.store.latestTcms.value?.gpre);
    this.store.activeCard.value = null;
    if (hadCard) await this.store.clearGhostPreview(false);
    this.store.domainUi.clearSubDCageSelection();
    this.store.fsm.enterSubDEditMode(cage.name || `SURF${cage.featureId}`);
    void this.refreshLodInfo();
  }

  async handleSurfaceAction(actionId: string, title: string): Promise<void> {
    this.onDismissGhost();
    if (actionId === 'surface.edit_cage') {
      if (this.store.fsm.mode.value === 'SubDEditMode') { this.store.fsm.exitSubDEditMode(); return; }
      await this.enterEditCageForFeature();
      return;
    }
    if (this.onOpenSurfaceCard) { this.onOpenSurfaceCard(actionId, title); return; }
    this.store.fsm.guidedPrompt.value = `${title} (${actionId})`;
  }

  pickTriad(raycaster: THREE.Raycaster): PickedSceneEntity | null {
    return this.store.fsm.mode.value === 'SubDEditMode' ? this.triadGizmo.pickTriad(raycaster, this.sceneMgr.cameraCtrl.activeCamera) : null;
  }

  pickCage(ray: THREE.Ray, pv: ArrayLike<number>, vpW: number, vpH: number, screenX: number, screenY: number): PickedSceneEntity | null {
    if (this.store.fsm.mode.value !== 'SubDEditMode' || !this.activeCage.value) return null;
    return this.cageOverlay.pickCageElement(ray, pv, vpW, vpH, screenX, screenY, this.store.domainUi.subdCageSelection.value.mode);
  }

  beginTriadDrag(handle: string, ray: THREE.Ray): boolean {
    const ok = this.store.fsm.mode.value === 'SubDEditMode' && this.triadGizmo.beginDrag(handle, ray);
    if (ok) this.onDismissGhost(); return ok;
  }
  updateTriadDrag(ray: THREE.Ray): boolean { return this.triadGizmo.updateDrag(ray); }
  endTriadDrag(): void { this.triadGizmo.endDrag(); }
  cancelTriadDrag(): void { this.triadGizmo.cancelDrag(); }

  finishTriadPointerUp(movedPx: number, cagePick: PickedSceneEntity | null, shiftKey: boolean): void {
    if (movedPx > 4) { this.triadGizmo.endDrag(); return; }
    this.triadGizmo.cancelDrag();
    if (cagePick && cagePick.category.startsWith('SubDCage')) this.handleCanvasClick(cagePick, shiftKey);
  }

  setHoveredPick(pick: PickedSceneEntity | null): void {
    if (this.store.fsm.mode.value !== 'SubDEditMode') return;
    let hov: SubDCageHoverState | null = null;
    if (pick?.category === 'SubDCageVertex' && typeof pick.subId === 'number') hov = { kind: 'Vertex', index: pick.subId };
    else if (pick?.category === 'SubDCageEdge' && pick.edgePair) hov = { kind: 'Edge', index: pick.subId ?? 0, edgePair: pick.edgePair };
    else if (pick?.category === 'SubDCageFace' && typeof pick.subId === 'number') hov = { kind: 'Face', index: pick.subId };
    this.cageOverlay.setSelectionAndHover(this.store.domainUi.subdCageSelection.value, hov);
  }

  handleCanvasClick(pick: PickedSceneEntity | null, shiftKey: boolean): boolean {
    if (this.store.fsm.mode.value !== 'SubDEditMode') return false;
    if (this.suppressNextClick) { this.suppressNextClick = false; return true; }
    const next = applySubDCageClickSelection(this.store.domainUi.subdCageSelection.value, pick, shiftKey);
    if (next) this.store.domainUi.subdCageSelection.value = next;
    if (pick && pick.category.startsWith('SubDCage')) this.store.selectedEntity.value = pick;
    return true;
  }

  handleCanvasDblClick(pick: PickedSceneEntity | null): boolean {
    if (this.store.fsm.mode.value !== 'SubDEditMode') return false;
    if (pick?.category === 'SubDCageEdge' && pick.edgePair && this.activeCage.value && this.activeTopology.value) {
      const loop = traceQuadEdgeLoop(this.activeTopology.value, this.activeCage.value.faces, pick.edgePair);
      if (loop.length > 0) this.store.domainUi.subdCageSelection.value = { mode: 'Edge', vertices: [], edges: loop, faces: [] };
    }
    return true;
  }

  setSelectionFilterMode(mode: 'Vertex' | 'Edge' | 'Face'): void {
    this.store.domainUi.subdCageSelection.value = { mode, vertices: [], edges: [], faces: [] };
  }

  selectEdgeLoop(): void {
    const cage = this.activeCage.value, topo = this.activeTopology.value;
    const edges = this.store.domainUi.subdCageSelection.value.edges;
    const seed = edges[edges.length - 1];
    if (!cage || !topo || !seed) return;
    const loop = traceQuadEdgeLoop(topo, cage.faces, seed);
    if (loop.length > 0) this.store.domainUi.subdCageSelection.value = { mode: 'Edge', vertices: [], edges: loop, faces: [] };
  }

  resolveSelectedVertexIndices(): number[] {
    return resolveSelectedCageVertexIndices(this.store.domainUi.subdCageSelection.value, this.activeCage.value);
  }

  async commitMoveDelta(deltaMm: Vec3Tuple): Promise<boolean> {
    const cage = this.activeCage.value, verts = this.resolveSelectedVertexIndices();
    if (!cage || verts.length === 0) return false;
    this.onDismissGhost();
    const tx = buildSubDMoveVerticesTransaction({
      featureId: cage.featureId, vertexIndices: verts, deltaMm, activeEditLevel: cage.activeEditLevel,
    });
    this.suppressNextTcmsRefresh = true;
    const res = await this.store.commitTransaction(tx, false).finally(() => { this.suppressNextTcmsRefresh = false; });
    if (!res.ok) {
      this.cageOverlay.resetTransientOffsets();
      this.syncOverlayAndTriad();
      this.store.statusBanner.value = `Sub-D Move rejected: ${res.error ?? 'Invalid geometry'}`;
      return false;
    }
    await this.refreshCage(this.store.domainUi.surfaceShadeMode.value === 'Heatmap');
    return true;
  }

  async setSubDLodLevel(level: 0 | 1 | 2): Promise<boolean> {
    const fid = this.resolveActiveSubDFeatureId();
    if (fid === null) { this.store.statusBanner.value = 'No Sub-D surface available for LOD switch.'; return false; }
    this.onDismissGhost();
    this.suppressNextTcmsRefresh = true;
    const res = await this.store.commitTransaction(buildSubDLodTransaction(fid, level), false)
      .finally(() => { this.suppressNextTcmsRefresh = false; });
    if (!res.ok) { this.store.statusBanner.value = `LOD L${level} failed: ${res.error ?? 'Error'}`; return false; }
    this.store.domainUi.clearSubDCageSelection();
    await Promise.all([this.refreshLodInfo(), this.refreshCage(this.store.domainUi.surfaceShadeMode.value === 'Heatmap')]);
    return true;
  }

  handleEscape(): void {
    if (this.triadGizmo.hasActivePreview) {
      const wasDrag = this.triadGizmo.isDragging;
      this.triadGizmo.cancelDrag();
      if (wasDrag) this.suppressNextClick = true;
      return;
    }
    const sel = this.store.domainUi.subdCageSelection.value;
    if (sel.vertices.length > 0 || sel.edges.length > 0 || sel.faces.length > 0) {
      this.store.domainUi.clearSubDCageSelection();
      return;
    }
    this.store.fsm.exitSubDEditMode();
  }

  handleKeyDown(ev: KeyboardEvent, inInput: boolean, hasBlockingOverlay: boolean): boolean {
    if (inInput || hasBlockingOverlay) return false;
    const inSurface = this.store.fsm.activeTab.value === 'SurfaceSubD' || this.store.fsm.mode.value === 'SubDEditMode';
    if (!inSurface) return false;
    if (ev.key === 'Tab' && this.store.activeCopilotGhost.value === null) { ev.preventDefault(); this.toggleSmoothBoxMode(); return true; }
    if (ev.ctrlKey || ev.metaKey || ev.altKey) return false;
    const target = ({ h: 'Heatmap', z: 'Zebra', t: 'Topo' } as Record<string, SurfaceShadeMode>)[ev.key.toLowerCase()];
    if (!target) return false;
    ev.preventDefault();
    this.setShadeMode(this.store.domainUi.surfaceShadeMode.value === target ? 'Smooth' : target);
    return true;
  }

  dispose(): void { this.quickOpsBar.dispose(); this.cageOverlay.dispose(); this.triadGizmo.dispose(); }
}
