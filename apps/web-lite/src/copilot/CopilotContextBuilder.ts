// apps/web-lite/src/copilot/CopilotContextBuilder.ts
// Pure Live Spatial Context Builder for Ctrl+K Context Chip, Domain Counts & TubeScript v3/v4/v5 Tier Inference (<= 450 lines).

import type {
  ActiveBodySummaryJson,
  ActiveSelectionHintJson,
  CadContextSnapshotJson,
  DagNodeJson,
} from '../protocol/KernelTypes';
import type { DecodedTcmsPacket } from '../protocol/TcmsDecoder';
import type { SubDCageSelectionState } from '../state/DomainUiState';
import type { InteractionMode, PickedSceneEntity, WorkflowTabId } from '../state/InteractionStateMachine';
import type { WorkspaceStore } from '../state/WorkspaceStore';
import type { CopilotTaskSpec } from './CopilotTypes';

export interface CopilotContextSource {
  readonly snapshot: CadContextSnapshotJson | null;
  readonly latestTcms: DecodedTcmsPacket | null;
  readonly selectedEntity: PickedSceneEntity | null;
  readonly activeTab: WorkflowTabId;
  readonly mode: InteractionMode;
  readonly activeSubDFeatureId: number | null;
  readonly activeSubDLodLevel: number;
  readonly subdCageSelection: SubDCageSelectionState;
  readonly foldSimOpen: boolean;
}

export interface CopilotDomainCounts {
  readonly solids: number;
  readonly sheetMetal: number;
  readonly surfaces: number;
  readonly curves3D: number;
  readonly tubes: number;
}

export interface CopilotLiveContextInfo {
  readonly modeBadge: string;
  readonly selectionBadge: string;
  readonly chipText: string;
  readonly chipTitle: string;
  readonly counts: CopilotDomainCounts;
  readonly inferredTier?: 'SM' | 'SF';
  readonly domainHint?: 'SheetMetal' | 'SurfaceSubD';
  readonly selectionDomain?: 'SM' | 'SF' | 'OTHER';
  readonly focusHandles: readonly string[];
  readonly activeUserSelection: readonly ActiveSelectionHintJson[];
}

const SURFACE_PROMPT_RE =
  /(sub-?d|fairing|vỏ xe|yếm|shrink.?wrap|wheel arch|cowl|fender|surface shell|power.?shell|3d.?curve|g2.?match|multires|lod\s*l?[012]|torus|quadize|variable.?t|pierced|thicken)/i;
const SHEET_PROMPT_RE =
  /(sheet.?metal|kim loại tấm|press.?brake|chấn|edge flange|base flange|miter flange|bẻ mép|u-?channel|\bhem\b|\bjog\b|v-?die|k-?factor|bend table|laser.?etch|trải phẳng|normal.?cut|corner.?relief)/i;
const SOLID_TUBE_PROMPT_RE =
  /(roll.?cage|bent.?tube|\bnotch\b|ngàm|gusset|bản mã|bolted flange|slotted bracket|mounting bracket|\bfillet\b|\bchamfer\b|hole.?wizard|\bextrude\b|\brevolve\b|\brib\b)/i;

function isSheetBody(b: ActiveBodySummaryJson): boolean {
  return Boolean(b.isSheetMetal || b.bodyHandle.toUpperCase().startsWith('SM'));
}

function isActiveDagNode(n: DagNodeJson): boolean {
  return n.status !== 'SUPPRESSED' && n.status !== 'ROLLED_BACK';
}

function isSubDNode(n: DagNodeJson): boolean {
  return n.type === 'SubDSurfaceFeature' || n.type === 'surface.subd' || typeof n.quadCount === 'number';
}

function isCurve3DNode(n: DagNodeJson): boolean {
  return n.type === 'SubD3DCurveFeature' || n.type.toLowerCase().includes('3dcurve') || n.type === 'surface.subd_3d_curve';
}

function isSurfaceBody(
  b: ActiveBodySummaryJson,
  tcms: DecodedTcmsPacket | null,
  activeNodes: readonly DagNodeJson[]
): boolean {
  if (b.isTubeMember || isSheetBody(b)) return false;
  if (b.isSurfaceShell) return true;
  if (tcms?.brep?.entities.some((e) => e.handle === b.bodyHandle && (e.isSurfaceSubD || e.isSurfaceShell))) return true;
  return activeNodes.some((n) => (isSubDNode(n) || n.type.startsWith('surface.')) && n.name === b.name);
}

