// src/app/SketchConvertEdgeClickFilter.h
// Extracted from SolidWorksInspireWiring.cpp to keep SolidWorksInspireWiring.cpp compact (<= 550 lines).
#pragma once

#include <QString>

#include <functional>

class QObject;
class SketchFabController;
class VTKViewerWidget;

namespace TubeCAD::Model { class PartDocument; }

namespace TubeCAD::AppShell {

void installSketchConvertEdgeClickFilter(
    VTKViewerWidget* vtkWidget,
    SketchFabController* sketchFab,
    TubeCAD::Model::PartDocument* partDoc,
    std::function<void(const QString&)> statusCb,
    QObject* parent);

} // namespace TubeCAD::AppShell
