# tests/SurfaceTests.cmake
# Layer 1-2 Headless Surface / Sub-D Wave 1 TDD Test Suites (SF-S1..SF-S2).
# Included from tests/CMakeLists.txt BEFORE TubeCADTestChecks.cmake so
# tubecad_enable_directory_test_assertions() enforces /UNDEBUG on every target in Release.

# --- SF-S1: FastTessellator (GB-SF-02 & GB-SF-10 Draft) ---
add_executable(test_sf_s1_fast_tessellator
    Unit/test_sf_s1_fast_tessellator.cpp
)
target_link_libraries(test_sf_s1_fast_tessellator
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s1_fast_tessellator PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s1_fast_tessellator PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDFastTessellatorTest COMMAND test_sf_s1_fast_tessellator)

# --- SF-S1: Topology Ops, Return Flange, Crease Auto-Fade & OBJ Codec (GB-SF-03, 05, 09, NEG-03) ---
add_executable(test_sf_s1_topology_and_flange
    Unit/test_sf_s1_topology_and_flange.cpp
)
target_link_libraries(test_sf_s1_topology_and_flange
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s1_topology_and_flange PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s1_topology_and_flange PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDTopologyOpsTest COMMAND test_sf_s1_topology_and_flange --topo)
add_test(NAME SubDReturnFlangeTest COMMAND test_sf_s1_topology_and_flange --flange)
add_test(NAME SubDCreaseDartTest COMMAND test_sf_s1_topology_and_flange --crease)

# --- SF-S1: Live Symmetry & Primitives Ext (GB-SF-04, GB-SF-06 Loft/OffsetWrap) ---
add_executable(test_sf_s1_symmetry_and_primitives
    Unit/test_sf_s1_symmetry_and_primitives.cpp
)
target_link_libraries(test_sf_s1_symmetry_and_primitives
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s1_symmetry_and_primitives PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s1_symmetry_and_primitives PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDSymmetryOpsTest COMMAND test_sf_s1_symmetry_and_primitives --sym)
add_test(NAME SubDPrimitivesExtTest COMMAND test_sf_s1_symmetry_and_primitives --prim)

# --- SF-S2: Smart Scan ROI & PG1 Auto-Quad Wrap (GB-SF-01) ---
add_executable(test_sf_s2_smart_roi_and_autoquad
    Unit/test_sf_s2_smart_roi_and_autoquad.cpp
)
target_link_libraries(test_sf_s2_smart_roi_and_autoquad
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s2_smart_roi_and_autoquad
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_sf_s2_smart_roi_and_autoquad PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ScanSmartRoiTest COMMAND test_sf_s2_smart_roi_and_autoquad --roi)
add_test(NAME SurfacePg1AutoQuadTest COMMAND test_sf_s2_smart_roi_and_autoquad --pg1)

# --- SF-S2: Keep-Out Clearance Engine & 4 Wheel Arch Envelopes Q4 (GB-SF-06) ---
add_executable(test_sf_s2_keepout_and_wheelarch
    Unit/test_sf_s2_keepout_and_wheelarch.cpp
)
target_link_libraries(test_sf_s2_keepout_and_wheelarch
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s2_keepout_and_wheelarch PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s2_keepout_and_wheelarch PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME KeepOutAndWheelArchTest COMMAND test_sf_s2_keepout_and_wheelarch)

# --- SF-S2: ShrinkWrap Hybrid Pin/Free-Pull & Deviation Map (GB-SF-08 + GB-SF-01 L1) ---
add_executable(test_sf_s2_shrinkwrap_hybrid
    Unit/test_sf_s2_shrinkwrap_hybrid.cpp
)
target_link_libraries(test_sf_s2_shrinkwrap_hybrid
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s2_shrinkwrap_hybrid
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_sf_s2_shrinkwrap_hybrid PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME ShrinkWrapHybridZoneTest COMMAND test_sf_s2_shrinkwrap_hybrid)

# --- SF-S2: Diagnostic Thicken, Mold Offset & Composite Tags (GB-SF-NEG-01 & GB-SF-10) ---
add_executable(test_sf_s2_diagnostic_thicken
    Unit/test_sf_s2_diagnostic_thicken.cpp
)
target_link_libraries(test_sf_s2_diagnostic_thicken
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s2_diagnostic_thicken PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s2_diagnostic_thicken PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDDiagnosticThickenTest COMMAND test_sf_s2_diagnostic_thicken)

