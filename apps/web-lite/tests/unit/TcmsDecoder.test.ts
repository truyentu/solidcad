// apps/web-lite/tests/unit/TcmsDecoder.test.ts
import { describe, expect, it } from 'vitest';
import { KernelTransportRouter, type IKernelTransport } from '../../src/protocol/IKernelTransport';
import {
  computeBrepDrawGroups,
  decodeTcexPacket,
  decodeTcmsPacket,
  TcmsFlags,
  unpackRgba8Uint32,
} from '../../src/protocol/TcmsDecoder';
import { WorkspaceStore } from '../../src/state/WorkspaceStore';

function align8(n: number): number {
  return (n + 7) & ~7;
}

function buildSyntheticTcmsWithBrepGpreAndSlod(includeSlod: boolean): ArrayBuffer {
  // Strings: 0="", 1="B1", 2="Bracket", 3="B1.F1", 4="B2", 5="Gusset", 6="B2.F1", 7="B1.E1"
  const strs = ['', 'B1', 'Bracket', 'B1.F1', 'B2', 'Gusset', 'B2.F1', 'B1.E1'];
  const enc = new TextEncoder();
  const encodedStrs = strs.map((s) => enc.encode(s));
  const utf8Total = encodedStrs.reduce((acc, u) => acc + u.byteLength, 0);
  const strnRawLen = 8 + (strs.length + 1) * 4 + utf8Total;
  const strnPadded = align8(strnRawLen);

  // BREP: 2 entities (B1, B2), 2 faceSlots, 4 shared vertices (quad = 2 tris for B1, 1 tri for B2 -> vertexCount=4 < 3*3=9!)
  const entCount = 2;
  const faceCount = 2;
  const vertCount = 5;
  const triCount = 3;
  const brepRawLen = 32 + entCount * 24 + faceCount * 24 + vertCount * 12 + vertCount * 12 + triCount * 12 + triCount * 4;
  const brepPadded = align8(brepRawLen);

  // BEDG: 1 edgeSlot, 1 segment
  const bedgRawLen = 16 + 1 * 40 + 1 * 24 + 1 * 4;
  const bedgPadded = align8(bedgRawLen);

  // GPRE: 16B header + sub-BREP (1 entity B1, 1 face, 3 verts, 1 tri) + sub-BEDG (0)
  const gBrepRaw = 32 + 1 * 24 + 1 * 24 + 3 * 12 + 3 * 12 + 1 * 12 + 1 * 4;
  const gBrepPadded = align8(gBrepRaw);
  const gBedgRaw = 16;
  const gpreRawLen = 16 + gBrepPadded + align8(gBedgRaw);
  const gprePadded = align8(gpreRawLen);

  // SLOD: 96B header + 3 verts + 1 tri
  const slodRawLen = 96 + 3 * 12 + 3 * 12 + 1 * 12;
  const slodPadded = align8(slodRawLen);

  const secCount = includeSlod ? 5 : 4;
  const dirEnd = align8(64 + secCount * 16);
  const strnOff = dirEnd;
  const brepOff = strnOff + strnPadded;
  const bedgOff = brepOff + brepPadded;
  const gpreOff = bedgOff + bedgPadded;
  const slodOff = gpreOff + gprePadded;
  const totalBytes = includeSlod ? slodOff + slodPadded : slodOff;

  const buf = new ArrayBuffer(totalBytes);
  const dv = new DataView(buf);
  const u8 = new Uint8Array(buf);

  // Header (64B)
  u8.set([0x54, 0x43, 0x4d, 0x53], 0); // "TCMS"
  dv.setUint16(4, 1, true);
  dv.setUint16(6, 0, true);
  const flags =
    TcmsFlags.HasBrep |
    TcmsFlags.HasBedg |
    TcmsFlags.HasGhost |
    (includeSlod ? TcmsFlags.HasSlod : 0);
  dv.setUint32(8, flags, true);
  dv.setUint32(12, secCount, true);
  dv.setBigUint64(16, BigInt(totalBytes), true);
  dv.setBigUint64(24, 42n, true);
  dv.setBigUint64(32, 0x123456789abcdef0n, true);
  dv.setFloat32(40, -50, true); dv.setFloat32(44, -50, true); dv.setFloat32(48, 0, true);
  dv.setFloat32(52, 50, true);  dv.setFloat32(56, 50, true);  dv.setFloat32(60, 40, true);

  const writeDir = (idx: number, fourCC: string, count: number, off: number, len: number) => {
    const d = 64 + idx * 16;
    for (let c = 0; c < 4; c++) dv.setUint8(d + c, fourCC.charCodeAt(c));
    dv.setUint32(d + 4, count, true);
    dv.setUint32(d + 8, off, true);
    dv.setUint32(d + 12, len, true);
  };
  writeDir(0, 'STRN', strs.length, strnOff, strnRawLen);
  writeDir(1, 'BREP', entCount, brepOff, brepRawLen);
  writeDir(2, 'BEDG', 1, bedgOff, bedgRawLen);
  writeDir(3, 'GPRE', 1, gpreOff, gpreRawLen);
  if (includeSlod) writeDir(4, 'SLOD', 1, slodOff, slodRawLen);

  // Write STRN
  dv.setUint32(strnOff, strs.length, true);
  dv.setUint32(strnOff + 4, utf8Total, true);
  let charCursor = 0;
  const poolBase = strnOff + 8 + (strs.length + 1) * 4;
  for (let i = 0; i < strs.length; i++) {
    dv.setUint32(strnOff + 8 + i * 4, charCursor, true);
    u8.set(encodedStrs[i]!, poolBase + charCursor);
    charCursor += encodedStrs[i]!.byteLength;
  }
  dv.setUint32(strnOff + 8 + strs.length * 4, charCursor, true);

  // Write BREP
  dv.setUint32(brepOff + 0, entCount, true);
  dv.setUint32(brepOff + 4, faceCount, true);
  dv.setUint32(brepOff + 8, vertCount, true);
  dv.setUint32(brepOff + 12, triCount, true);
  dv.setFloat32(brepOff + 16, 0.25, true);
  dv.setFloat32(brepOff + 20, 0.35, true);

  let bCur = brepOff + 32;
  // Entity 0: B1 (objectId=10, faceSlot 0..1)
  dv.setUint32(bCur + 0, 1, true); dv.setUint32(bCur + 4, 2, true); dv.setUint32(bCur + 8, 0, true);
  dv.setInt32(bCur + 12, 10, true); dv.setUint32(bCur + 16, 0, true); dv.setUint32(bCur + 20, 1, true);
  bCur += 24;
  // Entity 1: B2 (objectId=11, faceSlot 1..2)
  dv.setUint32(bCur + 0, 4, true); dv.setUint32(bCur + 4, 5, true); dv.setUint32(bCur + 8, 0, true);
  dv.setInt32(bCur + 12, 11, true); dv.setUint32(bCur + 16, 1, true); dv.setUint32(bCur + 20, 1, true);
  bCur += 24;

  // FaceSlot 0: B1.F1 (firstTri=0, triCount=2, color=0x60A5FAFF)
  dv.setUint32(bCur + 0, 3, true); dv.setUint32(bCur + 4, 0, true); dv.setUint16(bCur + 8, 0, true); dv.setUint16(bCur + 10, 0, true);
  dv.setUint32(bCur + 12, 0, true); dv.setUint32(bCur + 16, 2, true); dv.setUint32(bCur + 20, 0x60a5faff, true);
  bCur += 24;
  // FaceSlot 1: B2.F1 (firstTri=2, triCount=1, color=0xEF4444FF)
  dv.setUint32(bCur + 0, 6, true); dv.setUint32(bCur + 4, 1, true); dv.setUint16(bCur + 8, 0, true); dv.setUint16(bCur + 10, 0, true);
  dv.setUint32(bCur + 12, 2, true); dv.setUint32(bCur + 16, 1, true); dv.setUint32(bCur + 20, 0xef4444ff, true);
  bCur += 24;

  // Positions (5 verts) & Normals (5 verts)
  bCur += vertCount * 12;
  for (let v = 0; v < vertCount; v++) {
    dv.setFloat32(bCur + v * 12 + 8, 1.0, true);
  }
  bCur += vertCount * 12;
  // Indices (3 tris = 9 uint32s sharing vertices 0..4!)
  const triIdx = [0, 1, 2, 0, 2, 3, 2, 3, 4];
  for (let k = 0; k < triIdx.length; k++) dv.setUint32(bCur + k * 4, triIdx[k]!, true);
  bCur += triCount * 12;
  // triToFaceSlot
  dv.setUint32(bCur + 0, 0, true);
  dv.setUint32(bCur + 4, 0, true);
  dv.setUint32(bCur + 8, 1, true);

  // Write BEDG
  dv.setUint32(bedgOff + 0, 1, true);
  dv.setUint32(bedgOff + 4, 1, true);
  const esOff = bedgOff + 16;
  dv.setUint32(esOff + 0, 7, true);
  dv.setUint32(esOff + 16, 1, true);
  dv.setFloat32(esOff + 20, 25.0, true);

  // Write GPRE (section-relative offsets: relBrep=16, relBedg=16+gBrepPadded)
  dv.setUint32(gpreOff + 0, 16, true);
  dv.setUint32(gpreOff + 4, gBrepRaw, true);
  dv.setUint32(gpreOff + 8, 16 + gBrepPadded, true);
  dv.setUint32(gpreOff + 12, gBedgRaw, true);

  const gb = gpreOff + 16;
  dv.setUint32(gb + 0, 1, true); dv.setUint32(gb + 4, 1, true); dv.setUint32(gb + 8, 3, true); dv.setUint32(gb + 12, 1, true);
  // Ghost Entity B1 (objectId=10 -> supersedes B1 in BREP!)
  dv.setUint32(gb + 32 + 0, 1, true); dv.setInt32(gb + 32 + 12, 10, true); dv.setUint32(gb + 32 + 20, 1, true);
  // Ghost FaceSlot 0
  dv.setUint32(gb + 56 + 0, 3, true); dv.setUint32(gb + 56 + 16, 1, true); dv.setUint32(gb + 56 + 20, 0x38bdf899, true);
  const gIdxOff = gb + 32 + 24 + 24 + 36 + 36;
  dv.setUint32(gIdxOff + 0, 0, true); dv.setUint32(gIdxOff + 4, 1, true); dv.setUint32(gIdxOff + 8, 2, true);

  if (includeSlod) {
    dv.setBigUint64(slodOff + 0, 50000n, true);
    dv.setBigUint64(slodOff + 8, 0xcafe0123n, true);
    dv.setUint32(slodOff + 16, 3, true);
    dv.setUint32(slodOff + 20, 1, true);
    // Identity 4x4 matrix at +32
    dv.setFloat32(slodOff + 32 + 0, 1, true);
    dv.setFloat32(slodOff + 32 + 20, 1, true);
    dv.setFloat32(slodOff + 32 + 40, 1, true);
    dv.setFloat32(slodOff + 32 + 60, 1, true);
    const sIdxOff = slodOff + 96 + 36 + 36;
    dv.setUint32(sIdxOff + 0, 0, true); dv.setUint32(sIdxOff + 4, 1, true); dv.setUint32(sIdxOff + 8, 2, true);
  }

  return buf;
}

