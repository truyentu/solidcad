// apps/web-lite/src/protocol/DomainExtensionTypes.ts
// Strict TypeScript DTOs matching W4-S0 / Wave 2 / Sheet Metal JSON-RPC contracts 1:1 (<= 450 lines).

import type { Vec3Tuple } from './KernelTypes';

// === 1. Sheet Metal Catalog, Bend Table, DFM & Fold Simulation DTOs ===

export interface SheetMetalRuleCatalogItem {
  readonly id: string;
  readonly displayName: string;
  readonly materialName: string;
  readonly thicknessMm: number;
  readonly insideRadiusMm: number;
  readonly vDieWidthMm: number;
  readonly kFactor: number;
  readonly defaultCornerGapMm: number;
}

export interface SheetBendRowItem {
  readonly bendId: number;
  readonly seq: number;
  readonly direction: 'UP' | 'DOWN';
  readonly angleDeg: number;
  readonly insideRadiusMm: number;
  readonly kFactor: number;
  readonly bendAllowanceMm: number;
  readonly bendDeductionMm: number;
  readonly ossbMm: number;
  readonly vDieWidthMm: number;
  readonly bendLineLengthMm: number;
  readonly edgeState: 'BEND' | 'RIP';
  readonly isHem: boolean;
}

export interface SheetBendTablePartItem {
  readonly partId: number;
  readonly handle: string;
  readonly name: string;
  readonly ruleId: string;
  readonly blankLengthMm: number;
  readonly blankWidthMm: number;
  readonly bendCount: number;
  readonly bends: readonly SheetBendRowItem[];
}

export interface SheetBendTableResult {
  readonly ok: boolean;
  readonly partCount: number;
  readonly totalBendCount: number;
  readonly parts: readonly SheetBendTablePartItem[];
  readonly bendTablesCsv?: string;
  readonly csv?: string;
}

export interface SheetDfmViolationItem {
  readonly severity: 'ERROR' | 'WARN';
  readonly code: string;
  readonly flangeId: number;
  readonly bendId: number;
  readonly openingId: number;
  readonly actualValueMm: number;
  readonly requiredValueMm: number;
  readonly locationFlat2D: readonly [number, number];
  readonly location3D: Vec3Tuple;
  readonly message: string;
  readonly suggestion: string;
}

export interface SheetDfmPartReport {
  readonly partId: number;
  readonly handle: string;
  readonly name: string;
  readonly ruleId: string;
  readonly thicknessMm: number;
  readonly insideRadiusMm: number;
  readonly vDieWidthMm: number;
  readonly kFactor: number;
  readonly blankLengthMm: number;
  readonly blankWidthMm: number;
  readonly flatAreaMm2: number;
  readonly volumeMm3: number;
  readonly bendCount: number;
  readonly etchStrokeCount: number;
  readonly allClear: boolean;
  readonly hasBlockingError: boolean;
  readonly errorCount: number;
  readonly warningCount: number;
  readonly violations: readonly SheetDfmViolationItem[];
}

export interface SheetDfmResult {
  readonly ok: boolean;
  readonly partCount: number;
  readonly totalBendCount: number;
  readonly totalVolumeMm3: number;
  readonly allClear: boolean;
  readonly dfmAllClear: boolean;
  readonly hasBlockingError: boolean;
  readonly violationCodes: readonly string[];
  readonly parts: readonly SheetDfmPartReport[];
}

export type SheetFoldPunchType = 'Gooseneck' | 'Straight';

export interface SheetFoldCollisionStep {
  readonly sequenceOrder: number;
  readonly bendId: number;
  readonly collisionProgress01: number;
  readonly collisionBendAngleDeg: number;
  readonly minClearanceMm: number;
  readonly hasCollision: boolean;
  readonly warningCode: string;
  readonly message: string;
}

