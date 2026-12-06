// src/app/SectionCapPipeline.h
// Pure VTK + OCCT watertight Section Cap & oriented plane pipeline (Decision D3: closed B-Rep & TubeFrame ONLY).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <Eigen/Core>
#include <TopoDS_Shape.hxx>
#include <vtkSmartPointer.h>

#include <vector>

class vtkPolyData;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class SectionCapPipeline {
public:
    static TubeCAD::Geometry::Plane computeOrientedSectionPlane(
        const TubeCAD::Geometry::Plane& basePlane,
        double offsetMm,
        double rotXDeg,
        double rotYDeg,
        bool flipNormal);

    static vtkSmartPointer<vtkPolyData> tessellateClosedBRepShape(
        const TopoDS_Shape& shape,
        double linearDeflection = 0.25);

    static vtkSmartPointer<vtkPolyData> buildCapForWatertightMesh(
        vtkPolyData* watertightMesh,
        const Eigen::Vector3d& planeOrigin,
        const Eigen::Vector3d& planeNormal,
        vtkSmartPointer<vtkPolyData>* outContourLines = nullptr);

    static vtkSmartPointer<vtkPolyData> buildCombinedSectionCaps(
        const TubeCAD::Model::PartDocument* doc,
        const std::vector<TopoDS_Shape>& tubeShapes,
        const Eigen::Vector3d& planeOrigin,
        const Eigen::Vector3d& planeNormal,
        vtkSmartPointer<vtkPolyData>* outCombinedLines = nullptr);

    static double computePolyDataSurfaceAreaMm2(vtkPolyData* pd);
};

} // namespace TubeCAD::AppShell