function matchSubDNodeForBody(
  b: ActiveBodySummaryJson,
  activeNodes: readonly DagNodeJson[]
): DagNodeJson | undefined {
  const byHandle = activeNodes.find((n) => isSubDNode(n) && n.handle === b.bodyHandle);
  if (byHandle) return byHandle;
  return activeNodes.find((n) => isSubDNode(n) && n.name === b.name);
}

export function extractCopilotContextSource(store: WorkspaceStore): CopilotContextSource {
  return {
    snapshot: store.snapshot.value,
    latestTcms: store.latestTcms.value,
    selectedEntity: store.selectedEntity.value,
    activeTab: store.fsm.activeTab.value,
    mode: store.fsm.mode.value,
    activeSubDFeatureId: store.domainUi.activeSubDFeatureId.value,
    activeSubDLodLevel: store.domainUi.activeSubDLodLevel.value,
    subdCageSelection: store.domainUi.subdCageSelection.value,
    foldSimOpen: store.domainUi.sheetFoldSim.value.open,
  };
}

export function inferPromptDomainTier(promptText?: string): 'SM' | 'SF' | 'OTHER' | undefined {
  const txt = (promptText ?? '').trim();
  if (!txt) return undefined;
  if (SURFACE_PROMPT_RE.test(txt)) return 'SF';
  if (SHEET_PROMPT_RE.test(txt)) return 'SM';
  if (SOLID_TUBE_PROMPT_RE.test(txt)) return 'OTHER';
  return undefined;
}

