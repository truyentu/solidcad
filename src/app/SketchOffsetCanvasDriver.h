// src/app/SketchOffsetCanvasDriver.h
// Layer 4 direct-canvas pick, live yellow offset preview & draggable yellow arrow handle for sketch.offset.
#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>

#include <functional>

class FusionShellController;
class SketchFabController;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::App {
class SketchOffsetTool;
}

class SketchOffsetCanvasDriver : public QObject
{
    Q_OBJECT

public:
    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;

    explicit SketchOffsetCanvasDriver(VTKViewerWidget* vtkWidget,
                                      FusionShellController* fusionShell,
                                      SketchFabController* sketchFab,
                                      SketchVisualizer* visualizer,
                                      ActiveSketchProvider sketchProvider,
                                      QObject* parent = nullptr);
    ~SketchOffsetCanvasDriver() override;

    void applyTheme(bool dark);
    void refreshPreview();

signals:
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class PreviewOverlay;

    TubeCAD::App::SketchOffsetTool* activeOffsetTool() const;
    bool sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const;
    bool qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const;
    bool hitTestArrowHandle(const QPointF& qtPos) const;
    void syncCardUI(bool rebindSchema);

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<SketchFabController> m_sketchFab;
    QPointer<SketchVisualizer> m_visualizer;
    ActiveSketchProvider m_sketchProvider;

    PreviewOverlay* m_overlay = nullptr;
    bool m_darkTheme = false;
    bool m_lastKnownClosed = false;
    bool m_draggingArrow = false;
    bool m_syncingCard = false;
    Eigen::Vector2d m_dragOrigin2D{0.0, 0.0};
    Eigen::Vector2d m_dragUnitDir2D{0.0, 1.0};
    QPointF m_arrowStartPx;
    QPointF m_arrowTipPx;
    bool m_hasArrowHandle = false;
};