describe('W2-T1: TCMS v1 & TCEX v1 Zero-Copy Decoder & 5 Wire-Format Invariants', () => {
  it('maintains strict zero-copy ArrayBuffer identity across BREP, BEDG, GPRE & SLOD', () => {
    const packetBuffer = buildSyntheticTcmsWithBrepGpreAndSlod(true);
    const pkt = decodeTcmsPacket(packetBuffer);

    expect(pkt.brep).not.toBeNull();
    expect(pkt.bedg).not.toBeNull();
    expect(pkt.gpre).not.toBeNull();
    expect(pkt.slod).not.toBeNull();

    // Zero-Copy identity: typed array views share exact underlying ArrayBuffer!
    expect(pkt.brep!.positions.buffer).toBe(packetBuffer);
    expect(pkt.brep!.normals.buffer).toBe(packetBuffer);
    expect(pkt.brep!.indices.buffer).toBe(packetBuffer);
    expect(pkt.brep!.triToFaceSlot.buffer).toBe(packetBuffer);
    expect(pkt.bedg!.segmentPositions.buffer).toBe(packetBuffer);
    expect(pkt.gpre!.brep.positions.buffer).toBe(packetBuffer);
    expect(pkt.slod!.positions.buffer).toBe(packetBuffer);
  });

  it('unpacks Little-Endian 0x60A5FAFF accurately and indexes vertexColorsRgb by vi = indices[k] (Trap #1)', () => {
    const [r, g, b, a] = unpackRgba8Uint32(0x60a5faff);
    expect(r).toBeCloseTo(96 / 255, 6);
    expect(g).toBeCloseTo(165 / 255, 6);
    expect(b).toBeCloseTo(250 / 255, 6);
    expect(a).toBeCloseTo(1.0, 6);

    const pkt = decodeTcmsPacket(buildSyntheticTcmsWithBrepGpreAndSlod(false));
    const brep = pkt.brep!;
    expect(brep.vertexCount).toBe(5);
    expect(brep.triangleCount * 3).toBe(9);
    expect(brep.vertexColorsRgb.length).toBe(5 * 3);
    // Vertex 0 belongs only to Face 0 (0x60A5FAFF)
    expect(brep.vertexColorsRgb[0]).toBeCloseTo(96 / 255, 6);
    expect(brep.vertexColorsRgb[1]).toBeCloseTo(165 / 255, 6);
    expect(brep.vertexColorsRgb[2]).toBeCloseTo(250 / 255, 6);
    // Vertex 4 belongs to Face 1 (0xEF4444FF)
    expect(brep.vertexColorsRgb[4 * 3]).toBeCloseTo(239 / 255, 6);
  });

  it('resolves section-relative GPRE offsets (Trap #2) and computes 2-material draw groups (Trap #4)', () => {
    const pkt = decodeTcmsPacket(buildSyntheticTcmsWithBrepGpreAndSlod(false));
    const groups = computeBrepDrawGroups(pkt.brep!, pkt.gpre, new Set());
    expect(groups).toHaveLength(2);
    // B1 (objectId=10) is superseded by GPRE -> materialIndex 1 (ghostSupersededMat)
    expect(groups[0]).toMatchObject({ handle: 'B1', startIndex: 0, indexCount: 6, materialIndex: 1 });
    // B2 (objectId=11) is untouched -> materialIndex 0 (opaqueCadMat)
    expect(groups[1]).toMatchObject({ handle: 'B2', startIndex: 6, indexCount: 3, materialIndex: 0 });
  });

  it('retains SLOD across CAD-only TCMS packets until explicitly cleared (Trap #3)', () => {
    const dummyTransport: IKernelTransport = {
      kind: 'wasm-worker',
      isConnected: true,
      call: async () => ({ id: 1 }),
      callConflatedDrag: async () => null,
      streamStlFile: async () => ({ id: 1 }),
      dispose: async () => {},
    };
    const store = new WorkspaceStore(new KernelTransportRouter(dummyTransport));

    store.ingestTcmsBuffer(buildSyntheticTcmsWithBrepGpreAndSlod(true), false);
    expect(store.retainedSlod.value).not.toBeNull();
    expect(store.retainedSlod.value?.sourceTriangleCount).toBe(50000);

    // CAD-only update (HasSlod == 0) MUST retain previous SLOD!
    store.ingestTcmsBuffer(buildSyntheticTcmsWithBrepGpreAndSlod(false), false);
    expect(store.retainedSlod.value).not.toBeNull();
    expect(store.retainedSlod.value?.sourceTriangleCount).toBe(50000);

    // Explicit clearSlodIfAbsent = true clears retained SLOD
    store.ingestTcmsBuffer(buildSyntheticTcmsWithBrepGpreAndSlod(false), true);
    expect(store.retainedSlod.value).toBeNull();
  });

  it('rejects corrupt TCMS & TCEX packets cleanly with deterministic error codes', () => {
    // 1. Truncated < 64B
    expect(() => decodeTcmsPacket(new ArrayBuffer(32))).toThrow(/ERR_TCMS_HEADER_TOO_SHORT/);

    // 2. Bad magic
    const badMagic = buildSyntheticTcmsWithBrepGpreAndSlod(false);
    new Uint8Array(badMagic).set([0x58, 0x58, 0x58, 0x58], 0);
    expect(() => decodeTcmsPacket(badMagic)).toThrow(/ERR_TCMS_BAD_MAGIC/);

    // 3. Unaligned section offset (not multiple of 8)
    const unaligned = buildSyntheticTcmsWithBrepGpreAndSlod(false);
    new DataView(unaligned).setUint32(64 + 8, 131, true);
    expect(() => decodeTcmsPacket(unaligned)).toThrow(/ERR_TCMS_UNALIGNED_SECTION/);

    // 4. Out-of-bounds section byteLength
    const oob = buildSyntheticTcmsWithBrepGpreAndSlod(false);
    new DataView(oob).setUint32(64 + 12, 9999999, true);
    expect(() => decodeTcmsPacket(oob)).toThrow(/ERR_TCMS_OUT_OF_BOUNDS/);

    // 5. Corrupt TCEX magic
    const badTcex = new ArrayBuffer(24);
    expect(() => decodeTcexPacket(badTcex)).toThrow(/ERR_TCEX_BAD_MAGIC/);
  });
});
