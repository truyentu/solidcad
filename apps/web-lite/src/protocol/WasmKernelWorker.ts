// apps/web-lite/src/protocol/WasmKernelWorker.ts
// Dedicated Web Worker hosting tubecad_kernel.wasm with 4 GiB >>> 0 Guards & Transferable TCMS/TCEX (<= 450 lines).

import type createTubeCadKernel from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import type { TubeCadKernelModule, TcKernelInstancePtr } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import type { KernelBinaryAttachment, KernelRpcError } from './IKernelTransport';

const CHUNK_16_MIB = 16 * 1024 * 1024;
const utf8Encoder = new TextEncoder();
const utf8Decoder = new TextDecoder('utf-8');

let kernelMod: TubeCadKernelModule | null = null;
let kernelInst: TcKernelInstancePtr = 0;
let internalChunkId = 1000000;
let initPromise: Promise<void> | null = null;

function nextInternal31BitId(): number {
  internalChunkId = ((internalChunkId % 0x7fffffff) + 1) >>> 0;
  return internalChunkId;
}

function classifyBinaryFrame(ab: ArrayBuffer, fallbackReqId: number): KernelBinaryAttachment {
  if (ab.byteLength >= 16) {
    const dv = new DataView(ab);
    const m = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
    if (m === 'TCEX') {
      const fmt = dv.getUint16(6, true);
      const reqId = Number(dv.getBigUint64(8, true));
      return {
        kind: fmt === 3 ? 'TCEX_ZIP' : fmt === 2 ? 'TCEX_DXF' : 'TCEX_STEP',
        rpcRequestId: reqId || fallbackReqId,
        buffer: ab,
      };
    }
    if (m === 'TCMS' && ab.byteLength >= 64) {
      const reqId = Number(dv.getBigUint64(24, true));
      return {
        kind: 'TCMS',
        rpcRequestId: reqId || fallbackReqId,
        buffer: ab,
      };
    }
  }
  return { kind: 'TCMS', rpcRequestId: fallbackReqId, buffer: ab };
}

function invokeJsonRpcInternal(
  mod: TubeCadKernelModule,
  inst: TcKernelInstancePtr,
  id: number,
  method: string,
  params: Record<string, unknown>
): { parsed: { result?: unknown; error?: KernelRpcError }; binary?: KernelBinaryAttachment } {
  const reqText = JSON.stringify({ jsonrpc: '2.0', id, method, params });
  const reqBytes = utf8Encoder.encode(reqText);
  const ptr = reqBytes.byteLength > 0 ? mod._tc_alloc(reqBytes.byteLength) >>> 0 : 0;
  if (reqBytes.byteLength > 0) {
    if (ptr === 0) {
      throw new Error(`tc_alloc(${reqBytes.byteLength}) failed in Wasm Worker.`);
    }
    // Invariant #2: Always re-read mod.HEAPU8 after _tc_alloc in case memory grew!
    mod.HEAPU8.set(reqBytes, ptr);
  }

  let respLen = 0;
  try {
    respLen = mod._tc_rpc_invoke(inst, ptr, reqBytes.byteLength) >>> 0;
  } finally {
    if (ptr !== 0) mod._tc_free(ptr);
  }

  const jPtr = mod._tc_last_json_ptr(inst) >>> 0;
  const jsonStr = respLen > 0 ? utf8Decoder.decode(mod.HEAPU8.subarray(jPtr, jPtr + respLen)) : '{}';
  const parsed = JSON.parse(jsonStr) as { result?: unknown; error?: KernelRpcError };

  // Invariant #3: Slice binary attachment & call _tc_clear_binary_frame IMMEDIATELY!
  let binary: KernelBinaryAttachment | undefined;
  const binLen = mod._tc_take_binary_frame_len(inst) >>> 0;
  if (binLen > 0) {
    const binPtr = mod._tc_take_binary_frame_ptr(inst) >>> 0;
    if (binPtr !== 0) {
      const ab = mod.HEAPU8.slice(binPtr, binPtr + binLen).buffer;
      mod._tc_clear_binary_frame(inst);
      binary = classifyBinaryFrame(ab, id);
    } else {
      mod._tc_clear_binary_frame(inst);
    }
  }

  return { parsed, binary };
}

