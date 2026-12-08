# libs/TubeCAD.SurfaceBRep/CMakeLists.txt
# Layer 2 pure headless OCCT 7.9.0 Sub-D to NURBS B-Rep & Surface Ops library.
# STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui (and ZERO QtCore!).
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.SurfaceBRep LANGUAGES CXX)

set(SURFACEBREP_SOURCES
    src/OcctPatchPacking.cpp
    src/OcctEvG1Refiner.cpp
    src/OcctFaceProvenanceTracker.cpp
    src/OcctPatchBridge.cpp
    src/OcctCadBoundaryMatcher.cpp
    src/OcctCadG2Helpers.cpp
    src/OcctCadG2CurvatureMatcher.cpp
    src/OcctSubD3DCurveExtractor.cpp
    src/OcctCadDeleteAndKnit.cpp
    src/OcctFootprintValidator.cpp
    src/OcctSketchCurveValidator.cpp
    src/OcctCutStripBuilder.cpp
    src/OcctSeamGapMeasurer.cpp
    src/PanelUidMatcher.cpp
    src/OcctTrimSplitCommon.cpp
    src/OcctSurfaceTrimSplitOps.cpp
    src/OcctSurfaceSplitPanelsOps.cpp
    src/SurfaceBRepMetrics.cpp
    src/SurfaceBRepOps.cpp
)

set(SURFACEBREP_HEADERS
    include/TubeCAD/SurfaceBRep/ISubDToBRepBridge.h
    include/TubeCAD/SurfaceBRep/OcctPatchBridge.h
    include/TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h
    include/TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h
    include/TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h
    include/TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h
    include/TubeCAD/SurfaceBRep/SurfaceBRepOps.h
    src/OcctPatchPacking.h
    src/OcctEvG1Refiner.h
    src/OcctCadG2Helpers.h
    src/OcctFaceProvenanceTracker.h
    src/OcctFootprintValidator.h
    src/OcctCutStripBuilder.h
    src/PanelUidMatcher.h
    src/OcctTrimSplitCommon.h
)

add_library(TubeCAD.SurfaceBRep STATIC
    ${SURFACEBREP_SOURCES}
    ${SURFACEBREP_HEADERS}
)

target_include_directories(TubeCAD.SurfaceBRep
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
        ${OpenCASCADE_INCLUDE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.SurfaceBRep
    PUBLIC
        TubeCAD.SubDCore
        Eigen3::Eigen
        TKernel
        TKMath
        TKG2d
        TKG3d
        TKGeomBase
        TKGeomAlgo
        TKBRep
        TKTopAlgo
        TKPrim
        TKBO
        TKBool
        TKOffset
        TKShHealing
        TKMesh
        TKFillet
        TKDESTEP
        TKXSBase
)

set_target_properties(TubeCAD.SurfaceBRep PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
)

if(MSVC)
    target_compile_definitions(TubeCAD.SurfaceBRep PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.SurfaceBRep PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
else()
    target_compile_definitions(TubeCAD.SurfaceBRep PRIVATE _USE_MATH_DEFINES)
    if(EMSCRIPTEN)
        target_compile_options(TubeCAD.SurfaceBRep PRIVATE -Oz)
    endif()
endif()
