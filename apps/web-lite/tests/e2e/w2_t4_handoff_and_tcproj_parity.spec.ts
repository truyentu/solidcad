// apps/web-lite/tests/e2e/w2_t4_handoff_and_tcproj_parity.spec.ts
// W2-T4: Cross-Platform .tcproj v3 Bit-Exact stateHash Parity & Live Wasm <-> Local Companion WS Handoff E2E.

import { spawn, type ChildProcess } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { expect, test } from '@playwright/test';
import { projectWorldToClient, waitForTubeCadBoot } from './helpers/stlFixtures';

const workerExePath = path.resolve(import.meta.dirname, '../../../../out/vscode-build/bin/Release/tubecad_worker.exe');

async function spawnWebWsWorker(): Promise<{
  proc: ChildProcess;
  host: string;
  port: number;
  token: string;
  wsUrl: string;
}> {
  const proc = spawn(workerExePath, ['--mode=web-ws', '--port=0', `--parent-pid=${process.pid}`], {
    stdio: ['ignore', 'pipe', 'pipe'],
  });

  const info = await new Promise<{ host: string; port: number; token: string; wsUrl?: string }>((resolve, reject) => {
    let out = '';
    const timer = setTimeout(() => reject(new Error('Timed out waiting for tubecad_worker --mode=web-ws')), 10000);
    proc.stdout!.on('data', (chunk: Buffer) => {
      out += chunk.toString('utf8');
      const nl = out.indexOf('\n');
      if (nl >= 0) {
        clearTimeout(timer);
        resolve(JSON.parse(out.slice(0, nl).trim()) as { host: string; port: number; token: string; wsUrl?: string });
      }
    });
    proc.once('exit', (code) => {
      clearTimeout(timer);
      reject(new Error(`tubecad_worker exited prematurely (${code})`));
    });
  });

  const wsUrl = info.wsUrl ?? `ws://${info.host}:${info.port}/?token=${info.token}`;
  return { proc, host: info.host, port: info.port, token: info.token, wsUrl };
}

async function queryDesktopStdioStateHash(projectJson: Record<string, unknown>): Promise<string> {
  const proc = spawn(workerExePath, ['--mode=sandbox-rpc'], {
    stdio: ['pipe', 'pipe', 'pipe'],
  });

  try {
    const reqLine =
      JSON.stringify({
        jsonrpc: '2.0',
        id: 1,
        method: 'workspace.load',
        params: { projectJson, returnSceneTcms: false },
      }) + '\n';
    proc.stdin!.write(reqLine);
    proc.stdin!.write(JSON.stringify({ jsonrpc: '2.0', id: 2, method: 'sandbox.shutdown', params: {} }) + '\n');

    const resp = await new Promise<{ result?: { stateHash: string }; error?: { message: string } }>((resolve, reject) => {
      let out = '';
      const timer = setTimeout(() => reject(new Error('Timeout waiting for stdio tubecad_worker')), 10000);
      proc.stdout!.on('data', (chunk: Buffer) => {
        out += chunk.toString('utf8');
        const lines = out.split('\n').filter((l) => l.trim().startsWith('{'));
        for (const l of lines) {
          const parsed = JSON.parse(l) as { id?: number; result?: { stateHash: string }; error?: { message: string } };
          if (parsed.id === 1) {
            clearTimeout(timer);
            resolve(parsed);
            return;
          }
        }
      });
    });

    if (resp.error || !resp.result) {
      throw new Error(resp.error?.message ?? 'Desktop workspace.load failed');
    }
    return resp.result.stateHash;
  } finally {
    proc.kill();
  }
}

