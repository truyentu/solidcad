# ============================================================
# CMakeLists.txt - TubeCAD
# Phần Mềm Kỹ Thuật Ngược Ống Dẫn
# Phase 1: Qt 6 + VTK 9 Viewer
# ============================================================

cmake_minimum_required(VERSION 3.21)
project(TubeCAD VERSION 1.0.0 LANGUAGES CXX)

# ============================================================
# C++ Standard
# ============================================================
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# Qt Configuration
# ============================================================
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ============================================================
# Output Directories
# ============================================================
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(EMSCRIPTEN)
    include(cmake/TubeCADWasm.cmake)
    return()
endif()

# ============================================================
# Find Packages
# ============================================================

include(cmake/TubeCADSdk.cmake)
tubecad_load_sdk_manifest()
find_package(Qt6 6.8.3 EXACT CONFIG REQUIRED COMPONENTS Core Gui Widgets Network OpenGL OpenGLWidgets)
find_package(VTK 9.3.1 EXACT CONFIG REQUIRED COMPONENTS
    CommonCore CommonDataModel CommonExecutionModel FiltersCore FiltersGeneral FiltersSources
    FiltersGeometry InteractionStyle InteractionWidgets RenderingCore RenderingOpenGL2
    RenderingUI RenderingLOD RenderingAnnotation GUISupportQt IOGeometry IOImage)
find_package(OpenCASCADE CONFIG REQUIRED COMPONENTS FoundationClasses ModelingData
    ModelingAlgorithms Visualization ApplicationFramework DataExchange)
find_package(Eigen3 3.4.0 EXACT CONFIG REQUIRED)
tubecad_relocate_occt()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# ============================================================
# Headless Legacy Core Static Library (DEC-SC-024 / M0-01)
# ============================================================
set(LEGACY_CORE_SOURCES
    # Datum Geometry (headless)
    src/core/datum/DatumManager.cpp
    # OCCT Tube / Roll Cage Core
    src/core/occt/RollCageProject.cpp
    src/core/occt/TubeBuilder.cpp
    src/core/occt/TubeIntersection.cpp
    # Tube Core
    src/core/tube/ToleranceProfile.cpp
    src/core/tube/TubeArcInserter.cpp
    src/core/tube/TubeCenterline.cpp
    src/core/tube/TubeConversionOverlay.cpp
    src/core/tube/TubeDatumResolver.cpp
    src/core/tube/YbcBaselineComparison.cpp
    src/core/tube/YbcCalculator.cpp
    src/core/tube/YbcCompatibilityExporter.cpp
    # Export / Straight Unfold Core
    src/core/export/CutNormalizer.cpp
    src/core/export/CutterContourSectionBuilder.cpp
    src/core/export/DevelopedCenterline.cpp
    src/core/export/EndCopeCutNormalizer.cpp
    src/core/export/NotchBoundaryClassifier.cpp
    src/core/export/NotchLoopExtractor.cpp
    src/core/export/OdFootprintCandidateResolver.cpp
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    src/core/export/OuterSurfaceCutTopology.cpp
    src/core/export/OuterSurfaceLaserPathBuilder.cpp
    src/core/export/OuterSurfaceTrimmedTubeBuilder.cpp
    src/core/export/ParametricEndCopeBuilder.cpp
    src/core/export/StraightConversionReport.cpp
    src/core/export/StraightNotchedTubeExporter.cpp
    src/core/export/StraightSurfaceGate.cpp
    src/core/export/StraightSurfaceService.cpp
    src/core/export/StraightTubeBuilder.cpp
    src/core/export/StraightTubeStepWriter.cpp
    src/core/export/TubeMaterialMapper.cpp
    # Import Core (SolidWorks + STEP)
    src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
    src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
    src/core/import/step/OdBoundaryExtractor.cpp
    src/core/import/step/OdBoundaryMapper.cpp
    src/core/import/step/StepBendRecognizer.cpp
    src/core/import/step/StepBRepImporter.cpp
    src/core/import/step/StepOnlyTubeUnfolder.cpp
    src/core/import/step/StepTubeBRepAnalyzer.cpp
    src/core/import/step/StepTubeSegmentGraph.cpp
    src/core/import/step/StepUnitNormalizer.cpp
)

