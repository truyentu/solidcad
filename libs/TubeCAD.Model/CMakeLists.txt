# libs/TubeCAD.Model/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Model LANGUAGES CXX)

set(MODEL_SOURCES
    src/Sketch/SketchPoint.cpp
    src/Sketch/SketchLine.cpp
    src/Sketch/SketchCircle.cpp
    src/Sketch/SketchArc.cpp
    src/Sketch/Sketch.cpp
    src/Features/TubeFeature.cpp
    src/Features/SketchBasedFeature.cpp
    src/Features/ExtrudeFeature.cpp
    src/Features/CutExtrudeFeature.cpp
    src/Features/RevolveFeature.cpp
    src/Features/FilletFeature.cpp
    src/Features/BooleanFeature.cpp
    src/Features/ChamferFeature.cpp
    src/Features/CutRevolveFeature.cpp
    src/Documents/PartDocument.cpp
    src/Documents/AssemblyDocument.cpp
    src/Documents/DrawingDocument.cpp
    src/Assembly/AssemblyConstraint.cpp
    src/Drawing/DrawingView.cpp
    src/Drawing/BOM.cpp
)

set(MODEL_HEADERS
    include/TubeCAD/Model/Sketch/ISketchEntity.h
    include/TubeCAD/Model/Sketch/SketchPoint.h
    include/TubeCAD/Model/Sketch/SketchLine.h
    include/TubeCAD/Model/Sketch/SketchCircle.h
    include/TubeCAD/Model/Sketch/SketchArc.h
    include/TubeCAD/Model/Sketch/Sketch.h
    include/TubeCAD/Model/Features/IFeature.h
    include/TubeCAD/Model/Features/SketchBasedFeature.h
    include/TubeCAD/Model/Features/ExtrudeFeature.h
    include/TubeCAD/Model/Features/CutExtrudeFeature.h
    include/TubeCAD/Model/Features/RevolveFeature.h
    include/TubeCAD/Model/Features/FilletFeature.h
    include/TubeCAD/Model/Features/BooleanFeature.h
    include/TubeCAD/Model/Features/ChamferFeature.h
    include/TubeCAD/Model/Features/CutRevolveFeature.h
    include/TubeCAD/Model/Features/Tube/TubeFeature.h
    include/TubeCAD/Model/Documents/IDocument.h
    include/TubeCAD/Model/Documents/PartDocument.h
    include/TubeCAD/Model/Documents/AssemblyDocument.h
    include/TubeCAD/Model/Documents/DrawingDocument.h
    include/TubeCAD/Model/Assembly/AssemblyConstraint.h
    include/TubeCAD/Model/Drawing/DrawingView.h
    include/TubeCAD/Model/Drawing/Annotation.h
    include/TubeCAD/Model/Drawing/BOM.h
)

add_library(TubeCAD.Model STATIC ${MODEL_SOURCES} ${MODEL_HEADERS})

target_include_directories(TubeCAD.Model
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# OpenCASCADE - use parent's find_package result
target_include_directories(TubeCAD.Model
    PUBLIC
        ${OpenCASCADE_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.Model
    PUBLIC
        TubeCAD.Geometry
        TubeCAD.Solver
        TubeCAD.Parametric
        Qt6::Core
        # OCCT for TopoDS_Shape
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKBO
        # STEP/STL export
        TKDESTEP
        TKDESTL
        TKDE
        TKXSBase
)

set_target_properties(TubeCAD.Model PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