test('W2-T4: .tcproj v3 Web <-> Windows x64 stateHash 100% Match + 401 Token Guard + Live Wasm -> Local WS Handoff', async ({ page }) => {
  await waitForTubeCadBoot(page, '/?fresh=1');

  // 1. Create Multi-Domain Workspace: 2D Sketch + Extruded Solid B1 + BentTube T1
  await page.getByTestId('tree-plane--1').click();
  await page.getByTestId('tab-Solid3D').click();
  await page.getByTestId('tool-create-sketch').click();
  await page.waitForTimeout(260);
  await page.getByTestId('sk-rect').click();
  const p0 = await projectWorldToClient(page, [0, 0, 0]);
  const p1 = await projectWorldToClient(page, [45, 35, 0]);
  await page.mouse.click(p0.x, p0.y);
  await page.mouse.click(p1.x, p1.y);
  await page.waitForFunction(() => (window.__TUBECAD__?.store.activeSketch.value?.snapshot.lines.length ?? 0) === 4);
  await page.getByTestId('btn-finish-sketch').click();

  await page.getByTestId('tool-extrude').click();
  await page.getByTestId('card-input-depthMm').fill('25 mm');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-body-B1')).toBeVisible();

  await page.getByTestId('tab-TubeFrame').click();
  await page.getByTestId('tool-bent-tube').click();
  await page.getByTestId('input-bent-pi-points').fill('0, 0, 60\n0, 320, 60\n280, 320, 60');
  await page.getByTestId('card-btn-ok').click();
  await expect(page.getByTestId('tree-tube-T1')).toBeVisible();

  const webStateHash = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);
  expect(webStateHash).toHaveLength(24);

  // 2. Save .tcproj v3 from Browser & verify 100% bit-exact stateHash parity on Native Windows x64 tubecad_worker.exe!
  const [tcprojDl] = await Promise.all([
    page.waitForEvent('download'),
    page.getByTestId('btn-save-tcproj').click(),
  ]);
  const savedJson = JSON.parse(fs.readFileSync((await tcprojDl.path())!, 'utf8')) as Record<string, unknown>;
  expect(savedJson.schemaVersion).toBe(3);

  const desktopStateHash = await queryDesktopStdioStateHash(savedJson);
  expect(desktopStateHash).toBe(webStateHash);

  // 3. Spawn tubecad_worker.exe --mode=web-ws for Live Companion Handoff
  const wsServer = await spawnWebWsWorker();
  try {
    // 3a. Negative Control: Wrong token is rejected with 401 error banner, keeping Wasm session 100% intact!
    await page.getByTestId('btn-local-companion').click();
    await expect(page.getByTestId('modal-local-companion')).toBeVisible();
    await page.getByTestId('input-companion-ws-url').fill(`ws://${wsServer.host}:${wsServer.port}/?token=INVALID_BAD_TOKEN_123456`);
    await page.getByTestId('btn-connect-companion').click();

    await expect(page.getByTestId('companion-error-banner')).toBeVisible();
    const afterBadAttempt = await page.evaluate(() => ({
      kind: window.__TUBECAD__!.store.transportKind.value,
      hash: window.__TUBECAD__!.store.stateHash.value,
    }));
    expect(afterBadAttempt.kind).toBe('wasm-worker');
    expect(afterBadAttempt.hash).toBe(webStateHash);

    // 3b. Positive Live Handoff: Valid wsUrl + token transfers active .tcproj v3 seamlessly to Local WS!
    await page.getByTestId('input-companion-ws-url').fill(wsServer.wsUrl);
    await page.getByTestId('btn-connect-companion').click();
    await expect(page.getByTestId('modal-local-companion')).toBeHidden();
    await expect(page.getByTestId('btn-local-companion')).toContainText('Local WS');

    const afterHandoff = await page.evaluate(() => ({
      kind: window.__TUBECAD__!.store.transportKind.value,
      hash: window.__TUBECAD__!.store.stateHash.value,
      undoDepth: window.__TUBECAD__!.store.undoDepth.value,
      bodyCount: window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.length ?? 0,
    }));
    expect(afterHandoff.kind).toBe('local-ws');
    expect(afterHandoff.hash).toBe(webStateHash);
    expect(afterHandoff.undoDepth).toBe(0);
    expect(afterHandoff.bodyCount).toBe(2); // B1 + T1 live on x64 companion!

    // Commit a brand-new CutWeldMember T2 WHILE on `local-ws`, then immediately crash `tubecad_worker.exe`!
    await page.getByTestId('tab-TubeFrame').click();
    await page.getByTestId('tool-cut-weld-tube').click();
    await page.getByTestId('input-cutweld-start').fill('0, 120, 60');
    await page.getByTestId('input-cutweld-end').fill('200, 120, 60');
    await page.getByTestId('card-btn-ok').click();
    await expect(page.getByTestId('tree-tube-T2')).toBeVisible();
    await expect(page.getByTestId('autosave-status')).toHaveText('OPFS Saved ✓', { timeout: 5000 });
    const hashAfterLiveWsEdit = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);
    expect(hashAfterLiveWsEdit).not.toBe(webStateHash);

    // 3c. Unexpected Companion Process Crash -> Automatic WasmWorkerTransport Recovery from OpfsProjectStore!
    wsServer.proc.kill();
    await expect(page.getByTestId('btn-local-companion')).toContainText('Wasm Offline', { timeout: 15000 });
    await page.waitForFunction(
      () =>
        window.__TUBECAD__?.store.transportKind.value === 'wasm-worker' &&
        (window.__TUBECAD__?.store.statusBanner.value ?? '').includes('recovered'),
      undefined,
      { timeout: 15000 }
    );

    const recoveredCheck = await page.evaluate(async () => {
      const st = window.__TUBECAD__!.store;
      const ping = await st.router.call<{ ok: boolean }>('ping', {});
      return {
        kind: st.transportKind.value,
        pingOk: Boolean(ping.result?.ok),
        hash: st.stateHash.value,
        bodyCount: st.snapshot.value?.parametricDag.activeBodies.length ?? 0,
        brepEntities: st.latestTcms.value?.brep?.entityCount ?? 0,
        banner: st.statusBanner.value ?? '',
      };
    });
    expect(recoveredCheck.kind).toBe('wasm-worker');
    expect(recoveredCheck.pingOk).toBe(true);
    expect(recoveredCheck.hash).toBe(hashAfterLiveWsEdit);
    expect(recoveredCheck.bodyCount).toBe(3);
    expect(recoveredCheck.brepEntities).toBe(3);
    expect(recoveredCheck.banner).toContain('recovered');
  } finally {
    wsServer.proc.kill();
  }
});
