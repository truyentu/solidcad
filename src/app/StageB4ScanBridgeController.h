// src/app/StageB4ScanBridgeController.h
// Stage B-4 (B4-04): 1-Click Scan-to-CAD bridges (Fit Plane -> Sketch Slice, Fit Cylinder -> Build Tube),
// Cyan Inlier Highlight overlay, and 3-2-1 Align guided step chips.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>

class FusionShellController;
class ScanDatumController;
class ScanInlierHighlightOverlay;
class ScanPrepController;
class SketchSessionController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class StageB4ScanBridgeController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<ScanPrepController> scanPrepController;
        QPointer<ScanDatumController> scanDatumController;
        QPointer<SketchSessionController> sketchSessionController;
        QPointer<TubeFrameController> tubeFrameController;
        std::function<void(const QString&)> statusCallback;
    };

    explicit StageB4ScanBridgeController(Deps deps, QObject* parent = nullptr);
    ~StageB4ScanBridgeController() override;

private:
    void syncInlierOverlay();
    void syncAlignStepChips();
    void handleFitPlaneSketchSlice();
    void handleFitCylinderBuildTube();
    void emitStatus(const QString& msg) const;

    Deps m_deps;
    std::unique_ptr<ScanInlierHighlightOverlay> m_inlierOverlay;
};

} // namespace TubeCAD::AppShell