set(LEGACY_CORE_HEADERS
    src/core/datum/DatumGeometry.h
    src/core/datum/DatumManager.h
    src/core/occt/RollCageProject.h
    src/core/occt/TubeBuilder.h
    src/core/occt/TubeIntersection.h
    src/core/tube/CenterlinePoint.h
    src/core/tube/ToleranceProfile.h
    src/core/tube/TubeArcInserter.h
    src/core/tube/TubeCenterline.h
    src/core/tube/TubeConversionOverlay.h
    src/core/tube/TubeDatumResolver.h
    src/core/tube/TubeReferenceTypes.h
    src/core/tube/YbcBaselineComparison.h
    src/core/tube/YbcCalculator.h
    src/core/tube/YbcCompatibilityExporter.h
    src/core/export/CutNormalizer.h
    src/core/export/CutterContourSectionBuilder.h
    src/core/export/DevelopedCenterline.h
    src/core/export/EndCopeCutNormalizer.h
    src/core/export/NotchBoundaryClassifier.h
    src/core/export/NotchLoopExtractor.h
    src/core/export/OdFootprintCandidateResolver.h
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.h
    src/core/export/OuterSurfaceCutTopology.h
    src/core/export/OuterSurfaceLaserPathBuilder.h
    src/core/export/OuterSurfaceTrimmedTubeBuilder.h
    src/core/export/ParametricEndCopeBuilder.h
    src/core/export/StraightConversionReport.h
    src/core/export/StraightExportTypes.h
    src/core/export/StraightNotchedTubeExporter.h
    src/core/export/StraightSurfaceGate.h
    src/core/export/StraightSurfaceService.h
    src/core/export/StraightTubeBuilder.h
    src/core/export/StraightTubeStepWriter.h
    src/core/export/TubeMaterialMapper.h
    src/core/import/solidworks/SolidWorksTubePayload.h
    src/core/import/solidworks/SolidWorksTubePayloadConverter.h
    src/core/import/solidworks/SolidWorksTubePayloadReader.h
    src/core/import/step/OdBoundaryExtractor.h
    src/core/import/step/OdBoundaryMapper.h
    src/core/import/step/StepBendRecognizer.h
    src/core/import/step/StepBRepImporter.h
    src/core/import/step/StepOnlyTubeUnfolder.h
    src/core/import/step/StepTubeBRepAnalyzer.h
    src/core/import/step/StepTubeSegmentGraph.h
    src/core/import/step/StepUnitNormalizer.h
)

add_library(TubeCAD.LegacyCore STATIC
    ${LEGACY_CORE_SOURCES}
    ${LEGACY_CORE_HEADERS}
)

set_target_properties(TubeCAD.LegacyCore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)

target_include_directories(TubeCAD.LegacyCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OpenCASCADE_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.LegacyCore PUBLIC
    Qt6::Core
    Qt6::Gui
    TKernel
    TKMath
    TKG2d
    TKG3d
    TKGeomBase
    TKGeomAlgo
    TKBRep
    TKTopAlgo
    TKPrim
    TKShHealing
    TKMesh
    TKOffset
    TKFillet
    TKBool
    TKBO
    TKDESTEP
    TKDESTL
    TKDEIGES
    TKDE
    TKXSBase
)

