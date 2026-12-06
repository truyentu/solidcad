// tests/Wasm/wasm_and_ws_clients.mjs
// Dual-Channel Symmetry Harness Clients (Channel A: tubecad_kernel.wasm C ABI | Channel B: tubecad_worker.exe --mode=web-ws)
// and Zero-Copy TCMS v1 / TCEX v1 Binary Packet Decoder.

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import net from 'node:net';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { pathToFileURL } from 'node:url';

export class WasmKernelClient {
  constructor(mod, instancePtr) {
    this.mod = mod;
    this.inst = instancePtr;
    this.nextId = 1;
  }

  static async create(mjsPath) {
    const modFactory = (await import(pathToFileURL(path.resolve(mjsPath)).href)).default;
    const mod = await modFactory();
    assert.equal(mod._tc_abi_version() >>> 0, 0x00010000, 'Expected tc_abi_version() === 0x00010000');
    const inst = mod._tc_kernel_create() >>> 0;
    assert.ok(inst !== 0, 'tc_kernel_create() returned nullptr');
    return new WasmKernelClient(mod, inst);
  }

  get heapByteLength() {
    return this.mod.HEAPU8.byteLength;
  }

  invokeRawBytes(utf8Buf) {
    const ptr = utf8Buf.byteLength > 0 ? this.mod._tc_alloc(utf8Buf.byteLength) >>> 0 : 0;
    if (utf8Buf.byteLength > 0) {
      assert.ok(ptr !== 0, `tc_alloc(${utf8Buf.byteLength}) returned 0`);
      assert.equal(ptr & 15, 0, 'tc_alloc pointer must be 16-byte aligned');
      this.mod.HEAPU8.set(utf8Buf, ptr);
    }
    let respLen = 0;
    try {
      respLen = this.mod._tc_rpc_invoke(this.inst, ptr, utf8Buf.byteLength) >>> 0;
    } finally {
      if (ptr !== 0) {
        this.mod._tc_free(ptr);
      }
    }
    const jsonText =
      respLen > 0
        ? Buffer.from(this.mod.HEAPU8.buffer, this.mod._tc_last_json_ptr(this.inst) >>> 0, respLen).toString('utf8')
        : '';
    let binaryBuffer = null;
    const binLen = this.mod._tc_take_binary_frame_len(this.inst) >>> 0;
    if (binLen > 0) {
      const binPtr = this.mod._tc_take_binary_frame_ptr(this.inst) >>> 0;
      assert.ok(binPtr !== 0, 'Non-zero binary length with null pointer');
      assert.equal(binPtr & 7, 0, `TCMS/TCEX pointer ${binPtr} must be 8-byte aligned`);
      binaryBuffer = this.mod.HEAPU8.slice(binPtr, binPtr + binLen).buffer;
      this.mod._tc_clear_binary_frame(this.inst);
      assert.equal(this.mod._tc_take_binary_frame_len(this.inst) >>> 0, 0);
      assert.equal(this.mod._tc_take_binary_frame_ptr(this.inst) >>> 0, 0);
    }
    return { respLen, jsonText, json: jsonText ? JSON.parse(jsonText) : null, binaryBuffer };
  }

  async call(method, params = {}, explicitId = undefined) {
    const id = explicitId !== undefined ? explicitId : this.nextId++;
    const payload = JSON.stringify({ jsonrpc: '2.0', id, method, params });
    const out = this.invokeRawBytes(Buffer.from(payload, 'utf8'));
    assert.ok(out.json, `Expected JSON response for method ${method}`);
    return { id, json: out.json, binaryBuffer: out.binaryBuffer };
  }

  pushRawBinaryFrame(frameBytes) {
    const ptr = frameBytes.byteLength > 0 ? this.mod._tc_alloc(frameBytes.byteLength) >>> 0 : 0;
    if (frameBytes.byteLength > 0) {
      assert.ok(ptr !== 0, 'tc_alloc failed for raw binary frame');
      this.mod.HEAPU8.set(frameBytes, ptr);
    }
    let respLen = 0;
    try {
      respLen = this.mod._tc_rpc_push_binary(this.inst, ptr, frameBytes.byteLength) >>> 0;
    } finally {
      if (ptr !== 0) this.mod._tc_free(ptr);
    }
    const jsonText =
      respLen > 0
        ? Buffer.from(this.mod.HEAPU8.buffer, this.mod._tc_last_json_ptr(this.inst) >>> 0, respLen).toString('utf8')
        : '';
    return { respLen, json: jsonText ? JSON.parse(jsonText) : null };
  }

