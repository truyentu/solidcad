# ============================================================
# CMakeLists.txt - TubeCAD
# Phần Mềm Kỹ Thuật Ngược Ống Dẫn
# Phase 1: Qt 6 + VTK 9 Viewer
# ============================================================

cmake_minimum_required(VERSION 3.20)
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

# ============================================================
# Find Packages
# ============================================================

# --- Qt 6 ---
# Set Qt6_DIR if needed: cmake .. -DQt6_DIR=C:/Qt/6.x/msvc2022_64/lib/cmake/Qt6
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    OpenGLWidgets
)
message(STATUS "Found Qt6: ${Qt6_VERSION}")

# --- GLEW (required by VTK from conda) ---
set(GLEW_DIR "C:/Users/brand/miniconda3/Library/lib/cmake")
find_package(GLEW REQUIRED)

# --- VTK 9 ---
# VTK must be built with VTK_GROUP_ENABLE_Qt=YES
# Using VTK from conda: C:/Users/brand/miniconda3/Library/lib/cmake/vtk-9.3
find_package(VTK 9.0 REQUIRED COMPONENTS
    CommonCore
    CommonDataModel
    CommonExecutionModel
    FiltersCore
    FiltersSources
    FiltersGeometry
    InteractionStyle
    InteractionWidgets
    RenderingCore
    RenderingOpenGL2
    RenderingUI
    RenderingLOD
    RenderingAnnotation
    GUISupportQt
    IOGeometry
)
message(STATUS "Found VTK: ${VTK_VERSION}")

# --- OpenCASCADE (for Phase 3, configured now) ---
set(OpenCASCADE_DIR "C:/OpenCASCADE/occt-vc144-64/cmake")
find_package(OpenCASCADE CONFIG REQUIRED)
message(STATUS "Found OpenCASCADE: ${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}")

# --- Eigen (for Phase 2 - RANSAC snap-to-centerline) ---
# Using Eigen from conda (header-only library)
set(EIGEN3_INCLUDE_DIR "C:/Users/brand/miniconda3/Library/include/eigen3")
find_package(Eigen3 3.3 REQUIRED NO_MODULE)
message(STATUS "Found Eigen3: ${Eigen3_VERSION}")

# ============================================================
# Source Files - Phase 1 + Phase 2 + Phase 3
# ============================================================
set(SOURCES
    src/main.cpp
    src/app/MainWindow.cpp
    src/viewer/VTKViewerWidget.cpp
    src/viewer/CustomInteractorStyle.cpp
    src/viewer/TubePreviewManager.cpp
    src/viewer/DraggablePointWidget.cpp
    src/viewer/SegmentManager.cpp
    src/viewer/CenterlineVisualizer.cpp
    src/viewer/CenterlineVisualizerPool.cpp
    src/viewer/PointDragInteractorStyle.cpp
    src/core/stl/StlLoader.cpp
    # Phase 2 - Eigen-only RANSAC snap-to-centerline
    src/core/pcl/PclBridge.cpp
    src/core/pcl/SnapPicker.cpp
    # Phase 3 - OCCT TubeBuilder
    src/core/occt/TubeBuilder.cpp
    src/core/export/DevelopedCenterline.cpp
    src/core/export/TubeMaterialMapper.cpp
    src/core/export/StraightTubeBuilder.cpp
    src/core/export/CutNormalizer.cpp
    src/core/export/CutterContourSectionBuilder.cpp
    src/core/export/EndCopeCutNormalizer.cpp
    src/core/export/NotchBoundaryClassifier.cpp
    src/core/export/ParametricEndCopeBuilder.cpp
    src/core/export/OuterSurfaceLaserPathBuilder.cpp
    src/core/export/OuterSurfaceCutTopology.cpp
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    src/core/export/OuterSurfaceTrimmedTubeBuilder.cpp
    src/core/export/NotchLoopExtractor.cpp
    src/core/export/StraightTubeStepWriter.cpp
    src/core/export/StraightNotchedTubeExporter.cpp
    src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
    src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
    # Phase 4 - Automatic Centerline Extraction
    src/core/centerline/CenterlineExtractor.cpp
    # Phase 5 - Undo/Redo Commands
    src/commands/TubeCommands.cpp
    # Phase 6 - Project Save/Load
    src/core/ProjectManager.cpp
    # Roll Cage Multi-Tube System
    src/core/occt/RollCageProject.cpp
    src/core/occt/TubeIntersection.cpp
    src/viewer/MultiTubeManager.cpp
    src/viewer/IntersectionVisualizer.cpp
    src/ui/RollCageDock.cpp
    src/ui/TubeListPanel.cpp
    src/ui/TubePropertiesPanel.cpp
    # Tube Centerline Drawing
    src/core/tube/TubeCenterline.cpp
    src/core/tube/TubeArcInserter.cpp
    # Datum Geometry (Reference Planes)
    src/core/datum/DatumManager.cpp
    src/viewer/DatumVisualizer.cpp
    src/viewer/OriginVisualizer.cpp
    src/ui/DatumPanel.cpp
    src/ui/ViewTogglePopup.cpp
    # Sketch Visualization (Hybrid CAD Phase B)
    src/viewer/SketchVisualizer.cpp
    src/viewer/SketchInteractorStyle.cpp
    src/viewer/ReferencePlaneVisualizer.cpp
    # UI Integration (Hybrid CAD Phase D)
    src/ui/SketchToolbar.cpp
    src/ui/FeatureTreeWidget.cpp
    src/ui/FeaturePropertyPanel.cpp
)

