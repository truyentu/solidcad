// apps/web-lite/src/copilot/ByokProviders.ts
// Zero-Backend Direct Browser BYOK Provider Adapters (Gemini, OpenAI, Anthropic, OpenRouter, Ollama) (<= 450 lines).

import type { CadContextSnapshotJson, VerifyReportJson } from '../protocol/KernelTypes';
import {
  buildOllamaCorsHelpCommand,
  extractCodeBlock,
  fetchJsonWithRetry,
  parseRetryAfterMs,
  parseVqaLlmVerdict,
  PROVIDER_DEFAULTS,
  ProviderNetworkError,
  resolveAnthropicEndpointUrl,
  resolveGeminiEndpointUrl,
  resolveOpenAiCompatibleEndpointUrl,
  sanitizeGeminiModelId,
  validateProviderBaseUrl,
} from './ByokHttpTransport';
import type {
  ByokProviderConfig,
  CandidateProposal,
  CopilotTaskSpec,
  ICadAiProvider,
  RepairFeedbackPayload,
  ToolCallRequest,
  VisualQaResult,
} from './CopilotTypes';
import { evaluateSensorVqaInMemory, MockDeterministicProvider } from './MockDeterministicProvider';
import { buildSystemPrompt, buildUserPrompt, buildVqaPrompt } from './PromptBuilder';

export {
  buildOllamaCorsHelpCommand,
  extractCodeBlock,
  fetchJsonWithRetry,
  parseRetryAfterMs,
  parseVqaLlmVerdict,
  PROVIDER_DEFAULTS,
  ProviderNetworkError,
  sanitizeGeminiModelId,
  validateProviderBaseUrl,
};

function extractOpenAiMessageText(content: unknown): string {
  if (typeof content === 'string') return content;
  if (Array.isArray(content)) {
    return content
      .filter((p): p is { type?: string; text?: string } => Boolean(p && typeof p === 'object'))
      .filter((p) => p.type === 'text' && typeof p.text === 'string')
      .map((p) => p.text!)
      .join('\n');
  }
  return '';
}

export function extractToolCallBlock(text: string): readonly ToolCallRequest[] | null {
  const stripped = (text || '').trim();
  if (!stripped || !stripped.includes('tool_calls')) return null;
  const candidates: string[] = [];
  const re = /```(?:json)?[ \t]*\r?\n([\s\S]*?)```/gi;
  let m: RegExpExecArray | null;
  while ((m = re.exec(stripped)) !== null) {
    if (m[1]) candidates.push(m[1].trim());
  }
  if (stripped.startsWith('{') && stripped.endsWith('}')) candidates.push(stripped);
  for (const raw of candidates) {
    try {
      const obj = JSON.parse(raw) as { tool_calls?: unknown };
      if (obj && typeof obj === 'object' && Array.isArray(obj.tool_calls) && obj.tool_calls.length > 0) {
        const calls = obj.tool_calls.filter(
          (c): c is ToolCallRequest => Boolean(c && typeof c === 'object' && typeof (c as { tool?: unknown }).tool === 'string')
        );
        if (calls.length > 0) return calls;
      }
    } catch {
      continue;
    }
  }
  return null;
}

function proposalFromLlmText(text: string, rationale: string, promptTokens: number, completionTokens: number): CandidateProposal {
  const calls = extractToolCallBlock(text);
  if (calls) return { kind: 'tool_call', payload: calls, rationale: `${rationale} (Self-Measure)`, promptTokens, completionTokens };
  return { kind: 'tubescript', payload: extractCodeBlock(text), rationale, promptTokens, completionTokens };
}

export class OpenAiCompatibleBrowserProvider implements ICadAiProvider {
  readonly supportsVision: boolean;
  private readonly normalizedBaseUrl: string;

  constructor(
    public readonly kind: 'openai' | 'openrouter' | 'ollama',
    public readonly modelId: string,
    baseUrl: string,
    private readonly apiKey: string,
    enableVision: boolean
  ) {
    const check = validateProviderBaseUrl(kind, baseUrl);
    if (!check.ok) throw new Error(check.error);
    this.normalizedBaseUrl = check.normalizedUrl;
    this.supportsVision = enableVision;
  }

  private async chatPost(
    messages: readonly Record<string, unknown>[],
    temperature: number,
    signal: AbortSignal
  ): Promise<{ text: string; promptTokens: number; completionTokens: number }> {
    const headers: Record<string, string> = { 'Content-Type': 'application/json' };
    if (this.apiKey.trim()) headers.Authorization = `Bearer ${this.apiKey.trim()}`;
    if (this.kind === 'openrouter') headers['X-Title'] = 'TubeCAD Web Lite';
    const data = await fetchJsonWithRetry(
      resolveOpenAiCompatibleEndpointUrl(this.kind, this.normalizedBaseUrl, 'chat/completions'),
      headers,
      { model: this.modelId, messages, temperature },
      signal,
      [this.apiKey],
      this.kind
    );
    const choices = data.choices as { message?: { content?: unknown } }[] | undefined;
    const usage = (data.usage ?? {}) as { prompt_tokens?: number; completion_tokens?: number };
    return {
      text: extractOpenAiMessageText(choices?.[0]?.message?.content),
      promptTokens: Number(usage.prompt_tokens ?? 0),
      completionTokens: Number(usage.completion_tokens ?? 0),
    };
  }