  async streamStlBuffer(stlBytes, fileName = 'mem_scan.stl', chunkSize = 16 * 1024 * 1024, finishParams = {}) {
    const beginOut = await this.call('scan.stream_begin', {
      totalFileBytes: stlBytes.byteLength,
      fileName,
    });
    assert.ok(!beginOut.json.error, `scan.stream_begin failed: ${JSON.stringify(beginOut.json.error)}`);
    const streamId = beginOut.json.result.streamId >>> 0;

    const allocChunk = Math.min(chunkSize, Math.max(1, stlBytes.byteLength));
    const scratchPtr = this.mod._tc_alloc(24 + allocChunk) >>> 0;
    assert.ok(scratchPtr !== 0 && (scratchPtr & 15) === 0);

    let chunkIndex = 0;
    try {
      for (let off = 0; off < stlBytes.byteLength; off += allocChunk) {
        const slice = stlBytes.subarray(off, Math.min(stlBytes.byteLength, off + allocChunk));
        this.mod.HEAPU8.set(slice, scratchPtr + 24);
        const reqId = this.nextId++;
        const rLen = this.mod._tc_stl_stream_push(
          this.inst,
          streamId,
          reqId,
          chunkIndex,
          scratchPtr,
          slice.byteLength
        ) >>> 0;
        const ack = JSON.parse(
          Buffer.from(this.mod.HEAPU8.buffer, this.mod._tc_last_json_ptr(this.inst) >>> 0, rLen).toString('utf8')
        );
        if (ack.error) {
          return { beginOut, ackError: ack.error, chunkCount: chunkIndex + 1 };
        }
        chunkIndex++;
      }
    } finally {
      this.mod._tc_free(scratchPtr);
    }

    const finishOut = await this.call('scan.stream_finish', {
      streamId,
      buildBvh: true,
      returnStlLodTcms: true,
      ...finishParams,
    });
    return { beginOut, chunkCount: chunkIndex, finishOut };
  }

  async streamStlFile(filePath, chunkSize = 16 * 1024 * 1024, finishParams = {}) {
    const stat = fs.statSync(filePath);
    const totalBytes = stat.size;
    let peakHeapBytes = this.heapByteLength;

    const beginOut = await this.call('scan.stream_begin', {
      totalFileBytes: totalBytes,
      fileName: path.basename(filePath),
    });
    assert.ok(!beginOut.json.error, `scan.stream_begin failed: ${JSON.stringify(beginOut.json.error)}`);
    const streamId = beginOut.json.result.streamId >>> 0;

    const scratchPtr = this.mod._tc_alloc(24 + chunkSize) >>> 0;
    assert.ok(scratchPtr !== 0 && (scratchPtr & 15) === 0, 'Failed to allocate reusable 16 MiB scratch buffer');
    peakHeapBytes = Math.max(peakHeapBytes, this.heapByteLength);

    const fd = fs.openSync(filePath, 'r');
    let chunkIndex = 0;
    try {
      let offset = 0;
      while (offset < totalBytes) {
        const want = Math.min(chunkSize, totalBytes - offset);
        // Read directly from OS file descriptor into Wasm linear memory at scratchPtr + 24 (0 JS copy!)
        const bytesRead = fs.readSync(fd, this.mod.HEAPU8, scratchPtr + 24, want, offset);
        assert.ok(bytesRead > 0, `Unexpected EOF reading ${filePath} at ${offset}`);
        const reqId = this.nextId++;
        const rLen = this.mod._tc_stl_stream_push(
          this.inst,
          streamId,
          reqId,
          chunkIndex,
          scratchPtr,
          bytesRead
        ) >>> 0;
        peakHeapBytes = Math.max(peakHeapBytes, this.heapByteLength);
        const ack = JSON.parse(
          Buffer.from(this.mod.HEAPU8.buffer, this.mod._tc_last_json_ptr(this.inst) >>> 0, rLen).toString('utf8')
        );
        assert.ok(!ack.error, `tc_stl_stream_push chunk ${chunkIndex} failed: ${JSON.stringify(ack.error)}`);
        offset += bytesRead;
        chunkIndex++;
      }
    } finally {
      fs.closeSync(fd);
      this.mod._tc_free(scratchPtr);
    }

    const finishOut = await this.call('scan.stream_finish', {
      streamId,
      buildBvh: true,
      returnStlLodTcms: true,
      ...finishParams,
    });
    peakHeapBytes = Math.max(peakHeapBytes, this.heapByteLength);
    return { beginOut, chunkCount: chunkIndex, finishOut, peakHeapBytes };
  }