set(HEADERS
    src/app/MainWindow.h
    src/viewer/VTKViewerWidget.h
    src/viewer/CustomInteractorStyle.h
    src/viewer/TubePreviewManager.h
    src/viewer/DraggablePointWidget.h
    src/viewer/SegmentManager.h
    src/viewer/CenterlineVisualizer.h
    src/viewer/CenterlineVisualizerPool.h
    src/viewer/PointDragInteractorStyle.h
    src/core/stl/StlLoader.h
    # Phase 2 - Eigen-only RANSAC snap-to-centerline
    src/core/pcl/PclBridge.h
    src/core/pcl/SnapPicker.h
    # Phase 3 - OCCT TubeBuilder
    src/core/occt/TubeBuilder.h
    src/core/export/StraightExportTypes.h
    src/core/export/DevelopedCenterline.h
    src/core/export/TubeMaterialMapper.h
    src/core/export/StraightTubeBuilder.h
    src/core/export/CutNormalizer.h
    src/core/export/EndCopeCutNormalizer.h
    src/core/export/NotchBoundaryClassifier.h
    src/core/export/ParametricEndCopeBuilder.h
    src/core/export/OuterSurfaceLaserPathBuilder.h
    src/core/export/OuterSurfaceCutTopology.h
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.h
    src/core/export/OuterSurfaceTrimmedTubeBuilder.h
    src/core/export/NotchLoopExtractor.h
    src/core/export/StraightTubeStepWriter.h
    src/core/export/StraightNotchedTubeExporter.h
    src/core/import/solidworks/SolidWorksTubePayload.h
    src/core/import/solidworks/SolidWorksTubePayloadReader.h
    src/core/import/solidworks/SolidWorksTubePayloadConverter.h
    # Phase 4 - Automatic Centerline Extraction
    src/core/centerline/CenterlineExtractor.h
    # Phase 5 - Undo/Redo Commands
    src/commands/TubeCommands.h
    # Phase 6 - Project Save/Load
    src/core/ProjectManager.h
    # Roll Cage Multi-Tube System
    src/core/occt/RollCageProject.h
    src/core/occt/TubeIntersection.h
    src/viewer/MultiTubeManager.h
    src/viewer/IntersectionVisualizer.h
    src/ui/RollCageDock.h
    src/ui/TubeListPanel.h
    src/ui/TubePropertiesPanel.h
    # Tube Centerline Drawing
    src/core/tube/CenterlinePoint.h
    src/core/tube/TubeCenterline.h
    src/core/tube/TubeArcInserter.h
    # Datum Geometry (Reference Planes)
    src/core/datum/DatumGeometry.h
    src/core/datum/DatumManager.h
    src/viewer/DatumVisualizer.h
    src/viewer/OriginVisualizer.h
    src/ui/DatumPanel.h
    src/ui/ViewTogglePopup.h
    # Sketch Visualization (Hybrid CAD Phase B)
    src/viewer/SketchVisualizer.h
    src/viewer/SketchInteractorStyle.h
    src/viewer/ReferencePlaneVisualizer.h
    # UI Integration (Hybrid CAD Phase D)
    src/app/AppMode.h
    src/ui/SketchToolbar.h
    src/ui/FeatureTreeWidget.h
    src/ui/FeaturePropertyPanel.h
)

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
# Link Libraries - Qt
# ============================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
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
# Link Libraries - OpenCASCADE (Phase 3 complete)
# ============================================================
target_link_libraries(${PROJECT_NAME} PRIVATE
    # Kernel
    TKernel
    TKMath
    # Geometry
    TKG2d
    TKG3d
    TKGeomBase
    TKGeomAlgo
    # Topology
    TKBRep
    TKTopAlgo
    TKPrim
    TKShHealing
    TKMesh
    # Offset/Pipe operations
    TKOffset
    TKFillet
    # Boolean operations (for tube intersection trimming)
    TKBool
    # Data Exchange (OCCT 7.9)
    TKDESTEP
    TKDESTL
    TKDEIGES
    TKDE
    TKXSBase
)