# --- SF-S3: Flatten SubDFlatPad, FaceProvenanceMap, Hole M8 Rebuild & CAD Match (GB-SF-05) ---
add_executable(test_sf_s3_flatten_pin_match
    Unit/test_sf_s3_flatten_pin_match.cpp
)
target_link_libraries(test_sf_s3_flatten_pin_match
    PRIVATE
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s3_flatten_pin_match PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s3_flatten_pin_match PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDFlattenPinMatchTest COMMAND test_sf_s3_flatten_pin_match)

# --- SF-S3: Fairing Boss UpToBody + OuterSkinUntouched + Hard-Block (GB-SF-07 & GB-SF-NEG-02) ---
add_executable(test_sf_s3_fairing_boss
    Unit/test_sf_s3_fairing_boss.cpp
)
target_link_libraries(test_sf_s3_fairing_boss
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s3_fairing_boss PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s3_fairing_boss PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME FairingBossOuterSkinTest COMMAND test_sf_s3_fairing_boss)

# --- SF-S3: .tcproj v3 Cache/ZipBomb, STEP Q3, FeatureRegistry==17, Trim/Split & 5 VerifierLoop Oracles ---
add_executable(test_sf_s3_persistence_step_lifecycle
    Unit/test_sf_s3_persistence_step_lifecycle.cpp
)
target_link_libraries(test_sf_s3_persistence_step_lifecycle
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s3_persistence_step_lifecycle PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_s3_persistence_step_lifecycle PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfacePersistenceAndStepTest COMMAND test_sf_s3_persistence_step_lifecycle --persistence)
set_tests_properties(SurfacePersistenceAndStepTest PROPERTIES RESOURCE_LOCK "AI_SANDBOX_BENCHMARK")
add_test(NAME SurfaceSessionLifecycleTest COMMAND test_sf_s3_persistence_step_lifecycle --lifecycle)

# --- SF-S4: Desktop Shell v2.1, Surface Ribbon 17 buttons, 19 SVGs, Sidebar Keep-Out & Cards (GB-SF-UI-01) ---
add_executable(test_sf_s4_ui_shell_and_ribbon
    Unit/test_sf_s4_ui_shell_and_ribbon.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDModelingCards.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDModelingCards.h
)
target_include_directories(test_sf_s4_ui_shell_and_ribbon PRIVATE ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sf_s4_ui_shell_and_ribbon
    PRIVATE
        TubeCAD.UI
        TubeCAD.SurfaceTools
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s4_ui_shell_and_ribbon PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_s4_ui_shell_and_ribbon PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceUiShellTest COMMAND test_sf_s4_ui_shell_and_ribbon)

# --- SF-S4: Sub-D Picker, Triad Gizmo, Overlay < 16 ms, Fold Red Block & SurfaceTools (GB-SF-02 & GB-SF-NEG-03 UI) ---
add_executable(test_sf_s4_edit_interaction
    Unit/test_sf_s4_edit_interaction.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDCagePicker.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDTriadGizmo.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDTriadGizmo.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDCageOverlay.cpp
)
target_include_directories(test_sf_s4_edit_interaction PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_sf_s4_edit_interaction
    PRIVATE
        TubeCAD.SurfaceTools
        TubeCAD.SelectionCore
        TubeCAD.UI
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        ${VTK_LIBRARIES}
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::OpenGLWidgets
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s4_edit_interaction PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_s4_edit_interaction PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDEditInteractionTest COMMAND test_sf_s4_edit_interaction)

# --- SF-S4: LIFO Outermost EventFilter Isolation (GB-SF-NEG-04) ---
add_executable(test_sf_s4_event_isolation
    Unit/test_sf_s4_event_isolation.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDEventFilter.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDEventFilter.h
)
target_include_directories(test_sf_s4_event_isolation PRIVATE ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sf_s4_event_isolation
    PRIVATE
        TubeCAD.UI
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)
target_compile_definitions(test_sf_s4_event_isolation PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_s4_event_isolation PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceEventIsolationTest COMMAND test_sf_s4_event_isolation)

