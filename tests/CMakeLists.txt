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

# MainWindow integration test
add_executable(test_mainwindow_integration
    Integration/test_mainwindow_integration.cpp
)

target_link_libraries(test_mainwindow_integration
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        Qt6::Widgets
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

target_compile_definitions(test_mainwindow_integration
    PRIVATE
        TUBECAD_NEW_MODEL=1
)

set_target_properties(test_mainwindow_integration PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

add_test(NAME MainWindowIntegrationTest COMMAND test_mainwindow_integration)

add_executable(test_straight_notched_export
    Unit/test_straight_notched_export.cpp
    ../src/core/export/DevelopedCenterline.cpp
    ../src/core/export/TubeMaterialMapper.cpp
    ../src/core/export/StraightTubeBuilder.cpp
    ../src/core/export/CutNormalizer.cpp
    ../src/core/export/CutterContourSectionBuilder.cpp
    ../src/core/export/EndCopeCutNormalizer.cpp
    ../src/core/export/NotchBoundaryClassifier.cpp
    ../src/core/export/ParametricEndCopeBuilder.cpp
    ../src/core/export/OuterSurfaceLaserPathBuilder.cpp
    ../src/core/export/OuterSurfaceCutTopology.cpp
    ../src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
    ../src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    ../src/core/export/OuterSurfaceTrimmedTubeBuilder.cpp
    ../src/core/export/NotchLoopExtractor.cpp
    ../src/core/export/StraightTubeStepWriter.cpp
    ../src/core/export/StraightNotchedTubeExporter.cpp
    ../src/core/occt/RollCageProject.cpp
    ../src/core/occt/TubeBuilder.cpp
    ../src/core/datum/DatumManager.cpp
)
target_include_directories(test_straight_notched_export PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_straight_notched_export PRIVATE Qt6::Core TKernel TKMath TKG2d TKG3d TKBRep TKTopAlgo TKPrim TKShHealing TKMesh TKOffset TKFillet TKBool TKBO TKGeomBase TKGeomAlgo TKDESTL TKXSBase TKDE TKDESTEP TKDEIGES)
set_target_properties(test_straight_notched_export PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightNotchedExportTest COMMAND test_straight_notched_export)

add_executable(test_solidworks_tube_payload
    Unit/test_solidworks_tube_payload.cpp
    ../src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
    ../src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
)
target_include_directories(test_solidworks_tube_payload PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_solidworks_tube_payload PRIVATE Qt6::Core TKernel TKMath TKXSBase TKDE TKDESTEP)
set_target_properties(test_solidworks_tube_payload PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME SolidWorksTubePayloadTest COMMAND test_solidworks_tube_payload)

add_executable(test_tubecad_worker_cli
    Unit/test_tubecad_worker_cli.cpp
)
target_include_directories(test_tubecad_worker_cli PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_tubecad_worker_cli PRIVATE Qt6::Core)
set_target_properties(test_tubecad_worker_cli PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeCadWorkerCliTest COMMAND test_tubecad_worker_cli)
