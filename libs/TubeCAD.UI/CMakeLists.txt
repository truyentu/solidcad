# libs/TubeCAD.UI/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.UI LANGUAGES CXX)

set(UI_SOURCES
    src/Panels/FeatureTreePanel.cpp
    src/Panels/PropertyPanel.cpp
    src/Toolbars/SketchToolbar.cpp
    src/Toolbars/TubeToolbar.cpp
)

set(UI_HEADERS
    include/TubeCAD/UI/Panels/FeatureTreePanel.h
    include/TubeCAD/UI/Panels/PropertyPanel.h
    include/TubeCAD/UI/Toolbars/SketchToolbar.h
    include/TubeCAD/UI/Toolbars/TubeToolbar.h
)

add_library(TubeCAD.UI STATIC ${UI_SOURCES} ${UI_HEADERS})

target_include_directories(TubeCAD.UI
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.UI
    PUBLIC
        TubeCAD.Model
        TubeCAD.Viewer
        Qt6::Core
        Qt6::Widgets
)

set_target_properties(TubeCAD.UI PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    AUTORCC ON
)