export interface SheetFoldCollisionReport {
  readonly valid: boolean;
  readonly advisoryOnly: boolean;
  readonly advisoryLabel: string;
  readonly punchType: SheetFoldPunchType;
  readonly hasCollision: boolean;
  readonly globalMinClearanceMm: number;
  readonly warningCode: string;
  readonly steps: readonly SheetFoldCollisionStep[];
}

export interface SheetFoldSimResult {
  readonly ok: boolean;
  readonly partId: number;
  readonly handle: string;
  readonly progress01: number;
  readonly advisoryOnly: boolean;
  readonly advisoryLabel: string;
  readonly bboxHeightZMm: number;
  readonly bboxMinMm: Vec3Tuple;
  readonly bboxMaxMm: Vec3Tuple;
  readonly bendAnglesDeg: Readonly<Record<string, number>>;
  readonly hasBinaryAttachment: boolean;
  readonly rpcRequestId?: number;
  readonly tcmsSummary?: {
    readonly byteLength: number;
    readonly entityCount: number;
    readonly brepTriangleCount: number;
    readonly brepSegmentCount: number;
  };
  readonly collisionReport?: SheetFoldCollisionReport;
}

// === 2. Surface / Sub-D Interactive Cage & Wave 2 Diagnostic DTOs ===

export interface SurfaceSymmetryPlaneInfo {
  readonly origin: Vec3Tuple;
  readonly normal: Vec3Tuple;
  readonly mode: 'InternalSymmetry' | 'MirrorDuplicate';
  readonly weldToleranceMm: number;
}

export interface SurfaceDeviationStats {
  readonly rmsMm: number;
  readonly p95Mm: number;
  readonly p99Mm: number;
  readonly maxMm: number;
}

export interface SurfaceCagePayload {
  readonly ok: boolean;
  readonly featureId: number;
  readonly name: string;
  readonly activeEditLevel: number;
  readonly quadCount: number;
  readonly vertexCount: number;
  readonly vertices: readonly Vec3Tuple[];
  readonly faces: readonly (readonly number[])[];
  readonly edgeCreases: readonly (readonly [number, number, number])[];
  readonly pinnedVertices: readonly number[];
  readonly faceRegions: readonly number[];
  readonly symmetryPlane?: SurfaceSymmetryPlaneInfo;
  readonly hasTargetScan?: boolean;
  readonly vertexDeviationsMm?: readonly number[];
  readonly deviationStats?: SurfaceDeviationStats;
}

export interface SurfaceLodFeatureInfo {
  readonly featureId: number;
  readonly name: string;
  readonly hasLod: boolean;
  readonly activeEditLevel: number;
  readonly baseQuadCount: number;
  readonly predictedL1Quads: number;
  readonly predictedL2Quads: number;
  readonly storedDeltaCount: number;
  readonly webLiteSoftBudgetExceeded: boolean;
}

export interface SurfaceLodInfoResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly maxActiveEditLevel: number;
  readonly totalStoredDeltaCount: number;
  readonly webLiteSoftBudgetExceeded: boolean;
  readonly features: readonly SurfaceLodFeatureInfo[];
}

export interface SurfaceDimensionFeatureCheck {
  readonly featureId: number;
  readonly enabled: boolean;
  readonly ok: boolean;
  readonly constraintCount: number;
  readonly maxDistResidualMm?: number;
  readonly maxAngleResidualDeg?: number;
  readonly diagnosticCode?: string;
  readonly conflictingConstraintIds?: readonly number[];
}

export interface SurfaceDimensionCheckResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly totalConstraintCount: number;
  readonly maxDistResidualMm: number;
  readonly maxAngleResidualDeg: number;
  readonly features: readonly SurfaceDimensionFeatureCheck[];
}

export interface SurfaceCurve3DItem {
  readonly featureId: number;
  readonly name: string;
  readonly sourceFeatureId: number;
  readonly isValid: boolean;
  readonly isClosed: boolean;
  readonly edgeCount: number;
  readonly totalLengthMm: number;
  readonly maxDeviationMm: number;
  readonly sharpCornerCount: number;
}

