// src/app/SectionCapPipeline.cpp
#include "SectionCapPipeline.h"

#include <TubeCAD/Model/Documents/PartDocument.h>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <vtkAppendPolyData.h>
#include <vtkCell.h>
#include <vtkCellArray.h>
#include <vtkCleanPolyData.h>
#include <vtkContourTriangulator.h>
#include <vtkCutter.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkStripper.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {
constexpr double kPi = 3.14159265358979323846;
Eigen::Vector3d toEig(const TubeCAD::Geometry::Point3& p) { return {p.x(), p.y(), p.z()}; }
Eigen::Vector3d toEig(const TubeCAD::Geometry::Vector3& v) { return {v.x(), v.y(), v.z()}; }
} // namespace

TubeCAD::Geometry::Plane SectionCapPipeline::computeOrientedSectionPlane(
    const TubeCAD::Geometry::Plane& basePlane,
    double offsetMm,
    double rotXDeg,
    double rotYDeg,
    bool flipNormal)
{
    Eigen::Vector3d o = toEig(basePlane.origin());
    Eigen::Vector3d n = toEig(basePlane.normal()).normalized();
    Eigen::Vector3d x = toEig(basePlane.xAxis()).normalized();
    Eigen::Vector3d y = n.cross(x).normalized();

    if (std::abs(rotXDeg) > 1e-6) {
        const Eigen::AngleAxisd rx(rotXDeg * kPi / 180.0, x);
        n = (rx * n).normalized();
        y = (rx * y).normalized();
    }
    if (std::abs(rotYDeg) > 1e-6) {
        const Eigen::AngleAxisd ry(rotYDeg * kPi / 180.0, y);
        n = (ry * n).normalized();
        x = (ry * x).normalized();
    }
    if (flipNormal) n = -n;
    o += n * offsetMm;
    return TubeCAD::Geometry::Plane(
        TubeCAD::Geometry::Point3(o.x(), o.y(), o.z()),
        TubeCAD::Geometry::Vector3(n.x(), n.y(), n.z()),
        TubeCAD::Geometry::Vector3(x.x(), x.y(), x.z()));
}

vtkSmartPointer<vtkPolyData> SectionCapPipeline::tessellateClosedBRepShape(
    const TopoDS_Shape& shape,
    double linearDeflection)
{
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    if (shape.IsNull()) return poly;

    BRepMesh_IncrementalMesh mesher(shape, std::max(0.05, linearDeflection), Standard_False, 0.35, Standard_True);
    mesher.Perform();

    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto tris = vtkSmartPointer<vtkCellArray>::New();
    vtkIdType baseId = 0;

    for (TopExp_Explorer fe(shape, TopAbs_FACE); fe.More(); fe.Next()) {
        const TopoDS_Face face = TopoDS::Face(fe.Current());
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull() || tri->NbNodes() < 3 || tri->NbTriangles() < 1) continue;

        const gp_Trsf trsf = loc.Transformation();
        const bool reversed = (face.Orientation() == TopAbs_REVERSED);
        for (int i = 1; i <= tri->NbNodes(); ++i) {
            gp_Pnt p = tri->Node(i).Transformed(trsf);
            pts->InsertNextPoint(p.X(), p.Y(), p.Z());
        }
        for (int t = 1; t <= tri->NbTriangles(); ++t) {
            int n1 = 0, n2 = 0, n3 = 0;
            tri->Triangle(t).Get(n1, n2, n3);
            vtkIdType ids[3] = {
                baseId + static_cast<vtkIdType>(n1 - 1),
                baseId + static_cast<vtkIdType>(reversed ? (n3 - 1) : (n2 - 1)),
                baseId + static_cast<vtkIdType>(reversed ? (n2 - 1) : (n3 - 1))
            };
            tris->InsertNextCell(3, ids);
        }
        baseId += static_cast<vtkIdType>(tri->NbNodes());
    }
    poly->SetPoints(pts);
    poly->SetPolys(tris);
    return poly;
}

