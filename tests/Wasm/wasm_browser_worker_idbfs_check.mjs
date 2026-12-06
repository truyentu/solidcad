// tests/Wasm/wasm_browser_worker_idbfs_check.mjs
// Browser Dedicated Web Worker ESM Simulation + Brotli .wasm.br Instantiation + IDBFS (/workspace <-> IndexedDB)
// Persistence Round-Trip Verifier (runs under `--experimental-vm-modules` with ZERO Node globals in VM).

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import zlib from 'node:zlib';

// Minimal spec-accurate in-memory IndexedDB (IDBFactory / IDBDatabase / IDBTransaction / IDBObjectStore / IDBIndex)
// exercising Emscripten 3.1.56 library_idbfs.js (DB_STORE_NAME = "FILE_DATA", index = "timestamp").
function createInMemoryIndexedDb() {
  const databases = new Map(); // dbName -> { version, stores: Map<storeName, { data: Map<key, val>, indexes: Set<string> }> }

  function scheduleAsync(fn) {
    queueMicrotask(fn);
  }

  function makeTransaction(dbRecord, storeNames, mode) {
    let pendingOps = 0;
    let finished = false;
    let started = false;
    const tx = {
      mode,
      error: null,
      oncomplete: null,
      onerror: null,
      onabort: null,
      objectStore(name) {
        const storeRec = dbRecord.stores.get(name);
        if (!storeRec) throw new Error(`NotFoundError: ObjectStore '${name}' not found`);
        return makeObjectStore(storeRec, tx, { trackOpBegin, trackOpEnd });
      },
    };

    function maybeComplete() {
      if (!finished && started && pendingOps === 0) {
        finished = true;
        scheduleAsync(() => {
          if (!tx.error && typeof tx.oncomplete === 'function') {
            tx.oncomplete({ target: tx });
          }
        });
      }
    }

    function trackOpBegin() {
      pendingOps++;
    }
    function trackOpEnd() {
      pendingOps--;
      maybeComplete();
    }

    scheduleAsync(() => {
      started = true;
      maybeComplete();
    });
    return tx;
  }

  function makeObjectStore(storeRec, tx, tracker) {
    return {
      indexNames: {
        contains: (idxName) => storeRec.indexes.has(idxName),
      },
      createIndex(idxName) {
        storeRec.indexes.add(idxName);
        return {};
      },
      index(idxName) {
        if (!storeRec.indexes.has(idxName)) throw new Error(`Index '${idxName}' missing`);
        return {
          openKeyCursor() {
            const req = { result: null, error: null, onsuccess: null, onerror: null };
            tracker.trackOpBegin();
            const entries = [...storeRec.data.entries()].map(([primaryKey, val]) => ({
              primaryKey,
              key: val && val.timestamp instanceof Date ? new Date(val.timestamp.getTime()) : val?.timestamp,
            }));
            let idx = 0;
            const step = () => {
              scheduleAsync(() => {
                if (idx < entries.length) {
                  const cur = entries[idx++];
                  req.result = {
                    primaryKey: cur.primaryKey,
                    key: cur.key,
                    continue: () => step(),
                  };
                  if (typeof req.onsuccess === 'function') req.onsuccess({ target: req });
                } else {
                  req.result = null;
                  if (typeof req.onsuccess === 'function') req.onsuccess({ target: req });
                  tracker.trackOpEnd();
                }
              });
            };
            step();
            return req;
          },
        };
      },
      get(key) {
        const req = { result: undefined, error: null, onsuccess: null, onerror: null };
        tracker.trackOpBegin();
        scheduleAsync(() => {
          const v = storeRec.data.get(key);
          req.result = v
            ? {
                timestamp: new Date(v.timestamp.getTime()),
                mode: v.mode,
                ...(v.contents ? { contents: new Uint8Array(v.contents) } : {}),
              }
            : undefined;
          if (typeof req.onsuccess === 'function') req.onsuccess({ target: req });
          tracker.trackOpEnd();
        });
        return req;
      },
      put(value, key) {
        const req = { result: key, error: null, onsuccess: null, onerror: null };
        tracker.trackOpBegin();
        scheduleAsync(() => {
          storeRec.data.set(key, {
            timestamp: value.timestamp instanceof Date ? new Date(value.timestamp.getTime()) : new Date(value.timestamp),
            mode: value.mode,
            ...(value.contents ? { contents: new Uint8Array(value.contents) } : {}),
          });
          if (typeof req.onsuccess === 'function') req.onsuccess({ target: req });
          tracker.trackOpEnd();
        });
        return req;
      },
      delete(key) {
        const req = { result: undefined, error: null, onsuccess: null, onerror: null };
        tracker.trackOpBegin();
        scheduleAsync(() => {
          storeRec.data.delete(key);
          if (typeof req.onsuccess === 'function') req.onsuccess({ target: req });
          tracker.trackOpEnd();
        });
        return req;
      },
    };
  }

  const factory = {
    open(name, version = 1) {
      const req = { result: null, transaction: null, error: null, onupgradeneeded: null, onsuccess: null, onerror: null };
      scheduleAsync(() => {
        let dbRec = databases.get(name);
        const isUpgrade = !dbRec || version > dbRec.version;
        if (!dbRec) {
          dbRec = { version, stores: new Map() };
          databases.set(name, dbRec);
        } else if (isUpgrade) {
          dbRec.version = version;
        }

        const dbHandle = {
          name,
          version: dbRec.version,
          objectStoreNames: {
            contains: (sName) => dbRec.stores.has(sName),
          },
          createObjectStore(sName) {
            const sRec = { data: new Map(), indexes: new Set() };
            dbRec.stores.set(sName, sRec);
            return makeObjectStore(sRec, null, { trackOpBegin() {}, trackOpEnd() {} });
          },
          transaction(storeNames, mode = 'readonly') {
            return makeTransaction(dbRec, storeNames, mode);
          },
          close() {},
        };

        req.result = dbHandle;
        if (isUpgrade && typeof req.onupgradeneeded === 'function') {
          const upgradeTx = {
            objectStore: (sName) => makeObjectStore(dbRec.stores.get(sName), null, { trackOpBegin() {}, trackOpEnd() {} }),
          };
          req.transaction = upgradeTx;
          req.onupgradeneeded({ target: req });
          req.transaction = null;
        }
        if (typeof req.onsuccess === 'function') {
          req.onsuccess({ target: req });
        }
      });
      return req;
    },
    _databases: databases,
  };

  return factory;
}