async function ensureKernelInitialized(): Promise<void> {
  if (kernelMod && kernelInst !== 0) return;
  if (initPromise) return initPromise;

  initPromise = (async () => {
    const t0 = performance.now();
    const mjsUrl = new URL('/wasm/tubecad_kernel.mjs', self.location.origin).href;
    const wasmUrl = new URL('/wasm/tubecad_kernel.wasm', self.location.origin).href;

    const factoryNs = (await import(/* @vite-ignore */ mjsUrl)) as {
      default: typeof createTubeCadKernel;
    };
    const mod = await factoryNs.default({
      locateFile: (p: string) => (p.endsWith('.wasm') ? wasmUrl : p),
    });

    const abi = mod._tc_abi_version() >>> 0;
    if (abi !== 0x00010000) {
      throw new Error(`ABI version mismatch: expected 0x00010000, got 0x${abi.toString(16)}`);
    }

    // Optional IDBFS mount for /workspace inside Worker
    try {
      const analyzed = mod.FS.analyzePath('/workspace');
      if (!analyzed.exists) {
        mod.FS.mkdirTree('/workspace');
      }
      if (mod.IDBFS) {
        mod.FS.mount(mod.IDBFS, {}, '/workspace');
        await new Promise<void>((resolve) => mod.FS.syncfs(true, () => resolve()));
      }
    } catch {
      // Non-fatal: OPFS ring handles primary browser autosave
    }

    const inst = mod._tc_kernel_create() >>> 0;
    if (inst === 0) {
      throw new Error('tc_kernel_create() returned null pointer.');
    }

    kernelMod = mod;
    kernelInst = inst;
    const initMs = performance.now() - t0;
    self.postMessage({
      type: 'worker_ready',
      abiVersion: abi,
      initTimeMs: initMs,
      wasmHeapBytes: mod.HEAPU8.byteLength >>> 0,
    });
  })();

  return initPromise;
}

// Serialize execution inside Worker so async File chunk reads never interleave with RPC calls
let workerQueue: Promise<void> = Promise.resolve();

