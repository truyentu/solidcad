// apps/web-lite/src/tools/SolidFeatureTools.ts
// Schema-Driven Rules, Create-vs-Edit Visibility & ParamBag Builder for all 17 FeatureRegistry Solid Features (<= 450 lines).

import type {
  FeatureDefSchema,
  FeatureParamSchema,
  ParamBagJson,
  ParamValueJson,
  Vec3Tuple,
} from '../protocol/KernelTypes';
import { SelectionCategoryMask, type PickedSceneEntity } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';

const ALWAYS_HIDDEN_INTERNAL_KEYS = new Set<string>([
  'faceIndex',
  'openFaceIndices',
  'upToBodyBrepZ',
  'hasExplicitDistance2',
  'inlineBrepZ',
]);

export interface EvaluatedCardFieldState {
  readonly schema: FeatureParamSchema;
  readonly visible: boolean;
  readonly readOnly: boolean;
  readonly requiredPickMin: number;
}

// SPEC-WEB-P2-v1.0 §4.2: Internal keys always hidden; structural picks editable in Create, locked in Edit.
export function evaluateFeatureFieldVisibility(
  def: FeatureDefSchema,
  mode: 'Create' | 'Edit',
  currentValues: Record<string, unknown>
): EvaluatedCardFieldState[] {
  const dirMode = String(currentValues.directionMode ?? 'Normal');
  const filletAll = Boolean(currentValues.filletAllEdges ?? false);
  const chamferAll = Boolean(currentValues.chamferAllEdges ?? false);

  return def.parameters.map((ps) => {
    if (ALWAYS_HIDDEN_INTERNAL_KEYS.has(ps.key)) {
      return { schema: ps, visible: false, readOnly: true, requiredPickMin: 0 };
    }

    // Conditional parameter visibility matching desktop Fusion FloatingCommandCard
    if (def.typeId === 'solid.extrude') {
      if (ps.key === 'depthMm' && (dirMode === 'UpToStl' || dirMode === 'UpToBody')) {
        return { schema: ps, visible: false, readOnly: false, requiredPickMin: 0 };
      }
      if (ps.key === 'depth2Mm' && dirMode !== 'TwoSides') {
        return { schema: ps, visible: false, readOnly: false, requiredPickMin: 0 };
      }
      if (ps.key === 'weldOffsetGapMm' && dirMode !== 'UpToStl' && dirMode !== 'UpToBody') {
        return { schema: ps, visible: false, readOnly: false, requiredPickMin: 0 };
      }
    }

    let requiredPickMin = ps.minPickCount ?? 0;
    if (def.typeId === 'solid.fillet' && ps.key === 'edgeRefs' && !filletAll) {
      requiredPickMin = Math.max(1, requiredPickMin);
    }
    if (def.typeId === 'solid.chamfer' && ps.key === 'edgeRefs' && !chamferAll) {
      requiredPickMin = Math.max(1, requiredPickMin);
    }
    if (def.typeId === 'solid.shell' && ps.key === 'openFaceRefs' && !Boolean(currentValues.hollowCavity)) {
      requiredPickMin = Math.max(1, requiredPickMin);
    }
    if (
      def.typeId === 'solid.boolean' &&
      ps.key === 'secondShapeId' &&
      (!Array.isArray(currentValues.extraToolFeatureIds) || currentValues.extraToolFeatureIds.length === 0)
    ) {
      requiredPickMin = Math.max(1, requiredPickMin);
    }
    if (ps.kind === 'Plane3D') {
      requiredPickMin = Math.max(1, requiredPickMin);
    }
    if (ps.kind === 'Vec3ListMm' && ps.key === 'entryPointsWorld') {
      requiredPickMin = Math.max(1, requiredPickMin);
    }

    const readOnly = mode === 'Edit' && !ps.editableInCard;
    return {
      schema: ps,
      visible: true,
      readOnly,
      requiredPickMin,
    };
  });
}

