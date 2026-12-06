// tubecad_kernel.d.ts
// TypeScript definitions for TubeCAD Web Lite C++17 Wasm Kernel (SPEC-WEB-P1-v1.0).
// NOTE: With MAXIMUM_MEMORY = 4 GiB, raw WebAssembly i32 pointer/length returns from _tc_* exports
// should always be coerced to unsigned 32-bit numbers via `>>> 0` in JS/TS before indexing HEAPU8!

export type TcKernelInstancePtr = number;
export type WasmPtr = number;

export interface TubeCadEmscriptenFsStat {
  dev: number;
  ino: number;
  mode: number;
  nlink: number;
  uid: number;
  gid: number;
  rdev: number;
  size: number;
  atime: Date;
  mtime: Date;
  ctime: Date;
}

export interface TubeCadEmscriptenAnalyzePathResult {
  isRoot: boolean;
  exists: boolean;
  error: number;
  name: string | null;
  path: string | null;
  object: unknown;
  parentExists: boolean;
  parentPath: string | null;
  parentObject: unknown;
}

export interface TubeCadEmscriptenFs {
  mkdir(path: string, mode?: number): unknown;
  mkdirTree(path: string, mode?: number): void;
  rmdir(path: string): void;
  readdir(path: string): string[];
  unlink(path: string): void;
  rename(oldPath: string, newPath: string): void;
  mount(type: unknown, opts: Record<string, unknown>, mountpoint: string): unknown;
  unmount(mountpoint: string): void;
  syncfs(populate: boolean, callback: (err: unknown) => void): void;
  stat(path: string, dontFollow?: boolean): TubeCadEmscriptenFsStat;
  analyzePath(path: string, dontResolveLastLink?: boolean): TubeCadEmscriptenAnalyzePathResult;
  isDir(mode: number): boolean;
  isFile(mode: number): boolean;
  readFile(path: string, opts: { encoding: 'utf8'; flags?: string }): string;
  readFile(path: string, opts?: { encoding?: 'binary'; flags?: string }): Uint8Array;
  writeFile(path: string, data: Uint8Array | string, opts?: { flags?: string; mode?: number; canOwn?: boolean }): void;
}

export interface TubeCadKernelModule {
  HEAPU8: Uint8Array;
  HEAPU32: Uint32Array;
  HEAPF32: Float32Array;
  FS: TubeCadEmscriptenFs;
  IDBFS: unknown;

  UTF8ToString(ptr: WasmPtr, maxBytesToRead?: number): string;
  stringToUTF8(str: string, outPtr: WasmPtr, maxBytesToWrite: number): number;
  lengthBytesUTF8(str: string): number;

  _malloc(byteLen: number): WasmPtr;
  _free(ptr: WasmPtr): void;

  _tc_abi_version(): number;
  _tc_kernel_create(): TcKernelInstancePtr;
  _tc_kernel_destroy(instance: TcKernelInstancePtr): void;

  _tc_alloc(byteLen: number): WasmPtr;
  _tc_free(ptr: WasmPtr): void;

  _tc_rpc_invoke(instance: TcKernelInstancePtr, reqUtf8Ptr: WasmPtr, reqByteLen: number): number;
  _tc_rpc_push_binary(instance: TcKernelInstancePtr, framePtr: WasmPtr, frameByteLen: number): number;
  _tc_stl_stream_push(
    instance: TcKernelInstancePtr,
    streamId: number,
    rpcRequestId: number,
    chunkIndex: number,
    scratchWith24BytePrefixPtr: WasmPtr,
    chunkByteLen: number
  ): number;

  _tc_last_json_ptr(instance: TcKernelInstancePtr): WasmPtr;
  _tc_last_json_len(instance: TcKernelInstancePtr): number;

  _tc_take_binary_frame_ptr(instance: TcKernelInstancePtr): WasmPtr;
  _tc_take_binary_frame_len(instance: TcKernelInstancePtr): number;
  _tc_clear_binary_frame(instance: TcKernelInstancePtr): void;

  _tc_verify_wasm_eh_guard(instance: TcKernelInstancePtr): number;
  _tc_verify_slvs_fatal_recovery(instance: TcKernelInstancePtr): number;
}

export interface CreateTubeCadKernelOptions {
  wasmBinary?: ArrayBuffer | Uint8Array;
  locateFile?: (path: string, scriptDirectory: string) => string;
  instantiateWasm?: (
    imports: WebAssembly.Imports,
    successCallback: (instance: WebAssembly.Instance, module?: WebAssembly.Module) => void
  ) => WebAssembly.Exports | Record<string, never>;
  print?: (text: string) => void;
  printErr?: (text: string) => void;
  onAbort?: (what: unknown) => void;
}

export default function createTubeCadKernel(
  options?: CreateTubeCadKernelOptions
): Promise<TubeCadKernelModule>;