  async generateCandidates(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    nCandidates: number,
    repairFeedback: RepairFeedbackPayload | null,
    signal: AbortSignal,
    maxContextChars = 24000
  ): Promise<readonly CandidateProposal[]> {
    const sysMsg = buildSystemPrompt();
    const userTxt = buildUserPrompt(taskSpec, snapshot, repairFeedback, true, maxContextChars);
    const out: CandidateProposal[] = [];
    for (let i = 0; i < Math.max(1, nCandidates); i++) {
      const res = await this.chatPost(
        [{ role: 'system', content: sysMsg }, { role: 'user', content: userTxt }],
        i === 0 ? 0.1 : 0.4,
        signal
      );
      out.push(proposalFromLlmText(res.text, `${this.kind} (${this.modelId})`, res.promptTokens, res.completionTokens));
    }
    return out;
  }

  async visualQaVerify(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    verifyReport: VerifyReportJson,
    signal: AbortSignal
  ): Promise<VisualQaResult> {
    if (!this.supportsVision || !verifyReport.orthoPngBase64) return evaluateSensorVqaInMemory(taskSpec, verifyReport);
    const content: Record<string, unknown>[] = [
      { type: 'text', text: buildVqaPrompt(taskSpec, snapshot, verifyReport) },
      { type: 'image_url', image_url: { url: `data:image/png;base64,${verifyReport.orthoPngBase64}` } },
    ];
    const res = await this.chatPost([{ role: 'user', content }], 0.0, signal);
    return parseVqaLlmVerdict(res.text, res.promptTokens + res.completionTokens, verifyReport.orthoPngBase64);
  }
}

export class GeminiBrowserProvider implements ICadAiProvider {
  readonly kind = 'gemini' as const;
  readonly supportsVision: boolean;
  private readonly normalizedBaseUrl: string;
  private readonly safeModelSegment: string;

  constructor(
    public readonly modelId: string,
    baseUrl: string,
    private readonly apiKey: string,
    enableVision: boolean
  ) {
    if (!apiKey.trim()) throw new Error('ERR_BYOK_KEY: Gemini API Key is required.');
    const check = validateProviderBaseUrl('gemini', baseUrl);
    if (!check.ok) throw new Error(check.error);
    this.normalizedBaseUrl = check.normalizedUrl;
    this.safeModelSegment = sanitizeGeminiModelId(modelId || PROVIDER_DEFAULTS.gemini.defaultModel);
    this.supportsVision = enableVision;
  }

  private async generate(
    parts: readonly Record<string, unknown>[],
    systemInstruction: string,
    temperature: number,
    signal: AbortSignal
  ): Promise<{ text: string; tokens: number }> {
    const payload: Record<string, unknown> = { contents: [{ parts }], generationConfig: { temperature } };
    if (systemInstruction) payload.systemInstruction = { parts: [{ text: systemInstruction }] };
    const data = await fetchJsonWithRetry(
      resolveGeminiEndpointUrl(this.normalizedBaseUrl, this.safeModelSegment, ':generateContent'),
      { 'Content-Type': 'application/json', 'x-goog-api-key': this.apiKey.trim() },
      payload,
      signal,
      [this.apiKey],
      'gemini'
    );
    const cands = data.candidates as { content?: { parts?: { text?: string; thought?: boolean }[] } }[] | undefined;
    const respParts = cands?.[0]?.content?.parts ?? [];
    const nonThought = respParts.filter((p) => typeof p.text === 'string' && !p.thought).map((p) => p.text!);
    const fallback = respParts.filter((p) => typeof p.text === 'string').map((p) => p.text!);
    const usage = (data.usageMetadata ?? {}) as { totalTokenCount?: number };
    return { text: (nonThought.length > 0 ? nonThought : fallback).join('\n'), tokens: Number(usage.totalTokenCount ?? 0) };
  }

  async generateCandidates(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    nCandidates: number,
    repairFeedback: RepairFeedbackPayload | null,
    signal: AbortSignal,
    maxContextChars = 24000
  ): Promise<readonly CandidateProposal[]> {
    const sysMsg = buildSystemPrompt();
    const userTxt = buildUserPrompt(taskSpec, snapshot, repairFeedback, true, maxContextChars);
    const out: CandidateProposal[] = [];
    for (let i = 0; i < Math.max(1, nCandidates); i++) {
      const res = await this.generate([{ text: userTxt }], sysMsg, i === 0 ? 0.1 : 0.4, signal);
      out.push(proposalFromLlmText(res.text, `Gemini (${this.modelId})`, res.tokens, 0));
    }
    return out;
  }

