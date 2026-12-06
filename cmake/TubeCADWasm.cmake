# cmake/TubeCADWasm.cmake
# Isolated WebAssembly (Emscripten 3.1.56) CMake Graph for TubeCAD Layer 1-2 + C ABI Bridge (SPEC-WEB-P1-v1.0).
# Zero impact on Desktop MSVC x64 build (included only under if(EMSCRIPTEN) + return()).

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "TubeCADWasm.cmake must only be included when compiling under Emscripten.")
endif()

set(TUBECAD_WASM_SDK_ROOT "${CMAKE_SOURCE_DIR}/out/wasm-sdk/install" CACHE PATH "Root of installed Wasm static SDK")
set(TUBECAD_WASM_DIST_DIR "${CMAKE_SOURCE_DIR}/out/wasm-sdk/dist" CACHE PATH "Output directory for tubecad_kernel.{mjs,wasm}")
set(TUBECAD_WASM_MAX_MEMORY "4294967296" CACHE STRING "Maximum Wasm linear memory ceiling in bytes")

if(NOT QT_HOST_PATH)
    set(QT_HOST_PATH "${CMAKE_SOURCE_DIR}/out/mini-cad-sdk/20261108_p1_01/qt" CACHE PATH "Host Qt6 tools root" FORCE)
endif()
if(NOT QT_HOST_PATH_CMAKE_DIR)
    set(QT_HOST_PATH_CMAKE_DIR "${QT_HOST_PATH}/lib/cmake" CACHE PATH "Host Qt6 CMake config root" FORCE)
endif()

foreach(_req_path
    "${TUBECAD_WASM_SDK_ROOT}/eigen3/share/eigen3/cmake/Eigen3Config.cmake"
    "${TUBECAD_WASM_SDK_ROOT}/qt-wasm/lib/cmake/Qt6/Qt6Config.cmake"
    "${TUBECAD_WASM_SDK_ROOT}/occt-wasm/lib/cmake/opencascade/OpenCASCADEConfig.cmake"
)
    if(NOT EXISTS "${_req_path}")
        message(FATAL_ERROR "TubeCADWasm.cmake: Required Wasm SDK artifact missing: ${_req_path}. Run tools/wasm-build/Build-WasmSdk.ps1 first.")
    endif()
endforeach()

# Unified Wasm ABI Contract across all Layer 1-2 static targets and C ABI bridge
enable_language(C)
list(PREPEND CMAKE_PREFIX_PATH
    "${TUBECAD_WASM_SDK_ROOT}/qt-wasm"
    "${TUBECAD_WASM_SDK_ROOT}/occt-wasm"
    "${TUBECAD_WASM_SDK_ROOT}/eigen3"
)
list(PREPEND CMAKE_FIND_ROOT_PATH
    "${TUBECAD_WASM_SDK_ROOT}/qt-wasm"
    "${TUBECAD_WASM_SDK_ROOT}/occt-wasm"
    "${TUBECAD_WASM_SDK_ROOT}/eigen3"
    "${QT_HOST_PATH}"
)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)

add_compile_options(
    "-O3"
    "-flto"
    "-fwasm-exceptions"
    "-msimd128"
)
add_compile_definitions(
    NDEBUG
    _USE_MATH_DEFINES
)

# 1. Qt 6.8.3 Core static headless Wasm (activates host moc.exe + cmake_automoc_parser.exe)
set(Qt6_DIR "${TUBECAD_WASM_SDK_ROOT}/qt-wasm/lib/cmake/Qt6" CACHE PATH "" FORCE)
find_package(Qt6 6.8.3 EXACT CONFIG REQUIRED COMPONENTS Core)

# Strip Emscripten FETCH=1 and MAX_WEBGL_VERSION=2 from Qt6::Platform INTERFACE_LINK_OPTIONS
foreach(_qt_tgt Qt6::Platform Qt6::Core)
    if(TARGET ${_qt_tgt})
        get_target_property(_qt_link_opts ${_qt_tgt} INTERFACE_LINK_OPTIONS)
        if(_qt_link_opts)
            list(FILTER _qt_link_opts EXCLUDE REGEX "(FETCH=1|MAX_WEBGL_VERSION|STACK_SIZE=)")
            set_target_properties(${_qt_tgt} PROPERTIES INTERFACE_LINK_OPTIONS "${_qt_link_opts}")
        endif()
    endif()
endforeach()