  dispose() {
    if (this.inst !== 0) {
      this.mod._tc_kernel_destroy(this.inst);
      this.inst = 0;
    }
  }
}

function encodeMaskedWsFrame(opcode, payloadBuf) {
  const len = payloadBuf.byteLength;
  let hdrLen = 2;
  if (len > 65535) hdrLen = 10;
  else if (len >= 126) hdrLen = 4;

  const out = Buffer.allocUnsafe(hdrLen + 4 + len);
  out[0] = 0x80 | (opcode & 0x0f);
  if (len < 126) {
    out[1] = 0x80 | len;
  } else if (len <= 65535) {
    out[1] = 0x80 | 126;
    out.writeUInt16BE(len, 2);
  } else {
    out[1] = 0x80 | 127;
    out.writeBigUInt64BE(BigInt(len), 2);
  }
  const mask = crypto.randomBytes(4);
  mask.copy(out, hdrLen);
  const dstOff = hdrLen + 4;
  for (let i = 0; i < len; i++) {
    out[dstOff + i] = payloadBuf[i] ^ mask[i & 3];
  }
  return out;
}

export class WsReferenceWorkerClient {
  constructor(proc, socket, initialLeftover) {
    this.proc = proc;
    this.socket = socket;
    this.recvBuf = initialLeftover || Buffer.alloc(0);
    this.nextId = 1;
    this.pendingBinByReqId = new Map();
    this.waiters = new Map();
    this.closed = false;

    this.socket.on('data', (chunk) => {
      this.recvBuf = this.recvBuf.byteLength === 0 ? chunk : Buffer.concat([this.recvBuf, chunk]);
      this._drainFrames();
    });
  }

  static async spawnAndConnect(workerExePath) {
    const proc = spawn(
      workerExePath,
      ['--mode=web-ws', '--port=0', `--parent-pid=${process.pid}`],
      { stdio: ['ignore', 'pipe', 'pipe'] }
    );

    const listenInfo = await new Promise((resolve, reject) => {
      let stdoutAcc = '';
      let stderrAcc = '';
      const timer = setTimeout(() => reject(new Error(`Timeout waiting for tubecad_worker listen: ${stderrAcc}`)), 10000);
      proc.stderr.on('data', (d) => {
        stderrAcc += d.toString('utf8');
      });
      proc.stdout.on('data', (d) => {
        stdoutAcc += d.toString('utf8');
        const nl = stdoutAcc.indexOf('\n');
        if (nl >= 0) {
          clearTimeout(timer);
          resolve(JSON.parse(stdoutAcc.slice(0, nl).trim()));
        }
      });
      proc.once('exit', (code) => {
        clearTimeout(timer);
        reject(new Error(`tubecad_worker exited prematurely with code ${code}: ${stderrAcc}`));
      });
    });

    const socket = net.createConnection({ host: listenInfo.host, port: listenInfo.port });
    try {
      await new Promise((resolve, reject) => {
        socket.once('connect', resolve);
        socket.once('error', reject);
      });

      const secKey = crypto.randomBytes(16).toString('base64');
      const req =
        `GET /?token=${listenInfo.token} HTTP/1.1\r\n` +
        `Host: ${listenInfo.host}:${listenInfo.port}\r\n` +
        `Upgrade: websocket\r\n` +
        `Connection: Upgrade\r\n` +
        `Origin: http://localhost:5173\r\n` +
        `Sec-WebSocket-Key: ${secKey}\r\n` +
        `Sec-WebSocket-Version: 13\r\n\r\n`;
      socket.write(req);

      const leftover = await new Promise((resolve, reject) => {
        let hdrBuf = Buffer.alloc(0);
        const onData = (chunk) => {
          hdrBuf = Buffer.concat([hdrBuf, chunk]);
          const sep = hdrBuf.indexOf('\r\n\r\n');
          if (sep >= 0) {
            socket.off('data', onData);
            const headStr = hdrBuf.subarray(0, sep + 4).toString('utf8');
            if (!headStr.startsWith('HTTP/1.1 101')) {
              reject(new Error(`WebSocket upgrade rejected: ${headStr}`));
              return;
            }
            resolve(hdrBuf.subarray(sep + 4));
          }
        };
        socket.on('data', onData);
        socket.once('error', reject);
      });

      return new WsReferenceWorkerClient(proc, socket, leftover);
    } catch (err) {
      socket.destroy();
      try {
        proc.kill();
      } catch {}
      throw err;
    }
  }

