# libs/TubeCAD.UI/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.UI LANGUAGES CXX)

set(UI_SOURCES
    src/Panels/FeatureTreePanel.cpp
    src/Panels/PropertyPanel.cpp
    src/Shell/CommandManagerBarV2.cpp
    src/Shell/DualZoneSidebarActions.cpp
    src/Shell/DualZoneSidebarPanel.cpp
    src/Shell/EngineeringStatusBarV2.cpp
    src/Shell/FusionSvgRenderer.cpp
    src/Shell/HeadsUpViewPillV2.cpp
    src/Shell/ModernHeaderBar.cpp
    src/Shell/ParametricTimelineBar.cpp
    src/Shell/SceneBrowserPanel.cpp
    src/Shell/ThemeManager.cpp
    src/Shell/ViewportHudOverlay.cpp
    src/Shell/WorkflowRibbonBar.cpp
    src/Toolbars/SketchToolbar.cpp
    src/Toolbars/TubeToolbar.cpp
    src/Widgets/CommandFinderPopup.cpp
    src/Widgets/FloatingCommandCard.cpp
    src/Widgets/FloatingCommandCardCompact.cpp
    src/Widgets/FloatingCommandCardB4Ext.cpp
    src/Widgets/OnCanvasMiniBar.cpp
    src/Widgets/SolidWorksViewCubeWidget.cpp
    src/Widgets/SpacebarOrientationOverlay.cpp
    src/Widgets/SolidWorksInContextPopups.cpp
    src/Widgets/SolidWorksWave2Widgets.cpp
    src/Widgets/Instant3DRulerOverlay.cpp
    src/Widgets/SheetFlatPatternCanvas2D.cpp
    src/Widgets/SheetMetalTriViewDrawer.cpp
    src/Widgets/SheetMetalFoldSimBar.cpp
    src/Widgets/SurfaceInspectionStrip.cpp
    src/Widgets/SurfacePanelSplitCard.cpp
    src/Widgets/SurfaceDiagnosticThickenCard.cpp
)

set(UI_HEADERS
    include/TubeCAD/UI/Panels/FeatureTreePanel.h
    include/TubeCAD/UI/Panels/PropertyPanel.h
    include/TubeCAD/UI/Shell/CommandManagerBarV2.h
    include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h
    include/TubeCAD/UI/Shell/EngineeringStatusBarV2.h
    include/TubeCAD/UI/Shell/HeadsUpViewPillV2.h
    include/TubeCAD/UI/Shell/ModernHeaderBar.h
    include/TubeCAD/UI/Shell/ParametricTimelineBar.h
    include/TubeCAD/UI/Shell/SceneBrowserPanel.h
    include/TubeCAD/UI/Shell/ThemeManager.h
    include/TubeCAD/UI/Shell/ViewportHudOverlay.h
    include/TubeCAD/UI/Shell/WorkflowRibbonBar.h
    include/TubeCAD/UI/Toolbars/SketchToolbar.h
    include/TubeCAD/UI/Toolbars/TubeToolbar.h
    include/TubeCAD/UI/Widgets/CommandFinderPopup.h
    include/TubeCAD/UI/Widgets/FloatingCommandCard.h
    include/TubeCAD/UI/Widgets/OnCanvasMiniBar.h
    include/TubeCAD/UI/Widgets/SolidWorksHudWidgets.h
    include/TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h
    include/TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h
    include/TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h
    include/TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h
    include/TubeCAD/UI/Widgets/SurfaceInspectionStrip.h
    include/TubeCAD/UI/Widgets/SurfacePanelSplitCard.h
    src/Shell/FusionSvgRenderer.h
    src/Widgets/FloatingCommandCardHelpers.h
)

set(UI_RESOURCES
    ${CMAKE_SOURCE_DIR}/resources/tubecad_fusion.qrc
)

add_library(TubeCAD.UI STATIC ${UI_SOURCES} ${UI_HEADERS} ${UI_RESOURCES})

target_include_directories(TubeCAD.UI
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.UI
    PUBLIC
        TubeCAD.AppCore
        TubeCAD.Model
        TubeCAD.Viewer
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)

set_target_properties(TubeCAD.UI PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    AUTORCC ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)
