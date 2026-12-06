// apps/web-lite/src/tools/TubeAndNotchTools.ts
// Tab 4 Roll Cage & Tube Frame Tools: BentTube (MinClamp Alert), CutWeld, 2-Click Laser ID Notch, Gusset & EndCap (<= 450 lines).

import type { ParamBagJson, Vec3Tuple } from '../protocol/KernelTypes';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';

function pvLen(val: number, expr?: string) {
  return { kind: 'LengthMm' as const, val, ...(expr ? { expr } : {}) };
}
function pvBool(val: boolean) {
  return { kind: 'Boolean' as const, val };
}
function pvStr(val: string) {
  return { kind: 'String' as const, val };
}
function pvEnum(val: string) {
  return { kind: 'EnumChoice' as const, val, idx: 0 };
}
function pvObjHandle(handle: string) {
  return { kind: 'ObjectIdRef' as const, val: handle };
}
function pvVec3(v: Vec3Tuple) {
  return { kind: 'Vec3Mm' as const, val: [v[0], v[1], v[2]] };
}
function pvVec3List(pts: readonly Vec3Tuple[]) {
  return { kind: 'Vec3ListMm' as const, val: pts.map((p) => [p[0], p[1], p[2]]) };
}

export class QuickNotchTwoClickController {
  private branchPick: { handle: string; point: Vec3Tuple } | null = null;
  private updateChain: Promise<boolean> = Promise.resolve(false);

  constructor(private readonly store: WorkspaceStore) {}

  activate(): void {
    this.branchPick = null;
    this.store.activeCard.value = null;
    this.store.lastNotchSession.value = null;
    this.store.fsm.activateTool(
      'tube.quick_notch',
      SelectionCategoryMask.TubeMember,
      '2-Click Laser Notch — Click 1: Select BRANCH tube end to trim.'
    );
  }

  get pendingBranchHandle(): string | null {
    return this.branchPick?.handle ?? null;
  }

  async handleTubePick(pick: PickedSceneEntity): Promise<boolean> {
    const tubeHandle = pick.ownerHandle?.startsWith('T') ? pick.ownerHandle : pick.handle.split('.')[0] ?? '';
    if (!tubeHandle.startsWith('T')) return false;

    if (!this.branchPick) {
      this.branchPick = { handle: tubeHandle, point: pick.pointWorld };
      this.store.fsm.guidedPrompt.value = `Branch ${tubeHandle} selected — Click 2: Select HEADER tube to notch against.`;
      return false;
    }

    if (this.branchPick.handle === tubeHandle) {
      this.store.statusBanner.value = 'Select a different Header tube to notch against.';
      return false;
    }

    const branchHandle = this.branchPick.handle;
    const pickPt = this.branchPick.point;
    const headerHandle = tubeHandle;
    this.branchPick = null;

    const ok = await executeTubeNotch(this.store, {
      branchHandle,
      headerHandle,
      pickPoint: pickPt,
      notchType: 'Cope',
      wallMode: 'InnerDiameter',
      weldGapMm: 0.0,
      flipKeepSide: false,
    });

    if (ok) {
      this.store.lastNotchSession.value = {
        branchHandle,
        headerHandle,
        pickPoint: pickPt,
        notchType: 'Cope',
        wallMode: 'InnerDiameter',
        weldGapMm: 0.0,
        flipKeepSide: false,
      };
      // Repeat mode stays active for rapid multi-junction roll cage coping!
      this.store.fsm.guidedPrompt.value = `Notched ${branchHandle} -> ${headerHandle} (Laser ID, pen=0.000 mm). Use Mini-Bar to Flip/Miter or Click next Branch!`;
    }
    return ok;
  }

  async updateActiveNotchFromMiniBar(patch: Partial<{
    notchType: 'Cope' | 'Miter';
    wallMode: 'InnerDiameter' | 'OuterDiameter';
    weldGapMm: number;
    flipKeepSide: boolean;
  }>): Promise<boolean> {
    const run = this.updateChain.then(async () => {
      const cur = this.store.lastNotchSession.value;
      if (!cur) return false;
      const next = { ...cur, ...patch };
      const undone = await this.store.undo();
      if (!undone) return false;
      const ok = await executeTubeNotch(this.store, next);
      if (ok) {
        this.store.lastNotchSession.value = next;
      }
      return ok;
    });
    this.updateChain = run.catch(() => false);
    return run;
  }

  cancel(): void {
    this.branchPick = null;
    this.store.lastNotchSession.value = null;
  }
}

export async function executeTubeNotch(
  store: WorkspaceStore,
  opts: {
    branchHandle: string;
    headerHandle: string;
    pickPoint?: Vec3Tuple;
    notchType: 'Cope' | 'Miter';
    wallMode: 'InnerDiameter' | 'OuterDiameter';
    weldGapMm: number;
    flipKeepSide: boolean;
  },
  stageOnly = false
): Promise<boolean> {
  const params: ParamBagJson = {
    branchId: pvObjHandle(opts.branchHandle),
    headerId: pvObjHandle(opts.headerHandle),
    notchType: pvEnum(opts.notchType),
    wallMode: pvEnum(opts.wallMode),
    weldGapMm: pvLen(opts.weldGapMm),
    flipKeepSide: pvBool(opts.flipKeepSide),
  };
  if (opts.pickPoint) {
    params.pickPoint = pvVec3(opts.pickPoint);
  }
  const tx = {
    actor: 'UserCard' as const,
    intentSummary: `Notch ${opts.branchHandle} to ${opts.headerHandle} (${opts.notchType}, ${opts.wallMode})`,
    ops: [{ op: 'WorkspaceDomainOp', domainTypeId: 'tube.notch', name: 'QuickNotch', params }],
  };
  const res = stageOnly ? await store.stageGhostTransaction(tx) : await store.commitTransaction(tx);
  return res.ok;
}

