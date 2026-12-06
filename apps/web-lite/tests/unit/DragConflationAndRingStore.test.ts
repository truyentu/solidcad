// apps/web-lite/tests/unit/DragConflationAndRingStore.test.ts
import { describe, expect, it } from 'vitest';
import {
  RequestIdAllocator31Bit,
  SingleSlotDragConflationQueue,
} from '../../src/protocol/IKernelTransport';
import { OpfsProjectStore } from '../../src/storage/OpfsProjectStore';

function installInMemoryIndexedDbShim(): Map<string, string> {
  const backing = new Map<string, string>();
  const fakeFactory = {
    open: (_name: string, _version?: number) => {
      const req: Record<string, unknown> = {
        result: null,
        error: null,
        onupgradeneeded: null as (() => void) | null,
        onsuccess: null as (() => void) | null,
        onerror: null as (() => void) | null,
      };
      const storeNames = new Set<string>(['ring_slots']);
      const db = {
        objectStoreNames: { contains: (n: string) => storeNames.has(n) },
        createObjectStore: (n: string) => {
          storeNames.add(n);
          return {};
        },
        close: () => {},
        transaction: (_storeName: string, _mode: string) => {
          const tx: Record<string, unknown> = {
            oncomplete: null as (() => void) | null,
            onerror: null as (() => void) | null,
            error: null,
            objectStore: () => ({
              put: (val: string, key: string) => {
                backing.set(key, val);
                queueMicrotask(() => (tx.oncomplete as (() => void) | null)?.());
              },
              get: (key: string) => {
                const getReq: Record<string, unknown> = {
                  result: backing.get(key),
                  error: null,
                  onsuccess: null as (() => void) | null,
                  onerror: null as (() => void) | null,
                };
                queueMicrotask(() => (getReq.onsuccess as (() => void) | null)?.());
                return getReq;
              },
            }),
          };
          return tx;
        },
      };
      req.result = db;
      queueMicrotask(() => {
        (req.onupgradeneeded as (() => void) | null)?.();
        (req.onsuccess as (() => void) | null)?.();
      });
      return req;
    },
  };
  (globalThis as unknown as { indexedDB: unknown }).indexedDB = fakeFactory;
  return backing;
}

describe('W2-T1: 60 FPS SingleSlotDragConflationQueue & 31-Bit RequestIdAllocator', () => {
  it('conflates 30 rapid pointermove drag calls while #1 is in-flight so ONLY #1 and #30 execute', async () => {
    const queue = new SingleSlotDragConflationQueue();
    const executedFrames: number[] = [];
    let releaseFirstFrame!: () => void;
    const firstFrameGate = new Promise<void>((res) => {
      releaseFirstFrame = res;
    });

    const executor = async (_method: string, params: Record<string, unknown>) => {
      const step = Number(params.step);
      executedFrames.push(step);
      if (step === 1) {
        await firstFrameGate;
      }
      return { id: step, result: { step } };
    };

    const promises: Promise<unknown>[] = [];
    for (let step = 1; step <= 30; step++) {
      promises.push(queue.enqueue('sketch-drag', 'sketch.solve_drag', { step }, executor));
    }

    // Release frame #1 after all 29 follow-up pointermove events have queued
    releaseFirstFrame();
    const results = await Promise.all(promises);

    // ONLY frame #1 and the freshest frame #30 were dispatched to the Worker!
    expect(executedFrames).toEqual([1, 30]);
    expect(results[0]).toEqual({ id: 1, result: { step: 1 } });
    for (let i = 1; i <= 28; i++) {
      expect(results[i]).toBeNull(); // Superseded intermediate frames
    }
    expect(results[29]).toEqual({ id: 30, result: { step: 30 } });
  });

  it('allocates strictly positive 31-bit request IDs and rolls over cleanly from 0x7FFFFFFF -> 1', () => {
    const alloc = new RequestIdAllocator31Bit();
    expect(alloc.next()).toBe(1);
    expect(alloc.next()).toBe(2);

    const nearMax = new RequestIdAllocator31Bit(0x7ffffffe);
    expect(nearMax.next()).toBe(0x7fffffff);
    expect(nearMax.next()).toBe(1);
    expect(nearMax.next()).toBe(2);
  });

  it('falls back cleanly to IndexedDB 2-slot ping-pong ring when OPFS is unavailable or throws', async () => {
    const idbMap = installInMemoryIndexedDbShim();
    const prevNav = globalThis.navigator;
    Object.defineProperty(globalThis, 'navigator', {
      value: {
        storage: {
          getDirectory: () => Promise.reject(new Error('OPFS blocked by browser policy')),
        },
      },
      configurable: true,
    });

    try {
      const store = new OpfsProjectStore();
      const m0 = await store.saveImmediate('hash_v1_aaaa', { schemaVersion: 3, step: 1 });
      expect(m0.activeSlot).toBe(0);
      expect(store.lastStorageBackend).toBe('indexeddb');

      const m1 = await store.saveImmediate('hash_v2_bbbb', { schemaVersion: 3, step: 2 });
      expect(m1.activeSlot).toBe(1);

      const m2 = await store.saveImmediate('hash_v3_cccc', { schemaVersion: 3, step: 3 });
      expect(m2.activeSlot).toBe(0);
      expect(idbMap.has('autosave_slot_0.tcproj')).toBe(true);
      expect(idbMap.has('autosave_slot_1.tcproj')).toBe(true);

      const restored = await store.loadLatestValid();
      expect(restored).not.toBeNull();
      expect(restored!.slot).toBe(0);
      expect(restored!.stateHash).toBe('hash_v3_cccc');
      expect(restored!.projectJson.step).toBe(3);

      // Simulate power-loss corruption in active slot 0 -> must recover previous intact slot 1 without deleting!
      idbMap.set('autosave_slot_0.tcproj', '{truncated_corrupt_json');
      const fallbackRestored = await store.loadLatestValid();
      expect(fallbackRestored).not.toBeNull();
      expect(fallbackRestored!.slot).toBe(1);
      expect(fallbackRestored!.projectJson.step).toBe(2);
      expect(idbMap.size).toBe(3); // Zero deletions!
    } finally {
      Object.defineProperty(globalThis, 'navigator', { value: prevNav, configurable: true });
    }
  });

  it('suppresses premature OPFS Saved status when 2 rapid commits overlap within debounce window', async () => {
    installInMemoryIndexedDbShim();
    const store = new OpfsProjectStore({ disableOpfs: true });
    const statuses: string[] = [];

    // Commit #1 schedules autosave with 40 ms debounce
    store.scheduleAutosave(
      async () => ({ stateHash: 'hash_1', projectJson: { schemaVersion: 3, seq: 1 } }),
      (st) => statuses.push(st),
      40
    );

    // Commit #2 begins BEFORE Commit #1's debounce fires and stays in-flight past 40 ms
    store.beginMutation();
    await new Promise((r) => setTimeout(r, 80));

    // Commit #1's debounce fired & wrote while Commit #2 was in-flight -> MUST NOT falsely emit 'OPFS Saved ✓'
    expect(statuses).toEqual(['Saving...']);

    // Commit #2 finishes and schedules its own autosave
    store.endMutation();
    store.scheduleAutosave(
      async () => ({ stateHash: 'hash_2', projectJson: { schemaVersion: 3, seq: 2 } }),
      (st) => statuses.push(st),
      30
    );
    await store.flushPending();

    expect(statuses[statuses.length - 1]).toBe('OPFS Saved ✓');
    const latest = await store.loadLatestValid();
    expect(latest?.stateHash).toBe('hash_2');
  });
});
