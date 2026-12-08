# libs/TubeCAD.SubDCore/CMakeLists.txt
# Layer 1 pure C++17 + Eigen3 (EIGEN_MPL2_ONLY) + TubeCAD.Scan Sub-D & Retopo core.
# STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.SubDCore LANGUAGES CXX)

add_subdirectory(thirdparty/opensubdiv)
add_subdirectory(thirdparty/instant-meshes-core)

set(SUBDCORE_SOURCES
    src/SubDCage.cpp
    src/OpenSubdivRefinerHelpers.cpp
    src/OpenSubdivEvaluator.cpp
    src/SubDCageThickener.cpp
    src/ShrinkWrapHelpers.cpp
    src/ShrinkWrapSolver.cpp
    src/ScanRoiTopologyHelpers.cpp
    src/ScanRoiMeshCleaner.cpp
    src/InstantMeshesPostProcess.cpp
    src/InstantMeshesAdapter.cpp
    src/SubDTopoExtrudeAndLoop.cpp
    src/SubDTopoLoopAndSplit.cpp
    src/SubDTopoBridgeFillDissolve.cpp
    src/SubDTopoEditAndDraw.cpp
    src/SubDTopoCreaseFlattenCheck.cpp
    src/SubDTopoSelfIntersection.cpp
    src/SubDSymmetryOps.cpp
    src/SubDFastTessellator.cpp
    src/SubDFastTessellatorDraft.cpp
    src/SubDPrimitivesExt.cpp
    src/SubDObjCodec.cpp
    src/ScanSmartRoiOps.cpp
    src/KeepOutClearanceEngine.cpp
    src/WheelArchEnvelopeBuilder.cpp
    src/ShrinkWrapDeviationAndZones.cpp
    src/SubDCageThickenerHelpers.cpp
    src/SubDWave2DrawOnPlaneHelpers.cpp
    src/SubDWave2Primitives.cpp
    src/SubDAlignGeomOps.cpp
    src/SubDBishopRmfHelper.cpp
    src/SubDCageDeformers.cpp
    src/SubDQuadizeOps.cpp
    src/SubDMultiResLod.cpp
    src/SubDPowerShellHelpers.cpp
    src/SubDPowerShellOps.cpp
    src/SubDDimensionSolver.cpp
)

set(SUBDCORE_HEADERS
    include/TubeCAD/SubDCore/SubDCage.h
    include/TubeCAD/SubDCore/ISubDEvaluator.h
    include/TubeCAD/SubDCore/OpenSubdivEvaluator.h
    include/TubeCAD/SubDCore/SubDCageThickener.h
    include/TubeCAD/SubDCore/ShrinkWrapSolver.h
    include/TubeCAD/SubDCore/ScanRoiMeshCleaner.h
    include/TubeCAD/SubDCore/IQuadRemeshAdapter.h
    include/TubeCAD/SubDCore/InstantMeshesAdapter.h
    include/TubeCAD/SubDCore/SubDTopologyOps.h
    include/TubeCAD/SubDCore/SubDSymmetryOps.h
    include/TubeCAD/SubDCore/SubDFastTessellator.h
    include/TubeCAD/SubDCore/SubDPrimitivesExt.h
    include/TubeCAD/SubDCore/SubDObjCodec.h
    include/TubeCAD/SubDCore/ScanSmartRoiOps.h
    include/TubeCAD/SubDCore/KeepOutClearanceEngine.h
    include/TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h
    include/TubeCAD/SubDCore/SubDWave2Primitives.h
    include/TubeCAD/SubDCore/SubDAlignGeomOps.h
    include/TubeCAD/SubDCore/SubDCageDeformers.h
    include/TubeCAD/SubDCore/SubDQuadizeOps.h
    include/TubeCAD/SubDCore/SubDMultiResLod.h
    include/TubeCAD/SubDCore/SubDPowerShellOps.h
    include/TubeCAD/SubDCore/SubDDimensionSolver.h
    src/OpenSubdivRefinerHelpers.h
    src/ShrinkWrapHelpers.h
    src/ShrinkWrapDeviationAndZones.h
    src/SubDCageThickenerHelpers.h
    src/ScanRoiTopologyHelpers.h
    src/InstantMeshesPostProcess.h
    src/SubDWave2DrawOnPlaneHelpers.h
    src/SubDBishopRmfHelper.h
    src/SubDPowerShellHelpers.h
)

set(TUBECAD_SUBDCORE_HAS_P2 ON PARENT_SCOPE)
set(TUBECAD_SUBDCORE_HAS_P3 ON PARENT_SCOPE)

add_library(TubeCAD.SubDCore STATIC
    ${SUBDCORE_SOURCES}
    ${SUBDCORE_HEADERS}
)

target_include_directories(TubeCAD.SubDCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(TubeCAD.SubDCore
    PUBLIC
        EIGEN_MPL2_ONLY
)

target_link_libraries(TubeCAD.SubDCore
    PUBLIC
        Eigen3::Eigen
        TubeCAD.Scan
    PRIVATE
        tubecad_opensubdiv_cpu
        tubecad_instant_meshes_core
)

set_target_properties(TubeCAD.SubDCore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
)

if(MSVC)
    target_compile_definitions(TubeCAD.SubDCore PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.SubDCore PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
else()
    target_compile_definitions(TubeCAD.SubDCore PRIVATE _USE_MATH_DEFINES)
    if(EMSCRIPTEN)
        target_compile_options(TubeCAD.SubDCore PRIVATE -Oz)
        set(_subd_noexc_sources ${SUBDCORE_SOURCES})
        list(REMOVE_ITEM _subd_noexc_sources src/InstantMeshesAdapter.cpp src/SubDObjCodec.cpp)
        set_source_files_properties(${_subd_noexc_sources} PROPERTIES COMPILE_OPTIONS "-Oz;-fno-exceptions")
    endif()
endif()
