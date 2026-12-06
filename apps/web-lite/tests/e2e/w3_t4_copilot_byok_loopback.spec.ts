// apps/web-lite/tests/e2e/w3_t4_copilot_byok_loopback.spec.ts
// W3-T4: Zero-Proxy Network Guard + Direct Browser BYOK Loopback (OpenAI 2-Round Self-Repair + Tab/Undo,
// Gemini x-goog-api-key + Tune in Card Fillet TopoRef v2, Anthropic 3-Header + Esc Reject HasGhost===0).

import http from 'node:http';
import type { AddressInfo } from 'node:net';
import { expect, test } from '@playwright/test';
import { compileTubeScript } from '../../src/copilot/TubeScriptWorkspaceDsl';
import { TcmsFlags } from '../../src/protocol/TcmsSectionTypes';
import { waitForTubeCadBoot } from './helpers/stlFixtures';

interface CapturedMockState {
  openaiGenCalls: number;
  openaiSawTopoErrOnRound2: boolean;
  openaiVqaPngWidth: number;
  openaiVqaPngHeight: number;
  geminiSawHeaderKey: string | null;
  geminiSawUrlQueryKey: boolean;
  geminiVqaSawInlinePng: boolean;
  anthropicHeaders: Record<string, string | undefined>;
  anthropicVqaSawBase64Png: boolean;
}

function readPngDims(b64: string): { width: number; height: number } {
  const buf = Buffer.from(b64, 'base64');
  if (buf.length < 24 || buf[0] !== 0x89 || buf.subarray(1, 4).toString('ascii') !== 'PNG') {
    return { width: 0, height: 0 };
  }
  return { width: buf.readUInt32BE(16), height: buf.readUInt32BE(20) };
}