if(MSVC)
    target_compile_definitions(TubeCAD.LegacyCore PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.LegacyCore PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()

# ============================================================
# Source Files - Phase 1 + Phase 2 + Phase 3
# ============================================================
set(SOURCES
    src/main.cpp
    src/app/MainWindow.cpp
    src/app/MainWindowMenuHelper.cpp
    src/app/MainWindowWorkbenchWiring.cpp
    src/app/BentStepPipelineHelpers.cpp
    src/app/BentStepWorkflowController.cpp
    src/app/FusionShellController.cpp
    src/app/ModernRibbonSpecs.cpp
    src/app/ModernShellHelpers.cpp
    src/app/ModernShellWiring.cpp
    src/app/SheetMetalRibbonSpecs.cpp
    src/app/SheetMetalPullMiniBar.cpp
    src/app/SheetMetalController.cpp
    src/app/SheetMetalTriViewController.cpp
    src/app/SheetMetalUiWiring.cpp
    src/app/SketchConvertEdgeClickFilter.cpp
    src/app/SurfaceRibbonSpecs.cpp
    src/app/SurfaceSubDEventFilter.cpp
    src/app/SurfaceSubDModelingCards.cpp
    src/app/SurfaceSubDController.cpp
    src/app/SurfaceSubDControllerCommands.cpp
    src/app/SurfaceFeatureEditBridge.cpp
    src/app/SubDAsyncConvertWorker.cpp
    src/app/SurfaceWorkflowCards.cpp
    src/app/SurfaceWorkflowController.cpp
    src/app/SurfaceWorkflowFitOps.cpp
    src/app/SurfaceWorkflowBRepOps.cpp
    src/app/SurfaceWave2Cards.cpp
    src/app/SurfaceWave2Controller.cpp
    src/app/SurfaceWave2ControllerOps.cpp
    src/app/SurfaceExportAndSaveDialogs.cpp
    src/app/SurfaceSubDUiWiring.cpp
    src/app/DatumSelectionCoordinator.cpp
    src/app/PlaneContextToolbar.cpp
    src/app/ProjectPersistenceController.cpp
    src/app/ProjectPersistenceExchange.cpp
    src/app/ProjectSessionStateBridge.cpp
    src/app/ScanDatumController.cpp
    src/app/ScanPrepController.cpp
    src/app/SegmentWorkflowController.cpp
    src/app/SketchConstraintController.cpp
    src/app/SketchConstraintHelpers.cpp
    src/app/SketchInlineDimModifyPill.cpp
    src/app/SketchSmartDimensionDriver.cpp
    src/app/SketchInContextRelationPopup.cpp
    src/app/SketchRelationBadgeOverlay.cpp
    src/app/SketchRelationPopupController.cpp
    src/app/SketchOffsetCanvasDriver.cpp
    src/app/ViewportBoxSelectController.cpp
    src/app/SketchGapMagnifierOverlay.cpp
    src/app/ToolFirstWorkflowCoordinator.cpp
    src/app/SketchDrawToolOps.cpp
    src/app/SketchDrawExtraTools.cpp
    src/app/SketchModifyCanvasDriver.cpp
    src/app/SketchModifyPreviewBuilders.cpp
    src/app/RepeatLastCommandTracker.cpp
    src/app/StageB1SketchWiring.cpp
    src/app/StageB2SolidDatumWiring.cpp
    src/app/StageB3ModifyMeasureWiring.cpp
    src/app/StageB3SolidToolsRegistration.cpp
    src/app/StageB4TubeAndScanWiring.cpp
    src/app/StageB4ScanBridgeController.cpp
    src/app/StageB4JunctionBadgeController.cpp
    src/app/CutListBomDialog.cpp
    src/app/UnifiedShopExportController.cpp
    src/viewer/ScanInlierHighlightOverlay.cpp
    src/viewer/TubeJunctionBadgeOverlay.cpp
    src/app/SolidDirectPickB3Ops.cpp
    src/app/UniversalMeasureController.cpp
    src/viewer/UniversalMeasureOverlay.cpp
    src/viewer/MoveBodyTriadGizmo.cpp
    src/app/MassPropertiesSelectionOps.cpp
    src/app/DatumBRepPickController.cpp
    src/app/CtrlDragOffsetPlaneController.cpp
    src/app/SketchTo3DCameraTransition.cpp
    src/app/SectionCapPipeline.cpp
    src/app/SectionView3DCapAndGizmo.cpp
    src/app/SketchActiveToolIndicator.cpp
    src/app/SketchActiveToolBridge.cpp
    src/app/SketchSlotPolyCanvasDriver.cpp
    src/app/SketchSlotPolyWorkbenchBridge.cpp
    src/app/SketchFabController.cpp
    src/app/SketchSessionController.cpp
    src/app/FinishedSketchViewportController.cpp
    src/app/SolidFaceSketchCoordinator.cpp
    src/app/Instant3DManipulatorOps.cpp
    src/app/Instant3DManipulatorCommit.cpp
    src/app/SolidRaycastHelper.cpp
    src/app/SolidDirectPickCoordinator.cpp
    src/app/SolidDirectPickExtended.cpp
    src/app/SolidPreviewAndFlipArrow.cpp
    src/app/SolidToolController.cpp
    src/app/SolidToolPreviewAndViews.cpp
    src/app/SolidWorksInspireWiring.cpp
    src/app/WorkspaceStage2BWiring.cpp
    src/app/SpatialCopilotOverlays.cpp
    src/app/SpatialCopilotController.cpp
    src/app/SpatialCopilotAssistAndSidecar.cpp
    src/app/SpatialCopilotSelectionPicker.cpp
    src/app/SpatialCopilotLiveContextWiring.cpp
    src/app/SolidWorksPayloadController.cpp
    src/app/ParametricHistoryController.cpp
    src/app/ParametricFeatureEditOps.cpp
    src/app/SelectOtherAndGestureController.cpp
    src/app/Instant3DAndGestureEvents.cpp
    src/app/CadEvaluateAndSketchPlaneController.cpp
    src/app/SketchFastAssistant.cpp
    src/app/SketchFastOverlay.cpp
    src/app/ViewAndShortcutController.cpp
    src/app/ViewAndShortcutPopups.cpp
    src/app/StlImportController.cpp
    src/app/TubeFrameController.cpp
    src/app/TubeFrameControllerB4Ops.cpp
    src/app/TubePanelController.cpp
    src/app/TubeConversionSession.cpp
    src/app/TubeExportActionState.cpp
    src/app/TubeExportMetadata.cpp
    src/app/TubeExportPathGuard.cpp
    src/viewer/VTKViewerWidget.cpp
    src/viewer/PreviewTransform.cpp
    src/viewer/CustomInteractorStyle.cpp
    src/viewer/TubePreviewManager.cpp
    src/viewer/DraggablePointWidget.cpp
    src/viewer/SegmentManager.cpp
    src/viewer/CenterlineVisualizer.cpp
    src/viewer/CenterlineVisualizerPool.cpp
    src/viewer/PointDragInteractorStyle.cpp
    src/viewer/VtkStlLoader.cpp
    src/viewer/VtkPclBridge.cpp
    src/viewer/VtkCenterlineExtractor.cpp
    src/core/stl/StlLoader.cpp
    # Phase 2 - Eigen-only RANSAC snap-to-centerline
    src/core/pcl/PclBridge.cpp
    src/core/pcl/SnapPicker.cpp
    # Phase 4 - Automatic Centerline Extraction (pure-Eigen math)
    src/core/centerline/CenterlineExtractor.cpp
    # Phase 5 - Undo/Redo Commands
    src/commands/TubeCommands.cpp
    # Phase 6 - Project Save/Load
    src/core/ProjectManager.cpp
    # Roll Cage Multi-Tube System (Viewer & UI)
    src/viewer/MultiTubeManager.cpp
    src/viewer/IntersectionVisualizer.cpp
    src/ui/RollCageDock.cpp
    src/ui/TubeListPanel.cpp
    src/ui/TubePropertiesPanel.cpp
    # Datum Geometry (Viewer & UI)
    src/viewer/DatumVisualizer.cpp
    src/viewer/DatumPointOverlay.cpp
    src/viewer/SolidWorksViewportInteraction.cpp
    src/viewer/OriginVisualizer.cpp
    src/ui/DatumPanel.cpp
    src/ui/ViewTogglePopup.cpp
    # Sketch Visualization (Hybrid CAD Phase B)
    src/viewer/SketchVisualizer.cpp
    src/viewer/SketchDimensionVisualBuilder.cpp
    src/viewer/SketchProfileOverlay.cpp
    src/viewer/DocumentSketchesOverlay.cpp
    src/viewer/SolidFaceSelectionOverlay.cpp
    src/viewer/SketchInteractorStyle.cpp
    src/viewer/ReferencePlaneActorBuilder.cpp
    src/viewer/ReferencePlaneVisualizer.cpp
    src/viewer/LiveSectionOverlay.cpp
    src/viewer/TubeDfmOverlay.cpp
    src/viewer/TubeFrameOverlay.cpp
    src/viewer/SheetMetalOverlay.cpp
    src/viewer/SubDCagePicker.cpp
    src/viewer/SubDTriadGizmo.cpp
    src/viewer/SubDCageOverlay.cpp
    src/viewer/SurfaceAnalysisOverlay.cpp
    src/viewer/Surface3DCurveOverlay.cpp
    src/viewer/SolidFeaturePreviewOverlay.cpp
    src/viewer/WrenchClearanceOverlay.cpp
    # UI Integration (Hybrid CAD Phase D)
    src/ui/SketchToolbar.cpp
    src/ui/FeatureTreeWidget.cpp
    src/ui/FeaturePropertyPanel.cpp
    src/ui/TubeFeatureListPanel.cpp
    src/ui/TubeFeatureListPresentation.cpp
)

set(HEADERS
    src/app/MainWindow.h
    src/app/MainWindowMenuHelper.h
    src/app/MainWindowWorkbenchWiring.h
    src/app/BentStepPipelineHelpers.h
    src/app/BentStepWorkflowController.h
    src/app/FusionRibbonSpecs.h
    src/app/FusionShellController.h
    src/app/ModernRibbonSpecs.h
    src/app/ModernShellHelpers.h
    src/app/ModernShellWiring.h
    src/app/SheetMetalRibbonSpecs.h
    src/app/SheetMetalPullMiniBar.h
    src/app/SheetMetalController.h
    src/app/SheetMetalTriViewController.h
    src/app/SheetMetalUiWiring.h
    src/app/SketchConvertEdgeClickFilter.h
    src/app/SurfaceRibbonSpecs.h
    src/app/SurfaceSubDEventFilter.h
    src/app/SurfaceSubDModelingCards.h
    src/app/SurfaceSubDController.h
    src/app/SurfaceFeatureEditBridge.h
    src/app/SubDAsyncConvertWorker.h
    src/app/SurfaceWorkflowCards.h
    src/app/SurfaceWorkflowController.h
    src/app/SurfaceWave2Cards.h
    src/app/SurfaceWave2Controller.h
    src/app/SurfaceExportAndSaveDialogs.h
    src/app/SurfaceSubDUiWiring.h
    src/app/DatumSelectionCoordinator.h
    src/app/DatumConstructPickBridge.h
    src/app/PlaneContextToolbar.h
    src/app/ProjectPersistenceController.h
    src/app/ProjectSessionStateBridge.h
    src/app/ScanDatumController.h
    src/app/ScanPrepController.h
    src/app/SegmentWorkflowController.h
    src/app/SketchConstraintController.h
    src/app/SketchConstraintHelpers.h
    src/app/SketchInlineDimModifyPill.h
    src/app/SketchSmartDimensionDriver.h
    src/app/SketchInContextRelationPopup.h
    src/app/SketchRelationBadgeOverlay.h
    src/app/SketchRelationPopupController.h
    src/app/SketchOffsetCanvasDriver.h
    src/app/ViewportBoxSelectController.h
    src/app/SketchGapMagnifierOverlay.h
    src/app/ToolFirstWorkflowCoordinator.h
    src/app/SketchDrawToolOps.h
    src/app/SketchModifyCanvasDriver.h
    src/app/RepeatLastCommandTracker.h
    src/app/StageB1SketchWiring.h
    src/app/StageB2SolidDatumWiring.h
    src/app/StageB3ModifyMeasureWiring.h
    src/app/StageB3SolidToolsRegistration.h
    src/app/StageB4TubeAndScanWiring.h
    src/app/StageB4ScanBridgeController.h
    src/app/StageB4JunctionBadgeController.h
    src/app/CutListBomDialog.h
    src/app/UnifiedShopExportController.h
    src/viewer/ScanInlierHighlightOverlay.h
    src/viewer/TubeJunctionBadgeOverlay.h
    src/app/SolidDirectPickB3Ops.h
    src/app/UniversalMeasureController.h
    src/viewer/UniversalMeasureOverlay.h
    src/viewer/MoveBodyTriadGizmo.h
    src/app/MassPropertiesSelectionOps.h
    src/app/DatumBRepPickController.h
    src/app/CtrlDragOffsetPlaneController.h
    src/app/SketchTo3DCameraTransition.h
    src/app/SectionCapPipeline.h
    src/app/SectionView3DCapAndGizmo.h
    src/app/SketchActiveToolIndicator.h
    src/app/SketchSlotPolyCanvasDriver.h
    src/app/SketchSlotPolyWorkbenchBridge.h
    src/app/SketchFabController.h
    src/app/SketchSessionController.h
    src/app/FinishedSketchViewportController.h
    src/app/SolidFaceSketchCoordinator.h
    src/app/Instant3DManipulatorOps.h
    src/app/Instant3DManipulatorInternal.h
    src/app/SolidRaycastHelper.h
    src/app/SolidDirectPickCoordinator.h
    src/app/SolidToolController.h
    src/app/SolidWorksInspireWiring.h
    src/app/WorkspaceStage2BWiring.h
    src/app/SpatialCopilotSelectionPicker.h
    src/app/SpatialCopilotLiveContextWiring.h
    src/app/SpatialCopilotOverlays.h
    src/app/SpatialCopilotController.h
    src/app/SolidWorksPayloadController.h
    src/app/ParametricHistoryController.h
    src/app/SelectOtherAndGestureController.h
    src/app/CadEvaluateAndSketchPlaneController.h
    src/app/SketchFastAssistant.h
    src/app/SketchFastOverlayDetail.h
    src/app/ViewAndShortcutController.h
    src/app/StlImportController.h
    src/app/TubeFrameController.h
    src/app/TubeFrameControllerB4Ops.h
    src/app/TubePanelController.h
    src/app/TubeConversionSession.h
    src/app/TubeExportActionState.h
    src/app/TubeExportMetadata.h
    src/app/TubeExportPathGuard.h
    src/viewer/VTKViewerWidget.h
    src/viewer/PreviewTransform.h
    src/viewer/CustomInteractorStyle.h
    src/viewer/TubePreviewManager.h
    src/viewer/DraggablePointWidget.h
    src/viewer/SegmentManager.h
    src/viewer/CenterlineVisualizer.h
    src/viewer/CenterlineVisualizerPool.h
    src/viewer/PointDragInteractorStyle.h
    src/viewer/VtkStlLoader.h
    src/viewer/VtkPclBridge.h
    src/viewer/VtkCenterlineExtractor.h
    src/core/stl/StlLoader.h
    # Phase 2 - Eigen-only RANSAC snap-to-centerline
    src/core/pcl/PclBridge.h
    src/core/pcl/SnapPicker.h
    # Phase 4 - Automatic Centerline Extraction (pure-Eigen math)
    src/core/centerline/CenterlineExtractor.h
    # Phase 5 - Undo/Redo Commands
    src/commands/TubeCommands.h
    # Phase 6 - Project Save/Load
    src/core/ProjectManager.h
    # Roll Cage Multi-Tube System (Viewer & UI)
    src/viewer/MultiTubeManager.h
    src/viewer/IntersectionVisualizer.h
    src/ui/RollCageDock.h
    src/ui/TubeListPanel.h
    src/ui/TubePropertiesPanel.h
    # Datum Geometry (Viewer & UI)
    src/viewer/DatumVisualizer.h
    src/viewer/DatumPointOverlay.h
    src/viewer/SolidWorksViewportInteraction.h
    src/viewer/OriginVisualizer.h
    src/ui/DatumPanel.h
    src/ui/ViewTogglePopup.h
    # Sketch Visualization (Hybrid CAD Phase B)
    src/viewer/SketchVisualizer.h
    src/viewer/SketchDimensionVisualBuilder.h
    src/viewer/SketchProfileOverlay.h
    src/viewer/DocumentSketchesOverlay.h
    src/viewer/SolidFaceSelectionOverlay.h
    src/viewer/SketchInteractorStyle.h
    src/viewer/ReferencePlaneActorBuilder.h
    src/viewer/ReferencePlaneVisualizer.h
    src/viewer/LiveSectionOverlay.h
    src/viewer/SolidFeaturePreviewOverlay.h
    src/viewer/TubeDfmOverlay.h
    src/viewer/TubeFrameOverlay.h
    src/viewer/SheetMetalOverlay.h
    src/viewer/SubDCagePicker.h
    src/viewer/SubDTriadGizmo.h
    src/viewer/SubDCageOverlay.h
    src/viewer/SurfaceAnalysisOverlay.h
    src/viewer/Surface3DCurveOverlay.h
    src/viewer/WrenchClearanceOverlay.h
    # UI Integration (Hybrid CAD Phase D)
    src/app/AppMode.h
    src/ui/SketchToolbar.h
    src/ui/FeatureTreeWidget.h
    src/ui/FeaturePropertyPanel.h
    src/ui/TubeFeatureListPanel.h
    src/ui/TubeFeatureListPresentation.h
)

# ============================================================
# Layer 1 Pure C++17 Scan Mesh & LOD Library (always built for StlLoader)
# ============================================================
add_subdirectory(libs/TubeCAD.Scan)

# ============================================================
# Executable
# ============================================================
add_executable(${PROJECT_NAME} WIN32
    ${SOURCES}
    ${HEADERS}
)

# ============================================================
# Include Directories
# ============================================================
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OpenCASCADE_INCLUDE_DIR}
    ${EIGEN3_INCLUDE_DIR}
)

