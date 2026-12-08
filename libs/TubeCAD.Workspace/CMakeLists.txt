# libs/TubeCAD.Workspace/CMakeLists.txt
# Layer 2 unified CadWorkspaceDocument & lock-free FlightRecorder (ZERO VTK, ZERO QtWidgets, ZERO QtGui).
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Workspace LANGUAGES CXX)

set(WORKSPACE_SOURCES
    src/FlightRecorder.cpp
    src/CadWorkspaceDocument.cpp
    src/WorkspaceDomainOps.cpp
    src/WorkspaceTubeV2DomainOps.cpp
    src/WorkspaceScanDomainOps.cpp
    src/WorkspaceSheetMetalDomainOps.cpp
    src/WorkspaceSheetMetalWebExtOps.cpp
    src/WorkspaceSurfaceDomainOps.cpp
    src/WorkspaceSurfaceStateHelpers.cpp
    src/WorkspaceSurfaceBRepOps.cpp
    src/WorkspaceSurfaceWave2Ops.cpp
    src/WorkspaceSurfaceWave2AdvOps.cpp
    src/WorkspaceSurfaceWave2State.cpp
    src/WorkspaceSurfaceInteractiveOps.cpp
    src/BRepTopologyExtractor.cpp
    src/BRepTopologyEdgeBuilder.h
    src/BRepTopologyEdgeBuilder.cpp
    src/BRepTopologyHandleResolver.cpp
    src/BRepHandleResolverV2Ops.cpp
    src/TubeCenterlineGraphExporter.cpp
    src/ScanAnalyticQueryEngine.cpp
    src/PngAndFontCodec.cpp
    src/CpuOrthoRoiHelpers.cpp
    src/CpuOrthoIdShader.cpp
    src/HlrSvgExporter.cpp
    src/CadContextSnapshot.cpp
    src/ContractBRepExtractors.cpp
    src/ContractComplianceVerifier.cpp
    src/VerifierLoop.cpp
    src/VerifierLoopDfmHardening.cpp
    src/VerifierLoopDfmOracles.cpp
    src/VerifierLoopTubeV2Oracles.cpp
    src/VerifierLoopSheetMetalOracles.cpp
    src/VerifierLoopSurfaceOracles.cpp
    src/SandboxRpcEngine.cpp
    src/SandboxRpcCadTools.cpp
    src/SandboxRpcSheetMetalTools.cpp
    src/SandboxRpcSurfaceTools.cpp
    src/SandboxRpcSurfaceWave2Tools.cpp
    src/SandboxRpcWebP4Bridge.cpp
    src/SandboxRpcShopPackTools.cpp
    src/SandboxRpcHostFsGuard.cpp
    src/SandboxRpcSketchAndCatalog.cpp
    src/SandboxRpcWebMethods.cpp
    src/TraceReplayRunner.cpp
    src/WebPolygonTriangulator2D.cpp
    src/WebSceneTessellator.cpp
    src/WebSceneSurfaceTessellator.cpp
    src/WebSceneOverlayAndCodec.cpp
    src/TcmsPacketInspector.cpp
)

set(WORKSPACE_HEADERS
    include/TubeCAD/Workspace/FlightRecorder.h
    include/TubeCAD/Workspace/CadWorkspaceDocument.h
    include/TubeCAD/Workspace/BRepTopologyExtractor.h
    include/TubeCAD/Workspace/TubeCenterlineGraphExporter.h
    include/TubeCAD/Workspace/ScanAnalyticQueryEngine.h
    include/TubeCAD/Workspace/CpuOrthoIdShader.h
    include/TubeCAD/Workspace/HlrSvgExporter.h
    include/TubeCAD/Workspace/CadContextSnapshot.h
    include/TubeCAD/Workspace/ContractComplianceVerifier.h
    include/TubeCAD/Workspace/VerifierLoop.h
    include/TubeCAD/Workspace/SandboxRpcEngine.h
    include/TubeCAD/Workspace/TcmsFormatV1.h
    include/TubeCAD/Workspace/WebSceneTessellator.h
    src/WebScenePolygonTriangulator.h
    src/WebSceneTessellatorInternal.h
    src/FlightRecorderInternal.h
    src/ContractBRepExtractors.h
    src/WorkspaceDomainOps.h
    src/WorkspaceTubeV2DomainOps.h
    src/WorkspaceSheetMetalDomainOps.h
    src/WorkspaceSheetMetalWebExtOps.h
    src/WorkspaceSurfaceDomainOps.h
    src/WorkspaceSurfaceWave2Ops.h
    src/WorkspaceSurfaceInteractiveOps.h
    src/BRepHandleResolverV2Ops.h
    src/CpuOrthoRoiHelpers.h
    src/PngAndFontCodec.h
    src/VerifierLoopInternal.h
    src/VerifierLoopDfmHardening.h
    src/VerifierLoopTubeV2Oracles.h
    src/VerifierLoopSheetMetalOracles.h
    src/VerifierLoopSurfaceOracles.h
    src/SandboxRpcCadTools.h
    src/SandboxRpcSheetMetalTools.h
    src/SandboxRpcSurfaceTools.h
    src/SandboxRpcSurfaceWave2Tools.h
    src/SandboxRpcWebP4Bridge.h
    src/WebSceneSurfaceTessellator.h
)

if(NOT EMSCRIPTEN)
    list(APPEND WORKSPACE_SOURCES
        src/LocalIpcBridge.cpp
        src/LocalIpcCadTools.cpp
        src/WebSocketRpcServer.cpp
    )
    list(APPEND WORKSPACE_HEADERS
        include/TubeCAD/Workspace/LocalIpcBridge.h
        src/LocalIpcCadTools.h
        include/TubeCAD/Workspace/WebSocketRpcServer.h
    )
endif()

add_library(TubeCAD.Workspace STATIC
    ${WORKSPACE_SOURCES}
    ${WORKSPACE_HEADERS}
)

target_include_directories(TubeCAD.Workspace
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
        ${OpenCASCADE_INCLUDE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Workspace
    PUBLIC
        Qt6::Core
        Eigen3::Eigen
        TubeCAD.Geometry
        TubeCAD.Scan
        TubeCAD.Model
        TubeCAD.SubDCore
        TubeCAD.SurfaceBRep
        TubeCAD.TubeCore
        TubeCAD.SheetMetalCore
        TKHLR
        TKMesh
)

if(NOT EMSCRIPTEN)
    target_link_libraries(TubeCAD.Workspace PUBLIC Qt6::Network)
endif()

set_target_properties(TubeCAD.Workspace PROPERTIES
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

if(MSVC)
    target_compile_definitions(TubeCAD.Workspace PRIVATE
        WNT
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.Workspace PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
elseif(EMSCRIPTEN)
    target_compile_options(TubeCAD.Workspace PRIVATE -Oz)
endif()
