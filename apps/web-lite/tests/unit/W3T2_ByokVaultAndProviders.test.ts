// apps/web-lite/tests/unit/W3T2_ByokVaultAndProviders.test.ts
// W3-T2: ByokKeyVault WebCrypto PBKDF2/AES-GCM, SecureContext Fallback, 6 BYOK Adapters, Retry/Abort/Redaction/URL-Guard.

import http, { type IncomingHttpHeaders, type Server } from 'node:http';
import type { AddressInfo } from 'node:net';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import {
  BYOK_LOCAL_VAULT_KEY,
  BYOK_SESSION_STORAGE_KEY,
  ByokKeyVault,
  redactApiKey,
} from '../../src/copilot/ByokKeyVault';
import {
  AnthropicBrowserProvider,
  GeminiBrowserProvider,
  OpenAiCompatibleBrowserProvider,
  sanitizeGeminiModelId,
  validateProviderBaseUrl,
} from '../../src/copilot/ByokProviders';
import type { CadContextSnapshotJson, VerifyReportJson } from '../../src/protocol/KernelTypes';

class MemoryStorage implements Storage {
  private readonly map = new Map<string, string>();
  get length(): number { return this.map.size; }
  clear(): void { this.map.clear(); }
  getItem(key: string): string | null { return this.map.get(key) ?? null; }
  key(index: number): string | null { return Array.from(this.map.keys())[index] ?? null; }
  removeItem(key: string): void { this.map.delete(key); }
  setItem(key: string, value: string): void { this.map.set(key, value); }
}

const MINIMAL_SNAPSHOT: CadContextSnapshotJson = {
  schemaVersion: 'cad_context_snapshot.v1',
  detailLevel: 'Standard',
  globalAndScan: { scanLoaded: false, scanTriangleCount: 0 },
  parametricDag: { rollbackIndex: -1, stateHash: 'abc', nodes: [], activeBodies: [] },
  brepWingedGraph: {},
  structuredDiagnostics: [],
};

// Valid minimal PNG header (256x256 in IHDR) padded > 100 bytes for VQA header validation
function makeFakePng256Base64(): string {
  const buf = new Uint8Array(128);
  buf.set([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a], 0);
  const dv = new DataView(buf.buffer);
  dv.setUint32(8, 13, false);
  buf.set([0x49, 0x48, 0x44, 0x52], 12); // IHDR
  dv.setUint32(16, 256, false);
  dv.setUint32(20, 256, false);
  let bin = '';
  for (let i = 0; i < buf.length; i++) bin += String.fromCharCode(buf[i]!);
  return globalThis.btoa(bin);
}

