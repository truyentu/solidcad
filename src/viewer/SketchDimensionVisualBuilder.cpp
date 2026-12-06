// src/viewer/SketchDimensionVisualBuilder.cpp
// Builds VTK line, extension, arrowhead, angle-arc, and text actors for 2D Sketch dimensions.
#include "SketchDimensionVisualBuilder.h"

#ifdef TUBECAD_NEW_MODEL

#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchSmartDimensionOps.h>

#include <vtkCellArray.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkTextProperty.h>

#include <cmath>

namespace TubeCAD::Viewer {

namespace {

TubeCAD::Geometry::Point3 toWorld(const TubeCAD::Model::Sketch* sketch, double u, double v, double lift)
{
    if (!sketch) return TubeCAD::Geometry::Point3(u, v, lift);
    const auto& plane = sketch->plane();
    return plane.toWorld3D(u, v) + plane.normal() * lift;
}

vtkIdType pushPt(vtkPoints* pts, const TubeCAD::Model::Sketch* sk, double u, double v, double lift)
{
    const auto p = toWorld(sk, u, v, lift);
    return pts->InsertNextPoint(p.x(), p.y(), p.z());
}

void pushSegment(vtkPoints* pts, vtkCellArray* lines, const TubeCAD::Model::Sketch* sk,
                 double x1, double y1, double x2, double y2, double lift)
{
    const vtkIdType a = pushPt(pts, sk, x1, y1, lift);
    const vtkIdType b = pushPt(pts, sk, x2, y2, lift);
    lines->InsertNextCell(2);
    lines->InsertCellPoint(a);
    lines->InsertCellPoint(b);
}

void pushArrowHead(vtkPoints* pts, vtkCellArray* lines, const TubeCAD::Model::Sketch* sk,
                   double tipX, double tipY, double dirX, double dirY, double lift, double arrowLen = 3.0)
{
    const double len = std::hypot(dirX, dirY);
    if (len < 1e-6) return;
    const double ux = dirX / len, uy = dirY / len;
    constexpr double kAng = 0.3;
    const double c = std::cos(kAng), s = std::sin(kAng);
    const double a1x = tipX + arrowLen * (ux * c - uy * s);
    const double a1y = tipY + arrowLen * (ux * s + uy * c);
    const double a2x = tipX + arrowLen * (ux * c + uy * s);
    const double a2y = tipY + arrowLen * (-ux * s + uy * c);

    const vtkIdType id1 = pushPt(pts, sk, a1x, a1y, lift);
    const vtkIdType idT = pushPt(pts, sk, tipX, tipY, lift);
    const vtkIdType id2 = pushPt(pts, sk, a2x, a2y, lift);
    lines->InsertNextCell(3);
    lines->InsertCellPoint(id1);
    lines->InsertCellPoint(idT);
    lines->InsertCellPoint(id2);
}

} // namespace

BuiltDimensionActors buildSketchDimensionActors(
    const TubeCAD::Model::Sketch* sketch,
    vtkRenderer* renderer,
    const TubeCAD::Model::DimensionInfo& dim,
    double lift,
    bool visible,
    bool isSelected,
    bool isHovered)
{
    BuiltDimensionActors out;
    if (!sketch || !renderer || !sketch->entity(dim.entity1Id)) return out;

    double bg[3] = {0.92, 0.94, 0.96};
    renderer->GetBackground(bg);
    const bool darkBg = (0.299 * bg[0] + 0.587 * bg[1] + 0.114 * bg[2]) < 0.42;

    double lineCol[3];
    double txtCol[3];
    if (isSelected) {
        lineCol[0] = txtCol[0] = 0.00;
        lineCol[1] = txtCol[1] = 0.72;
        lineCol[2] = txtCol[2] = 1.00;
    } else if (isHovered) {
        lineCol[0] = txtCol[0] = 1.00;
        lineCol[1] = txtCol[1] = 0.55;
        lineCol[2] = txtCol[2] = 0.00;
    } else if (dim.isDriven) {
        lineCol[0] = txtCol[0] = darkBg ? 0.58 : 0.40;
        lineCol[1] = txtCol[1] = darkBg ? 0.64 : 0.46;
        lineCol[2] = txtCol[2] = darkBg ? 0.72 : 0.54;
    } else {
        lineCol[0] = darkBg ? 0.35 : 0.08;
        lineCol[1] = darkBg ? 0.82 : 0.25;
        lineCol[2] = darkBg ? 0.98 : 0.52;
        txtCol[0]  = darkBg ? 0.98 : 0.07;
        txtCol[1]  = darkBg ? 0.84 : 0.20;
        txtCol[2]  = darkBg ? 0.28 : 0.45;
    }

    TubeCAD::Model::SmartDimPreview geom;
    const bool hasGeom = TubeCAD::Model::SketchSmartDimensionOps::computeDimensionGeometry(*sketch, dim, geom);

    if (hasGeom) {
        auto points = vtkSmartPointer<vtkPoints>::New();
        auto lines = vtkSmartPointer<vtkCellArray>::New();

        if (dim.type == TubeCAD::Model::DimensionType::Angle && geom.arcRadius > 1e-4) {
            constexpr int kSegs = 24;
            vtkIdType prevId = -1;
            for (int i = 0; i <= kSegs; ++i) {
                const double a = geom.arcStartRad + geom.arcSweepRad * (static_cast<double>(i) / kSegs);
                const double px = geom.vertexX + geom.arcRadius * std::cos(a);
                const double py = geom.vertexY + geom.arcRadius * std::sin(a);
                const vtkIdType curId = pushPt(points, sketch, px, py, lift);
                if (prevId >= 0) {
                    lines->InsertNextCell(2);
                    lines->InsertCellPoint(prevId);
                    lines->InsertCellPoint(curId);
                }
                prevId = curId;
            }
            // Extension rays & tangent arrowheads at both ends of the angle arc
            const double a0 = geom.arcStartRad;
            const double a1 = geom.arcStartRad + geom.arcSweepRad;
            const double rExt = geom.arcRadius + 3.0;
            pushSegment(points, lines, sketch, geom.vertexX, geom.vertexY,
                        geom.vertexX + rExt * std::cos(a0), geom.vertexY + rExt * std::sin(a0), lift);
            pushSegment(points, lines, sketch, geom.vertexX, geom.vertexY,
                        geom.vertexX + rExt * std::cos(a1), geom.vertexY + rExt * std::sin(a1), lift);
            pushArrowHead(points, lines, sketch,
                          geom.vertexX + geom.arcRadius * std::cos(a0),
                          geom.vertexY + geom.arcRadius * std::sin(a0),
                          -std::sin(a0), std::cos(a0), lift);
            pushArrowHead(points, lines, sketch,
                          geom.vertexX + geom.arcRadius * std::cos(a1),
                          geom.vertexY + geom.arcRadius * std::sin(a1),
                          std::sin(a1), -std::cos(a1), lift);
        } else if (dim.type == TubeCAD::Model::DimensionType::Radius ||
                   dim.type == TubeCAD::Model::DimensionType::Diameter) {
            pushSegment(points, lines, sketch, geom.anchor1X, geom.anchor1Y, geom.dimLine2X, geom.dimLine2Y, lift);
            pushArrowHead(points, lines, sketch, geom.anchor2X, geom.anchor2Y,
                          geom.anchor1X - geom.anchor2X, geom.anchor1Y - geom.anchor2Y, lift);
            if (dim.type == TubeCAD::Model::DimensionType::Diameter) {
                pushArrowHead(points, lines, sketch, geom.anchor1X, geom.anchor1Y,
                              geom.anchor2X - geom.anchor1X, geom.anchor2Y - geom.anchor1Y, lift);
            }
        } else {
            // Linear: Length, Distance, HorizontalDistance (ΔX), VerticalDistance (ΔY), Diametral (Ø 2x)
            pushSegment(points, lines, sketch, geom.dimLine1X, geom.dimLine1Y, geom.dimLine2X, geom.dimLine2Y, lift);
            pushSegment(points, lines, sketch, geom.anchor1X, geom.anchor1Y, geom.dimLine1X, geom.dimLine1Y, lift);
            pushSegment(points, lines, sketch, geom.anchor2X, geom.anchor2Y, geom.dimLine2X, geom.dimLine2Y, lift);
            const double dx = geom.dimLine2X - geom.dimLine1X;
            const double dy = geom.dimLine2Y - geom.dimLine1Y;
            pushArrowHead(points, lines, sketch, geom.dimLine1X, geom.dimLine1Y, dx, dy, lift);
            pushArrowHead(points, lines, sketch, geom.dimLine2X, geom.dimLine2Y, -dx, -dy, lift);
        }

        if (points->GetNumberOfPoints() > 0 && lines->GetNumberOfCells() > 0) {
            auto polyData = vtkSmartPointer<vtkPolyData>::New();
            polyData->SetPoints(points);
            polyData->SetLines(lines);

            auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
            mapper->SetInputData(polyData);

            auto actor = vtkSmartPointer<vtkActor>::New();
            actor->SetMapper(mapper);
            actor->GetProperty()->SetColor(lineCol[0], lineCol[1], lineCol[2]);
            actor->GetProperty()->SetLineWidth((isSelected || isHovered) ? 2.4f : 1.7f);
            actor->GetProperty()->SetOpacity((isSelected || isHovered) ? 1.0 : (dim.isDriven ? 0.78 : 0.92));
            actor->SetVisibility(visible ? 1 : 0);
            out.lineActor = actor;
        }
    }

    auto textActor = vtkSmartPointer<vtkTextActor>::New();
    const QByteArray utf8Text = dim.displayText().toUtf8();
    textActor->SetInput(utf8Text.constData());
    textActor->GetTextProperty()->SetFontSize(14);
    textActor->GetTextProperty()->SetColor(txtCol[0], txtCol[1], txtCol[2]);
    textActor->GetTextProperty()->SetJustificationToCentered();
    textActor->GetTextProperty()->SetVerticalJustificationToCentered();
    textActor->GetTextProperty()->SetBold(!dim.isDriven);
    textActor->GetTextProperty()->SetItalic(dim.isDriven);
    textActor->GetTextProperty()->SetOpacity((isSelected || isHovered) ? 1.0 : 0.95);
    textActor->SetVisibility(visible ? 1 : 0);

    const auto textWorld = toWorld(sketch, dim.displayX, dim.displayY, lift);
    renderer->SetWorldPoint(textWorld.x(), textWorld.y(), textWorld.z(), 1.0);
    renderer->WorldToDisplay();
    double displayPos[3] = {0.0, 0.0, 0.0};
    renderer->GetDisplayPoint(displayPos);
    textActor->SetPosition(displayPos[0], displayPos[1]);
    out.textActor = textActor;

    return out;
}

} // namespace TubeCAD::Viewer

#endif // TUBECAD_NEW_MODEL
