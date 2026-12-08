// apps/web-lite/src/copilot/ByokHttpTransport.ts
// Direct Browser Fetch Retry (429/503 + Retry-After), AbortSignal, URL Guard, Key Redaction & CORS Diagnostics (<= 450 lines).

import { redactApiKey } from './ByokKeyVault';
import type { ProviderKind, VisualQaQuestion, VisualQaResult } from './CopilotTypes';
import { inspectPngBase64Header } from './PromptConstants';

export class ProviderNetworkError extends Error {
  constructor(
    message: string,
    public readonly statusCode = 0,
    public readonly corsHelpCommand?: string
  ) {
    super(message);
    this.name = 'ProviderNetworkError';
  }
}

export const PROVIDER_DEFAULTS: Readonly<
  Record<ProviderKind, { readonly label: string; readonly defaultBaseUrl: string; readonly defaultModel: string; readonly requiresKey: boolean; readonly defaultVision: boolean }>
> = {
  'mock-deterministic': { label: 'Offline Deterministic (No Key)', defaultBaseUrl: '', defaultModel: 'mock-deterministic', requiresKey: false, defaultVision: false },
  gemini: { label: 'Google Gemini (BYOK)', defaultBaseUrl: 'https://generativelanguage.googleapis.com', defaultModel: 'gemini-2.5-pro', requiresKey: true, defaultVision: true },
  openai: { label: 'OpenAI (BYOK)', defaultBaseUrl: 'https://api.openai.com/v1', defaultModel: 'gpt-4.1', requiresKey: true, defaultVision: true },
  anthropic: { label: 'Anthropic Claude (BYOK)', defaultBaseUrl: 'https://api.anthropic.com', defaultModel: 'claude-sonnet-4-5', requiresKey: true, defaultVision: true },
  openrouter: { label: 'OpenRouter (BYOK)', defaultBaseUrl: 'https://openrouter.ai/api/v1', defaultModel: 'anthropic/claude-sonnet-4', requiresKey: true, defaultVision: true },
  ollama: { label: 'Local Ollama / LM Studio / vLLM', defaultBaseUrl: 'http://127.0.0.1:11434/v1', defaultModel: 'qwen2.5-coder:14b', requiresKey: false, defaultVision: false },
};

export function extractCodeBlock(text: string): string {
  const m = /```[a-zA-Z0-9_-]*[ \t]*\r?\n([\s\S]*?)```/.exec(text);
  return m ? m[1]!.trim() : text.trim();
}

