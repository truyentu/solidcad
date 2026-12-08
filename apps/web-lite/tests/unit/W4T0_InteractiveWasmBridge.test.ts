// apps/web-lite/tests/unit/W4T0_InteractiveWasmBridge.test.ts
// Web-P4 W4-S0: Real tubecad_kernel.wasm Symmetry & Budget Gate for all 4 Interactive Micro-Bridge APIs
// (cad.sheet_fold_sim, sheet.convert_solid + RAM sheet.unfold_step, cad.surface_get_cage, surface.subd_cage_edit).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import type { TubeCadKernelModule } from '../../../../out/wasm-sdk/dist/tubecad_kernel';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import type { IKernelTransport, KernelBinaryAttachment, KernelRpcResponse } from '../../src/protocol/IKernelTransport';
import { decodeTcmsPacket } from '../../src/protocol/TcmsDecoder';

const THIS_DIR = fileURLToPath(new URL('.', import.meta.url));
const REPO_ROOT = path.resolve(THIS_DIR, '../../../..');
const HARD_WASM_BR_CEILING_BYTES = 6_904_889;

async function createWasmDirectTransport(): Promise<{
  transport: IKernelTransport;
  pushBinaryStl: (stlBytes: Uint8Array, fileName: string) => Promise<void>;
  destroy: () => void;
}> {
  const mjsUrl = new URL('../../../../out/wasm-sdk/dist/tubecad_kernel.mjs', import.meta.url).href;
  const modFactory = (await import(mjsUrl)).default as () => Promise<TubeCadKernelModule>;
  const wasm = await modFactory();
  const inst = wasm._tc_kernel_create() >>> 0;
  const enc = new TextEncoder();
  const dec = new TextDecoder();
  let reqId = 1;

  const transport: IKernelTransport = {
    kind: 'wasm-worker',
    isConnected: true,
    async call<T = unknown>(method: string, params: Record<string, unknown> = {}): Promise<KernelRpcResponse<T>> {
      const id = ++reqId;
      const bytes = enc.encode(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
      const ptr = wasm._tc_alloc(bytes.byteLength) >>> 0;
      wasm.HEAPU8.set(bytes, ptr);
      const jLen = wasm._tc_rpc_invoke(inst, ptr, bytes.byteLength) >>> 0;
      wasm._tc_free(ptr);
      const jPtr = wasm._tc_last_json_ptr(inst) >>> 0;
      const parsed = JSON.parse(dec.decode(wasm.HEAPU8.subarray(jPtr, jPtr + jLen))) as {
        result?: T;
        error?: { code: number; message: string; data?: { errorCode?: string } };
      };
      let binaryAttachment: KernelBinaryAttachment | undefined;
      const binLen = wasm._tc_take_binary_frame_len(inst) >>> 0;
      if (binLen > 0) {
        const binPtr = wasm._tc_take_binary_frame_ptr(inst) >>> 0;
        const ab = wasm.HEAPU8.slice(binPtr, binPtr + binLen).buffer;
        wasm._tc_clear_binary_frame(inst);
        const dv = new DataView(ab);
        const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
        binaryAttachment = magic === 'TCEX'
          ? { kind: dv.getUint16(6, true) === 2 ? 'TCEX_DXF' : 'TCEX_STEP', rpcRequestId: id, buffer: ab }
          : { kind: 'TCMS', rpcRequestId: id, buffer: ab };
      }
      return { id, result: parsed.result, error: parsed.error, binaryAttachment };
    },
    async callConflatedDrag() { return null; },
    async streamStlFile() { throw new Error('unused'); },
    async dispose() { wasm._tc_kernel_destroy(inst); },
  };
  const pushBinaryStl = async (stlBytes: Uint8Array, fileName: string): Promise<void> => {
    const beg = await transport.call<{ streamId: number }>('scan.stream_begin', { totalFileBytes: stlBytes.byteLength, fileName });
    const sid = (beg.result?.streamId ?? 0) >>> 0;
    const sp = wasm._tc_alloc(24 + stlBytes.byteLength) >>> 0;
    try {
      wasm.HEAPU8.set(stlBytes, sp + 24);
      wasm._tc_stl_stream_push(inst, sid, ++reqId, 0, sp, stlBytes.byteLength);
    } finally {
      wasm._tc_free(sp);
    }
    const fin = await transport.call<{ finished: boolean }>('scan.stream_finish', { streamId: sid, buildBvh: true, returnStlLodTcms: false });
    if (!fin.result?.finished) throw new Error('STL stream_finish failed');
  };
  return { transport, pushBinaryStl, destroy: () => wasm._tc_kernel_destroy(inst) };
}

const pv = (kind: string, val: unknown) => ({ kind, val });
const domOp = (domainTypeId: string, name: string, params: Record<string, unknown>) => ({
  op: 'WorkspaceDomainOp',
  domainTypeId,
  name,
  params,
});
const makeTx = (intentSummary: string, ops: unknown[]) => ({
  schemaVersion: 1,
  actor: 'UserCard',
  intentSummary,
  ops,
});

describe('W4-T0 (W4-S0): Real WASM Interactive Micro-Bridge Symmetry & Ceiling', () => {
  it('1) satisfies .wasm.br <= 6,904,889 B ceiling and advertises all 4 W4-S0 RPCs & DomainOps', async () => {
    const brPath = path.join(REPO_ROOT, 'out/wasm-sdk/dist/tubecad_kernel.wasm.br');
    expect(fs.existsSync(brPath)).toBe(true);
    const brBytes = fs.readFileSync(brPath).byteLength;
    console.info(`[W4-S0 WASM.BR] size=${brBytes} B <= ceiling=${HARD_WASM_BR_CEILING_BYTES} B (headroom=${HARD_WASM_BR_CEILING_BYTES - brBytes} B)`);
    expect(brBytes).toBeLessThanOrEqual(HARD_WASM_BR_CEILING_BYTES);

    const { transport, destroy } = await createWasmDirectTransport();
    try {
      const tools = await transport.call<{ tools: { name: string }[] }>('tools/list', {});
      const toolNames = new Set(tools.result!.tools.map((t) => t.name));
      expect(toolNames.has('cad.sheet_fold_sim')).toBe(true);
      expect(toolNames.has('cad.surface_get_cage')).toBe(true);

      const cats = await transport.call<{ domainOpSchemas: { domainTypeId: string }[] }>('workspace.get_catalogs', {});
      const opIds = new Set(cats.result!.domainOpSchemas.map((s) => s.domainTypeId));
      expect(opIds.has('sheet.convert_solid')).toBe(true);
      expect(opIds.has('surface.subd_cage_edit')).toBe(true);
    } finally {
      destroy();
    }
  });

  it('2) executes cad.sheet_fold_sim (0->50->100% + TCMS + advisory), sheet.convert_solid & RAM sheet.unfold_step on WASM', async () => {
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      // A. Fold Simulation on U-channel SM1
      await transport.call('workspace.load', {});
      const uChanTx = compileTubeScript(
        "ws.sheet_rule('SS400-2.0-V16')\n" +
        "sm = ws.base_flange(width=120.0, height=70.0, rule='SS400-2.0-V16', name='WasmUChan')\n" +
        'ws.edge_flange(part=sm, edges=[0, 2], length=30.0, angle=90.0)\n',
        'W4T0_UCHAN'
      );
      const cSm = await transport.call<{ committed: boolean; undoDepth: number }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: uChanTx as unknown as Record<string, unknown>,
      });
      expect(cSm.result?.committed).toBe(true);

      type FoldRes = {
        ok: boolean;
        bboxHeightZMm: number;
        hasBinaryAttachment: boolean;
        collisionReport?: { valid: boolean; advisoryOnly: boolean; advisoryLabel: string };
      };
      const f0 = await transport.call<FoldRes>('cad.sheet_fold_sim', {
        partId: 'SM1', progress01: 0.0, checkPunchCollision: true, punchType: 'Gooseneck', returnSceneTcms: true,
      });
      const f50 = await transport.call<FoldRes>('cad.sheet_fold_sim', { partId: 1, progress01: 0.5, returnSceneTcms: true });
      const f100 = await transport.call<FoldRes>('cad.sheet_fold_sim', { progress01: 1.0, returnSceneTcms: true });

      expect(f0.result?.ok).toBe(true);
      expect(f0.result!.bboxHeightZMm).toBeGreaterThanOrEqual(1.9);
      expect(f0.result!.bboxHeightZMm).toBeLessThanOrEqual(2.1);
      expect(f0.result!.bboxHeightZMm).toBeLessThan(f50.result!.bboxHeightZMm);
      expect(f50.result!.bboxHeightZMm).toBeLessThan(f100.result!.bboxHeightZMm);
      expect(f0.result?.collisionReport?.advisoryOnly).toBe(true);
      expect(f0.binaryAttachment?.kind).toBe('TCMS');
      const pkt50 = decodeTcmsPacket(f50.binaryAttachment!.buffer);
      expect(pkt50.brep?.entities.some((e) => e.handle === 'SM1' && e.isSheetMetal)).toBe(true);
      expect((pkt50.bedg?.edgeSlots.length ?? 0)).toBeGreaterThan(0);

      const badSim = await transport.call('cad.sheet_fold_sim', { partId: 999 });
      expect(badSim.error?.data?.errorCode).toBe('ERR_SM_PART_NOT_FOUND');
      const badProg = await transport.call('cad.sheet_fold_sim', { progress01: 'NaN' });
      expect(badProg.error?.data?.errorCode).toBe('ERR_SM_INVALID_PARAM');
      const badPunch = await transport.call('cad.sheet_fold_sim', { progress01: 0.5, checkPunchCollision: true, punchType: 'Banana' });
      expect(badPunch.error?.data?.errorCode).toBe('ERR_SM_INVALID_PARAM');

      // B. sheet.convert_solid on B1 box + RAM sheet.unfold_step(stepBase64) with 0 host disk access
      await transport.call('workspace.load', {});
      const boxTx = compileTubeScript(
        "with ws.sketch(support='XY', name='BoxSk') as sk:\n" +
        '    sk.center_rect((50.0, 30.0), w=100.0, h=60.0)\n' +
        "ws.extrude(sk, depth=30.0, name='Box100x60x30')\n",
        'W4T0_BOX'
      );
      const cBox = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: boxTx as unknown as Record<string, unknown>,
      });
      expect(cBox.result?.committed).toBe(true);

      const conv = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('ConvertSolid', [
          domOp('sheet.convert_solid', 'TrayFromBox', {
            bodyId: pv('String', 'B1'),
            thicknessMm: pv('LengthMm', 2.0),
            insideRadiusMm: pv('LengthMm', 2.0),
            ripGapMm: pv('LengthMm', 0.5),
          }),
        ]),
      });
      expect(conv.error).toBeUndefined();
      expect(conv.result?.committed).toBe(true);
      const dxf1 = await transport.call<{ ok: boolean }>('cad.export_sheet_dxf', { includeDxfBase64: false });
      expect(dxf1.result?.ok).toBe(true);

      const stepExp = await transport.call<{ ok: boolean; stepBase64: string }>('workspace.export_step_bytes', {
        includeSolidBodies: false, includeTubeMembers: false, includeSheetMetal: true, encoding: 'base64',
      });
      expect(stepExp.result?.ok).toBe(true);
      const stepB64 = stepExp.result!.stepBase64;
      expect(stepB64.length).toBeGreaterThan(200);
      const mimeStepB64 = stepB64.replace(/(.{76})/g, '$1\r\n');

      await transport.call('workspace.load', {});
      const ramUnfold = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('UnfoldStepRam', [domOp('sheet.unfold_step', 'RamPart', { stepBase64: pv('String', mimeStepB64) })]),
      });
      expect(ramUnfold.error).toBeUndefined();
      expect(ramUnfold.result?.committed).toBe(true);
      const bends = await transport.call<{ totalBendCount: number }>('cad.sheet_bend_table', { includeCsv: false });
      expect(bends.result!.totalBendCount).toBeGreaterThanOrEqual(1);

      const blockedDisk = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: makeTx('BlockedDiskStep', [domOp('sheet.unfold_step', 'DiskPart', { stepFilePath: pv('String', 'C:/temp/nope.step') })]),
      });
      expect(blockedDisk.error?.data?.errorCode).toBe('ERR_WS_HOST_FS_DISABLED');
    } finally {
      destroy();
    }
  }, 60000);

  it('3) executes cad.surface_get_cage (+ deviation map) and surface.subd_cage_edit (L0 & L1 Darboux + Undo + topology + guards) on WASM', async () => {
    const { transport, destroy } = await createWasmDirectTransport();
    try {
      await transport.call('workspace.load', {});
      const sfTx = compileTubeScript(
        "sf = ws.subd_primitive(kind='CurvedPatch', size_x=160.0, size_y=120.0, nx=4, ny=4, bulge=16.0, keep_open_shell=True, name='WasmCage')\n" +
        "ws.crease_edges(feature=sf, selection_mode='Boundary', crease_percent=80.0)\n",
        'W4T0_SUBD'
      );
      const cSf = await transport.call<{ committed: boolean; stateHashAfter: string }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: sfTx as unknown as Record<string, unknown>,
      });
      expect(cSf.result?.committed).toBe(true);
      const hashBase = cSf.result!.stateHashAfter;

      type CageRes = {
        ok: boolean; activeEditLevel: number; quadCount: number; vertexCount: number;
        vertices: number[][]; faces: number[][]; edgeCreases: number[][];
        pinnedVertices: number[]; faceRegions: number[];
        hasTargetScan?: boolean; vertexDeviationsMm?: number[]; deviationStats?: { rmsMm: number; maxMm: number };
      };
      const cageNoScan = (await transport.call<CageRes>('cad.surface_get_cage', { includeDeviationMap: true })).result!;
      expect(cageNoScan.ok).toBe(true);
      expect(cageNoScan.hasTargetScan).toBe(false);
      expect(cageNoScan.deviationStats!.rmsMm).toBe(0);
      expect(cageNoScan.deviationStats!.maxMm).toBe(0);

      const cage0 = (await transport.call<CageRes>('cad.surface_get_cage', {
        useActiveLod: true, includeDeviationMap: true, syntheticPreset: 'Cylindrical',
      })).result!;
      expect(cage0.ok).toBe(true);
      expect(cage0.hasTargetScan).toBe(true);
      expect(cage0.vertexCount).toBe(25);
      expect(cage0.quadCount).toBe(16);
      expect(cage0.edgeCreases.length).toBeGreaterThan(0);
      expect(cage0.vertexDeviationsMm?.length).toBe(25);
      expect(cage0.vertexDeviationsMm!.every((d) => Number.isFinite(d))).toBe(true);
      expect(Number.isFinite(cage0.deviationStats!.rmsMm)).toBe(true);

      // L0 MoveVertices + 1-step Undo stateHash restoration
      const z12Before = cage0.vertices[12]![2]!;
      const moveL0 = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('MoveL0', [
          domOp('surface.subd_cage_edit', 'MoveV12', {
            action: pv('String', 'MoveVertices'),
            vertexDeltasJson: pv('String', '[[12, 0.0, 0.0, 15.0]]'),
            useActiveLod: pv('Boolean', false),
          }),
        ]),
      });
      expect(moveL0.result?.committed).toBe(true);
      const cageAfterL0 = (await transport.call<CageRes>('cad.surface_get_cage', {})).result!;
      expect(Math.abs(cageAfterL0.vertices[12]![2]! - z12Before - 15.0)).toBeLessThan(1e-3);
      const undoL0 = await transport.call<{ undone: boolean; stateHash: string }>('workspace.undo', {});
      expect(undoL0.result?.undone).toBe(true);
      expect(undoL0.result?.stateHash).toBe(hashBase);

      // L1 Darboux MoveVertices + Undo
      const lodOn = await transport.call<{ committed: boolean; stateHashAfter: string }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('EnableL1', [
          domOp('surface.subd_multires_lod', 'L1', { action: pv('String', 'SetLevel'), level: pv('Integer', 1) }),
        ]),
      });
      expect(lodOn.result?.committed).toBe(true);
      const hashL1 = lodOn.result!.stateHashAfter;
      const cageL1 = (await transport.call<CageRes>('cad.surface_get_cage', { useActiveLod: true })).result!;
      expect(cageL1.activeEditLevel).toBe(1);
      expect(cageL1.vertexCount).toBe(81);
      const z40Before = cageL1.vertices[40]![2]!;

      const moveL1 = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('MoveL1', [
          domOp('surface.subd_cage_edit', 'MoveL1V40', {
            action: pv('String', 'MoveVertices'),
            vertexDeltasJson: pv('String', '[[40, 0.0, 0.0, 6.0]]'),
            useActiveLod: pv('Boolean', true),
          }),
        ]),
      });
      expect(moveL1.result?.committed).toBe(true);
      const cageL1After = (await transport.call<CageRes>('cad.surface_get_cage', { useActiveLod: true })).result!;
      expect(Math.abs(cageL1After.vertices[40]![2]! - z40Before - 6.0)).toBeLessThan(1e-3);
      const undoL1 = await transport.call<{ stateHash: string }>('workspace.undo', {});
      expect(undoL1.result?.stateHash).toBe(hashL1);
      await transport.call('workspace.undo', {}); // back to L0

      // Pin/Region/Extrude/Subdivide/Delete + negative guards
      const opsRes = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        skipVerify: true,
        transaction: makeTx('CageTopoOps', [
          domOp('surface.subd_cage_edit', 'Pin', { action: pv('String', 'PinVertices'), vertexIndices: pv('ObjectIdList', [0]) }),
          domOp('surface.subd_cage_edit', 'Reg', { action: pv('String', 'SetFaceRegion'), faceIndices: pv('ObjectIdList', [0]), regionId: pv('Integer', 2) }),
          domOp('surface.subd_cage_edit', 'Ext', { action: pv('String', 'ExtrudeFaces'), faceIndices: pv('ObjectIdList', [5]), extrudeDistanceMm: pv('LengthMm', 10.0) }),
          domOp('surface.subd_cage_edit', 'Sub', { action: pv('String', 'Subdivide'), faceIndices: pv('ObjectIdList', [0]) }),
          domOp('surface.subd_cage_edit', 'Del', { action: pv('String', 'DeleteFaces'), faceIndices: pv('ObjectIdList', [0]) }),
        ]),
      });
      expect(opsRes.error).toBeUndefined();
      expect(opsRes.result?.committed).toBe(true);

      const badCage = await transport.call('cad.surface_get_cage', { featureId: 999 });
      expect(badCage.error?.data?.errorCode).toBe('ERR_SURFACE_FEATURE_NOT_FOUND');
      const badVert = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: makeTx('BadVert', [
          domOp('surface.subd_cage_edit', 'OOB', {
            action: pv('String', 'MoveVertices'),
            vertexDeltasJson: pv('String', '[[9999, 1.0, 2.0, 3.0]]'),
          }),
        ]),
      });
      expect(badVert.error).toBeDefined();

      // Zero-height self-folding ExtrudeFaces must be rejected atomically
      const badExt = await transport.call('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable',
        transaction: makeTx('ZeroExt', [
          domOp('surface.subd_cage_edit', 'ZeroExt', {
            action: pv('String', 'ExtrudeFaces'),
            faceIndices: pv('ObjectIdList', [0]),
            extrudeDistanceMm: pv('LengthMm', 0.0),
            scaleFactor: pv('LengthMm', 1.0),
          }),
        ]),
      });
      expect(badExt.error).toBeDefined();

      // L2 Darboux + Wave 2 PowerShell clearing on DeleteFaces + Undo
      await transport.call('workspace.load', {});
      const l2Init = await transport.call<{ committed: boolean; stateHashAfter: string }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable', skipVerify: true,
        transaction: makeTx('L2Init', [
          domOp('surface.subd_primitive', 'L2P', {
            primitiveKind: pv('String', 'CurvedPatch'), sizeXMm: pv('LengthMm', 120), sizeYMm: pv('LengthMm', 100),
            nx: pv('Integer', 2), ny: pv('Integer', 2), bulgeMm: pv('LengthMm', 10), keepOpenShell: pv('Boolean', true),
          }),
          domOp('surface.subd_multires_lod', 'L2', { action: pv('String', 'SetLevel'), level: pv('Integer', 2) }),
        ]),
      });
      expect(l2Init.result?.committed).toBe(true);
      const cageL2a = (await transport.call<CageRes>('cad.surface_get_cage', { useActiveLod: true })).result!;
      expect(cageL2a.activeEditLevel).toBe(2);
      expect(cageL2a.quadCount).toBe(64);
      const moveL2 = await transport.call<{ committed: boolean }>('workspace.stage_or_commit', {
        stageMode: 'CommitUndoable', skipVerify: true,
        transaction: makeTx('MoveL2', [
          domOp('surface.subd_cage_edit', 'ML2', {
            action: pv('String', 'MoveVertices'), vertexDeltasJson: pv('String', '[[40, 0.0, 0.0, 5.0]]'), useActiveLod: pv('Boolean', true),
          }),
        ]),
      });
      expect(moveL2.result?.committed).toBe(true);
      const cageL2b = (await transport.call<CageRes>('cad.surface_get_cage', { useActiveLod: true })).result!;
      expect(Math.abs(cageL2b.vertices[40]![2]! - cageL2a.vertices[40]![2]! - 5.0)).toBeLessThan(1e-3);
      const undoL2 = await transport.call<{ stateHash: string }>('workspace.undo', {});
      expect(undoL2.result?.stateHash).toBe(l2Init.result!.stateHashAfter);
    } finally {
      destroy();
    }
  }, 60000);

  it('4) Hotfix Regression on real WASM: ExtrudeFaces 5x & Auto-Quad Wrap on raw binary STL', async () => {
    const { transport, pushBinaryStl, destroy } = await createWasmDirectTransport();
    try {
      type CageRes = { ok: boolean; quadCount: number; vertices: [number, number, number][] };
      const commit = (intent: string, op: Record<string, unknown>) =>
        transport.call<{ committed: boolean }>('workspace.stage_or_commit', { stageMode: 'CommitUndoable', skipVerify: true, transaction: makeTx(intent, [op]) });
      for (let rep = 0; rep < 5; rep++) {
        await transport.call('workspace.load', {});
        await commit('Plane', domOp('surface.subd_primitive', 'P', {
          primitiveKind: pv('String', 'Plane'), sizeXMm: pv('LengthMm', 100), sizeYMm: pv('LengthMm', 100),
          nx: pv('Integer', 2), ny: pv('Integer', 2), keepOpenShell: pv('Boolean', true),
        }));
        const ext = await commit('Ext', domOp('surface.subd_cage_edit', 'E', {
          action: pv('String', 'ExtrudeFaces'), faceIndices: pv('ObjectIdList', [0]),
          extrudeDistanceMm: pv('LengthMm', 10), scaleFactor: pv('LengthMm', 1.0),
        }));
        expect(ext.result?.committed).toBe(true);
        const cage = (await transport.call<CageRes>('cad.surface_get_cage', {})).result!;
        expect(Math.abs(Math.max(...cage.vertices.map((v) => v[2])) - 10.0)).toBeLessThan(1e-3);
      }

      await transport.call('workspace.load', {});
      const nu = 12, nv = 12, tris: number[][] = [];
      const pt = (i: number, j: number) => [(i / nu - 0.5) * 180, (j / nv - 0.5) * 140, 18 * Math.sin((Math.PI * i) / nu) * Math.sin((Math.PI * j) / nv)];
      for (let j = 0; j < nv; j++) for (let i = 0; i < nu; i++) {
        tris.push([...pt(i, j), ...pt(i + 1, j), ...pt(i + 1, j + 1)], [...pt(i, j), ...pt(i + 1, j + 1), ...pt(i, j + 1)]);
      }
      const stlBuf = new ArrayBuffer(84 + tris.length * 50), dv = new DataView(stlBuf);
      dv.setUint32(80, tris.length, true);
      tris.forEach((t, ti) => {
        const off = 84 + ti * 50;
        dv.setFloat32(off + 8, 1, true);
        for (let k = 0; k < 9; k++) dv.setFloat32(off + 12 + k * 4, t[k]!, true);
      });
      await pushBinaryStl(new Uint8Array(stlBuf), 'raw_dome.stl');
      const wrap = await commit('RawStlAutoQuad', domOp('surface.auto_quad_wrap', 'W', { targetFaces: pv('Integer', 64), pureQuad: pv('Boolean', true) }));
      expect(wrap.result?.committed).toBe(true);
      expect(((await transport.call<CageRes>('cad.surface_get_cage', {})).result?.quadCount) ?? 0).toBeGreaterThanOrEqual(8);
    } finally {
      destroy();
    }
  }, 60000);
});
