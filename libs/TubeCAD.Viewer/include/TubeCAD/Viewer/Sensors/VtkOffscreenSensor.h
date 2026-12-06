// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Sensors/VtkOffscreenSensor.h
// Layer 3 Optional Desktop Co-Pilot Orthographic Visual Sensor using VTK::IOImage with ParallelProjectionOn() (AD-04).
#pragma once

#include <QString>

class vtkRenderWindow;

namespace TubeCAD::Viewer {

struct VtkOffscreenCaptureResult {
    bool success = false;
    bool usedParallelProjection = false;
    int width = 0;
    int height = 0;
    QString outputPath;
    QString errorMessage;
};

class VtkOffscreenSensor {
public:
    // Captures an active Desktop Co-Pilot vtkRenderWindow to PNG while enforcing ParallelProjectionOn() via RAII.
    static VtkOffscreenCaptureResult captureRenderWindowOrtho(
        vtkRenderWindow* renderWindow,
        const QString& outputPngPath);

    // Creates a self-contained VTK orthographic scene and writes a PNG if an OpenGL context is available.
    static VtkOffscreenCaptureResult captureSyntheticBoxOrtho(
        const QString& outputPngPath,
        int width = 512,
        int height = 512);
};

} // namespace TubeCAD::Viewer
