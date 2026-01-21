# libs/TubeCAD.Viewer/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Viewer LANGUAGES CXX)

set(VIEWER_SOURCES
    src/Core/ViewerWidget.cpp
    src/Selection/SelectionManager.cpp
    src/Modes/NormalMode.cpp
    src/Modes/SketchMode.cpp
    src/Modes/TubeDrawingMode.cpp
    src/Modes/PointEditMode.cpp
    src/Tools/SketchTools/LineTool.cpp
    src/Tools/SketchTools/CircleTool.cpp
    src/Tools/TubeTools/TubeDrawingTool.cpp
    src/Renderers/FeatureRenderer.cpp
)

set(VIEWER_HEADERS
    include/TubeCAD/Viewer/Core/ViewerWidget.h
    include/TubeCAD/Viewer/Selection/SelectionManager.h
    include/TubeCAD/Viewer/Modes/IViewerMode.h
    include/TubeCAD/Viewer/Modes/NormalMode.h
    include/TubeCAD/Viewer/Modes/SketchMode.h
    include/TubeCAD/Viewer/Modes/TubeDrawingMode.h
    include/TubeCAD/Viewer/Modes/PointEditMode.h
    include/TubeCAD/Viewer/Tools/ITool.h
    include/TubeCAD/Viewer/Tools/SketchTools/ISketchTool.h
    include/TubeCAD/Viewer/Tools/SketchTools/LineTool.h
    include/TubeCAD/Viewer/Tools/SketchTools/CircleTool.h
    include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h
    include/TubeCAD/Viewer/Renderers/FeatureRenderer.h
)

add_library(TubeCAD.Viewer STATIC ${VIEWER_SOURCES} ${VIEWER_HEADERS})

target_include_directories(TubeCAD.Viewer
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# OpenCASCADE - use parent's find_package result
target_include_directories(TubeCAD.Viewer
    PUBLIC
        ${OpenCASCADE_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.Viewer
    PUBLIC
        TubeCAD.Model
        Qt6::Core
        Qt6::Widgets
        Qt6::OpenGLWidgets
        # VTK
        ${VTK_LIBRARIES}
        # OCCT for gp_Pnt
        TKernel
        TKMath
)

set_target_properties(TubeCAD.Viewer PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