async function instantiateInSimulatedBrowserWorker(mjsCode, wasmBytes, sharedIndexedDb) {
  const workerGlobals = {
    location: { href: 'https://cdn.tubecad.app/assets/tubecad_kernel.mjs' },
    navigator: { languages: ['en-US'], userAgent: 'Mozilla/5.0 TubeCADWebWorkerTest' },
    importScripts: () => {
      throw new Error('importScripts should not be called in ES6 module worker');
    },
    indexedDB: sharedIndexedDb,
    performance,
    crypto: globalThis.crypto,
    TextDecoder,
    TextEncoder,
    URL,
    WebAssembly,
    ArrayBuffer,
    SharedArrayBuffer,
    DataView,
    Int8Array,
    Uint8Array,
    Uint8ClampedArray,
    Int16Array,
    Uint16Array,
    Int32Array,
    Uint32Array,
    Float32Array,
    Float64Array,
    BigInt64Array,
    BigUint64Array,
    Promise,
    Map,
    Set,
    WeakMap,
    FinalizationRegistry,
    Date,
    Math,
    JSON,
    RegExp,
    Error,
    TypeError,
    RangeError,
    Object,
    Array,
    Function,
    String,
    Number,
    Boolean,
    BigInt,
    Symbol,
    Reflect,
    queueMicrotask,
    setTimeout,
    clearTimeout,
    setInterval,
    clearInterval,
    console,
  };
  const ctx = vm.createContext(workerGlobals);
  ctx.self = ctx;
  ctx.globalThis = ctx;

  // Confirm ZERO Node.js globals exist inside the Worker VM
  assert.equal(vm.runInContext('typeof process', ctx), 'undefined');
  assert.equal(vm.runInContext('typeof window', ctx), 'undefined');
  assert.equal(vm.runInContext('typeof require', ctx), 'undefined');

  const esm = new vm.SourceTextModule(mjsCode, {
    context: ctx,
    identifier: 'https://cdn.tubecad.app/assets/tubecad_kernel.mjs',
    initializeImportMeta(meta) {
      meta.url = 'https://cdn.tubecad.app/assets/tubecad_kernel.mjs';
    },
  });

  // Reject ALL bare specifiers (e.g. 'module', 'fs', 'path') exactly like Chrome/Firefox/Safari ES Module Workers!
  await esm.link(async (specifier) => {
    throw new TypeError(
      `Browser Worker ESM forbidden specifier '${specifier}': Relative references must start with "/", "./", or "../".`
    );
  });
  await esm.evaluate();

  const createTubeCadKernel = esm.namespace.default;
  assert.equal(typeof createTubeCadKernel, 'function');
  const mod = await createTubeCadKernel({ wasmBinary: wasmBytes });
  return mod;
}

