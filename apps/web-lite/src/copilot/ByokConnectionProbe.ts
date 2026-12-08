// apps/web-lite/src/copilot/ByokConnectionProbe.ts
// Zero-Backend Direct Browser BYOK Connection Probe (Gemini/OpenAI/OpenRouter/Anthropic/Ollama/Mock)
// with URL Guard, 0 API Key on URL Query, Timeout + AbortSignal & Mandatory redactApiKey() on ALL Outputs (<= 450 lines).

import {
  buildOllamaCorsHelpCommand,
  PROVIDER_DEFAULTS,
  resolveAnthropicEndpointUrl,
  resolveGeminiEndpointUrl,
  resolveOpenAiCompatibleEndpointUrl,
  sanitizeGeminiModelId,
  validateProviderBaseUrl,
} from './ByokHttpTransport';
import { redactApiKey } from './ByokKeyVault';
import type { ProviderKind } from './CopilotTypes';

export interface ByokConnectionProbeConfig {
  readonly providerKind: ProviderKind;
  readonly modelId: string;
  readonly baseUrl: string;
  readonly apiKey: string;
}

export interface ByokProbeOptions {
  readonly timeoutMs?: number;
  readonly signal?: AbortSignal;
  readonly activeKeys?: readonly string[];
  readonly fetchImpl?: typeof fetch;
}

export interface ByokConnectionProbeResult {
  readonly ok: boolean;
  readonly aborted?: boolean;
  readonly providerKind: ProviderKind;
  readonly statusCode: number;
  readonly latencyMs: number;
  readonly endpointUrl: string;
  readonly message: string;
  readonly warning?: string;
  readonly corsHelpCommand?: string;
}

function buildProbeRequest(
  kind: ProviderKind,
  normalizedBaseUrl: string,
  modelId: string,
  apiKey: string
): { readonly url: string; readonly headers: Record<string, string> } {
  const key = apiKey.trim();
  if (kind === 'gemini') {
    const safeModel = sanitizeGeminiModelId(modelId || PROVIDER_DEFAULTS.gemini.defaultModel);
    return {
      url: resolveGeminiEndpointUrl(normalizedBaseUrl, safeModel, ''),
      headers: { 'x-goog-api-key': key },
    };
  }
  if (kind === 'anthropic') {
    return {
      url: resolveAnthropicEndpointUrl(normalizedBaseUrl, 'models'),
      headers: {
        'x-api-key': key,
        'anthropic-version': '2023-06-01',
        'anthropic-dangerous-direct-browser-access': 'true',
      },
    };
  }
  if (kind === 'ollama') {
    const headers: Record<string, string> = {};
    if (key) headers.Authorization = `Bearer ${key}`;
    return { url: resolveOpenAiCompatibleEndpointUrl('ollama', normalizedBaseUrl, 'models'), headers };
  }
  const headers: Record<string, string> = { Authorization: `Bearer ${key}` };
  if (kind === 'openrouter') headers['X-Title'] = 'TubeCAD Web Lite';
  return {
    url: resolveOpenAiCompatibleEndpointUrl(kind === 'openrouter' ? 'openrouter' : 'openai', normalizedBaseUrl, 'models'),
    headers,
  };
}

function extractOkDetail(kind: ProviderKind, rawBody: string): string {
  try {
    const obj = JSON.parse(rawBody) as Record<string, unknown>;
    if (Array.isArray(obj.data)) return ` · ${obj.data.length} model(s)`;
    if (typeof obj.name === 'string' && obj.name) return ` · ${obj.name.split('/').pop() ?? obj.name}`;
    if (kind === 'gemini' && Array.isArray(obj.models)) return ` · ${obj.models.length} model(s)`;
  } catch {
    // Non-JSON 2xx body is still valid connectivity
  }
  return '';
}

