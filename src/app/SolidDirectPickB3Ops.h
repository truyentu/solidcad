// src/app/SolidDirectPickB3Ops.h
#pragma once

#include <Eigen/Core>
#include <QPoint>
#include <QString>

class FusionShellController;
class ReferencePlaneVisualizer;
class SolidToolController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

struct DirectPickB3Context {
    TubeCAD::Model::PartDocument* partDocument = nullptr;
    SolidToolController* solidController = nullptr;
    FusionShellController* fusionShell = nullptr;
    TubeFrameController* tubeController = nullptr;
    ReferencePlaneVisualizer* refPlaneVis = nullptr;
    VTKViewerWidget* vtkWidget = nullptr;
    QPoint lastHoverQtPos{-1, -1};
};

bool tryHandleStageB3RayPick(const DirectPickB3Context& ctx,
                             const Eigen::Vector3d& rayO,
                             const Eigen::Vector3d& unitD,
                             QString& outStatusMessage);

bool tryHandleStageB3BodySelected(const DirectPickB3Context& ctx,
                                  int featureId,
                                  QString& outStatusMessage);

bool tryHandleStageB3TubeSelected(const DirectPickB3Context& ctx,
                                  int memberId,
                                  QString& outStatusMessage);

void syncStageB3ExtendedVisuals(const DirectPickB3Context& ctx);
void clearStageB3ExtendedVisuals(const DirectPickB3Context& ctx);

} // namespace TubeCAD::AppShell