vtkSmartPointer<vtkPolyData> SectionCapPipeline::buildCapForWatertightMesh(
    vtkPolyData* watertightMesh,
    const Eigen::Vector3d& planeOrigin,
    const Eigen::Vector3d& planeNormal,
    vtkSmartPointer<vtkPolyData>* outContourLines)
{
    auto emptyCap = vtkSmartPointer<vtkPolyData>::New();
    if (!watertightMesh || watertightMesh->GetNumberOfPolys() < 4 || planeNormal.norm() <= 1e-8) {
        return emptyCap;
    }
    const Eigen::Vector3d n = planeNormal.normalized();
    const Eigen::Vector3d biasedO = planeOrigin - n * 0.02;

    vtkNew<vtkPlane> cutPl;
    cutPl->SetOrigin(biasedO.x(), biasedO.y(), biasedO.z());
    cutPl->SetNormal(n.x(), n.y(), n.z());

    vtkNew<vtkCutter> cutter;
    cutter->SetInputData(watertightMesh);
    cutter->SetCutFunction(cutPl);
    cutter->GenerateTrianglesOff();
    cutter->Update();
    if (!cutter->GetOutput() || cutter->GetOutput()->GetNumberOfLines() < 3) return emptyCap;

    vtkNew<vtkCleanPolyData> cleaner;
    cleaner->SetInputConnection(cutter->GetOutputPort());
    cleaner->SetTolerance(1e-4);
    cleaner->Update();

    vtkNew<vtkStripper> stripper;
    stripper->SetInputConnection(cleaner->GetOutputPort());
    stripper->JoinContiguousSegmentsOn();
    stripper->Update();

    if (outContourLines) {
        auto linesCopy = vtkSmartPointer<vtkPolyData>::New();
        linesCopy->DeepCopy(stripper->GetOutput());
        *outContourLines = linesCopy;
    }

    vtkNew<vtkContourTriangulator> tri;
    tri->SetInputConnection(stripper->GetOutputPort());
    tri->TriangulationErrorDisplayOff();
    tri->Update();

    auto cap = vtkSmartPointer<vtkPolyData>::New();
    if (tri->GetOutput() && tri->GetOutput()->GetNumberOfPolys() > 0) {
        cap->DeepCopy(tri->GetOutput());
    }
    return cap;
}

vtkSmartPointer<vtkPolyData> SectionCapPipeline::buildCombinedSectionCaps(
    const TubeCAD::Model::PartDocument* doc,
    const std::vector<TopoDS_Shape>& tubeShapes,
    const Eigen::Vector3d& planeOrigin,
    const Eigen::Vector3d& planeNormal,
    vtkSmartPointer<vtkPolyData>* outCombinedLines)
{
    vtkNew<vtkAppendPolyData> appendCaps;
    vtkNew<vtkAppendPolyData> appendLines;
    int capInputs = 0, lineInputs = 0;

    auto processShape = [&](const TopoDS_Shape& shape) {
        if (shape.IsNull()) return;
        // Decision D3: strictly closed B-Rep SOLID shapes only (skips open STL / non-solid sheets)
        TopExp_Explorer se(shape, TopAbs_SOLID);
        if (!se.More()) return;
        for (; se.More(); se.Next()) {
            auto mesh = tessellateClosedBRepShape(se.Current(), 0.25);
            vtkSmartPointer<vtkPolyData> contour;
            auto cap = buildCapForWatertightMesh(mesh, planeOrigin, planeNormal, &contour);
            if (cap && cap->GetNumberOfPolys() > 0) { appendCaps->AddInputData(cap); ++capInputs; }
            if (contour && contour->GetNumberOfLines() > 0) { appendLines->AddInputData(contour); ++lineInputs; }
        }
    };

    if (doc) {
        for (const auto& body : doc->bodyRegistry().activeBodies()) processShape(body.shape);
    }
    for (const auto& ts : tubeShapes) processShape(ts);

    auto outCap = vtkSmartPointer<vtkPolyData>::New();
    if (capInputs > 0) { appendCaps->Update(); outCap->DeepCopy(appendCaps->GetOutput()); }
    if (outCombinedLines) {
        auto outLines = vtkSmartPointer<vtkPolyData>::New();
        if (lineInputs > 0) { appendLines->Update(); outLines->DeepCopy(appendLines->GetOutput()); }
        *outCombinedLines = outLines;
    }
    return outCap;
}

double SectionCapPipeline::computePolyDataSurfaceAreaMm2(vtkPolyData* pd)
{
    if (!pd || pd->GetNumberOfPolys() == 0) return 0.0;
    double total = 0.0;
    for (vtkIdType i = 0; i < pd->GetNumberOfCells(); ++i) {
        vtkCell* c = pd->GetCell(i);
        if (!c || c->GetNumberOfPoints() < 3) continue;
        double p0[3], p1[3], p2[3];
        pd->GetPoint(c->GetPointId(0), p0);
        for (vtkIdType k = 1; k + 1 < c->GetNumberOfPoints(); ++k) {
            pd->GetPoint(c->GetPointId(k), p1);
            pd->GetPoint(c->GetPointId(k + 1), p2);
            const Eigen::Vector3d a(p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]);
            const Eigen::Vector3d b(p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]);
            total += 0.5 * a.cross(b).norm();
        }
    }
    return total;
}

} // namespace TubeCAD::AppShell
