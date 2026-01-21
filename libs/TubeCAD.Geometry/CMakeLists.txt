# libs/TubeCAD.Geometry/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Geometry LANGUAGES CXX)

# Currently implemented sources
set(GEOMETRY_SOURCES
    src/Math/Vector3.cpp
    src/Math/Point3.cpp
)

set(GEOMETRY_HEADERS
    include/TubeCAD/Geometry/Math/Vector3.h
    include/TubeCAD/Geometry/Math/Point3.h
)

# TODO: Add more sources as implemented
# src/Math/Matrix4.cpp
# src/Math/Plane.cpp
# src/Curves/Line.cpp
# src/Curves/Arc.cpp
# src/Curves/Circle.cpp
# src/Solids/Box.cpp
# src/Solids/Cylinder.cpp
# src/Solids/BRepSolid.cpp
# src/Solids/TubeSweep.cpp
# src/Operations/BooleanOps.cpp
# src/Operations/FilletOps.cpp
# src/Operations/SweepOps.cpp
# src/IO/StepIO.cpp
# src/IO/StlIO.cpp

add_library(TubeCAD.Geometry STATIC ${GEOMETRY_SOURCES} ${GEOMETRY_HEADERS})

target_include_directories(TubeCAD.Geometry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# OpenCASCADE - use parent's find_package result
target_include_directories(TubeCAD.Geometry
    PUBLIC
        ${OpenCASCADE_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.Geometry
    PUBLIC
        TKernel
        TKMath
        TKG3d
        TKBRep
)

set_target_properties(TubeCAD.Geometry PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