# 2. OCCT 7.9.0 static headless Wasm (topological target import + strict No_Exception prohibition)
set(OpenCASCADE_DIR "${TUBECAD_WASM_SDK_ROOT}/occt-wasm/lib/cmake/opencascade" CACHE PATH "" FORCE)
file(READ "${OpenCASCADE_DIR}/OpenCASCADECompileDefinitionsAndFlags-release.cmake" _occt_rel_flags)
if(_occt_rel_flags MATCHES "No_Exception")
    message(FATAL_ERROR "TubeCADWasm.cmake: FORBIDDEN -DNo_Exception detected in ${OpenCASCADE_DIR}/OpenCASCADECompileDefinitionsAndFlags-release.cmake!")
endif()

file(READ "${OpenCASCADE_DIR}/OpenCASCADEConfig.cmake" _occt_cfg_text)
if(_occt_cfg_text MATCHES "set \\(OpenCASCADE_MODULES [^\\)]*Visualization")
    find_package(OpenCASCADE 7.9.0 EXACT CONFIG REQUIRED COMPONENTS
        FoundationClasses ModelingData ModelingAlgorithms Visualization ApplicationFramework DataExchange)
else()
    find_package(OpenCASCADE 7.9.0 EXACT CONFIG REQUIRED COMPONENTS
        FoundationClasses ModelingData ModelingAlgorithms)
    foreach(_extra_targets
        "${OpenCASCADE_DIR}/OpenCASCADEVisualizationTargets.cmake"
        "${OpenCASCADE_DIR}/OpenCASCADEApplicationFrameworkTargets.cmake"
        "${OpenCASCADE_DIR}/OpenCASCADEDataExchangeTargets.cmake"
    )
        if(EXISTS "${_extra_targets}")
            include("${_extra_targets}")
        endif()
    endforeach()
endif()

if( OpenCASCADE_CXX_FLAGS_RELEASE MATCHES "No_Exception" OR OpenCASCADE_CXX_FLAGS MATCHES "No_Exception" )
    message(FATAL_ERROR "TubeCADWasm.cmake: OpenCASCADE_CXX_FLAGS contains forbidden No_Exception!")
endif()

foreach(_mandatory_tk
    TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep
    TKGeomAlgo TKTopAlgo TKPrim TKShHealing TKBO TKBool TKFillet TKOffset TKMesh TKHLR
    TKService TKV3d TKCDF TKLCAF TKCAF TKVCAF TKDE TKXSBase TKXCAF TKDESTEP TKDESTL
)
    if(NOT TARGET ${_mandatory_tk})
        message(FATAL_ERROR "TubeCADWasm.cmake: Missing mandatory OCCT imported target '${_mandatory_tk}'.")
    endif()
endforeach()

# 3. Eigen 3.4.0 header-only
set(Eigen3_DIR "${TUBECAD_WASM_SDK_ROOT}/eigen3/share/eigen3/cmake" CACHE PATH "" FORCE)
find_package(Eigen3 3.4.0 EXACT CONFIG REQUIRED)

