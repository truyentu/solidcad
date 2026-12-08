// apps/web-lite/src/protocol/KernelTypes.ts
// Strict TypeScript protocol definitions mirroring SandboxRpcServer, FeatureRegistry & CadContextSnapshot (<= 450 lines).

import type { SheetMetalRuleCatalogItem } from './DomainExtensionTypes';

export * from './DomainExtensionTypes';

export type ParamKindName =
  | 'LengthMm'
  | 'AngleDeg'
  | 'Integer'
  | 'Boolean'
  | 'EnumChoice'
  | 'String'
  | 'ObjectIdRef'
  | 'ObjectIdList'
  | 'TopoRefSlot'
  | 'TopoRefList'
  | 'Vec3Mm'
  | 'Vec3ListMm'
  | 'Plane3D';

export type Vec3Tuple = readonly [number, number, number];

export interface PlaneJson {
  readonly origin: Vec3Tuple;
  readonly normal: Vec3Tuple;
  readonly xAxis?: Vec3Tuple;
  readonly uAxis?: Vec3Tuple;
  readonly vAxis?: Vec3Tuple;
}

export interface ParamValueJson {
  readonly kind: ParamKindName;
  readonly val: unknown;
  readonly idx?: number;
  readonly expr?: string;
}

export type ParamBagJson = Record<string, ParamValueJson>;

export interface FeatureParamSchema {
  readonly key: string;
  readonly displayLabel: string;
  readonly kind: ParamKindName;
  readonly default: ParamValueJson;
  readonly editableInCard: boolean;
  readonly min?: number;
  readonly max?: number;
  readonly step?: number;
  readonly unit?: 'mm' | 'deg';
  readonly enumOptions?: readonly string[];
  readonly allowedTargets?: readonly string[];
  readonly minPickCount?: number;
  readonly maxPickCount?: number;
}

export interface FeatureDefSchema {
  readonly typeId: string;
  readonly modelTypeName: string;
  readonly displayName: string;
  readonly iconName: string;
  readonly schemaVersion: number;
  readonly isCutFeature: boolean;
  readonly parameters: readonly FeatureParamSchema[];
}

export interface DomainOpParamSchema {
  readonly key: string;
  readonly displayLabel: string;
  readonly kind: ParamKindName;
  readonly defaultVal: unknown;
}

export interface DomainOpSchema {
  readonly domainTypeId: string;
  readonly displayName: string;
  readonly tab: string;
  readonly parameters: readonly DomainOpParamSchema[];
}

export interface BendingDieCatalogItem {
  readonly id: string;
  readonly name: string;
  readonly outerDiameterMm: number;
  readonly wallThicknessMm: number;
  readonly clrMm: number;
  readonly minClampLengthMm: number;
  readonly maxBendAngleDeg: number;
  readonly springbackDeg: number;
}

export interface MetricBoltCatalogItem {
  readonly name: string;
  readonly nominalDiaMm: number;
  readonly clearanceDiaMm: number;
  readonly tapDrillDiaMm: number;
  readonly cboreDiaMm: number;
  readonly cboreDepthMm: number;
  readonly csinkDiaMm: number;
  readonly csinkAngleDeg: number;
  readonly din3124SocketOdMm: number;
}

export interface KernelCatalogsPayload {
  readonly featureSchema: {
    readonly schemaVersion: string;
    readonly featureCount: number;
    readonly features: readonly FeatureDefSchema[];
  };
  readonly domainOpSchemas: readonly DomainOpSchema[];
  readonly tubeDies: readonly BendingDieCatalogItem[];
  readonly metricBolts: readonly MetricBoltCatalogItem[];
  readonly sheetMetalRules?: readonly SheetMetalRuleCatalogItem[];
}

export interface SketchPointRec {
  id: number;
  x: number;
  y: number;
  c: boolean;
}

export interface SketchLineRec {
  id: number;
  s: number;
  e: number;
  c: boolean;
}

export interface SketchCircleRec {
  id: number;
  center: number;
  r: number;
  c: boolean;
}

export interface SketchArcRec {
  id: number;
  center: number;
  s: number;
  e: number;
  c: boolean;
}

export interface SketchConstraintRec {
  id: number;
  type: number;
  e1: number;
  e2: number;
  val: number;
}

export interface SketchDimensionRec {
  id: number;
  cid: number;
  type: number;
  e1: number;
  e2: number;
  val: number;
  dx: number;
  dy: number;
  off?: number;
}

export interface SketchStateSnapshotJson {
  points: SketchPointRec[];
  lines: SketchLineRec[];
  circles: SketchCircleRec[];
  arcs: SketchArcRec[];
  constraints: SketchConstraintRec[];
  dimensions: SketchDimensionRec[];
  nextEntityId: number;
  nextConstraintId: number;
  nextDimensionId: number;
}

