// apps/web-lite/src/protocol/TcmsDecoder.ts
// Zero-Copy TCMS v1 Binary Packet Decoder handling all 5 Wire-Format Invariants (SPEC-WEB-P2-v1.0 §1.3) (<= 450 lines).

import type { Vec3Tuple } from './KernelTypes';
import {
  unpackRgba8Uint32,
  type DecodedBedgBlock,
  type DecodedBrepBlock,
  type DecodedDatmBlock,
  type DecodedDatumAxisRecord,
  type DecodedDatumPointRecord,
  type DecodedEdgeSlot,
  type DecodedEntityRecord,
  type DecodedFaceSlot,
  type DecodedGpreBlock,
  type DecodedPlaneRecord,
  type DecodedSk2dBlock,
  type DecodedSketchEntityRecord,
  type DecodedSketchHeader,
  type DecodedSketchPointRecord,
  type DecodedSketchProfileRecord,
  type DecodedSlodBlock,
  type DecodedTcmsPacket,
} from './TcmsSectionTypes';

export * from './TcmsSectionTypes';

const utf8Decoder = new TextDecoder('utf-8');

function assertBounds(bufLen: number, byteOffset: number, byteLength: number, label: string): void {
  if (byteOffset < 0 || byteLength < 0 || byteOffset + byteLength > bufLen) {
    throw new Error(`ERR_TCMS_OUT_OF_BOUNDS: ${label} [${byteOffset}..${byteOffset + byteLength}) exceeds ${bufLen}`);
  }
}

function readF32Vec3(dv: DataView, off: number): Vec3Tuple {
  return [dv.getFloat32(off, true), dv.getFloat32(off + 4, true), dv.getFloat32(off + 8, true)];
}

function decodeBrepSubblock(
  buf: ArrayBuffer,
  dv: DataView,
  baseOff: number,
  byteLen: number,
  strings: readonly string[]
): DecodedBrepBlock {
  assertBounds(buf.byteLength, baseOff, byteLen, 'BREP');
  if (byteLen < 32) throw new Error('ERR_TCMS_TRUNCATED_BREP');

  const entityCount = dv.getUint32(baseOff + 0, true);
  const faceSlotCount = dv.getUint32(baseOff + 4, true);
  const vertexCount = dv.getUint32(baseOff + 8, true);
  const triangleCount = dv.getUint32(baseOff + 12, true);
  const linearDeflectionMm = dv.getFloat32(baseOff + 16, true);
  const angularDeflectionRad = dv.getFloat32(baseOff + 20, true);

  let cur = baseOff + 32;
  const entBytes = entityCount * 24;
  const faceBytes = faceSlotCount * 24;
  const posBytes = vertexCount * 3 * 4;
  const nrmBytes = vertexCount * 3 * 4;
  const idxBytes = triangleCount * 3 * 4;
  const mapBytes = triangleCount * 4;
  assertBounds(buf.byteLength, baseOff, 32 + entBytes + faceBytes + posBytes + nrmBytes + idxBytes + mapBytes, 'BREP arrays');

  const entities: DecodedEntityRecord[] = [];
  for (let i = 0; i < entityCount; i++, cur += 24) {
    const hId = dv.getUint32(cur + 0, true);
    const nId = dv.getUint32(cur + 4, true);
    const flags = dv.getUint32(cur + 8, true);
    entities.push({
      handle: strings[hId] ?? '',
      name: strings[nId] ?? '',
      entityFlags: flags,
      isTubeMember: (flags & 1) !== 0,
      isSheetMetal: (flags & 16) !== 0,
      isSurfaceSubD: (flags & 32) !== 0,
      isSurfaceShell: (flags & 64) !== 0,
      hasClampViolation: (flags & 2) !== 0,
      isGhost: (flags & 4) !== 0,
      isCutGhost: (flags & 8) !== 0,
      objectId: dv.getInt32(cur + 12, true),
      firstFaceSlot: dv.getUint32(cur + 16, true),
      faceSlotCount: dv.getUint32(cur + 20, true),
    });
  }

  const faceSlots: DecodedFaceSlot[] = [];
  for (let i = 0; i < faceSlotCount; i++, cur += 24) {
    const hId = dv.getUint32(cur + 0, true);
    const rgba = dv.getUint32(cur + 20, true);
    faceSlots.push({
      handle: strings[hId] ?? '',
      entityIndex: dv.getUint32(cur + 4, true),
      surfTypeEnum: dv.getUint16(cur + 8, true),
      topoRoleEnum: dv.getUint16(cur + 10, true),
      firstTriangle: dv.getUint32(cur + 12, true),
      triangleCount: dv.getUint32(cur + 16, true),
      rgba8Color: rgba,
      colorRgba: unpackRgba8Uint32(rgba),
    });
  }

  const positions = new Float32Array(buf, cur, vertexCount * 3);
  cur += posBytes;
  const normals = new Float32Array(buf, cur, vertexCount * 3);
  cur += nrmBytes;
  const indices = new Uint32Array(buf, cur, triangleCount * 3);
  cur += idxBytes;
  const triToFaceSlot = new Uint32Array(buf, cur, triangleCount);

  // Trap #1: Write vertex colors by actual vertex index vi = indices[k], NEVER k * 3!
  const vertexColorsRgb = new Float32Array(vertexCount * 3);
  for (const fs of faceSlots) {
    const [r, g, b] = fs.colorRgba;
    const startIdx = fs.firstTriangle * 3;
    const endIdx = (fs.firstTriangle + fs.triangleCount) * 3;
    if (endIdx > indices.length) throw new Error(`ERR_TCMS_BAD_FACE_SPAN: Face '${fs.handle}'`);
    for (let k = startIdx; k < endIdx; k++) {
      const vi = indices[k]!;
      if (vi >= vertexCount) throw new Error(`ERR_TCMS_VERTEX_INDEX_OOB: vi=${vi} >= ${vertexCount}`);
      const cOff = vi * 3;
      vertexColorsRgb[cOff] = r;
      vertexColorsRgb[cOff + 1] = g;
      vertexColorsRgb[cOff + 2] = b;
    }
  }

  return {
    entityCount,
    faceSlotCount,
    vertexCount,
    triangleCount,
    linearDeflectionMm,
    angularDeflectionRad,
    entities,
    faceSlots,
    positions,
    normals,
    indices,
    triToFaceSlot,
    vertexColorsRgb,
  };
}