# 4. SolveSpace with pure C++17 SlvsLinearArena (no mimalloc)
set(TUBECAD_USE_SOLVESPACE ON CACHE BOOL "" FORCE)
set(TUBECAD_SLVS_LINEAR_ARENA ON CACHE BOOL "" FORCE)
set(TUBECAD_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# 5. Pure Layer 1-2 Subdirectories in Topological Order (ZERO VTK, ZERO QtGui, ZERO QtWidgets)
add_subdirectory(libs/TubeCAD.Scan)
add_subdirectory(libs/TubeCAD.Geometry)
add_subdirectory(libs/TubeCAD.Solver)
add_subdirectory(libs/TubeCAD.Parametric)
add_subdirectory(libs/TubeCAD.SubDCore)
add_subdirectory(libs/TubeCAD.SurfaceBRep)
add_subdirectory(libs/TubeCAD.Model)
add_subdirectory(libs/TubeCAD.TubeCore)
add_subdirectory(libs/TubeCAD.SheetMetalCore)
add_subdirectory(libs/TubeCAD.Workspace)

# 6. Narrow 15-Function C ABI Executable Module (tubecad_kernel.{mjs,wasm})
add_subdirectory(src/wasm)

# 7. Optional isolated Surface/Sub-D POC WASM compile & bundle-size delta verification (OFF by default)
option(TUBECAD_WASM_SURFACE_POC "Build isolated Surface/Sub-D POC libs and delta probe" OFF)
if(TUBECAD_WASM_SURFACE_POC)
    set(TUBECAD_SURFACE_POC_WASM_DIR "${CMAKE_SOURCE_DIR}/debug_output/surface-poc/wasm-dist" CACHE PATH "Output dir for Surface POC wasm delta check")
    add_executable(tubecad_kernel_surface_poc_wasm
        src/wasm/TubeCadKernelWasmAbi.cpp
        src/wasm/TubeCadKernelWasmAbi.h
        src/wasm/WasmPosixSignalShim.cpp
        tests/Wasm/surface_poc_wasm_probe.cpp
    )
    target_include_directories(tubecad_kernel_surface_poc_wasm PRIVATE
        ${CMAKE_SOURCE_DIR}/src/wasm
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/src
    )
    target_link_libraries(tubecad_kernel_surface_poc_wasm PRIVATE
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Workspace
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Parametric
        TubeCAD.Solver
        $<TARGET_NAME_IF_EXISTS:slvs>
        TubeCAD.Geometry
        TubeCAD.Scan
        Qt6::Core
        embind
    )
    if(TUBECAD_SUBDCORE_HAS_P2)
        target_compile_definitions(tubecad_kernel_surface_poc_wasm PRIVATE TUBECAD_SURFACE_POC_HAS_P2=1)
    endif()
    if(TUBECAD_SUBDCORE_HAS_P3)
        target_compile_definitions(tubecad_kernel_surface_poc_wasm PRIVATE TUBECAD_SURFACE_POC_HAS_P3=1)
    endif()
    set_target_properties(tubecad_kernel_surface_poc_wasm PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        AUTOMOC OFF
        OUTPUT_NAME "tubecad_kernel_surface_poc"
        SUFFIX ".mjs"
        RUNTIME_OUTPUT_DIRECTORY "${TUBECAD_SURFACE_POC_WASM_DIR}"
        qt_no_entrypoint TRUE
    )
    target_link_options(tubecad_kernel_surface_poc_wasm PRIVATE
        "-O3" "-flto" "-Wl,--lto-O3" "-fwasm-exceptions" "-msimd128" "-Wl,--gc-sections"
        "-Wl,-u,htons" "-Wl,-u,ntohs" "-Wl,-u,htonl" "-Wl,-u,ntohl" "-Wl,-u,fileno" "-Wl,-u,_emscripten_timeout"
        "--no-entry"
        "SHELL:-sMODULARIZE=1"
        "SHELL:-sEXPORT_ES6=1"
        "SHELL:-sEXPORT_NAME=createTubeCadKernelSurfacePoc"
        "SHELL:-sENVIRONMENT=web,worker,node"
        "SHELL:-sFETCH=0"
        "SHELL:-sSUPPORT_LONGJMP=0"
        "SHELL:-sALLOW_MEMORY_GROWTH=1"
        "SHELL:-sINITIAL_MEMORY=67108864"
        "SHELL:-sMAXIMUM_MEMORY=${TUBECAD_WASM_MAX_MEMORY}"
        "SHELL:-sSTACK_SIZE=5242880"
        "SHELL:-sFILESYSTEM=1"
        "-lidbfs.js"
        "SHELL:-sEXPORTED_FUNCTIONS=_malloc,_free,_tc_abi_version,_tc_kernel_create,_tc_kernel_destroy,_tc_alloc,_tc_free,_tc_rpc_invoke,_tc_rpc_push_binary,_tc_stl_stream_push,_tc_last_json_ptr,_tc_last_json_len,_tc_take_binary_frame_ptr,_tc_take_binary_frame_len,_tc_clear_binary_frame,_tc_verify_wasm_eh_guard,_tc_verify_slvs_fatal_recovery,_tc_surface_poc_smoke"
        "SHELL:-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,HEAPF32,UTF8ToString,stringToUTF8,lengthBytesUTF8,FS,IDBFS"
    )
endif()

message(STATUS "")
message(STATUS "=== TubeCAD WebAssembly Kernel Configuration ===")
message(STATUS "  Qt6 Core Wasm:   ${Qt6_VERSION} (${Qt6_DIR})")
message(STATUS "  OCCT Wasm:       ${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}.${OpenCASCADE_MAINTENANCE_VERSION} (${OpenCASCADE_DIR})")
message(STATUS "  Eigen3:          ${Eigen3_VERSION}")
message(STATUS "  Max Wasm Memory: ${TUBECAD_WASM_MAX_MEMORY} bytes")
message(STATUS "  Dist Output Dir: ${TUBECAD_WASM_DIST_DIR}")
message(STATUS "================================================")