# --- SF-S5: SurfaceInspectionStrip, Mutual Exclusion, [S] Finder, Draft/Zebra/Thicken UI, Dynamic panelUid & Q2/Q3 Dialogs ---
add_executable(test_sf_s5_inspection_strip_and_ui
    Unit/test_sf_s5_inspection_strip_and_ui.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ModernRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SheetMetalRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceExportAndSaveDialogs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceExportAndSaveDialogs.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SurfaceAnalysisOverlay.cpp
)
target_include_directories(test_sf_s5_inspection_strip_and_ui PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sf_s5_inspection_strip_and_ui
    PRIVATE
        TubeCAD.UI
        TubeCAD.SurfaceTools
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        ${VTK_LIBRARIES}
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::OpenGLWidgets
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s5_inspection_strip_and_ui PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_s5_inspection_strip_and_ui PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceInspectionStripTest COMMAND test_sf_s5_inspection_strip_and_ui)

# --- SF-S5: AsyncBRepConvert 20-cycle Race (GB-SF-NEG-06), DiagnosticFallback (GB-SF-NEG-03) & Tier-4 TrimSplitWorker ---
add_executable(test_sf_s5_async_convert_race
    Unit/test_sf_s5_async_convert_race.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SubDAsyncConvertWorker.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SubDAsyncConvertWorker.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDCageOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SurfaceAnalysisOverlay.cpp
)
target_include_directories(test_sf_s5_async_convert_race PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sf_s5_async_convert_race
    PRIVATE
        TubeCAD.UI
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        ${VTK_LIBRARIES}
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::OpenGLWidgets
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s5_async_convert_race PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_s5_async_convert_race PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceAsyncConvertTest COMMAND test_sf_s5_async_convert_race)

# --- SF-S6: Dual-Edition Co-Pilot & WASM Surface Parity (GB-SF-12 + AI Eval v4 8/8) ---
add_executable(test_sf_s6_copilot_wasm_parity
    Unit/test_sf_s6_copilot_wasm_parity.cpp
)
target_link_libraries(test_sf_s6_copilot_wasm_parity
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_s6_copilot_wasm_parity
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
        TUBECAD_WORKER_EXE="$<TARGET_FILE:tubecad_worker>"
)
set_target_properties(test_sf_s6_copilot_wasm_parity PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceWasmParityTest COMMAND test_sf_s6_copilot_wasm_parity)
set_tests_properties(SurfaceWasmParityTest PROPERTIES
    LABELS "AI_REPLAY"
    RESOURCE_LOCK "AI_SANDBOX_BENCHMARK"
    TIMEOUT 420
)

# --- Wave 2 W2-S1: Extended Primitives, Align Geom, Deformers & Quadize (GB-SF-W2-01..04, NEG-01) ---
add_executable(test_sf_w2_s1_prim_align_deform
    Unit/test_sf_w2_s1_prim_align_deform.cpp
)
target_link_libraries(test_sf_w2_s1_prim_align_deform
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_w2_s1_prim_align_deform PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_w2_s1_prim_align_deform PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDWave2PrimAlignDeformTest COMMAND test_sf_w2_s1_prim_align_deform)