export function buildCopilotLiveContext(source: CopilotContextSource, promptText?: string): CopilotLiveContextInfo {
  const snap = source.snapshot;
  const tcms = source.latestTcms;
  const activeBodies = snap?.parametricDag.activeBodies ?? [];
  const activeNodes = (snap?.parametricDag.nodes ?? []).filter(isActiveDagNode);

  const tubes = activeBodies.filter((b) => b.isTubeMember).length;
  const sheetMetal = activeBodies.filter((b) => !b.isTubeMember && isSheetBody(b)).length;
  const surfaceBodies = activeBodies.filter((b) => isSurfaceBody(b, tcms, activeNodes));
  const activeSubDNodes = activeNodes.filter(isSubDNode);
  const surfaces = Math.max(surfaceBodies.length, activeSubDNodes.length);
  const solids = activeBodies.filter((b) => !b.isTubeMember && !isSheetBody(b) && !isSurfaceBody(b, tcms, activeNodes)).length;
  const curves3D = activeNodes.filter(isCurve3DNode).length;
  const counts: CopilotDomainCounts = { solids, sheetMetal, surfaces, curves3D, tubes };

  const lodLevel = Math.max(0, Math.min(2, Math.trunc(source.activeSubDLodLevel || 0)));
  let modeBadge = '';
  if (source.mode === 'SubDEditMode') {
    modeBadge = `SubDEditMode L${lodLevel}`;
  } else if (source.activeTab === 'SurfaceSubD') {
    modeBadge = surfaces > 0 ? `SurfaceSubD L${lodLevel}` : 'SurfaceSubD';
  } else if (source.activeTab === 'SheetMetal') {
    modeBadge = source.foldSimOpen ? 'SheetMetal FoldSim' : 'SheetMetal';
  } else if (source.mode === 'SketchEdit2D') {
    modeBadge = 'Sketch2D';
  }

  const activeUserSelection: ActiveSelectionHintJson[] = [];
  const focusHandles: string[] = [];
  let selectionBadge = '';
  let selectionDomain: 'SM' | 'SF' | 'OTHER' | undefined;

  const activeSubDId = source.activeSubDFeatureId ?? activeSubDNodes[activeSubDNodes.length - 1]?.id ?? null;
  const surfPrefix = activeSubDId !== null ? `SURF${activeSubDId}` : 'SubD';
  const cs = source.subdCageSelection;
  const hasCageSel = cs.vertices.length > 0 || cs.edges.length > 0 || cs.faces.length > 0;

  if (source.mode === 'SubDEditMode' && hasCageSel) {
    selectionDomain = 'SF';
    const cagePt: readonly [number, number, number] =
      source.selectedEntity?.category.startsWith('SubDCage') ? source.selectedEntity.pointWorld : [0, 0, 0];
    if (cs.vertices.length > 0) {
      const shown = cs.vertices.slice(0, 3).map((v) => `V#${v}`).join(',');
      const extra = cs.vertices.length > 3 ? `(+${cs.vertices.length - 3})` : '';
      selectionBadge = `SubD ${shown}${extra}`;
      for (const v of cs.vertices.slice(0, 4)) {
        const h = `${surfPrefix}.V${v}`;
        activeUserSelection.push({ handle: h, category: 'SubDCageVertex', pickedPointWorld: cagePt });
        focusHandles.push(h);
      }
    } else if (cs.edges.length > 0) {
      const shown = cs.edges.slice(0, 2).map(([a, b]) => `E#${a}-${b}`).join(',');
      const extra = cs.edges.length > 2 ? `(+${cs.edges.length - 2})` : '';
      selectionBadge = `SubD ${shown}${extra}`;
      for (const [a, b] of cs.edges.slice(0, 4)) {
        const h = `${surfPrefix}.E${a}-${b}`;
        activeUserSelection.push({ handle: h, category: 'SubDCageEdge', pickedPointWorld: cagePt });
        focusHandles.push(h);
      }
    } else if (cs.faces.length > 0) {
      const shown = cs.faces.slice(0, 3).map((f) => `F#${f}`).join(',');
      const extra = cs.faces.length > 3 ? `(+${cs.faces.length - 3})` : '';
      selectionBadge = `SubD ${shown}${extra}`;
      for (const f of cs.faces.slice(0, 4)) {
        const h = `${surfPrefix}.F${f}`;
        activeUserSelection.push({ handle: h, category: 'SubDCageFace', pickedPointWorld: cagePt });
        focusHandles.push(h);
      }
    }
  } else if (source.selectedEntity) {
    const sel = source.selectedEntity;
    const hUpper = sel.handle.toUpperCase();
    if (sel.category === 'SubDCageVertex') {
      selectionDomain = 'SF';
      selectionBadge = `SubD V#${sel.subId ?? 0}`;
      activeUserSelection.push({ handle: `${surfPrefix}.V${sel.subId ?? 0}`, category: sel.category, pickedPointWorld: sel.pointWorld });
      focusHandles.push(`${surfPrefix}.V${sel.subId ?? 0}`);
    } else if (sel.category === 'SubDCageEdge') {
      selectionDomain = 'SF';
      const pair = sel.edgePair ? `${sel.edgePair[0]}-${sel.edgePair[1]}` : String(sel.subId ?? 0);
      selectionBadge = `SubD E#${pair}`;
      activeUserSelection.push({ handle: `${surfPrefix}.E${pair}`, category: sel.category, pickedPointWorld: sel.pointWorld });
      focusHandles.push(`${surfPrefix}.E${pair}`);
    } else if (sel.category === 'SubDCageFace') {
      selectionDomain = 'SF';
      selectionBadge = `SubD F#${sel.subId ?? 0}`;
      activeUserSelection.push({ handle: `${surfPrefix}.F${sel.subId ?? 0}`, category: sel.category, pickedPointWorld: sel.pointWorld });
      focusHandles.push(`${surfPrefix}.F${sel.subId ?? 0}`);
    } else if (hUpper.startsWith('CURVE3D_')) {
      selectionDomain = 'SF';
      selectionBadge = sel.handle;
      activeUserSelection.push({ handle: sel.handle, category: 'SubD3DCurve', pickedPointWorld: sel.pointWorld });
      focusHandles.push(sel.handle);
    } else if (hUpper.startsWith('SM')) {
      selectionDomain = 'SM';
      selectionBadge = sel.handle;
      activeUserSelection.push({ handle: sel.handle, category: 'SheetMetal', pickedPointWorld: sel.pointWorld });
      focusHandles.push(sel.handle);
    } else if (hUpper.startsWith('SURF')) {
      selectionDomain = 'SF';
      selectionBadge = sel.handle;
      activeUserSelection.push({ handle: sel.handle, category: 'SurfaceSubD', pickedPointWorld: sel.pointWorld });
      focusHandles.push(sel.handle);
    } else {
      const owner = (sel.ownerHandle ?? sel.handle.split('.')[0] ?? '').toUpperCase();
      const matchedSurfBody = surfaceBodies.find((b) => b.bodyHandle.toUpperCase() === owner);
      if (matchedSurfBody) {
        selectionDomain = 'SF';
        const sfNode = matchSubDNodeForBody(matchedSurfBody, activeNodes);
        const surfHandle = sfNode ? `SURF${sfNode.id}` : surfPrefix;
        selectionBadge = `${surfHandle} (${sel.handle})`;
        activeUserSelection.push({ handle: sel.handle, category: sel.category, pickedPointWorld: sel.pointWorld });
        focusHandles.push(sel.handle);
      } else {
        selectionDomain = 'OTHER';
        selectionBadge = sel.handle;
        activeUserSelection.push({ handle: sel.handle, category: sel.category, pickedPointWorld: sel.pointWorld });
        focusHandles.push(sel.handle);
      }
    }
  } else if (source.mode === 'SubDEditMode' && activeSubDId !== null) {
    selectionDomain = 'SF';
    selectionBadge = `SURF${activeSubDId}`;
    activeUserSelection.push({ handle: `SURF${activeSubDId}`, category: 'SurfaceSubD', pickedPointWorld: [0, 0, 0] });
    focusHandles.push(`SURF${activeSubDId}`);
  }

  const promptTier = inferPromptDomainTier(promptText);
  let contextTier: 'SM' | 'SF' | undefined;
  if (source.mode === 'SubDEditMode' || selectionDomain === 'SF' || source.activeTab === 'SurfaceSubD') {
    contextTier = 'SF';
  } else if (selectionDomain === 'SM' || source.activeTab === 'SheetMetal') {
    contextTier = 'SM';
  }

  const inferredTier: 'SM' | 'SF' | undefined =
    promptTier === 'SM' || promptTier === 'SF'
      ? promptTier
      : promptTier === 'OTHER'
        ? undefined
        : contextTier;

  const domainHint: 'SheetMetal' | 'SurfaceSubD' | undefined =
    inferredTier === 'SM' ? 'SheetMetal' : inferredTier === 'SF' ? 'SurfaceSubD' : undefined;

  const chipParts: string[] = [];
  if (modeBadge) chipParts.push(modeBadge);
  if (selectionBadge) chipParts.push(`Selected: ${selectionBadge}`);
  if (snap?.globalAndScan.scanLoaded) chipParts.push('STL Active');
  chipParts.push(`${solids} Solids · ${sheetMetal} Sheet · ${surfaces} Surfaces · ${curves3D} 3D Curves · ${tubes} Tubes`);

  const chipText = chipParts.join(' · ');
  const chipTitle = `${chipText}${inferredTier ? ` [Tier ${inferredTier}]` : ''}`;

  return {
    modeBadge,
    selectionBadge,
    chipText,
    chipTitle,
    counts,
    inferredTier,
    domainHint,
    selectionDomain,
    focusHandles,
    activeUserSelection,
  };
}