function decodeBedgSubblock(
  buf: ArrayBuffer,
  dv: DataView,
  baseOff: number,
  byteLen: number,
  strings: readonly string[]
): DecodedBedgBlock {
  assertBounds(buf.byteLength, baseOff, byteLen, 'BEDG');
  if (byteLen < 16) throw new Error('ERR_TCMS_TRUNCATED_BEDG');
  const edgeSlotCount = dv.getUint32(baseOff + 0, true);
  const segmentCount = dv.getUint32(baseOff + 4, true);

  let cur = baseOff + 16;
  const slotBytes = edgeSlotCount * 40;
  const segPosBytes = segmentCount * 6 * 4;
  const mapBytes = segmentCount * 4;
  assertBounds(buf.byteLength, baseOff, 16 + slotBytes + segPosBytes + mapBytes, 'BEDG arrays');

  const edgeSlots: DecodedEdgeSlot[] = [];
  for (let i = 0; i < edgeSlotCount; i++, cur += 40) {
    const eFlags = dv.getUint32(cur + 36, true);
    edgeSlots.push({
      handle: strings[dv.getUint32(cur + 0, true)] ?? '',
      entityIndex: dv.getUint32(cur + 4, true),
      curveTypeEnum: dv.getUint16(cur + 8, true),
      convexityEnum: dv.getUint16(cur + 10, true),
      firstSegment: dv.getUint32(cur + 12, true),
      segmentCount: dv.getUint32(cur + 16, true),
      lengthMm: dv.getFloat32(cur + 20, true),
      radiusMm: dv.getFloat32(cur + 24, true),
      adjFaceSlot0: dv.getUint32(cur + 28, true),
      adjFaceSlot1: dv.getUint32(cur + 32, true),
      edgeFlags: eFlags,
      isClosed: (eFlags & 1) !== 0,
      isSheetBendUp: (eFlags & 2) !== 0,
      isSheetBendDown: (eFlags & 4) !== 0,
      isSheetEtch: (eFlags & 8) !== 0,
      isSurfaceCrease: (eFlags & 16) !== 0,
      isSurfaceKeepOut: (eFlags & 32) !== 0,
      isSurfaceHeatmap: (eFlags & 64) !== 0,
      isSurface3DCurve: (eFlags & 128) !== 0,
    });
  }

  const segmentPositions = new Float32Array(buf, cur, segmentCount * 6);
  cur += segPosBytes;
  const segToEdgeSlot = new Uint32Array(buf, cur, segmentCount);
  return { edgeSlotCount, segmentCount, edgeSlots, segmentPositions, segToEdgeSlot };
}