# --- Wave 2 W2-S2: Multi-Res Local-Frame LOD, Power Shell 5.0 & Dimension-Driven Sub-D (GB-SF-W2-05..07, NEG-02..03) ---
add_executable(test_sf_w2_s2_lod_powershell_dim
    Unit/test_sf_w2_s2_lod_powershell_dim.cpp
)
target_link_libraries(test_sf_w2_s2_lod_powershell_dim
    PRIVATE
        TubeCAD.SubDCore
        TubeCAD.Scan
        Eigen3::Eigen
)
target_compile_definitions(test_sf_w2_s2_lod_powershell_dim
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
set_target_properties(test_sf_w2_s2_lod_powershell_dim PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SubDWave2LodPowerShellDimTest COMMAND test_sf_w2_s2_lod_powershell_dim)

# --- Wave 2 W2-S3: Layer 2 G2 Curvature Match, SubD3DCurveFeature -> Sweep, .tcproj v3 wave2Ext & Oracles (GB-SF-W2-08..10, NEG-04) ---
add_executable(test_sf_w2_s3_g2_curve3d_persist
    Unit/test_sf_w2_s3_g2_curve3d_persist.cpp
)
target_link_libraries(test_sf_w2_s3_g2_curve3d_persist
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_w2_s3_g2_curve3d_persist PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_sf_w2_s3_g2_curve3d_persist PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceWave2G2CurvePersistTest COMMAND test_sf_w2_s3_g2_curve3d_persist)

# --- Wave 2 W2-S4: Desktop UI, 5 Wave 2 Tools, 3D Curve Overlay, 0 px^2 Overlap & Live Controller (GB-SF-W2-11) ---
add_executable(test_sf_w2_s4_ui_and_tools
    Unit/test_sf_w2_s4_ui_and_tools.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ModernRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SheetMetalRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SpatialCopilotOverlays.h
    ${CMAKE_SOURCE_DIR}/src/app/SubDAsyncConvertWorker.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SubDAsyncConvertWorker.h
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceRibbonSpecs.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDEventFilter.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDEventFilter.h
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDModelingCards.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceSubDModelingCards.h
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWorkflowCards.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWorkflowCards.h
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWave2Cards.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWave2Cards.h
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWave2Controller.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWave2ControllerOps.cpp
    ${CMAKE_SOURCE_DIR}/src/app/SurfaceWave2Controller.h
    ${CMAKE_SOURCE_DIR}/src/viewer/SubDCageOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/SurfaceAnalysisOverlay.cpp
    ${CMAKE_SOURCE_DIR}/src/viewer/Surface3DCurveOverlay.cpp
)
target_include_directories(test_sf_w2_s4_ui_and_tools PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/app)
target_link_libraries(test_sf_w2_s4_ui_and_tools
    PRIVATE
        TubeCAD.UI
        TubeCAD.SurfaceTools
        TubeCAD.SolidTools
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        ${VTK_LIBRARIES}
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::OpenGLWidgets
        Eigen3::Eigen
)
target_compile_definitions(test_sf_w2_s4_ui_and_tools PRIVATE NOMINMAX _USE_MATH_DEFINES TUBECAD_NEW_MODEL=1 TUBECAD_HAS_FUSION_SHELL=1)
set_target_properties(test_sf_w2_s4_ui_and_tools PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceWave2UiAndToolsTest COMMAND test_sf_w2_s4_ui_and_tools)

# --- Wave 2 W2-S5: Dual-Edition WASM, Workspace RPC, Lockstep TubeScript v5 & Eval v5 (GB-SF-W2-12) ---
add_executable(test_sf_w2_s5_wasm_copilot_parity
    Unit/test_sf_w2_s5_wasm_copilot_parity.cpp
)
target_link_libraries(test_sf_w2_s5_wasm_copilot_parity
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_sf_w2_s5_wasm_copilot_parity
    PRIVATE
        NOMINMAX
        _USE_MATH_DEFINES
        REPO_ROOT_DIR="${CMAKE_SOURCE_DIR}"
        TUBECAD_WORKER_EXE="$<TARGET_FILE:tubecad_worker>"
)
set_target_properties(test_sf_w2_s5_wasm_copilot_parity PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME SurfaceWave2WasmParityTest COMMAND test_sf_w2_s5_wasm_copilot_parity)
set_tests_properties(SurfaceWave2WasmParityTest PROPERTIES
    LABELS "AI_REPLAY"
    RESOURCE_LOCK "AI_SANDBOX_BENCHMARK"
    TIMEOUT 420
)

# --- Web-P4 W4-S0: Layer 2 Interactive Micro-Bridge (FoldSim, ConvertSolid/UnfoldRAM, GetCage, SubDCageEdit) ---
add_executable(test_web_p4_interactive_bridge
    Unit/test_web_p4_interactive_bridge.cpp
)
target_link_libraries(test_web_p4_interactive_bridge
    PRIVATE
        TubeCAD.Workspace
        TubeCAD.Model
        TubeCAD.SheetMetalCore
        TubeCAD.SurfaceBRep
        TubeCAD.SubDCore
        TubeCAD.Scan
        Qt6::Core
        Eigen3::Eigen
)
target_compile_definitions(test_web_p4_interactive_bridge PRIVATE NOMINMAX _USE_MATH_DEFINES)
set_target_properties(test_web_p4_interactive_bridge PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
add_test(NAME WebP4InteractiveBridgeTest COMMAND test_web_p4_interactive_bridge)