export function buildCopilotTaskSpecFromContext(
  source: CopilotContextSource,
  promptText: string,
  overrideSpec?: Partial<CopilotTaskSpec>
): CopilotTaskSpec {
  const ctx = buildCopilotLiveContext(source, promptText);
  const promptTier = inferPromptDomainTier(promptText);

  // Avoid passing cross-domain body/cage handles into VQA focus_handles when creating a new part in another domain
  const crossDomainMismatch =
    (promptTier === 'SF' && ctx.selectionDomain === 'SM') ||
    (promptTier === 'SM' && ctx.selectionDomain === 'SF') ||
    (promptTier === 'OTHER' && (ctx.selectionDomain === 'SM' || ctx.selectionDomain === 'SF'));

  const resolvedFocus =
    !crossDomainMismatch && ctx.focusHandles.length > 0 ? ctx.focusHandles : undefined;
  const resolvedSelection =
    !crossDomainMismatch && ctx.activeUserSelection.length > 0 ? ctx.activeUserSelection : [];

  return {
    prompt: promptText,
    title: promptText.slice(0, 72),
    ...(ctx.inferredTier ? { tier: ctx.inferredTier } : {}),
    ...(ctx.domainHint ? { domain_hint: ctx.domainHint } : {}),
    active_user_selection: resolvedSelection,
    focus_handles: resolvedFocus,
    ...overrideSpec,
  };
}
