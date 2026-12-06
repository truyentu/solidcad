# libs/TubeCAD.SubDCore/thirdparty/opensubdiv/CMakeLists.txt
# Vendored PixarAnimationStudios/OpenSubdiv v3.8.0 (osd_static_cpu — 47 .cpp, 0 external deps).
# Works identically on MSVC x64 (/MD) and Emscripten 3.1.56 WASM (single-thread).
cmake_minimum_required(VERSION 3.20)

set(OSD_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/opensubdiv")

set(OSD_CPU_SOURCES
    ${OSD_ROOT}/version.cpp
    # sdc (2)
    ${OSD_ROOT}/sdc/crease.cpp
    ${OSD_ROOT}/sdc/typeTraits.cpp
    # vtr (7)
    ${OSD_ROOT}/vtr/fvarLevel.cpp
    ${OSD_ROOT}/vtr/fvarRefinement.cpp
    ${OSD_ROOT}/vtr/level.cpp
    ${OSD_ROOT}/vtr/quadRefinement.cpp
    ${OSD_ROOT}/vtr/refinement.cpp
    ${OSD_ROOT}/vtr/sparseSelector.cpp
    ${OSD_ROOT}/vtr/triRefinement.cpp
    # far (17)
    ${OSD_ROOT}/far/bilinearPatchBuilder.cpp
    ${OSD_ROOT}/far/catmarkPatchBuilder.cpp
    ${OSD_ROOT}/far/error.cpp
    ${OSD_ROOT}/far/loopPatchBuilder.cpp
    ${OSD_ROOT}/far/patchBasis.cpp
    ${OSD_ROOT}/far/patchBuilder.cpp
    ${OSD_ROOT}/far/patchDescriptor.cpp
    ${OSD_ROOT}/far/patchMap.cpp
    ${OSD_ROOT}/far/patchTable.cpp
    ${OSD_ROOT}/far/patchTableFactory.cpp
    ${OSD_ROOT}/far/ptexIndices.cpp
    ${OSD_ROOT}/far/stencilBuilder.cpp
    ${OSD_ROOT}/far/stencilTable.cpp
    ${OSD_ROOT}/far/stencilTableFactory.cpp
    ${OSD_ROOT}/far/topologyDescriptor.cpp
    ${OSD_ROOT}/far/topologyRefiner.cpp
    ${OSD_ROOT}/far/topologyRefinerFactory.cpp
    # bfr (16)
    ${OSD_ROOT}/bfr/faceSurface.cpp
    ${OSD_ROOT}/bfr/faceTopology.cpp
    ${OSD_ROOT}/bfr/faceVertex.cpp
    ${OSD_ROOT}/bfr/hash.cpp
    ${OSD_ROOT}/bfr/irregularPatchBuilder.cpp
    ${OSD_ROOT}/bfr/parameterization.cpp
    ${OSD_ROOT}/bfr/patchTree.cpp
    ${OSD_ROOT}/bfr/patchTreeBuilder.cpp
    ${OSD_ROOT}/bfr/refinerSurfaceFactory.cpp
    ${OSD_ROOT}/bfr/regularPatchBuilder.cpp
    ${OSD_ROOT}/bfr/surface.cpp
    ${OSD_ROOT}/bfr/surfaceData.cpp
    ${OSD_ROOT}/bfr/surfaceFactory.cpp
    ${OSD_ROOT}/bfr/surfaceFactoryCache.cpp
    ${OSD_ROOT}/bfr/tessellation.cpp
    ${OSD_ROOT}/bfr/vertexDescriptor.cpp
    # osd cpu-only (4)
    ${OSD_ROOT}/osd/cpuEvaluator.cpp
    ${OSD_ROOT}/osd/cpuKernel.cpp
    ${OSD_ROOT}/osd/cpuPatchTable.cpp
    ${OSD_ROOT}/osd/cpuVertexBuffer.cpp
)

add_library(tubecad_opensubdiv_cpu STATIC ${OSD_CPU_SOURCES})

target_include_directories(tubecad_opensubdiv_cpu
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

set_target_properties(tubecad_opensubdiv_cpu PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
)

if(MSVC)
    target_compile_definitions(tubecad_opensubdiv_cpu PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    target_compile_options(tubecad_opensubdiv_cpu PRIVATE /W0)
    set_property(TARGET tubecad_opensubdiv_cpu PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
else()
    target_compile_definitions(tubecad_opensubdiv_cpu PRIVATE _USE_MATH_DEFINES)
    target_compile_options(tubecad_opensubdiv_cpu PRIVATE -w)
    if(EMSCRIPTEN)
        target_compile_options(tubecad_opensubdiv_cpu PRIVATE -Oz -fno-exceptions)
    endif()
endif()
