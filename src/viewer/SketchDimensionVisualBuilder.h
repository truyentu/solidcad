// src/viewer/SketchDimensionVisualBuilder.h
// Builds VTK line/arc/arrow and 2D text actors for all 2D Sketch DimensionType variants (extracted from SketchVisualizer).
#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <vtkActor.h>
#include <vtkSmartPointer.h>
#include <vtkTextActor.h>

class vtkRenderer;

namespace TubeCAD::Model {
class Sketch;
struct DimensionInfo;
}

namespace TubeCAD::Viewer {

struct BuiltDimensionActors {
    vtkSmartPointer<vtkActor> lineActor;
    vtkSmartPointer<vtkTextActor> textActor;
};

BuiltDimensionActors buildSketchDimensionActors(
    const TubeCAD::Model::Sketch* sketch,
    vtkRenderer* renderer,
    const TubeCAD::Model::DimensionInfo& dim,
    double lift,
    bool visible,
    bool isSelected,
    bool isHovered);

} // namespace TubeCAD::Viewer

#endif // TUBECAD_NEW_MODEL
