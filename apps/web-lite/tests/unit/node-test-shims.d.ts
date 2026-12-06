// apps/web-lite/tests/unit/node-test-shims.d.ts
// Minimal ambient declarations for Node built-in modules used exclusively in Vitest unit tests (0 extra npm deps).

declare module 'node:path' {
  export function resolve(...paths: string[]): string;
  export function join(...paths: string[]): string;
  const pathMod: { resolve: typeof resolve; join: typeof join };
  export default pathMod;
}

declare module 'node:url' {
  export function fileURLToPath(url: string | URL): string;
}

declare module 'node:fs' {
  export function existsSync(p: string): boolean;
  export function readFileSync(p: string, enc: 'utf8'): string;
  export function readFileSync(p: string): Uint8Array;
  const fsMod: { existsSync: typeof existsSync; readFileSync: typeof readFileSync };
  export default fsMod;
}

declare module 'node:child_process' {
  export function execFileSync(
    file: string,
    args: readonly string[],
    opts?: { encoding?: 'utf8'; maxBuffer?: number }
  ): string;
}

declare module 'node:zlib' {
  export function inflateSync(buf: Uint8Array): Uint8Array;
  const zlibMod: { inflateSync: typeof inflateSync };
  export default zlibMod;
}

declare module 'node:net' {
  export interface AddressInfo {
    address: string;
    family: string;
    port: number;
  }
}

declare module 'node:http' {
  import type { AddressInfo } from 'node:net';
  export type IncomingHttpHeaders = Record<string, string | string[] | undefined>;
  export interface IncomingMessage {
    url?: string;
    method?: string;
    headers: IncomingHttpHeaders;
    on(event: 'data', listener: (chunk: Uint8Array) => void): this;
    on(event: 'end', listener: () => void): this;
  }
  export interface ServerResponse {
    writeHead(statusCode: number, headers?: Record<string, string>): this;
    end(data?: string): this;
  }
  export interface Server {
    listen(port: number, host: string, cb: () => void): this;
    address(): AddressInfo | string | null;
    close(cb?: () => void): this;
  }
  export function createServer(handler: (req: IncomingMessage, res: ServerResponse) => void): Server;
  const httpMod: { createServer: typeof createServer };
  export default httpMod;
}
