# tests/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD_Tests LANGUAGES CXX)

# Find packages
find_package(Qt6 REQUIRED COMPONENTS Core Gui)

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

add_test(NAME PartDocumentIntegrationTest COMMAND test_mainwindow_integration)

add_executable(test_straight_notched_export
    Unit/test_straight_notched_export.cpp
)
target_link_libraries(test_straight_notched_export PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_straight_notched_export PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightNotchedExportTest COMMAND test_straight_notched_export)

add_executable(test_solidworks_tube_payload
    Unit/test_solidworks_tube_payload.cpp
)
target_link_libraries(test_solidworks_tube_payload PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_solidworks_tube_payload PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME SolidWorksTubePayloadTest COMMAND test_solidworks_tube_payload)

add_executable(test_step_only_tube_unfolder
    Unit/test_step_only_tube_unfolder.cpp
)
target_link_libraries(test_step_only_tube_unfolder PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_step_only_tube_unfolder PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepOnlyTubeUnfolderTest COMMAND test_step_only_tube_unfolder)

add_executable(test_tolerance_profile
    Unit/test_tolerance_profile.cpp
)
target_link_libraries(test_tolerance_profile PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_tolerance_profile PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME ToleranceProfileTest COMMAND test_tolerance_profile)

add_executable(test_developed_centerline_overhang
    Unit/test_developed_centerline_overhang.cpp
)
target_link_libraries(test_developed_centerline_overhang PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_developed_centerline_overhang PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME DevelopedCenterlineOverhangTest COMMAND test_developed_centerline_overhang)

add_executable(test_cut_topology_gate
    Unit/test_cut_topology_gate.cpp
)
target_link_libraries(test_cut_topology_gate PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_cut_topology_gate PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME CutTopologyGateTest COMMAND test_cut_topology_gate)

add_executable(test_camsafe_builder_gates
    Unit/test_camsafe_builder_gates.cpp
)
target_link_libraries(test_camsafe_builder_gates PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_camsafe_builder_gates PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME CamSafeBuilderGatesTest COMMAND test_camsafe_builder_gates)

add_executable(test_step_writer_schema
    Unit/test_step_writer_schema.cpp
)
target_link_libraries(test_step_writer_schema PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_step_writer_schema PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepWriterSchemaTest COMMAND test_step_writer_schema)

add_executable(test_step_unit_normalizer
    Unit/test_step_unit_normalizer.cpp
)
target_link_libraries(test_step_unit_normalizer PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_step_unit_normalizer PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepUnitNormalizerTest COMMAND test_step_unit_normalizer)

add_executable(test_step_bend_recognizer
    Unit/test_step_bend_recognizer.cpp
)
target_link_libraries(test_step_bend_recognizer PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_step_bend_recognizer PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepBendRecognizerTest COMMAND test_step_bend_recognizer)

add_executable(test_step_segment_graph
    Unit/test_step_segment_graph.cpp
)
target_link_libraries(test_step_segment_graph PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_step_segment_graph PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepSegmentGraphTest COMMAND test_step_segment_graph)

add_executable(test_tube_datum_resolver
    Unit/test_tube_datum_resolver.cpp
)
target_link_libraries(test_tube_datum_resolver PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_tube_datum_resolver PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeDatumResolverTest COMMAND test_tube_datum_resolver)

add_executable(test_ybc_calculator
    Unit/test_ybc_calculator.cpp
)
target_link_libraries(test_ybc_calculator PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_ybc_calculator PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME YbcCalculatorTest COMMAND test_ybc_calculator)

add_executable(test_ybc_compatibility_exporter
    Unit/test_ybc_compatibility_exporter.cpp
)
target_link_libraries(test_ybc_compatibility_exporter PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_ybc_compatibility_exporter PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME YbcCompatibilityExporterTest COMMAND test_ybc_compatibility_exporter)

add_executable(test_od_boundary_extractor
    Unit/test_od_boundary_extractor.cpp
)
target_link_libraries(test_od_boundary_extractor PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_od_boundary_extractor PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME OdBoundaryExtractorTest COMMAND test_od_boundary_extractor)

add_executable(test_od_boundary_mapper
    Unit/test_od_boundary_mapper.cpp
)
target_link_libraries(test_od_boundary_mapper PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_od_boundary_mapper PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME OdBoundaryMapperTest COMMAND test_od_boundary_mapper)

add_executable(test_straight_surface_service
    Unit/test_straight_surface_service.cpp
)
target_link_libraries(test_straight_surface_service PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_straight_surface_service PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightSurfaceServiceTest COMMAND test_straight_surface_service)

add_executable(test_straight_surface_gate
    Unit/test_straight_surface_gate.cpp
)
target_link_libraries(test_straight_surface_gate PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_straight_surface_gate PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightSurfaceGateTest COMMAND test_straight_surface_gate)

add_executable(test_straight_conversion_report
    Unit/test_straight_conversion_report.cpp
)
target_link_libraries(test_straight_conversion_report PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_straight_conversion_report PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StraightConversionReportTest COMMAND test_straight_conversion_report)

add_executable(test_tube_conversion_session
    Unit/test_tube_conversion_session.cpp
    ../src/app/TubeConversionSession.cpp
)
target_link_libraries(test_tube_conversion_session PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_tube_conversion_session PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeConversionSessionTest COMMAND test_tube_conversion_session)

add_executable(test_tube_conversion_overlay
    Unit/test_tube_conversion_overlay.cpp
)
target_link_libraries(test_tube_conversion_overlay PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_tube_conversion_overlay PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeConversionOverlayTest COMMAND test_tube_conversion_overlay)

add_executable(test_preview_transform
    Unit/test_preview_transform.cpp
    ../src/viewer/PreviewTransform.cpp
)
target_include_directories(test_preview_transform PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_preview_transform PRIVATE TKernel TKMath TKBRep)
set_target_properties(test_preview_transform PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME PreviewTransformTest COMMAND test_preview_transform)

add_executable(test_tube_feature_list_panel
    Unit/test_tube_feature_list_panel.cpp
    ../src/ui/TubeFeatureListPresentation.cpp
    ../src/viewer/PreviewTransform.cpp
)
target_include_directories(test_tube_feature_list_panel PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_tube_feature_list_panel PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets TKernel TKMath TKBRep)
set_target_properties(test_tube_feature_list_panel PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeFeatureListPanelTest COMMAND test_tube_feature_list_panel)

add_executable(test_tube_export_action_state
    Unit/test_tube_export_action_state.cpp
    ../src/app/TubeExportActionState.cpp
)
target_include_directories(test_tube_export_action_state PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_tube_export_action_state PRIVATE Qt6::Core)
set_target_properties(test_tube_export_action_state PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeExportActionStateTest COMMAND test_tube_export_action_state)

add_executable(test_tube_export_metadata
    Unit/test_tube_export_metadata.cpp
    ../src/app/TubeExportMetadata.cpp
)
target_include_directories(test_tube_export_metadata PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_tube_export_metadata PRIVATE Qt6::Core TKernel TKMath)
set_target_properties(test_tube_export_metadata PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeExportMetadataTest COMMAND test_tube_export_metadata)

add_executable(test_tube_export_path_guard
    Unit/test_tube_export_path_guard.cpp
    ../src/app/TubeExportPathGuard.cpp
)
target_include_directories(test_tube_export_path_guard PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_tube_export_path_guard PRIVATE Qt6::Core)
set_target_properties(test_tube_export_path_guard PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeExportPathGuardTest COMMAND test_tube_export_path_guard)