# ============================================================
# Link Libraries - Headless Legacy Core + Scan Layer + Qt
# ============================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    TubeCAD.LegacyCore
    TubeCAD.Scan
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::OpenGLWidgets
)

# ============================================================
# Link Libraries - VTK
# ============================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    ${VTK_LIBRARIES}
)

# VTK module auto-initialization
vtk_module_autoinit(
    TARGETS ${PROJECT_NAME}
    MODULES ${VTK_LIBRARIES}
)

# ============================================================
# Link Libraries - Eigen (header-only, just for target property)
# ============================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    Eigen3::Eigen
)

# ============================================================
# Platform-specific Configuration
# ============================================================
if(MSVC)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )

    # MSVC Runtime
    set_property(TARGET ${PROJECT_NAME} PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )

endif()

# ============================================================
# Headless TubeCAD Worker
# ============================================================
add_executable(tubecad_worker
    src/cli/tubecad_worker_main.cpp
    src/cli/WorkerResult.h
)

target_link_libraries(tubecad_worker PRIVATE
    TubeCAD.LegacyCore
)

set_target_properties(tubecad_worker PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

if(MSVC)
    target_compile_definitions(tubecad_worker PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET tubecad_worker PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()

# ============================================================
# Install Configuration
# ============================================================
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
)

# ============================================================
# TubeCAD Modular Libraries (New Architecture)
# ============================================================
# Enable with: cmake -DTUBECAD_BUILD_NEW_LIBS=ON
option(TUBECAD_BUILD_NEW_LIBS "Build new modular TubeCAD libraries" OFF)
option(TUBECAD_BUILD_TESTS "Build TubeCAD unit tests" OFF)

if(TUBECAD_BUILD_NEW_LIBS)
    message(STATUS "Building TubeCAD modular libraries...")

    # Foundation libraries (Phase 1)
    add_subdirectory(libs/TubeCAD.Geometry)
    add_subdirectory(libs/TubeCAD.Solver)
    add_subdirectory(libs/TubeCAD.Parametric)

    # Surface / Sub-D Layer 1 & Layer 2 (Path A acyclic DAG: SubDCore -> SurfaceBRep -> Model)
    add_subdirectory(libs/TubeCAD.SubDCore)
    add_subdirectory(libs/TubeCAD.SurfaceBRep)

    # Model layer (Phase 2)
    add_subdirectory(libs/TubeCAD.Model)

    # Tube Core layer (Phase 4)
    add_subdirectory(libs/TubeCAD.TubeCore)

    # Sheet Metal Core layer (Wave 3 — Layer 2 pure headless)
    add_subdirectory(libs/TubeCAD.SheetMetalCore)

    # Workspace & FlightRecorder layer (Stage 2B — Layer 2 headless)
    add_subdirectory(libs/TubeCAD.Workspace)

    # Link Layer 1-2 headless kernel into tubecad_worker for AI schema / sandbox modes
    target_compile_definitions(tubecad_worker PRIVATE TUBECAD_HAS_NEW_LIBS=1 TUBECAD_NEW_MODEL=1)
    target_link_libraries(tubecad_worker PRIVATE
        TubeCAD.Workspace
        TubeCAD.TubeCore
        TubeCAD.Model
    )

    # Viewer layer (Phase 3)
    add_subdirectory(libs/TubeCAD.Viewer)

    # UI layer (Phase 4)
    add_subdirectory(libs/TubeCAD.UI)

    # App layer (Phase 5)
    add_subdirectory(libs/TubeCAD.App)

    # Link Fusion 360 5-Zone UI Shell & AppCore/SelectionCore into TubeCAD
    # (intentionally excludes TubeCAD.App so legacy libs/TubeCAD.App/src/MainWindow.cpp is never pulled in)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUBECAD_HAS_FUSION_SHELL=1)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        TubeCAD.UI
        TubeCAD.AppCore
        TubeCAD.SelectionCore
    )
