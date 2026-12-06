// apps/web-lite/tests/e2e/helpers/stlFixtures.ts
import { expect, type Page } from '@playwright/test';

/**
 * Generates an in-RAM binary STL wavy chassis mounting surface around Z = zBase + waveAmp * sin(x/40) * cos(y/40)
 * over [-halfExt .. +halfExt]^2 so:
 *  - Fit Plane at (0,0,zBase) converges cleanly with sub-mm RMS
 *  - Live Section Slice at Y=0 produces a clean polyline
 *  - Extrude UpToStl from Front (Z=0) molds directly onto the curved Z~45mm STL surface!
 */
export function buildWavyChassisBinaryStl(gridN = 40, halfExt = 120, zBase = 45, waveAmp = 1.2): Buffer {
  const triCount = gridN * gridN * 2;
  const buf = Buffer.alloc(84 + triCount * 50);
  buf.write('TubeCAD Web-P2 Wavy Chassis STL', 0, 'ascii');
  buf.writeUInt32LE(triCount, 80);

  const zAt = (x: number, y: number) => zBase + waveAmp * Math.sin(x / 45) * Math.cos(y / 45);

  let off = 84;
  const writeTri = (ax: number, ay: number, az: number, bx: number, by: number, bz: number, cx: number, cy: number, cz: number) => {
    const ux = bx - ax, uy = by - ay, uz = bz - az;
    const vx = cx - ax, vy = cy - ay, vz = cz - az;
    let nx = uy * vz - uz * vy;
    let ny = uz * vx - ux * vz;
    let nz = ux * vy - uy * vx;
    const len = Math.hypot(nx, ny, nz) || 1;
    nx /= len; ny /= len; nz /= len;

    buf.writeFloatLE(nx, off + 0); buf.writeFloatLE(ny, off + 4); buf.writeFloatLE(nz, off + 8);
    buf.writeFloatLE(ax, off + 12); buf.writeFloatLE(ay, off + 16); buf.writeFloatLE(az, off + 20);
    buf.writeFloatLE(bx, off + 24); buf.writeFloatLE(by, off + 28); buf.writeFloatLE(bz, off + 32);
    buf.writeFloatLE(cx, off + 36); buf.writeFloatLE(cy, off + 40); buf.writeFloatLE(cz, off + 44);
    buf.writeUInt16LE(0, off + 48);
    off += 50;
  };

  for (let iy = 0; iy < gridN; iy++) {
    const y0 = -halfExt + (2 * halfExt * iy) / gridN;
    const y1 = -halfExt + (2 * halfExt * (iy + 1)) / gridN;
    for (let ix = 0; ix < gridN; ix++) {
      const x0 = -halfExt + (2 * halfExt * ix) / gridN;
      const x1 = -halfExt + (2 * halfExt * (ix + 1)) / gridN;
      const z00 = zAt(x0, y0), z10 = zAt(x1, y0), z01 = zAt(x0, y1), z11 = zAt(x1, y1);
      writeTri(x0, y0, z00, x1, y0, z10, x1, y1, z11);
      writeTri(x0, y0, z00, x1, y1, z11, x0, y1, z01);
    }
  }
  return buf;
}

export async function waitForTubeCadBoot(page: Page, urlPath = '/?fresh=1'): Promise<void> {
  const pageErrors: string[] = [];
  page.on('pageerror', (err) => pageErrors.push(err.message));

  await page.goto(urlPath);
  await page.waitForFunction(() => Boolean(window.__TUBECAD__?.ready), undefined, { timeout: 30000 });
  expect(pageErrors).toEqual([]);

  const isolated = await page.evaluate(() => window.crossOriginIsolated);
  expect(isolated).toBe(false);
}

/**
 * Projects an exact 3D world point [x, y, z] through the live Three.js activeCamera
 * into client (x, y) pixel coordinates on the WebGL2 canvas for real mouse clicks/drags!
 */
export async function projectWorldToClient(
  page: Page,
  worldPt: readonly [number, number, number]
): Promise<{ x: number; y: number }> {
  return page.evaluate(([wx, wy, wz]) => {
    const tc = window.__TUBECAD__!;
    const sceneMgr = tc.shell.sceneMgr;
    sceneMgr.renderImmediate();
    const cam = sceneMgr.cameraCtrl.activeCamera;
    cam.updateMatrixWorld(true);
    cam.updateProjectionMatrix();

    const rect = sceneMgr.renderer.domElement.getBoundingClientRect();
    const e = cam.matrixWorldInverse.elements;
    const vx = e[0]! * wx + e[4]! * wy + e[8]! * wz + e[12]!;
    const vy = e[1]! * wx + e[5]! * wy + e[9]! * wz + e[13]!;
    const vz = e[2]! * wx + e[6]! * wy + e[10]! * wz + e[14]!;
    const vw = e[3]! * wx + e[7]! * wy + e[11]! * wz + e[15]!;

    const p = cam.projectionMatrix.elements;
    const cx = p[0]! * vx + p[4]! * vy + p[8]! * vz + p[12]! * vw;
    const cy = p[1]! * vx + p[5]! * vy + p[9]! * vz + p[13]! * vw;
    const cw = p[3]! * vx + p[7]! * vy + p[11]! * vz + p[15]! * vw;
    const ndcX = cx / cw;
    const ndcY = cy / cw;

    return {
      x: rect.left + (ndcX * 0.5 + 0.5) * rect.width,
      y: rect.top + (0.5 - ndcY * 0.5) * rect.height,
    };
  }, worldPt);
}
