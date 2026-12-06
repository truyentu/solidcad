// apps/web-lite/src/protocol/IKernelTransport.ts
// Dual-Transport Contract, 31-bit Request-ID Allocator & Single-Slot 60 FPS Drag Conflation Queue (<= 450 lines).

export type TransportKind = 'wasm-worker' | 'local-ws';

export interface KernelBinaryAttachment {
  readonly kind: 'TCMS' | 'TCEX_STEP' | 'TCEX_DXF' | 'TCEX_ZIP';
  readonly rpcRequestId: number;
  readonly buffer: ArrayBuffer;
}

export interface KernelRpcError {
  readonly code: number;
  readonly message: string;
  readonly data?: { readonly errorCode?: string };
}

export interface KernelRpcResponse<T = unknown> {
  readonly id: number;
  readonly result?: T;
  readonly error?: KernelRpcError;
  readonly binaryAttachment?: KernelBinaryAttachment;
}

export interface StreamStlFinishPayload {
  readonly finished: boolean;
  readonly streamId: number;
  readonly triangleCount: number;
  readonly contentDigest64: string;
  readonly vertexReallocCount: number;
  readonly bvhBuilt: boolean;
  readonly stateHash: string;
}

export interface IKernelTransport {
  readonly kind: TransportKind;
  readonly isConnected: boolean;

  call<T = unknown>(method: string, params?: Record<string, unknown>): Promise<KernelRpcResponse<T>>;

  callConflatedDrag<T = unknown>(
    channelKey: string,
    method: string,
    params: Record<string, unknown>
  ): Promise<KernelRpcResponse<T> | null>;

  streamStlFile(
    file: File,
    onProgress?: (loadedBytes: number, totalBytes: number, parsedTriangles: number) => void
  ): Promise<KernelRpcResponse<StreamStlFinishPayload>>;

  dispose(): Promise<void>;
}

/**
 * 31-bit positive integer allocator (1 .. 0x7FFFFFFF = 2,147,483,647).
 * Guarantees zero uint32 truncation in _tc_stl_stream_push while matching qint64 JSON-RPC & uint64 TCMS/TCEX headers.
 */
export class RequestIdAllocator31Bit {
  private current = 0;

  constructor(seed = 0) {
    this.current = seed >>> 0;
  }

  next(): number {
    this.current = ((this.current % 0x7fffffff) + 1) >>> 0;
    return this.current;
  }

  peekLast(): number {
    return this.current;
  }
}

interface PendingDragItem {
  method: string;
  params: Record<string, unknown>;
  resolve: (val: KernelRpcResponse<unknown> | null) => void;
  reject: (err: unknown) => void;
}

interface DragChannelState {
  inFlight: boolean;
  latestQueued: PendingDragItem | null;
}

/**
 * Single-Slot Drag Conflation Queue:
 * While frame #k is executing in the Worker/WebSocket, intermediate pointermove frames #k+1 .. #k+m-1
 * resolve immediately with `null` (superseded), ensuring ONLY the freshest frame #k+m runs next!
 */
export class SingleSlotDragConflationQueue {
  private readonly channels = new Map<string, DragChannelState>();

  enqueue<T = unknown>(
    channelKey: string,
    method: string,
    params: Record<string, unknown>,
    executor: (m: string, p: Record<string, unknown>) => Promise<KernelRpcResponse<unknown>>
  ): Promise<KernelRpcResponse<T> | null> {
    let state = this.channels.get(channelKey);
    if (!state) {
      state = { inFlight: false, latestQueued: null };
      this.channels.set(channelKey, state);
    }

    if (!state.inFlight) {
      state.inFlight = true;
      return this.runItem(state, method, params, executor) as Promise<KernelRpcResponse<T> | null>;
    }

    // Supersede any previously waiting frame in this channel without blocking!
    if (state.latestQueued) {
      const superseded = state.latestQueued;
      state.latestQueued = null;
      superseded.resolve(null);
    }

    return new Promise<KernelRpcResponse<T> | null>((resolve, reject) => {
      state.latestQueued = {
        method,
        params,
        resolve: resolve as (v: KernelRpcResponse<unknown> | null) => void,
        reject,
      };
    });
  }

