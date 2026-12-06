// apps/web-lite/tests/e2e/w2_t5_offline_pwa_and_opfs.spec.ts
// W2-T5: Zero-COOP/COEP Offline-First Service Worker Boot & Atomic 2-Slot OPFS Crash-Recovery E2E.

import { expect, test } from '@playwright/test';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

test('W2-T5: crossOriginIsolated===false + Raw application/wasm SW Cache + 100% Offline Reload & OPFS Ring Restore', async ({ context, page }) => {
  // 1. Initial boot (online) -> register & activate /sw.js
  await waitForTubeCadBoot(page, '/?fresh=1');

  const swReady = await page.evaluate(async () => {
    expect_not_isolated: if (window.crossOriginIsolated !== false) throw new Error('Expected crossOriginIsolated === false');
    const reg = await navigator.serviceWorker.ready;
    return Boolean(reg.active);
  });
  expect(swReady).toBe(true);

  // Reload once while online so /sw.js controls the page and caches raw uncompressed application/wasm
  await page.reload();
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready));

  // Verify CacheStorage holds raw uncompressed /wasm/tubecad_kernel.wasm (0 Content-Encoding double-decompression trap!)
  const cacheAudit = await page.evaluate(async () => {
    const keys = await caches.keys();
    for (const k of keys) {
      const c = await caches.open(k);
      const hit = await c.match('/wasm/tubecad_kernel.wasm');
      if (hit) {
        const buf = await hit.clone().arrayBuffer();
        const magic = Array.from(new Uint8Array(buf, 0, 4));
        return {
          found: true,
          contentType: hit.headers.get('Content-Type'),
          contentEncoding: hit.headers.get('Content-Encoding'),
          magic,
          byteLength: buf.byteLength,
        };
      }
    }
    return { found: false, contentType: null, contentEncoding: null, magic: [] as number[], byteLength: 0 };
  });
  expect(cacheAudit.found).toBe(true);
  expect(cacheAudit.contentType).toBe('application/wasm');
  expect(cacheAudit.contentEncoding).toBeNull();
  expect(cacheAudit.magic).toEqual([0x00, 0x61, 0x73, 0x6d]); // "\0asm"
  expect(cacheAudit.byteLength).toBeGreaterThan(20_000_000);

  // 2. Build a CAD Solid B1 and wait for Atomic 2-Slot Ping-Pong OPFS Autosave ("OPFS Saved ✓")
  await page.getByTestId('tree-plane--1').click();
  await page.getByTestId('tab-Solid3D').click();
  await page.getByTestId('tool-create-sketch').click();
  await page.waitForTimeout(260);
  await page.getByTestId('sk-rect').click();
  const p0 = await projectWorldToClient(page, [0, 0, 0]);
  const p1 = await projectWorldToClient(page, [60, 40, 0]);
  await page.mouse.click(p0.x, p0.y);
  await page.mouse.click(p1.x, p1.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 4);
  await page.getByTestId('btn-finish-sketch').click();

  await page.getByTestId('tool-extrude').click();
  await page.getByTestId('card-input-depthMm').fill('32 mm');
  await page.getByTestId('card-btn-ok').click();

  await expect(page.getByTestId('autosave-status')).toHaveText('OPFS Saved ✓', { timeout: 10000 });
  const hashBeforeOffline = await page.evaluate(async () => {
    await window.__TUBECAD__!.opfsStore.flushPending();
    return window.__TUBECAD__!.store.stateHash.value;
  });
  expect(hashBeforeOffline).toHaveLength(24);

  // 3. Switch Browser Context 100% OFFLINE & Reload (NO ?fresh=1 so OPFS auto-restores!)
  await context.setOffline(true);
  try {
    await page.goto('http://127.0.0.1:4173/');
    await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 15000 });

    const offlineBoot = await page.evaluate(() => ({
      crossOriginIsolated: window.crossOriginIsolated,
      wasmInitMs: window.__TUBECAD__!.wasmInitDurationMs,
      bootMs: window.__TUBECAD__!.bootDurationMs,
      restoredHash: window.__TUBECAD__!.store.stateHash.value,
      status: window.__TUBECAD__!.store.autosaveStatus.value,
      hasB1: window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.some((b) => b.bodyHandle === 'B1') ?? false,
    }));

    expect(offlineBoot.crossOriginIsolated).toBe(false);
    expect(offlineBoot.wasmInitMs).toBeLessThan(600);
    expect(offlineBoot.status).toBe('Offline Restored ✓');
    expect(offlineBoot.restoredHash).toBe(hashBeforeOffline);
    expect(offlineBoot.hasB1).toBe(true);
  } finally {
    await context.setOffline(false);
  }

  // 4. Verify real Chromium IndexedDB fallback in OpfsProjectStore when OPFS is unavailable/blocked!
  const idbFallbackCheck = await page.evaluate(async () => {
    const origGetDir = navigator.storage.getDirectory?.bind(navigator.storage);
    Object.defineProperty(navigator.storage, 'getDirectory', {
      value: () => Promise.reject(new DOMException('OPFS disabled for fallback test', 'SecurityError')),
      configurable: true,
    });
    try {
      const tc = window.__TUBECAD__!;
      const ser = await tc.store.router.call<{ stateHash: string; projectJson: Record<string, unknown> }>(
        'workspace.serialize',
        { schemaVersion: 3 }
      );
      await tc.opfsStore.saveImmediate('idb_slot_a', ser.result!.projectJson);
      await tc.opfsStore.saveImmediate(ser.result!.stateHash, ser.result!.projectJson);
      const backendAfterSave = tc.opfsStore.lastStorageBackend;
      const loaded = await tc.opfsStore.loadLatestValid();
      return {
        backendAfterSave,
        restoredHash: loaded?.stateHash ?? '',
        expectedHash: ser.result!.stateHash,
      };
    } finally {
      if (origGetDir) {
        Object.defineProperty(navigator.storage, 'getDirectory', { value: origGetDir, configurable: true });
      }
    }
  });
  expect(idbFallbackCheck.backendAfterSave).toBe('indexeddb');
  expect(idbFallbackCheck.restoredHash).toBe(idbFallbackCheck.expectedHash);

  // 5. Verify > 256 MiB Wasm Worker Heap Recycle when loading a scan-free .tcproj!
  const heapRecycleCheck = await page.evaluate(async () => {
    const tc = window.__TUBECAD__!;
    const ser = await tc.store.router.call<{ stateHash: string; projectJson: Record<string, unknown> }>(
      'workspace.serialize',
      { schemaVersion: 3 }
    );
    const wasmBefore = tc.store.router.currentTransport as {
      wasmHeapBytes: number;
      preallocateHeapBytes: (n: number) => Promise<number>;
    };
    const bloatedBytes = await wasmBefore.preallocateHeapBytes(264 * 1024 * 1024);
    const ok = await tc.store.loadProjectJson(ser.result!.projectJson);
    const wasmAfter = tc.store.router.currentTransport as { wasmHeapBytes: number };
    return {
      ok,
      bloatedMiB: bloatedBytes / (1024 * 1024),
      afterMiB: wasmAfter.wasmHeapBytes / (1024 * 1024),
      recycleCount: tc.store.wasmRecycleCount.value,
      hashAfter: tc.store.stateHash.value,
    };
  });
  expect(heapRecycleCheck.ok).toBe(true);
  expect(heapRecycleCheck.bloatedMiB).toBeGreaterThan(256);
  expect(heapRecycleCheck.afterMiB).toBeLessThan(110);
  expect(heapRecycleCheck.recycleCount).toBe(1);
  expect(heapRecycleCheck.hashAfter).toBe(hashBeforeOffline);
});