async function startByokLoopbackMock(): Promise<{
  port: number;
  state: CapturedMockState;
  close: () => Promise<void>;
}> {
  const state: CapturedMockState = {
    openaiGenCalls: 0,
    openaiSawTopoErrOnRound2: false,
    openaiVqaPngWidth: 0,
    openaiVqaPngHeight: 0,
    geminiSawHeaderKey: null,
    geminiSawUrlQueryKey: false,
    geminiVqaSawInlinePng: false,
    anthropicHeaders: {},
    anthropicVqaSawBase64Png: false,
  };

  const server = http.createServer((req, res) => {
    res.setHeader('Access-Control-Allow-Origin', '*');
    res.setHeader('Access-Control-Allow-Methods', 'POST, OPTIONS');
    res.setHeader('Access-Control-Allow-Headers', '*');
    if (req.method === 'OPTIONS') {
      res.writeHead(204);
      res.end();
      return;
    }

    const chunks: Buffer[] = [];
    req.on('data', (c: Buffer) => chunks.push(c));
    req.on('end', () => {
      const url = req.url ?? '/';
      const rawBody = Buffer.concat(chunks).toString('utf8');
      const body = rawBody ? (JSON.parse(rawBody) as Record<string, unknown>) : {};

      // 1. OpenAI-compatible route: /v1/chat/completions
      if (url.startsWith('/v1/chat/completions')) {
        const messages = (body.messages ?? []) as { role: string; content: unknown }[];
        const userMsg = messages.find((m) => m.role === 'user');
        if (Array.isArray(userMsg?.content)) {
          const imgPart = (userMsg.content as { type?: string; image_url?: { url?: string } }[]).find(
            (p) => p.type === 'image_url' && typeof p.image_url?.url === 'string'
          );
          const dataUri = imgPart?.image_url?.url ?? '';
          const b64 = dataUri.replace(/^data:image\/png;base64,/, '');
          const dims = readPngDims(b64);
          state.openaiVqaPngWidth = dims.width;
          state.openaiVqaPngHeight = dims.height;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            choices: [{ message: { content: JSON.stringify({ passed: true, questions: [{ id: 'VQA_1', question: 'Flange valid?', answer: 'Yes' }], feedback: '' }) } }],
            usage: { prompt_tokens: 40, completion_tokens: 15 },
          }));
          return;
        }

        state.openaiGenCalls++;
        const userText = String(userMsg?.content ?? '');
        if (state.openaiGenCalls === 1) {
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            choices: [{ message: { content: "```python\nws.fillet(edges=['B99.E99'], radius=4.0, name='BadHandle')\n```" } }],
            usage: { prompt_tokens: 100, completion_tokens: 20 },
          }));
          return;
        }
        if (userText.includes('ERR_UNKNOWN_TOPO_HANDLE')) {
          state.openaiSawTopoErrOnRound2 = true;
        }
        const validFlange = [
          "```python",
          "with ws.sketch(support='XY') as sk:",
          "    sk.center_rect((0.0, 0.0), w=120.0, h=80.0, fillet_r=8.0)",
          "    for sx in (-1, 1):",
          "        for sy in (-1, 1):",
          "            sk.circle((sx * 42.0, sy * 24.0), dia=10.5)",
          "ws.extrude(sk, depth=8.0, name='LoopbackFlange')",
          "```",
        ].join('\n');
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          choices: [{ message: { content: validFlange } }],
          usage: { prompt_tokens: 120, completion_tokens: 45 },
        }));
        return;
      }

      // 2. Gemini route: /v1beta/models/...:generateContent
      if (url.includes(':generateContent')) {
        state.geminiSawHeaderKey = String(req.headers['x-goog-api-key'] ?? '');
        if (url.includes('key=')) state.geminiSawUrlQueryKey = true;
        const contents = (body.contents ?? []) as { parts?: { text?: string; inline_data?: { mime_type?: string; data?: string } }[] }[];
        const parts = contents[0]?.parts ?? [];
        const inlinePart = parts.find((p) => p.inline_data?.mime_type === 'image/png');
        if (inlinePart?.inline_data?.data) {
          const dims = readPngDims(inlinePart.inline_data.data);
          state.geminiVqaSawInlinePng = dims.width === 1024 && dims.height === 1024;
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            candidates: [{ content: { parts: [{ text: JSON.stringify({ passed: true, questions: [], feedback: '' }) }] } }],
            usageMetadata: { promptTokenCount: 30, candidatesTokenCount: 10 },
          }));
          return;
        }
        const text = parts.map((p) => p.text ?? '').join('\n');
        const edgeMatch = /"(B1\.E\d+)"/.exec(text);
        const edgeHandle = edgeMatch ? edgeMatch[1]! : 'B1.E1';
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          candidates: [{
            content: {
              parts: [
                { thought: true, text: 'Internal chain-of-thought should be skipped' },
                { text: `\`\`\`python\nws.fillet(edges=['${edgeHandle}'], radius=3.0, name='GeminiFillet')\n\`\`\`` },
              ],
            },
          }],
          usageMetadata: { promptTokenCount: 90, candidatesTokenCount: 25 },
        }));
        return;
      }

      // 3. Anthropic route: /v1/messages
      if (url.startsWith('/v1/messages')) {
        state.anthropicHeaders = {
          'x-api-key': String(req.headers['x-api-key'] ?? ''),
          'anthropic-version': String(req.headers['anthropic-version'] ?? ''),
          'anthropic-dangerous-direct-browser-access': String(req.headers['anthropic-dangerous-direct-browser-access'] ?? ''),
        };
        const msgs = (body.messages ?? []) as { content: unknown }[];
        if (Array.isArray(msgs[0]?.content)) {
          const img = (msgs[0]!.content as { type?: string; source?: { media_type?: string; data?: string } }[]).find(
            (b) => b.type === 'image' && b.source?.media_type === 'image/png'
          );
          if (img?.source?.data) {
            const dims = readPngDims(img.source.data);
            state.anthropicVqaSawBase64Png = dims.width === 1024 && dims.height === 1024;
          }
          res.writeHead(200, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({
            content: [{ type: 'text', text: JSON.stringify({ passed: true, questions: [], feedback: '' }) }],
            usage: { input_tokens: 35, output_tokens: 12 },
          }));
          return;
        }
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          content: [
            { type: 'thinking', thinking: 'Anthropic thinking block ignored' },
            {
              type: 'text',
              text: "```python\nwith ws.sketch(support='XY') as sk:\n    sk.center_rect((0.0, 0.0), w=60.0, h=40.0)\nws.extrude(sk, depth=8.0, name='AnthropicPlate')\n```",
            },
          ],
          usage: { input_tokens: 80, output_tokens: 30 },
        }));
        return;
      }

      res.writeHead(404);
      res.end('Not found');
    });
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const port = (server.address() as AddressInfo).port;
  return {
    port,
    state,
    close: () => new Promise<void>((resolve) => server.close(() => resolve())),
  };
}

