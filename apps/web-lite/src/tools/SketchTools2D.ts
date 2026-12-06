// apps/web-lite/src/tools/SketchTools2D.ts
// Full SolveSpace 2D Sketcher: Enter/Edit Sketch, Line/CornerRect/CenterRect/Circle/Arc/Trim/SmartFit, Constraints & 60 FPS Drag (<= 450 lines).

import type { SketchGetStateResult, SketchSolveDragResult, SketchStateSnapshotJson, Vec3Tuple } from '../protocol/KernelTypes';
import { evaluateParamExpression } from '../protocol/ParamExpressionEvaluator';
import type { PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { SketchCanvasOverlay } from '../viewport/SketchCanvasOverlay';
import type { ThreeSceneManager } from '../viewport/ThreeSceneManager';
import {
  buildCenterRectangleSnapshot,
  buildCornerRectangleSnapshot,
  buildLineSegmentSnapshot,
  buildThreePointArcSnapshot,
  cloneSketchSnapshot,
  findClosestSketchEntityIdAtUv,
  SketchDimensionType,
  SolveSpaceConstraintType,
  tryTrimLineSubsegmentInSnapshot,
} from './SketchGeometryOps2D';

export { SketchDimensionType, SolveSpaceConstraintType };

export class SketchController2D {
  private pendingStartUv: readonly [number, number] | null = null;
  private pendingStartOriginSnap = false;
  private pendingStartPtId: number | null = null;
  private pendingArcPts: (readonly [number, number])[] = [];
  private constructionMode = false;
  private readonly dimFormulaByKey = new Map<string, string>();

  private draggingPointId: number | null = null;
  private dragStartSnapshot: SketchStateSnapshotJson | null = null;
  private lastSolvedSnapshot: SketchStateSnapshotJson | null = null;
  private lastDragPromise: Promise<SketchSolveDragResult | null> | null = null;
  private dragStepCount = 0;

  constructor(
    private readonly store: WorkspaceStore,
    private readonly sceneMgr: ThreeSceneManager,
    public readonly overlay: SketchCanvasOverlay
  ) {}

  get isConstructionMode(): boolean {
    return this.constructionMode;
  }

  toggleConstructionMode(): boolean {
    this.constructionMode = !this.constructionMode;
    return this.constructionMode;
  }

  getDimensionFormula(sketchId: number, dimId: number): string | undefined {
    return this.dimFormulaByKey.get(`${sketchId}:${dimId}`);
  }

  async createAndEnterSketchOnTarget(target?: PickedSceneEntity | null): Promise<SketchGetStateResult | null> {
    let supportKind: 'Plane' | 'ReferencePlane' | 'SolidFace' = 'ReferencePlane';
    let referencePlaneId = -1;
    let hostFaceHandle = '';
    let planeOrigin: Vec3Tuple = [0, 0, 0], planeNormal: Vec3Tuple = [0, 0, 1], planeU: Vec3Tuple = [1, 0, 0];

    if (target?.category === 'DatumPlane' && typeof target.objectId === 'number') {
      referencePlaneId = target.objectId;
      const plRec = this.sceneMgr.meshBuilder.currentDatm?.planes.find((p) => p.planeId === referencePlaneId);
      if (plRec) { planeOrigin = plRec.origin; planeNormal = plRec.normal; planeU = plRec.uAxis; }
    } else if (target?.category === 'SolidFace') {
      supportKind = 'SolidFace';
      hostFaceHandle = target.handle;
      planeOrigin = target.pointWorld;
      if (target.normalWorld) planeNormal = target.normalWorld;
    }

    const res = await this.store.commitTransaction({
      actor: 'UserCard',
      intentSummary: 'Create 2D Sketch',
      ops: [{
        op: 'CreateSketchOp', sketchId: -1, name: '', supportKind, referencePlaneId, hostFaceHandle, flipNormal: false,
        plane: { kind: 'Plane3D', val: { origin: [...planeOrigin], normal: [...planeNormal], xAxis: [...planeU] } },
      }],
    });
    if (!res.ok) return null;
    const sketches = this.store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sketch') ?? [];
    const newest = sketches[sketches.length - 1];
    return newest ? this.openSketchById(newest.id) : null;
  }

  async openSketchById(sketchId: number): Promise<SketchGetStateResult | null> {
    const resp = await this.store.router.call<SketchGetStateResult>('sketch.get_state', { sketchId });
    if (resp.error || !resp.result) {
      this.store.statusBanner.value = `Cannot open Sketch #${sketchId}: ${resp.error?.message ?? 'Not found'}`;
      return null;
    }
    const sk = resp.result;
    this.store.activeSketch.value = sk;
    this.store.fsm.enterSketchMode(sk.name);
    this.sceneMgr.cameraCtrl.alignNormalTo(sk.plane.origin, sk.plane.normal, sk.plane.uAxis, false);
    return sk;
  }

  finishSketch(): void {
    this.pendingStartUv = null;
    this.pendingArcPts = [];
    this.draggingPointId = null;
    this.overlay.clearRubberBand();
    this.store.activeSketch.value = null;
    this.store.fsm.exitSketchMode();
  }

  private async commitPatchedSnapshot(
    sketchId: number,
    nextSnap: SketchStateSnapshotJson,
    summary: string,
    dragCoalesced = false
  ): Promise<boolean> {
    const res = await this.store.commitTransaction({
      actor: dragCoalesced ? 'SketchInteractive' : 'UserCard',
      intentSummary: summary,
      dragCoalesced,
      ops: [{ op: 'PatchSketchOp', sketchId, summary, subOps: [], afterSnapshot: nextSnap }],
    });
    if (!res.ok) return false;
    const refreshed = await this.store.router.call<SketchGetStateResult>('sketch.get_state', { sketchId });
    if (refreshed.result) this.store.activeSketch.value = refreshed.result;
    return true;
  }

  async addCornerRectangle(u0: number, v0: number, u1: number, v1: number, fixFirstCorner = false): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk) return false;
    const snap = buildCornerRectangleSnapshot(sk.snapshot, u0, v0, u1, v1, this.constructionMode, fixFirstCorner);
    return snap ? this.commitPatchedSnapshot(sk.sketchId, snap, 'Add Corner Rectangle') : false;
  }

  async addCenterRectangle(cu: number, cv: number, uCorner: number, vCorner: number, fixCenter = false): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk) return false;
    const snap = buildCenterRectangleSnapshot(sk.snapshot, cu, cv, uCorner, vCorner, this.constructionMode, fixCenter);
    return snap ? this.commitPatchedSnapshot(sk.sketchId, snap, 'Add Center Rectangle') : false;
  }

  async addCenterCircle(cu: number, cv: number, radiusMm: number): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk || radiusMm <= 0.05) return false;
    const snap = cloneSketchSnapshot(sk.snapshot);
    const cPt = snap.nextEntityId++, cirId = snap.nextEntityId++;
    snap.points.push({ id: cPt, x: cu, y: cv, c: false });
    snap.circles.push({ id: cirId, center: cPt, r: radiusMm, c: this.constructionMode });
    return this.commitPatchedSnapshot(sk.sketchId, snap, 'Add Circle');
  }

  async addLineSegment(
    u0: number,
    v0: number,
    u1: number,
    v1: number,
    reuseStartPtId?: number | null,
    reuseEndPtId?: number | null
  ): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk) return false;
    const snap = buildLineSegmentSnapshot(sk.snapshot, u0, v0, u1, v1, this.constructionMode, reuseStartPtId, reuseEndPtId);
    return snap ? this.commitPatchedSnapshot(sk.sketchId, snap, 'Add Sketch Line') : false;
  }

  async addThreePointArc(pStart: readonly [number, number], pEnd: readonly [number, number], pMid: readonly [number, number]): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk) return false;
    const snap = buildThreePointArcSnapshot(sk.snapshot, pStart, pEnd, pMid, this.constructionMode);
    return snap ? this.commitPatchedSnapshot(sk.sketchId, snap, 'Add 3-Point Arc') : false;
  }

  async addConstraintOrDimension(
    constraintType: number,
    entity1Id: number,
    entity2Id = -1,
    exprOrNumber?: string | number
  ): Promise<{ ok: boolean; error?: string }> {
    const sk = this.store.activeSketch.value;
    if (!sk) return { ok: false, error: 'No active Sketch.' };

    let val = 0;
    let rawExpr: string | undefined;
    if (exprOrNumber !== undefined) {
      if (typeof exprOrNumber === 'number') val = exprOrNumber;
      else {
        rawExpr = exprOrNumber.trim();
        const ev = evaluateParamExpression(rawExpr, constraintType === SolveSpaceConstraintType.Angle ? 'deg' : 'mm');
        if (!ev.ok) return { ok: false, error: ev.error };
        val = ev.value;
      }
    }

    const snap = cloneSketchSnapshot(sk.snapshot);
    let effE1 = entity1Id, effE2 = entity2Id;
    let isSingleLineLength = false;
    if (constraintType === SolveSpaceConstraintType.Distance && effE2 < 0) {
      const ln = snap.lines.find((l) => l.id === effE1);
      if (ln) { effE1 = ln.s; effE2 = ln.e; isSingleLineLength = true; }
    }
    // Match C++ Sketch::addDiameterDimension: Diameter stores Radius constraint (val * 0.5) + DimensionType::Diameter (3)
    const isDiam = constraintType === SolveSpaceConstraintType.Diameter;
    const effConType = isDiam ? SolveSpaceConstraintType.Radius : constraintType;
    const effConVal = isDiam ? val * 0.5 : val;
    const cid = snap.nextConstraintId++;
    snap.constraints.push({ id: cid, type: effConType, e1: effE1, e2: effE2, val: effConVal });

    let createdDimId: number | null = null;
    if (
      constraintType === SolveSpaceConstraintType.Distance ||
      constraintType === SolveSpaceConstraintType.Angle ||
      constraintType === SolveSpaceConstraintType.Radius ||
      constraintType === SolveSpaceConstraintType.Diameter
    ) {
      const dimType =
        constraintType === SolveSpaceConstraintType.Angle ? SketchDimensionType.Angle
        : constraintType === SolveSpaceConstraintType.Radius ? SketchDimensionType.Radius
        : isDiam ? SketchDimensionType.Diameter
        : isSingleLineLength ? SketchDimensionType.Length : SketchDimensionType.Distance;
      createdDimId = snap.nextDimensionId++;
      snap.dimensions.push({ id: createdDimId, cid, type: dimType, e1: entity1Id, e2: entity2Id, val, dx: 10, dy: 10 });
    }

    const ok = await this.commitPatchedSnapshot(sk.sketchId, snap, 'Add Sketch Constraint / Dimension');
    if (ok && createdDimId !== null && rawExpr) {
      this.dimFormulaByKey.set(`${sk.sketchId}:${createdDimId}`, rawExpr);
    }
    return { ok };
  }

  async updateDimensionByFormula(dimId: number, exprText: string): Promise<{ ok: boolean; error?: string }> {
    const sk = this.store.activeSketch.value;
    if (!sk) return { ok: false, error: 'No active Sketch.' };
    const dim = sk.snapshot.dimensions.find((d) => d.id === dimId);
    if (!dim) return { ok: false, error: `Dimension #${dimId} not found.` };

    const unit = dim.type === SketchDimensionType.Angle ? 'deg' : 'mm';
    const ev = evaluateParamExpression(exprText, unit);
    if (!ev.ok) return { ok: false, error: ev.error };
    if (ev.value <= 1e-6) return { ok: false, error: 'Dimension value must be > 0.' };

    const snap = cloneSketchSnapshot(sk.snapshot);
    const targetDim = snap.dimensions.find((d) => d.id === dimId)!;
    targetDim.val = ev.value;
    const con = snap.constraints.find((c) => c.id === targetDim.cid);
    if (con) {
      con.val =
        targetDim.type === SketchDimensionType.Diameter && con.type === SolveSpaceConstraintType.Radius
          ? ev.value * 0.5
          : ev.value;
    }

    const ok = await this.commitPatchedSnapshot(sk.sketchId, snap, `Edit Sketch Dimension #${dimId}`);
    if (!ok) return { ok: false, error: 'Failed to solve updated dimension.' };
    this.dimFormulaByKey.set(`${sk.sketchId}:${dimId}`, exprText.trim());
    return { ok: true };
  }

  async deleteSketchEntity(entityId: number): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk || entityId <= 0) return false;
    const res = await this.store.commitTransaction({
      actor: 'UserCard',
      intentSummary: `Delete Sketch Entity #${entityId}`,
      ops: [{ op: 'PatchSketchOp', sketchId: sk.sketchId, summary: 'Delete Entity', subOps: [{ kind: 8, constraintType: 0, targetId: entityId, entity1Id: -1, entity2Id: -1, value: 0, valueY: 0 }] }],
    });
    if (!res.ok) return false;
    const refreshed = await this.store.router.call<SketchGetStateResult>('sketch.get_state', { sketchId: sk.sketchId });
    if (refreshed.result) this.store.activeSketch.value = refreshed.result;
    return true;
  }

  async trimOrDeleteAtUv(u: number, v: number, pickedEntityId?: number): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk) return false;
    const targetEntityId = pickedEntityId && pickedEntityId > 0 ? pickedEntityId : findClosestSketchEntityIdAtUv(sk.snapshot, u, v, 4.0);
    if (targetEntityId <= 0) return false;

    const trimmedSnap = tryTrimLineSubsegmentInSnapshot(sk.snapshot, targetEntityId, u, v);
    if (trimmedSnap) {
      return this.commitPatchedSnapshot(sk.sketchId, trimmedSnap, `Trim Sketch Line #${targetEntityId}`);
    }
    return this.deleteSketchEntity(targetEntityId);
  }

  async smartFitFromLiveSection(): Promise<boolean> {
    const sk = this.store.activeSketch.value;
    if (!sk || !this.store.snapshot.value?.globalAndScan.scanLoaded) return false;
    const qResp = await this.store.router.call<{
      valid: boolean;
      polylines2D?: readonly (readonly [number, number][])[];
      polylines?: readonly { readonly points2D?: readonly [number, number][] }[];
    }>('scan.query_analytic', {
      queryType: 'scan.live_section',
      seedPointWorld: [...sk.plane.origin],
      directionWorld: [...sk.plane.normal],
      rdpTolMm: 0.35,
    });
    const raw2d = qResp.result?.polylines2D ?? (qResp.result?.polylines ?? []).map((p) => p.points2D ?? []);
    if (!raw2d.length) return false;

    const snap = cloneSketchSnapshot(sk.snapshot);
    let added = 0;
    for (const pts of raw2d.slice(0, 4)) {
      if (pts.length < 2) continue;
      const ids = pts.map(([x, y]) => { const id = snap.nextEntityId++; snap.points.push({ id, x, y, c: false }); return id; });
      for (let i = 0; i + 1 < ids.length; i++) { snap.lines.push({ id: snap.nextEntityId++, s: ids[i]!, e: ids[i + 1]!, c: false }); added++; }
    }
    return added > 0 ? this.commitPatchedSnapshot(sk.sketchId, snap, 'Smart Fit STL Section') : false;
  }

  beginPointDrag(pointEntityId: number): boolean {
    const sk = this.store.activeSketch.value;
    if (!sk || pointEntityId <= 0) return false;
    this.draggingPointId = pointEntityId;
    this.dragStartSnapshot = cloneSketchSnapshot(sk.snapshot);
    this.lastSolvedSnapshot = null;
    this.lastDragPromise = null;
    this.dragStepCount = 0;
    return true;
  }

  async updatePointDragToUv(u: number, v: number): Promise<SketchSolveDragResult | null> {
    const sk = this.store.activeSketch.value;
    if (!sk || this.draggingPointId === null || !this.dragStartSnapshot) return null;
    this.dragStepCount++;
    const p = (async () => {
      const resp = await this.store.router.callConflatedDrag<SketchSolveDragResult>('sketch-drag', 'sketch.solve_drag', {
        sketchId: sk.sketchId,
        movedPoints: [{ id: this.draggingPointId!, x: u, y: v }],
        returnSk2dTcms: true,
      });
      if (!resp || resp.error || !resp.result) return null;
      this.lastSolvedSnapshot = resp.result.solvedSnapshot;
      if (resp.binaryAttachment) this.store.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
      return resp.result;
    })();
    this.lastDragPromise = p;
    return p;
  }

  async finishPointDrag(): Promise<boolean> {
    if (this.lastDragPromise) {
      await this.lastDragPromise;
      this.lastDragPromise = null;
    }
    const sk = this.store.activeSketch.value;
    const ptId = this.draggingPointId;
    const solved = this.lastSolvedSnapshot;
    this.draggingPointId = null;
    this.dragStartSnapshot = null;
    this.lastSolvedSnapshot = null;
    if (!sk || ptId === null || !solved || this.dragStepCount === 0) return false;
    return this.commitPatchedSnapshot(sk.sketchId, solved, `Drag Sketch Point #${ptId}`, true);
  }

  get isDraggingPoint(): boolean {
    return this.draggingPointId !== null;
  }

  handleCanvasClick(clientX: number, clientY: number, ctrlKey: boolean): void {
    const tool = this.store.fsm.activeSketchToolId.value;
    if (tool === 'sketch.select') return;
    const hit = this.overlay.projectPointerToSketchUv(clientX, clientY, tool === 'sketch.trim' ? true : ctrlKey);
    if (!hit) return;

    if (tool === 'sketch.trim') {
      const pick = this.sceneMgr.arbitrator.pickTop(this.sceneMgr.buildPickContext(clientX, clientY));
      const pickedSubId =
        pick && (pick.category === 'SketchCurve' || pick.category === 'SketchPoint') && pick.subId && pick.subId > 0
          ? pick.subId
          : undefined;
      void this.trimOrDeleteAtUv(hit.u, hit.v, pickedSubId);
      return;
    }

    if (tool === 'sketch.line') {
      if (!this.pendingStartUv) {
        this.pendingStartUv = [hit.u, hit.v];
        this.pendingStartPtId = hit.snappedPointId;
      } else {
        const [u0, v0] = this.pendingStartUv;
        const startPtId = this.pendingStartPtId;
        this.pendingStartUv = [hit.u, hit.v];
        this.pendingStartPtId = hit.snappedPointId;
        this.overlay.clearRubberBand();
        void this.addLineSegment(u0, v0, hit.u, hit.v, startPtId, hit.snappedPointId);
      }
    } else if (tool === 'sketch.rect_corner' || tool === 'sketch.rect_center') {
      if (!this.pendingStartUv) {
        this.pendingStartUv = [hit.u, hit.v];
        this.pendingStartOriginSnap = hit.snappedToOrigin;
      } else {
        const [u0, v0] = this.pendingStartUv;
        const fixRef = this.pendingStartOriginSnap;
        this.pendingStartUv = null;
        this.pendingStartOriginSnap = false;
        this.overlay.clearRubberBand();
        if (tool === 'sketch.rect_center') void this.addCenterRectangle(u0, v0, hit.u, hit.v, fixRef);
        else void this.addCornerRectangle(u0, v0, hit.u, hit.v, fixRef);
      }
    } else if (tool === 'sketch.circle') {
      if (!this.pendingStartUv) this.pendingStartUv = [hit.u, hit.v];
      else {
        const [cu, cv] = this.pendingStartUv;
        this.pendingStartUv = null;
        this.overlay.clearRubberBand();
        void this.addCenterCircle(cu, cv, Math.max(1.0, Math.hypot(hit.u - cu, hit.v - cv)));
      }
    } else if (tool === 'sketch.arc_3pt') {
      this.pendingArcPts.push([hit.u, hit.v]);
      if (this.pendingArcPts.length >= 3) {
        const [p0, p1, p2] = this.pendingArcPts;
        this.pendingArcPts = [];
        this.overlay.clearRubberBand();
        if (p0 && p1 && p2) void this.addThreePointArc(p0, p1, p2);
      }
    }
  }

  handleCanvasHover(clientX: number, clientY: number, ctrlKey: boolean): void {
    if (!this.pendingStartUv) return;
    const hit = this.overlay.projectPointerToSketchUv(clientX, clientY, ctrlKey);
    if (!hit) return;
    const [u0, v0] = this.pendingStartUv;
    const tool = this.store.fsm.activeSketchToolId.value;
    if (tool === 'sketch.rect_corner') {
      this.overlay.setRubberBandPoints2D([[u0, v0], [hit.u, v0], [hit.u, hit.v], [u0, hit.v], [u0, v0]]);
    } else if (tool === 'sketch.rect_center') {
      const hw = Math.abs(hit.u - u0), hh = Math.abs(hit.v - v0);
      this.overlay.setRubberBandPoints2D([[u0 - hw, v0 - hh], [u0 + hw, v0 - hh], [u0 + hw, v0 + hh], [u0 - hw, v0 + hh], [u0 - hw, v0 - hh]]);
    } else {
      this.overlay.setRubberBandPoints2D([[u0, v0], [hit.u, hit.v]]);
    }
  }
}
