// apps/web-lite/src/protocol/TcmsSectionTypes.ts
// TCMS v1 Decoded Section Interfaces, Color Unpacking, Multi-Material Group Builder & TCEX Decoder (<= 450 lines).

import type { Vec3Tuple } from './KernelTypes';

export const TcmsFlags = {
  HasBrep: 1 << 0,
  HasBedg: 1 << 1,
  HasGhost: 1 << 2,
  HasSk2d: 1 << 3,
  HasDatm: 1 << 4,
  HasSlod: 1 << 5,
  HasClampViolation: 1 << 6,
} as const;

export interface DecodedEntityRecord {
  readonly handle: string;
  readonly name: string;
  readonly entityFlags: number;
  readonly isTubeMember: boolean;
  readonly isSheetMetal?: boolean;
  readonly isSurfaceSubD?: boolean;
  readonly isSurfaceShell?: boolean;
  readonly hasClampViolation: boolean;
  readonly isGhost: boolean;
  readonly isCutGhost: boolean;
  readonly objectId: number;
  readonly firstFaceSlot: number;
  readonly faceSlotCount: number;
}

export interface DecodedFaceSlot {
  readonly handle: string;
  readonly entityIndex: number;
  readonly surfTypeEnum: number;
  readonly topoRoleEnum: number;
  readonly firstTriangle: number;
  readonly triangleCount: number;
  readonly rgba8Color: number;
  readonly colorRgba: readonly [number, number, number, number];
}

export interface DecodedBrepBlock {
  readonly entityCount: number;
  readonly faceSlotCount: number;
  readonly vertexCount: number;
  readonly triangleCount: number;
  readonly linearDeflectionMm: number;
  readonly angularDeflectionRad: number;
  readonly entities: readonly DecodedEntityRecord[];
  readonly faceSlots: readonly DecodedFaceSlot[];
  readonly positions: Float32Array;
  readonly normals: Float32Array;
  readonly indices: Uint32Array;
  readonly triToFaceSlot: Uint32Array;
  readonly vertexColorsRgb: Float32Array;
}

export interface DecodedEdgeSlot {
  readonly handle: string;
  readonly entityIndex: number;
  readonly curveTypeEnum: number;
  readonly convexityEnum: number;
  readonly firstSegment: number;
  readonly segmentCount: number;
  readonly lengthMm: number;
  readonly radiusMm: number;
  readonly adjFaceSlot0: number;
  readonly adjFaceSlot1: number;
  readonly edgeFlags?: number;
  readonly isClosed: boolean;
  readonly isSheetBendUp?: boolean;
  readonly isSheetBendDown?: boolean;
  readonly isSheetEtch?: boolean;
  readonly isSurfaceCrease?: boolean;
  readonly isSurfaceKeepOut?: boolean;
  readonly isSurfaceHeatmap?: boolean;
  readonly isSurface3DCurve?: boolean;
}

export interface DecodedBedgBlock {
  readonly edgeSlotCount: number;
  readonly segmentCount: number;
  readonly edgeSlots: readonly DecodedEdgeSlot[];
  readonly segmentPositions: Float32Array;
  readonly segToEdgeSlot: Uint32Array;
}

export interface DecodedGpreBlock {
  readonly brep: DecodedBrepBlock;
  readonly bedg: DecodedBedgBlock;
}

export interface DecodedSketchHeader {
  readonly sketchId: number;
  readonly name: string;
  readonly dof: number;
  readonly statusFlags: number;
  readonly isVisibleUnconsumed: boolean;
  readonly isConsumed: boolean;
  readonly hasConflict: boolean;
  readonly origin: Vec3Tuple;
  readonly normal: Vec3Tuple;
  readonly uAxis: Vec3Tuple;
  readonly vAxis: Vec3Tuple;
}

export interface DecodedSketchEntityRecord {
  readonly sketchId: number;
  readonly entityId: number;
  readonly kind: number;
  readonly flags: number;
  readonly isConstruction: boolean;
  readonly hasConflict: boolean;
  readonly isFullyDefined: boolean;
  readonly firstSegment: number;
  readonly segmentCount: number;
  readonly rgba8Color: number;
  readonly colorRgba: readonly [number, number, number, number];
}

export interface DecodedSketchPointRecord {
  readonly sketchId: number;
  readonly pointEntityId: number;
  readonly worldPos: Vec3Tuple;
}

export interface DecodedSketchProfileRecord {
  readonly sketchId: number;
  readonly profileIndex: number;
  readonly firstTri: number;
  readonly triCount: number;
}

export interface DecodedSk2dBlock {
  readonly sketches: readonly DecodedSketchHeader[];
  readonly entities: readonly DecodedSketchEntityRecord[];
  readonly segmentPositions: Float32Array;
  readonly points: readonly DecodedSketchPointRecord[];
  readonly profiles: readonly DecodedSketchProfileRecord[];
  readonly profileVertices: Float32Array;
  readonly profileIndices: Uint32Array;
}

