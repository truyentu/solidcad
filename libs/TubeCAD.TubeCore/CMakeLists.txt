# libs/TubeCAD.TubeCore/CMakeLists.txt
# Layer 2 pure headless tube frame, CLR validation, 4-axis laser ID/OD notch & auto-notch kernel
# STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.TubeCore LANGUAGES CXX)

set(TUBECORE_SOURCES
    src/TubeDieCatalog.cpp
    src/TubeBentValidator.cpp
    src/TubeFrameModel.cpp
    src/TubeNotchReplay.cpp
    src/TubeFrameCodec.cpp
    src/TubeNotchHistoryCodec.h
    src/TubeNotchHistoryCodec.cpp
    src/TubeFeatureHistory.cpp
    src/TubeSolidBuilder.cpp
    src/TubeSectionProfileBuilder.cpp
    src/TubeNotchRadialMath.h
    src/TubeCenterlineProximity.cpp
    src/TubeNotchRadialMath.cpp
    src/TubeNotchEngine.cpp
    src/TubeNotchProfileAndPreview.cpp
    src/AutoNotchSolver.cpp
    src/TubeFabGeomHelpers.h
    src/TubeFabGeomHelpers.cpp
    src/TubeDfmMeshHelpers.h
    src/TubeDfmMeshHelpers.cpp
    src/CornerGussetAndTabSlot.cpp
    src/TabAndSlotAutoFrame.cpp
    src/TubeEndCapBuilder.cpp
    src/WeldingJigStlBuilder.cpp
    src/TubeDfmClearance.cpp
    src/CutListGenerator.cpp
    src/ShopPackZipWriter.cpp
    src/ShopPackExporter.cpp
)

set(TUBECORE_HEADERS
    include/TubeCAD/TubeCore/TubeDieCatalog.h
    include/TubeCAD/TubeCore/TubeFrameModel.h
    include/TubeCAD/TubeCore/TubeNotchHistory.h
    include/TubeCAD/TubeCore/TubeFrameCodec.h
    include/TubeCAD/TubeCore/TubeFeatureHistory.h
    include/TubeCAD/TubeCore/TubeSolidBuilder.h
    include/TubeCAD/TubeCore/TubeSectionProfileBuilder.h
    include/TubeCAD/TubeCore/TubeNotchEngine.h
    include/TubeCAD/TubeCore/TubeNotchProfileAndPreview.h
    include/TubeCAD/TubeCore/AutoNotchSolver.h
    include/TubeCAD/TubeCore/CornerGussetAndTabSlot.h
    include/TubeCAD/TubeCore/TabAndSlotAutoFrame.h
    include/TubeCAD/TubeCore/TubeEndCapBuilder.h
    include/TubeCAD/TubeCore/WeldingJigStlBuilder.h
    include/TubeCAD/TubeCore/TubeDfmClearance.h
    include/TubeCAD/TubeCore/CutListGenerator.h
    include/TubeCAD/TubeCore/ShopPackZipWriter.h
    include/TubeCAD/TubeCore/ShopPackExporter.h
)

add_library(TubeCAD.TubeCore STATIC
    ${TUBECORE_SOURCES}
    ${TUBECORE_HEADERS}
)

target_include_directories(TubeCAD.TubeCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
        ${OpenCASCADE_INCLUDE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.TubeCore
    PUBLIC
        Qt6::Core
        Eigen3::Eigen
        TubeCAD.Geometry
        TubeCAD.Scan
        TubeCAD.Model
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
        TKDESTL
)

set_target_properties(TubeCAD.TubeCore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

if(MSVC)
    target_compile_definitions(TubeCAD.TubeCore PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.TubeCore PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
elseif(EMSCRIPTEN)
    target_compile_options(TubeCAD.TubeCore PRIVATE -Oz)
endif()
