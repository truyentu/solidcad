# libs/TubeCAD.Solver/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Solver LANGUAGES CXX)

# Option to use SolveSpace (requires separate clone and build)
option(TUBECAD_USE_SOLVESPACE "Use SolveSpace constraint solver" OFF)

set(SOLVER_SOURCES
    src/Sketch/SketchSolver.cpp
)

set(SOLVER_HEADERS
    include/TubeCAD/Solver/Sketch/SketchSolver.h
    include/TubeCAD/Solver/Sketch/ConstraintTypes.h
)

add_library(TubeCAD.Solver STATIC ${SOLVER_SOURCES} ${SOLVER_HEADERS})

target_include_directories(TubeCAD.Solver
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Solver
    PUBLIC
        TubeCAD.Geometry
)

if(TUBECAD_USE_SOLVESPACE)
    # Build SolveSpace from source if available
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/solvespace/CMakeLists.txt")
        if(NOT TARGET slvs)
            set(ENABLE_GUI OFF CACHE BOOL "" FORCE)
            set(ENABLE_CLI OFF CACHE BOOL "" FORCE)
            set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
            add_subdirectory(thirdparty/solvespace EXCLUDE_FROM_ALL)
        endif()
        target_link_libraries(TubeCAD.Solver PRIVATE slvs)
        target_compile_definitions(TubeCAD.Solver PRIVATE TUBECAD_HAS_SOLVESPACE=1)
        target_include_directories(TubeCAD.Solver PRIVATE
            thirdparty/solvespace/include
        )
    else()
        message(WARNING "SolveSpace not found in thirdparty/solvespace. Using stub solver.")
    endif()
endif()

set_target_properties(TubeCAD.Solver PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
