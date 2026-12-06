// apps/web-lite/src/storage/OpfsProjectStore.ts
// Zero-Delete 2-Slot Ping-Pong OPFS Ring Autosave (.tcproj v3) with IndexedDB fallback (SPEC-WEB-P2-v1.0 §4.4).

export interface AutosaveMetaRecord {
  readonly activeSlot: 0 | 1;
  readonly stateHash: string;
  readonly updatedAtIso: string;
}

export interface RestoredAutosavePayload {
  readonly slot: 0 | 1;
  readonly stateHash: string;
  readonly updatedAtIso: string;
  readonly projectJson: Record<string, unknown>;
}

const SLOT_FILES = ['autosave_slot_0.tcproj', 'autosave_slot_1.tcproj'] as const;
const META_FILE = 'autosave_meta.json';
const IDB_NAME = 'tubecad_weblite_autosave_v1';
const IDB_STORE = 'ring_slots';

async function openFallbackIdb(): Promise<IDBDatabase> {
  return new Promise<IDBDatabase>((resolve, reject) => {
    const req = indexedDB.open(IDB_NAME, 1);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains(IDB_STORE)) {
        db.createObjectStore(IDB_STORE);
      }
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}

async function idbPut(key: string, val: string): Promise<void> {
  const db = await openFallbackIdb();
  await new Promise<void>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readwrite');
    tx.objectStore(IDB_STORE).put(val, key);
    tx.oncomplete = () => {
      db.close();
      resolve();
    };
    tx.onerror = () => {
      db.close();
      reject(tx.error);
    };
  });
}

async function idbGet(key: string): Promise<string | null> {
  const db = await openFallbackIdb();
  return new Promise<string | null>((resolve, reject) => {
    const tx = db.transaction(IDB_STORE, 'readonly');
    const req = tx.objectStore(IDB_STORE).get(key);
    req.onsuccess = () => {
      db.close();
      resolve(typeof req.result === 'string' ? req.result : null);
    };
    req.onerror = () => {
      db.close();
      reject(req.error);
    };
  });
}

async function writeOpfsTextFile(root: FileSystemDirectoryHandle, fileName: string, content: string): Promise<void> {
  const handle = await root.getFileHandle(fileName, { create: true });
  const writable = await handle.createWritable({ keepExistingData: false });
  await writable.write(content);
  await writable.close();
}

async function readOpfsTextFile(root: FileSystemDirectoryHandle, fileName: string): Promise<string | null> {
  try {
    const handle = await root.getFileHandle(fileName, { create: false });
    const file = await handle.getFile();
    return await file.text();
  } catch {
    return null;
  }
}

/**
 * Atomic 2-slot ping-pong autosave ring:
 * - Writes to inactive slot FIRST (`autosave_slot_0.tcproj` or `autosave_slot_1.tcproj`)
 * - Updates pointer `autosave_meta.json` ONLY after the slot write succeeds
 * - NEVER calls `removeEntry()` or deletes any file (100% compliant with Zero-Delete safety rule).
 */
export class OpfsProjectStore {
  private lastSlot: 0 | 1 = 1;
  private lastBackend: 'opfs' | 'indexeddb' | 'none' = 'none';
  private readonly forceDisableOpfs: boolean;
  private debounceTimer: ReturnType<typeof setTimeout> | null = null;
  private pendingFlushTask: (() => void) | null = null;
  private saveChain: Promise<void> = Promise.resolve();
  private saveGeneration = 0;
  private inFlightMutations = 0;
  private pendingSaves = 0;

  constructor(options?: { readonly disableOpfs?: boolean }) {
    this.forceDisableOpfs = Boolean(options?.disableOpfs);
  }

  get lastStorageBackend(): 'opfs' | 'indexeddb' | 'none' {
    return this.lastBackend;
  }

  private async getOpfsDir(): Promise<FileSystemDirectoryHandle | null> {
    if (this.forceDisableOpfs) return null;
    try {
      if (typeof navigator !== 'undefined' && navigator.storage && 'getDirectory' in navigator.storage) {
        return await navigator.storage.getDirectory();
      }
    } catch {
      // Fallback to IndexedDB
    }
    return null;
  }

  beginMutation(): void {
    this.inFlightMutations += 1;
  }

  endMutation(): void {
    this.inFlightMutations = Math.max(0, this.inFlightMutations - 1);
  }

  hasPendingWork(): boolean {
    return this.inFlightMutations > 0 || this.debounceTimer !== null || this.pendingSaves > 0;
  }