export function allowedTargetsToSelectionMask(
  targets: readonly string[] | undefined,
  kind: string,
  paramKey?: string
): number {
  if (kind === 'Plane3D') {
    return SelectionCategoryMask.DatumPlane | SelectionCategoryMask.PlanarFace;
  }
  if (kind === 'Vec3ListMm') {
    return SelectionCategoryMask.PlanarFace | SelectionCategoryMask.AnyFace | SelectionCategoryMask.VertexOrDatumPt;
  }
  if (kind === 'ObjectIdList') {
    if (paramKey === 'sectionSketchIds' || targets?.includes('Sketch')) {
      return SelectionCategoryMask.SketchProfile | SelectionCategoryMask.SketchEntity;
    }
    return SelectionCategoryMask.SketchProfile;
  }
  if (!targets || targets.length === 0) {
    return SelectionCategoryMask.AllIdle;
  }
  let m = 0;
  for (const t of targets) {
    if (t === 'Sketch') m |= SelectionCategoryMask.SketchProfile | SelectionCategoryMask.SketchEntity;
    else if (t === 'SolidBody') m |= SelectionCategoryMask.SolidBody | SelectionCategoryMask.AnyFace | SelectionCategoryMask.PlanarFace;
    else if (t === 'PlanarFace') m |= SelectionCategoryMask.PlanarFace;
    else if (t === 'AnyFace') m |= SelectionCategoryMask.AnyFace | SelectionCategoryMask.PlanarFace;
    else if (t === 'SolidEdge') m |= SelectionCategoryMask.SolidEdge;
    else if (t === 'DatumPlane') m |= SelectionCategoryMask.DatumPlane;
    else if (t === 'TubeMember') m |= SelectionCategoryMask.TubeMember;
  }
  return m || SelectionCategoryMask.AllIdle;
}

// Encodes UI field values into canonical Layer-2 ParamBagJson (SolidBody handles "B1", formulas in `expr`).
export function buildCanonicalParamBag(
  def: FeatureDefSchema,
  values: Record<string, unknown>,
  expressions: Record<string, string>,
  fallbackBeforeBag?: ParamBagJson
): ParamBagJson {
  const out: ParamBagJson = fallbackBeforeBag ? { ...fallbackBeforeBag } : {};

  for (const ps of def.parameters) {
    if (!(ps.key in values)) continue;
    const raw = values[ps.key];
    const expr = expressions[ps.key]?.trim();

    let pv: ParamValueJson | undefined;
    switch (ps.kind) {
      case 'LengthMm':
      case 'AngleDeg':
        pv = {
          kind: ps.kind,
          val: Number(raw ?? 0),
          ...(expr ? { expr } : {}),
        };
        break;
      case 'Integer':
        pv = { kind: 'Integer', val: Math.round(Number(raw ?? 0)) };
        break;
      case 'Boolean':
        pv = { kind: 'Boolean', val: Boolean(raw) };
        break;
      case 'EnumChoice': {
        const str = String(raw ?? '');
        const idx = Math.max(0, (ps.enumOptions ?? []).indexOf(str));
        pv = { kind: 'EnumChoice', val: str, idx };
        break;
      }
      case 'String':
        pv = { kind: 'String', val: String(raw ?? '') };
        break;
      case 'ObjectIdRef': {
        if (typeof raw === 'string' && raw.trim().length > 0) {
          // SolidBody handle like "B1" resolved losslessly by BRepTopologyHandleResolver!
          const s = raw.trim();
          const asInt = Number(s);
          pv = Number.isInteger(asInt) && !s.startsWith('B') && !s.startsWith('T')
            ? { kind: 'ObjectIdRef', val: asInt }
            : { kind: 'ObjectIdRef', val: s };
        } else if (typeof raw === 'number') {
          pv = { kind: 'ObjectIdRef', val: Math.trunc(raw) };
        }
        break;
      }
      case 'ObjectIdList': {
        const arr = Array.isArray(raw) ? raw.map((x) => Math.trunc(Number(x))).filter((x) => Number.isFinite(x)) : [];
        pv = { kind: 'ObjectIdList', val: arr };
        break;
      }
      case 'TopoRefSlot': {
        if (typeof raw === 'string' && raw.trim()) {
          pv = { kind: 'TopoRefSlot', val: raw.trim() };
        } else if (raw && typeof raw === 'object') {
          pv = { kind: 'TopoRefSlot', val: raw };
        }
        break;
      }
      case 'TopoRefList': {
        const arr = Array.isArray(raw) ? raw.filter((x) => (typeof x === 'string' && x.trim().length > 0) || (x && typeof x === 'object')) : [];
        pv = { kind: 'TopoRefList', val: arr };
        break;
      }
      case 'Vec3Mm': {
        const v = Array.isArray(raw) && raw.length === 3 ? [Number(raw[0]), Number(raw[1]), Number(raw[2])] : [0, 0, 0];
        pv = { kind: 'Vec3Mm', val: v };
        break;
      }
      case 'Vec3ListMm': {
        const pts = Array.isArray(raw)
          ? raw
              .filter((p): p is Vec3Tuple => Array.isArray(p) && p.length === 3)
              .map((p) => [Number(p[0]), Number(p[1]), Number(p[2])])
          : [];
        pv = { kind: 'Vec3ListMm', val: pts };
        break;
      }
      case 'Plane3D': {
        if (raw && typeof raw === 'object' && 'origin' in (raw as Record<string, unknown>)) {
          pv = { kind: 'Plane3D', val: raw };
        }
        break;
      }
    }
    if (pv !== undefined) {
      out[ps.key] = pv;
    }
  }
  return out;
}

