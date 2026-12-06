# libs/TubeCAD.SubDCore/thirdparty/instant-meshes-core/CMakeLists.txt
# Stripped headless core of wjakob/instant-meshes (BSD-3):
#   - REMOVED: bvh.cpp (tbb::task), ext/pss, Optimizer (std::thread), batch.cpp, meshio.cpp, GUI
#   - REPLACED: TubeCAD::Scan::ScanBvh adapter + oneTBB 2021 / Emscripten WASM single-thread shim
cmake_minimum_required(VERSION 3.20)

set(IM_CORE_SOURCES
    src/adjacency.cpp
    src/cleanup.cpp
    src/dedge.cpp
    src/extract.cpp
    src/field.cpp
    src/hierarchy.cpp
    src/meshstats.cpp
    src/normal.cpp
    src/reorder.cpp
    src/subdivide.cpp
)
if(NOT EMSCRIPTEN)
    list(APPEND IM_CORE_SOURCES src/smoothcurve.cpp)
endif()

add_library(tubecad_instant_meshes_core STATIC ${IM_CORE_SOURCES})

target_include_directories(tubecad_instant_meshes_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)

target_link_libraries(tubecad_instant_meshes_core
    PUBLIC
        Eigen3::Eigen
        TubeCAD.Scan
)

if(NOT EMSCRIPTEN)
    # Locate oneTBB 2021.13.0 from TubeCAD private SDK (OCCT_3RDPARTY_DIR)
    set(_tbb_hint "${OCCT_3RDPARTY_DIR}/tbb-2021.13.0-x64/lib/cmake/TBB")
    if(EXISTS "${_tbb_hint}/TBBConfig.cmake")
        set(TBB_DIR "${_tbb_hint}" CACHE PATH "" FORCE)
        find_package(TBB CONFIG REQUIRED)
        target_link_libraries(tubecad_instant_meshes_core PUBLIC TBB::tbb)
        target_compile_definitions(tubecad_instant_meshes_core PUBLIC TUBECAD_IM_USE_ONETBB=1)
        message(STATUS "TubeCAD.SubDCore: instant-meshes-core using oneTBB from ${_tbb_hint}")
    else()
        message(WARNING "TubeCAD.SubDCore: oneTBB not found at ${_tbb_hint}; using sequential fallback.")
    endif()
else()
    message(STATUS "TubeCAD.SubDCore: instant-meshes-core using Emscripten single-thread WASM shim (0 threads)")
endif()

set_target_properties(tubecad_instant_meshes_core PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
)

if(MSVC)
    target_compile_definitions(tubecad_instant_meshes_core PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    target_compile_options(tubecad_instant_meshes_core PRIVATE /W0)
    set_property(TARGET tubecad_instant_meshes_core PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
else()
    target_compile_definitions(tubecad_instant_meshes_core PRIVATE _USE_MATH_DEFINES)
    target_compile_options(tubecad_instant_meshes_core PRIVATE -w)
    if(EMSCRIPTEN)
        target_compile_options(tubecad_instant_meshes_core PRIVATE -Oz)
    endif()
endif()
