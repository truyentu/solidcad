// apps/web-lite/src/protocol/LocalWorkerWsTransport.ts
// WebSocket IKernelTransport client for `tubecad_worker.exe --mode=web-ws` with Binary-Before-Text pairing (<= 450 lines).

import {
  RequestIdAllocator31Bit,
  SingleSlotDragConflationQueue,
  type IKernelTransport,
  type KernelBinaryAttachment,
  type KernelRpcError,
  type KernelRpcResponse,
  type StreamStlFinishPayload,
} from './IKernelTransport';

const CHUNK_16_MIB = 16 * 1024 * 1024;

interface WsPendingCall {
  resolve: (resp: KernelRpcResponse<unknown>) => void;
  reject: (err: unknown) => void;
}

export class LocalWorkerWsTransport implements IKernelTransport {
  readonly kind = 'local-ws' as const;
  private ws: WebSocket | null = null;
  private connected = false;
  private readonly idAlloc = new RequestIdAllocator31Bit();
  private readonly dragQueue = new SingleSlotDragConflationQueue();
  private readonly pendingCalls = new Map<number, WsPendingCall>();
  private readonly pendingBinaryByReqId = new Map<number, KernelBinaryAttachment>();
  private onUnexpectedDisconnect?: (reason: string) => void;
  private intentionalClose = false;

  private constructor(
    public readonly endpointUrl: string,
    onUnexpectedDisconnect?: (reason: string) => void
  ) {
    this.onUnexpectedDisconnect = onUnexpectedDisconnect;
  }

  static async connect(
    wsUrl: string,
    onUnexpectedDisconnect?: (reason: string) => void,
    timeoutMs = 6000
  ): Promise<LocalWorkerWsTransport> {
    const trimmed = wsUrl.trim();
    if (!/^wss?:\/\/(127\.0\.0\.1|localhost|\[::1\]):\d+/i.test(trimmed)) {
      throw new Error('Local Companion URL must target ws://127.0.0.1:<port>/?token=...');
    }

    const inst = new LocalWorkerWsTransport(trimmed, onUnexpectedDisconnect);
    await new Promise<void>((resolve, reject) => {
      const sock = new WebSocket(trimmed);
      sock.binaryType = 'arraybuffer';
      let settled = false;

      const timer = globalThis.setTimeout(() => {
        if (!settled) {
          settled = true;
          try {
            sock.close();
          } catch {
            // ignore
          }
          reject(new Error('Timed out connecting to Local Companion WebSocket.'));
        }
      }, timeoutMs);

      sock.onopen = () => {
        if (settled) return;
        settled = true;
        globalThis.clearTimeout(timer);
        inst.ws = sock;
        inst.connected = true;
        inst.attachHandlers(sock);
        resolve();
      };

      sock.onerror = () => {
        if (settled) return;
        settled = true;
        globalThis.clearTimeout(timer);
        reject(new Error('WebSocket handshake rejected (HTTP 401/403 token or origin check failed).'));
      };

      sock.onclose = (ev) => {
        if (settled) return;
        settled = true;
        globalThis.clearTimeout(timer);
        reject(new Error(`Local Companion connection closed (${ev.code}: ${ev.reason || 'Unauthorized/Refused'}).`));
      };
    });

    return inst;
  }

  get isConnected(): boolean {
    return this.connected && this.ws !== null && this.ws.readyState === WebSocket.OPEN;
  }

