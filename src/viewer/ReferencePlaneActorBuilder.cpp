/**
 * @file ReferencePlaneActorBuilder.cpp
 * @brief Builds decoupled translucent quad fill actors, crisp outer wire borders, 3D labels, and normal arrows
 */

#ifdef TUBECAD_NEW_MODEL

#include "ReferencePlaneActorBuilder.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>

#include <vtkAppendPolyData.h>
#include <vtkCellArray.h>
#include <vtkLineSource.h>
#include <vtkPlaneSource.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkTextProperty.h>

namespace ReferencePlaneActorBuilder {

void computePlaneFrame(const TubeCAD::Geometry::Plane& geomPlane,
                       double o[3], double xAxis[3], double yAxis[3])
{
    const auto orig = geomPlane.origin();
    const auto x = geomPlane.xAxis().normalized();
    const auto y = geomPlane.yAxis().normalized();
    o[0] = orig.x(); o[1] = orig.y(); o[2] = orig.z();
    xAxis[0] = x.x(); xAxis[1] = x.y(); xAxis[2] = x.z();
    yAxis[0] = y.x(); yAxis[1] = y.y(); yAxis[2] = y.z();
}

vtkSmartPointer<vtkActor> createFillActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm)
{
    double o[3], xAxis[3], yAxis[3];
    computePlaneFrame(geomPlane, o, xAxis, yAxis);
    const double half = sizeMm * 0.5;

    auto planeSource = vtkSmartPointer<vtkPlaneSource>::New();
    planeSource->SetOrigin(
        o[0] - half * (xAxis[0] + yAxis[0]),
        o[1] - half * (xAxis[1] + yAxis[1]),
        o[2] - half * (xAxis[2] + yAxis[2]));
    planeSource->SetPoint1(
        o[0] + half * (xAxis[0] - yAxis[0]),
        o[1] + half * (xAxis[1] - yAxis[1]),
        o[2] + half * (xAxis[2] - yAxis[2]));
    planeSource->SetPoint2(
        o[0] + half * (-xAxis[0] + yAxis[0]),
        o[1] + half * (-xAxis[1] + yAxis[1]),
        o[2] + half * (-xAxis[2] + yAxis[2]));
    planeSource->SetResolution(1, 1);
    planeSource->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(planeSource->GetOutputPort());
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-1.5, -1.5);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->SetPickable(1);
    actor->SetForceOpaque(false);

    auto configureProp = [](vtkProperty* p) {
        p->SetRepresentationToSurface();
        p->EdgeVisibilityOff(); // Border is rendered by a separate crisp high-opacity wire actor
        p->LightingOff();
        p->SetBackfaceCulling(0);
        p->SetFrontfaceCulling(0);
    };
    configureProp(actor->GetProperty());
    auto backProp = vtkSmartPointer<vtkProperty>::New();
    configureProp(backProp);
    actor->SetBackfaceProperty(backProp);
    return actor;
}

vtkSmartPointer<vtkActor> createBorderActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm)
{
    double o[3], xAxis[3], yAxis[3];
    computePlaneFrame(geomPlane, o, xAxis, yAxis);
    const double half = sizeMm * 0.5;

    const double sgnX[4] = {-1.0, 1.0, 1.0, -1.0};
    const double sgnY[4] = {-1.0, -1.0, 1.0, 1.0};
    auto pts = vtkSmartPointer<vtkPoints>::New();
    for (int i = 0; i < 4; ++i) {
        pts->InsertNextPoint(
            o[0] + half * (sgnX[i] * xAxis[0] + sgnY[i] * yAxis[0]),
            o[1] + half * (sgnX[i] * xAxis[1] + sgnY[i] * yAxis[1]),
            o[2] + half * (sgnX[i] * xAxis[2] + sgnY[i] * yAxis[2]));
    }
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    vtkIdType loopIds[5] = {0, 1, 2, 3, 0};
    lines->InsertNextCell(5, loopIds);

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(pts);
    poly->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-3.0, -4.0);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->SetPickable(0);
    actor->SetForceOpaque(false);
    if (vtkProperty* p = actor->GetProperty()) {
        p->LightingOff();
        p->SetLineWidth(1.6f);
        p->SetOpacity(0.90);
    }
    return actor;
}

vtkSmartPointer<vtkBillboardTextActor3D> createLabelActor(
    const TubeCAD::Geometry::Plane& geomPlane, double sizeMm, const QString& text)
{
    double o[3], xAxis[3], yAxis[3];
    computePlaneFrame(geomPlane, o, xAxis, yAxis);
    const double half = sizeMm * 0.52;

    auto textActor = vtkSmartPointer<vtkBillboardTextActor3D>::New();
    textActor->SetInput(text.toUtf8().constData());
    textActor->SetPosition(
        o[0] + half * (xAxis[0] + yAxis[0]),
        o[1] + half * (xAxis[1] + yAxis[1]),
        o[2] + half * (xAxis[2] + yAxis[2]));
    textActor->SetPickable(0);
    textActor->SetDisplayOffset(4, 4);
    if (auto* tp = textActor->GetTextProperty()) {
        tp->SetFontSize(12);
        tp->SetBold(1);
        tp->ShadowOn();
        tp->SetJustificationToLeft();
        tp->SetVerticalJustificationToBottom();
    }
    return textActor;
}

vtkSmartPointer<vtkActor> createNormalArrowActor(
    const TubeCAD::Geometry::Plane& geomPlane, double lengthMm)
{
    double o[3], xAxis[3], yAxis[3];
    computePlaneFrame(geomPlane, o, xAxis, yAxis);
    const auto n = geomPlane.normal().normalized();
    const double tip[3] = {
        o[0] + lengthMm * n.x(),
        o[1] + lengthMm * n.y(),
        o[2] + lengthMm * n.z()
    };
    auto append = vtkSmartPointer<vtkAppendPolyData>::New();
    auto addSeg = [&](const double a[3], const double b[3]) {
        auto ln = vtkSmartPointer<vtkLineSource>::New();
        ln->SetPoint1(a[0], a[1], a[2]);
        ln->SetPoint2(b[0], b[1], b[2]);
        ln->Update();
        append->AddInputData(ln->GetOutput());
    };
    addSeg(o, tip);
    const double fin1[3] = {
        tip[0] - 12.0 * n.x() + 7.0 * xAxis[0],
        tip[1] - 12.0 * n.y() + 7.0 * xAxis[1],
        tip[2] - 12.0 * n.z() + 7.0 * xAxis[2]
    };
    const double fin2[3] = {
        tip[0] - 12.0 * n.x() - 7.0 * xAxis[0],
        tip[1] - 12.0 * n.y() - 7.0 * xAxis[1],
        tip[2] - 12.0 * n.z() - 7.0 * xAxis[2]
    };
    addSeg(tip, fin1);
    addSeg(tip, fin2);
    append->Update();

    auto arrowMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    arrowMapper->SetInputConnection(append->GetOutputPort());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(arrowMapper);
    actor->GetProperty()->SetColor(0.0, 0.85, 1.0);
    actor->GetProperty()->SetLineWidth(3.5f);
    actor->GetProperty()->LightingOff();
    actor->SetPickable(0);
    return actor;
}

} // namespace ReferencePlaneActorBuilder

#endif // TUBECAD_NEW_MODEL