export function hydrateInitialCardValuesFromSelection(
  store: WorkspaceStore,
  def: FeatureDefSchema
): Record<string, unknown> {
  const init: Record<string, unknown> = {};
  for (const ps of def.parameters) {
    if (ps.default.kind === 'Vec3ListMm') {
      init[ps.key] = [];
    } else if (ps.default.kind === 'TopoRefList' || ps.default.kind === 'ObjectIdList') {
      init[ps.key] = [];
    } else if (ps.default.kind === 'ObjectIdRef' && ps.default.val === -1) {
      init[ps.key] = '';
    } else {
      init[ps.key] = ps.default.val;
    }
  }

  // Auto-select latest unconsumed Sketch if feature requires sketchId
  const sketches =
    store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sketch' && !n.consumed) ?? [];
  const allSketches =
    store.snapshot.value?.parametricDag.nodes.filter((n) => n.type === 'sketch') ?? [];
  const sel = store.selectedEntity.value;

  const selBodyHandle = sel?.ownerHandle?.startsWith('B')
    ? sel.ownerHandle
    : sel?.category === 'SolidBody' && sel.handle.startsWith('B')
      ? sel.handle
      : undefined;

  for (const ps of def.parameters) {
    if ((ps.key === 'sketchId' || ps.key === 'profileSketchId') && ps.allowedTargets?.includes('Sketch')) {
      if ((sel?.category === 'SketchProfile' || sel?.category === 'SketchCurve') && sel.objectId) {
        init[ps.key] = sel.objectId;
      } else if (sketches.length > 0) {
        init[ps.key] = sketches[sketches.length - 1]!.id;
      } else if (allSketches.length > 0) {
        init[ps.key] = allSketches[allSketches.length - 1]!.id;
      }
      if (def.typeId === 'solid.cut_extrude') {
        const skNode = allSketches.find((n) => n.id === init[ps.key]);
        if (skNode?.support?.startsWith('B') || skNode?.support?.startsWith('Feature_')) init.flipDirection = true;
      }
    }
    if (ps.allowedTargets?.includes('SolidBody') && (ps.key === 'targetBodyId' || ps.key === 'baseFeatureId')) {
      if (selBodyHandle) {
        init[ps.key] = selBodyHandle;
      } else {
        const bodies = store.snapshot.value?.parametricDag.activeBodies.filter((b) => !b.isTubeMember) ?? [];
        if (bodies.length === 1) {
          init[ps.key] = bodies[0]!.bodyHandle;
        }
      }
    }
    if (ps.allowedTargets?.includes('SolidBody') && ps.key === 'firstShapeId' && selBodyHandle) {
      init.firstShapeId = selBodyHandle;
    }
    if (ps.kind === 'Plane3D' && (sel?.category === 'DatumPlane' || sel?.category === 'SolidFace') && sel.normalWorld) {
      init[ps.key] = { origin: [...sel.pointWorld], normal: [...sel.normalWorld] };
    }
    if (ps.key === 'edgeRefs' && sel?.category === 'SolidEdge' && sel.handle.includes('.E')) {
      init.edgeRefs = [sel.handle];
      if (selBodyHandle) init.baseFeatureId = selBodyHandle;
    }
    if (ps.key === 'faceRef' && sel?.category === 'SolidFace' && sel.handle.includes('.F')) {
      init.faceRef = sel.handle;
      if (selBodyHandle) init.targetBodyId = selBodyHandle;
    }
    if (ps.key === 'openFaceRefs' && sel?.category === 'SolidFace' && sel.handle.includes('.F')) {
      init.openFaceRefs = [sel.handle];
      if (selBodyHandle) init.targetBodyId = selBodyHandle;
    }
    if (ps.key === 'entryPointsWorld' && sel?.category === 'SolidFace') {
      init.entryPointsWorld = [sel.pointWorld];
      if (sel.normalWorld) {
        init.holeAxis = [-sel.normalWorld[0], -sel.normalWorld[1], -sel.normalWorld[2]];
      }
      if (selBodyHandle) init.targetBodyId = selBodyHandle;
    }
  }
  return init;
}