  private attachHandlers(sock: WebSocket): void {
    sock.onmessage = (ev: MessageEvent) => {
      if (ev.data instanceof ArrayBuffer) {
        const ab = ev.data;
        if (ab.byteLength < 16) return;
        const dv = new DataView(ab);
        const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
        if (magic === 'TCMS' && ab.byteLength >= 64) {
          const reqId = Number(dv.getBigUint64(24, true));
          this.pendingBinaryByReqId.set(reqId, { kind: 'TCMS', rpcRequestId: reqId, buffer: ab });
        } else if (magic === 'TCEX') {
          const fmt = dv.getUint16(6, true);
          const reqId = Number(dv.getBigUint64(8, true));
          this.pendingBinaryByReqId.set(reqId, {
            kind: fmt === 3 ? 'TCEX_ZIP' : fmt === 2 ? 'TCEX_DXF' : 'TCEX_STEP',
            rpcRequestId: reqId,
            buffer: ab,
          });
        }
        return;
      }

      if (typeof ev.data === 'string') {
        let parsed: { id?: number; result?: unknown; error?: KernelRpcError };
        try {
          parsed = JSON.parse(ev.data) as { id?: number; result?: unknown; error?: KernelRpcError };
        } catch {
          return;
        }
        const id = parsed.id;
        if (typeof id !== 'number') return;
        const bin = this.pendingBinaryByReqId.get(id);
        if (bin) this.pendingBinaryByReqId.delete(id);

        const waiter = this.pendingCalls.get(id);
        if (!waiter) return;
        this.pendingCalls.delete(id);
        waiter.resolve({
          id,
          result: parsed.result,
          error: parsed.error,
          binaryAttachment: bin,
        });
      }
    };

    sock.onclose = (ev) => {
      const wasOpen = this.connected;
      this.connected = false;
      this.ws = null;
      for (const [, waiter] of this.pendingCalls) {
        waiter.resolve({
          id: 0,
          error: { code: -32000, message: `Local Companion socket closed (${ev.code}).` },
        });
      }
      this.pendingCalls.clear();
      this.pendingBinaryByReqId.clear();
      if (wasOpen && !this.intentionalClose) {
        this.onUnexpectedDisconnect?.(ev.reason || `Code ${ev.code}`);
      }
    };
  }

  async call<T = unknown>(method: string, params: Record<string, unknown> = {}): Promise<KernelRpcResponse<T>> {
    if (!this.isConnected || !this.ws) {
      return { id: 0, error: { code: -32000, message: 'Local Companion WebSocket is not connected.' } };
    }
    const id = this.idAlloc.next();
    return new Promise<KernelRpcResponse<T>>((resolve, reject) => {
      this.pendingCalls.set(id, {
        resolve: resolve as (r: KernelRpcResponse<unknown>) => void,
        reject,
      });
      this.ws!.send(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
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
    const begin = await this.call<{ streamId: number }>('scan.stream_begin', {
      totalFileBytes: file.size,
      fileName: file.name || 'scan.stl',
    });
    if (begin.error || !begin.result) {
      return { id: begin.id, error: begin.error ?? { code: -32000, message: 'scan.stream_begin failed.' } };
    }
    const streamId = begin.result.streamId >>> 0;

    let chunkIndex = 0;
    for (let off = 0; off < file.size; off += CHUNK_16_MIB) {
      if (!this.isConnected || !this.ws) {
        return { id: 0, error: { code: -32000, message: 'Socket disconnected during STL stream.' } };
      }
      const chunkAb = await file.slice(off, Math.min(file.size, off + CHUNK_16_MIB)).arrayBuffer();
      const chunkU8 = new Uint8Array(chunkAb);
      const reqId = this.idAlloc.next();

      // Build 24-byte TCSB v1 binary frame: "TCSB" + uint32 streamId + uint64 rpcRequestId + uint64 chunkIndex
      const frame = new ArrayBuffer(24 + chunkU8.byteLength);
      const dv = new DataView(frame);
      dv.setUint8(0, 0x54); // 'T'
      dv.setUint8(1, 0x43); // 'C'
      dv.setUint8(2, 0x53); // 'S'
      dv.setUint8(3, 0x42); // 'B'
      dv.setUint32(4, streamId, true);
      dv.setBigUint64(8, BigInt(reqId), true);
      dv.setBigUint64(16, BigInt(chunkIndex), true);
      new Uint8Array(frame, 24).set(chunkU8);

      const ack = await new Promise<KernelRpcResponse<{ bytesIngested: number; parsedTriangles: number }>>(
        (resolve, reject) => {
          this.pendingCalls.set(reqId, {
            resolve: resolve as (r: KernelRpcResponse<unknown>) => void,
            reject,
          });
          this.ws!.send(frame);
        }
      );
      if (ack.error) {
        return { id: reqId, error: ack.error };
      }
      onProgress?.(ack.result?.bytesIngested ?? off + chunkU8.byteLength, file.size, ack.result?.parsedTriangles ?? 0);
      chunkIndex++;
    }

    return this.call<StreamStlFinishPayload>('scan.stream_finish', {
      streamId,
      buildBvh: true,
      returnStlLodTcms: true,
    });
  }

  async dispose(): Promise<void> {
    this.intentionalClose = true;
    this.connected = false;
    if (this.ws) {
      try {
        this.ws.close(1000, 'Client dispose');
      } catch {
        // ignore
      }
      this.ws = null;
    }
    this.pendingCalls.clear();
    this.pendingBinaryByReqId.clear();
  }
}