export async function routeBentTubeMember(
  store: WorkspaceStore,
  spec: {
    name?: string;
    role?: string;
    dieId?: string;
    piPoints: readonly Vec3Tuple[];
    outerDiameterMm: number;
    wallThicknessMm: number;
    clrMm: number;
    minClampLengthMm: number;
  },
  stageOnly = false
): Promise<boolean> {
  const params: ParamBagJson = {
    role: pvEnum(spec.role ?? 'MainHoop'),
    dieId: pvStr(spec.dieId ?? ''),
    piPoints: pvVec3List(spec.piPoints),
    outerDiameterMm: pvLen(spec.outerDiameterMm),
    wallThicknessMm: pvLen(spec.wallThicknessMm),
    clrMm: pvLen(spec.clrMm),
    minClampLengthMm: pvLen(spec.minClampLengthMm),
  };
  const tx = {
    actor: 'UserCard' as const,
    intentSummary: `Route BentTube ${spec.name ?? ''}`.trim(),
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.bent_member',
        name: spec.name || 'BentTube',
        params,
      },
    ],
  };
  const res = stageOnly ? await store.stageGhostTransaction(tx) : await store.commitTransaction(tx);
  return res.ok;
}

export async function createCutWeldTubeMember(
  store: WorkspaceStore,
  spec: {
    name?: string;
    role?: string;
    startPoint: Vec3Tuple;
    endPoint: Vec3Tuple;
    outerDiameterMm: number;
    wallThicknessMm: number;
  },
  stageOnly = false
): Promise<boolean> {
  const params: ParamBagJson = {
    role: pvEnum(spec.role ?? 'CrossBar'),
    startPoint: pvVec3(spec.startPoint),
    endPoint: pvVec3(spec.endPoint),
    outerDiameterMm: pvLen(spec.outerDiameterMm),
    wallThicknessMm: pvLen(spec.wallThicknessMm),
  };
  const tx = {
    actor: 'UserCard' as const,
    intentSummary: `Create CutWeldMember ${spec.name ?? ''}`.trim(),
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.cut_weld_member',
        name: spec.name || 'CutWeldTube',
        params,
      },
    ],
  };
  const res = stageOnly ? await store.stageGhostTransaction(tx) : await store.commitTransaction(tx);
  return res.ok;
}

export async function runAutoNotchAll(
  store: WorkspaceStore,
  wallMode: 'InnerDiameter' | 'OuterDiameter' = 'InnerDiameter',
  weldGapMm = 0.0
): Promise<boolean> {
  const res = await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: `Auto-Notch All (${wallMode})`,
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.auto_notch_all',
        name: 'AutoNotchAll',
        params: { wallMode: pvEnum(wallMode), weldGapMm: pvLen(weldGapMm) },
      },
    ],
  });
  return res.ok;
}

export async function createCornerGussetPlate(
  store: WorkspaceStore,
  spec: {
    name?: string;
    tubeAHandle: string;
    tubeBHandle: string;
    legLengthMm: number;
    thicknessMm: number;
    weldGapMm: number;
    lighteningHoleDiaMm: number;
    applyTabSlot: boolean;
  },
  stageOnly = false
): Promise<boolean> {
  const params: ParamBagJson = {
    tubeAId: pvObjHandle(spec.tubeAHandle),
    tubeBId: pvObjHandle(spec.tubeBHandle),
    legLengthMm: pvLen(spec.legLengthMm),
    thicknessMm: pvLen(spec.thicknessMm),
    weldGapMm: pvLen(spec.weldGapMm),
    lighteningHoleDiaMm: pvLen(spec.lighteningHoleDiaMm),
    applyTabSlot: pvBool(spec.applyTabSlot),
  };
  const tx = {
    actor: 'UserCard' as const,
    intentSummary: `Corner Gusset (${spec.tubeAHandle}-${spec.tubeBHandle})`,
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.corner_gusset',
        name: spec.name || 'CornerGusset',
        params,
      },
    ],
  };
  const res = stageOnly ? await store.stageGhostTransaction(tx) : await store.commitTransaction(tx);
  return res.ok;
}

export async function mirrorTubeMember(
  store: WorkspaceStore,
  sourceHandle: string,
  planeName: 'YZ' | 'XZ' | 'XY' = 'YZ'
): Promise<boolean> {
  const res = await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: `Mirror ${sourceHandle} across ${planeName}`,
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.mirror',
        name: `${sourceHandle}_Mirrored`,
        params: { sourceMemberId: pvObjHandle(sourceHandle), planeName: pvEnum(planeName) },
      },
    ],
  });
  return res.ok;
}

export async function createTubeEndCap(
  store: WorkspaceStore,
  tubeHandle: string,
  endSelect: 'StartEnd' | 'FinishEnd' = 'FinishEnd',
  direction: 'Outward' | 'Inward' | 'Internal' = 'Outward',
  thicknessMm = 3.0,
  weldSetbackMm = 1.5
): Promise<boolean> {
  const res = await store.commitTransaction({
    actor: 'UserCard',
    intentSummary: `End Cap on ${tubeHandle}`,
    ops: [
      {
        op: 'WorkspaceDomainOp',
        domainTypeId: 'tube.end_cap',
        name: `${tubeHandle}_EndCap`,
        params: {
          tubeId: pvObjHandle(tubeHandle),
          endSelect: pvEnum(endSelect),
          direction: pvEnum(direction),
          thicknessMm: pvLen(thicknessMm),
          weldSetbackMm: pvLen(weldSetbackMm),
        },
      },
    ],
  });
  return res.ok;
}
