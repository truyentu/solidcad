# src/wasm/CMakeLists.txt
# Emscripten ES6 Module Target producing tubecad_kernel.{mjs,wasm,d.ts} (SPEC-WEB-P1-v1.0).
cmake_minimum_required(VERSION 3.21)

add_executable(tubecad_kernel_wasm
    TubeCadKernelWasmAbi.cpp
    TubeCadKernelWasmAbi.h
    WasmPosixSignalShim.cpp
)

target_include_directories(tubecad_kernel_wasm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/src
)

target_link_libraries(tubecad_kernel_wasm PRIVATE
    TubeCAD.Workspace
    TubeCAD.SheetMetalCore
    TubeCAD.TubeCore
    TubeCAD.Model
    TubeCAD.SurfaceBRep
    TubeCAD.SubDCore
    TubeCAD.Parametric
    TubeCAD.Solver
    $<TARGET_NAME_IF_EXISTS:slvs>
    TubeCAD.Geometry
    TubeCAD.Scan
    Qt6::Core
    embind
)

set_target_properties(tubecad_kernel_wasm PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    OUTPUT_NAME "tubecad_kernel"
    SUFFIX ".mjs"
    RUNTIME_OUTPUT_DIRECTORY "${TUBECAD_WASM_DIST_DIR}"
    qt_no_entrypoint TRUE
)

target_link_options(tubecad_kernel_wasm PRIVATE
    "-O3"
    "-flto"
    "-Wl,--lto-O3"
    "-fwasm-exceptions"
    "-msimd128"
    "-Wl,--gc-sections"
    # Pre-anchor LTO libc bitcode symbols referenced lazily by Emscripten JS socket/FS/timer stubs after LTO:
    "-Wl,-u,htons"
    "-Wl,-u,ntohs"
    "-Wl,-u,htonl"
    "-Wl,-u,ntohl"
    "-Wl,-u,fileno"
    "-Wl,-u,_emscripten_timeout"
    "--no-entry"
    "SHELL:-sMODULARIZE=1"
    "SHELL:-sEXPORT_ES6=1"
    "SHELL:-sEXPORT_NAME=createTubeCadKernel"
    # IMPORTANT: Include 'web' alongside 'worker,node' because Emscripten 3.1.56 tools/link.py:2310
    # checks target_environment_may_be('web') to suppress top-level Node-only `import { createRequire } from 'module'`.
    "SHELL:-sENVIRONMENT=web,worker,node"
    "SHELL:-sFETCH=0"
    "SHELL:-sSUPPORT_LONGJMP=0"
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sINITIAL_MEMORY=67108864"
    "SHELL:-sMAXIMUM_MEMORY=${TUBECAD_WASM_MAX_MEMORY}"
    "SHELL:-sSTACK_SIZE=5242880"
    "SHELL:-sFILESYSTEM=1"
    "-lidbfs.js"
    "SHELL:-sEXPORTED_FUNCTIONS=_malloc,_free,_tc_abi_version,_tc_kernel_create,_tc_kernel_destroy,_tc_alloc,_tc_free,_tc_rpc_invoke,_tc_rpc_push_binary,_tc_stl_stream_push,_tc_last_json_ptr,_tc_last_json_len,_tc_take_binary_frame_ptr,_tc_take_binary_frame_len,_tc_clear_binary_frame,_tc_verify_wasm_eh_guard,_tc_verify_slvs_fatal_recovery"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,HEAPF32,UTF8ToString,stringToUTF8,lengthBytesUTF8,FS,IDBFS"
)

add_custom_command(
    OUTPUT "${TUBECAD_WASM_DIST_DIR}/tubecad_kernel.d.ts"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${TUBECAD_WASM_DIST_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/tubecad_kernel.d.ts"
        "${TUBECAD_WASM_DIST_DIR}/tubecad_kernel.d.ts"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tubecad_kernel.d.ts"
    COMMENT "Syncing tubecad_kernel.d.ts to ${TUBECAD_WASM_DIST_DIR}"
)
add_custom_target(tubecad_kernel_wasm_dts ALL
    DEPENDS "${TUBECAD_WASM_DIST_DIR}/tubecad_kernel.d.ts"
)
add_dependencies(tubecad_kernel_wasm tubecad_kernel_wasm_dts)