export interface SurfaceCurve3DInfoResult {
  readonly ok: boolean;
  readonly curveCount: number;
  readonly totalLengthMm: number;
  readonly maxDeviationMm: number;
  readonly curves: readonly SurfaceCurve3DItem[];
}

export interface SurfacePowerShellFeatureCheck {
  readonly featureId: number;
  readonly ok: boolean;
  readonly piercedFaceCount: number;
  readonly relievedVertexCount: number;
  readonly maxOuterSkinDriftMm: number;
  readonly maxTransitionSlopeMeasuredMm: number;
  readonly minMeasuredThicknessMm: number;
  readonly meanMeasuredThicknessMm: number;
  readonly maxMeasuredThicknessMm: number;
  readonly warnClamped: boolean;
  readonly meanThicknessByRegionMm: Readonly<Record<string, number>>;
}

export interface SurfacePowerShellCheckResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly piercedFaceCount: number;
  readonly relievedVertexCount: number;
  readonly maxOuterSkinDriftMm: number;
  readonly maxTransitionSlopeMeasuredMm: number;
  readonly features: readonly SurfacePowerShellFeatureCheck[];
}

export interface SurfaceKeepOutFeatureCheck {
  readonly featureId: number;
  readonly name: string;
  readonly keepOutRefCount: number;
  readonly hasWheelArch: boolean;
  readonly minRequiredClearanceMm: number;
  readonly checked: boolean;
  readonly allClear: boolean;
  readonly minEffectiveClearanceMm?: number;
  readonly violatingVertexCount: number;
  readonly diagnosticCode?: string;
  readonly queryTimeMs?: number;
}

export interface SurfaceKeepOutCheckResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly allClear: boolean;
  readonly minEffectiveClearanceMm: number;
  readonly violatingVertexCount: number;
  readonly diagnosticCodes: readonly string[];
  readonly features: readonly SurfaceKeepOutFeatureCheck[];
}

export interface SurfaceDeviationFeatureItem {
  readonly featureId: number;
  readonly name: string;
  readonly rmsMm: number;
  readonly p95Mm: number;
  readonly p99Mm: number;
  readonly maxMm: number;
  readonly sampleCount: number;
}

export interface SurfaceDeviationMapResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly rmsMm: number;
  readonly p95Mm: number;
  readonly p99Mm: number;
  readonly maxMm: number;
  readonly sampleCount: number;
  readonly features: readonly SurfaceDeviationFeatureItem[];
}

export interface SurfaceThickenFeatureCheck {
  readonly featureId: number;
  readonly name: string;
  readonly ok: boolean;
  readonly targetThicknessMm: number;
  readonly warnClamped: boolean;
  readonly clampedVertexCount: number;
  readonly clampedVertexIndices: readonly number[];
  readonly minMeasuredThicknessMm: number;
  readonly meanMeasuredThicknessMm: number;
  readonly maxMeasuredThicknessMm: number;
  readonly diagnosticCode: string;
}

export interface SurfaceThickenCheckResult {
  readonly ok: boolean;
  readonly featureCount: number;
  readonly warnClamped: boolean;
  readonly clampedVertexCount: number;
  readonly minMeasuredThicknessMm: number;
  readonly meanMeasuredThicknessMm: number;
  readonly maxMeasuredThicknessMm: number;
  readonly diagnosticCode: string;
  readonly features: readonly SurfaceThickenFeatureCheck[];
}

export interface SurfaceExportStepResult {
  readonly ok: boolean;
  readonly exportedBodyCount: number;
  readonly exportedShellCount: number;
  readonly totalVolumeMm3: number;
  readonly warningCode: string;
  readonly byteLength: number;
  readonly quasiUniformSixPoleCount: number;
  readonly hasBinaryAttachment?: boolean;
  readonly rpcRequestId?: number;
  readonly stepBase64?: string;
}