export function openSolidFeatureCard(store: WorkspaceStore, typeId: string): void {
  const def = store.catalogs.value?.featureSchema.features.find((f) => f.typeId === typeId);
  if (!def) return;
  const initialParams = hydrateInitialCardValuesFromSelection(store, def);
  store.lastNotchSession.value = null;
  store.activeCard.value = {
    mode: 'Create',
    typeId,
    title: def.displayName,
    initialParams,
  };
}

export function openEditFeatureCard(store: WorkspaceStore, featureId: number): void {
  const node = store.snapshot.value?.parametricDag.nodes.find(
    (n) => n.id === featureId && n.type.startsWith('solid.')
  );
  if (!node) return;
  const def = store.catalogs.value?.featureSchema.features.find((f) => f.typeId === node.type);
  if (!def) return;

  const init: Record<string, unknown> = {};
  if (node.params) {
    for (const [k, pv] of Object.entries(node.params)) {
      init[k] = pv.expr ? pv.expr : pv.val;
    }
  }
  store.lastNotchSession.value = null;
  store.activeCard.value = {
    mode: 'Edit',
    typeId: def.typeId,
    title: `Edit ${def.displayName} (${node.name ?? '#' + featureId})`,
    editFeatureId: featureId,
    initialParams: init,
  };
}

export function isSchemaPickField(ps: FeatureParamSchema): boolean {
  return (
    ps.kind === 'ObjectIdRef' ||
    ps.kind === 'ObjectIdList' ||
    ps.kind === 'TopoRefSlot' ||
    ps.kind === 'TopoRefList' ||
    ps.kind === 'Plane3D' ||
    (ps.kind === 'Vec3ListMm' && ps.key === 'entryPointsWorld')
  );
}

export function isSchemaPickSatisfied(ps: FeatureParamSchema, val: unknown, minReq: number): boolean {
  if (ps.kind === 'TopoRefList' || ps.kind === 'ObjectIdList' || ps.kind === 'Vec3ListMm') {
    return Array.isArray(val) && val.length >= Math.max(1, minReq);
  }
  if (ps.kind === 'ObjectIdRef') {
    return (typeof val === 'number' && val > 0) || (typeof val === 'string' && val.trim().length > 0);
  }
  if (ps.kind === 'TopoRefSlot') {
    return (typeof val === 'string' && val.trim().length > 0) || Boolean(val && typeof val === 'object');
  }
  if (ps.kind === 'Plane3D') {
    return Boolean(val && typeof val === 'object');
  }
  return true;
}

export function formatSchemaPickValue(val: unknown): string {
  if (Array.isArray(val)) {
    return val.length > 0
      ? `${val.length} selected (${val.map((x) => (Array.isArray(x) ? `[${x.map((n) => Number(n).toFixed(0)).join(',')}]` : String(x))).join(', ')})`
      : 'Click in 3D to pick...';
  }
  if (val && typeof val === 'object') return 'Plane selected ✓';
  if (val !== undefined && val !== '' && val !== -1) return `Selected: ${String(val)}`;
  return 'Click in 3D to pick...';
}

