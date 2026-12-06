// libs/TubeCAD.Viewer/src/Sensors/VtkOffscreenSensor.cpp
// Layer 3 Optional Desktop Co-Pilot Orthographic Visual Sensor using VTK::IOImage with ParallelProjectionOn() (AD-04).
#include <TubeCAD/Viewer/Sensors/VtkOffscreenSensor.h>

#include <QDir>
#include <QFileInfo>

#include <vtkAutoInit.h>
VTK_MODULE_INIT(vtkRenderingOpenGL2)

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCubeSource.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkPNGWriter.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkWindowToImageFilter.h>

#include <vector>

namespace TubeCAD::Viewer {

namespace {

struct ScopedParallelProjectionGuard {
    struct SavedCam { vtkCamera* cam = nullptr; vtkTypeBool wasParallel = 0; };
    std::vector<SavedCam> saved;

    explicit ScopedParallelProjectionGuard(vtkRenderWindow* rw)
    {
        if (!rw || !rw->GetRenderers()) return;
        vtkRendererCollection* cols = rw->GetRenderers();
        cols->InitTraversal();
        while (vtkRenderer* ren = cols->GetNextItem()) {
            if (vtkCamera* cam = ren->GetActiveCamera()) {
                saved.push_back({cam, cam->GetParallelProjection()});
                cam->ParallelProjectionOn();
            }
        }
    }

    ~ScopedParallelProjectionGuard()
    {
        for (const auto& s : saved) {
            if (s.cam) s.cam->SetParallelProjection(s.wasParallel);
        }
    }
};

} // namespace

VtkOffscreenCaptureResult VtkOffscreenSensor::captureRenderWindowOrtho(
    vtkRenderWindow* renderWindow,
    const QString& outputPngPath)
{
    VtkOffscreenCaptureResult res;
    if (!renderWindow) {
        res.errorMessage = QStringLiteral("Null vtkRenderWindow passed to VtkOffscreenSensor.");
        return res;
    }
    if (outputPngPath.trimmed().isEmpty()) {
        res.errorMessage = QStringLiteral("Empty output PNG path.");
        return res;
    }

    ScopedParallelProjectionGuard orthoGuard(renderWindow);
    res.usedParallelProjection = !orthoGuard.saved.empty();

    renderWindow->Render();

    vtkNew<vtkWindowToImageFilter> w2i;
    w2i->SetInput(renderWindow);
    w2i->SetInputBufferTypeToRGB();
    w2i->ReadFrontBufferOff();
    w2i->Update();

    vtkImageData* img = w2i->GetOutput();
    if (!img) {
        res.errorMessage = QStringLiteral("vtkWindowToImageFilter returned null image.");
        return res;
    }
    int dims[3] = {0, 0, 0};
    img->GetDimensions(dims);
    if (dims[0] <= 0 || dims[1] <= 0) {
        res.errorMessage = QStringLiteral("Captured VTK frame has empty dimensions.");
        return res;
    }

    QFileInfo(outputPngPath).dir().mkpath(QStringLiteral("."));
    const QByteArray utf8Path = QDir::toNativeSeparators(outputPngPath).toUtf8();
    vtkNew<vtkPNGWriter> writer;
    writer->SetFileName(utf8Path.constData());
    writer->SetInputConnection(w2i->GetOutputPort());
    writer->Write();

    if (!QFileInfo::exists(outputPngPath) || QFileInfo(outputPngPath).size() <= 0) {
        res.errorMessage = QStringLiteral("vtkPNGWriter failed to create PNG file.");
        return res;
    }

    res.success = true;
    res.width = dims[0];
    res.height = dims[1];
    res.outputPath = outputPngPath;
    return res;
}

VtkOffscreenCaptureResult VtkOffscreenSensor::captureSyntheticBoxOrtho(
    const QString& outputPngPath,
    int width,
    int height)
{
    vtkSmartPointer<vtkRenderWindow> rw = vtkSmartPointer<vtkRenderWindow>::Take(vtkRenderWindow::New());
    if (!rw) {
        VtkOffscreenCaptureResult r;
        r.errorMessage = QStringLiteral("VTK render window factory unavailable.");
        return r;
    }
    rw->SetOffScreenRendering(1);
    rw->SetSize(width > 0 ? width : 512, height > 0 ? height : 512);

    vtkNew<vtkRenderer> ren;
    vtkNew<vtkCubeSource> cube;
    vtkNew<vtkPolyDataMapper> mapper;
    vtkNew<vtkActor> actor;
    if (!ren.GetPointer() || !cube.GetPointer() || !mapper.GetPointer() || !actor.GetPointer()) {
        VtkOffscreenCaptureResult r;
        r.errorMessage = QStringLiteral("VTK OpenGL object factory overrides unavailable.");
        return r;
    }

    ren->SetBackground(0.06, 0.09, 0.16);
    rw->AddRenderer(ren);
    if (!rw->SupportsOpenGL()) {
        VtkOffscreenCaptureResult r;
        r.errorMessage = QStringLiteral("OpenGL context unavailable in current session.");
        return r;
    }

    cube->SetXLength(60.0);
    cube->SetYLength(40.0);
    cube->SetZLength(25.0);

    mapper->SetInputConnection(cube->GetOutputPort());

    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(0.24, 0.65, 0.98);
    actor->GetProperty()->EdgeVisibilityOn();
    ren->AddActor(actor);

    vtkCamera* cam = ren->GetActiveCamera();
    if (!cam) {
        VtkOffscreenCaptureResult r;
        r.errorMessage = QStringLiteral("VTK active camera unavailable.");
        return r;
    }
    cam->ParallelProjectionOn();
    cam->SetPosition(120.0, 100.0, 90.0);
    cam->SetFocalPoint(0.0, 0.0, 0.0);
    cam->SetViewUp(0.0, 0.0, 1.0);
    ren->ResetCamera();

    return captureRenderWindowOrtho(rw, outputPngPath);
}

} // namespace TubeCAD::Viewer