test('W3-T4: Zero-Proxy Network Guard + OpenAI 2-Round Self-Repair (Tab/Undo) + Gemini Tune-in-Card Fillet TopoRef v2 + Anthropic Esc Reject', async ({ page }) => {
  const mock = await startByokLoopbackMock();
  const leakedHosts: string[] = [];

  try {
    await waitForTubeCadBoot(page, '/?fresh=1');
    const appOriginHost = new URL(page.url()).host;
    const allowedHosts = new Set([appOriginHost, `127.0.0.1:${mock.port}`, `localhost:${mock.port}`]);

    page.on('request', (req) => {
      const u = req.url();
      if (u.startsWith('data:') || u.startsWith('blob:')) return;
      try {
        const parsed = new URL(u);
        if (!allowedHosts.has(parsed.host)) {
          leakedHosts.push(u);
        }
      } catch {
        // ignore non-URL schemes
      }
    });

    const initialHash = await page.evaluate(() => window.__TUBECAD__!.store.stateHash.value);

    // =========================================================================
    // Scenario 1: OpenAI Loopback 2-Round Self-Repair -> Ghost 3D -> Tab -> Ctrl+Z
    // =========================================================================
    await page.keyboard.press('Control+k');
    await expect(page.getByTestId('copilot-ctrlk-palette')).toHaveClass(/open/);
    await page.getByTestId('select-copilot-provider').selectOption('openai');
    await expect(page.getByTestId('copilot-settings-drawer')).toHaveClass(/open/);
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}/v1`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill('sk-loopback-openai-test');

    await page.getByTestId('input-copilot-prompt').fill('Create a 120x80x8 bolted flange bracket');
    await page.getByTestId('input-copilot-prompt').press('Enter');

    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await expect(page.getByTestId('ghost-dfm-badge')).toContainText('✓ DFM Verified (R=10.0)');

    expect(mock.state.openaiGenCalls).toBe(2);
    expect(mock.state.openaiSawTopoErrOnRound2).toBe(true);
    expect(mock.state.openaiVqaPngWidth).toBe(1024);
    expect(mock.state.openaiVqaPngHeight).toBe(1024);

    // Verify 3D Ghost Preview flag (HasGhost != 0) before committing
    const ghostFlagsBeforeTab = await page.evaluate(async () => {
      const resp = await window.__TUBECAD__!.store.router.call('workspace.tessellate_scene', {});
      const dv = new DataView(resp.binaryAttachment!.buffer);
      return dv.getUint32(8, true); // TcmsHeaderV1.flags at byte offset 8
    });
    expect((ghostFlagsBeforeTab & TcmsFlags.HasGhost) !== 0).toBe(true);

    // Press Tab to accept Ghost atomically -> 1 undo step
    await page.keyboard.press('Tab');
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });

    const afterAccept = await page.evaluate(() => ({
      undoDepth: window.__TUBECAD__!.store.undoDepth.value,
      hasB1: window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies.some((b) => b.bodyHandle === 'B1') ?? false,
      stateHash: window.__TUBECAD__!.store.stateHash.value,
    }));
    expect(afterAccept.undoDepth).toBe(1);
    expect(afterAccept.hasB1).toBe(true);
    expect(afterAccept.stateHash).not.toBe(initialHash);

    // Press Ctrl+Z -> restores 100% original stateHash!
    await page.keyboard.press('Control+z');
    await page.waitForFunction(
      (expectedHash) => window.__TUBECAD__?.store.stateHash.value === expectedHash,
      initialHash,
      { timeout: 10000 }
    );

    // =========================================================================
    // Scenario 2: Gemini Loopback (x-goog-api-key, 0 ?key=) -> Tune in Card on Fillet TopoRef v2
    // =========================================================================
    // Commit base solid block B1 (70x50x30) using canonical compileTubeScript
    const baseTx = compileTubeScript(
      "with ws.sketch(support='XY') as sk:\n    sk.center_rect((0.0, 0.0), w=70.0, h=50.0)\nws.extrude(sk, depth=30.0, name='BaseBlock')\n",
      'Base block B1 for Gemini Fillet Tune'
    );
    const baseRes = await page.evaluate(async (tx) => {
      return window.__TUBECAD__!.store.commitTransaction(tx, false);
    }, baseTx);
    expect(baseRes.ok, baseRes.error ?? 'Base block commit failed').toBe(true);

    await page.keyboard.press('Control+k');
    await page.getByTestId('select-copilot-provider').selectOption('gemini');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill('AIza-gemini-loopback-secret');

    await page.getByTestId('input-copilot-prompt').fill('Fillet edge on B1 with radius 3 mm');
    await page.getByTestId('input-copilot-prompt').press('Enter');

    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    await expect(page.getByTestId('btn-ghost-tune')).toBeVisible();
    expect(mock.state.geminiSawHeaderKey).toBe('AIza-gemini-loopback-secret');
    expect(mock.state.geminiSawUrlQueryKey).toBe(false);
    expect(mock.state.geminiVqaSawInlinePng).toBe(true);

    // Click [✎ Tune in Card] -> FloatingCommandCard opens in Edit mode on created Fillet (not cleared!)
    await page.getByTestId('btn-ghost-tune').click();
    await expect(page.getByTestId('zone-command-card')).toBeVisible({ timeout: 10000 });

    const editCardState = await page.evaluate(() => ({
      mode: window.__TUBECAD__!.store.activeCard.value?.mode,
      typeId: window.__TUBECAD__!.store.activeCard.value?.typeId,
      volBefore: window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies[0]?.volumeMm3 ?? 0,
    }));
    expect(editCardState.mode).toBe('Edit');
    expect(editCardState.typeId).toBe('solid.fillet');
    expect(editCardState.volBefore).toBeGreaterThan(100000);

    // Change radiusMm 3.0 -> 5.0 mm + Enter
    const radInput = page.getByTestId('card-input-radiusMm');
    await radInput.fill('5 mm');
    await radInput.dispatchEvent('input');
    await radInput.press('Enter');
    await expect(page.getByTestId('zone-command-card')).toBeHidden({ timeout: 10000 });

    const afterTune = await page.evaluate(() => ({
      volAfter: window.__TUBECAD__!.store.snapshot.value?.parametricDag.activeBodies[0]?.volumeMm3 ?? 0,
      rewardTotal: window.__TUBECAD__!.store.lastVerifyReport.value?.rewardTotal ?? 0,
      dangling: window.__TUBECAD__!.store.lastVerifyReport.value?.danglingTopoRefCount ?? 99,
    }));
    expect(afterTune.volAfter).toBeLessThan(editCardState.volBefore - 10);
    expect(afterTune.dangling).toBe(0);
    expect(afterTune.rewardTotal).toBe(10.0);

    // =========================================================================
    // Scenario 3: Anthropic Loopback (3 headers) -> [✕ Reject (Esc)] -> HasGhost === 0
    // =========================================================================
    const beforeAnthropic = await page.evaluate(() => ({
      hash: window.__TUBECAD__!.store.stateHash.value,
      undoDepth: window.__TUBECAD__!.store.undoDepth.value,
    }));

    await page.keyboard.press('Control+k');
    await page.getByTestId('select-copilot-provider').selectOption('anthropic');
    await page.getByTestId('input-copilot-base-url').fill(`http://127.0.0.1:${mock.port}`);
    await page.getByTestId('input-copilot-base-url').dispatchEvent('change');
    await page.getByTestId('input-copilot-api-key').fill('sk-ant-loopback-secret');

    await page.getByTestId('input-copilot-prompt').fill('Create 60x40x8 plate');
    await page.getByTestId('input-copilot-prompt').press('Enter');

    await expect(page.getByTestId('copilot-ghost-banner')).toHaveClass(/open/, { timeout: 30000 });
    expect(mock.state.anthropicHeaders['x-api-key']).toBe('sk-ant-loopback-secret');
    expect(mock.state.anthropicHeaders['anthropic-version']).toBe('2023-06-01');
    expect(mock.state.anthropicHeaders['anthropic-dangerous-direct-browser-access']).toBe('true');
    expect(mock.state.anthropicVqaSawBase64Png).toBe(true);

    // Press Esc -> Ghost rejected cleanly, workspace unchanged, follow-up tessellate_scene has HasGhost === 0
    await page.keyboard.press('Escape');
    await expect(page.getByTestId('copilot-ghost-banner')).not.toHaveClass(/open/, { timeout: 10000 });

    const afterReject = await page.evaluate(async (hasGhostBit) => {
      const resp = await window.__TUBECAD__!.store.router.call('workspace.tessellate_scene', {});
      const flags = new DataView(resp.binaryAttachment!.buffer).getUint32(8, true);
      return {
        hash: window.__TUBECAD__!.store.stateHash.value,
        undoDepth: window.__TUBECAD__!.store.undoDepth.value,
        hasGhostFlag: (flags & hasGhostBit) !== 0,
      };
    }, TcmsFlags.HasGhost);
    expect(afterReject.hash).toBe(beforeAnthropic.hash);
    expect(afterReject.undoDepth).toBe(beforeAnthropic.undoDepth);
    expect(afterReject.hasGhostFlag).toBe(false);

    // Zero-Proxy Network Guard: 0 requests to any external domain!
    expect(leakedHosts).toEqual([]);
  } finally {
    await mock.close();
  }
});