# ============================================================
# OpenCASCADE 3rdparty
# ============================================================
set(OCCT_3RDPARTY_DIR "C:/OpenCASCADE/3rdparty-vc14-64")
target_link_directories(${PROJECT_NAME} PRIVATE
    ${OpenCASCADE_LIBRARY_DIR}
    ${OCCT_3RDPARTY_DIR}/tbb-2021.13.0-x64/lib
    ${OCCT_3RDPARTY_DIR}/freetype-2.13.3-x64/lib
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

    # Debugger environment for DLLs (include conda and OCCT)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        VS_DEBUGGER_ENVIRONMENT "PATH=C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;$ENV{PATH}"
    )
endif()

# ============================================================
# Post-build: Copy OpenCASCADE DLLs
# ============================================================
set(OCCT_BIN_DIR "C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin")

# Copy TK*.dll
file(GLOB OCCT_DLLS "${OCCT_BIN_DIR}/TK*.dll")
foreach(DLL ${OCCT_DLLS})
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${DLL}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    )
endforeach()

# Copy 3rdparty DLLs
set(OCCT_3RDPARTY_BIN_DIRS
    "C:/OpenCASCADE/3rdparty-vc14-64/tbb-2021.13.0-x64/bin"
    "C:/OpenCASCADE/3rdparty-vc14-64/freetype-2.13.3-x64/bin"
)

foreach(BIN_DIR ${OCCT_3RDPARTY_BIN_DIRS})
    if(EXISTS "${BIN_DIR}")
        file(GLOB THIRD_PARTY_DLLS "${BIN_DIR}/*.dll")
        foreach(DLL ${THIRD_PARTY_DLLS})
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${DLL}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            )
        endforeach()
    endif()
endforeach()

# ============================================================
# Post-build: Copy all DLLs from conda (VTK, Qt, dependencies)
# ============================================================
set(CONDA_BIN_DIR "C:/Users/brand/miniconda3/Library/bin")
set(QT_PLUGINS_DIR "C:/Users/brand/miniconda3/Library/lib/qt6/plugins")

# Copy all DLLs from conda (includes VTK, Qt, and all dependencies)
file(GLOB CONDA_DLLS "${CONDA_BIN_DIR}/*.dll")
foreach(DLL ${CONDA_DLLS})
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${DLL}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    )
endforeach()

# Copy Qt platforms plugin
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}>/platforms"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${QT_PLUGINS_DIR}/platforms/qwindows.dll"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/platforms/"
)

# Copy Qt styles plugin
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}>/styles"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${QT_PLUGINS_DIR}/styles/qmodernwindowsstyle.dll"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/styles/"
        COMMAND_EXPAND_LISTS
)

# ============================================================
# Headless TubeCAD Worker
# ============================================================
add_executable(tubecad_worker
    src/cli/tubecad_worker_main.cpp
    src/cli/WorkerResult.h
    src/core/export/DevelopedCenterline.cpp
    src/core/export/TubeMaterialMapper.cpp
    src/core/export/StraightTubeBuilder.cpp
    src/core/export/CutNormalizer.cpp
    src/core/export/CutterContourSectionBuilder.cpp
    src/core/export/EndCopeCutNormalizer.cpp
    src/core/export/NotchBoundaryClassifier.cpp
    src/core/export/ParametricEndCopeBuilder.cpp
    src/core/export/OuterSurfaceLaserPathBuilder.cpp
    src/core/export/OuterSurfaceCutTopology.cpp
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    src/core/export/OuterSurfaceTrimmedTubeBuilder.cpp
    src/core/export/NotchLoopExtractor.cpp
    src/core/export/StraightTubeStepWriter.cpp
    src/core/export/StraightNotchedTubeExporter.cpp
    src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
    src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
    src/core/datum/DatumManager.cpp
    src/core/datum/DatumManager.h
    src/core/occt/RollCageProject.cpp
    src/core/occt/RollCageProject.h
    src/core/occt/TubeBuilder.cpp
    src/core/occt/TubeIntersection.cpp
)

target_include_directories(tubecad_worker PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OpenCASCADE_INCLUDE_DIR}
)

target_link_directories(tubecad_worker PRIVATE
    ${OpenCASCADE_LIBRARY_DIR}
    ${OCCT_3RDPARTY_DIR}/tbb-2021.13.0-x64/lib
    ${OCCT_3RDPARTY_DIR}/freetype-2.13.3-x64/lib
)

target_link_libraries(tubecad_worker PRIVATE
    Qt6::Core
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

    # Model layer (Phase 2)
    add_subdirectory(libs/TubeCAD.Model)

    # Viewer layer (Phase 3)
    add_subdirectory(libs/TubeCAD.Viewer)

    # UI layer (Phase 4)
    add_subdirectory(libs/TubeCAD.UI)

    # App layer (Phase 5)
    add_subdirectory(libs/TubeCAD.App)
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
