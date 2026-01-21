# tests/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD_Tests LANGUAGES CXX)

# Find packages
find_package(Qt6 REQUIRED COMPONENTS Core)

# Integration tests
add_executable(test_hybrid_cad
    Integration/test_hybrid_cad.cpp
)

target_link_libraries(test_hybrid_cad
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        # OCCT
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKBO
)

target_compile_definitions(test_hybrid_cad
    PRIVATE
        TUBECAD_NEW_MODEL=1
)

set_target_properties(test_hybrid_cad PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

# CTest integration
enable_testing()
add_test(NAME SketchSolverTest COMMAND test_sketch_solver)
add_test(NAME HybridCADTest COMMAND test_hybrid_cad)
