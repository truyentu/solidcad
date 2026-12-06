// apps/web-lite/tests/unit/W3T0_WasmSensorSymmetry.test.ts
// W3-T0: Wasm <-> x64 Dual-Channel Symmetry for AI Visual Sensors, visualSensorsOnlyOnPha1Pass,
// activeUserSelection, clearStagedGhost & ERR_WS_HOST_FS_DISABLED Negative Controls.

import path from 'node:path';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';
import { describe, expect, it } from 'vitest';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { decodeTcmsPacket, TcmsFlags } from '../../src/protocol/TcmsDecoder';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const REPO_ROOT = path.resolve(THIS_DIR, '../../../..');
const WASM_MJS = path.join(REPO_ROOT, 'out/wasm-sdk/dist/tubecad_kernel.mjs');
const WORKER_EXE = path.join(REPO_ROOT, 'out/vscode-build/bin/Release/tubecad_worker.exe');

interface RpcCallOut {
  json: {
    result?: Record<string, unknown>;
    error?: { code: number; message: string; data?: { errorCode?: string } };
  };
  binaryBuffer: ArrayBuffer | null;
}

interface DualClient {
  call(method: string, params?: Record<string, unknown>): Promise<RpcCallOut>;
}

function b64ToBytes(b64: string): Uint8Array {
  const bin = globalThis.atob(b64);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

function concatBytes(parts: readonly Uint8Array[]): Uint8Array {
  let total = 0;
  for (const p of parts) total += p.byteLength;
  const out = new Uint8Array(total);
  let off = 0;
  for (const p of parts) {
    out.set(p, off);
    off += p.byteLength;
  }
  return out;
}

function decodePngMetrics(b64: string): { width: number; height: number; nonBgPixels: number } {
  const buf = b64ToBytes(b64);
  const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  const dec = new TextDecoder('ascii');
  expect(buf[0]).toBe(0x89);
  expect(dec.decode(buf.subarray(1, 4))).toBe('PNG');
  const width = dv.getUint32(16, false);
  const height = dv.getUint32(20, false);
  const bitDepth = buf[24];
  const colorType = buf[25];
  expect(bitDepth).toBe(8);
  const bpp = colorType === 6 ? 4 : colorType === 2 ? 3 : 4;

  const idatChunks: Uint8Array[] = [];
  let off = 8;
  while (off + 8 <= buf.byteLength) {
    const len = dv.getUint32(off, false);
    const type = dec.decode(buf.subarray(off + 4, off + 8));
    if (type === 'IDAT') idatChunks.push(buf.subarray(off + 8, off + 8 + len));
    off += 12 + len;
    if (type === 'IEND') break;
  }
  const raw = zlib.inflateSync(concatBytes(idatChunks));
  const stride = width * bpp;
  const prev = new Uint8Array(stride);
  const cur = new Uint8Array(stride);

  // Sample background from top-left pixel (0,0) after unfiltering row 0
  let bgR = 0; let bgG = 0; let bgB = 0;
  let nonBgPixels = 0;
  for (let y = 0; y < height; y++) {
    const rowOff = y * (stride + 1);
    const filter = raw[rowOff]!;
    for (let x = 0; x < stride; x++) {
      const f = raw[rowOff + 1 + x]!;
      const a = x >= bpp ? cur[x - bpp]! : 0;
      const b = prev[x]!;
      const c = x >= bpp ? prev[x - bpp]! : 0;
      let val = f;
      if (filter === 1) val = (f + a) & 0xff;
      else if (filter === 2) val = (f + b) & 0xff;
      else if (filter === 3) val = (f + ((a + b) >> 1)) & 0xff;
      else if (filter === 4) {
        const p = a + b - c;
        const pa = Math.abs(p - a);
        const pb = Math.abs(p - b);
        const pc = Math.abs(p - c);
        const pr = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
        val = (f + pr) & 0xff;
      }
      cur[x] = val;
    }
    if (y === 0) {
      bgR = cur[0]!; bgG = cur[1]!; bgB = cur[2]!;
    }
    for (let px = 0; px < width; px++) {
      const i = px * bpp;
      if (Math.abs(cur[i]! - bgR) > 3 || Math.abs(cur[i + 1]! - bgG) > 3 || Math.abs(cur[i + 2]! - bgB) > 3) {
        nonBgPixels++;
      }
    }
    prev.set(cur);
  }
  return { width, height, nonBgPixels };
}

describe('W3-T0: AI Visual Sensor & Ghost Cleanup Micro-Bridge Symmetry (Wasm <-> x64)', () => {
  it('verifies all W3-T0 positive & negative controls symmetrically on tubecad_kernel.wasm and tubecad_worker.exe', async () => {
    const modPath = new URL('../../../../tests/Wasm/wasm_and_ws_clients.mjs', import.meta.url).href;
    const { WasmKernelClient, WsReferenceWorkerClient } = (await import(modPath)) as {
      WasmKernelClient: { create(p: string): Promise<DualClient & { dispose(): void }> };
      WsReferenceWorkerClient: { spawnAndConnect(p: string): Promise<DualClient & { shutdown(): Promise<void> }> };
    };

    const wasm = await WasmKernelClient.create(WASM_MJS);
    const x64 = await WsReferenceWorkerClient.spawnAndConnect(WORKER_EXE);

    const flangeTx = compileTubeScript(
      `
with ws.sketch(support='XY') as sk:
    sk.center_rect((0.0, 0.0), w=120.0, h=80.0, fillet_r=8.0)
    for sx in (-1, 1):
        for sy in (-1, 1):
            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)
ws.extrude(sk, depth=10.0, name='W3T0Flange')
`,
      'W3T0 Flange'
    );

    const tubeIdTx = compileTubeScript(
      `
t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainRail', name='Hdr')
t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 180.0, 0.0), od=38.0, wall=2.5, role='CrossBar', name='Br')
ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)
`,
      'W3T0 Tube ID'
    );

    const tubeOdTx = compileTubeScript(
      `
t1 = ws.cut_weld_tube(start=(-200.0, 0.0, 0.0), end=(200.0, 0.0, 0.0), od=48.3, wall=3.0, role='MainRail', name='Hdr')
t2 = ws.cut_weld_tube(start=(0.0, 0.0, 0.0), end=(0.0, 180.0, 0.0), od=38.0, wall=2.5, role='CrossBar', name='Br')
ws.notch(branch=t2, header=t1, mode='OuterDiameter', weld_gap=0.5)
`,
      'W3T0 Tube OD'
    );

    try {
      const [hW0, hX0] = await Promise.all([
        wasm.call('workspace.capture_snapshot', { detailLevel: 'Compact' }),
        x64.call('workspace.capture_snapshot', { detailLevel: 'Compact' }),
      ]);
      const initHashW = (hW0.json.result!.parametricDag as { stateHash: string }).stateHash;
      const initHashX = (hX0.json.result!.parametricDag as { stateHash: string }).stateHash;
      expect(initHashW).toBe(initHashX);

      // Positive Control 1: Flange (exact HLR) + Roll Cage Tube (fast poly HLR single-threaded on wasm32)
      for (const [label, tx, expectHidden] of [
        ['Flange', flangeTx, true],
        ['TubeID', tubeIdTx, false],
      ] as const) {
        const [vw, vx] = await Promise.all([
          wasm.call('sandbox.verify_candidate', {
            transaction: tx as unknown as Record<string, unknown>,
            verifyOptions: { includeOrthoPngBase64: true, includeHlrSvg: true, orthoImageSizePx: 1024 },
          }),
          x64.call('sandbox.verify_candidate', {
            transaction: tx as unknown as Record<string, unknown>,
            verifyOptions: { includeOrthoPngBase64: true, includeHlrSvg: true, orthoImageSizePx: 1024 },
          }),
        ]);
        expect(vw.json.error, `${label} wasm error`).toBeUndefined();
        expect(vx.json.error, `${label} x64 error`).toBeUndefined();
        const rw = vw.json.result!;
        const rx = vx.json.result!;
        expect(rw.pha1Passed).toBe(true);
        expect(rx.pha1Passed).toBe(true);
        expect(rw.rewardTotal).toBe(10.0);
        expect(rx.rewardTotal).toBe(10.0);

        const volW = Number(rw.totalVolumeMm3);
        const volX = Number(rx.totalVolumeMm3);
        const volRelErr = Math.abs(volW - volX) / Math.max(1.0, Math.abs(volX));
        expect(volRelErr, `${label} volRelErr`).toBeLessThanOrEqual(1e-6);

        const pngW = decodePngMetrics(String(rw.orthoPngBase64));
        const pngX = decodePngMetrics(String(rx.orthoPngBase64));
        expect(pngW.width).toBe(1024);
        expect(pngW.height).toBe(1024);
        expect(pngW.nonBgPixels).toBeGreaterThan(10000);
        expect(pngX.width).toBe(1024);
        expect(pngX.height).toBe(1024);
        expect(pngX.nonBgPixels).toBeGreaterThan(10000);
        expect((rw.placedSomHandles as string[]).length).toBeGreaterThan(0);
        expect(String(rw.hlrSvgContent)).toContain('<svg');
        expect(Number(rw.hlrVisibleSegmentCount)).toBeGreaterThan(0);
        if (expectHidden) {
          expect(Number(rw.hlrHiddenSegmentCount)).toBeGreaterThan(0);
        }
      }

      // Baseline workspace stateHash unchanged after sandbox.verify_candidate
      const hW1 = await wasm.call('workspace.capture_snapshot', { detailLevel: 'Compact' });
      expect((hW1.json.result!.parametricDag as { stateHash: string }).stateHash).toBe(initHashW);

      // Positive Control 2: visualSensorsOnlyOnPha1Pass=true skips render on OD notch, false renders
      const skipOut = await wasm.call('sandbox.verify_candidate', {
        transaction: tubeOdTx as unknown as Record<string, unknown>,
        verifyOptions: { includeOrthoPngBase64: true, includeHlrSvg: true, visualSensorsOnlyOnPha1Pass: true },
      });
      expect(skipOut.json.result!.geometryValid).toBe(true);
      expect(skipOut.json.result!.pha1Passed).toBe(false);
      expect(skipOut.json.result!.orthoPngBase64).toBeUndefined();
      expect(skipOut.json.result!.hlrSvgContent).toBeUndefined();

      const forceOut = await wasm.call('sandbox.verify_candidate', {
        transaction: tubeOdTx as unknown as Record<string, unknown>,
        verifyOptions: {
          includeOrthoPngBase64: true,
          includeHlrSvg: true,
          orthoImageSizePx: 512,
          visualSensorsOnlyOnPha1Pass: false,
        },
      });
      expect(forceOut.json.result!.pha1Passed).toBe(false);
      expect(decodePngMetrics(String(forceOut.json.result!.orthoPngBase64)).width).toBe(512);
      expect(String(forceOut.json.result!.hlrSvgContent)).toContain('<svg');

      // Positive Control 3: capture_snapshot activeUserSelection + includeHlrSvg
      await wasm.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: flangeTx as unknown as Record<string, unknown>,
      });
      const snapOut = await wasm.call('workspace.capture_snapshot', {
        detailLevel: 'Standard',
        includeHlrSvg: true,
        activeUserSelection: [{ handle: 'B1.F2', category: 'SolidFace', pickedPointWorld: [0, 0, 8] }],
      });
      const gScan = snapOut.json.result!.globalAndScan as { activeUserSelection?: { handle: string }[] };
      expect(gScan.activeUserSelection?.[0]?.handle).toBe('B1.F2');
      const vSens = snapOut.json.result!.visualSensors as { hlrHiddenLineSvgContent?: string; visibleSegmentCount?: number };
      expect(vSens.hlrHiddenLineSvgContent).toContain('<svg');
      expect(vSens.visibleSegmentCount).toBeGreaterThan(0);

      // Positive Control 4: stage GhostPreview -> tessellate_scene(clearStagedGhost:true) -> follow-up HasGhost === 0
      const staged = await wasm.call('workspace.stage_or_commit', {
        stageMode: 'GhostPreview',
        returnSceneTcms: true,
        transaction: tubeIdTx as unknown as Record<string, unknown>,
      });
      expect((decodeTcmsPacket(staged.binaryBuffer!).flags & TcmsFlags.HasGhost) !== 0).toBe(true);
      await wasm.call('workspace.tessellate_scene', { includeGhostPreview: false, clearStagedGhost: true });
      const afterClear = await wasm.call('workspace.tessellate_scene', {});
      expect((decodeTcmsPacket(afterClear.binaryBuffer!).flags & TcmsFlags.HasGhost) === 0).toBe(true);

      // Negative Control 1: ERR_WS_HOST_FS_DISABLED on BOTH wasm32 & web-ws
      for (const [chName, client] of [
        ['wasm32', wasm],
        ['web-ws', x64],
      ] as const) {
        const badVis = await client.call('sandbox.verify_candidate', {
          transaction: flangeTx as unknown as Record<string, unknown>,
          verifyOptions: { visualOutputDir: 'C:/Temp/escape' },
        });
        expect(badVis.json.error?.data?.errorCode, `${chName} visualOutputDir`).toBe('ERR_WS_HOST_FS_DISABLED');

        const badSvg = await client.call('workspace.capture_snapshot', {
          hlrHiddenLineSvgPath: '/etc/passwd',
        });
        expect(badSvg.json.error?.data?.errorCode, `${chName} hlrHiddenLineSvgPath`).toBe('ERR_WS_HOST_FS_DISABLED');
      }

      // Negative Control 2: Invalid geometry (B99.E99) doesn't crash Wasm and skips visual rendering
      const badGeom = await wasm.call('sandbox.verify_candidate', {
        transaction: compileTubeScript("ws.fillet(edges=['B99.E99'], radius=5.0)") as unknown as Record<string, unknown>,
        verifyOptions: { includeOrthoPngBase64: true, includeHlrSvg: true },
      });
      expect(badGeom.json.error).toBeUndefined();
      expect(badGeom.json.result!.geometryValid).toBe(false);
      expect(badGeom.json.result!.rewardTotal).toBe(-10.0);
      expect(badGeom.json.result!.orthoPngBase64).toBeUndefined();
      expect(badGeom.json.result!.hlrSvgContent).toBeUndefined();
    } finally {
      wasm.dispose();
      await x64.shutdown();
    }
  }, 60000);
});
