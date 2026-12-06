# libs/TubeCAD.SheetMetalCore/CMakeLists.txt
# Layer 2 pure headless Sheet Metal kernel (Shop Rules, BendMath, Base/Edge/Miter/Hem/Jog Flanges,
# Corners/Reliefs, NormalCut/Etch/TabSlot, STEP BendGraphUnfolder, Press-Brake DFM, Fold Sim, DXF 5-Layer).
# STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.SheetMetalCore LANGUAGES CXX)

set(SHEETMETALCORE_SOURCES
    src/ShopRuleCatalog.cpp
    src/BendMath.cpp
    src/SheetMetalModel.cpp
    src/SheetMetalPoly2D.cpp
    src/SheetMetalOcctHelpers.cpp
    src/BaseFlangeBuilder.cpp
    src/BaseFlangeSketchExtractor.cpp
    src/EdgeFlangeBuilder.cpp
    src/EdgeFlangeScanTrim.cpp
    src/MiterFlangeBuilder.cpp
    src/HemBuilder.cpp
    src/JogAndSketchedBendBuilder.cpp
    src/SketchedBendBuilder.cpp
    src/SheetCornerReliefOps.cpp
    src/StickFontGlyphs.cpp
    src/SheetCutEtchNotchOps.cpp
    src/SheetTabAndSlotBridge.cpp
    src/BendGraphStepHelpers.cpp
    src/BendGraphUnfolder.cpp
    src/FlatPatternUnion2D.cpp
    src/FlatPatternEngine.cpp
    src/PressBrakeDfmEngine.cpp
    src/FoldSimulationEngine.cpp
    src/SheetMetalDxfExporter.cpp
    src/SheetMetalCodecState.cpp
    src/SheetMetalCodec.cpp
)

set(SHEETMETALCORE_HEADERS
    include/TubeCAD/SheetMetalCore/ShopRuleCatalog.h
    include/TubeCAD/SheetMetalCore/BendMath.h
    include/TubeCAD/SheetMetalCore/SheetMetalGeometryTypes.h
    include/TubeCAD/SheetMetalCore/SheetMetalModel.h
    include/TubeCAD/SheetMetalCore/BaseFlangeBuilder.h
    include/TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h
    include/TubeCAD/SheetMetalCore/MiterFlangeBuilder.h
    include/TubeCAD/SheetMetalCore/HemBuilder.h
    include/TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h
    include/TubeCAD/SheetMetalCore/SheetCornerReliefOps.h
    include/TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h
    include/TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h
    include/TubeCAD/SheetMetalCore/BendGraphUnfolder.h
    include/TubeCAD/SheetMetalCore/FlatPatternEngine.h
    include/TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h
    include/TubeCAD/SheetMetalCore/FoldSimulationEngine.h
    include/TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h
    include/TubeCAD/SheetMetalCore/SheetMetalCodec.h
    src/SheetMetalOcctHelpers.h
    src/BendGraphStepHelpers.h
    src/FlatPatternUnion2D.h
    src/SheetMetalCodecState.h
)

add_library(TubeCAD.SheetMetalCore STATIC
    ${SHEETMETALCORE_SOURCES}
    ${SHEETMETALCORE_HEADERS}
)

target_include_directories(TubeCAD.SheetMetalCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
        ${OpenCASCADE_INCLUDE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.SheetMetalCore
    PUBLIC
        Qt6::Core
        Eigen3::Eigen
        TubeCAD.Geometry
        TubeCAD.Scan
        TubeCAD.Model
        TubeCAD.TubeCore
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

set_target_properties(TubeCAD.SheetMetalCore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

if(MSVC)
    target_compile_definitions(TubeCAD.SheetMetalCore PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.SheetMetalCore PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
elseif(EMSCRIPTEN)
    target_compile_options(TubeCAD.SheetMetalCore PRIVATE -Oz)
endif()
