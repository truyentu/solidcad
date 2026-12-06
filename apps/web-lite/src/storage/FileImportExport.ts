// apps/web-lite/src/storage/FileImportExport.ts
// Pure Browser RAM Import/Export (.tcproj v3, streaming .stl, .step, .dxf, .ybc.json — ZERO host FS writes, <= 450 lines).

import { decodeTcexPacket } from '../protocol/TcmsDecoder';
import type { WorkspaceStore } from '../state/WorkspaceStore';

export function triggerBrowserDownload(filename: string, mimeType: string, data: BlobPart): void {
  const blob = new Blob([data], { type: mimeType });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  a.style.display = 'none';
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  globalThis.setTimeout(() => URL.revokeObjectURL(url), 5000);
}

function arrayBufferToBase64(buffer: ArrayBuffer): string {
  const bytes = new Uint8Array(buffer);
  const chunkSize = 0x8000;
  const parts: string[] = [];
  for (let i = 0; i < bytes.length; i += chunkSize) {
    parts.push(String.fromCharCode(...bytes.subarray(i, i + chunkSize)));
  }
  return btoa(parts.join(''));
}

export async function importStlScanFile(store: WorkspaceStore, file: File): Promise<boolean> {
  store.stlStreamProgress.value = { loaded: 0, total: file.size, tris: 0 };
  store.fsm.guidedPrompt.value = `Streaming '${file.name}' (${(file.size / (1024 * 1024)).toFixed(1)} MiB) in 16 MiB zero-copy chunks...`;
  try {
    const resp = await store.router.streamStlFile(file, (loaded, total, tris) => {
      store.stlStreamProgress.value = { loaded, total, tris };
    });
    store.stlStreamProgress.value = null;
    if (resp.error || !resp.result?.finished) {
      store.statusBanner.value = `STL Import Error: ${resp.error?.message ?? 'Unknown error'}`;
      return false;
    }
    store.stateHash.value = resp.result.stateHash;
    if (resp.binaryAttachment) {
      store.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
    }
    await store.refreshSnapshotOnly();
    store.fsm.guidedPrompt.value = `Loaded '${file.name}' (${resp.result.triangleCount.toLocaleString()} tris, BVH ready).`;
    return true;
  } catch (err) {
    store.stlStreamProgress.value = null;
    store.statusBanner.value = `STL Import Failed: ${err instanceof Error ? err.message : String(err)}`;
    return false;
  }
}

export async function importExternalStepFile(store: WorkspaceStore, file: File): Promise<boolean> {
  const ab = await file.arrayBuffer();
  const stepBase64 = arrayBufferToBase64(ab);
  const baseName = file.name.replace(/\.(step|stp)$/i, '') || 'ImportedStep';
  const resp = await store.router.call<{
    imported: boolean;
    stateHashAfter: string;
    undoDepth: number;
    redoDepth: number;
  }>('workspace.import_step_bytes', {
    name: baseName,
    stepBase64,
    returnSceneTcms: true,
  });
  if (resp.error || !resp.result?.imported) {
    store.statusBanner.value = `STEP Import Error: ${resp.error?.message ?? 'Invalid STEP solid.'}`;
    return false;
  }
  store.stateHash.value = resp.result.stateHashAfter;
  store.undoDepth.value = resp.result.undoDepth;
  store.redoDepth.value = resp.result.redoDepth;
  if (resp.binaryAttachment) {
    store.ingestTcmsBuffer(resp.binaryAttachment.buffer, false);
  }
  await store.refreshSnapshotOnly();
  store.notifyProjectCommitted();
  store.fsm.guidedPrompt.value = `Imported STEP body '${baseName}' in pure RAM.`;
  return true;
}

export async function saveTcprojDownload(store: WorkspaceStore, fileName = 'tubecad_project.tcproj'): Promise<string | null> {
  const resp = await store.router.call<{
    schemaVersion: number;
    stateHash: string;
    projectJson: Record<string, unknown>;
  }>('workspace.serialize', { schemaVersion: 3 });

  if (resp.error || !resp.result) {
    store.statusBanner.value = `Save .tcproj failed: ${resp.error?.message ?? 'Unknown error'}`;
    return null;
  }
  const text = JSON.stringify(resp.result.projectJson, null, 2);
  triggerBrowserDownload(fileName, 'application/json;charset=utf-8', text);
  return resp.result.stateHash;
}