export function sanitizeGeminiModelId(rawModelId: string): string {
  const trimmed = rawModelId.trim();
  const stripped = trimmed.toLowerCase().startsWith('gemini:') ? trimmed.slice(7).trim() : trimmed;
  if (!stripped) throw new Error('ERR_BYOK_MODEL: Gemini model ID cannot be empty.');
  if (/[/?#\s\\]/.test(stripped) || stripped.includes('..')) {
    throw new Error(`ERR_BYOK_MODEL: Unsafe characters in Gemini model ID '${stripped}'.`);
  }
  return encodeURIComponent(stripped);
}

function isLoopbackHost(hostname: string): boolean {
  const h = hostname.toLowerCase();
  return h === '127.0.0.1' || h === 'localhost' || h === '::1' || h === '[::1]';
}

function isRfc1918PrivateIp(hostname: string): boolean {
  if (/^10\.\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(hostname)) return true;
  if (/^192\.168\.\d{1,3}\.\d{1,3}$/.test(hostname)) return true;
  const m = /^172\.(\d{1,3})\.\d{1,3}\.\d{1,3}$/.exec(hostname);
  return m !== null && Number(m[1]) >= 16 && Number(m[1]) <= 31;
}

export function validateProviderBaseUrl(
  kind: ProviderKind,
  rawUrl: string
): { readonly ok: boolean; readonly normalizedUrl: string; readonly error?: string; readonly warning?: string } {
  if (kind === 'mock-deterministic') return { ok: true, normalizedUrl: '' };
  const candidate = (rawUrl.trim() || PROVIDER_DEFAULTS[kind].defaultBaseUrl).replace(/\/+$/, '');
  let parsed: URL;
  try {
    parsed = new URL(candidate);
  } catch {
    return { ok: false, normalizedUrl: '', error: 'ERR_BYOK_URL: Malformed endpoint URL.' };
  }
  if (parsed.protocol !== 'https:' && parsed.protocol !== 'http:') {
    return { ok: false, normalizedUrl: '', error: `ERR_BYOK_URL: Forbidden protocol '${parsed.protocol}'.` };
  }
  if (parsed.username || parsed.password) {
    return { ok: false, normalizedUrl: '', error: 'ERR_BYOK_URL: Embedded credentials (user:pass@host) are forbidden.' };
  }
  if (parsed.search || parsed.hash) {
    return { ok: false, normalizedUrl: '', error: 'ERR_BYOK_URL: Query parameters (?...) and fragments (#...) are forbidden in Endpoint Base URL.' };
  }
  const loopback = isLoopbackHost(parsed.hostname);
  if (kind === 'ollama') {
    if (parsed.protocol === 'http:' && !loopback && !isRfc1918PrivateIp(parsed.hostname)) {
      return { ok: false, normalizedUrl: '', error: 'ERR_BYOK_URL: Plain HTTP for Ollama is only allowed on loopback or RFC-1918 LAN.' };
    }
    const warning = parsed.protocol === 'http:' && !loopback ? 'Sending local endpoint requests over unencrypted LAN HTTP.' : undefined;
    return { ok: true, normalizedUrl: candidate, warning };
  }
  if (parsed.protocol === 'http:' && !loopback) {
    return { ok: false, normalizedUrl: '', error: `ERR_BYOK_URL: Cloud provider '${kind}' requires HTTPS (plain HTTP allowed only on 127.0.0.1/localhost).` };
  }
  return { ok: true, normalizedUrl: candidate };
}

export function resolveGeminiEndpointUrl(
  normalizedBaseUrl: string,
  safeModelSegment: string,
  suffix: '' | ':generateContent'
): string {
  const root = normalizedBaseUrl.replace(/\/+$/, '').replace(/\/v1beta(?:\/models)?$/i, '');
  return `${root}/v1beta/models/${safeModelSegment}${suffix}`;
}

export function resolveAnthropicEndpointUrl(
  normalizedBaseUrl: string,
  resource: 'models' | 'messages'
): string {
  const clean = normalizedBaseUrl.replace(/\/+$/, '');
  return /\/v1$/i.test(clean) ? `${clean}/${resource}` : `${clean}/v1/${resource}`;
}

export function resolveOpenAiCompatibleEndpointUrl(
  kind: 'openai' | 'openrouter' | 'ollama',
  normalizedBaseUrl: string,
  resource: 'models' | 'chat/completions'
): string {
  const clean = normalizedBaseUrl.replace(/\/+$/, '');
  if (kind === 'ollama') {
    try {
      const parsed = new URL(clean);
      if (parsed.pathname === '' || parsed.pathname === '/') {
        return `${clean}/v1/${resource}`;
      }
    } catch {
      // Fall through to clean concatenation
    }
  }
  return `${clean}/${resource}`;
}

export function parseRetryAfterMs(headerVal: string | null): number | null {
  if (!headerVal) return null;
  const trimmed = headerVal.trim();
  if (!trimmed) return null;
  const sec = Number(trimmed);
  if (Number.isFinite(sec) && sec >= 0) return Math.min(15000, Math.round(sec * 1000));
  const parsedDate = Date.parse(trimmed);
  return Number.isFinite(parsedDate) ? Math.max(0, Math.min(15000, parsedDate - Date.now())) : null;
}

export function buildOllamaCorsHelpCommand(currentOrigin?: string): string {
  const origin = currentOrigin || (typeof window !== 'undefined' ? window.location.origin : 'http://127.0.0.1:4173');
  const origins = `http://127.0.0.1:*,http://localhost:*,${origin}`;
  const httpsNote = origin.startsWith('https://')
    ? ' # Note: HTTPS page calling http://127.0.0.1 may be blocked by Chrome Mixed Content/PNA; run Web Lite on http://127.0.0.1 or enable local TLS.'
    : '';
  return `$env:OLLAMA_ORIGINS="${origins}"; ollama serve${httpsNote}`;
}

function abortableSleep(ms: number, signal: AbortSignal): Promise<void> {
  if (ms <= 0) return Promise.resolve();
  return new Promise<void>((resolve, reject) => {
    if (signal.aborted) { reject(new DOMException('Aborted', 'AbortError')); return; }
    const timer = globalThis.setTimeout(() => { signal.removeEventListener('abort', onAbort); resolve(); }, ms);
    const onAbort = () => { globalThis.clearTimeout(timer); reject(new DOMException('Aborted', 'AbortError')); };
    signal.addEventListener('abort', onAbort, { once: true });
  });
}

export async function fetchJsonWithRetry(
  url: string,
  headers: Record<string, string>,
  bodyObj: unknown,
  signal: AbortSignal,
  activeKeys: readonly string[],
  kind: ProviderKind,
  maxRetries = 3,
  baseDelayMs = 400
): Promise<Record<string, unknown>> {
  const bodyStr = JSON.stringify(bodyObj);
  for (let attempt = 0; attempt <= maxRetries; attempt++) {
    if (signal.aborted) throw new DOMException('Aborted', 'AbortError');
    let resp: Response;
    try {
      resp = await fetch(url, { method: 'POST', headers, body: bodyStr, signal });
    } catch (err) {
      if (err instanceof DOMException && err.name === 'AbortError') throw err;
      if (signal.aborted) throw new DOMException('Aborted', 'AbortError');
      const rawMsg = redactApiKey(err instanceof Error ? err.message : String(err), activeKeys);
      const isLocal = kind === 'ollama' || /127\.0\.0\.1|localhost|\[::1\]/.test(url);
      throw new ProviderNetworkError(
        isLocal
          ? `Cannot reach local LLM endpoint (${rawMsg}). Ensure Ollama/LM Studio is running with OLLAMA_ORIGINS enabled.`
          : `Network/CORS error reaching provider (${rawMsg}).`,
        0,
        isLocal ? buildOllamaCorsHelpCommand() : undefined
      );
    }

    if ((resp.status === 429 || resp.status === 503) && attempt < maxRetries) {
      const retryMs =
        parseRetryAfterMs(resp.headers.get('retry-after')) ??
        Math.min(15000, Math.round(baseDelayMs * Math.pow(2, attempt) + Math.random() * 100));
      await abortableSleep(retryMs, signal);
      continue;
    }

    const rawText = await resp.text();
    if (!resp.ok) {
      throw new ProviderNetworkError(`HTTP ${resp.status} from ${kind}: ${redactApiKey(rawText, activeKeys).slice(0, 320)}`, resp.status);
    }
    try {
      return JSON.parse(rawText) as Record<string, unknown>;
    } catch {
      throw new ProviderNetworkError(`Invalid JSON response from ${kind}.`, resp.status);
    }
  }
  throw new ProviderNetworkError(`HTTP retry budget exhausted for ${kind}.`, 503);
}

export function parseVqaLlmVerdict(text: string, tokensUsed: number, orthoPngBase64?: string): VisualQaResult {
  if (orthoPngBase64 !== undefined) {
    const meta = inspectPngBase64Header(orthoPngBase64);
    if (!meta.pngExists || meta.widthPx < 64 || meta.heightPx < 64) {
      return { passed: false, questions: [], feedback: 'Missing or invalid orthographic PNG for VQA.', tokensUsed };
    }
  }
  const stripped = (text ?? '').trim();
  if (!stripped) return { passed: false, questions: [], feedback: 'Empty Visual QA response.', tokensUsed };

  for (const cand of [extractCodeBlock(stripped), stripped]) {
    const s = cand.indexOf('{');
    const e = cand.lastIndexOf('}');
    const rawJson = s >= 0 && e > s ? cand.slice(s, e + 1) : cand;
    try {
      const obj = JSON.parse(rawJson) as { passed?: unknown; questions?: unknown; feedback?: unknown };
      if (obj && typeof obj === 'object' && 'passed' in obj) {
        const passed = Boolean(obj.passed);
        const questions = Array.isArray(obj.questions) ? (obj.questions as VisualQaQuestion[]) : [];
        const fb = String(obj.feedback ?? '');
        return { passed, questions, feedback: fb || (passed ? '' : 'VQA checklist rejected.'), tokensUsed };
      }
    } catch {
      continue;
    }
  }
  const firstLine = stripped.split(/\r?\n/).map((l) => l.trim().toUpperCase()).find(Boolean) ?? '';
  const passed = /\b(YES|TRUE|PASS|PASSED)\b/.test(firstLine) && !/\b(NO|FALSE|FAIL|FAILED|ERROR|MISSING|REJECT)\b/.test(firstLine);
  return { passed, questions: [], feedback: passed ? '' : stripped.slice(0, 200), tokensUsed };
}
