# Minimal CMake to build libslvs from SolveSpace source
# This builds only the constraint solver part, not the full GUI app

cmake_minimum_required(VERSION 3.20)
project(slvs VERSION 3.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Paths
set(SS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../solvespace")
set(SS_SRC "${SS_ROOT}/src")
set(SS_INCLUDE "${SS_ROOT}/include")
set(SS_EXTLIB "${SS_ROOT}/extlib")

# Find Eigen (use bundled if system not found)
find_package(Eigen3 QUIET)
if(NOT Eigen3_FOUND)
    set(EIGEN3_INCLUDE_DIRS "${SS_EXTLIB}/eigen")
endif()

option(TUBECAD_SLVS_LINEAR_ARENA "Use SlvsLinearArena instead of mimalloc for libslvs" OFF)

if(EMSCRIPTEN OR TUBECAD_SLVS_LINEAR_ARENA)
    set(SLVS_USE_LINEAR_ARENA ON)
else()
    set(SLVS_USE_LINEAR_ARENA OFF)
endif()

if(NOT SLVS_USE_LINEAR_ARENA)
    # Build mimalloc as static library (required by SolveSpace desktop default)
    set(MI_OVERRIDE OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${SS_EXTLIB}/mimalloc" mimalloc EXCLUDE_FROM_ALL)
endif()

# libslvs core sources
set(SLVS_SOURCES
    "${SS_SRC}/slvs/lib.cpp"
    "${SS_SRC}/constrainteq.cpp"
    "${SS_SRC}/entity.cpp"
    "${SS_SRC}/expr.cpp"
    "${SS_SRC}/system.cpp"
    "${SS_SRC}/util.cpp"
)

if(SLVS_USE_LINEAR_ARENA)
    list(APPEND SLVS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../../src/Sketch/SlvsLinearArena.cpp")
else()
    list(APPEND SLVS_SOURCES "${SS_SRC}/platform/platformbase.cpp")
endif()

# Create libslvs static library
add_library(slvs STATIC ${SLVS_SOURCES})

target_compile_definitions(slvs
    PUBLIC
        STATIC_LIB=1
    PRIVATE
        LIBRARY=1
        _USE_MATH_DEFINES=1
)

target_include_directories(slvs
    PUBLIC
        "${SS_INCLUDE}"
    PRIVATE
        "${SS_SRC}"
        "${SS_SRC}/platform"
        "${EIGEN3_INCLUDE_DIRS}"
)

if(NOT SLVS_USE_LINEAR_ARENA)
    target_link_libraries(slvs
        PRIVATE
            mimalloc-static
    )
endif()

# Disable some warnings for third-party code
if(MSVC)
    target_compile_options(slvs PRIVATE /W0)
else()
    target_compile_options(slvs PRIVATE -w)
endif()