export function decodeTcmsPacket(buf: ArrayBuffer): DecodedTcmsPacket {
  if (buf.byteLength < 64) throw new Error(`ERR_TCMS_HEADER_TOO_SHORT: ${buf.byteLength} < 64`);
  const dv = new DataView(buf);
  const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
  if (magic !== 'TCMS') throw new Error(`ERR_TCMS_BAD_MAGIC: Expected 'TCMS', got '${magic}'`);

  const versionMajor = dv.getUint16(4, true);
  const versionMinor = dv.getUint16(6, true);
  if (versionMajor !== 1) throw new Error(`ERR_TCMS_UNSUPPORTED_VERSION: ${versionMajor}.${versionMinor}`);

  const flags = dv.getUint32(8, true);
  const sectionCount = dv.getUint32(12, true);
  const totalByteLength = Number(dv.getBigUint64(16, true));
  const rpcRequestId = Number(dv.getBigUint64(24, true));
  const workspaceStateHash64Hex = dv.getBigUint64(32, true).toString(16).padStart(16, '0');
  const sceneBBoxMinMm = readF32Vec3(dv, 40);
  const sceneBBoxMaxMm = readF32Vec3(dv, 52);
  const hasValidSceneBounds =
    Number.isFinite(sceneBBoxMinMm[0]) && Number.isFinite(sceneBBoxMaxMm[0]) && sceneBBoxMinMm[0] <= sceneBBoxMaxMm[0];

  if (sectionCount > 32 || totalByteLength > buf.byteLength || 64 + sectionCount * 16 > buf.byteLength) {
    throw new Error('ERR_TCMS_CORRUPT_DIRECTORY');
  }

  const dir: { fourCC: string; itemCount: number; byteOffset: number; byteLength: number }[] = [];
  for (let i = 0; i < sectionCount; i++) {
    const dOff = 64 + i * 16;
    const fourCC = String.fromCharCode(dv.getUint8(dOff), dv.getUint8(dOff + 1), dv.getUint8(dOff + 2), dv.getUint8(dOff + 3));
    const itemCount = dv.getUint32(dOff + 4, true);
    const byteOffset = dv.getUint32(dOff + 8, true);
    const byteLength = dv.getUint32(dOff + 12, true);
    if ((byteOffset & 7) !== 0) throw new Error(`ERR_TCMS_UNALIGNED_SECTION: '${fourCC}' @ ${byteOffset}`);
    assertBounds(buf.byteLength, byteOffset, byteLength, fourCC);
    dir.push({ fourCC, itemCount, byteOffset, byteLength });
  }

  let strings: string[] = [''];
  const strnSec = dir.find((s) => s.fourCC === 'STRN');
  if (strnSec && strnSec.byteLength >= 8) {
    const strCount = dv.getUint32(strnSec.byteOffset, true);
    const utf8Total = dv.getUint32(strnSec.byteOffset + 4, true);
    const offTableStart = strnSec.byteOffset + 8;
    const charPoolStart = offTableStart + (strCount + 1) * 4;
    assertBounds(buf.byteLength, strnSec.byteOffset, 8 + (strCount + 1) * 4 + utf8Total, 'STRN');
    strings = new Array<string>(strCount);
    for (let i = 0; i < strCount; i++) {
      const s0 = dv.getUint32(offTableStart + i * 4, true);
      const s1 = dv.getUint32(offTableStart + (i + 1) * 4, true);
      if (s1 < s0 || s1 > utf8Total) throw new Error('ERR_TCMS_CORRUPT_STRN');
      strings[i] = s1 > s0 ? utf8Decoder.decode(new Uint8Array(buf, charPoolStart + s0, s1 - s0)) : '';
    }
  }

  let brep: DecodedBrepBlock | null = null;
  let bedg: DecodedBedgBlock | null = null;
  let gpre: DecodedGpreBlock | null = null;
  let sk2d: DecodedSk2dBlock | null = null;
  let datm: DecodedDatmBlock | null = null;
  let slod: DecodedSlodBlock | null = null;

  for (const sec of dir) {
    if (sec.fourCC === 'BREP') {
      brep = decodeBrepSubblock(buf, dv, sec.byteOffset, sec.byteLength, strings);
    } else if (sec.fourCC === 'BEDG') {
      bedg = decodeBedgSubblock(buf, dv, sec.byteOffset, sec.byteLength, strings);
    } else if (sec.fourCC === 'GPRE') {
      if (sec.byteLength < 16) throw new Error('ERR_TCMS_TRUNCATED_GPRE');
      const absBrepOff = sec.byteOffset + dv.getUint32(sec.byteOffset + 0, true);
      const brepLen = dv.getUint32(sec.byteOffset + 4, true);
      const absBedgOff = sec.byteOffset + dv.getUint32(sec.byteOffset + 8, true);
      const bedgLen = dv.getUint32(sec.byteOffset + 12, true);
      if ((absBrepOff & 7) !== 0 || (absBedgOff & 7) !== 0) throw new Error('ERR_TCMS_UNALIGNED_GPRE_SUBBLOCK');
      gpre = {
        brep: decodeBrepSubblock(buf, dv, absBrepOff, brepLen, strings),
        bedg: decodeBedgSubblock(buf, dv, absBedgOff, bedgLen, strings),
      };
    } else if (sec.fourCC === 'SK2D') {
      if (sec.byteLength < 32) throw new Error('ERR_TCMS_TRUNCATED_SK2D');
      const sketchCount = dv.getUint32(sec.byteOffset + 0, true);
      const entityRecordCount = dv.getUint32(sec.byteOffset + 4, true);
      const segmentCount = dv.getUint32(sec.byteOffset + 8, true);
      const pointRecordCount = dv.getUint32(sec.byteOffset + 12, true);
      const profileCount = dv.getUint32(sec.byteOffset + 16, true);
      const profileVertexCount = dv.getUint32(sec.byteOffset + 20, true);
      const profileTriCount = dv.getUint32(sec.byteOffset + 24, true);

      let cur = sec.byteOffset + 32;
      const sketches: DecodedSketchHeader[] = [];
      for (let i = 0; i < sketchCount; i++, cur += 64) {
        const sFlags = dv.getUint32(cur + 12, true);
        sketches.push({
          sketchId: dv.getInt32(cur + 0, true),
          name: strings[dv.getUint32(cur + 4, true)] ?? '',
          dof: dv.getInt32(cur + 8, true),
          statusFlags: sFlags,
          isVisibleUnconsumed: (sFlags & 1) !== 0,
          isConsumed: (sFlags & 2) !== 0,
          hasConflict: (sFlags & 4) !== 0,
          origin: readF32Vec3(dv, cur + 16),
          normal: readF32Vec3(dv, cur + 28),
          uAxis: readF32Vec3(dv, cur + 40),
          vAxis: readF32Vec3(dv, cur + 52),
        });
      }
      const entities: DecodedSketchEntityRecord[] = [];
      for (let i = 0; i < entityRecordCount; i++, cur += 24) {
        const eFlags = dv.getUint16(cur + 10, true);
        const rgba = dv.getUint32(cur + 20, true);
        entities.push({
          sketchId: dv.getInt32(cur + 0, true),
          entityId: dv.getInt32(cur + 4, true),
          kind: dv.getUint16(cur + 8, true),
          flags: eFlags,
          isConstruction: (eFlags & 1) !== 0,
          hasConflict: (eFlags & 2) !== 0,
          isFullyDefined: (eFlags & 4) !== 0,
          firstSegment: dv.getUint32(cur + 12, true),
          segmentCount: dv.getUint32(cur + 16, true),
          rgba8Color: rgba,
          colorRgba: unpackRgba8Uint32(rgba),
        });
      }
      const segmentPositions = new Float32Array(buf, cur, segmentCount * 6);
      cur += segmentCount * 24;
      const points: DecodedSketchPointRecord[] = [];
      for (let i = 0; i < pointRecordCount; i++, cur += 20) {
        points.push({ sketchId: dv.getInt32(cur + 0, true), pointEntityId: dv.getInt32(cur + 4, true), worldPos: readF32Vec3(dv, cur + 8) });
      }
      const profiles: DecodedSketchProfileRecord[] = [];
      for (let i = 0; i < profileCount; i++, cur += 16) {
        profiles.push({
          sketchId: dv.getInt32(cur + 0, true),
          profileIndex: dv.getInt32(cur + 4, true),
          firstTri: dv.getUint32(cur + 8, true),
          triCount: dv.getUint32(cur + 12, true),
        });
      }
      const profileVertices = new Float32Array(buf, cur, profileVertexCount * 3);
      cur += profileVertexCount * 12;
      const profileIndices = new Uint32Array(buf, cur, profileTriCount * 3);
      sk2d = { sketches, entities, segmentPositions, points, profiles, profileVertices, profileIndices };
    } else if (sec.fourCC === 'DATM') {
      if (sec.byteLength < 20) throw new Error('ERR_TCMS_TRUNCATED_DATM');
      const planeCount = dv.getUint32(sec.byteOffset + 0, true);
      const dpCount = dv.getUint32(sec.byteOffset + 4, true);
      const daCount = dv.getUint32(sec.byteOffset + 8, true);
      const liveSectionLoopCount = dv.getUint32(sec.byteOffset + 12, true);
      const liveSegCount = dv.getUint32(sec.byteOffset + 16, true);
      let cur = sec.byteOffset + 20;

      const planes: DecodedPlaneRecord[] = [];
      for (let i = 0; i < planeCount; i++, cur += 64) {
        const pFlags = dv.getUint32(cur + 8, true);
        planes.push({
          planeId: dv.getInt32(cur + 0, true),
          name: strings[dv.getUint32(cur + 4, true)] ?? '',
          isVisible: (pFlags & 1) !== 0,
          isDefault: (pFlags & 2) !== 0,
          halfExtentMm: dv.getFloat32(cur + 12, true),
          origin: readF32Vec3(dv, cur + 16),
          normal: readF32Vec3(dv, cur + 28),
          uAxis: readF32Vec3(dv, cur + 40),
          vAxis: readF32Vec3(dv, cur + 52),
        });
      }
      const datumPoints: DecodedDatumPointRecord[] = [];
      for (let i = 0; i < dpCount; i++, cur += 20) {
        datumPoints.push({ name: strings[dv.getUint32(cur + 0, true)] ?? '', visible: dv.getUint32(cur + 4, true) !== 0, pos: readF32Vec3(dv, cur + 8) });
      }
      const datumAxes: DecodedDatumAxisRecord[] = [];
      for (let i = 0; i < daCount; i++, cur += 32) {
        datumAxes.push({
          name: strings[dv.getUint32(cur + 0, true)] ?? '',
          visible: dv.getUint32(cur + 4, true) !== 0,
          p1: readF32Vec3(dv, cur + 8),
          p2: readF32Vec3(dv, cur + 20),
        });
      }
      const liveSectionSegments = new Float32Array(buf, cur, liveSegCount * 6);
      datm = { planes, datumPoints, datumAxes, liveSectionLoopCount, liveSectionSegments };
    } else if (sec.fourCC === 'SLOD') {
      if (sec.byteLength < 96) throw new Error('ERR_TCMS_TRUNCATED_SLOD');
      const sourceTriangleCount = Number(dv.getBigUint64(sec.byteOffset + 0, true));
      const contentDigest64Hex = dv.getBigUint64(sec.byteOffset + 8, true).toString(16).padStart(16, '0');
      const lodVertexCount = dv.getUint32(sec.byteOffset + 16, true);
      const lodTriangleCount = dv.getUint32(sec.byteOffset + 20, true);
      const cellSizeMm = dv.getFloat32(sec.byteOffset + 24, true);
      const wasDecimated = dv.getUint32(sec.byteOffset + 28, true) !== 0;
      const scanTransformColMajor4x4 = new Float32Array(buf, sec.byteOffset + 32, 16);

      let cur = sec.byteOffset + 96;
      const positions = new Float32Array(buf, cur, lodVertexCount * 3);
      cur += lodVertexCount * 12;
      const normals = new Float32Array(buf, cur, lodVertexCount * 3);
      cur += lodVertexCount * 12;
      const indices = new Uint32Array(buf, cur, lodTriangleCount * 3);
      slod = {
        sourceTriangleCount,
        contentDigest64Hex,
        lodVertexCount,
        lodTriangleCount,
        cellSizeMm,
        wasDecimated,
        scanTransformColMajor4x4,
        positions,
        normals,
        indices,
      };
    }
  }

  return {
    versionMajor,
    versionMinor,
    flags,
    sectionFourCCs: dir.map((d) => d.fourCC),
    rpcRequestId,
    workspaceStateHash64Hex,
    hasValidSceneBounds,
    sceneBBoxMinMm,
    sceneBBoxMaxMm,
    strings,
    brep,
    bedg,
    gpre,
    sk2d,
    datm,
    slod,
  };
}