add_executable(test_fixture_manifest
    Unit/test_fixture_manifest.cpp
)
target_include_directories(test_fixture_manifest PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_fixture_manifest PRIVATE Qt6::Core)
target_compile_definitions(test_fixture_manifest PRIVATE
    FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/step-unroll")
set_target_properties(test_fixture_manifest PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME FixtureManifestTest COMMAND test_fixture_manifest)

add_executable(test_ybc_baseline_comparison
    Unit/test_ybc_baseline_comparison.cpp
)
target_link_libraries(test_ybc_baseline_comparison PRIVATE TubeCAD.LegacyCore)
target_compile_definitions(test_ybc_baseline_comparison PRIVATE
    FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/step-unroll")
set_target_properties(test_ybc_baseline_comparison PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME YbcBaselineComparisonTest COMMAND test_ybc_baseline_comparison)

add_executable(test_roundtrip_and_invariance
    Unit/test_roundtrip_and_invariance.cpp
)
target_link_libraries(test_roundtrip_and_invariance PRIVATE TubeCAD.LegacyCore)
set_target_properties(test_roundtrip_and_invariance PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME RoundTripInvarianceTest COMMAND test_roundtrip_and_invariance)

add_executable(test_tubecad_worker_cli
    Unit/test_tubecad_worker_cli.cpp
)
target_include_directories(test_tubecad_worker_cli PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_tubecad_worker_cli PRIVATE Qt6::Core)
set_target_properties(test_tubecad_worker_cli PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeCadWorkerCliTest COMMAND test_tubecad_worker_cli)

add_executable(test_release_assertions Unit/test_release_assertions.cpp)
target_link_libraries(test_release_assertions PRIVATE Qt6::Core)
set_target_properties(test_release_assertions PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME ReleaseAssertionsTest COMMAND test_release_assertions)

add_executable(test_scan_cad_fixtures Unit/test_scan_cad_fixtures.cpp)
target_link_libraries(test_scan_cad_fixtures PRIVATE Qt6::Core
    TKernel TKMath TKBRep TKTopAlgo TKPrim TKBO TKBool TKGeomBase TKGeomAlgo)
target_include_directories(test_scan_cad_fixtures PRIVATE ${OpenCASCADE_INCLUDE_DIR})
target_compile_definitions(test_scan_cad_fixtures PRIVATE
    SCAN_CAD_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/scan-cad")
set_target_properties(test_scan_cad_fixtures PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME ScanCadFixtureTest COMMAND test_scan_cad_fixtures)

add_executable(test_command_registry_and_fsm
    Unit/test_command_registry_and_fsm.cpp
)
target_link_libraries(test_command_registry_and_fsm
    PRIVATE
        TubeCAD.AppCore
        TubeCAD.SelectionCore
        TubeCAD.UI
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)
set_target_properties(test_command_registry_and_fsm PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CommandRegistryAndFsmTest COMMAND test_command_registry_and_fsm)

add_executable(test_fusion_shell_widgets
    Unit/test_fusion_shell_widgets.cpp
)
target_include_directories(test_fusion_shell_widgets
    PRIVATE
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.UI/src
)
target_link_libraries(test_fusion_shell_widgets
    PRIVATE
        TubeCAD.AppCore
        TubeCAD.UI
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)
set_target_properties(test_fusion_shell_widgets PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME FusionShellWidgetsTest COMMAND test_fusion_shell_widgets)

add_executable(test_desktop_ui_v2_shell
    Unit/test_desktop_ui_v2_shell.cpp
)
target_include_directories(test_desktop_ui_v2_shell
    PRIVATE
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.UI/src
)
target_link_libraries(test_desktop_ui_v2_shell
    PRIVATE
        TubeCAD.AppCore
        TubeCAD.UI
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)
set_target_properties(test_desktop_ui_v2_shell PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME DesktopUiV2ShellTest COMMAND test_desktop_ui_v2_shell)

add_executable(test_sketch_3d_plane_frame
    Unit/test_sketch_3d_plane_frame.cpp
)
target_link_libraries(test_sketch_3d_plane_frame
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_sketch_3d_plane_frame
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_sketch_3d_plane_frame PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Sketch3DPlaneFrameTest COMMAND test_sketch_3d_plane_frame)

add_executable(test_scan_raw_vs_lod_isolation
    Unit/test_scan_raw_vs_lod_isolation.cpp
    ../src/core/stl/StlLoader.cpp
    ../src/core/stl/StlLoader.h
    ../src/viewer/VtkStlLoader.cpp
    ../src/viewer/VtkStlLoader.h
)
target_include_directories(test_scan_raw_vs_lod_isolation
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(test_scan_raw_vs_lod_isolation
    PRIVATE
        TubeCAD.Scan
        Qt6::Core
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
)
set_target_properties(test_scan_raw_vs_lod_isolation PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanRawVsLodIsolationTest COMMAND test_scan_raw_vs_lod_isolation)

add_executable(test_body_ownership_and_symmetric
    Unit/test_body_ownership_and_symmetric.cpp
)
target_link_libraries(test_body_ownership_and_symmetric
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKBO
        TKDESTEP
        TKXSBase
)
target_compile_definitions(test_body_ownership_and_symmetric
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_body_ownership_and_symmetric PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME BodyOwnershipAndSymmetricTest COMMAND test_body_ownership_and_symmetric)

add_executable(test_project_roundtrip_v2
    Unit/test_project_roundtrip_v2.cpp
)
target_link_libraries(test_project_roundtrip_v2
    PRIVATE
        TubeCAD.Model
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Geometry
        TubeCAD.Solver
        TubeCAD.Parametric
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKBO
        TKDESTEP
        TKXSBase
)
target_compile_definitions(test_project_roundtrip_v2
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_project_roundtrip_v2 PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ProjectRoundTripV2Test COMMAND test_project_roundtrip_v2)

add_executable(test_scan_bvh_and_prep
    Unit/test_scan_bvh_and_prep.cpp
)
target_link_libraries(test_scan_bvh_and_prep
    PRIVATE
        TubeCAD.Scan
)
set_target_properties(test_scan_bvh_and_prep PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanBvhAndPrepTest COMMAND test_scan_bvh_and_prep)

add_executable(test_scan_alignment_321
    Unit/test_scan_alignment_321.cpp
)
target_link_libraries(test_scan_alignment_321
    PRIVATE
        TubeCAD.Scan
)
set_target_properties(test_scan_alignment_321 PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanAlignment321Test COMMAND test_scan_alignment_321)

add_executable(test_scan_prep_tools
    Unit/test_scan_prep_tools.cpp
)
target_link_libraries(test_scan_prep_tools
    PRIVATE
        TubeCAD.ScanTools
        TubeCAD.AppCore
        TubeCAD.Scan
        TubeCAD.Model
        Qt6::Core
        Qt6::Gui
)
set_target_properties(test_scan_prep_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanPrepToolsTest COMMAND test_scan_prep_tools)

add_executable(test_scan_primitive_fitting
    Unit/test_scan_primitive_fitting.cpp
)
target_link_libraries(test_scan_primitive_fitting
    PRIVATE
        TubeCAD.Scan
)
set_target_properties(test_scan_primitive_fitting PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanPrimitiveFittingTest COMMAND test_scan_primitive_fitting)

add_executable(test_live_section_slicer
    Unit/test_live_section_slicer.cpp
)
target_link_libraries(test_live_section_slicer
    PRIVATE
        TubeCAD.Scan
)
set_target_properties(test_live_section_slicer PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME LiveSectionSlicerTest COMMAND test_live_section_slicer)

add_executable(test_scan_datum_tools
    Unit/test_scan_datum_tools.cpp
)
target_link_libraries(test_scan_datum_tools
    PRIVATE
        TubeCAD.ScanTools
        TubeCAD.AppCore
        TubeCAD.Scan
        TubeCAD.Model
        Qt6::Core
        Qt6::Gui
)
set_target_properties(test_scan_datum_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanDatumToolsTest COMMAND test_scan_datum_tools)

add_executable(test_sketch_closed_profile
    Unit/test_sketch_closed_profile.cpp
)
target_link_libraries(test_sketch_closed_profile
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_sketch_closed_profile
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_sketch_closed_profile PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SketchClosedProfileTest COMMAND test_sketch_closed_profile)

add_executable(test_sketch_fab_and_smart_fit
    Unit/test_sketch_fab_and_smart_fit.cpp
)
target_link_libraries(test_sketch_fab_and_smart_fit
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_sketch_fab_and_smart_fit
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_sketch_fab_and_smart_fit PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SketchFabAndSmartFitTest COMMAND test_sketch_fab_and_smart_fit)

add_executable(test_sketch_fab_tools
    Unit/test_sketch_fab_tools.cpp
)
target_link_libraries(test_sketch_fab_tools
    PRIVATE
        TubeCAD.SketchTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_sketch_fab_tools
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_sketch_fab_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SketchFabToolsTest COMMAND test_sketch_fab_tools)

add_executable(test_extrude_up_to_stl
    Unit/test_extrude_up_to_stl.cpp
)
target_link_libraries(test_extrude_up_to_stl
    PRIVATE
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
        TKOffset
        TKBO
)
target_compile_definitions(test_extrude_up_to_stl
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_extrude_up_to_stl PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ExtrudeUpToStlTest COMMAND test_extrude_up_to_stl)

add_executable(test_sweep_loft_and_hole_wizard
    Unit/test_sweep_loft_and_hole_wizard.cpp
)
target_link_libraries(test_sweep_loft_and_hole_wizard
    PRIVATE
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
        TKOffset
        TKBO
)
target_compile_definitions(test_sweep_loft_and_hole_wizard
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_sweep_loft_and_hole_wizard PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SweepLoftAndHoleWizardTest COMMAND test_sweep_loft_and_hole_wizard)

add_executable(test_solid_advanced_tools
    Unit/test_solid_advanced_tools.cpp
)
target_link_libraries(test_solid_advanced_tools
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.Scan
        TubeCAD.Model
        TubeCAD.AppCore
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
)
target_compile_definitions(test_solid_advanced_tools
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_solid_advanced_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidAdvancedToolsTest COMMAND test_solid_advanced_tools)

add_executable(test_solid_modify_and_split
    Unit/test_solid_modify_and_split.cpp
)
target_link_libraries(test_solid_modify_and_split
    PRIVATE
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKOffset
        TKBO
        TKDESTEP
        TKXSBase
)
target_compile_definitions(test_solid_modify_and_split
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_solid_modify_and_split PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidModifyAndSplitTest COMMAND test_solid_modify_and_split)

add_executable(test_w1_gate_g2_bracket
    Unit/test_w1_gate_g2_bracket.cpp
)
target_link_libraries(test_w1_gate_g2_bracket
    PRIVATE
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKShHealing
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKOffset
        TKBO
        TKDESTEP
        TKXSBase
)
target_compile_definitions(test_w1_gate_g2_bracket
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_w1_gate_g2_bracket PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME W1GateG2BracketTest COMMAND test_w1_gate_g2_bracket)

add_executable(test_solid_modify_tools
    Unit/test_solid_modify_tools.cpp
)
target_link_libraries(test_solid_modify_tools
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.Model
        TubeCAD.AppCore
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
)
target_compile_definitions(test_solid_modify_tools
    PRIVATE
        TUBECAD_NEW_MODEL=1
)
set_target_properties(test_solid_modify_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidModifyToolsTest COMMAND test_solid_modify_tools)

add_executable(test_tube_bent_vs_cutweld_and_clr
    Unit/test_tube_bent_vs_cutweld_and_clr.cpp
)
target_link_libraries(test_tube_bent_vs_cutweld_and_clr
    PRIVATE
        TubeCAD.TubeCore
        Qt6::Core
)
target_compile_definitions(test_tube_bent_vs_cutweld_and_clr
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_bent_vs_cutweld_and_clr PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeBentVsCutWeldAndClrTest COMMAND test_tube_bent_vs_cutweld_and_clr)

add_executable(test_tube_notch_id_od_and_auto
    Unit/test_tube_notch_id_od_and_auto.cpp
)
target_link_libraries(test_tube_notch_id_od_and_auto
    PRIVATE
        TubeCAD.TubeCore
        Qt6::Core
)
target_compile_definitions(test_tube_notch_id_od_and_auto
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_notch_id_od_and_auto PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeNotchIdOdAndAutoTest COMMAND test_tube_notch_id_od_and_auto)

add_executable(test_tube_notch_edge_cases
    Unit/test_tube_notch_edge_cases.cpp
)
target_link_libraries(test_tube_notch_edge_cases
    PRIVATE
        TubeCAD.TubeCore
        Qt6::Core
)
target_compile_definitions(test_tube_notch_edge_cases
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_notch_edge_cases PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeNotchEdgeCasesTest COMMAND test_tube_notch_edge_cases)

add_executable(test_tube_frame_tools
    Unit/test_tube_frame_tools.cpp
)
target_link_libraries(test_tube_frame_tools
    PRIVATE
        TubeCAD.TubeTools
        TubeCAD.TubeCore
        TubeCAD.AppCore
        Qt6::Core
        Qt6::Gui
)
target_compile_definitions(test_tube_frame_tools
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_frame_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeFrameToolsTest COMMAND test_tube_frame_tools)

add_executable(test_tube_gusset_tabslot_and_jig
    Unit/test_tube_gusset_tabslot_and_jig.cpp
)
target_link_libraries(test_tube_gusset_tabslot_and_jig
    PRIVATE
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
)
target_compile_definitions(test_tube_gusset_tabslot_and_jig
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_gusset_tabslot_and_jig PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeGussetTabSlotAndJigTest COMMAND test_tube_gusset_tabslot_and_jig)

add_executable(test_w2_gate_g3_rollcage
    Unit/test_w2_gate_g3_rollcage.cpp
)
target_link_libraries(test_w2_gate_g3_rollcage
    PRIVATE
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
)
target_compile_definitions(test_w2_gate_g3_rollcage
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_w2_gate_g3_rollcage PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME W2GateG3RollCageTest COMMAND test_w2_gate_g3_rollcage)

add_executable(test_tube_fab_dfm_tools
    Unit/test_tube_fab_dfm_tools.cpp
)
target_link_libraries(test_tube_fab_dfm_tools
    PRIVATE
        TubeCAD.TubeTools
        TubeCAD.TubeCore
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Qt6::Gui
)
target_compile_definitions(test_tube_fab_dfm_tools
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_tube_fab_dfm_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME TubeFabDfmToolsTest COMMAND test_tube_fab_dfm_tools)

add_executable(test_datum_point_line_and_sw_interaction
    Unit/test_datum_point_line_and_sw_interaction.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.h
)
target_include_directories(test_datum_point_line_and_sw_interaction
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(test_datum_point_line_and_sw_interaction
    PRIVATE
        TubeCAD.ScanTools
        TubeCAD.SketchTools
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.Scan
        TubeCAD.Model
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
)
target_compile_definitions(test_datum_point_line_and_sw_interaction
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_datum_point_line_and_sw_interaction PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME DatumPointLineAndSolidWorksInteractionTest COMMAND test_datum_point_line_and_sw_interaction)

add_executable(test_solidworks_inspire_01_04
    Unit/test_solidworks_inspire_01_04.cpp
)
target_link_libraries(test_solidworks_inspire_01_04
    PRIVATE
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Parametric
        TubeCAD.Geometry
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKBO
        TKFillet
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_solidworks_inspire_01_04
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_solidworks_inspire_01_04 PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidWorksInspireSuiteTest COMMAND test_solidworks_inspire_01_04)

add_executable(test_solidworks_inspire_05_08
    Unit/test_solidworks_inspire_05_08.cpp
)
target_link_libraries(test_solidworks_inspire_05_08
    PRIVATE
        TubeCAD.TubeCore
        TubeCAD.SelectionCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Solver
        TubeCAD.Parametric
        TubeCAD.Geometry
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKShHealing
        TKGeomBase
        TKGeomAlgo
)
target_compile_definitions(test_solidworks_inspire_05_08
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_solidworks_inspire_05_08 PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidWorksInspireWave2Test COMMAND test_solidworks_inspire_05_08)

add_executable(test_sw_parity_remediation
    Unit/test_sw_parity_remediation.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchProfileOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchProfileOverlay.h
    ${CMAKE_SOURCE_DIR}/resources/tubecad_fusion.qrc
)
target_include_directories(test_sw_parity_remediation
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.UI/src
)
target_link_libraries(test_sw_parity_remediation
    PRIVATE
        TubeCAD.SketchTools
        TubeCAD.SolidTools
        TubeCAD.TubeTools
        TubeCAD.TubeCore
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.Scan
        TubeCAD.Model
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersGeneral
        VTK::InteractionStyle
        VTK::RenderingCore
        TKernel
        TKMath
        TKBRep
        TKG3d
        TKPrim
        TKTopAlgo
)
target_compile_definitions(test_sw_parity_remediation
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_sw_parity_remediation PROPERTIES
    AUTOMOC ON
    AUTORCC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidWorksParityRemediationTest COMMAND test_sw_parity_remediation)

add_executable(test_viewport_datum_plane_sketch_pick
    Unit/test_viewport_datum_plane_sketch_pick.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneActorBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneActorBuilder.h
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneVisualizer.h
)
target_include_directories(test_viewport_datum_plane_sketch_pick
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_viewport_datum_plane_sketch_pick
    PRIVATE
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingAnnotation
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
)
target_compile_definitions(test_viewport_datum_plane_sketch_pick
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_viewport_datum_plane_sketch_pick PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ViewportDatumPlaneSketchPickTest COMMAND test_viewport_datum_plane_sketch_pick)

add_executable(test_finished_sketch_viewport_visibility
    Unit/test_finished_sketch_viewport_visibility.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/DocumentSketchesOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/DocumentSketchesOverlay.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchProfileOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchProfileOverlay.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_finished_sketch_viewport_visibility
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_finished_sketch_viewport_visibility
    PRIVATE
        TubeCAD.UI
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersGeneral
        VTK::FiltersSources
        VTK::RenderingAnnotation
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
)
target_compile_definitions(test_finished_sketch_viewport_visibility
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_finished_sketch_viewport_visibility PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME FinishedSketchViewportVisibilityTest COMMAND test_finished_sketch_viewport_visibility)

add_executable(test_solid_face_sketch_and_instant3d
    Unit/test_solid_face_sketch_and_instant3d.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFaceSelectionOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFaceSelectionOverlay.h
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DDragApplyAndUndo.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorCommit.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorInternal.h
)
target_include_directories(test_solid_face_sketch_and_instant3d
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_solid_face_sketch_and_instant3d
    PRIVATE
        TubeCAD.UI
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKOffset
        TKFillet
)
target_compile_definitions(test_solid_face_sketch_and_instant3d
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_solid_face_sketch_and_instant3d PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidFaceSketchAndInstant3DTest COMMAND test_solid_face_sketch_and_instant3d)

add_executable(test_solidworks_ux_polish_4_items
    Unit/test_solidworks_ux_polish_4_items.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchActiveToolIndicator.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchActiveToolIndicator.h
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorCommit.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorInternal.h
    ${CMAKE_SOURCE_DIR}/src/viewer/DocumentSketchesOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/DocumentSketchesOverlay.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFaceSelectionOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFaceSelectionOverlay.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.h
)
target_include_directories(test_solidworks_ux_polish_4_items
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_solidworks_ux_polish_4_items
    PRIVATE
        TubeCAD.UI
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::InteractionStyle
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKOffset
        TKFillet
)
target_compile_definitions(test_solidworks_ux_polish_4_items
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_solidworks_ux_polish_4_items PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SolidWorksUxPolish4ItemsTest COMMAND test_solidworks_ux_polish_4_items)

add_executable(test_cad_ux_wave1_wave2
    Unit/test_cad_ux_wave1_wave2.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/PlaneContextToolbar.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchSlotPolyCanvasDriver.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchSlotPolyCanvasDriver.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorCommit.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorInternal.h
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneActorBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneActorBuilder.h
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/ReferencePlaneVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_cad_ux_wave1_wave2
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.App/tools
)
target_link_libraries(test_cad_ux_wave1_wave2
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.UI
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::InteractionStyle
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
)
target_compile_definitions(test_cad_ux_wave1_wave2
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_cad_ux_wave1_wave2 PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CadUxWave1Wave2Test COMMAND test_cad_ux_wave1_wave2)

add_executable(test_stage0_core_foundation
    Unit/test_stage0_core_foundation.cpp
)
target_include_directories(test_stage0_core_foundation
    PRIVATE
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.App/tools
)
target_link_libraries(test_stage0_core_foundation
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.TubeTools
        TubeCAD.ScanTools
        TubeCAD.TubeCore
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
)
target_compile_definitions(test_stage0_core_foundation
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage0_core_foundation PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage0CoreFoundationTest COMMAND test_stage0_core_foundation)

add_executable(test_stage0_session_bridge
    Unit/test_stage0_session_bridge.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ProjectSessionStateBridge.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ProjectSessionStateBridge.h
    ${CMAKE_SOURCE_DIR}/src/viewer/DatumPointOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/DatumPointOverlay.h
    ${CMAKE_SOURCE_DIR}/src/viewer/VtkStlLoader.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/VtkStlLoader.h
    ${CMAKE_SOURCE_DIR}/src/core/stl/StlLoader.cpp
    ${CMAKE_SOURCE_DIR}/src/core/stl/StlLoader.h
)
target_include_directories(test_stage0_session_bridge
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.App/tools
)
target_link_libraries(test_stage0_session_bridge
    PRIVATE
        TubeCAD.LegacyCore
        TubeCAD.UI
        TubeCAD.ScanTools
        TubeCAD.TubeTools
        TubeCAD.TubeCore
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::InteractionStyle
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
)
target_compile_definitions(test_stage0_session_bridge
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage0_session_bridge PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage0SessionBridgeTest COMMAND test_stage0_session_bridge)

add_executable(test_stage2a_toporef_v2_and_host_face
    Unit/test_stage2a_toporef_v2_and_host_face.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorCommit.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.h
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorInternal.h
)
target_include_directories(test_stage2a_toporef_v2_and_host_face
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.App/tools
)
target_link_libraries(test_stage2a_toporef_v2_and_host_face
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
)
target_compile_definitions(test_stage2a_toporef_v2_and_host_face
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage2a_toporef_v2_and_host_face PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage2ATopoRefV2AndHostFaceTest COMMAND test_stage2a_toporef_v2_and_host_face)

add_executable(test_stage2b_canonical_core_and_solver
    Unit/test_stage2b_canonical_core_and_solver.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorCommit.cpp
    ${CMAKE_SOURCE_DIR}/src/app/Instant3DManipulatorInternal.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.h
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.h
)
target_include_directories(test_stage2b_canonical_core_and_solver
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.App/tools
)
target_link_libraries(test_stage2b_canonical_core_and_solver
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.SolidTools
        TubeCAD.SketchTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::InteractionStyle
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKDESTEP
        TKXSBase
)
target_compile_definitions(test_stage2b_canonical_core_and_solver
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage2b_canonical_core_and_solver PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage2BCanonicalCoreAndSolverTest COMMAND test_stage2b_canonical_core_and_solver)

add_executable(test_stage3_sandbox_and_sensors
    Unit/test_stage3_sandbox_and_sensors.cpp
)
target_link_libraries(test_stage3_sandbox_and_sensors
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Viewer
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        VTK::IOImage
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKHLR
        TKMesh
)
target_compile_definitions(test_stage3_sandbox_and_sensors
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage3_sandbox_and_sensors PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
vtk_module_autoinit(
    TARGETS test_stage3_sandbox_and_sensors
    MODULES VTK::RenderingCore VTK::RenderingOpenGL2 VTK::IOImage
)
add_test(NAME Stage3SandboxAndSensorsTest COMMAND test_stage3_sandbox_and_sensors)
set_tests_properties(Stage3SandboxAndSensorsTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

add_executable(test_stage4_sidecar_and_eval
    Unit/test_stage4_sidecar_and_eval.cpp
)
target_link_libraries(test_stage4_sidecar_and_eval
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKHLR
        TKMesh
)
target_compile_definitions(test_stage4_sidecar_and_eval
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage4_sidecar_and_eval PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage4SidecarAndEvalTest COMMAND test_stage4_sidecar_and_eval)
set_tests_properties(Stage4SidecarAndEvalTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

add_executable(test_stage4_copilot_bridge_and_ux
    Unit/test_stage4_copilot_bridge_and_ux.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotAssistAndSidecar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.h
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_stage4_copilot_bridge_and_ux
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_stage4_copilot_bridge_and_ux
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKHLR
        TKMesh
)
target_compile_definitions(test_stage4_copilot_bridge_and_ux
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage4_copilot_bridge_and_ux PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage4CopilotBridgeAndUxTest COMMAND test_stage4_copilot_bridge_and_ux)
set_tests_properties(Stage4CopilotBridgeAndUxTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

add_executable(test_stage4_branch2_prompt_and_bridge
    Unit/test_stage4_branch2_prompt_and_bridge.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotAssistAndSidecar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.h
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_stage4_branch2_prompt_and_bridge
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_stage4_branch2_prompt_and_bridge
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel
        TKMath
        TKBRep
        TKG2d
        TKG3d
        TKPrim
        TKTopAlgo
        TKGeomBase
        TKGeomAlgo
        TKShHealing
        TKBO
        TKBool
        TKOffset
        TKFillet
        TKHLR
        TKMesh
)
target_compile_definitions(test_stage4_branch2_prompt_and_bridge
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_stage4_branch2_prompt_and_bridge PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME Stage4Branch2PromptPackAndLiveBridgeTest COMMAND test_stage4_branch2_prompt_and_bridge)
set_tests_properties(Stage4Branch2PromptPackAndLiveBridgeTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

add_executable(test_p0_tube_toporef_and_graph
    Unit/test_p0_tube_toporef_and_graph.cpp
)
target_link_libraries(test_p0_tube_toporef_and_graph
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh
)
target_compile_definitions(test_p0_tube_toporef_and_graph PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_p0_tube_toporef_and_graph PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME P0TubeTopoRefAndGraphTest COMMAND test_p0_tube_toporef_and_graph)

add_executable(test_p0_contract_compliance
    Unit/test_p0_contract_compliance.cpp
)
target_link_libraries(test_p0_contract_compliance
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh
)
target_compile_definitions(test_p0_contract_compliance
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
        VEHICLE_CONTRACT_PATH="${CMAKE_SOURCE_DIR}/docs/vehicle-loop/VehicleContract_EMoto_v1.json"
)
set_target_properties(test_p0_contract_compliance PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME P0ContractComplianceTest COMMAND test_p0_contract_compliance)

add_executable(test_p0_dfm_hardening
    Unit/test_p0_dfm_hardening.cpp
)
target_link_libraries(test_p0_dfm_hardening
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh
)
target_compile_definitions(test_p0_dfm_hardening PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_p0_dfm_hardening PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME P0DfmHardeningTest COMMAND test_p0_dfm_hardening)

add_executable(test_p0_copilot_escape_ux
    Unit/test_p0_copilot_escape_ux.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotAssistAndSidecar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.h
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_p0_copilot_escape_ux
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_p0_copilot_escape_ux
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh
)
target_compile_definitions(test_p0_copilot_escape_ux
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_p0_copilot_escape_ux PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME P0CopilotEscapeUxTest COMMAND test_p0_copilot_escape_ux)
set_tests_properties(P0CopilotEscapeUxTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

set(WEB_P0_PORTABILITY_SOURCES
    Unit/test_web_p0_portability.cpp
)
if(NOT (EMSCRIPTEN OR TUBECAD_SLVS_LINEAR_ARENA))
    list(APPEND WEB_P0_PORTABILITY_SOURCES
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/src/Sketch/SlvsLinearArena.cpp
    )
endif()

add_executable(test_web_p0_portability ${WEB_P0_PORTABILITY_SOURCES})
target_include_directories(test_web_p0_portability
    PRIVATE
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/src
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/thirdparty/solvespace/src
        ${CMAKE_SOURCE_DIR}/libs/TubeCAD.Solver/thirdparty/solvespace/src/platform
)
target_link_libraries(test_web_p0_portability
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh TKDESTEP TKXSBase
)
target_compile_definitions(test_web_p0_portability PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_web_p0_portability PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP0PortabilityAndArenaTest COMMAND test_web_p0_portability)

add_executable(test_web_p0_tcms_tessellator
    Unit/test_web_p0_tcms_tessellator.cpp
)
target_link_libraries(test_web_p0_tcms_tessellator
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh TKDESTEP TKXSBase
)
target_compile_definitions(test_web_p0_tcms_tessellator PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_web_p0_tcms_tessellator PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP0TcmsSceneTessellatorTest COMMAND test_web_p0_tcms_tessellator)

add_executable(test_web_p0_stl_stream_ingestor
    Unit/test_web_p0_stl_stream_ingestor.cpp
)
target_link_libraries(test_web_p0_stl_stream_ingestor
    PRIVATE
        TubeCAD.Scan
)
target_compile_definitions(test_web_p0_stl_stream_ingestor
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
        WEB_P0_STL_FIXTURE_DIR="${CMAKE_BINARY_DIR}/web_p0_stl_fixtures"
)
set_target_properties(test_web_p0_stl_stream_ingestor PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP0StlStreamIngestorTest COMMAND test_web_p0_stl_stream_ingestor)
set_tests_properties(WebP0StlStreamIngestorTest PROPERTIES RUN_SERIAL TRUE)

add_executable(test_web_p0_websocket_worker
    Unit/test_web_p0_websocket_worker.cpp
)
target_link_libraries(test_web_p0_websocket_worker
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Network
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh TKDESTEP TKXSBase
)
target_compile_definitions(test_web_p0_websocket_worker
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
        TUBECAD_WORKER_EXE="$<TARGET_FILE:tubecad_worker>"
)
add_dependencies(test_web_p0_websocket_worker tubecad_worker)
set_target_properties(test_web_p0_websocket_worker PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP0WebSocketWorkerTest COMMAND test_web_p0_websocket_worker)

add_executable(test_web_p2_kernel_bridge
    Unit/test_web_p2_kernel_bridge.cpp
)
target_link_libraries(test_web_p2_kernel_bridge
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh TKDESTEP TKXSBase
)
target_compile_definitions(test_web_p2_kernel_bridge PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_web_p2_kernel_bridge PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP2KernelBridgeTest COMMAND test_web_p2_kernel_bridge)

add_executable(test_web_p3_ai_sensor_bridge
    Unit/test_web_p3_ai_sensor_bridge.cpp
)
target_link_libraries(test_web_p3_ai_sensor_bridge
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh TKDESTEP TKXSBase
)
target_compile_definitions(test_web_p3_ai_sensor_bridge PRIVATE TUBECAD_NEW_MODEL=1 NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_web_p3_ai_sensor_bridge PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP3AiSensorBridgeTest COMMAND test_web_p3_ai_sensor_bridge)

add_executable(test_b1_smart_dimension
    Unit/test_b1_smart_dimension.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchInlineDimModifyPill.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchInlineDimModifyPill.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchSmartDimensionDriver.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchSmartDimensionDriver.h
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchInteractorStyle.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.h
)
target_include_directories(test_b1_smart_dimension
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_b1_smart_dimension
    PRIVATE
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::InteractionStyle
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_smart_dimension
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_smart_dimension PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1SmartDimensionTest COMMAND test_b1_smart_dimension)

add_executable(test_b1_relations_and_badges
    Unit/test_b1_relations_and_badges.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintController.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchConstraintHelpers.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchInContextRelationPopup.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchInContextRelationPopup.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchRelationBadgeOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchRelationBadgeOverlay.h
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/SketchToolbar.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchVisualizer.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SketchDimensionVisualBuilder.h
)
target_include_directories(test_b1_relations_and_badges
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_b1_relations_and_badges
    PRIVATE
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingAnnotation
        VTK::RenderingFreeType
        VTK::RenderingOpenGL2
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_relations_and_badges
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_relations_and_badges PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1RelationsAndBadgesTest COMMAND test_b1_relations_and_badges)

add_executable(test_b1_offset_chain_and_caps
    Unit/test_b1_offset_chain_and_caps.cpp
)
target_link_libraries(test_b1_offset_chain_and_caps
    PRIVATE
        TubeCAD.SketchTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_offset_chain_and_caps
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_offset_chain_and_caps PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1OffsetChainAndCapsTest COMMAND test_b1_offset_chain_and_caps)

add_executable(test_b1_box_selection
    Unit/test_b1_box_selection.cpp
)
target_link_libraries(test_b1_box_selection
    PRIVATE
        TubeCAD.SelectionCore
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_box_selection
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_box_selection PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1BoxSelectionTest COMMAND test_b1_box_selection)

add_executable(test_b1_toolfirst_and_gaps
    Unit/test_b1_toolfirst_and_gaps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ToolFirstWorkflowCoordinator.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ToolFirstWorkflowCoordinator.h
    ${CMAKE_SOURCE_DIR}/src/app/SketchGapMagnifierOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SketchGapMagnifierOverlay.h
)
target_include_directories(test_b1_toolfirst_and_gaps
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_b1_toolfirst_and_gaps
    PRIVATE
        TubeCAD.Model
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        VTK::CommonCore
        VTK::RenderingCore
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_toolfirst_and_gaps
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_toolfirst_and_gaps PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1ToolFirstAndGapsTest COMMAND test_b1_toolfirst_and_gaps)

add_executable(test_b1_draw_tools_and_repeat
    Unit/test_b1_draw_tools_and_repeat.cpp
    ${CMAKE_SOURCE_DIR}/src/app/RepeatLastCommandTracker.cpp
    ${CMAKE_SOURCE_DIR}/src/app/RepeatLastCommandTracker.h
)
target_include_directories(test_b1_draw_tools_and_repeat
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(test_b1_draw_tools_and_repeat
    PRIVATE
        TubeCAD.SketchTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b1_draw_tools_and_repeat
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b1_draw_tools_and_repeat PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B1DrawToolsAndRepeatTest COMMAND test_b1_draw_tools_and_repeat)

add_executable(test_b2_s1_cut_extrude_parity
    Unit/test_b2_s1_cut_extrude_parity.cpp
)
target_link_libraries(test_b2_s1_cut_extrude_parity
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b2_s1_cut_extrude_parity
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s1_cut_extrude_parity PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2CutExtrudeParityTest COMMAND test_b2_s1_cut_extrude_parity)

add_executable(test_b2_s2_hole_wizard_face_hosted
    Unit/test_b2_s2_hole_wizard_face_hosted.cpp
)
target_link_libraries(test_b2_s2_hole_wizard_face_hosted
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b2_s2_hole_wizard_face_hosted
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s2_hole_wizard_face_hosted PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2HoleWizardFaceHostedTest COMMAND test_b2_s2_hole_wizard_face_hosted)

add_executable(test_b2_s3_datum_brep_parametric
    Unit/test_b2_s3_datum_brep_parametric.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SolidRaycastHelper.cpp
)
target_include_directories(test_b2_s3_datum_brep_parametric
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(test_b2_s3_datum_brep_parametric
    PRIVATE
        TubeCAD.ScanTools
        TubeCAD.AppCore
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b2_s3_datum_brep_parametric
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s3_datum_brep_parametric PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2DatumBRepParametricTest COMMAND test_b2_s3_datum_brep_parametric)

add_executable(test_b2_s4_extrude_draft_thin_revolve
    Unit/test_b2_s4_extrude_draft_thin_revolve.cpp
)
target_link_libraries(test_b2_s4_extrude_draft_thin_revolve
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b2_s4_extrude_draft_thin_revolve
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s4_extrude_draft_thin_revolve PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2ExtrudeDraftThinRevolveTest COMMAND test_b2_s4_extrude_draft_thin_revolve)

add_executable(test_b2_s5_sweep_loft_rib
    Unit/test_b2_s5_sweep_loft_rib.cpp
)
target_link_libraries(test_b2_s5_sweep_loft_rib
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b2_s5_sweep_loft_rib
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s5_sweep_loft_rib PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2SweepLoftRibTest COMMAND test_b2_s5_sweep_loft_rib)

add_executable(test_b2_s6_section_cap_and_e2e
    Unit/test_b2_s6_section_cap_and_e2e.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SectionCapPipeline.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SolidRaycastHelper.cpp
)
target_include_directories(test_b2_s6_section_cap_and_e2e
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(test_b2_s6_section_cap_and_e2e
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersGeneral
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet TKMesh
)
target_compile_definitions(test_b2_s6_section_cap_and_e2e
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b2_s6_section_cap_and_e2e PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME B2SectionCapAndE2ETest COMMAND test_b2_s6_section_cap_and_e2e)

add_executable(test_b3_s1_combine_bodies
    Unit/test_b3_s1_combine_bodies.cpp
)
target_link_libraries(test_b3_s1_combine_bodies
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b3_s1_combine_bodies
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s1_combine_bodies PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3CombineBodiesTest COMMAND test_b3_s1_combine_bodies)

add_executable(test_b3_s2_universal_measure
    Unit/test_b3_s2_universal_measure.cpp
)
target_link_libraries(test_b3_s2_universal_measure
    PRIVATE
        TubeCAD.UI
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKBO
)
target_compile_definitions(test_b3_s2_universal_measure
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s2_universal_measure PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3UniversalMeasureTest COMMAND test_b3_s2_universal_measure)

add_executable(test_b3_s3_pattern_mirror
    Unit/test_b3_s3_pattern_mirror.cpp
)
target_link_libraries(test_b3_s3_pattern_mirror
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b3_s3_pattern_mirror
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s3_pattern_mirror PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3PatternMirrorTest COMMAND test_b3_s3_pattern_mirror)

add_executable(test_b3_s4_chamfer_fillet
    Unit/test_b3_s4_chamfer_fillet.cpp
)
target_link_libraries(test_b3_s4_chamfer_fillet
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b3_s4_chamfer_fillet
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s4_chamfer_fillet PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3ChamferFilletTest COMMAND test_b3_s4_chamfer_fillet)

add_executable(test_b3_s5_shell_offset
    Unit/test_b3_s5_shell_offset.cpp
)
target_link_libraries(test_b3_s5_shell_offset
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b3_s5_shell_offset
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s5_shell_offset PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3ShellOffsetTest COMMAND test_b3_s5_shell_offset)

add_executable(test_b3_s6_movecopy_mass
    Unit/test_b3_s6_movecopy_mass.cpp
)
target_link_libraries(test_b3_s6_movecopy_mass
    PRIVATE
        TubeCAD.SolidTools
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKOffset TKFillet
)
target_compile_definitions(test_b3_s6_movecopy_mass
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b3_s6_movecopy_mass PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB3MoveCopyMassTest COMMAND test_b3_s6_movecopy_mass)

add_executable(test_b4_s1_cutlist_shop_pack
    Unit/test_b4_s1_cutlist_shop_pack.cpp
)
target_link_libraries(test_b4_s1_cutlist_shop_pack
    PRIVATE
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKDESTEP TKXSBase
)
target_compile_definitions(test_b4_s1_cutlist_shop_pack
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b4_s1_cutlist_shop_pack PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB4CutListShopPackTest COMMAND test_b4_s1_cutlist_shop_pack)

add_executable(test_b4_s2_tube_box_and_sketch
    Unit/test_b4_s2_tube_box_and_sketch.cpp
)
target_link_libraries(test_b4_s2_tube_box_and_sketch
    PRIVATE
        TubeCAD.TubeTools
        TubeCAD.AppCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_b4_s2_tube_box_and_sketch
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b4_s2_tube_box_and_sketch PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB4TubeBoxAndSketchTest COMMAND test_b4_s2_tube_box_and_sketch)

add_executable(test_b4_s4_fab_notch_jig
    Unit/test_b4_s4_fab_notch_jig.cpp
)
target_link_libraries(test_b4_s4_fab_notch_jig
    PRIVATE
        TubeCAD.TubeTools
        TubeCAD.AppCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_b4_s4_fab_notch_jig
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b4_s4_fab_notch_jig PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB4FabNotchJigTest COMMAND test_b4_s4_fab_notch_jig)

add_executable(test_b4_s5_scan_bridge
    Unit/test_b4_s5_scan_bridge.cpp
)
target_link_libraries(test_b4_s5_scan_bridge
    PRIVATE
        TubeCAD.ScanTools
        TubeCAD.TubeTools
        TubeCAD.AppCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_b4_s5_scan_bridge
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b4_s5_scan_bridge PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB4ScanBridgeTest COMMAND test_b4_s5_scan_bridge)

add_executable(test_b4_s6_notch_history
    Unit/test_b4_s6_notch_history.cpp
)
target_link_libraries(test_b4_s6_notch_history
    PRIVATE
        TubeCAD.TubeTools
        TubeCAD.AppCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_b4_s6_notch_history
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_b4_s6_notch_history PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME StageB4NotchHistoryTest COMMAND test_b4_s6_notch_history)

add_executable(test_c2_s1_domain_and_resolver
    Unit/test_c2_s1_domain_and_resolver.cpp
)
target_link_libraries(test_c2_s1_domain_and_resolver
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKFillet TKOffset
)
target_compile_definitions(test_c2_s1_domain_and_resolver
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_c2_s1_domain_and_resolver PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CopilotV2DomainAndResolverTest COMMAND test_c2_s1_domain_and_resolver)

add_executable(test_c2_s2_verifier_shs_and_snapshot
    Unit/test_c2_s2_verifier_shs_and_snapshot.cpp
)
target_link_libraries(test_c2_s2_verifier_shs_and_snapshot
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_c2_s2_verifier_shs_and_snapshot
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_c2_s2_verifier_shs_and_snapshot PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CopilotV2VerifierShsAndSnapshotTest COMMAND test_c2_s2_verifier_shs_and_snapshot)

add_executable(test_c2_s3_rpc_tools_and_security
    Unit/test_c2_s3_rpc_tools_and_security.cpp
)
target_link_libraries(test_c2_s3_rpc_tools_and_security
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO
)
target_compile_definitions(test_c2_s3_rpc_tools_and_security
    PRIVATE
        TUBECAD_NEW_MODEL=1
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_c2_s3_rpc_tools_and_security PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CopilotV2RpcToolsAndSecurityTest COMMAND test_c2_s3_rpc_tools_and_security)

add_executable(test_c2_s5_live_ux_wiring
    Unit/test_c2_s5_live_ux_wiring.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotAssistAndSidecar.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotController.h
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.h
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotSelectionPicker.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotSelectionPicker.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SolidFeaturePreviewOverlay.h
)
target_include_directories(test_c2_s5_live_ux_wiring
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/viewer
)
target_link_libraries(test_c2_s5_live_ux_wiring
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeTools
        TubeCAD.AppCore
        TubeCAD.UI
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        TubeCAD.Parametric
        TubeCAD.Solver
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        VTK::CommonCore
        VTK::CommonDataModel
        VTK::FiltersCore
        VTK::FiltersSources
        VTK::RenderingCore
        VTK::RenderingOpenGL2
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKHLR TKMesh
)
target_compile_definitions(test_c2_s5_live_ux_wiring
    PRIVATE
        TUBECAD_NEW_MODEL=1
        TUBECAD_HAS_FUSION_SHELL=1
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_c2_s5_live_ux_wiring PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CopilotV2LiveUxWiringTest COMMAND test_c2_s5_live_ux_wiring)

add_executable(test_c2_s6_eval_and_gemini
    Unit/test_c2_s6_eval_and_gemini.cpp
)
target_link_libraries(test_c2_s6_eval_and_gemini
    PRIVATE
        Qt6::Core
)
target_compile_definitions(test_c2_s6_eval_and_gemini
    PRIVATE
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
        TUBECAD_WORKER_EXE="$<TARGET_FILE:tubecad_worker>"
)
add_dependencies(test_c2_s6_eval_and_gemini tubecad_worker)
set_target_properties(test_c2_s6_eval_and_gemini PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME CopilotV2EvalAndGeminiTest COMMAND test_c2_s6_eval_and_gemini)
set_tests_properties(CopilotV2EvalAndGeminiTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

# Sheet Metal Wave 3 — SM-S1 Pure Layer-2 Kernel Tests (GB-SM-01..03, 13-Base, NEG-05)
add_executable(test_sm_s1_rules_math_base
    Unit/test_sm_s1_rules_math_base.cpp
)
target_link_libraries(test_sm_s1_rules_math_base
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s1_rules_math_base
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_sm_s1_rules_math_base PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SheetMetalKernelTest COMMAND test_sm_s1_rules_math_base)

# Sheet Metal Wave 3 — SM-S2 Pure Layer-2 Flanges & Bends + Up-to-STL Tests (GB-SM-04..08, 13)
add_executable(test_sm_s2_flanges_bends
    Unit/test_sm_s2_flanges_bends.cpp
)
target_link_libraries(test_sm_s2_flanges_bends
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s2_flanges_bends
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
)
set_target_properties(test_sm_s2_flanges_bends PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SheetMetalFlangeTest COMMAND test_sm_s2_flanges_bends)

add_executable(test_sm_s2_scan_integration
    Unit/test_sm_s2_scan_integration.cpp
)
target_link_libraries(test_sm_s2_scan_integration
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s2_scan_integration
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_sm_s2_scan_integration PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SheetMetalScanIntegrationTest COMMAND test_sm_s2_scan_integration)

# Sheet Metal Wave 3 — SM-S3 Corners, Cuts, Etch, Tab & Slot & STEP BendGraphUnfolder (GB-SM-09..12, NEG-06)
add_executable(test_sm_s3_corners_cuts
    Unit/test_sm_s3_corners_cuts.cpp
)
target_link_libraries(test_sm_s3_corners_cuts
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s3_corners_cuts PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s3_corners_cuts PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalCornerCutTest COMMAND test_sm_s3_corners_cuts)

add_executable(test_sm_s3_tab_slot
    Unit/test_sm_s3_tab_slot.cpp
)
target_link_libraries(test_sm_s3_tab_slot
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s3_tab_slot PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s3_tab_slot PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalTabSlotTest COMMAND test_sm_s3_tab_slot)

add_executable(test_sm_s3_step_unfold
    Unit/test_sm_s3_step_unfold.cpp
)
target_link_libraries(test_sm_s3_step_unfold
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKDESTEP TKXSBase
)
target_compile_definitions(test_sm_s3_step_unfold PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s3_step_unfold PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalStepUnfoldTest COMMAND test_sm_s3_step_unfold)

# Sheet Metal Wave 3 — SM-S4 Flat Pattern, 4-Rule Press-Brake DFM, Fold Sim, 5-Layer DXF & Workspace (GB-SM-14, 15, NEG-01..04, NEG-07)
add_executable(test_sm_s4_dfm_and_foldsim
    Unit/test_sm_s4_dfm_and_foldsim.cpp
)
target_link_libraries(test_sm_s4_dfm_and_foldsim
    PRIVATE
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s4_dfm_and_foldsim PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s4_dfm_and_foldsim PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalDfmTest COMMAND test_sm_s4_dfm_and_foldsim --dfm)
add_test(NAME SheetMetalTriViewAndSimTest COMMAND test_sm_s4_dfm_and_foldsim --sim)
set_tests_properties(SheetMetalTriViewAndSimTest PROPERTIES RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

add_executable(test_sm_s4_dxf_and_workspace
    Unit/test_sm_s4_dxf_and_workspace.cpp
)
target_link_libraries(test_sm_s4_dxf_and_workspace
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s4_dxf_and_workspace PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s4_dxf_and_workspace PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalDxfExportTest COMMAND test_sm_s4_dxf_and_workspace)

add_executable(test_sm_s2_s4_audit_regressions
    Unit/test_sm_s2_s4_audit_regressions.cpp
)
target_link_libraries(test_sm_s2_s4_audit_regressions
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKDESTEP TKXSBase
)
target_compile_definitions(test_sm_s2_s4_audit_regressions PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sm_s2_s4_audit_regressions PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalAuditRegressionsTest COMMAND test_sm_s2_s4_audit_regressions)

# Sheet Metal Wave 3 — SM-S5 Desktop UI Ribbon, 21 SVGs, Sidebar, Layer-4 SheetMetalTools & Pull Mini-Bar
add_executable(test_sm_s5_ui_tools_and_ribbon
    Unit/test_sm_s5_ui_tools_and_ribbon.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SheetMetalRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SheetMetalPullMiniBar.cpp
)
target_include_directories(test_sm_s5_ui_tools_and_ribbon PRIVATE ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sm_s5_ui_tools_and_ribbon
    PRIVATE
        TubeCAD.UI
        TubeCAD.SheetMetalTools
        TubeCAD.SheetMetalCore
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Scan
        TubeCAD.Geometry
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet TKDESTEP TKXSBase
)
target_compile_definitions(test_sm_s5_ui_tools_and_ribbon PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sm_s5_ui_tools_and_ribbon PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalUiToolsTest COMMAND test_sm_s5_ui_tools_and_ribbon)

# Sheet Metal Wave 3 — SM-S6 INS-SW-12 Simultaneous Tri-View Drawer, 2D Flat Canvas, DFM HUD & Fold Sim Bar
add_executable(test_sm_s6_triview_and_dfm_ui
    Unit/test_sm_s6_triview_and_dfm_ui.cpp
)
target_link_libraries(test_sm_s6_triview_and_dfm_ui
    PRIVATE
        TubeCAD.UI
        TubeCAD.SheetMetalTools
        TubeCAD.SheetMetalCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s6_triview_and_dfm_ui PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sm_s6_triview_and_dfm_ui PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON AUTOMOC ON MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
add_test(NAME SheetMetalTriViewUiTest COMMAND test_sm_s6_triview_and_dfm_ui)

# Sheet Metal Wave 3 — SM-S7 Co-Pilot v3, Sheet Metal MCP Tools, TCMS Overlay & Eval v3 Parity
add_executable(test_sm_s7_copilot_parity
    Unit/test_sm_s7_copilot_parity.cpp
)
target_link_libraries(test_sm_s7_copilot_parity
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.SheetMetalCore
        TubeCAD.TubeCore
        TubeCAD.Model
        TubeCAD.Geometry
        Qt6::Core
        Eigen3::Eigen
        TKernel TKMath TKBRep TKG2d TKG3d TKPrim TKTopAlgo TKGeomBase TKGeomAlgo TKShHealing TKBO TKBool TKOffset TKFillet
)
target_compile_definitions(test_sm_s7_copilot_parity
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
        TUBECAD_WORKER_EXE="$<TARGET_FILE:tubecad_worker>"
)
add_dependencies(test_sm_s7_copilot_parity tubecad_worker)
set_target_properties(test_sm_s7_copilot_parity PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SheetMetalCopilotParityTest COMMAND test_sm_s7_copilot_parity)
set_tests_properties(SheetMetalCopilotParityTest PROPERTIES LABELS "AI_REPLAY" RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

# Surface / Sub-D POC — Slice P1 (OpenSubdiv v3.8.0 + SubDCage + OcctPatchBridge)
add_executable(test_surface_poc_p1_opensubdiv_brep
    Unit/test_surface_poc_p1_opensubdiv_brep.cpp
)
target_link_libraries(test_surface_poc_p1_opensubdiv_brep
    PRIVATE
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        Eigen3::Eigen
)
target_compile_definitions(test_surface_poc_p1_opensubdiv_brep
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_surface_poc_p1_opensubdiv_brep PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfacePocP1Test COMMAND test_surface_poc_p1_opensubdiv_brep)

# Surface / Sub-D POC — Slice P2 (SubDCageThickener + ShrinkWrapSolver)
add_executable(test_surface_poc_p2_thicken_shrinkwrap
    Unit/test_surface_poc_p2_thicken_shrinkwrap.cpp
)
target_link_libraries(test_surface_poc_p2_thicken_shrinkwrap
    PRIVATE
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_surface_poc_p2_thicken_shrinkwrap PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_surface_poc_p2_thicken_shrinkwrap PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfacePocP2Test COMMAND test_surface_poc_p2_thicken_shrinkwrap)

# Surface / Sub-D POC — Slice P3 (ScanRoiMeshCleaner + InstantMeshesAdapter)
add_executable(test_surface_poc_p3_remesh_cleaner
    Unit/test_surface_poc_p3_remesh_cleaner.cpp
)
target_link_libraries(test_surface_poc_p3_remesh_cleaner
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_surface_poc_p3_remesh_cleaner PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_surface_poc_p3_remesh_cleaner PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfacePocP3Test COMMAND test_surface_poc_p3_remesh_cleaner)

# Surface / Sub-D POC — Slice P4 (Full 6-Step Headless Pipeline on PG1_aligned.stl ROI A & ROI B)
add_executable(poc_pg1_surface_pipeline
    Unit/test_surface_poc_p4_pg1_pipeline.cpp
)
target_link_libraries(poc_pg1_surface_pipeline
    PRIVATE
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(poc_pg1_surface_pipeline
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(poc_pg1_surface_pipeline PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfacePocPg1PipelineTest COMMAND poc_pg1_surface_pipeline)
set_tests_properties(SurfacePocPg1PipelineTest PROPERTIES RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

# Surface / Sub-D Spike P5 — [P5-SPIKE-GATE] OcctSurfaceTrimSplitOps (GB-SF-09 & GB-SF-NEG-05)
add_executable(test_surface_spike_p5_trim_split
    Unit/test_surface_spike_p5_trim_split.cpp
)
target_link_libraries(test_surface_spike_p5_trim_split
    PRIVATE
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        Eigen3::Eigen
)
target_compile_definitions(test_surface_spike_p5_trim_split
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_surface_spike_p5_trim_split PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceTrimSplitP5Test COMMAND test_surface_spike_p5_trim_split)
set_tests_properties(SurfaceTrimSplitP5Test PROPERTIES RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")

include(SurfaceTests.cmake)

include(${CMAKE_SOURCE_DIR}/cmake/TubeCADTestChecks.cmake)
tubecad_enable_directory_test_assertions()

add_test(NAME ArchitectureGuardrailsTest
    COMMAND ${CMAKE_COMMAND}
        -DREPO_ROOT=${CMAKE_SOURCE_DIR}
        -DWORK_ROOT=${CMAKE_BINARY_DIR}/guardrails_test_tmp
        -P ${CMAKE_SOURCE_DIR}/tests/CMake/test_architecture_guardrails.cmake
)