  _drainFrames() {
    while (this.recvBuf.byteLength >= 2) {
      const b0 = this.recvBuf[0];
      const b1 = this.recvBuf[1];
      const opcode = b0 & 0x0f;
      assert.equal(b1 & 0x80, 0, 'Server WebSocket frame must not be masked');
      let len = b1 & 0x7f;
      let hdrLen = 2;
      if (len === 126) {
        if (this.recvBuf.byteLength < 4) return;
        len = this.recvBuf.readUInt16BE(2);
        hdrLen = 4;
      } else if (len === 127) {
        if (this.recvBuf.byteLength < 10) return;
        len = Number(this.recvBuf.readBigUInt64BE(2));
        hdrLen = 10;
      }
      if (this.recvBuf.byteLength < hdrLen + len) return;

      const payload = this.recvBuf.subarray(hdrLen, hdrLen + len);
      this.recvBuf = this.recvBuf.subarray(hdrLen + len);

      if (opcode === 0x2) {
        const magic = payload.subarray(0, 4).toString('ascii');
        let reqId = 0;
        if (magic === 'TCMS') {
          reqId = Number(payload.readBigUInt64LE(24));
        } else if (magic === 'TCEX') {
          reqId = Number(payload.readBigUInt64LE(8));
        }
        const ab = payload.buffer.slice(payload.byteOffset, payload.byteOffset + payload.byteLength);
        this.pendingBinByReqId.set(reqId, ab);
      } else if (opcode === 0x1) {
        const json = JSON.parse(payload.toString('utf8'));
        const id = json.id;
        const bin = this.pendingBinByReqId.get(id) || null;
        if (bin) this.pendingBinByReqId.delete(id);
        const waiter = this.waiters.get(id);
        if (waiter) {
          this.waiters.delete(id);
          waiter.resolve({ id, json, binaryBuffer: bin });
        }
      } else if (opcode === 0x9) {
        this.socket.write(encodeMaskedWsFrame(0x0a, payload));
      }
    }
  }

  call(method, params = {}, explicitId = undefined) {
    const id = explicitId !== undefined ? explicitId : this.nextId++;
    const raw = Buffer.from(JSON.stringify({ jsonrpc: '2.0', id, method, params }), 'utf8');
    return new Promise((resolve, reject) => {
      this.waiters.set(id, { resolve, reject });
      this.socket.write(encodeMaskedWsFrame(0x1, raw));
    });
  }

  pushTcsbChunk(streamId, rpcRequestId, chunkIndex, chunkSlice) {
    const frame = Buffer.allocUnsafe(24 + chunkSlice.byteLength);
    frame.write('TCSB', 0, 4, 'ascii');
    frame.writeUInt32LE(streamId >>> 0, 4);
    frame.writeBigUInt64LE(BigInt(rpcRequestId), 8);
    frame.writeBigUInt64LE(BigInt(chunkIndex), 16);
    chunkSlice.copy(frame, 24);
    return new Promise((resolve, reject) => {
      this.waiters.set(rpcRequestId, { resolve, reject });
      this.socket.write(encodeMaskedWsFrame(0x2, frame));
    });
  }