  scheduleAutosave(
    fetchProject: () => Promise<{ stateHash: string; projectJson: Record<string, unknown> } | null>,
    onStatus?: (status: 'Saving...' | 'OPFS Saved ✓') => void,
    debounceMs = 350
  ): void {
    const myGen = ++this.saveGeneration;
    onStatus?.('Saving...');
    if (this.debounceTimer !== null) {
      globalThis.clearTimeout(this.debounceTimer);
      this.debounceTimer = null;
    }
    const enqueueSave = () => {
      this.debounceTimer = null;
      this.pendingFlushTask = null;
      this.pendingSaves += 1;
      this.saveChain = this.saveChain.then(async () => {
        try {
          const payload = await fetchProject();
          if (payload) {
            await this.saveImmediate(payload.stateHash, payload.projectJson);
            if (myGen === this.saveGeneration && this.inFlightMutations === 0 && this.debounceTimer === null) {
              onStatus?.('OPFS Saved ✓');
            }
          }
        } finally {
          this.pendingSaves = Math.max(0, this.pendingSaves - 1);
        }
      });
    };
    this.pendingFlushTask = enqueueSave;
    this.debounceTimer = globalThis.setTimeout(enqueueSave, debounceMs);
  }

  cancelPendingDebounce(): void {
    if (this.debounceTimer !== null) {
      globalThis.clearTimeout(this.debounceTimer);
      this.debounceTimer = null;
    }
    this.pendingFlushTask = null;
  }

  async flushPending(): Promise<void> {
    if (this.debounceTimer !== null) {
      globalThis.clearTimeout(this.debounceTimer);
      this.debounceTimer = null;
    }
    if (this.pendingFlushTask) {
      const fn = this.pendingFlushTask;
      this.pendingFlushTask = null;
      fn();
    }
    await this.saveChain;
  }

  async saveImmediate(stateHash: string, projectJson: Record<string, unknown>): Promise<AutosaveMetaRecord> {
    const nextSlot: 0 | 1 = this.lastSlot === 0 ? 1 : 0;
    const slotFileName = SLOT_FILES[nextSlot];
    const serializedProject = JSON.stringify(projectJson);
    const meta: AutosaveMetaRecord = {
      activeSlot: nextSlot,
      stateHash,
      updatedAtIso: new Date().toISOString(),
    };
    const serializedMeta = JSON.stringify(meta);

    const opfsRoot = await this.getOpfsDir();
    let wroteOpfs = false;
    if (opfsRoot) {
      try {
        await writeOpfsTextFile(opfsRoot, slotFileName, serializedProject);
        await writeOpfsTextFile(opfsRoot, META_FILE, serializedMeta);
        wroteOpfs = true;
        this.lastBackend = 'opfs';
      } catch {
        wroteOpfs = false;
      }
    }
    if (!wroteOpfs && typeof indexedDB !== 'undefined') {
      await idbPut(slotFileName, serializedProject);
      await idbPut(META_FILE, serializedMeta);
      this.lastBackend = 'indexeddb';
    }

    this.lastSlot = nextSlot;
    return meta;
  }

  async loadLatestValid(): Promise<RestoredAutosavePayload | null> {
    const opfsRoot = await this.getOpfsDir();
    const hasIdb = typeof indexedDB !== 'undefined';

    const tryParseMeta = (raw: string | null): AutosaveMetaRecord | null => {
      if (!raw) return null;
      try {
        const parsed = JSON.parse(raw) as AutosaveMetaRecord;
        return parsed && (parsed.activeSlot === 0 || parsed.activeSlot === 1) ? parsed : null;
      } catch {
        return null;
      }
    };

    const opfsMeta = opfsRoot ? tryParseMeta(await readOpfsTextFile(opfsRoot, META_FILE)) : null;
    const idbMeta = hasIdb ? tryParseMeta(await idbGet(META_FILE)) : null;

    let preferIdb = false;
    let meta: AutosaveMetaRecord | null = opfsMeta;
    if (!opfsMeta && idbMeta) {
      meta = idbMeta;
      preferIdb = true;
    } else if (opfsMeta && idbMeta && idbMeta.updatedAtIso > opfsMeta.updatedAtIso) {
      meta = idbMeta;
      preferIdb = true;
    }
    if (!meta) return null;

    const readText = async (name: string): Promise<string | null> => {
      if (preferIdb && hasIdb) {
        const txt = await idbGet(name);
        if (txt !== null) {
          this.lastBackend = 'indexeddb';
          return txt;
        }
      }
      if (opfsRoot) {
        const txt = await readOpfsTextFile(opfsRoot, name);
        if (txt !== null) {
          this.lastBackend = 'opfs';
          return txt;
        }
      }
      if (!preferIdb && hasIdb) {
        const txt = await idbGet(name);
        if (txt !== null) {
          this.lastBackend = 'indexeddb';
          return txt;
        }
      }
      return null;
    };

    const candidateSlots: (0 | 1)[] = meta.activeSlot === 1 ? [1, 0] : [0, 1];
    for (const slot of candidateSlots) {
      const rawProj = await readText(SLOT_FILES[slot]);
      if (!rawProj) continue;
      try {
        const parsed = JSON.parse(rawProj) as Record<string, unknown>;
        if (parsed && typeof parsed.schemaVersion === 'number') {
          this.lastSlot = slot;
          return {
            slot,
            stateHash: slot === meta.activeSlot ? meta.stateHash : '',
            updatedAtIso: meta.updatedAtIso,
            projectJson: parsed,
          };
        }
      } catch {
        continue;
      }
    }
    return null;
  }
}