export async function probeByokProviderConnection(
  cfg: ByokConnectionProbeConfig,
  opts: ByokProbeOptions = {}
): Promise<ByokConnectionProbeResult> {
  const t0 = performance.now();
  const kind = cfg.providerKind;
  const elapsed = () => Math.max(0, Math.round((performance.now() - t0) * 10) / 10);
  const keyList = [...(opts.activeKeys ?? []), cfg.apiKey].filter((k) => k.trim().length >= 4);
  const redact = (s: string): string => redactApiKey(s, keyList);

  if (opts.signal?.aborted) {
    return {
      ok: false,
      aborted: true,
      providerKind: kind,
      statusCode: 0,
      latencyMs: elapsed(),
      endpointUrl: '',
      message: 'Connection test cancelled.',
    };
  }

  if (kind === 'mock-deterministic') {
    return {
      ok: true,
      providerKind: kind,
      statusCode: 200,
      latencyMs: elapsed(),
      endpointUrl: 'offline://mock-deterministic',
      message: '✓ Offline Deterministic provider ready (0 network, 0 API key required).',
    };
  }

  const urlCheck = validateProviderBaseUrl(kind, cfg.baseUrl);
  if (!urlCheck.ok) {
    return {
      ok: false,
      providerKind: kind,
      statusCode: 0,
      latencyMs: elapsed(),
      endpointUrl: '',
      message: redact(urlCheck.error ?? 'ERR_BYOK_URL: Invalid provider URL.'),
    };
  }

  const trimmedKey = cfg.apiKey.trim();
  if (PROVIDER_DEFAULTS[kind].requiresKey && !trimmedKey) {
    return {
      ok: false,
      providerKind: kind,
      statusCode: 0,
      latencyMs: elapsed(),
      endpointUrl: redact(urlCheck.normalizedUrl),
      message: `✕ ERR_BYOK_KEY: API key is required for ${PROVIDER_DEFAULTS[kind].label}.`,
      warning: urlCheck.warning ? redact(urlCheck.warning) : undefined,
    };
  }

  let req: { readonly url: string; readonly headers: Record<string, string> };
  try {
    req = buildProbeRequest(kind, urlCheck.normalizedUrl, cfg.modelId, trimmedKey);
  } catch (err) {
    return {
      ok: false,
      providerKind: kind,
      statusCode: 0,
      latencyMs: elapsed(),
      endpointUrl: '',
      message: redact(`✕ ${err instanceof Error ? err.message : String(err)}`),
    };
  }

  // Defense-in-depth: guarantee 0 API key characters on URL query string
  if (req.url.includes('key=') || (trimmedKey.length >= 4 && (req.url.includes(trimmedKey) || req.url.includes(encodeURIComponent(trimmedKey))))) {
    return {
      ok: false,
      providerKind: kind,
      statusCode: 0,
      latencyMs: elapsed(),
      endpointUrl: redact(req.url),
      message: '✕ ERR_BYOK_SECURITY: Refused to send API key in URL query string.',
    };
  }

  const timeoutMs = Math.max(200, Math.min(30000, Math.trunc(opts.timeoutMs ?? 8000)));
  const internalCtrl = new AbortController();
  let timedOut = false;
  const onExternalAbort = () => internalCtrl.abort();
  opts.signal?.addEventListener('abort', onExternalAbort, { once: true });
  const timer = globalThis.setTimeout(() => {
    timedOut = true;
    internalCtrl.abort();
  }, timeoutMs);

  const fetchFn = opts.fetchImpl ?? fetch;
  try {
    const resp = await fetchFn(req.url, {
      method: 'GET',
      headers: req.headers,
      signal: internalCtrl.signal,
    });
    const rawBody = await resp.text();
    const safeBody = redact(rawBody).replace(/\s+/g, ' ').trim().slice(0, 180);
    const ms = elapsed();

    if (resp.ok) {
      const detail = redact(extractOkDetail(kind, rawBody));
      return {
        ok: true,
        providerKind: kind,
        statusCode: resp.status,
        latencyMs: ms,
        endpointUrl: redact(req.url),
        message: redact(`✓ Connected to ${kind} (HTTP ${resp.status} · ${ms} ms${detail})`),
        warning: urlCheck.warning ? redact(urlCheck.warning) : undefined,
      };
    }

    const authHint =
      resp.status === 401 || resp.status === 403
        ? 'Auth failed — check API key'
        : resp.status === 404 || resp.status === 405
          ? `HTTP ${resp.status} (check Base URL or /models support)`
          : `HTTP ${resp.status} error`;
    return {
      ok: false,
      providerKind: kind,
      statusCode: resp.status,
      latencyMs: ms,
      endpointUrl: redact(req.url),
      message: redact(`✕ ${authHint} (HTTP ${resp.status}): ${safeBody || resp.statusText || 'Request rejected.'}`),
      warning: urlCheck.warning ? redact(urlCheck.warning) : undefined,
    };
  } catch (err) {
    const ms = elapsed();
    if (opts.signal?.aborted) {
      return {
        ok: false,
        aborted: true,
        providerKind: kind,
        statusCode: 0,
        latencyMs: ms,
        endpointUrl: redact(req.url),
        message: 'Connection test cancelled.',
      };
    }
    if (timedOut) {
      return {
        ok: false,
        providerKind: kind,
        statusCode: 0,
        latencyMs: ms,
        endpointUrl: redact(req.url),
        message: redact(`✕ Connection timed out after ${timeoutMs} ms (${kind}).`),
      };
    }
    const rawErr = redact(err instanceof Error ? err.message : String(err));
    const isLocal = kind === 'ollama' || /127\.0\.0\.1|localhost|\[::1\]/.test(req.url);
    const corsCmd = isLocal ? redact(buildOllamaCorsHelpCommand()) : undefined;
    return {
      ok: false,
      providerKind: kind,
      statusCode: 0,
      latencyMs: ms,
      endpointUrl: redact(req.url),
      message: isLocal
        ? redact(`✕ Cannot reach local endpoint (${rawErr}). Enable OLLAMA_ORIGINS CORS.`)
        : redact(`✕ Network/CORS error reaching ${kind} (${rawErr}).`),
      warning: urlCheck.warning ? redact(urlCheck.warning) : undefined,
      corsHelpCommand: corsCmd,
    };
  } finally {
    globalThis.clearTimeout(timer);
    opts.signal?.removeEventListener('abort', onExternalAbort);
  }
}