function syncFsAsync(mod, populate) {
  return new Promise((resolve, reject) => {
    mod.FS.syncfs(populate, (err) => {
      if (err) reject(err);
      else resolve();
    });
  });
}

function rpcCallSync(mod, inst, id, method, params) {
  const reqBytes = Buffer.from(JSON.stringify({ jsonrpc: '2.0', id, method, params }), 'utf8');
  const ptr = mod._tc_alloc(reqBytes.byteLength) >>> 0;
  assert.ok(ptr !== 0);
  mod.HEAPU8.set(reqBytes, ptr);
  let rLen = 0;
  try {
    rLen = mod._tc_rpc_invoke(inst, ptr, reqBytes.byteLength) >>> 0;
  } finally {
    mod._tc_free(ptr);
  }
  const jPtr = mod._tc_last_json_ptr(inst) >>> 0;
  const text = Buffer.from(mod.HEAPU8.buffer, jPtr, rLen).toString('utf8');
  mod._tc_clear_binary_frame(inst);
  return JSON.parse(text);
}

async function main() {
  const repoRoot = path.resolve(import.meta.dirname, '../..');
  const mjsPath = path.join(repoRoot, 'out/wasm-sdk/dist/tubecad_kernel.mjs');
  const brPath = path.join(repoRoot, 'out/wasm-sdk/dist/tubecad_kernel.wasm.br');

  const mjsCode = fs.readFileSync(mjsPath, 'utf8');
  const compressedBr = fs.readFileSync(brPath);
  const wasmBytes = zlib.brotliDecompressSync(compressedBr);

  const sharedIdb = createInMemoryIndexedDb();

  // Session 1: Create CAD bracket inside Browser Worker VM, save to /workspace/autosave.tcproj, syncfs(false) -> IndexedDB
  const mod1 = await instantiateInSimulatedBrowserWorker(mjsCode, wasmBytes, sharedIdb);
  mod1.FS.mkdirTree('/workspace');
  mod1.FS.mount(mod1.IDBFS, {}, '/workspace');
  await syncFsAsync(mod1, true);

  const inst1 = mod1._tc_kernel_create() >>> 0;
  assert.ok(inst1 !== 0);
  let expectedStateHash = '';
  try {
    const commitResp = rpcCallSync(mod1, inst1, 1, 'workspace.stage_or_commit', {
      stageMode: 'CommitUndoable',
      transaction: {
        actor: 'UserCard',
        ops: [
          {
            op: 'CreateSketchOp',
            sketchId: -101,
            name: 'IdbfsPlateSk',
            supportKind: 'Plane',
            plane: { kind: 'Plane3D', val: { origin: [0, 0, 0], normal: [0, 0, 1], xAxis: [1, 0, 0] } },
            initialSnapshot: {
              points: [
                { id: 1, x: 0, y: 0, c: false },
                { id: 2, x: 75, y: 0, c: false },
                { id: 3, x: 75, y: 45, c: false },
                { id: 4, x: 0, y: 45, c: false },
              ],
              lines: [
                { id: 5, s: 1, e: 2, c: false },
                { id: 6, s: 2, e: 3, c: false },
                { id: 7, s: 3, e: 4, c: false },
                { id: 8, s: 4, e: 1, c: false },
              ],
              circles: [],
              arcs: [],
              constraints: [],
              dimensions: [],
              nextEntityId: 9,
              nextConstraintId: 1,
              nextDimensionId: 1,
            },
          },
          {
            op: 'CreateFeatureOp',
            featureId: -102,
            typeId: 'solid.extrude',
            name: 'IdbfsExtrude',
            params: {
              sketchId: { kind: 'ObjectIdRef', val: -101 },
              depthMm: { kind: 'LengthMm', val: 12.0 },
            },
          },
        ],
      },
    });
    assert.ok(!commitResp.error, `Browser Worker commit failed: ${JSON.stringify(commitResp.error)}`);

    const serResp = rpcCallSync(mod1, inst1, 2, 'workspace.serialize', { schemaVersion: 3 });
    expectedStateHash = serResp.result.stateHash;
    assert.ok(expectedStateHash.length >= 16);

    const tcprojText = JSON.stringify(serResp.result.projectJson);
    mod1.FS.writeFile('/workspace/autosave.tcproj', tcprojText);
    assert.ok(mod1.FS.readdir('/workspace').includes('autosave.tcproj'));
    await syncFsAsync(mod1, false);
  } finally {
    mod1._tc_kernel_destroy(inst1);
  }

  // Session 2: Fresh Browser Worker VM (clean MEMFS!) -> syncfs(true) from IndexedDB -> C++ workspace.load('/workspace/autosave.tcproj')
  const mod2 = await instantiateInSimulatedBrowserWorker(mjsCode, wasmBytes, sharedIdb);
  mod2.FS.mkdirTree('/workspace');
  mod2.FS.mount(mod2.IDBFS, {}, '/workspace');
  assert.equal(mod2.FS.analyzePath('/workspace/autosave.tcproj').exists, false, 'Fresh MEMFS must start empty before syncfs(true)');

  await syncFsAsync(mod2, true);
  assert.equal(mod2.FS.analyzePath('/workspace/autosave.tcproj').exists, true, 'IDBFS syncfs(true) failed to restore /workspace/autosave.tcproj');

  const inst2 = mod2._tc_kernel_create() >>> 0;
  assert.ok(inst2 !== 0);
  try {
    const loadAbs = rpcCallSync(mod2, inst2, 10, 'workspace.load', { projectPath: '/workspace/autosave.tcproj' });
    assert.ok(!loadAbs.error, `workspace.load('/workspace/autosave.tcproj') failed: ${JSON.stringify(loadAbs.error)}`);
    assert.equal(loadAbs.result.stateHash, expectedStateHash);

    // Also verify relative path inside /workspace resolves via SandboxRpcServer::resolveHostPath
    const loadRel = rpcCallSync(mod2, inst2, 11, 'workspace.load', { projectPath: 'autosave.tcproj' });
    assert.ok(!loadRel.error, `workspace.load('autosave.tcproj') failed: ${JSON.stringify(loadRel.error)}`);
    assert.equal(loadRel.result.stateHash, expectedStateHash);
  } finally {
    mod2._tc_kernel_destroy(inst2);
  }

  const storedEntries = sharedIdb._databases.get('/workspace')?.stores.get('FILE_DATA')?.data.size ?? 0;
  console.log(
    JSON.stringify({
      ok: true,
      browserWorkerEsmVerified: true,
      brotliWasmInstantiated: true,
      idbfsPersistedEntries: storedEntries,
      restoredStateHash: expectedStateHash,
    })
  );
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
