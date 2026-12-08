// apps/web-lite/src/copilot/ByokKeyVault.ts
// Zero-Backend Browser BYOK Key Vault: Session-Only default, WebCrypto PBKDF2-AES-GCM & Non-Extractable IDB Key (<= 450 lines).

import type { ProviderKind, VaultStorageMode } from './CopilotTypes';

export const BYOK_SESSION_STORAGE_KEY = 'tubecad.byok.session.v1';
export const BYOK_LOCAL_VAULT_KEY = 'tubecad.byok.vault.v1';
const IDB_DB_NAME = 'tubecad-byok-keystore';
const IDB_STORE_NAME = 'keys';
const IDB_KEY_ID = 'device-aes-gcm-v1';
const PBKDF2_ITERATIONS = 210000;

interface EncryptedVaultEnvelope {
  readonly v: 1;
  readonly mode: 'encrypted-passphrase' | 'device-bound-idb';
  readonly iterations?: number;
  readonly saltB64?: string;
  readonly ivB64: string;
  readonly ctB64: string;
}

function bytesToBase64(bytes: Uint8Array): string {
  let bin = '';
  for (let i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]!);
  return globalThis.btoa(bin);
}

function base64ToBytes(b64: string): Uint8Array {
  const bin = globalThis.atob(b64);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

export function isWebCryptoAvailable(): boolean {
  const g = globalThis as unknown as {
    crypto?: { subtle?: SubtleCrypto; getRandomValues?: (a: Uint8Array) => Uint8Array };
    isSecureContext?: boolean;
  };
  if (!g.crypto || !g.crypto.subtle || typeof g.crypto.getRandomValues !== 'function') {
    return false;
  }
  if (typeof window !== 'undefined' && window.isSecureContext === false) {
    return false;
  }
  return true;
}

export function redactApiKey(text: string, activeKeys: readonly string[]): string {
  let out = text;
  for (const rawKey of activeKeys) {
    const key = rawKey.trim();
    if (key.length < 4) continue;
    const variants = new Set<string>([key]);
    const encComp = encodeURIComponent(key);
    variants.add(encComp);
    variants.add(encComp.replace(/%[0-9A-F]{2}/g, (m) => m.toLowerCase()));
    try {
      const encUri = encodeURI(key);
      variants.add(encUri);
      variants.add(encUri.replace(/%[0-9A-F]{2}/g, (m) => m.toLowerCase()));
    } catch {
      // Ignore malformed surrogate sequences
    }
    variants.add(key.replace(/\//g, '\\/'));
    const jsonEsc = JSON.stringify(key).slice(1, -1);
    variants.add(jsonEsc);
    variants.add(jsonEsc.replace(/\//g, '\\/'));
    for (const v of variants) {
      if (v.length >= 4) out = out.split(v).join('***REDACTED***');
    }
  }
  return out;
}

function openIdbKeyStore(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    if (typeof indexedDB === 'undefined') {
      reject(new Error('IndexedDB unavailable in this runtime.'));
      return;
    }
    const req = indexedDB.open(IDB_DB_NAME, 1);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains(IDB_STORE_NAME)) {
        db.createObjectStore(IDB_STORE_NAME);
      }
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error ?? new Error('Failed to open IndexedDB keystore.'));
  });
}

async function getOrCreateDeviceCryptoKey(createIfMissing: boolean): Promise<CryptoKey | null> {
  const db = await openIdbKeyStore();
  try {
    const existing = await new Promise<CryptoKey | null>((resolve, reject) => {
      const tx = db.transaction(IDB_STORE_NAME, 'readonly');
      const req = tx.objectStore(IDB_STORE_NAME).get(IDB_KEY_ID);
      req.onsuccess = () => resolve((req.result as CryptoKey | undefined) ?? null);
      req.onerror = () => reject(req.error);
    });
    if (existing || !createIfMissing) return existing;

    const freshKey = await globalThis.crypto.subtle.generateKey(
      { name: 'AES-GCM', length: 256 },
      false, // Non-extractable! JavaScript cannot read raw key bytes.
      ['encrypt', 'decrypt']
    );
    await new Promise<void>((resolve, reject) => {
      const tx = db.transaction(IDB_STORE_NAME, 'readwrite');
      tx.objectStore(IDB_STORE_NAME).put(freshKey, IDB_KEY_ID);
      tx.oncomplete = () => resolve();
      tx.onerror = () => reject(tx.error);
    });
    return freshKey;
  } finally {
    db.close();
  }
}

async function clearDeviceCryptoKey(): Promise<void> {
  if (typeof indexedDB === 'undefined') return;
  try {
    const db = await openIdbKeyStore();
    try {
      await new Promise<void>((resolve, reject) => {
        const tx = db.transaction(IDB_STORE_NAME, 'readwrite');
        tx.objectStore(IDB_STORE_NAME).delete(IDB_KEY_ID);
        tx.oncomplete = () => resolve();
        tx.onerror = () => reject(tx.error);
      });
    } finally {
      db.close();
    }
  } catch {
    // Non-fatal if IDB was never initialized
  }
}

async function derivePassphraseAesKey(passphrase: string, salt: Uint8Array, iterations: number): Promise<CryptoKey> {
  const enc = new TextEncoder().encode(passphrase);
  const baseKey = await globalThis.crypto.subtle.importKey('raw', enc, 'PBKDF2', false, ['deriveKey']);
  return globalThis.crypto.subtle.deriveKey(
    { name: 'PBKDF2', salt: salt as BufferSource, iterations, hash: 'SHA-256' },
    baseKey,
    { name: 'AES-GCM', length: 256 },
    false,
    ['encrypt', 'decrypt']
  );
}

export class ByokKeyVault {
  readonly #keys = new Map<ProviderKind, string>();
  private mode: VaultStorageMode = 'session-only';
  private locked = false;

  constructor(
    private readonly sessionStore: Storage | null = typeof window !== 'undefined' ? window.sessionStorage : null,
    private readonly localStore: Storage | null = typeof window !== 'undefined' ? window.localStorage : null
  ) {
    this.hydrateFromStorages();
  }

  get storageMode(): VaultStorageMode {
    return isWebCryptoAvailable() ? this.mode : 'session-only';
  }

  get isVaultLocked(): boolean {
    return this.locked;
  }

  get webCryptoAvailable(): boolean {
    return isWebCryptoAvailable();
  }

  private hydrateFromStorages(): void {
    try {
      const rawSession = this.sessionStore?.getItem(BYOK_SESSION_STORAGE_KEY);
      if (rawSession) {
        const parsed = JSON.parse(rawSession) as Record<string, unknown>;
        for (const [k, v] of Object.entries(parsed)) {
          if (typeof v === 'string' && v.trim()) {
            this.#keys.set(k as ProviderKind, v.trim());
          }
        }
      }
    } catch {
      // Ignore corrupt ephemeral session JSON
    }

    const env = this.readLocalVaultEnvelope();
    if (env) {
      if (!isWebCryptoAvailable()) {
        this.mode = 'session-only';
        this.locked = false;
      } else {
        this.mode = env.mode;
        this.locked = this.#keys.size === 0;
      }
    }
  }

  private readLocalVaultEnvelope(): EncryptedVaultEnvelope | null {
    try {
      const raw = this.localStore?.getItem(BYOK_LOCAL_VAULT_KEY);
      if (!raw) return null;
      const parsed = JSON.parse(raw) as Partial<EncryptedVaultEnvelope>;
      if (
        parsed.v === 1 &&
        (parsed.mode === 'encrypted-passphrase' || parsed.mode === 'device-bound-idb') &&
        typeof parsed.ivB64 === 'string' &&
        typeof parsed.ctB64 === 'string'
      ) {
        return parsed as EncryptedVaultEnvelope;
      }
    } catch {
      // Ignore invalid vault JSON
    }
    return null;
  }

  private persistSession(): void {
    if (!this.sessionStore) return;
    if (this.#keys.size === 0) {
      this.sessionStore.removeItem(BYOK_SESSION_STORAGE_KEY);
      return;
    }
    const obj: Record<string, string> = {};
    for (const [k, v] of this.#keys.entries()) obj[k] = v;
    this.sessionStore.setItem(BYOK_SESSION_STORAGE_KEY, JSON.stringify(obj));
  }

  getApiKey(provider: ProviderKind): string {
    return this.#keys.get(provider) ?? '';
  }

  hasApiKey(provider: ProviderKind): boolean {
    return this.getApiKey(provider).length > 0;
  }

  getAllActiveKeyValues(): string[] {
    return Array.from(this.#keys.values()).filter((v) => v.length >= 4);
  }

  setApiKey(provider: ProviderKind, apiKey: string): void {
    const trimmed = apiKey.trim();
    if (trimmed) this.#keys.set(provider, trimmed);
    else this.#keys.delete(provider);
    if (this.mode === 'session-only') {
      this.persistSession();
    }
  }

  setSessionOnlyMode(): void {
    const wasIdb = this.mode === 'device-bound-idb';
    this.mode = 'session-only';
    this.locked = false;
    this.localStore?.removeItem(BYOK_LOCAL_VAULT_KEY);
    if (wasIdb) void clearDeviceCryptoKey();
    this.persistSession();
  }

  async saveEncryptedWithPassphrase(passphrase: string): Promise<void> {
    if (!isWebCryptoAvailable()) {
      this.mode = 'session-only';
      throw new Error('WebCrypto AES-GCM requires HTTPS or 127.0.0.1/localhost Secure Context.');
    }
    if (passphrase.length < 4) {
      throw new Error('Passphrase must be at least 4 characters.');
    }
    const salt = new Uint8Array(16);
    const iv = new Uint8Array(12);
    globalThis.crypto.getRandomValues(salt);
    globalThis.crypto.getRandomValues(iv);
    const aesKey = await derivePassphraseAesKey(passphrase, salt, PBKDF2_ITERATIONS);
    const payload = new TextEncoder().encode(JSON.stringify({ v: 1, keys: Object.fromEntries(this.#keys.entries()) }));
    const ctBuf = await globalThis.crypto.subtle.encrypt({ name: 'AES-GCM', iv }, aesKey, payload);
    const envelope: EncryptedVaultEnvelope = {
      v: 1,
      mode: 'encrypted-passphrase',
      iterations: PBKDF2_ITERATIONS,
      saltB64: bytesToBase64(salt),
      ivB64: bytesToBase64(iv),
      ctB64: bytesToBase64(new Uint8Array(ctBuf)),
    };
    this.localStore?.setItem(BYOK_LOCAL_VAULT_KEY, JSON.stringify(envelope));
    this.sessionStore?.removeItem(BYOK_SESSION_STORAGE_KEY);
    this.mode = 'encrypted-passphrase';
    this.locked = false;
  }

  async unlockWithPassphrase(passphrase: string): Promise<boolean> {
    if (!isWebCryptoAvailable()) return false;
    const env = this.readLocalVaultEnvelope();
    if (!env || env.mode !== 'encrypted-passphrase' || !env.saltB64) return false;
    try {
      const salt = base64ToBytes(env.saltB64);
      const iv = base64ToBytes(env.ivB64);
      const ct = base64ToBytes(env.ctB64);
      const aesKey = await derivePassphraseAesKey(passphrase, salt, env.iterations ?? PBKDF2_ITERATIONS);
      const plainBuf = await globalThis.crypto.subtle.decrypt(
        { name: 'AES-GCM', iv: iv as BufferSource },
        aesKey,
        ct as BufferSource
      );
      const parsed = JSON.parse(new TextDecoder().decode(plainBuf)) as { keys?: Record<string, string> };
      this.#keys.clear();
      for (const [k, v] of Object.entries(parsed.keys ?? {})) {
        if (typeof v === 'string' && v.trim()) this.#keys.set(k as ProviderKind, v.trim());
      }
      this.mode = 'encrypted-passphrase';
      this.locked = false;
      return true;
    } catch {
      return false;
    }
  }

  async saveDeviceBoundVault(): Promise<void> {
    if (!isWebCryptoAvailable()) {
      this.mode = 'session-only';
      throw new Error('WebCrypto AES-GCM requires HTTPS or 127.0.0.1/localhost Secure Context.');
    }
    const aesKey = await getOrCreateDeviceCryptoKey(true);
    if (!aesKey) throw new Error('Failed to initialize non-extractable IndexedDB CryptoKey.');
    const iv = new Uint8Array(12);
    globalThis.crypto.getRandomValues(iv);
    const payload = new TextEncoder().encode(JSON.stringify({ v: 1, keys: Object.fromEntries(this.#keys.entries()) }));
    const ctBuf = await globalThis.crypto.subtle.encrypt({ name: 'AES-GCM', iv }, aesKey, payload);
    const envelope: EncryptedVaultEnvelope = {
      v: 1,
      mode: 'device-bound-idb',
      ivB64: bytesToBase64(iv),
      ctB64: bytesToBase64(new Uint8Array(ctBuf)),
    };
    this.localStore?.setItem(BYOK_LOCAL_VAULT_KEY, JSON.stringify(envelope));
    this.sessionStore?.removeItem(BYOK_SESSION_STORAGE_KEY);
    this.mode = 'device-bound-idb';
    this.locked = false;
  }

  async tryAutoUnlockDeviceBound(): Promise<boolean> {
    if (!isWebCryptoAvailable()) return false;
    const env = this.readLocalVaultEnvelope();
    if (!env || env.mode !== 'device-bound-idb') return false;
    try {
      const aesKey = await getOrCreateDeviceCryptoKey(false);
      if (!aesKey) return false;
      const iv = base64ToBytes(env.ivB64);
      const ct = base64ToBytes(env.ctB64);
      const plainBuf = await globalThis.crypto.subtle.decrypt(
        { name: 'AES-GCM', iv: iv as BufferSource },
        aesKey,
        ct as BufferSource
      );
      const parsed = JSON.parse(new TextDecoder().decode(plainBuf)) as { keys?: Record<string, string> };
      this.#keys.clear();
      for (const [k, v] of Object.entries(parsed.keys ?? {})) {
        if (typeof v === 'string' && v.trim()) this.#keys.set(k as ProviderKind, v.trim());
      }
      this.mode = 'device-bound-idb';
      this.locked = false;
      return true;
    } catch {
      return false;
    }
  }

  async forgetKeys(provider?: ProviderKind): Promise<void> {
    if (provider) {
      this.#keys.delete(provider);
      if (this.mode === 'session-only') {
        this.persistSession();
        if (this.#keys.size > 0) return;
      } else if (this.#keys.size > 0) {
        this.sessionStore?.removeItem(BYOK_SESSION_STORAGE_KEY);
        if (this.mode === 'device-bound-idb' && isWebCryptoAvailable()) {
          await this.saveDeviceBoundVault();
        } else {
          // Passphrase is never stored; remove stale encrypted blob containing forgotten key without leaking remaining keys to sessionStorage
          this.localStore?.removeItem(BYOK_LOCAL_VAULT_KEY);
        }
        return;
      }
    } else {
      this.#keys.clear();
      this.sessionStore?.removeItem(BYOK_SESSION_STORAGE_KEY);
    }
    this.localStore?.removeItem(BYOK_LOCAL_VAULT_KEY);
    await clearDeviceCryptoKey();
    this.mode = 'session-only';
    this.locked = false;
  }
}