describe('W3-T2: ByokKeyVault WebCrypto & Direct Browser BYOK Providers (Real Loopback HTTP)', () => {
  let server: Server;
  let baseUrl = '';
  let retryCounter = 0;
  const recorded: { url: string; headers: IncomingHttpHeaders; body: Record<string, unknown> }[] = [];

  beforeAll(async () => {
    const dec = new TextDecoder();
    server = http.createServer((req, res) => {
      const chunks: Uint8Array[] = [];
      req.on('data', (c: Uint8Array) => chunks.push(c));
      req.on('end', () => {
        let total = 0;
        for (const c of chunks) total += c.byteLength;
        const merged = new Uint8Array(total);
        let off = 0;
        for (const c of chunks) { merged.set(c, off); off += c.byteLength; }
        const raw = dec.decode(merged);
        const body = raw ? (JSON.parse(raw) as Record<string, unknown>) : {};
        recorded.push({ url: req.url ?? '', headers: req.headers, body });

        if ((req.url ?? '').includes('/slow/')) {
          setTimeout(() => {
            res.writeHead(200, { 'Content-Type': 'application/json' });
            res.end(JSON.stringify({ choices: [{ message: { content: 'pass' } }] }));
          }, 4000);
          return;
        }
        if ((req.url ?? '').includes('/echo-secret/')) {
          res.writeHead(401, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ error: `Invalid API key: ${req.headers.authorization ?? ''}` }));
          return;
        }
        if ((req.url ?? '').includes('/echo-boundary-secret/')) {
          res.writeHead(500, { 'Content-Type': 'text/plain' });
          res.end('X'.repeat(300) + String(req.headers.authorization ?? ''));
          return;
        }
        if ((req.url ?? '').includes('/retry/')) {
          retryCounter++;
          if (retryCounter === 1) {
            res.writeHead(429, { 'Retry-After': '0.02' });
            res.end('Rate limited numeric');
            return;
          }
          if (retryCounter === 2) {
            res.writeHead(429, { 'Retry-After': new Date(Date.now() + 20).toUTCString() });
            res.end('Rate limited date');
            return;
          }
          if (retryCounter === 3) {
            res.writeHead(503);
            res.end('Unavailable');
            return;
          }
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            choices: [{ message: { content: [{ type: 'text', text: "```python\nwith ws.sketch('XY') as sk:\n    sk.center_rect((0,0), w=40, h=40)\nws.extrude(sk, depth=5)\n```" }] } }],
            usage: { prompt_tokens: 10, completion_tokens: 20 },
          }));
          return;
        }
        if ((req.url ?? '').includes(':generateContent')) {
          const isVqa = JSON.stringify(body).includes('inline_data');
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            candidates: [{
              content: {
                parts: [
                  { text: 'internal hidden chain-of-thought', thought: true },
                  {
                    text: isVqa
                      ? '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": ""}'
                      : "```python\nws.fillet(edges=['B1.E1'], radius=3.0)\n```",
                  },
                ],
              },
            }],
            usageMetadata: { totalTokenCount: 42 },
          }));
          return;
        }
        if ((req.url ?? '').endsWith('/v1/messages')) {
          const isVqa = JSON.stringify(body).includes('base64');
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            content: [
              { type: 'thinking', thinking: 'private reasoning' },
              {
                type: 'text',
                text: isVqa
                  ? '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": ""}'
                  : "```python\nwith ws.sketch('XY') as sk:\n    sk.center_rect((0,0), w=50, h=30)\nws.extrude(sk, depth=6)\n```",
              },
            ],
            usage: { input_tokens: 15, output_tokens: 25 },
          }));
          return;
        }
        // Standard OpenAI / Ollama / OpenRouter
        const isVqa = JSON.stringify(body).includes('image_url');
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          choices: [{
            message: {
              content: isVqa
                ? '{"passed": true, "questions": [{"id": "VQA_01", "answer": "Yes"}], "feedback": ""}'
                : "```python\nwith ws.sketch('XY') as sk:\n    sk.center_rect((0,0), w=60, h=40)\nws.extrude(sk, depth=8)\n```",
            },
          }],
          usage: { prompt_tokens: 12, completion_tokens: 18 },
        }));
      });
    });
    await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', () => resolve()));
    const addr = server.address() as AddressInfo;
    baseUrl = `http://127.0.0.1:${addr.port}`;
  });

  afterAll(async () => {
    await new Promise<void>((resolve) => server.close(() => resolve()));
  });

  it('keeps localStorage empty in default Session-Only mode and degrades safely when crypto.subtle is unavailable', () => {
    const sess = new MemoryStorage();
    const loc = new MemoryStorage();
    const vault = new ByokKeyVault(sess, loc);
    vault.setApiKey('openai', 'sk-session-only-1234');
    expect(vault.storageMode).toBe('session-only');
    expect(loc.length).toBe(0);
    expect(sess.getItem(BYOK_SESSION_STORAGE_KEY)).toContain('sk-session-only-1234');

    const origCrypto = Object.getOwnPropertyDescriptor(globalThis, 'crypto');
    Object.defineProperty(globalThis, 'crypto', { value: undefined, configurable: true });
    try {
      const degraded = new ByokKeyVault(sess, loc);
      expect(degraded.webCryptoAvailable).toBe(false);
      expect(degraded.storageMode).toBe('session-only');
      expect(degraded.getApiKey('openai')).toBe('sk-session-only-1234');
    } finally {
      if (origCrypto) Object.defineProperty(globalThis, 'crypto', origCrypto);
    }
  });

  it('encrypts with real WebCrypto PBKDF2 (210k) + AES-GCM-256 with zero raw key leakage in localStorage', async () => {
    const sess = new MemoryStorage();
    const loc = new MemoryStorage();
    const vault = new ByokKeyVault(sess, loc);
    vault.setApiKey('gemini', 'sk-test-secret-999');
    await vault.saveEncryptedWithPassphrase('MasterPass2026!');

    const rawLocal = loc.getItem(BYOK_LOCAL_VAULT_KEY) ?? '';
    expect(rawLocal.length).toBeGreaterThan(40);
    expect(rawLocal).not.toContain('sk-test-secret-999');
    expect(sess.getItem(BYOK_SESSION_STORAGE_KEY)).toBeNull();

    // Simulate reload with fresh ByokKeyVault instance
    const reloaded = new ByokKeyVault(new MemoryStorage(), loc);
    expect(reloaded.isVaultLocked).toBe(true);
    expect(reloaded.getApiKey('gemini')).toBe('');
    expect(await reloaded.unlockWithPassphrase('wrong-pass')).toBe(false);
    expect(reloaded.isVaultLocked).toBe(true);
    expect(await reloaded.unlockWithPassphrase('MasterPass2026!')).toBe(true);
    expect(reloaded.isVaultLocked).toBe(false);
    expect(reloaded.getApiKey('gemini')).toBe('sk-test-secret-999');

    await reloaded.forgetKeys();
    expect(loc.length).toBe(0);
    expect(reloaded.getApiKey('gemini')).toBe('');

    // Partial forgetKeys(provider) in encrypted-passphrase mode must NEVER leak remaining keys to sessionStorage
    const sess2 = new MemoryStorage();
    const loc2 = new MemoryStorage();
    const vault2 = new ByokKeyVault(sess2, loc2);
    vault2.setApiKey('openai', 'sk-openai-multi-111');
    vault2.setApiKey('gemini', 'AIza-gemini-multi-222');
    await vault2.saveEncryptedWithPassphrase('VaultMulti2026!');
    await vault2.forgetKeys('openai');
    expect(sess2.getItem(BYOK_SESSION_STORAGE_KEY)).toBeNull();
    expect(vault2.getApiKey('openai')).toBe('');
    expect(vault2.getApiKey('gemini')).toBe('AIza-gemini-multi-222');
  });

  it('verifies Gemini (x-goog-api-key, 0 URL query key, thought filter), OpenAI/Ollama (array parts + 429/503 retry) & Anthropic (CORS header + thinking filter)', async () => {
    const ctrl = new AbortController();
    const fakeVerify: VerifyReportJson = { rewardTotal: 10.0, geometryValid: true, orthoPngBase64: makeFakePng256Base64() };

    // 1. Gemini
    recorded.length = 0;
    const gem = new GeminiBrowserProvider('gemini-2.5-pro', baseUrl, 'gem-secret-abc', true);
    const gemCands = await gem.generateCandidates({ prompt: 'fillet' }, MINIMAL_SNAPSHOT, 1, null, ctrl.signal);
    expect(String(gemCands[0]!.payload)).toBe("ws.fillet(edges=['B1.E1'], radius=3.0)");
    expect(recorded[0]!.url).not.toContain('key=');
    expect(recorded[0]!.headers['x-goog-api-key']).toBe('gem-secret-abc');
    const gemVqa = await gem.visualQaVerify({ prompt: 'fillet' }, MINIMAL_SNAPSHOT, fakeVerify, ctrl.signal);
    expect(gemVqa.passed).toBe(true);
    expect(JSON.stringify(recorded[1]!.body)).toContain('inline_data');

    // 2. OpenAI retry 429 (numeric + HTTP-date) + 503 + array content parts
    retryCounter = 0;
    const oaiRetry = new OpenAiCompatibleBrowserProvider('openai', 'gpt-4.1', `${baseUrl}/retry`, 'oai-secret-xyz', true);
    const oaiCands = await oaiRetry.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, ctrl.signal);
    expect(retryCounter).toBe(4);
    expect(String(oaiCands[0]!.payload)).toContain('ws.extrude');

    // 3. Ollama without API key -> NO Authorization header
    recorded.length = 0;
    const ollama = new OpenAiCompatibleBrowserProvider('ollama', 'qwen2.5-coder:14b', `${baseUrl}/v1`, '', true);
    await ollama.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, ctrl.signal);
    expect(recorded[0]!.headers.authorization).toBeUndefined();
    const oaiVqa = await ollama.visualQaVerify({ prompt: 'plate' }, MINIMAL_SNAPSHOT, fakeVerify, ctrl.signal);
    expect(oaiVqa.passed).toBe(true);
    expect(JSON.stringify(recorded[1]!.body)).toContain('data:image/png;base64,');

    // 4. Anthropic direct browser CORS header + skip thinking blocks + base64 VQA
    recorded.length = 0;
    const claude = new AnthropicBrowserProvider('claude-sonnet-4-5', baseUrl, 'ant-secret-777', true);
    const claudeCands = await claude.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, ctrl.signal);
    expect(String(claudeCands[0]!.payload)).toContain('ws.extrude');
    expect(recorded[0]!.headers['x-api-key']).toBe('ant-secret-777');
    expect(recorded[0]!.headers['anthropic-version']).toBe('2023-06-01');
    expect(recorded[0]!.headers['anthropic-dangerous-direct-browser-access']).toBe('true');
    const claudeVqa = await claude.visualQaVerify({ prompt: 'plate' }, MINIMAL_SNAPSHOT, fakeVerify, ctrl.signal);
    expect(claudeVqa.passed).toBe(true);
    expect(JSON.stringify(recorded[1]!.body)).toContain('base64');
  });

  it('enforces AbortSignal cancellation, key redaction on HTTP errors & strict URL/model guards', async () => {
    // 1. AbortSignal cancels delayed request cleanly
    const abortCtrl = new AbortController();
    const slowProv = new OpenAiCompatibleBrowserProvider('openai', 'gpt-4.1', `${baseUrl}/slow`, 'sk-slow-1234', false);
    const p = slowProv.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, abortCtrl.signal);
    setTimeout(() => abortCtrl.abort(), 50);
    await expect(p).rejects.toThrow();

    // 2. Redacts echoed secret on HTTP 401 AND at the 320-char slice boundary on HTTP 500
    const echoProv = new OpenAiCompatibleBrowserProvider('openai', 'gpt-4.1', `${baseUrl}/echo-secret`, 'sk-super-secret-98765', false);
    await expect(
      echoProv.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, new AbortController().signal)
    ).rejects.toThrow(/\*\*\*REDACTED\*\*\*/);
    expect(redactApiKey('Failed with sk-super-secret-98765 in header', ['sk-super-secret-98765'])).not.toContain('sk-super-secret-98765');

    const boundaryProv = new OpenAiCompatibleBrowserProvider('openai', 'gpt-4.1', `${baseUrl}/echo-boundary-secret`, 'sk-boundary-secret-999999', false);
    let boundaryErrMsg = '';
    try {
      await boundaryProv.generateCandidates({ prompt: 'plate' }, MINIMAL_SNAPSHOT, 1, null, new AbortController().signal);
    } catch (e) {
      boundaryErrMsg = e instanceof Error ? e.message : String(e);
    }
    expect(boundaryErrMsg).toContain('HTTP 500');
    expect(boundaryErrMsg).not.toContain('sk-bound');
    expect(boundaryErrMsg).not.toContain('boundary-secret');

    // 3. URL Guard & Gemini Model ID injection guard
    expect(validateProviderBaseUrl('openai', 'javascript:alert(1)').ok).toBe(false);
    expect(validateProviderBaseUrl('openai', 'file:///etc/passwd').ok).toBe(false);
    expect(validateProviderBaseUrl('openai', 'https://user:pass@evil.example/v1').ok).toBe(false);
    expect(validateProviderBaseUrl('openai', 'http://api.openai.com/v1').ok).toBe(false);
    expect(validateProviderBaseUrl('gemini', 'http://evil.example').ok).toBe(false);
    expect(validateProviderBaseUrl('anthropic', 'http://evil.example').ok).toBe(false);
    expect(validateProviderBaseUrl('ollama', 'http://192.168.1.50:11434/v1').ok).toBe(true);
    expect(() => sanitizeGeminiModelId('gemini-2.5-pro?key=leak')).toThrow();
    expect(() => sanitizeGeminiModelId('../evil/path')).toThrow();
    expect(() => sanitizeGeminiModelId('model#frag')).toThrow();
  });
});
