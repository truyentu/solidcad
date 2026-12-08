# libs/TubeCAD.App/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.App LANGUAGES CXX)

set(APPCORE_SOURCES
    src/Commands/PropertySchema.cpp
    src/Commands/CommandRegistry.cpp
    src/Commands/InteractionCoordinator.cpp
    src/Commands/CadTransactionUndoCommand.cpp
    src/Commands/UndoFlightRecorderBridge.cpp
)

set(APPCORE_HEADERS
    include/TubeCAD/App/Commands/CommandDescriptor.h
    include/TubeCAD/App/Commands/PropertySchema.h
    include/TubeCAD/App/Commands/IInteractiveTool.h
    include/TubeCAD/App/Commands/CommandRegistry.h
    include/TubeCAD/App/Commands/InteractionCoordinator.h
    include/TubeCAD/App/Commands/CadTransactionUndoCommand.h
    include/TubeCAD/App/Commands/UndoFlightRecorderBridge.h
)

add_library(TubeCAD.AppCore STATIC ${APPCORE_SOURCES} ${APPCORE_HEADERS})

target_include_directories(TubeCAD.AppCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.AppCore
    PUBLIC
        TubeCAD.Workspace
        TubeCAD.Model
        Qt6::Core
        Qt6::Gui
)

set_target_properties(TubeCAD.AppCore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(SOLID_TOOLS_SOURCES
    tools/solid/ExtrudeCutSchemaBuilder.cpp
    tools/solid/ExtrudeCutTool.cpp
    tools/solid/RevolveTool.cpp
    tools/solid/FilletChamferTool.cpp
    tools/solid/SweepLoftTools.cpp
    tools/solid/LoftTool.cpp
    tools/solid/HoleWizardPositionOps.cpp
    tools/solid/HoleWizardTool.cpp
    tools/solid/SolidModifyTools.cpp
    tools/solid/OffsetFaceTool.cpp
    tools/solid/CombineBodiesTool.cpp
    tools/solid/SolidSplitBodyTool.cpp
    tools/solid/SolidPatternTransformTools.cpp
    tools/solid/Mirror3DTool.cpp
    tools/solid/MoveCopyBodyTool.cpp
    tools/solid/RibTool.cpp
)

set(SOLID_TOOLS_HEADERS
    tools/solid/SolidToolHelpers.h
    tools/solid/ExtrudeCutSchemaBuilder.h
    tools/solid/ExtrudeCutTool.h
    tools/solid/RevolveTool.h
    tools/solid/FilletChamferTool.h
    tools/solid/SweepLoftTools.h
    tools/solid/HoleWizardPositionOps.h
    tools/solid/HoleWizardTool.h
    tools/solid/SolidModifyTools.h
    tools/solid/OffsetFaceTool.h
    tools/solid/CombineBodiesTool.h
    tools/solid/SolidPatternTransformTools.h
    tools/solid/Mirror3DTool.h
    tools/solid/MoveCopyBodyTool.h
    tools/solid/RibTool.h
)

add_library(TubeCAD.SolidTools STATIC ${SOLID_TOOLS_SOURCES} ${SOLID_TOOLS_HEADERS})

target_include_directories(TubeCAD.SolidTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.SolidTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
)

set_target_properties(TubeCAD.SolidTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(SCAN_TOOLS_SOURCES
    tools/scan/ScanToolState.cpp
    tools/scan/ScanPrepTools.cpp
    tools/scan/ScanAlignTools.cpp
    tools/scan/ScanMeasureTool.cpp
    tools/scan/ScanDatumFitTools.cpp
    tools/scan/ScanCylinderStudTools.cpp
    tools/scan/ScanDatumConstructTools.cpp
    tools/scan/ScanConstructPlaneTool.cpp
    tools/scan/ScanDatumPointLineTools.cpp
)

set(SCAN_TOOLS_HEADERS
    tools/scan/ScanToolState.h
    tools/scan/ScanPrepTools.h
    tools/scan/ScanDatumTools.h
    tools/scan/ScanConstructPlaneTool.h
    tools/scan/ScanDatumPointLineTools.h
)

add_library(TubeCAD.ScanTools STATIC ${SCAN_TOOLS_SOURCES} ${SCAN_TOOLS_HEADERS})

target_include_directories(TubeCAD.ScanTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.ScanTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.Scan
        TubeCAD.Model
)

set_target_properties(TubeCAD.ScanTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(SKETCH_TOOLS_SOURCES
    tools/sketch/SketchToolState.cpp
    tools/sketch/SketchFabTools.cpp
    tools/sketch/SketchOffset2DTool.cpp
    tools/sketch/SketchSmartFitTools.cpp
    tools/sketch/SketchConvertIntersectTools.cpp
    tools/sketch/SketchWave2Tools.cpp
)

set(SKETCH_TOOLS_HEADERS
    tools/sketch/SketchToolState.h
    tools/sketch/SketchFabTools.h
    tools/sketch/SketchOffset2DTool.h
    tools/sketch/SketchConvertIntersectTools.h
    tools/sketch/SketchWave2Tools.h
)

add_library(TubeCAD.SketchTools STATIC ${SKETCH_TOOLS_SOURCES} ${SKETCH_TOOLS_HEADERS})

target_include_directories(TubeCAD.SketchTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.SketchTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
)

set_target_properties(TubeCAD.SketchTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(TUBE_TOOLS_SOURCES
    tools/tube/TubeToolSession.cpp
    tools/tube/TubeMemberTools.cpp
    tools/tube/CutWeldTubeTool.cpp
    tools/tube/TubeNotchTools.cpp
    tools/tube/AutoNotchAllTool.cpp
    tools/tube/TubeFabTools.cpp
    tools/tube/MirrorTubeTool.cpp
    tools/tube/TubeTabAndSlotTool.cpp
    tools/tube/TubeEndCapTool.cpp
    tools/tube/TubeDfmAndJigTools.cpp
)

set(TUBE_TOOLS_HEADERS
    tools/tube/TubeToolSession.h
    tools/tube/TubeMemberTools.h
    tools/tube/CutWeldTubeTool.h
    tools/tube/TubeNotchTools.h
    tools/tube/AutoNotchAllTool.h
    tools/tube/TubeFabTools.h
    tools/tube/MirrorTubeTool.h
    tools/tube/TubeTabAndSlotTool.h
    tools/tube/TubeEndCapTool.h
    tools/tube/TubeDfmAndJigTools.h
)

add_library(TubeCAD.TubeTools STATIC ${TUBE_TOOLS_SOURCES} ${TUBE_TOOLS_HEADERS})

target_include_directories(TubeCAD.TubeTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.TubeTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.TubeCore
        TubeCAD.Scan
        TubeCAD.Model
)

if(MSVC)
    target_compile_definitions(TubeCAD.TubeTools PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
    )
endif()

set_target_properties(TubeCAD.TubeTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(SHEETMETAL_TOOLS_SOURCES
    tools/sheetmetal/SheetToolSession.cpp
    tools/sheetmetal/SheetBaseAndRulesTools.cpp
    tools/sheetmetal/SheetShopRulesTool.cpp
    tools/sheetmetal/SheetFlangeAndBendTools.cpp
    tools/sheetmetal/SheetHemJogBendTools.cpp
    tools/sheetmetal/SheetCornerAndCutTools.cpp
    tools/sheetmetal/SheetTabSlotAndUnfoldTools.cpp
)

set(SHEETMETAL_TOOLS_HEADERS
    tools/sheetmetal/SheetToolSession.h
    tools/sheetmetal/SheetBaseAndRulesTools.h
    tools/sheetmetal/SheetFlangeAndBendTools.h
    tools/sheetmetal/SheetCornerAndCutTools.h
    tools/sheetmetal/SheetTabSlotAndUnfoldTools.h
)

add_library(TubeCAD.SheetMetalTools STATIC ${SHEETMETAL_TOOLS_SOURCES} ${SHEETMETAL_TOOLS_HEADERS})

target_include_directories(TubeCAD.SheetMetalTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.SheetMetalTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Scan
        TubeCAD.Model
)

if(MSVC)
    target_compile_definitions(TubeCAD.SheetMetalTools PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
    )
endif()

set_target_properties(TubeCAD.SheetMetalTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(SURFACE_TOOLS_SOURCES
    tools/surface/SurfaceToolSession.cpp
    tools/surface/SurfaceStartAndRoiTools.cpp
    tools/surface/SurfaceModelAndShapeTools.cpp
    tools/surface/SurfaceShapeGuideTools.cpp
    tools/surface/SurfaceFitAndBRepTools.cpp
    tools/surface/SurfaceBRepFeatureTools.cpp
    tools/surface/SurfaceWave2Tools.cpp
    tools/surface/SurfaceWave2LodPowerDimTools.cpp
)

set(SURFACE_TOOLS_HEADERS
    tools/surface/SurfaceToolSession.h
    tools/surface/SurfaceStartAndRoiTools.h
    tools/surface/SurfaceModelAndShapeTools.h
    tools/surface/SurfaceFitAndBRepTools.h
    tools/surface/SurfaceWave2Tools.h
)

add_library(TubeCAD.SurfaceTools STATIC ${SURFACE_TOOLS_SOURCES} ${SURFACE_TOOLS_HEADERS})

target_include_directories(TubeCAD.SurfaceTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/tools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(TubeCAD.SurfaceTools
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        TubeCAD.Model
)

if(MSVC)
    target_compile_definitions(TubeCAD.SurfaceTools PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
    )
endif()

set_target_properties(TubeCAD.SurfaceTools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

set(APP_SOURCES
    src/MainWindow.cpp
    src/DocumentManager.cpp
    src/Commands/CommandManager.cpp
)

set(APP_HEADERS
    include/TubeCAD/App/MainWindow.h
    include/TubeCAD/App/DocumentManager.h
    include/TubeCAD/App/Commands/ICommand.h
    include/TubeCAD/App/Commands/CommandManager.h
)

add_library(TubeCAD.App STATIC ${APP_SOURCES} ${APP_HEADERS})

target_include_directories(TubeCAD.App
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.App
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.Viewer
        TubeCAD.Model
        Qt6::Core
        Qt6::Widgets
)

set_target_properties(TubeCAD.App PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