self.onmessage = (ev: MessageEvent) => {
  const msg = ev.data as
    | { type: 'init' }
    | { type: 'rpc_call'; id: number; method: string; params?: Record<string, unknown> }
    | { type: 'stream_stl'; id: number; file: File }
    | { type: 'preallocate_heap'; id: number; minBytes: number }
    | { type: 'dispose' };

  workerQueue = workerQueue.then(async () => {
    try {
      if (msg.type === 'dispose') {
        if (kernelMod && kernelInst !== 0) {
          kernelMod._tc_kernel_destroy(kernelInst);
          kernelInst = 0;
        }
        self.postMessage({ type: 'disposed' });
        return;
      }

      await ensureKernelInitialized();
      if (msg.type === 'init') {
        return;
      }

      const mod = kernelMod!;
      const inst = kernelInst;

      if (msg.type === 'preallocate_heap') {
        const targetBytes = Math.max(0, Math.trunc(msg.minBytes)) >>> 0;
        if (targetBytes > (mod.HEAPU8.byteLength >>> 0)) {
          const p = mod._tc_alloc(targetBytes) >>> 0;
          if (p !== 0) mod._tc_free(p);
        }
        const heapBytes = mod.HEAPU8.byteLength >>> 0;
        self.postMessage({
          type: 'rpc_result',
          id: msg.id,
          result: { wasmHeapBytes: heapBytes },
          wasmHeapBytes: heapBytes,
        });
        return;
      }

      if (msg.type === 'rpc_call') {
        const { parsed, binary } = invokeJsonRpcInternal(mod, inst, msg.id, msg.method, msg.params ?? {});
        const transferList: Transferable[] = binary ? [binary.buffer] : [];
        self.postMessage(
          {
            type: 'rpc_result',
            id: msg.id,
            result: parsed.result,
            error: parsed.error,
            binaryAttachment: binary,
            wasmHeapBytes: mod.HEAPU8.byteLength >>> 0,
          },
          { transfer: transferList }
        );
        return;
      }

      if (msg.type === 'stream_stl') {
        const file = msg.file;
        const totalBytes = file.size;
        const beginRes = invokeJsonRpcInternal(mod, inst, nextInternal31BitId(), 'scan.stream_begin', {
          totalFileBytes: totalBytes,
          fileName: file.name || 'scan.stl',
        });
        if (beginRes.parsed.error) {
          self.postMessage({ type: 'rpc_result', id: msg.id, error: beginRes.parsed.error });
          return;
        }
        const streamId = ((beginRes.parsed.result as { streamId: number }).streamId ?? 0) >>> 0;

        // Invariant #5: Allocate ONE reusable 16 MiB + 24 B sliding buffer for the entire STL stream!
        const allocBytes = Math.min(CHUNK_16_MIB, Math.max(1024, totalBytes));
        const scratchPtr = mod._tc_alloc(24 + allocBytes) >>> 0;
        if (scratchPtr === 0) {
          self.postMessage({
            type: 'rpc_result',
            id: msg.id,
            error: { code: -32000, message: 'Failed to allocate 16 MiB STL stream scratch buffer.' },
          });
          return;
        }

        let chunkIdx = 0;
        try {
          for (let offset = 0; offset < totalBytes; offset += allocBytes) {
            const sliceBuf = await file.slice(offset, Math.min(totalBytes, offset + allocBytes)).arrayBuffer();
            const chunkU8 = new Uint8Array(sliceBuf);
            mod.HEAPU8.set(chunkU8, scratchPtr + 24);
            const pushReqId = nextInternal31BitId();
            const rLen =
              mod._tc_stl_stream_push(inst, streamId, pushReqId, chunkIdx, scratchPtr, chunkU8.byteLength) >>> 0;
            const jPtr = mod._tc_last_json_ptr(inst) >>> 0;
            const ack = JSON.parse(utf8Decoder.decode(mod.HEAPU8.subarray(jPtr, jPtr + rLen))) as {
              result?: { bytesIngested: number; parsedTriangles: number };
              error?: KernelRpcError;
            };
            if (ack.error) {
              self.postMessage({ type: 'rpc_result', id: msg.id, error: ack.error });
              return;
            }
            self.postMessage({
              type: 'stl_progress',
              id: msg.id,
              loadedBytes: ack.result?.bytesIngested ?? offset + chunkU8.byteLength,
              totalBytes,
              parsedTriangles: ack.result?.parsedTriangles ?? 0,
            });
            chunkIdx++;
          }
        } finally {
          mod._tc_free(scratchPtr);
        }

        const fin = invokeJsonRpcInternal(mod, inst, msg.id, 'scan.stream_finish', {
          streamId,
          buildBvh: true,
          returnStlLodTcms: true,
        });
        const transferList: Transferable[] = fin.binary ? [fin.binary.buffer] : [];
        self.postMessage(
          {
            type: 'rpc_result',
            id: msg.id,
            result: fin.parsed.result,
            error: fin.parsed.error,
            binaryAttachment: fin.binary,
            wasmHeapBytes: mod.HEAPU8.byteLength >>> 0,
          },
          { transfer: transferList }
        );
      }
    } catch (err) {
      const reqId = 'id' in msg ? msg.id : 0;
      self.postMessage({
        type: 'rpc_result',
        id: reqId,
        error: { code: -32603, message: err instanceof Error ? err.message : String(err) },
      });
    }
  });
};
