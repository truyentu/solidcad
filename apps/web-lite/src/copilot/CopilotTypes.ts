// apps/web-lite/src/copilot/CopilotTypes.ts
// Shared Strict TypeScript Types for BYOK AI Co-Pilot, TubeScript, Vault & Orchestrator (<= 450 lines).

import type {
  ActiveSelectionHintJson,
  BoundingBox3Json,
  CadContextSnapshotJson,
  CadTransactionJson,
  VerifyDiagnosticItem,
  VerifyReportJson,
} from '../protocol/KernelTypes';

export type ProviderKind =
  | 'mock-deterministic'
  | 'gemini'
  | 'openai'
  | 'anthropic'
  | 'openrouter'
  | 'ollama';

export type VaultStorageMode = 'session-only' | 'encrypted-passphrase' | 'device-bound-idb';

export type CopilotLevel = 'L0_Offline' | 'L1_SilentAssist' | 'L2_AutoComplete' | 'L3_Agent';

export interface ByokProviderConfig {
  readonly providerKind: ProviderKind;
  readonly modelId: string;
  readonly baseUrl: string;
  readonly apiKey: string;
  readonly enableVisualQa: boolean;
  readonly enableVlmVisionQa: boolean;
  readonly bestOfN: 1 | 2;
  readonly maxRepairRounds: 1 | 2 | 3;
  readonly maxContextChars: number;
}

export interface PublicCopilotConfigSummary {
  readonly level: CopilotLevel;
  readonly providerKind: ProviderKind;
  readonly modelId: string;
  readonly baseUrl: string;
  readonly hasApiKey: boolean;
  readonly storageMode: VaultStorageMode;
  readonly vaultLocked: boolean;
  readonly webCryptoAvailable: boolean;
  readonly enableVisualQa: boolean;
  readonly enableVlmVisionQa: boolean;
  readonly bestOfN: 1 | 2;
}

export interface CopilotTaskSpec {
  readonly prompt: string;
  readonly title?: string;
  readonly tier?: 'L1' | 'L2' | 'L3' | 'L4' | 'SM' | 'SF';
  readonly verify_options?: Record<string, unknown>;
  readonly roi_box_mm?: BoundingBox3Json;
  readonly focus_handles?: readonly string[];
  readonly active_user_selection?: readonly ActiveSelectionHintJson[];
  readonly domain_hint?: string;
  readonly require_hidden_lines?: boolean;
  readonly require_focus_som?: boolean;
  readonly detail_level?: 'Compact' | 'Standard' | 'Full';
  readonly faulty_initial_tubescript?: string;
  readonly canonical_tubescript?: string;
  readonly suboptimal_tubescript?: string;
  readonly current_step_index?: number;
}

export interface ToolCallRequest {
  readonly tool: string;
  readonly params?: Record<string, unknown>;
}

export interface CandidateProposal {
  readonly kind: 'tubescript' | 'transaction' | 'tool_call';
  readonly payload: string | CadTransactionJson | readonly ToolCallRequest[];
  readonly rationale: string;
  readonly promptTokens: number;
  readonly completionTokens: number;
}

export interface VisualQaQuestion {
  readonly id: string;
  readonly question?: string;
  readonly answer: 'Yes' | 'No';
}

export interface VisualQaResult {
  readonly passed: boolean;
  readonly questions: readonly VisualQaQuestion[];
  readonly feedback: string;
  readonly tokensUsed: number;
}

export interface RepairFeedbackPayload {
  readonly pha1Passed: boolean;
  readonly failedTubeScript: string;
  readonly diagnostics: readonly Partial<VerifyDiagnosticItem>[];
  readonly rewardTotal?: number;
  readonly geometryValid?: boolean;
  readonly dfmAllClear?: boolean;
  readonly dfmSummary?: Record<string, unknown>;
  readonly danglingTopoRefCount?: number;
  readonly solveSpaceConflictCount?: number;
}

export interface CopilotRoundEvent {
  readonly round: number;
  readonly maxRounds: number;
  readonly phase:
    | 'snapshot'
    | 'generating'
    | 'compiling'
    | 'verifying'
    | 'vqa'
    | 'repairing'
    | 'staging'
    | 'done'
    | 'error'
    | 'cancelled';
  readonly message: string;
  readonly rewardTotal?: number;
  readonly pha1Passed?: boolean;
  readonly vqaPassed?: boolean;
  readonly diagnostics?: readonly VerifyDiagnosticItem[];
}

export interface ClosedLoopRunResult {
  readonly passed: boolean;
  readonly cancelled: boolean;
  readonly iterationsUsed: number;
  readonly bestRewardTotal: number;
  readonly bestTubeScript: string;
  readonly resolvedTransaction?: CadTransactionJson;
  readonly verifyReport?: VerifyReportJson;
  readonly vqaResult: VisualQaResult;
  readonly softWarnings?: readonly { readonly code: string; readonly method: string; readonly message: string }[];
  readonly measureObservations?: readonly Record<string, unknown>[];
  readonly orthoPngBase64?: string;
  readonly hlrSvgContent?: string;
  readonly errorMessage?: string;
  readonly corsHelpCommand?: string;
  readonly tokensUsed: number;
  readonly latencyMs: number;
  readonly history: readonly {
    readonly round: number;
    readonly compiledCount: number;
    readonly bestRewardTotal: number;
    readonly pha1Passed: boolean;
    readonly vqaPassed?: boolean;
    readonly errors?: readonly string[];
  }[];
}

export interface ActiveCopilotGhostState {
  readonly intentSummary: string;
  readonly tubeScript: string;
  readonly resolvedTransaction: CadTransactionJson;
  readonly verifyReport: VerifyReportJson;
  readonly vqaResult: VisualQaResult;
  readonly softWarnings?: readonly { readonly code: string; readonly method: string; readonly message: string }[];
  readonly measureObservations?: readonly Record<string, unknown>[];
  readonly orthoPngBase64?: string;
  readonly hlrSvgContent?: string;
  readonly iterationsUsed: number;
  readonly providerId: ProviderKind;
  readonly modelId: string;
  readonly isContextualL2?: boolean;
}

export interface SilentAssistNotice {
  readonly kind: 'sketch-conflict' | 'dfm-warning';
  readonly label: string;
  readonly sketchId?: number;
  readonly conflictingConstraintId?: number;
  readonly diagnosticCount?: number;
}

export interface ICadAiProvider {
  readonly kind: ProviderKind;
  readonly modelId: string;
  readonly supportsVision: boolean;

  generateCandidates(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    nCandidates: number,
    repairFeedback: RepairFeedbackPayload | null,
    signal: AbortSignal,
    maxContextChars?: number
  ): Promise<readonly CandidateProposal[]>;

  visualQaVerify(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    verifyReport: VerifyReportJson,
    signal: AbortSignal
  ): Promise<VisualQaResult>;
}
