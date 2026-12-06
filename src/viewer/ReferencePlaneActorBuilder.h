/**
 * @file ReferencePlaneActorBuilder.h
 * @brief VTK actor construction helpers for SOLIDWORKS ultra-translucent Reference Planes & crisp borders
 */

#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <QString>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkSmartPointer.h>

namespace TubeCAD::Geometry {
class Plane;
}

namespace ReferencePlaneActorBuilder {

void computePlaneFrame(const TubeCAD::Geometry::Plane& geomPlane,
                       double o[3], double xAxis[3], double yAxis[3]);

vtkSmartPointer<vtkActor> createFillActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm);

vtkSmartPointer<vtkActor> createBorderActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm);

vtkSmartPointer<vtkBillboardTextActor3D> createLabelActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm, const QString& text);

vtkSmartPointer<vtkActor> createNormalArrowActor(
    const TubeCAD::Geometry::Plane& geomPlane, double lengthMm = 55.0);

} // namespace ReferencePlaneActorBuilder

#endif // TUBECAD_NEW_MODEL