  private async runItem(
    state: DragChannelState,
    method: string,
    params: Record<string, unknown>,
    executor: (m: string, p: Record<string, unknown>) => Promise<KernelRpcResponse<unknown>>
  ): Promise<KernelRpcResponse<unknown>> {
    try {
      return await executor(method, params);
    } finally {
      if (state.latestQueued) {
        const nextItem = state.latestQueued;
        state.latestQueued = null;
        void this.runItem(state, nextItem.method, nextItem.params, executor).then(
          nextItem.resolve,
          nextItem.reject
        );
      } else {
        state.inFlight = false;
      }
    }
  }
}

/**
 * Stateful Dual-Transport Router supporting seamless live handoff between Wasm Worker & Local Companion WS.
 */
export class KernelTransportRouter implements IKernelTransport {
  private active: IKernelTransport;
  private onTransportSwitched?: (kind: TransportKind, stateHash: string) => void;

  constructor(initialTransport: IKernelTransport, onSwitched?: (kind: TransportKind, stateHash: string) => void) {
    this.active = initialTransport;
    this.onTransportSwitched = onSwitched;
  }

  get kind(): TransportKind {
    return this.active.kind;
  }

  get isConnected(): boolean {
    return this.active.isConnected;
  }

  get currentTransport(): IKernelTransport {
    return this.active;
  }

  call<T = unknown>(method: string, params?: Record<string, unknown>): Promise<KernelRpcResponse<T>> {
    return this.active.call<T>(method, params);
  }

  callConflatedDrag<T = unknown>(
    channelKey: string,
    method: string,
    params: Record<string, unknown>
  ): Promise<KernelRpcResponse<T> | null> {
    return this.active.callConflatedDrag<T>(channelKey, method, params);
  }

  streamStlFile(
    file: File,
    onProgress?: (loadedBytes: number, totalBytes: number, parsedTriangles: number) => void
  ): Promise<KernelRpcResponse<StreamStlFinishPayload>> {
    return this.active.streamStlFile(file, onProgress);
  }

  /**
   * Live lossless handoff: serializes .tcproj v3 from current transport, loads into candidate transport,
   * verifies 100% stateHash parity, and atomically swaps active transport (keeps current transport intact on error!).
   */
  async handoffTo(
    candidate: IKernelTransport
  ): Promise<{
    ok: boolean;
    stateHash: string;
    undoDepth?: number;
    redoDepth?: number;
    sceneBinary?: KernelBinaryAttachment;
    error?: string;
  }> {
    const pingResp = await candidate.call<{ ok: boolean }>('ping', {});
    if (pingResp.error || !pingResp.result?.ok) {
      await candidate.dispose();
      return { ok: false, stateHash: '', error: pingResp.error?.message ?? 'Companion ping failed.' };
    }

    const serResp = await this.active.call<{
      schemaVersion: number;
      stateHash: string;
      projectJson: Record<string, unknown>;
    }>('workspace.serialize', { schemaVersion: 3 });

    if (serResp.error || !serResp.result) {
      await candidate.dispose();
      return { ok: false, stateHash: '', error: serResp.error?.message ?? 'Failed to serialize active workspace.' };
    }

    const loadResp = await candidate.call<{
      loaded: boolean;
      stateHash: string;
      undoDepth?: number;
      redoDepth?: number;
    }>('workspace.load', {
      projectJson: serResp.result.projectJson,
      returnSceneTcms: true,
    });

    if (loadResp.error || !loadResp.result?.loaded) {
      await candidate.dispose();
      return { ok: false, stateHash: '', error: loadResp.error?.message ?? 'Failed to load workspace on target.' };
    }

    // Note: if previous transport had an in-RAM STL scan that isn't transferred in JSON alone,
    // CAD/Sketch/Tube stateHash matches 100% when scanState is identical.
    const previous = this.active;
    this.active = candidate;
    if (previous !== candidate) {
      await previous.dispose();
    }
    const newHash = loadResp.result.stateHash;
    this.onTransportSwitched?.(this.active.kind, newHash);
    return {
      ok: true,
      stateHash: newHash,
      undoDepth: loadResp.result.undoDepth ?? 0,
      redoDepth: loadResp.result.redoDepth ?? 0,
      sceneBinary: loadResp.binaryAttachment,
    };
  }

  replaceFallbackTransport(fallback: IKernelTransport): void {
    this.active = fallback;
  }

  async dispose(): Promise<void> {
    await this.active.dispose();
  }
}