export function applyScenePickToSchemaValues(
  ps: FeatureParamSchema,
  pick: PickedSceneEntity,
  values: Record<string, unknown>
): boolean {
  const isSkPick = pick.category === 'SketchProfile' || pick.category === 'SketchCurve' || pick.category === 'SketchPoint';
  const bodyH = pick.ownerHandle?.startsWith('B') ? pick.ownerHandle : pick.category === 'SolidBody' && pick.handle.startsWith('B') ? pick.handle : '';
  if (ps.kind === 'ObjectIdRef') {
    if (ps.allowedTargets?.includes('Sketch')) {
      if (!isSkPick || typeof pick.objectId !== 'number' || pick.objectId <= 0) return false;
      values[ps.key] = pick.objectId;
    } else if (ps.allowedTargets?.includes('SolidBody')) {
      if (!bodyH || (ps.key === 'secondShapeId' && values.firstShapeId === bodyH)) return false;
      values[ps.key] = bodyH;
    } else {
      values[ps.key] = pick.ownerHandle ?? pick.handle;
    }
  } else if (ps.kind === 'ObjectIdList') {
    const cur = Array.isArray(values[ps.key]) ? [...(values[ps.key] as number[])] : [];
    if (ps.key === 'selectedProfileIndices' || !ps.allowedTargets?.includes('Sketch')) {
      if (pick.category !== 'SketchProfile' || typeof pick.subId !== 'number' || pick.subId < 0) return false;
      const idx = cur.indexOf(pick.subId);
      if (idx >= 0) cur.splice(idx, 1);
      else cur.push(pick.subId);
      values[ps.key] = cur;
      if (typeof pick.objectId === 'number' && pick.objectId > 0 && 'sketchId' in values) values.sketchId = pick.objectId;
    } else {
      if (!isSkPick || typeof pick.objectId !== 'number' || pick.objectId <= 0) return false;
      const idx = cur.indexOf(pick.objectId);
      if (idx >= 0) cur.splice(idx, 1);
      else cur.push(pick.objectId);
      values[ps.key] = cur;
    }
  } else if (ps.kind === 'TopoRefSlot') {
    const wantEdge = ps.allowedTargets?.includes('SolidEdge');
    if (wantEdge ? !(pick.category === 'SolidEdge' && pick.handle.includes('.E')) : !(pick.category === 'SolidFace' && pick.handle.includes('.F'))) return false;
    values[ps.key] = pick.handle;
    if (bodyH && 'targetBodyId' in values && !values.targetBodyId) values.targetBodyId = bodyH;
  } else if (ps.kind === 'TopoRefList') {
    const wantEdge = ps.allowedTargets?.includes('SolidEdge');
    if (wantEdge ? !(pick.category === 'SolidEdge' && pick.handle.includes('.E')) : !(pick.category === 'SolidFace' && pick.handle.includes('.F'))) return false;
    const cur = Array.isArray(values[ps.key]) ? [...(values[ps.key] as string[])] : [];
    const idx = cur.indexOf(pick.handle);
    if (idx >= 0) cur.splice(idx, 1);
    else cur.push(pick.handle);
    values[ps.key] = cur;
    if (bodyH && 'baseFeatureId' in values && !values.baseFeatureId) values.baseFeatureId = bodyH;
    if (bodyH && 'targetBodyId' in values && !values.targetBodyId) values.targetBodyId = bodyH;
  } else if (ps.kind === 'Plane3D') {
    if ((pick.category !== 'DatumPlane' && pick.category !== 'SolidFace') || !pick.normalWorld) return false;
    values[ps.key] = { origin: [...pick.pointWorld], normal: [...pick.normalWorld] };
  } else if (ps.kind === 'Vec3ListMm') {
    if (pick.category !== 'SolidFace' && pick.category !== 'DatumPoint' && pick.category !== 'SketchPoint') return false;
    const cur = Array.isArray(values[ps.key]) ? [...(values[ps.key] as Vec3Tuple[])] : [];
    cur.push(pick.pointWorld);
    values[ps.key] = cur;
    if (pick.normalWorld && 'holeAxis' in values) values.holeAxis = [-pick.normalWorld[0], -pick.normalWorld[1], -pick.normalWorld[2]];
    if (bodyH && 'targetBodyId' in values && !values.targetBodyId) values.targetBodyId = bodyH;
  }
  return (ps.maxPickCount ?? 1) === 1;
}

export function clearOrRemoveSchemaPickItem(ps: FeatureParamSchema, values: Record<string, unknown>, removeIndex?: number): void {
  if (ps.kind === 'TopoRefList' || ps.kind === 'ObjectIdList' || ps.kind === 'Vec3ListMm') {
    const cur = Array.isArray(values[ps.key]) ? [...(values[ps.key] as unknown[])] : [];
    if (typeof removeIndex === 'number' && removeIndex >= 0 && removeIndex < cur.length) cur.splice(removeIndex, 1);
    else cur.length = 0;
    values[ps.key] = cur;
  } else {
    values[ps.key] = ps.kind === 'Plane3D' ? null : '';
  }
}