export interface SketchGetStateResult {
  readonly sketchId: number;
  readonly name: string;
  readonly consumed: boolean;
  readonly plane: {
    readonly origin: Vec3Tuple;
    readonly normal: Vec3Tuple;
    readonly uAxis: Vec3Tuple;
    readonly vAxis: Vec3Tuple;
  };
  readonly support: {
    readonly kind: 'Plane' | 'ReferencePlane' | 'SolidFace';
    readonly referencePlaneId: number;
    readonly hostFeatureId: number;
    readonly flipNormal: boolean;
  };
  readonly dof: number;
  readonly isClosed: boolean;
  readonly closedProfileCount: number;
  readonly hasConflicts: boolean;
  readonly conflictingConstraintIds: readonly number[];
  readonly snapshot: SketchStateSnapshotJson;
}

export interface SketchSolveDragResult {
  readonly ok: boolean;
  readonly sketchId: number;
  readonly dof: number;
  readonly closedProfileCount: number;
  readonly hasConflicts: boolean;
  readonly conflictingConstraintIds: readonly number[];
  readonly solveTimeMs: number;
  readonly solvedSnapshot: SketchStateSnapshotJson;
  readonly hasBinaryAttachment: boolean;
}

export interface CadTransactionJson {
  readonly txId?: string;
  readonly schemaVersion?: number;
  readonly actor?: 'UserCard' | 'Instant3D' | 'SketchInteractive' | 'AiCoPilot' | 'MacroTubeScript';
  readonly intentSummary?: string;
  readonly dragCoalesced?: boolean;
  readonly ops: readonly Record<string, unknown>[];
}

export interface VerifyDiagnosticItem {
  readonly severity: 'ERROR' | 'WARN' | 'INFO';
  readonly code: string;
  readonly sourceId: string;
  readonly message?: string;
  readonly details?: Record<string, unknown>;
  readonly conflictingConstraintIds?: readonly number[];
}

export interface DfmSummaryJson {
  readonly bentTubeViolationCount: number;
  readonly unnotchedIntersectionCount: number;
  readonly maxLaserInnerPenetrationMm: number;
  readonly minStlClearanceMm: number;
  readonly stlCollisionCount: number;
  readonly wrenchCollisionCount: number;
  readonly tigBlockedJunctionCount: number;
  readonly flatPlateValid: boolean;
  readonly flatPlateThicknessMm: number;
}

export interface BoundingBox3Json {
  readonly min: Vec3Tuple;
  readonly max: Vec3Tuple;
}

export interface VerifyReportJson {
  readonly pha1Passed?: boolean;
  readonly geometryValid?: boolean;
  readonly dfmAllClear?: boolean;
  readonly rewardTotal: number;
  readonly sGeom?: number;
  readonly sDfm?: number;
  readonly sParametric?: number;
  readonly totalVolumeMm3?: number;
  readonly danglingEdgeLengthMm?: number;
  readonly selfIntersectionRatioPct?: number;
  readonly solveSpaceConflictCount?: number;
  readonly solveSpaceConflictIds?: readonly number[];
  readonly danglingTopoRefCount?: number;
  readonly maxLaserInnerPenetrationMm?: number;
  readonly dfmSummary?: DfmSummaryJson;
  readonly cadBBoxMm?: BoundingBox3Json;
  readonly orthoPngPath?: string;
  readonly hlrSvgPath?: string;
  readonly orthoPngBase64?: string;
  readonly orthoWidthPx?: number;
  readonly orthoHeightPx?: number;
  readonly hlrSvgContent?: string;
  readonly hlrVisibleSegmentCount?: number;
  readonly hlrHiddenSegmentCount?: number;
  readonly placedSomHandles?: readonly string[];
  readonly diagnostics?: readonly VerifyDiagnosticItem[];
}

export interface StageOrCommitResult {
  readonly staged: boolean;
  readonly committed: boolean;
  readonly stateHashCommitted?: string;
  readonly stateHashPreview?: string;
  readonly stateHashBefore?: string;
  readonly stateHashAfter?: string;
  readonly undoDepth: number;
  readonly redoDepth: number;
  readonly createdFeatureIds?: readonly number[];
  readonly resolvedTransaction?: CadTransactionJson;
  readonly verifyReport: VerifyReportJson;
  readonly brepWingedGraph: Record<string, WingedEntityJson>;
}

export interface WingedFaceJson {
  readonly id: string;
  readonly surf: string;
  readonly normal: Vec3Tuple;
  readonly areaMm2: number;
  readonly role: string;
  readonly radiusMm?: number;
  readonly centroidMm?: Vec3Tuple;
  readonly innerLoops?: number;
}

