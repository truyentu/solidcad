# libs/TubeCAD.Solver/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Solver LANGUAGES CXX)

# Option to use SolveSpace (requires separate clone and build)
option(TUBECAD_USE_SOLVESPACE "Use SolveSpace constraint solver" OFF)

set(SOLVER_SOURCES
    src/Sketch/SketchSolverRimHelpers.cpp
    src/Sketch/SketchSolverSystemBuilder.cpp
    src/Sketch/SketchSolver.cpp
    src/Sketch/SketchSolverImpl.h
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
    # Build libslvs from source using our minimal CMake wrapper
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/build-slvs/CMakeLists.txt")
        if(NOT TARGET slvs)
            add_subdirectory(thirdparty/build-slvs slvs-build EXCLUDE_FROM_ALL)
        endif()
        target_link_libraries(TubeCAD.Solver PRIVATE slvs)
        target_compile_definitions(TubeCAD.Solver PRIVATE TUBECAD_HAS_SOLVESPACE=1)
        target_include_directories(TubeCAD.Solver PRIVATE
            thirdparty/solvespace/include
        )
        message(STATUS "TubeCAD.Solver: Using SolveSpace constraint solver")
    else()
        message(WARNING "SolveSpace build wrapper not found. Using stub solver.")
    endif()
endif()

set_target_properties(TubeCAD.Solver PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

# Test executable (optional)
if(TUBECAD_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sketch_solver.cpp")
    add_executable(test_sketch_solver tests/test_sketch_solver.cpp)
    target_link_libraries(test_sketch_solver PRIVATE TubeCAD.Solver)
    set_target_properties(test_sketch_solver PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
    )
endif()
