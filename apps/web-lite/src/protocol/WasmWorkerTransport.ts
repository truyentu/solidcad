// apps/web-lite/src/protocol/WasmWorkerTransport.ts
// Main-thread IKernelTransport client talking to WasmKernelWorker via Transferable ArrayBuffers (<= 450 lines).

import {
  RequestIdAllocator31Bit,
  SingleSlotDragConflationQueue,
  type IKernelTransport,
  type KernelBinaryAttachment,
  type KernelRpcError,
  type KernelRpcResponse,
  type StreamStlFinishPayload,
} from './IKernelTransport';

interface PendingCall {
  resolve: (resp: KernelRpcResponse<unknown>) => void;
  reject: (err: unknown) => void;
  onProgress?: (loadedBytes: number, totalBytes: number, parsedTriangles: number) => void;
}

export const WASM_HEAP_RECYCLE_THRESHOLD_BYTES = 256 * 1024 * 1024; // 256 MiB monotonic Wasm heap recycle cap

export class WasmWorkerTransport implements IKernelTransport {
  readonly kind = 'wasm-worker' as const;
  private worker: Worker | null = null;
  private connected = false;
  private initTimeMs = 0;
  private heapBytes = 0;
  private readonly idAlloc = new RequestIdAllocator31Bit();
  private readonly dragQueue = new SingleSlotDragConflationQueue();
  private readonly pending = new Map<number, PendingCall>();
  private readyResolve?: () => void;
  private readyReject?: (err: unknown) => void;
  private readonly readyPromise: Promise<void>;

  constructor() {
    this.readyPromise = new Promise<void>((resolve, reject) => {
      this.readyResolve = resolve;
      this.readyReject = reject;
    });

    this.worker = new Worker(new URL('./WasmKernelWorker.ts', import.meta.url), {
      type: 'module',
      name: 'tubecad-wasm-kernel',
    });

    this.worker.onmessage = (ev: MessageEvent) => {
      const data = ev.data as
        | { type: 'worker_ready'; abiVersion: number; initTimeMs: number; wasmHeapBytes?: number }
        | {
            type: 'rpc_result';
            id: number;
            result?: unknown;
            error?: KernelRpcError;
            binaryAttachment?: KernelBinaryAttachment;
            wasmHeapBytes?: number;
          }
        | {
            type: 'stl_progress';
            id: number;
            loadedBytes: number;
            totalBytes: number;
            parsedTriangles: number;
          };

      if (data.type === 'worker_ready') {
        this.connected = true;
        this.initTimeMs = data.initTimeMs;
        if (typeof data.wasmHeapBytes === 'number') this.heapBytes = data.wasmHeapBytes >>> 0;
        this.readyResolve?.();
        return;
      }

      if (data.type === 'stl_progress') {
        const entry = this.pending.get(data.id);
        entry?.onProgress?.(data.loadedBytes, data.totalBytes, data.parsedTriangles);
        return;
      }

      if (data.type === 'rpc_result') {
        if (typeof data.wasmHeapBytes === 'number') this.heapBytes = data.wasmHeapBytes >>> 0;
        const entry = this.pending.get(data.id);
        if (!entry) return;
        this.pending.delete(data.id);
        entry.resolve({
          id: data.id,
          result: data.result,
          error: data.error,
          binaryAttachment: data.binaryAttachment,
        });
      }
    };

    this.worker.onerror = (err) => {
      this.connected = false;
      this.readyReject?.(err);
      for (const [, p] of this.pending) {
        p.reject(new Error(err.message || 'WasmKernelWorker crashed.'));
      }
      this.pending.clear();
    };

    this.worker.postMessage({ type: 'init' });
  }

  static async create(): Promise<WasmWorkerTransport> {
    const inst = new WasmWorkerTransport();
    await inst.waitUntilReady();
    return inst;
  }

  get isConnected(): boolean {
    return this.connected;
  }

  get kernelInitTimeMs(): number {
    return this.initTimeMs;
  }

  get wasmHeapBytes(): number {
    return this.heapBytes;
  }

  async waitUntilReady(): Promise<void> {
    await this.readyPromise;
  }

  async preallocateHeapBytes(minBytes: number): Promise<number> {
    await this.readyPromise;
    if (!this.worker) return 0;
    const id = this.idAlloc.next();
    const resp = await new Promise<KernelRpcResponse<{ wasmHeapBytes: number }>>((resolve, reject) => {
      this.pending.set(id, {
        resolve: resolve as (r: KernelRpcResponse<unknown>) => void,
        reject,
      });
      this.worker!.postMessage({ type: 'preallocate_heap', id, minBytes });
    });
    return resp.result?.wasmHeapBytes ?? this.heapBytes;
  }

  async call<T = unknown>(method: string, params: Record<string, unknown> = {}): Promise<KernelRpcResponse<T>> {
    await this.readyPromise;
    if (!this.worker) {
      return { id: 0, error: { code: -32000, message: 'WasmKernelWorker is disposed.' } };
    }
    const id = this.idAlloc.next();
    return new Promise<KernelRpcResponse<T>>((resolve, reject) => {
      this.pending.set(id, {
        resolve: resolve as (r: KernelRpcResponse<unknown>) => void,
        reject,
      });
      this.worker!.postMessage({ type: 'rpc_call', id, method, params });
    });
  }

  callConflatedDrag<T = unknown>(
    channelKey: string,
    method: string,
    params: Record<string, unknown>
  ): Promise<KernelRpcResponse<T> | null> {
    return this.dragQueue.enqueue<T>(channelKey, method, params, (m, p) => this.call(m, p));
  }

  async streamStlFile(
    file: File,
    onProgress?: (loadedBytes: number, totalBytes: number, parsedTriangles: number) => void
  ): Promise<KernelRpcResponse<StreamStlFinishPayload>> {
    await this.readyPromise;
    if (!this.worker) {
      return { id: 0, error: { code: -32000, message: 'WasmKernelWorker is disposed.' } };
    }
    const id = this.idAlloc.next();
    return new Promise<KernelRpcResponse<StreamStlFinishPayload>>((resolve, reject) => {
      this.pending.set(id, {
        resolve: resolve as (r: KernelRpcResponse<unknown>) => void,
        reject,
        onProgress,
      });
      this.worker!.postMessage({ type: 'stream_stl', id, file });
    });
  }

  async dispose(): Promise<void> {
    this.connected = false;
    if (this.worker) {
      this.worker.postMessage({ type: 'dispose' });
      this.worker.terminate();
      this.worker = null;
    }
    this.pending.clear();
  }
}