export interface DecodedPlaneRecord {
  readonly planeId: number;
  readonly name: string;
  readonly isVisible: boolean;
  readonly isDefault: boolean;
  readonly halfExtentMm: number;
  readonly origin: Vec3Tuple;
  readonly normal: Vec3Tuple;
  readonly uAxis: Vec3Tuple;
  readonly vAxis: Vec3Tuple;
}

export interface DecodedDatumPointRecord {
  readonly name: string;
  readonly visible: boolean;
  readonly pos: Vec3Tuple;
}

export interface DecodedDatumAxisRecord {
  readonly name: string;
  readonly visible: boolean;
  readonly p1: Vec3Tuple;
  readonly p2: Vec3Tuple;
}

export interface DecodedDatmBlock {
  readonly planes: readonly DecodedPlaneRecord[];
  readonly datumPoints: readonly DecodedDatumPointRecord[];
  readonly datumAxes: readonly DecodedDatumAxisRecord[];
  readonly liveSectionLoopCount: number;
  readonly liveSectionSegments: Float32Array;
}

export interface DecodedSlodBlock {
  readonly sourceTriangleCount: number;
  readonly contentDigest64Hex: string;
  readonly lodVertexCount: number;
  readonly lodTriangleCount: number;
  readonly cellSizeMm: number;
  readonly wasDecimated: boolean;
  readonly scanTransformColMajor4x4: Float32Array;
  readonly positions: Float32Array;
  readonly normals: Float32Array;
  readonly indices: Uint32Array;
}

export interface DecodedTcmsPacket {
  readonly versionMajor: number;
  readonly versionMinor: number;
  readonly flags: number;
  readonly sectionFourCCs: readonly string[];
  readonly rpcRequestId: number;
  readonly workspaceStateHash64Hex: string;
  readonly hasValidSceneBounds: boolean;
  readonly sceneBBoxMinMm: Vec3Tuple;
  readonly sceneBBoxMaxMm: Vec3Tuple;
  readonly strings: readonly string[];
  readonly brep: DecodedBrepBlock | null;
  readonly bedg: DecodedBedgBlock | null;
  readonly gpre: DecodedGpreBlock | null;
  readonly sk2d: DecodedSk2dBlock | null;
  readonly datm: DecodedDatmBlock | null;
  readonly slod: DecodedSlodBlock | null;
}

export interface BrepDrawGroupSpec {
  readonly startIndex: number;
  readonly indexCount: number;
  readonly materialIndex: 0 | 1 | 2;
  readonly entityIndex: number;
  readonly handle: string;
}

export function unpackRgba8Uint32(c: number): readonly [number, number, number, number] {
  return [((c >>> 24) & 0xff) / 255, ((c >>> 16) & 0xff) / 255, ((c >>> 8) & 0xff) / 255, (c & 0xff) / 255];
}

export function computeBrepDrawGroups(
  brep: DecodedBrepBlock,
  gpre: DecodedGpreBlock | null,
  hiddenEntityHandles: ReadonlySet<string>
): BrepDrawGroupSpec[] {
  const supersededKeys = new Set<string>();
  const entityKey = (e: DecodedEntityRecord): string =>
    `${e.isSheetMetal ? 'SM' : e.isTubeMember ? 'T' : 'B'}:${e.objectId}`;
  if (gpre) {
    for (const ge of gpre.brep.entities) {
      supersededKeys.add(entityKey(ge));
    }
  }
  const groups: BrepDrawGroupSpec[] = [];
  for (let eIdx = 0; eIdx < brep.entities.length; eIdx++) {
    const ent = brep.entities[eIdx]!;
    if (hiddenEntityHandles.has(ent.handle) || ent.faceSlotCount === 0) continue;
    const firstFs = brep.faceSlots[ent.firstFaceSlot];
    const lastFs = brep.faceSlots[ent.firstFaceSlot + ent.faceSlotCount - 1];
    if (!firstFs || !lastFs) continue;
    const startTri = firstFs.firstTriangle;
    const endTri = lastFs.firstTriangle + lastFs.triangleCount;
    const indexCount = (endTri - startTri) * 3;
    if (indexCount <= 0) continue;
    const key = entityKey(ent);
    const matIdx: 0 | 1 | 2 = supersededKeys.has(key)
      ? 1
      : ent.isSurfaceSubD || ent.isSurfaceShell
        ? 2
        : 0;
    groups.push({
      startIndex: startTri * 3,
      indexCount,
      materialIndex: matIdx,
      entityIndex: eIdx,
      handle: ent.handle,
    });
  }
  return groups;
}

export function decodeTcexPacket(buf: ArrayBuffer): {
  format: 'STEP' | 'DXF';
  rpcRequestId: number;
  payload: Uint8Array;
} {
  if (buf.byteLength < 16) throw new Error('ERR_TCEX_TOO_SHORT');
  const dv = new DataView(buf);
  const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
  if (magic !== 'TCEX') throw new Error(`ERR_TCEX_BAD_MAGIC: '${magic}'`);
  const fmt = dv.getUint16(6, true);
  const rpcRequestId = Number(dv.getBigUint64(8, true));
  return { format: fmt === 2 ? 'DXF' : 'STEP', rpcRequestId, payload: new Uint8Array(buf, 16) };
}