export interface WingedEdgeJson {
  readonly id: string;
  readonly curve: string;
  readonly lenMm: number;
  readonly convexity: string;
  readonly closed?: boolean;
  readonly dihedralDeg: number;
  readonly faces: readonly string[];
  readonly radiusMm?: number;
  readonly axis?: Vec3Tuple;
  readonly centroidMm?: Vec3Tuple;
}

export interface WingedEntityJson {
  readonly name: string;
  readonly isTubeMember: boolean;
  readonly isSheetMetal?: boolean;
  readonly volumeMm3: number;
  readonly centerOfMassMm?: Vec3Tuple;
  readonly comMm?: Vec3Tuple;
  readonly faceCount: number;
  readonly edgeCount: number;
  readonly faces?: readonly WingedFaceJson[];
  readonly edges?: readonly WingedEdgeJson[];
}

export interface DagNodeJson {
  readonly id: number;
  readonly name?: string;
  readonly handle?: string;
  readonly type: string;
  readonly status?: 'OK' | 'SUPPRESSED' | 'ROLLED_BACK' | 'ERROR';
  readonly support?: string;
  readonly consumed?: boolean;
  readonly dof?: number;
  readonly closedProfiles?: number;
  readonly entityCount?: number;
  readonly hasConflicts?: boolean;
  readonly params?: ParamBagJson;
  readonly outerDiameterMm?: number;
  readonly wallThicknessMm?: number;
  readonly hasNotch?: boolean;
  readonly valid?: boolean;
  readonly ruleId?: string;
  readonly thicknessMm?: number;
  readonly bendCount?: number;
  readonly blankLengthMm?: number;
  readonly blankWidthMm?: number;
  readonly quadCount?: number;
  readonly isOpenShell?: boolean;
  readonly thickenEnabled?: boolean;
  readonly keepOutRefCount?: number;
  readonly hasWheelArch?: boolean;
  readonly diagnosticCode?: string;
}

export interface ActiveBodySummaryJson {
  readonly bodyHandle: string;
  readonly name: string;
  readonly isTubeMember: boolean;
  readonly isSheetMetal?: boolean;
  readonly isSurfaceShell?: boolean;
  readonly volumeMm3: number;
  readonly comMm: Vec3Tuple;
}

export interface ActiveSelectionHintJson {
  readonly handle: string;
  readonly category: string;
  readonly pickedPointWorld: Vec3Tuple;
}

export interface VisualSensorsJson {
  readonly sensorBackend?: string;
  readonly orthoQuadSheetPng?: string;
  readonly orthoQuadSheetPngBase64?: string;
  readonly orthoWidthPx?: number;
  readonly orthoHeightPx?: number;
  readonly placedLabelCount?: number;
  readonly roiActive?: boolean;
  readonly effectiveRoiBoxMm?: BoundingBox3Json;
  readonly placedSomHandles?: readonly string[];
  readonly hlrHiddenLineSvg?: string;
  readonly hlrHiddenLineSvgContent?: string;
  readonly visibleSegmentCount?: number;
  readonly hiddenSegmentCount?: number;
}

export interface CadContextSnapshotJson {
  readonly schemaVersion: string;
  readonly detailLevel: string;
  readonly globalAndScan: {
    readonly worldBBoxMm?: BoundingBox3Json;
    readonly scanLoaded: boolean;
    readonly scanTriangleCount: number;
    readonly activeCropBoxMm?: BoundingBox3Json;
    readonly liveSectionPolylines2D?: readonly Record<string, unknown>[];
    readonly activeUserSelection?: readonly ActiveSelectionHintJson[];
    readonly lastMeasureResult?: Record<string, unknown>;
    readonly extractedDatums?: readonly {
      readonly id: string;
      readonly name: string;
      readonly isDefault?: boolean;
      readonly origin: Vec3Tuple;
      readonly normal?: Vec3Tuple;
      readonly axis?: Vec3Tuple;
    }[];
  };
  readonly parametricDag: {
    readonly rollbackIndex: number;
    readonly stateHash: string;
    readonly nodes: readonly DagNodeJson[];
    readonly activeBodies: readonly ActiveBodySummaryJson[];
  };
  readonly brepWingedGraph: Record<string, WingedEntityJson>;
  readonly centerline_graph?: Record<string, unknown>;
  readonly visualSensors?: VisualSensorsJson;
  readonly analyticObservations?: Record<string, unknown>;
  readonly measureObservations?: readonly Record<string, unknown>[];
  readonly forceTubeScriptOutput?: boolean;
  readonly structuredDiagnostics: readonly VerifyDiagnosticItem[];
}