  async streamStlBuffer(stlBytes, fileName = 'mem_scan.stl', chunkSize = 16 * 1024 * 1024, finishParams = {}) {
    const beginOut = await this.call('scan.stream_begin', {
      totalFileBytes: stlBytes.byteLength,
      fileName,
    });
    assert.ok(!beginOut.json.error);
    const streamId = beginOut.json.result.streamId >>> 0;

    let chunkIndex = 0;
    for (let off = 0; off < stlBytes.byteLength; off += chunkSize) {
      const slice = stlBytes.subarray(off, Math.min(stlBytes.byteLength, off + chunkSize));
      const reqId = this.nextId++;
      const ack = await this.pushTcsbChunk(streamId, reqId, chunkIndex, slice);
      if (ack.json.error) {
        return { beginOut, ackError: ack.json.error, chunkCount: chunkIndex + 1 };
      }
      chunkIndex++;
    }

    const finishOut = await this.call('scan.stream_finish', {
      streamId,
      buildBvh: true,
      returnStlLodTcms: true,
      ...finishParams,
    });
    return { beginOut, chunkCount: chunkIndex, finishOut };
  }

  async streamStlFile(filePath, chunkSize = 16 * 1024 * 1024, finishParams = {}) {
    const stat = fs.statSync(filePath);
    const totalBytes = stat.size;
    const beginOut = await this.call('scan.stream_begin', {
      totalFileBytes: totalBytes,
      fileName: path.basename(filePath),
    });
    assert.ok(!beginOut.json.error);
    const streamId = beginOut.json.result.streamId >>> 0;

    const readBuf = Buffer.allocUnsafe(chunkSize);
    const fd = fs.openSync(filePath, 'r');
    let chunkIndex = 0;
    try {
      let offset = 0;
      while (offset < totalBytes) {
        const want = Math.min(chunkSize, totalBytes - offset);
        const bytesRead = fs.readSync(fd, readBuf, 0, want, offset);
        assert.ok(bytesRead > 0);
        const reqId = this.nextId++;
        const ack = await this.pushTcsbChunk(streamId, reqId, chunkIndex, readBuf.subarray(0, bytesRead));
        assert.ok(!ack.json.error, `x64 TCSB chunk ${chunkIndex} failed: ${JSON.stringify(ack.json.error)}`);
        offset += bytesRead;
        chunkIndex++;
      }
    } finally {
      fs.closeSync(fd);
    }

    const finishOut = await this.call('scan.stream_finish', {
      streamId,
      buildBvh: true,
      returnStlLodTcms: true,
      ...finishParams,
    });
    return { beginOut, chunkCount: chunkIndex, finishOut };
  }

  async shutdown() {
    if (this.closed) return;
    this.closed = true;
    const exitPromise = new Promise((resolve) => {
      if (this.proc.exitCode !== null) resolve(this.proc.exitCode);
      else this.proc.once('exit', (code) => resolve(code));
    });
    try {
      await this.call('sandbox.shutdown', {});
    } catch {
      // Socket may close right after shutdown response
    }
    this.socket.destroy();
    const exitCode = await exitPromise;
    assert.equal(exitCode, 0, `Expected tubecad_worker clean exit code 0, got ${exitCode}`);
  }
}

