/**
 * @file SketchSlotPolyWorkbenchBridge.h
 * @brief Wires SketchSlotPolyCanvasDriver to VTKViewerWidget, SketchFabController, FloatingCommandCard & QUndoStack
 */

#pragma once

#include <QObject>
#include <functional>

class FusionShellController;
class QUndoStack;
class SketchFabController;
class SketchSessionController;
class VTKViewerWidget;

namespace TubeCAD::AppShell {

void installSlotPolyWorkbenchBridge(
    VTKViewerWidget* vtkWidget,
    FusionShellController* fusionShell,
    SketchSessionController* sketchSession,
    SketchFabController* sketchFab,
    QUndoStack* undoStack,
    std::function<void(const QString&)> statusCb,
    QObject* ownerParent);

} // namespace TubeCAD::AppShell