  async visualQaVerify(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    verifyReport: VerifyReportJson,
    signal: AbortSignal
  ): Promise<VisualQaResult> {
    if (!this.supportsVision || !verifyReport.orthoPngBase64) return evaluateSensorVqaInMemory(taskSpec, verifyReport);
    const parts: Record<string, unknown>[] = [
      { text: buildVqaPrompt(taskSpec, snapshot, verifyReport) },
      { inline_data: { mime_type: 'image/png', data: verifyReport.orthoPngBase64 } },
    ];
    const res = await this.generate(parts, '', 0.0, signal);
    return parseVqaLlmVerdict(res.text, res.tokens, verifyReport.orthoPngBase64);
  }
}

export class AnthropicBrowserProvider implements ICadAiProvider {
  readonly kind = 'anthropic' as const;
  readonly supportsVision: boolean;
  private readonly normalizedBaseUrl: string;

  constructor(
    public readonly modelId: string,
    baseUrl: string,
    private readonly apiKey: string,
    enableVision: boolean
  ) {
    if (!apiKey.trim()) throw new Error('ERR_BYOK_KEY: Anthropic API Key is required.');
    const check = validateProviderBaseUrl('anthropic', baseUrl);
    if (!check.ok) throw new Error(check.error);
    this.normalizedBaseUrl = check.normalizedUrl;
    this.supportsVision = enableVision;
  }

  private async postMessage(
    userContent: string | readonly Record<string, unknown>[],
    systemPrompt: string,
    temperature: number,
    signal: AbortSignal
  ): Promise<{ text: string; promptTokens: number; completionTokens: number }> {
    const body: Record<string, unknown> = {
      model: this.modelId,
      max_tokens: 4096,
      temperature,
      messages: [{ role: 'user', content: userContent }],
    };
    if (systemPrompt) body.system = systemPrompt;
    const data = await fetchJsonWithRetry(
      resolveAnthropicEndpointUrl(this.normalizedBaseUrl, 'messages'),
      {
        'Content-Type': 'application/json',
        'x-api-key': this.apiKey.trim(),
        'anthropic-version': '2023-06-01',
        'anthropic-dangerous-direct-browser-access': 'true',
      },
      body,
      signal,
      [this.apiKey],
      'anthropic'
    );
    const blocks = (data.content ?? []) as { type?: string; text?: string }[];
    const text = blocks.filter((b) => b.type === 'text' && typeof b.text === 'string').map((b) => b.text!).join('\n');
    const usage = (data.usage ?? {}) as { input_tokens?: number; output_tokens?: number };
    return { text, promptTokens: Number(usage.input_tokens ?? 0), completionTokens: Number(usage.output_tokens ?? 0) };
  }

  async generateCandidates(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    nCandidates: number,
    repairFeedback: RepairFeedbackPayload | null,
    signal: AbortSignal,
    maxContextChars = 24000
  ): Promise<readonly CandidateProposal[]> {
    const sysMsg = buildSystemPrompt();
    const userTxt = buildUserPrompt(taskSpec, snapshot, repairFeedback, true, maxContextChars);
    const out: CandidateProposal[] = [];
    for (let i = 0; i < Math.max(1, nCandidates); i++) {
      const res = await this.postMessage(userTxt, sysMsg, i === 0 ? 0.1 : 0.4, signal);
      out.push(proposalFromLlmText(res.text, `Anthropic (${this.modelId})`, res.promptTokens, res.completionTokens));
    }
    return out;
  }

  async visualQaVerify(
    taskSpec: CopilotTaskSpec,
    snapshot: CadContextSnapshotJson,
    verifyReport: VerifyReportJson,
    signal: AbortSignal
  ): Promise<VisualQaResult> {
    if (!this.supportsVision || !verifyReport.orthoPngBase64) return evaluateSensorVqaInMemory(taskSpec, verifyReport);
    const content: Record<string, unknown>[] = [
      { type: 'image', source: { type: 'base64', media_type: 'image/png', data: verifyReport.orthoPngBase64 } },
      { type: 'text', text: buildVqaPrompt(taskSpec, snapshot, verifyReport) },
    ];
    const res = await this.postMessage(content, '', 0.0, signal);
    return parseVqaLlmVerdict(res.text, res.promptTokens + res.completionTokens, verifyReport.orthoPngBase64);
  }
}

export function createBrowserProvider(cfg: ByokProviderConfig): ICadAiProvider {
  if (cfg.providerKind === 'mock-deterministic') return new MockDeterministicProvider(cfg.modelId || 'mock-deterministic');
  if (cfg.providerKind === 'gemini') return new GeminiBrowserProvider(cfg.modelId, cfg.baseUrl, cfg.apiKey, cfg.enableVlmVisionQa);
  if (cfg.providerKind === 'anthropic') return new AnthropicBrowserProvider(cfg.modelId, cfg.baseUrl, cfg.apiKey, cfg.enableVlmVisionQa);
  return new OpenAiCompatibleBrowserProvider(cfg.providerKind, cfg.modelId, cfg.baseUrl, cfg.apiKey, cfg.enableVlmVisionQa);
}