export function decodeTcmsPacket(arrayBuffer) {
  assert.ok(arrayBuffer instanceof ArrayBuffer, 'Expected ArrayBuffer for TCMS packet');
  assert.ok(arrayBuffer.byteLength >= 64, 'TCMS packet smaller than 64-byte header');
  const dv = new DataView(arrayBuffer);
  const u8 = new Uint8Array(arrayBuffer);
  const td = new TextDecoder('utf-8');

  const magic = String.fromCharCode(u8[0], u8[1], u8[2], u8[3]);
  assert.equal(magic, 'TCMS', `Expected TCMS magic, got ${magic}`);
  const versionMajor = dv.getUint16(4, true);
  const versionMinor = dv.getUint16(6, true);
  assert.equal(versionMajor, 1);
  const flags = dv.getUint32(8, true);
  const sectionCount = dv.getUint32(12, true);
  const totalByteLength = Number(dv.getBigUint64(16, true));
  const rpcRequestId = Number(dv.getBigUint64(24, true));
  const workspaceStateHash64 = dv.getBigUint64(32, true);
  assert.equal(totalByteLength, arrayBuffer.byteLength);

  const sections = new Map();
  for (let i = 0; i < sectionCount; i++) {
    const base = 64 + i * 16;
    const fourCC = String.fromCharCode(u8[base], u8[base + 1], u8[base + 2], u8[base + 3]);
    const itemCount = dv.getUint32(base + 4, true);
    const byteOffset = dv.getUint32(base + 8, true);
    const byteLength = dv.getUint32(base + 12, true);
    assert.equal(byteOffset % 8, 0, `Section ${fourCC} byteOffset ${byteOffset} is not 8-byte aligned`);
    assert.ok(byteOffset + byteLength <= arrayBuffer.byteLength, `Section ${fourCC} out of bounds`);
    sections.set(fourCC, { fourCC, itemCount, byteOffset, byteLength });
  }

  const strings = [];
  if (sections.has('STRN')) {
    const s = sections.get('STRN');
    const strCount = dv.getUint32(s.byteOffset, true);
    const utf8Len = dv.getUint32(s.byteOffset + 4, true);
    const offsets = new Uint32Array(arrayBuffer, s.byteOffset + 8, strCount + 1);
    const utf8Start = s.byteOffset + 8 + (strCount + 1) * 4;
    for (let i = 0; i < strCount; i++) {
      strings.push(td.decode(u8.subarray(utf8Start + offsets[i], utf8Start + offsets[i + 1])));
    }
    assert.ok(utf8Len >= 0);
  }

  const decodeBrepBlock = (blockOffset) => {
    const entityCount = dv.getUint32(blockOffset + 0, true);
    const faceSlotCount = dv.getUint32(blockOffset + 4, true);
    const vertexCount = dv.getUint32(blockOffset + 8, true);
    const triangleCount = dv.getUint32(blockOffset + 12, true);
    const posOff = blockOffset + 32 + entityCount * 24 + faceSlotCount * 24;
    const normOff = posOff + vertexCount * 12;
    const idxOff = normOff + vertexCount * 12;
    const mapOff = idxOff + triangleCount * 12;
    assert.equal(posOff % 4, 0);
    assert.equal(idxOff % 4, 0);
    // Zero-copy typed array views (throws RangeError if misaligned!)
    const positions = new Float32Array(arrayBuffer, posOff, vertexCount * 3);
    const normals = new Float32Array(arrayBuffer, normOff, vertexCount * 3);
    const indices = new Uint32Array(arrayBuffer, idxOff, triangleCount * 3);
    const triToFaceSlot = new Uint32Array(arrayBuffer, mapOff, triangleCount);
    return { entityCount, faceSlotCount, vertexCount, triangleCount, positions, normals, indices, triToFaceSlot };
  };

  const decodeBedgBlock = (blockOffset) => {
    const edgeSlotCount = dv.getUint32(blockOffset + 0, true);
    const segmentCount = dv.getUint32(blockOffset + 4, true);
    const segPosOff = blockOffset + 16 + edgeSlotCount * 40;
    const segMapOff = segPosOff + segmentCount * 24;
    assert.equal(segPosOff % 4, 0);
    const segmentPositions = new Float32Array(arrayBuffer, segPosOff, segmentCount * 6);
    const segToEdgeSlot = new Uint32Array(arrayBuffer, segMapOff, segmentCount);
    return { edgeSlotCount, segmentCount, segmentPositions, segToEdgeSlot };
  };

  const brep = sections.has('BREP') ? decodeBrepBlock(sections.get('BREP').byteOffset) : null;
  const bedg = sections.has('BEDG') ? decodeBedgBlock(sections.get('BEDG').byteOffset) : null;

  let gpre = null;
  if (sections.has('GPRE')) {
    const gs = sections.get('GPRE');
    const bOff = dv.getUint32(gs.byteOffset + 0, true);
    const bLen = dv.getUint32(gs.byteOffset + 4, true);
    const eOff = dv.getUint32(gs.byteOffset + 8, true);
    const eLen = dv.getUint32(gs.byteOffset + 12, true);
    gpre = {
      brep: bLen > 0 ? decodeBrepBlock(gs.byteOffset + bOff) : null,
      bedg: eLen > 0 ? decodeBedgBlock(gs.byteOffset + eOff) : null,
    };
  }

  let sk2d = null;
  if (sections.has('SK2D')) {
    const ss = sections.get('SK2D');
    const bo = ss.byteOffset;
    const sketchCount = dv.getUint32(bo + 0, true);
    const entityRecordCount = dv.getUint32(bo + 4, true);
    const segmentCount = dv.getUint32(bo + 8, true);
    const pointRecordCount = dv.getUint32(bo + 12, true);
    const profileCount = dv.getUint32(bo + 16, true);
    const profileVertexCount = dv.getUint32(bo + 20, true);
    const profileTriCount = dv.getUint32(bo + 24, true);

    const entOff = bo + 32 + sketchCount * 64;
    const segOff = entOff + entityRecordCount * 24;
    const ptOff = segOff + segmentCount * 24;
    const profRecOff = ptOff + pointRecordCount * 20;
    const profVertOff = profRecOff + profileCount * 16;
    const profIdxOff = profVertOff + profileVertexCount * 12;

    const sketchSegmentPositions = new Float32Array(arrayBuffer, segOff, segmentCount * 6);
    const profileVertices = new Float32Array(arrayBuffer, profVertOff, profileVertexCount * 3);
    const profileIndices = new Uint32Array(arrayBuffer, profIdxOff, profileTriCount * 3);

    sk2d = {
      sketchCount,
      entityRecordCount,
      segmentCount,
      pointRecordCount,
      profileCount,
      profileVertexCount,
      profileTriCount,
      sketchSegmentPositions,
      profileVertices,
      profileIndices,
    };
  }

  let slod = null;
  if (sections.has('SLOD')) {
    const ls = sections.get('SLOD');
    const bo = ls.byteOffset;
    const sourceTriangleCount = Number(dv.getBigUint64(bo + 0, true));
    const contentDigest64 = dv.getBigUint64(bo + 8, true).toString(16);
    const lodVertexCount = dv.getUint32(bo + 16, true);
    const lodTriangleCount = dv.getUint32(bo + 20, true);
    const posOff = bo + 96;
    const normOff = posOff + lodVertexCount * 12;
    const idxOff = normOff + lodVertexCount * 12;
    const lodPositions = new Float32Array(arrayBuffer, posOff, lodVertexCount * 3);
    const lodNormals = new Float32Array(arrayBuffer, normOff, lodVertexCount * 3);
    const lodIndices = new Uint32Array(arrayBuffer, idxOff, lodTriangleCount * 3);
    slod = { sourceTriangleCount, contentDigest64, lodVertexCount, lodTriangleCount, lodPositions, lodNormals, lodIndices };
  }

  return {
    versionMajor,
    versionMinor,
    flags,
    sectionCount,
    totalByteLength,
    rpcRequestId,
    workspaceStateHash64,
    sections,
    strings,
    brep,
    bedg,
    gpre,
    sk2d,
    slod,
  };
}

export function decodeTcexPacket(arrayBuffer) {
  assert.ok(arrayBuffer instanceof ArrayBuffer && arrayBuffer.byteLength >= 16);
  const dv = new DataView(arrayBuffer);
  const u8 = new Uint8Array(arrayBuffer);
  const magic = String.fromCharCode(u8[0], u8[1], u8[2], u8[3]);
  assert.equal(magic, 'TCEX');
  const version = dv.getUint16(4, true);
  const formatEnum = dv.getUint16(6, true);
  const rpcRequestId = Number(dv.getBigUint64(8, true));
  const payloadBytes = new Uint8Array(arrayBuffer, 16);
  return { version, formatEnum, rpcRequestId, payloadBytes };
}
