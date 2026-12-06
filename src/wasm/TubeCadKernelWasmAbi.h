// src/wasm/TubeCadKernelWasmAbi.h
// Narrow 15-Function C ABI Boundary for TubeCAD Web Lite Kernel (SPEC-WEB-P1-v1.0, ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <cstddef>
#include <cstdint>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define TC_WASM_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define TC_WASM_EXPORT
#endif

extern "C" {

// Opaque handle encapsulating an isolated SandboxRpcServer + last JSON/Binary response buffers.
struct TcKernelInstance;

// Safety bounds preventing 32-bit unsigned wraparound & signed qsizetype (PTRDIFF_MAX = 0x7FFFFFFF) overflow:
inline constexpr std::uint32_t kTcWasmAbiVersion         = 0x00010000U;
inline constexpr std::uint32_t kMaxWasmSingleAllocBytes  = 512U * 1024U * 1024U; // 512 MiB
inline constexpr std::uint32_t kMaxWasmRpcFrameBytes     =  64U * 1024U * 1024U; //  64 MiB

// 1. Returns C ABI protocol version (0x00010000U for Web-P1 v1.0).
TC_WASM_EXPORT std::uint32_t tc_abi_version() noexcept;

// 2. Creates an isolated kernel session with setHostFilesystemRestricted(true, "/workspace").
TC_WASM_EXPORT TcKernelInstance* tc_kernel_create() noexcept;

// 3. Destroys the kernel session, freeing all B-Rep shapes, ScanBvh, StlStreamIngestor and response buffers.
TC_WASM_EXPORT void tc_kernel_destroy(TcKernelInstance* instance) noexcept;

// 4. Allocates 16-byte-aligned linear memory for JS -> Wasm input payloads (returns 0 if byteLen == 0 or > 512 MiB).
TC_WASM_EXPORT std::uint8_t* tc_alloc(std::uint32_t byteLen) noexcept;

// 5. Frees memory allocated by tc_alloc (null-safe).
TC_WASM_EXPORT void tc_free(std::uint8_t* ptr) noexcept;

// 6. Executes a UTF-8 JSON-RPC 2.0 request via SandboxRpcServer; validates [reqUtf8Ptr, reqUtf8Ptr + reqByteLen)
//    against live Wasm linear memory bounds, moves any TCMS/TCEX binary attachment into instance state, stores
//    compact UTF-8 JSON response, and returns byte length (0 for valid Notification).
TC_WASM_EXPORT std::uint32_t tc_rpc_invoke(
    TcKernelInstance* instance,
    const std::uint8_t* reqUtf8Ptr,
    std::uint32_t reqByteLen) noexcept;

// 7. Pushes a complete TCSB v1 binary frame (24-byte TcsbHeaderV1 + payload, <= 24B + 64 MiB) zero-copy after
//    validating [framePtr, framePtr + frameByteLen) against live Wasm linear memory bounds.
TC_WASM_EXPORT std::uint32_t tc_rpc_push_binary(
    TcKernelInstance* instance,
    const std::uint8_t* framePtr,
    std::uint32_t frameByteLen) noexcept;

// 8. Zero-copy 16 MiB STL chunk fast-path: validates chunkByteLen <= 64 MiB and [scratchPtr, scratchPtr + 24 + len)
//    against live Wasm linear memory bounds, writes 24-byte TcsbHeaderV1 in-place at scratchWith24BytePrefixPtr[0..23],
//    then invokes SandboxRpcServer::handleBinaryFrame without copying payload.
TC_WASM_EXPORT std::uint32_t tc_stl_stream_push(
    TcKernelInstance* instance,
    std::uint32_t streamId,
    std::uint32_t rpcRequestId,
    std::uint32_t chunkIndex,
    std::uint8_t* scratchWith24BytePrefixPtr,
    std::uint32_t chunkByteLen) noexcept;

// 9 & 10. Pointer and byte length of the most recent UTF-8 JSON-RPC response on instance.
TC_WASM_EXPORT const std::uint8_t* tc_last_json_ptr(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT std::uint32_t tc_last_json_len(const TcKernelInstance* instance) noexcept;

// 11, 12 & 13. Access and immediate release of the 8-byte-aligned binary attachment (TCMS v1 or TCEX v1 STEP/DXF).
TC_WASM_EXPORT const std::uint8_t* tc_take_binary_frame_ptr(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT std::uint32_t tc_take_binary_frame_len(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT void tc_clear_binary_frame(TcKernelInstance* instance) noexcept;

// 14. Hardware Wasm Exception Handling & OCCT No_Exception Absence Self-Test (gp_Dir(0,0,0) -> gp_VectorWithNullMagnitude).
TC_WASM_EXPORT std::int32_t tc_verify_wasm_eh_guard(TcKernelInstance* instance) noexcept;

// 15. SolveSpace SlvsFatalErrorException + SlvsLinearArena Recovery Self-Test under -fwasm-exceptions.
TC_WASM_EXPORT std::int32_t tc_verify_slvs_fatal_recovery(TcKernelInstance* instance) noexcept;

} // extern "C"
