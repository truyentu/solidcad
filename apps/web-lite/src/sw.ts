// apps/web-lite/src/sw.ts
// Zero-COOP/COEP Offline-First PWA Service Worker with Raw Uncompressed application/wasm Cache Guard (<= 450 lines).

const swSelf = self as unknown as ServiceWorkerGlobalScope;

// Replaced at build/dev time by tubecadWasmBridgePlugin in vite.config.ts:
declare const __TUBECAD_PRECACHE_URLS__: readonly string[];
declare const __TUBECAD_WASM_CACHE_VER__: string;

const PRECACHE_URLS: readonly string[] = __TUBECAD_PRECACHE_URLS__;
const CACHE_NAME: string = __TUBECAD_WASM_CACHE_VER__;

/**
 * Prevents double-decompression CompileError in WebAssembly.instantiateStreaming:
 * Reads the already-decompressed raw Wasm ArrayBuffer (verifying `\0asm` magic) and stores a clean Response
 * WITHOUT any `Content-Encoding` header and WITH `Content-Type: application/wasm`.
 */
async function normalizeAndCacheResponse(cache: Cache, reqUrl: string, netResp: Response): Promise<Response> {
  if (!netResp.ok) return netResp;
  const pathname = new URL(reqUrl, swSelf.location.origin).pathname;

  if (pathname.endsWith('.wasm')) {
    const rawWasm = await netResp.arrayBuffer();
    if (rawWasm.byteLength >= 4) {
      const magic = new Uint8Array(rawWasm, 0, 4);
      if (magic[0] !== 0x00 || magic[1] !== 0x61 || magic[2] !== 0x73 || magic[3] !== 0x6d) {
        return new Response(rawWasm, { status: 502, statusText: 'Invalid Wasm magic' });
      }
    }
    const cleanHeaders = new Headers({
      'Content-Type': 'application/wasm',
      'Content-Length': String(rawWasm.byteLength),
      'Cache-Control': 'public, max-age=31536000, immutable',
    });
    const cleanForCache = new Response(rawWasm.slice(0), { status: 200, headers: cleanHeaders });
    await cache.put(pathname, cleanForCache);
    return new Response(rawWasm, { status: 200, headers: cleanHeaders });
  }

  const bodyBuf = await netResp.arrayBuffer();
  const contentType =
    netResp.headers.get('Content-Type') ??
    (pathname.endsWith('.mjs') || pathname.endsWith('.js')
      ? 'application/javascript; charset=utf-8'
      : pathname.endsWith('.css')
        ? 'text/css; charset=utf-8'
        : pathname.endsWith('.svg')
          ? 'image/svg+xml'
          : pathname.endsWith('.webmanifest')
            ? 'application/manifest+json'
            : 'text/html; charset=utf-8');

  const cleanHeaders = new Headers({
    'Content-Type': contentType,
    'Content-Length': String(bodyBuf.byteLength),
  });
  await cache.put(pathname, new Response(bodyBuf.slice(0), { status: 200, headers: cleanHeaders }));
  return new Response(bodyBuf, { status: 200, headers: cleanHeaders });
}

swSelf.addEventListener('install', (event: ExtendableEvent) => {
  event.waitUntil(
    (async () => {
      const cache = await caches.open(CACHE_NAME);
      await Promise.all(
        PRECACHE_URLS.map(async (url) => {
          try {
            const resp = await fetch(url, { cache: 'no-cache' });
            if (resp.ok) {
              await normalizeAndCacheResponse(cache, new URL(url, swSelf.location.origin).href, resp);
            }
          } catch {
            // Ignore transient offline error during install
          }
        })
      );
      await swSelf.skipWaiting();
    })()
  );
});

swSelf.addEventListener('activate', (event: ExtendableEvent) => {
  event.waitUntil(swSelf.clients.claim());
});

swSelf.addEventListener('fetch', (event: FetchEvent) => {
  const req = event.request;
  if (req.method !== 'GET') return;

  const url = new URL(req.url);
  if (url.origin !== swSelf.location.origin) return;

  event.respondWith(
    (async () => {
      const cache = await caches.open(CACHE_NAME);
      const pathname = url.pathname === '/' ? '/index.html' : url.pathname;

      // Cache-first for immutable Wasm & hashed assets (< 300 ms offline & warm boot!)
      if (pathname.startsWith('/wasm/') || pathname.startsWith('/assets/') || pathname.startsWith('/icons/')) {
        const cached = (await cache.match(url.pathname)) ?? (await cache.match(pathname));
        if (cached) return cached;
      }

      try {
        const netResp = await fetch(req);
        if (netResp.ok) {
          return await normalizeAndCacheResponse(cache, req.url, netResp);
        }
      } catch {
        // Offline fallback to CacheStorage
      }

      const cachedFallback =
        (await cache.match(url.pathname)) ??
        (await cache.match(pathname)) ??
        (req.mode === 'navigate' ? await cache.match('/index.html') : undefined);

      if (cachedFallback) return cachedFallback;
      return new Response('Offline resource unavailable', { status: 503 });
    })()
  );
});
