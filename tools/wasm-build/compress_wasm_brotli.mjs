// tools/wasm-build/compress_wasm_brotli.mjs
// Post-link static Brotli quality-11 compressor & bit-exact SHA-256 round-trip verifier for tubecad_kernel.wasm.

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import zlib from 'node:zlib';

const args = process.argv.slice(2);
const wasmPath = args[0]
  ? path.resolve(args[0])
  : path.resolve(import.meta.dirname, '../../out/wasm-sdk/dist/tubecad_kernel.wasm');
const outBrotliPath = args[1] ? path.resolve(args[1]) : `${wasmPath}.br`;
const hardCeilingBytes = 12 * 1024 * 1024; // 12.0 MiB ceiling per SPEC_WEB_P1 §2.4.4

if (!fs.existsSync(wasmPath)) {
  console.error(`ERR_WASM_MISSING: Input file does not exist: ${wasmPath}`);
  process.exit(2);
}

const rawWasm = fs.readFileSync(wasmPath);
if (rawWasm.byteLength < 8 || rawWasm[0] !== 0x00 || rawWasm[1] !== 0x61 || rawWasm[2] !== 0x73 || rawWasm[3] !== 0x6d) {
  console.error(`ERR_WASM_BAD_MAGIC: Invalid WebAssembly binary header in ${wasmPath}`);
  process.exit(3);
}

const rawSha256 = crypto.createHash('sha256').update(rawWasm).digest('hex');

const t0 = performance.now();
const compressed = zlib.brotliCompressSync(rawWasm, {
  params: {
    [zlib.constants.BROTLI_PARAM_MODE]: zlib.constants.BROTLI_MODE_GENERIC,
    [zlib.constants.BROTLI_PARAM_QUALITY]: 11,
    [zlib.constants.BROTLI_PARAM_SIZE_HINT]: rawWasm.byteLength,
  },
});
const compressMs = Math.round(performance.now() - t0);

// Round-trip decompress in memory and verify 100% bit-exact SHA-256 before writing
const roundTrip = zlib.brotliDecompressSync(compressed);
const roundTripSha256 = crypto.createHash('sha256').update(roundTrip).digest('hex');
if (roundTrip.byteLength !== rawWasm.byteLength || roundTripSha256 !== rawSha256) {
  console.error('ERR_BROTLI_ROUNDTRIP_MISMATCH: Decompressed bytes do not match source .wasm!');
  process.exit(4);
}

fs.mkdirSync(path.dirname(outBrotliPath), { recursive: true });
fs.writeFileSync(outBrotliPath, compressed);

const brotliSha256 = crypto.createHash('sha256').update(compressed).digest('hex');
if (compressed.byteLength > hardCeilingBytes) {
  console.error(
    `ERR_BROTLI_SIZE_BUDGET: ${compressed.byteLength} bytes (${(compressed.byteLength / (1024 * 1024)).toFixed(2)} MiB) exceeds 12.0 MiB ceiling!`
  );
  process.exit(5);
}

const report = {
  ok: true,
  wasmPath,
  brotliPath: outBrotliPath,
  wasmBytes: rawWasm.byteLength,
  wasmMiB: Number((rawWasm.byteLength / (1024 * 1024)).toFixed(3)),
  brotliBytes: compressed.byteLength,
  brotliMiB: Number((compressed.byteLength / (1024 * 1024)).toFixed(3)),
  compressionRatioPct: Number(((compressed.byteLength / rawWasm.byteLength) * 100).toFixed(2)),
  compressTimeMs: compressMs,
  wasmSha256: rawSha256,
  brotliSha256,
  roundTripVerified: true,
};

console.log(JSON.stringify(report, null, 2));
