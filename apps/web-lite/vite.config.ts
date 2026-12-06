import crypto from 'node:crypto';
import fs from 'node:fs';
import type { IncomingMessage, ServerResponse } from 'node:http';
import path from 'node:path';
import { defineConfig, transformWithEsbuild, type Plugin } from 'vite';

const wasmDistDir = path.resolve(import.meta.dirname, '../../out/wasm-sdk/dist');
const swSourcePath = path.resolve(import.meta.dirname, 'src/sw.ts');

function sha256FileHex(filePath: string): string {
  const h = crypto.createHash('sha256');
  h.update(fs.readFileSync(filePath));
  return h.digest('hex');
}

function createWasmMiddleware(getSwJs: () => Promise<string>) {
  return async (req: IncomingMessage, res: ServerResponse, next: () => void) => {
    const rawUrl = (req.url ?? '/').split('?')[0] ?? '/';
    if (rawUrl === '/sw.js') {
      try {
        const js = await getSwJs();
        res.statusCode = 200;
        res.setHeader('Content-Type', 'application/javascript; charset=utf-8');
        res.setHeader('Cache-Control', 'no-cache');
        res.end(js);
      } catch (err) {
        res.statusCode = 500;
        res.end(String(err));
      }
      return;
    }

    if (rawUrl === '/wasm/tubecad_kernel.mjs') {
      const mjsFile = path.join(wasmDistDir, 'tubecad_kernel.mjs');
      if (!fs.existsSync(mjsFile)) {
        res.statusCode = 404;
        res.end('Missing tubecad_kernel.mjs');
        return;
      }
      const stat = fs.statSync(mjsFile);
      res.statusCode = 200;
      res.setHeader('Content-Type', 'text/javascript; charset=utf-8');
      res.setHeader('Content-Length', String(stat.size));
      res.setHeader('Cache-Control', 'public, max-age=31536000, immutable');
      fs.createReadStream(mjsFile).pipe(res);
      return;
    }

    if (rawUrl === '/wasm/tubecad_kernel.wasm') {
      const acceptEnc = String(req.headers['accept-encoding'] ?? '');
      const brFile = path.join(wasmDistDir, 'tubecad_kernel.wasm.br');
      const rawFile = path.join(wasmDistDir, 'tubecad_kernel.wasm');
      const useBr = /\bbr\b/i.test(acceptEnc) && fs.existsSync(brFile);
      const chosen = useBr ? brFile : rawFile;
      if (!fs.existsSync(chosen)) {
        res.statusCode = 404;
        res.end('Missing tubecad_kernel.wasm');
        return;
      }
      const stat = fs.statSync(chosen);
      res.statusCode = 200;
      res.setHeader('Content-Type', 'application/wasm');
      res.setHeader('Vary', 'Accept-Encoding');
      res.setHeader('Cache-Control', 'public, max-age=31536000, immutable');
      if (useBr) {
        res.setHeader('Content-Encoding', 'br');
      }
      res.setHeader('Content-Length', String(stat.size));
      fs.createReadStream(chosen).pipe(res);
      return;
    }

    if (rawUrl === '/wasm/kernel-asset-manifest.json') {
      const manifestFile = path.resolve(import.meta.dirname, 'dist/wasm/kernel-asset-manifest.json');
      if (fs.existsSync(manifestFile)) {
        res.statusCode = 200;
        res.setHeader('Content-Type', 'application/json; charset=utf-8');
        fs.createReadStream(manifestFile).pipe(res);
        return;
      }
    }

    next();
  };
}

function tubecadWasmBridgePlugin(): Plugin {
  let outDirAbs = path.resolve(import.meta.dirname, 'dist');

  const compileSwSource = async (precacheUrls: string[], cacheVersion: string): Promise<string> => {
    const rawTs = fs.readFileSync(swSourcePath, 'utf8');
    const res = await transformWithEsbuild(rawTs, swSourcePath, {
      loader: 'ts',
      target: 'es2022',
      format: 'iife',
      minify: false,
      define: {
        __TUBECAD_PRECACHE_URLS__: JSON.stringify(precacheUrls),
        __TUBECAD_WASM_CACHE_VER__: JSON.stringify(cacheVersion),
      },
    });
    return res.code;
  };

  return {
    name: 'tubecad-wasm-bridge',
    configResolved(cfg) {
      outDirAbs = path.resolve(cfg.root, cfg.build.outDir);
    },
    configureServer(server) {
      server.middlewares.use(
        createWasmMiddleware(() =>
          compileSwSource(['/', '/index.html', '/manifest.webmanifest', '/wasm/tubecad_kernel.mjs', '/wasm/tubecad_kernel.wasm'], 'dev-v1')
        )
      );
    },
    configurePreviewServer(server) {
      server.middlewares.use(
        createWasmMiddleware(async () => {
          const builtSw = path.join(outDirAbs, 'sw.js');
          if (fs.existsSync(builtSw)) {
            return fs.readFileSync(builtSw, 'utf8');
          }
          return compileSwSource(['/', '/index.html', '/wasm/tubecad_kernel.mjs', '/wasm/tubecad_kernel.wasm'], 'preview-v1');
        })
      );
    },
    async writeBundle(_options, bundle) {
      const dstWasmDir = path.join(outDirAbs, 'wasm');
      fs.mkdirSync(dstWasmDir, { recursive: true });

      const kernelAssets = ['tubecad_kernel.mjs', 'tubecad_kernel.wasm', 'tubecad_kernel.wasm.br'];
      const hashes: Record<string, { bytes: number; sha256: string }> = {};
      for (const fileName of kernelAssets) {
        const src = path.join(wasmDistDir, fileName);
        if (fs.existsSync(src)) {
          const dst = path.join(dstWasmDir, fileName);
          fs.copyFileSync(src, dst);
          hashes[fileName] = {
            bytes: fs.statSync(dst).size,
            sha256: sha256FileHex(dst),
          };
        }
      }

      const bundleUrls = [
        '/',
        '/index.html',
        '/manifest.webmanifest',
        '/icons/icon-192.svg',
        '/icons/icon-512.svg',
        '/wasm/tubecad_kernel.mjs',
        '/wasm/tubecad_kernel.wasm',
      ];
      for (const fileName of Object.keys(bundle)) {
        const norm = '/' + fileName.replace(/\\/g, '/');
        if (!bundleUrls.includes(norm) && !norm.endsWith('.map') && !norm.endsWith('.br')) {
          bundleUrls.push(norm);
        }
      }

      const wasmVer = hashes['tubecad_kernel.wasm']?.sha256.slice(0, 16) ?? 'v1';
      const manifestPayload = {
        schemaVersion: 1,
        cacheVersion: `tubecad-wasm-${wasmVer}`,
        generatedAtIso: new Date().toISOString(),
        assets: hashes,
        precacheUrls: bundleUrls,
      };
      fs.writeFileSync(
        path.join(dstWasmDir, 'kernel-asset-manifest.json'),
        JSON.stringify(manifestPayload, null, 2),
        'utf8'
      );

      const swJs = await compileSwSource(bundleUrls, manifestPayload.cacheVersion);
      fs.writeFileSync(path.join(outDirAbs, 'sw.js'), swJs, 'utf8');
    },
  };
}

export default defineConfig({
  plugins: [tubecadWasmBridgePlugin()],
  worker: {
    format: 'es',
  },
  build: {
    target: 'es2022',
    emptyOutDir: false,
    sourcemap: false,
    assetsInlineLimit: 0,
  },
});