endif()

if(TUBECAD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Feature flags for incremental migration
option(TUBECAD_USE_NEW_GEOMETRY "Use new TubeCAD.Geometry layer" OFF)
option(TUBECAD_USE_NEW_VIEWER "Use new TubeCAD.Viewer layer" OFF)
option(TUBECAD_USE_NEW_MODEL "Use new TubeCAD.Model layer" OFF)

if(TUBECAD_USE_NEW_GEOMETRY)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUBECAD_NEW_GEOMETRY=1)
endif()

if(TUBECAD_USE_NEW_VIEWER)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUBECAD_NEW_VIEWER=1)
endif()

if(TUBECAD_USE_NEW_MODEL)
    target_compile_definitions(${PROJECT_NAME} PRIVATE TUBECAD_NEW_MODEL=1)
    # Link TubeCAD.Model library for Sketch support
    target_link_libraries(${PROJECT_NAME} PRIVATE TubeCAD.Model)
    if(TUBECAD_BUILD_NEW_LIBS)
        target_link_libraries(${PROJECT_NAME} PRIVATE
            TubeCAD.SolidTools TubeCAD.ScanTools TubeCAD.SketchTools
            TubeCAD.TubeCore TubeCAD.TubeTools
            TubeCAD.SheetMetalCore TubeCAD.SheetMetalTools
            TubeCAD.SurfaceTools
            TubeCAD.Workspace)
    endif()
endif()

# ============================================================
# Summary
# ============================================================
message(STATUS "")
message(STATUS "=== TubeCAD Build Configuration ===")
message(STATUS "  Qt6 Version:    ${Qt6_VERSION}")
message(STATUS "  VTK Version:    ${VTK_VERSION}")
message(STATUS "  OCCT Version:   ${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}")
message(STATUS "  Eigen Version:  ${Eigen3_VERSION}")
message(STATUS "  C++ Standard:   ${CMAKE_CXX_STANDARD}")
message(STATUS "  Build Type:     ${CMAKE_BUILD_TYPE}")
if(TUBECAD_BUILD_NEW_LIBS)
    message(STATUS "  New Libs:       ON (TubeCAD.Geometry, TubeCAD.Solver, TubeCAD.Parametric)")
else()
    message(STATUS "  New Libs:       OFF (enable with -DTUBECAD_BUILD_NEW_LIBS=ON)")
endif()
message(STATUS "===================================")
message(STATUS "")

include(cmake/TubeCADRuntime.cmake)
tubecad_add_runtime_deployment()
