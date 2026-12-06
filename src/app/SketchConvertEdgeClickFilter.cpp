// src/app/SketchConvertEdgeClickFilter.cpp
#include "SketchConvertEdgeClickFilter.h"

#include "SketchFabController.h"
#include "viewer/VTKViewerWidget.h"

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <Eigen/Core>
#include <QEvent>
#include <QMouseEvent>
#include <QObject>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#endif

namespace TubeCAD::AppShell {

#ifdef TUBECAD_NEW_MODEL
namespace {

bool convertViewportScreenToRay(VTKViewerWidget* vtk, const QPoint& pos,
                                Eigen::Vector3d& outO, Eigen::Vector3d& outD)
{
    vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
    if (!ren || vtk->height() <= 0) return false;
    const double dpr = vtk->devicePixelRatioF();
    const double vx = pos.x() * dpr;
    const double vy = (vtk->height() - pos.y()) * dpr;
    ren->SetDisplayPoint(vx, vy, 0.0);
    ren->DisplayToWorld();
    double nw[4];
    ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0);
    ren->DisplayToWorld();
    double fw[4];
    ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
    outO = Eigen::Vector3d(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const Eigen::Vector3d d = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - outO;
    if (!d.allFinite() || d.norm() <= 1e-9) return false;
    outD = d.normalized();
    return true;
}

class ConvertEdgeClickFilter final : public QObject {
public:
    SketchFabController* sf = nullptr;
    VTKViewerWidget* vtk = nullptr;
    TubeCAD::Model::PartDocument* doc = nullptr;
    std::function<void(const QString&)> statusCb;

    explicit ConvertEdgeClickFilter(QObject* p) : QObject(p) {}

    bool eventFilter(QObject*, QEvent* e) override
    {
        if (e->type() != QEvent::MouseButtonPress || !sf || !vtk || !doc) return false;
        if (sf->activeCommandId() != QLatin1String("sketch.convert_entities")) return false;
        auto* me = static_cast<QMouseEvent*>(e);
        if (me->button() != Qt::LeftButton || !sf->sketchToolState()) return false;
        Eigen::Vector3d rayO, rayD;
        if (!convertViewportScreenToRay(vtk, me->position().toPoint(), rayO, rayD)) return false;
        TopoDS_Edge bestEdge;
        double bestDist = 3.5;
        auto scanShape = [&](const TopoDS_Shape& s) {
            if (s.IsNull()) return;
            const auto hit = TubeCAD::Model::SolidEdgeSelector::pickClosestEdgeAlongRay(s, rayO, rayD, bestDist);
            if (hit.valid && !hit.edge.IsNull() && hit.rayDistanceMm < bestDist) {
                bestDist = hit.rayDistanceMm;
                bestEdge = hit.edge;
            }
        };
        for (const auto& b : doc->bodyRegistry().activeBodies()) scanShape(b.shape);
        if (sf->sketchToolState()->externalShapesProvider) {
            for (const auto& s : sf->sketchToolState()->externalShapesProvider()) scanShape(s);
        }
        if (!bestEdge.IsNull()) {
            auto& vec = sf->sketchToolState()->pickedConvertEdges;
            auto it = std::find_if(vec.begin(), vec.end(),
                                   [&](const TopoDS_Edge& x) { return x.IsSame(bestEdge); });
            if (it != vec.end()) vec.erase(it);
            else vec.push_back(bestEdge);
            sf->refreshSketchOverlay(false);
            if (statusCb) {
                statusCb(QStringLiteral("Convert Entities: %1 3D edge(s) picked").arg(vec.size()));
            }
            return true;
        }
        return false;
    }
};

} // namespace
#endif

void installSketchConvertEdgeClickFilter(
    VTKViewerWidget* vtkWidget,
    SketchFabController* sketchFab,
    TubeCAD::Model::PartDocument* partDoc,
    std::function<void(const QString&)> statusCb,
    QObject* parent)
{
#ifdef TUBECAD_NEW_MODEL
    if (!vtkWidget || !sketchFab || !partDoc) return;
    auto* f = new ConvertEdgeClickFilter(parent);
    f->sf = sketchFab;
    f->vtk = vtkWidget;
    f->doc = partDoc;
    f->statusCb = std::move(statusCb);
    vtkWidget->installEventFilter(f);
#else
    Q_UNUSED(vtkWidget);
    Q_UNUSED(sketchFab);
    Q_UNUSED(partDoc);
    Q_UNUSED(statusCb);
    Q_UNUSED(parent);
#endif
}

} // namespace TubeCAD::AppShell
