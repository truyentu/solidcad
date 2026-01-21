# libs/TubeCAD.Parametric/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Parametric LANGUAGES CXX)

set(PARAMETRIC_SOURCES
    src/DependencyGraph.cpp
)

set(PARAMETRIC_HEADERS
    include/TubeCAD/Parametric/IParametricObject.h
    include/TubeCAD/Parametric/DependencyGraph.h
)

# TODO: Add more sources as implemented
# src/RecomputeEngine.cpp
# src/TransactionManager.cpp
# src/AsyncRecompute.cpp

add_library(TubeCAD.Parametric STATIC ${PARAMETRIC_SOURCES} ${PARAMETRIC_HEADERS})

target_include_directories(TubeCAD.Parametric
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Parametric
    PUBLIC
        TubeCAD.Geometry
        Qt6::Core
)

set_target_properties(TubeCAD.Parametric PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
