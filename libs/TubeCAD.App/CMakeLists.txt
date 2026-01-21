# libs/TubeCAD.App/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.App LANGUAGES CXX)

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
)
