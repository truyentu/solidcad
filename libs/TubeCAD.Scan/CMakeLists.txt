# libs/TubeCAD.Scan/CMakeLists.txt
# Layer 1 pure C++17 + Eigen3 scan mesh, BVH, prep & alignment library (ZERO VTK, ZERO Qt, ZERO OCCT).
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Scan LANGUAGES CXX)

add_library(TubeCAD.Scan STATIC
    src/ImmutableRawMesh.cpp
    src/StlStreamIngestor.cpp
    src/GridLodBuilder.cpp
    src/ScanBvh.cpp
    src/ScanBvhQueries.cpp
    src/SmartStlInspector.cpp
    src/ScanPrepOps.cpp
    src/ScanFilteredLod.cpp
    src/ScanAlignment.cpp
    src/ScanRegionGrowing.cpp
    src/ScanPlaneAndSphereFit.cpp
    src/ScanCylinderAndStudFit.cpp
    src/LiveSectionSlicer.cpp
    src/ScanSharedMemory.cpp
    src/ScanInternalUtils.h
    src/ScanStlParseHelpers.h
    include/TubeCAD/Scan/ImmutableRawMesh.h
    include/TubeCAD/Scan/StlStreamIngestor.h
    include/TubeCAD/Scan/GridLodBuilder.h
    include/TubeCAD/Scan/ScanTransform.h
    include/TubeCAD/Scan/ScanBvh.h
    include/TubeCAD/Scan/ScanSharedMemory.h
    include/TubeCAD/Scan/SmartStlInspector.h
    include/TubeCAD/Scan/ScanPrepOps.h
    include/TubeCAD/Scan/ScanAlignment.h
    include/TubeCAD/Scan/ScanRegionGrowing.h
    include/TubeCAD/Scan/ScanPrimitiveFitter.h
    include/TubeCAD/Scan/LiveSectionSlicer.h
)

target_include_directories(TubeCAD.Scan
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Scan
    PUBLIC
        Eigen3::Eigen
)

set_target_properties(TubeCAD.Scan PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

if(MSVC)
    target_compile_definitions(TubeCAD.Scan PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _USE_MATH_DEFINES
    )
    set_property(TARGET TubeCAD.Scan PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
    )
endif()