export async function loadTcprojFile(store: WorkspaceStore, file: File): Promise<boolean> {
  let projObj: Record<string, unknown>;
  try {
    projObj = JSON.parse(await file.text()) as Record<string, unknown>;
  } catch (err) {
    store.statusBanner.value = `Invalid .tcproj JSON: ${err instanceof Error ? err.message : String(err)}`;
    return false;
  }
  return store.loadProjectJson(projObj);
}

export async function exportStepDownload(store: WorkspaceStore, fileName = 'tubecad_export.step'): Promise<number> {
  const resp = await store.router.call<{ ok: boolean; byteLength: number }>('workspace.export_step_bytes', {
    unit: 'MM',
    encoding: 'binary',
  });
  if (resp.error || !resp.binaryAttachment) {
    store.statusBanner.value = `STEP Export Error: ${resp.error?.message ?? 'No active B-Rep bodies/tubes.'}`;
    return 0;
  }
  const tcex = decodeTcexPacket(resp.binaryAttachment.buffer);
  const copy = new Uint8Array(tcex.payload.byteLength);
  copy.set(tcex.payload);
  triggerBrowserDownload(fileName, 'application/step', copy.buffer);
  return copy.byteLength;
}

export async function exportSheetDxfDownload(
  store: WorkspaceStore,
  partId?: number,
  fileName = 'sheet_flat_5layer.dxf'
): Promise<number> {
  const params: Record<string, unknown> = { returnBinaryTcex: true, includeDxfBase64: false };
  if (typeof partId === 'number' && partId > 0) {
    params.partId = partId;
  }
  const resp = await store.router.call<{ ok?: boolean; byteLength?: number }>('cad.export_sheet_dxf', params);
  if (resp.error || !resp.binaryAttachment) {
    store.statusBanner.value = `Sheet DXF Export Error: ${resp.error?.message ?? 'No active sheet metal part.'}`;
    return 0;
  }
  const tcex = decodeTcexPacket(resp.binaryAttachment.buffer);
  const copy = new Uint8Array(tcex.payload.byteLength);
  copy.set(tcex.payload);
  triggerBrowserDownload(fileName, 'application/dxf', copy.buffer);
  return copy.byteLength;
}

export async function exportFlatDxfDownload(
  store: WorkspaceStore,
  bodyId?: number,
  fileName = 'flat_plate_1to1.dxf'
): Promise<number> {
  const params: Record<string, unknown> = { encoding: 'binary' };
  if (typeof bodyId === 'number' && bodyId > 0) {
    params.bodyId = bodyId;
  }
  const resp = await store.router.call<{ ok: boolean; byteLength: number }>('workspace.export_dxf_bytes', params);
  if (resp.error || !resp.binaryAttachment) {
    const hasSheet = Boolean(
      store.snapshot.value?.parametricDag.activeBodies.some(
        (b) => b.isSheetMetal || b.bodyHandle.startsWith('SM')
      )
    );
    if (hasSheet) {
      return exportSheetDxfDownload(store, bodyId, fileName);
    }
    store.statusBanner.value = `DXF Export Error: ${resp.error?.message ?? 'Target body is not a flat plate.'}`;
    return 0;
  }
  const tcex = decodeTcexPacket(resp.binaryAttachment.buffer);
  const copy = new Uint8Array(tcex.payload.byteLength);
  copy.set(tcex.payload);
  triggerBrowserDownload(fileName, 'application/dxf', copy.buffer);
  return copy.byteLength;
}

export async function exportYbcJsonDownload(
  store: WorkspaceStore,
  fileName = 'tube_bend_ybc.json'
): Promise<Record<string, unknown> | null> {
  const resp = await store.router.call<Record<string, unknown>>('workspace.export_ybc_json', {});
  if (resp.error || !resp.result) {
    store.statusBanner.value = `YBC Export Error: ${resp.error?.message ?? 'Failed to export YBC table.'}`;
    return null;
  }
  const text = JSON.stringify(resp.result, null, 2);
  triggerBrowserDownload(fileName, 'application/json;charset=utf-8', text);
  return resp.result;
}
