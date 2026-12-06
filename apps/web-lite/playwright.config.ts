import path from 'node:path';
import { defineConfig } from '@playwright/test';

const nodeExe = path.resolve(import.meta.dirname, '../../out/wasm-sdk/toolchain/node/node.exe');
const viteBin = path.resolve(import.meta.dirname, 'node_modules/vite/bin/vite.js');

export default defineConfig({
  testDir: './tests/e2e',
  fullyParallel: false,
  workers: 1,
  timeout: 120000,
  expect: {
    timeout: 20000,
  },
  reporter: [['list']],
  use: {
    baseURL: 'http://127.0.0.1:4173',
    channel: 'chrome',
    viewport: { width: 1366, height: 768 },
    acceptDownloads: true,
    launchOptions: {
      args: [
        '--headless=new',
        '--use-angle=d3d11',
        '--enable-webgl',
        '--ignore-gpu-blocklist',
        '--enable-gpu-rasterization',
      ],
    },
  },
  webServer: {
    command: `"${nodeExe}" "${viteBin}" preview --host 127.0.0.1 --port 4173 --strictPort`,
    url: 'http://127.0.0.1:4173',
    reuseExistingServer: !process.env.CI,
    timeout: 30000,
  },
});
